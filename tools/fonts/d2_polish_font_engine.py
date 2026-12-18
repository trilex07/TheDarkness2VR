"""Comprehensive Polish font generator and visual proof builder for The Darkness II.
Handles all 6 fonts:
1. EE/Menus/Fonts/SubtitlesFont (256x256 DXT3)
2. EE/Menus/Fonts/MenuFont (512x256 DXT3)
3. Temp/FontCache/darknessheader_19.syn (256x256 DXT3)
4. Temp/FontCache/darknessheader_24.syn (256x256 DXT3)
5. Temp/FontCache/darknessheader_26.syn (256x256 DXT3)
6. Temp/FontCache/darknessheader_32.syn (512x256 DXT3)
"""
import struct
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from pathlib import Path

STAGE = Path(r'C:\Users\Trilex\AppData\Local\Darkness2VR\runtime\polish-format-repair-20261029T182143')
PROOF_DIR = Path(r'C:\Users\Trilex\Darkness2VR\tools\fonts\proofs')
PROOF_DIR.mkdir(parents=True, exist_ok=True)

PL_LETTERS = [
    ('Ó', 0x00d3, 'O', 'acute'),
    ('ó', 0x00f3, 'o', 'acute'),
    ('Ą', 0x0104, 'A', 'ogonek'),
    ('ą', 0x0105, 'a', 'ogonek'),
    ('Ć', 0x0106, 'C', 'acute'),
    ('ć', 0x0107, 'c', 'acute'),
    ('Ę', 0x0118, 'E', 'ogonek'),
    ('ę', 0x0119, 'e', 'ogonek'),
    ('Ł', 0x0141, 'L', 'stroke'),
    ('ł', 0x0142, 'l', 'stroke'),
    ('Ń', 0x0143, 'N', 'acute'),
    ('ń', 0x0144, 'n', 'acute'),
    ('Ś', 0x015a, 'S', 'acute'),
    ('ś', 0x015b, 's', 'acute'),
    ('Ź', 0x0179, 'Z', 'acute'),
    ('ź', 0x017a, 'z', 'acute'),
    ('Ż', 0x017b, 'Z', 'dot'),
    ('ż', 0x017c, 'z', 'dot'),
]

FONTS = [
    ('SubtitlesFont', 'EE/Menus/Fonts/SubtitlesFont', 'Temp/EE/Menus/Fonts/SubtitlesFontGlyph_en_f.tga', 256, 256, 374, 97, 180),
    ('MenuFont', 'EE/Menus/Fonts/MenuFont', 'Temp/EE/Menus/Fonts/MenuFontGlyph_en_f.tga', 512, 256, 1262, 99, 184),
    ('darknessheader_19', 'Temp/FontCache/darknessheader_19.syn', 'Temp/Temp/FontCache/darknessheader_19.synGlyph_en_f.tga', 256, 256, 1048, 111, 180),
    ('darknessheader_24', 'Temp/FontCache/darknessheader_24.syn', 'Temp/Temp/FontCache/darknessheader_24.synGlyph_en_f.tga', 256, 256, 1048, 111, 180),
    ('darknessheader_26', 'Temp/FontCache/darknessheader_26.syn', 'Temp/Temp/FontCache/darknessheader_26.synGlyph_en_f.tga', 256, 256, 1048, 111, 180),
    ('darknessheader_32', 'Temp/FontCache/darknessheader_32.syn', 'Temp/Temp/FontCache/darknessheader_32.synGlyph_en_f.tga', 512, 256, 1048, 111, 184),
]

def decode_dxt3_alpha(raw, width, height):
    bx_cnt = width // 4
    by_cnt = height // 4
    alpha = np.zeros((height, width), dtype=np.uint8)
    for by in range(by_cnt):
        for bx in range(bx_cnt):
            b_idx = by * bx_cnt + bx
            a_data = raw[b_idx*16 : b_idx*16 + 8]
            for y in range(4):
                b0 = a_data[y*2]
                b1 = a_data[y*2 + 1]
                alpha[by*4 + y, bx*4 + 0] = (b0 & 0x0F) * 17
                alpha[by*4 + y, bx*4 + 1] = ((b0 >> 4) & 0x0F) * 17
                alpha[by*4 + y, bx*4 + 2] = (b1 & 0x0F) * 17
                alpha[by*4 + y, bx*4 + 3] = ((b1 >> 4) & 0x0F) * 17
    return alpha

def encode_dxt3_block(alpha_4x4, rgb565_color=0xFFFF):
    a_bytes = bytearray(8)
    for y in range(4):
        a0 = int(round(alpha_4x4[y, 0] / 17.0))
        a1 = int(round(alpha_4x4[y, 1] / 17.0))
        a2 = int(round(alpha_4x4[y, 2] / 17.0))
        a3 = int(round(alpha_4x4[y, 3] / 17.0))
        a_bytes[y*2] = (min(15, max(0, a1)) << 4) | min(15, max(0, a0))
        a_bytes[y*2 + 1] = (min(15, max(0, a3)) << 4) | min(15, max(0, a2))
    c_bytes = struct.pack('<HHI', rgb565_color, rgb565_color, 0)
    return bytes(a_bytes + c_bytes)

def patch_atlas_and_get_uvs(name, tex_bytes, font_bytes, width, height, count, y_start):
    alpha = decode_dxt3_alpha(tex_bytes, width, height)
    codes = list(struct.unpack_from('<'+str(count)+'H', font_bytes, count*44))

    patched_alpha = alpha.copy()
    new_uvs = {}

    # We arrange glyphs starting at (x_cur, y_cur)
    # Align to 4-pixel boundaries for DXT3 block alignment
    x_cur = 4
    y_cur = (y_start // 4) * 4

    # Determine max height for this font's donor glyphs
    donor_heights = []
    for _, _, donor, _ in PL_LETTERS:
        idx = codes.index(ord(donor))
        u0, v0, u1, v1 = struct.unpack_from('<4f', font_bytes, idx*16)
        donor_heights.append(int(round((v1 - v0) * height)))
    row_h = ((max(donor_heights) + 7) // 4) * 4  # round up to multiple of 4

    for ch, code, donor, accent_type in PL_LETTERS:
        idx = codes.index(ord(donor))
        u0, v0, u1, v1 = struct.unpack_from('<4f', font_bytes, idx*16)
        x0 = int(round(u0 * width))
        x1 = int(round(u1 * width))
        y0 = max(0, int(round(v0 * height)))
        y1 = int(round(v1 * height))

        w_px = max(x1 - x0, 1)
        h_px = max(y1 - y0, 1)

        # Make sure target width is multiple of 4 for clean DXT3 blocks
        target_w = ((w_px + 3) // 4) * 4
        target_h = row_h

        if x_cur + target_w + 4 >= width:
            x_cur = 4
            y_cur += row_h

        # Extract base donor
        donor_crop = np.zeros((target_h, target_w), dtype=np.uint8)
        actual_copy_h = min(h_px, target_h)
        actual_copy_w = min(w_px, target_w)
        donor_crop[:actual_copy_h, :actual_copy_w] = alpha[y0:y0+actual_copy_h, x0:x0+actual_copy_w]

        # Draw accent
        nz = np.where(donor_crop > 30)
        if len(nz[0]) > 0:
            top_y, bot_y = nz[0].min(), nz[0].max()
            left_x, right_x = nz[1].min(), nz[1].max()
            mid_x = (left_x + right_x) // 2

            if accent_type == 'acute':
                # Acute kreska: diagonal stroke /
                kreska_len = 3 if actual_copy_h > 35 else 2
                for dy in range(kreska_len):
                    ay = max(0, top_y - kreska_len + dy)
                    ax = mid_x + (kreska_len - 1 - dy)
                    if 0 <= ax < target_w:
                        donor_crop[ay, ax] = 255
                        if ax + 1 < target_w: donor_crop[ay, ax + 1] = 200

            elif accent_type == 'dot':
                # Dot above for Z/z
                ay = max(0, top_y - 3)
                donor_crop[ay, mid_x] = 255
                if mid_x + 1 < target_w: donor_crop[ay, mid_x + 1] = 230
                if ay + 1 < top_y: donor_crop[ay + 1, mid_x] = 230

            elif accent_type == 'ogonek':
                # Ogonek hook curving below right_x
                for dy in range(1, 4):
                    ay = min(target_h - 1, bot_y + dy)
                    ax = min(target_w - 1, right_x - 1 + dy)
                    donor_crop[ay, ax] = 255

            elif accent_type == 'stroke':
                # Stroke across middle of L/l
                mid_y = (top_y + bot_y) // 2
                for d in range(-2, 3):
                    sy = min(target_h - 1, max(0, mid_y + d))
                    sx = min(target_w - 1, max(0, mid_x + d))
                    donor_crop[sy, sx] = 255

        # Write into patched_alpha
        patched_alpha[y_cur : y_cur + target_h, x_cur : x_cur + target_w] = donor_crop

        # Calculate exact UV
        new_u0 = x_cur / float(width)
        new_u1 = (x_cur + w_px) / float(width)
        new_v0 = y_cur / float(height)
        new_v1 = (y_cur + h_px) / float(height)

        new_uvs[code] = (new_u0, new_v0, new_u1, new_v1)
        x_cur += target_w + 4

    # Encode patched alpha to DXT3
    bx_cnt = width // 4
    by_cnt = height // 4
    new_tex = bytearray(tex_bytes)
    for by in range(by_cnt):
        for bx in range(bx_cnt):
            b_idx = by * bx_cnt + bx
            sub_a = patched_alpha[by*4:(by+1)*4, bx*4:(bx+1)*4]
            # If this block was modified (i.e. inside our target region)
            if by*4 >= (y_start // 4)*4 and np.any(sub_a > 0):
                block = encode_dxt3_block(sub_a, 0xFFFF)
                new_tex[b_idx*16 : (b_idx+1)*16] = block

    # Save visual proof
    proof_path = PROOF_DIR / f'{name}_proof.png'
    Image.fromarray(patched_alpha, mode='L').save(proof_path)

    return bytes(new_tex), new_uvs

print("Patch engine ready!")
