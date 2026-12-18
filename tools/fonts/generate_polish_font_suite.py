"""Complete Polish font suite generator for The Darkness II.
Handles all 6 fonts:
1. EE/Menus/Fonts/SubtitlesFont
2. EE/Menus/Fonts/MenuFont
3. Temp/FontCache/darknessheader_19.syn
4. Temp/FontCache/darknessheader_24.syn
5. Temp/FontCache/darknessheader_26.syn
6. Temp/FontCache/darknessheader_32.syn
"""
import struct
import numpy as np
from PIL import Image, ImageDraw
from pathlib import Path

STAGE = Path(r'C:\Users\Trilex\AppData\Local\Darkness2VR\runtime\polish-format-repair-20261029T182143')
PROOF_DIR = Path(r'C:\Users\Trilex\Darkness2VR\tools\fonts\proofs')
PROOF_DIR.mkdir(parents=True, exist_ok=True)

# 18 Polish characters sorted by unicode codepoint:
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
PL_LETTERS.sort(key=lambda x: x[1])

FONTS = [
    ('SubtitlesFont', 'EE/Menus/Fonts/SubtitlesFont', 'Temp/EE/Menus/Fonts/SubtitlesFontGlyph_en_f.tga', 374, 97, 256, 256, 64, 94, 88),
    ('MenuFont', 'EE/Menus/Fonts/MenuFont', 'Temp/EE/Menus/Fonts/MenuFontGlyph_en_f.tga', 1262, 99, 512, 256, 8, 170, 86),
    ('darknessheader_19', 'Temp/FontCache/darknessheader_19.syn', 'Temp/Temp/FontCache/darknessheader_19.synGlyph_en_f.tga', 1048, 111, 256, 256, 136, 94, 88),
    ('darknessheader_24', 'Temp/FontCache/darknessheader_24.syn', 'Temp/Temp/FontCache/darknessheader_24.synGlyph_en_f.tga', 1048, 111, 256, 256, 100, 110, 104),
    ('darknessheader_26', 'Temp/FontCache/darknessheader_26.syn', 'Temp/Temp/FontCache/darknessheader_26.synGlyph_en_f.tga', 1048, 111, 256, 256, 120, 122, 116),
    ('darknessheader_32', 'Temp/FontCache/darknessheader_32.syn', 'Temp/Temp/FontCache/darknessheader_32.synGlyph_en_f.tga', 1048, 111, 512, 256, 8, 144, 70),
]

def decode_planar_dxt3(raw_bytes, width, height):
    """Decodes 16KB-planar DXT3 into an 8-bit alpha map (height, width)."""
    bx_cnt = width // 4
    by_cnt = height // 4
    num_chunks = len(raw_bytes) // 16384
    alpha = np.zeros((height, width), dtype=np.uint8)
    for c in range(num_chunks):
        chunk = raw_bytes[c*16384 : (c+1)*16384]
        a_part = chunk[:8192]
        for b in range(1024):
            b_idx = c * 1024 + b
            by = b_idx // bx_cnt
            bx = b_idx % bx_cnt
            a_data = a_part[b*8 : (b+1)*8]
            for y in range(4):
                b0 = a_data[y*2]
                b1 = a_data[y*2 + 1]
                alpha[by*4 + y, bx*4 + 0] = (b0 & 0x0F) * 17
                alpha[by*4 + y, bx*4 + 1] = ((b0 >> 4) & 0x0F) * 17
                alpha[by*4 + y, bx*4 + 2] = (b1 & 0x0F) * 17
                alpha[by*4 + y, bx*4 + 3] = ((b1 >> 4) & 0x0F) * 17
    return alpha

def encode_planar_dxt3(alpha, width, height, orig_raw):
    """Encodes modified alpha back into 16KB-planar DXT3."""
    bx_cnt = width // 4
    by_cnt = height // 4
    num_chunks = len(orig_raw) // 16384
    out_chunks = [bytearray(orig_raw[c*16384 : (c+1)*16384]) for c in range(num_chunks)]
    for by in range(by_cnt):
        for bx in range(bx_cnt):
            b_idx = by * bx_cnt + bx
            c = b_idx // 1024
            b = b_idx % 1024
            sub_a = alpha[by*4 : (by+1)*4, bx*4 : (bx+1)*4]
            if np.any(sub_a > 0):
                a_bytes = bytearray(8)
                for y in range(4):
                    a0 = int(round(sub_a[y, 0] / 17.0))
                    a1 = int(round(sub_a[y, 1] / 17.0))
                    a2 = int(round(sub_a[y, 2] / 17.0))
                    a3 = int(round(sub_a[y, 3] / 17.0))
                    a_bytes[y*2] = (min(15, max(0, a1)) << 4) | min(15, max(0, a0))
                    a_bytes[y*2 + 1] = (min(15, max(0, a3)) << 4) | min(15, max(0, a2))
                out_chunks[c][b*8 : (b+1)*8] = a_bytes
                # White color endpoints
                out_chunks[c][8192 + b*4 : 8192 + (b+1)*4] = struct.pack('<HH', 0xFFFF, 0x0000)
                # Color index 0
                out_chunks[c][8192 + 4096 + b*4 : 8192 + 4096 + (b+1)*4] = struct.pack('<I', 0)
    return b''.join(out_chunks)

def draw_diacritic(composite, accent, donor_char, top_y, bot_y, left_x, right_x, y_offset, w, h):
    """Draws an authentic, anti-aliased Polish diacritic onto composite glyph."""
    mid_x = (left_x + right_x) // 2
    
    # Scale diacritic sizes based on character height
    char_h = bot_y - top_y + 1
    kreska_len = max(3, min(7, int(char_h * 0.12)))
    kreska_thickness = 2 if char_h > 30 else 1
    
    if accent == 'acute':
        # Acute kreska: diagonal stroke / leaning right-to-left
        # Slope: ~45 degrees or ~60 degrees
        start_y = max(1, y_offset + top_y - kreska_len - 1)
        for i in range(kreska_len):
            cy = start_y + i
            cx = mid_x + (kreska_len // 2) - i
            for t in range(kreska_thickness):
                if 0 <= cy < h and 0 <= cx + t < w:
                    composite[cy, cx + t] = 255
                    if cx + t + 1 < w: composite[cy, cx + t + 1] = max(composite[cy, cx + t + 1], 180)
                    if cx + t - 1 >= 0: composite[cy, cx + t - 1] = max(composite[cy, cx + t - 1], 140)

    elif accent == 'dot':
        # Dot above for Ż, ż
        dot_r = 1 if char_h < 40 else 2
        cy = max(dot_r + 1, y_offset + top_y - dot_r - 2)
        cx = mid_x
        for dy in range(-dot_r, dot_r + 1):
            for dx in range(-dot_r, dot_r + 1):
                if dy*dy + dx*dx <= dot_r*dot_r + 1:
                    ny, nx = cy + dy, cx + dx
                    if 0 <= ny < h and 0 <= nx < w:
                        composite[ny, nx] = 255

    elif accent == 'ogonek':
        # Ogonek hook curving below right leg
        hook_len = max(3, min(6, int(char_h * 0.12)))
        start_y = y_offset + bot_y
        start_x = right_x - 1
        for i in range(hook_len):
            cy = min(h - 1, start_y + i)
            cx = min(w - 1, start_x + (i // 2))
            if 0 <= cy < h and 0 <= cx < w:
                composite[cy, cx] = 255
                if cx + 1 < w: composite[cy, cx + 1] = max(composite[cy, cx + 1], 180)

    elif accent == 'stroke':
        # Cross stroke across L / l
        stroke_y = y_offset + (top_y + bot_y) // 2
        stroke_len = max(3, min(6, int(char_h * 0.15)))
        for i in range(-stroke_len, stroke_len + 1):
            cy = stroke_y - (i // 2)
            cx = mid_x + i
            if 0 <= cy < h and 0 <= cx < w:
                composite[cy, cx] = 255
                if cy + 1 < h: composite[cy + 1, cx] = max(composite[cy + 1, cx], 180)

print("Polish font suite generator initialized!")

def patch_single_font(name, rel_font, rel_tex, count_offset, count, tw, th, x_start, y_start, h_span):
    print(f"\n==========================================")
    print(f"Processing {name} (count={count}, tw={tw}, th={th}, y_start={y_start}, h_span={h_span})...")
    
    b_path = STAGE / 'extract/B.Font' / rel_font
    h_path = STAGE / 'extract/H.Font' / rel_font
    tex_path = STAGE / 'extract/B.Texture_en' / rel_tex
    
    b_data = bytearray(b_path.read_bytes())
    h_data = bytearray(h_path.read_bytes())
    raw_tex = bytearray(tex_path.read_bytes())
    
    # 1. Decode planar DXT3
    alpha = decode_planar_dxt3(raw_tex, tw, th)
    codes = list(struct.unpack_from(f'<{count}H', b_data, count*44))
    
    # 2. Arrange Polish glyphs
    x_cursor = x_start
    new_glyphs = {}
    proof_crops = {}
    
    for ch, code, donor, accent in PL_LETTERS:
        d_idx = codes.index(ord(donor))
        du0, dv0, du1, dv1 = struct.unpack_from('<4f', b_data, d_idx*16)
        dm = struct.unpack_from('<7f', b_data, count*16 + d_idx*28)
        
        dx0, dx1 = int(round(du0*tw)), int(round(du1*tw))
        dy0, dy1 = max(0, int(round(dv0*th))), int(round(dv1*th))
        dw = max(1, dx1 - dx0)
        dh = max(1, dy1 - dy0)
        
        donor_slice = alpha[dy0:dy1, dx0:dx1].copy()
        
        # Add width margin for accents/padding
        extra_w = 2 if accent in ('ogonek', 'stroke', 'acute') else 1
        target_w = dw + extra_w
        
        composite = np.zeros((h_span, target_w), dtype=np.uint8)
        
        # Find donor ink bounds
        d_nz = np.where(donor_slice > 25)
        if len(d_nz[0]) > 0:
            top_y, bot_y = d_nz[0].min(), d_nz[0].max()
            left_x, right_x = d_nz[1].min(), d_nz[1].max()
            
            # Headroom offset if uppercase letter with top accent
            y_offset = 0
            if donor.isupper() and accent in ('acute', 'dot'):
                y_offset = min(6, max(2, int(h_span * 0.08)))
                
            copy_h = min(dh, h_span - y_offset)
            composite[y_offset : y_offset + copy_h, :dw] = donor_slice[:copy_h, :]
            
            # Draw authentic diacritic
            draw_diacritic(composite, accent, donor, top_y, bot_y, left_x, right_x, y_offset, target_w, h_span)
        
        # Place composite into atlas at (x_cursor, y_start)
        alpha[y_start : y_start + h_span, x_cursor : x_cursor + target_w] = composite
        
        # Exact UV calculation
        u0 = x_cursor / float(tw)
        u1 = (x_cursor + target_w) / float(tw)
        v0 = y_start / float(th)
        v1 = (y_start + h_span) / float(th)
        
        # Metrics: copy donor metrics, slightly scale advance for extra padding
        bearing, base_ratio, s_x, s_y, u4, adv, u6 = dm
        new_adv = adv + (target_w - dw) * 0.5 if extra_w > 0 else adv
        new_metric = (bearing, base_ratio, s_x, s_y, u4, new_adv, u6)
        
        new_glyphs[code] = {
            'char': ch,
            'uv': (u0, v0, u1, v1),
            'metric': new_metric,
            'composite': composite
        }
        proof_crops[ch] = composite
        x_cursor += target_w + 2

    print(f"  Placed 18 Polish glyphs: X={x_start}..{x_cursor} (max width={tw})")
    assert x_cursor <= tw, f"Error: X overflow in {name}! {x_cursor} > {tw}"

    # 3. Assemble new Font Table
    # Unpack original records
    orig_uvs = [b_data[i*16 : (i+1)*16] for i in range(count)]
    orig_metrics = [b_data[count*16 + i*28 : count*16 + (i+1)*28] for i in range(count)]
    orig_codes = list(struct.unpack_from(f'<{count}H', b_data, count*44))
    auxiliary_languages = b_data[count*46:]  # languages 1..6 untouched!

    # Combine Lang 0 items
    items = {}
    for i, code in enumerate(orig_codes):
        items[code] = (orig_uvs[i], orig_metrics[i])
        
    for ch, code, _, _ in PL_LETTERS:
        assert code not in items, f"Conflict: code {code} already exists in {name}!"
        uv_bytes = struct.pack('<4f', *new_glyphs[code]['uv'])
        metric_bytes = struct.pack('<7f', *new_glyphs[code]['metric'])
        items[code] = (uv_bytes, metric_bytes)

    # Sort strictly by codepoint ascending
    sorted_keys = sorted(items)
    n_new = len(sorted_keys)
    assert n_new == count + 18, f"Expected {count+18} glyphs, got {n_new}"
    assert all(sorted_keys[i] < sorted_keys[i+1] for i in range(n_new - 1)), "Codepoints must be strictly sorted!"

    new_b_body = b''.join(items[k][0] for k in sorted_keys)
    new_b_body += b''.join(items[k][1] for k in sorted_keys)
    new_b_body += struct.pack(f'<{n_new}H', *sorted_keys)
    new_b_body += auxiliary_languages

    # Update H.Font header
    new_h_header = bytearray(h_data)
    for off in (count_offset, count_offset + 32):
        struct.pack_into('<I', new_h_header, off, n_new)

    # 4. Re-encode texture atlas to planar DXT3
    new_raw_tex = encode_planar_dxt3(alpha, tw, th, raw_tex)
    assert len(new_raw_tex) == len(raw_tex), f"Re-encoded texture length mismatch in {name}!"

    # 5. Visual proofs
    # A) 18 Polish glyphs banner
    banner_w = sum(c.shape[1] + 4 for c in proof_crops.values()) + 10
    banner = np.zeros((h_span, banner_w), dtype=np.uint8)
    bx = 4
    for ch, _, _, _ in PL_LETTERS:
        c = proof_crops[ch]
        banner[:, bx : bx + c.shape[1]] = c
        bx += c.shape[1] + 4
    Image.fromarray(banner, mode='L').save(PROOF_DIR / f'{name}_18_pl_glyphs.png')

    # B) Word samples
    def render_sample(text):
        crops = []
        for char in text:
            code = ord(char)
            if code in sorted_keys:
                idx = sorted_keys.index(code)
                u0, v0, u1, v1 = struct.unpack_from('<4f', new_b_body, idx*16)
                m = struct.unpack_from('<7f', new_b_body, n_new*16 + idx*28)
                adv = m[5]
                x0, x1 = int(round(u0*tw)), int(round(u1*tw))
                y0, y1 = max(0, int(round(v0*th))), int(round(v1*th))
                crop = alpha[y0:y1, x0:x1]
                crops.append((crop, adv))
            else:
                crops.append((np.zeros((h_span, 10), dtype=np.uint8), 10.0))
        tot_w = int(sum(c[1] for c in crops)) + 20
        out_img = np.zeros((h_span, tot_w), dtype=np.uint8)
        cur_x = 4
        for crop, adv in crops:
            cw = min(crop.shape[1], tot_w - cur_x)
            if cw > 0:
                out_img[:crop.shape[0], cur_x : cur_x + cw] = np.maximum(out_img[:crop.shape[0], cur_x : cur_x + cw], crop[:, :cw])
            cur_x += int(adv)
        return out_img

    sample_words = ['TWÓRCY', 'ZAWARTOŚĆ DO POBRANIA', 'WYJŚCIE', 'DŻEKI, UŻYJ MNIE!', 'BĘDZIESZ CHODZIĆ']
    for sword in sample_words:
        fname = sword.split()[0].replace('Ó', 'O').replace('Ś', 'S').replace('Ż', 'Z').replace('Ę', 'E')
        s_img = render_sample(sword)
        Image.fromarray(s_img, mode='L').save(PROOF_DIR / f'{name}_sample_{fname}.png')

    print(f"  Successfully patched {name}: B.Font {len(new_b_body)}B, H.Font {len(new_h_header)}B, B.Texture {len(new_raw_tex)}B")
    return bytes(new_h_header), new_b_body, new_raw_tex

def main():
    print("Generating complete Polish font suite for all 6 Darkness II fonts...")
    results = {}
    for specs in FONTS:
        name = specs[0]
        h_bytes, b_bytes, tex_bytes = patch_single_font(*specs)
        results[name] = {
            'H.Font': h_bytes,
            'B.Font': b_bytes,
            'B.Texture_en': tex_bytes,
            'rel_font': specs[1],
            'rel_tex': specs[2]
        }
    print("\nAll 6 fonts successfully patched and validated!")
    return results

if __name__ == '__main__':
    main()
