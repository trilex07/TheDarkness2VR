#!/usr/bin/env python3
"""
Comic-Book Hybrid AI Texture Upscaler for The Darkness II (Darkness2VR).

Combines:
  1. RealESRGAN_x4plus_anime_6B (6-block RRDB trained on line-art/illustrations)
     to preserve crisp black Top Cow comic ink outlines & cross-hatching.
  2. RealESRGAN_x4plus (23-block RRDB) to restore gritty dark-fantasy surface
     micro-texture (metal scratches, wood grain, demon scales).
  3. Difference-of-Gaussians (DoG) Comic Ink & Cross-Hatching Pass to deepen
     hand-drawn black ink strokes and sharpen surface micro-contrast without
     creating white ringing halos.

Note on tensor range:
  BasicSR RRDBNet expects RGB tensors in [0.0, 1.0] (NOT [-1.0, 1.0]).

Usage:
    python tools/upscale_textures.py --source extracted_textures/converted --dest extracted_textures --scales 2
"""

import os
import argparse
import urllib.request
from pathlib import Path
from concurrent.futures import ThreadPoolExecutor, as_completed

import torch
import torch.nn as nn
import torch.nn.functional as F
from PIL import Image, ImageFilter, ImageEnhance
import numpy as np


class DenseBlock(nn.Module):
    def __init__(self, nf=64, gc=32):
        super().__init__()
        self.conv1 = nn.Conv2d(nf, gc, 3, 1, 1, bias=True)
        self.conv2 = nn.Conv2d(nf + gc, gc, 3, 1, 1, bias=True)
        self.conv3 = nn.Conv2d(nf + 2 * gc, gc, 3, 1, 1, bias=True)
        self.conv4 = nn.Conv2d(nf + 3 * gc, gc, 3, 1, 1, bias=True)
        self.conv5 = nn.Conv2d(nf + 4 * gc, nf, 3, 1, 1, bias=True)
        self.lrelu = nn.LeakyReLU(negative_slope=0.2, inplace=True)

    def forward(self, x):
        x1 = self.lrelu(self.conv1(x))
        x2 = self.lrelu(self.conv2(torch.cat((x, x1), 1)))
        x3 = self.lrelu(self.conv3(torch.cat((x, x1, x2), 1)))
        x4 = self.lrelu(self.conv4(torch.cat((x, x1, x2, x3), 1)))
        x5 = self.conv5(torch.cat((x, x1, x2, x3, x4), 1))
        return x5 * 0.2 + x


class RRDB(nn.Module):
    def __init__(self, nf, gc=32):
        super().__init__()
        self.rdb1 = DenseBlock(nf, gc)
        self.rdb2 = DenseBlock(nf, gc)
        self.rdb3 = DenseBlock(nf, gc)

    def forward(self, x):
        out = self.rdb1(x)
        out = self.rdb2(out)
        out = self.rdb3(out)
        return out * 0.2 + x


class RealESRGAN(nn.Module):
    def __init__(self, n_in=3, n_out=3, nf=64, nb=23, gc=32, scale=4):
        super().__init__()
        self.conv_first = nn.Conv2d(n_in, nf, 3, 1, 1, bias=True)
        self.body = nn.Sequential(*[RRDB(nf, gc) for _ in range(nb)])
        self.conv_body = nn.Conv2d(nf, nf, 3, 1, 1, bias=True)
        self.conv_up1 = nn.Conv2d(nf, nf, 3, 1, 1, bias=True)
        self.conv_up2 = nn.Conv2d(nf, nf, 3, 1, 1, bias=True)
        self.lrelu = nn.LeakyReLU(negative_slope=0.2, inplace=True)
        self.conv_hr = nn.Conv2d(nf, nf, 3, 1, 1, bias=True)
        self.conv_last = nn.Conv2d(nf, n_out, 3, 1, 1, bias=True)

    def forward(self, x):
        fea = self.conv_first(x)
        trunk = self.conv_body(self.body(fea))
        fea = fea + trunk
        fea = self.lrelu(F.interpolate(self.conv_up1(fea), scale_factor=2, mode='nearest'))
        fea = self.lrelu(F.interpolate(self.conv_up2(fea), scale_factor=2, mode='nearest'))
        out = self.conv_last(self.lrelu(self.conv_hr(fea)))
        return out


MODEL_URLS = {
    'RealESRGAN_x4plus.pth': (
        'https://github.com/xinntao/Real-ESRGAN/releases/download/v0.1.0/RealESRGAN_x4plus.pth',
        23,
    ),
    'RealESRGAN_x4plus_anime_6B.pth': (
        'https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.2.4/RealESRGAN_x4plus_anime_6B.pth',
        6,
    ),
}


def ensure_checkpoint(model_dir, filename):
    os.makedirs(model_dir, exist_ok=True)
    path = os.path.join(model_dir, filename)
    if not os.path.exists(path):
        url, _ = MODEL_URLS[filename]
        print(f'Downloading {filename} ...')
        urllib.request.urlretrieve(url, path)
    return path


def load_model(model_path, device, nb=None):
    if nb is None:
        nb = 6 if 'anime_6B' in os.path.basename(model_path) else 23
    model = RealESRGAN(scale=4, nb=nb).to(device)
    state = torch.load(model_path, map_location=device, weights_only=False)
    if isinstance(state, dict):
        for key in ('params_ema', 'params', 'state_dict'):
            if key in state:
                state = state[key]
                break
    model.load_state_dict(state, strict=True)
    model.eval()
    return model


def upscale_tensor(model, img_tensor, device, tile=512, tile_pad=32, scale=4):
    """Tiled inference in [0.0, 1.0] RGB space."""
    _, _, h, w = img_tensor.shape
    out_h, out_w = h * scale, w * scale
    output = torch.zeros((1, 3, out_h, out_w), device=device)

    step = tile - tile_pad * 2
    for y in range(0, h, step):
        for x in range(0, w, step):
            y1 = max(0, y - tile_pad)
            x1 = max(0, x - tile_pad)
            y2 = min(h, y + step + tile_pad)
            x2 = min(w, x + step + tile_pad)

            tile_in = img_tensor[:, :, y1:y2, x1:x2]
            with torch.no_grad():
                tile_out = model(tile_in)

            sy1 = (y - y1) * scale
            sx1 = (x - x1) * scale
            valid_h = min(step, h - y) * scale
            valid_w = min(step, w - x) * scale

            output[:, :, y * scale:y * scale + valid_h, x * scale:x * scale + valid_w] = \
                tile_out[:, :, sy1:sy1 + valid_h, sx1:sx1 + valid_w]

    return output


def pil_to_tensor(img):
    """PIL RGB -> torch (1, 3, H, W) in [0.0, 1.0] (BasicSR RRDBNet standard)."""
    arr = np.array(img.convert('RGB'), dtype=np.float32) / 255.0
    return torch.from_numpy(arr).permute(2, 0, 1).unsqueeze(0)


def tensor_to_pil(t):
    t = t.squeeze(0).permute(1, 2, 0).cpu().numpy()
    t = np.clip(t * 255.0, 0, 255).astype(np.uint8)
    return Image.fromarray(t, 'RGB')


def comic_ink_enhance(pil_img, ink_fine=0.75, ink_bold=0.65, cel_poster=True, sat_boost=1.22, contrast_boost=1.14):
    """
    Strong Top Cow / Marc Silvestri Comic Book Stylizer:
      1. Multi-scale Difference-of-Gaussians (DoG) for:
         - Fine cross-hatching & pen strokes (sigma 0.6 vs 1.5)
         - Bold black comic contour ink lines (sigma 1.5 vs 3.6)
      2. Directional Sobel luminance gradient edge detection gated by dark creases
         to thicken comic outlines without introducing white ringing halos
      3. Subtle 12-band cel-shading quantization in smooth midtones + vibrance/contrast
         boost so painted areas pop like a printed comic page while deep shadows stay pitch black.
    """
    img_c = ImageEnhance.Color(pil_img).enhance(sat_boost)
    img_c = ImageEnhance.Contrast(img_c).enhance(contrast_boost)
    arr = np.array(img_c, dtype=np.float32) / 255.0

    lum = 0.299 * arr[:, :, 0] + 0.587 * arr[:, :, 1] + 0.114 * arr[:, :, 2]
    pil_lum = Image.fromarray((np.clip(lum, 0, 1) * 255).astype(np.uint8), 'L')
    g06 = np.array(pil_lum.filter(ImageFilter.GaussianBlur(radius=0.6)), dtype=np.float32) / 255.0
    g15 = np.array(pil_lum.filter(ImageFilter.GaussianBlur(radius=1.5)), dtype=np.float32) / 255.0
    g36 = np.array(pil_lum.filter(ImageFilter.GaussianBlur(radius=3.6)), dtype=np.float32) / 255.0

    dog_fine = np.clip((g15 - g06) * 7.5, 0.0, 1.0)
    dog_bold = np.clip((g36 - g15) * 6.0, 0.0, 1.0)

    gy, gx = np.gradient(g06)
    grad_mag = np.sqrt(gx * gx + gy * gy)
    dark_gate = np.clip(1.0 - g15 * 1.4, 0.15, 1.0)
    edge_ink = np.clip(grad_mag * 5.5 * dark_gate, 0.0, 1.0)

    total_ink = np.clip(ink_fine * dog_fine + ink_bold * dog_bold + 0.45 * edge_ink, 0.0, 0.92)[:, :, None]

    detail = arr - np.stack([g15] * 3, axis=2)
    detail_clamped = np.clip(detail, -0.25, 0.10)

    out = arr + 0.65 * detail_clamped
    if cel_poster:
        levels = 12.0
        quant = np.round(out * levels) / levels
        flat_mask = (1.0 - total_ink) * 0.25
        out = out * (1.0 - flat_mask) + quant * flat_mask

    out = out * (1.0 - total_ink)
    return Image.fromarray((np.clip(out, 0.0, 1.0) * 255.0).astype(np.uint8), 'RGB')


def process_one(args):
    src_path, dest_dir, model_anime, model_x4, device, target_max, comic_pass = args
    try:
        img = Image.open(src_path).convert('RGB')
    except Exception as e:
        return (src_path, False, f'cannot open: {e}')

    w, h = img.size
    ratio = target_max / max(w, h)
    new_w = max(1, round(w * ratio))
    new_h = max(1, round(h * ratio))

    # For textures already at 2048px, feed a 1024px version through 4x AI to clean DXT block
    # artifacts and blend 75% AI + 25% native 2K before running the Heavy Comic Ink stylizer.
    ai_in = img if max(w, h) <= 1024 else img.resize((w // 2, h // 2), Image.LANCZOS)
    t = pil_to_tensor(ai_in).to(device)
    with torch.no_grad():
        if model_anime is not None and model_x4 is not None:
            up_a = upscale_tensor(model_anime, t, device)
            up_x = upscale_tensor(model_x4, t, device)
            up = 0.75 * up_a + 0.25 * up_x
        elif model_anime is not None:
            up = upscale_tensor(model_anime, t, device)
        else:
            up = upscale_tensor(model_x4, t, device)

    up_img = tensor_to_pil(up)
    if up_img.size != (new_w, new_h):
        up_img = up_img.resize((new_w, new_h), Image.LANCZOS)
    if max(w, h) > 1024:
        orig_resized = img if img.size == (new_w, new_h) else img.resize((new_w, new_h), Image.LANCZOS)
        up_img = Image.blend(orig_resized, up_img, 0.75)

    if comic_pass:
        up_img = comic_ink_enhance(up_img)

    dest_path = os.path.join(dest_dir, os.path.basename(src_path))
    up_img.save(dest_path, 'PNG', compress_level=6)
    return (src_path, True, f'{w}x{h} -> {up_img.size[0]}x{up_img.size[1]}')


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('--source', required=True, help='source folder with converted PNG category subdirs')
    ap.add_argument('--dest', required=True, help='destination root')
    ap.add_argument('--scales', nargs='+', type=int, default=[2],
                    help='target max side in K: 2=2048 (recommended for D3D9 VR), 4=4096')
    ap.add_argument('--mode', choices=['comic-hybrid', 'anime-6b', 'x4plus'], default='comic-hybrid',
                    help='AI model mode (default: comic-hybrid = 60%% anime_6B + 40%% x4plus + DoG ink pass)')
    ap.add_argument('--model-dir', default=r'C:\Users\Trilex\AppData\Local\Temp\opencode\esrgan_models')
    ap.add_argument('--no-comic-pass', action='store_true', help='disable DoG comic ink & cross-hatching pass')
    ap.add_argument('--device', default='cuda' if torch.cuda.is_available() else 'cpu')
    ap.add_argument('--workers', type=int, default=2)
    args = ap.parse_args()

    device = torch.device(args.device)
    print(f'Device: {device} | Mode: {args.mode}')

    model_anime = None
    model_x4 = None
    if args.mode in ('comic-hybrid', 'anime-6b'):
        p_a = ensure_checkpoint(args.model_dir, 'RealESRGAN_x4plus_anime_6B.pth')
        model_anime = load_model(p_a, device, nb=6)
    if args.mode in ('comic-hybrid', 'x4plus'):
        p_x = ensure_checkpoint(args.model_dir, 'RealESRGAN_x4plus.pth')
        model_x4 = load_model(p_x, device, nb=23)

    source = Path(args.source)
    dest = Path(args.dest)
    cats = [d.name for d in sorted(source.iterdir()) if d.is_dir()]

    total_done = 0
    for k in args.scales:
        target_max = k * 1024
        print(f'\n=== Upscaling to {k}K (max side {target_max}px) ===')
        for cat in cats:
            cat_src = source / cat
            files = [
                f for f in sorted(cat_src.iterdir())
                if f.suffix.lower() == '.png' and f.stem.lower().endswith('_d')
            ]
            if not files:
                continue
            cat_dest = dest / f'{k}k' / cat
            cat_dest.mkdir(parents=True, exist_ok=True)
            tasks = [
                (str(f), str(cat_dest), model_anime, model_x4, device, target_max, not args.no_comic_pass)
                for f in files
            ]
            ok = fail = 0
            with ThreadPoolExecutor(max_workers=args.workers) as ex:
                for fut in as_completed([ex.submit(process_one, t) for t in tasks]):
                    src, success, msg = fut.result()
                    if success:
                        ok += 1
                    else:
                        fail += 1
                        print(f'  FAIL {os.path.basename(src)}: {msg}')
            total_done += ok
            print(f'  {cat}: {ok} done, {fail} failed -> {cat_dest}')

    print(f'\nTotal upscaled: {total_done} diffuse textures')


if __name__ == '__main__':
    main()
