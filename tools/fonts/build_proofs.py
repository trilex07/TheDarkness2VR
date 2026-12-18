"""Generate composite Polish diacritics for Darkness II fonts.
"""
import struct
import numpy as np
from PIL import Image, ImageDraw
from pathlib import Path

stage = Path(r'C:\Users\Trilex\AppData\Local\Darkness2VR\runtime\polish-format-repair-20261029T182143')
proof_dir = Path(r'C:\Users\Trilex\Darkness2VR\tools\fonts\proofs')
proof_dir.mkdir(parents=True, exist_ok=True)
dxt3_dir = Path(r'C:\Users\Trilex\Darkness2VR\tools\fonts\dxt3_decoded')

PL_GLYPHS = [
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

def make_polish_glyphs_for_font(font_name, rel_font, rel_tex, width, height, count, y_target_base):
    b_font = (stage / 'extract/B.Font' / rel_font).read_bytes()
    alpha_img = Image.open(dxt3_dir / f'{font_name}_alpha.png')
    arr_a = np.array(alpha_img)
    codes = list(struct.unpack_from('<'+str(count)+'H', b_font, count*44))

    # We will composite Polish glyphs onto arr_a
    # We place the 18 glyphs in the empty region starting at y_target_base
    new_glyph_data = {}
    x_cur = 4
    y_base = y_target_base

    for ch, code, donor, accent_type in PL_GLYPHS:
        donor_code = ord(donor)
        donor_idx = codes.index(donor_code)
        u0, v0, u1, v1 = struct.unpack_from('<4f', b_font, donor_idx*16)
        x0 = int(round(u0 * width))
        x1 = int(round(u1 * width))
        y0 = max(0, int(round(v0 * height)))
        y1 = int(round(v1 * height))
        
        w_px = max(x1 - x0, 1)
        h_px = max(y1 - y0, 1)

        # Extract base donor crop
        donor_crop = arr_a[y0:y1, x0:x1].copy()

        # Find non-zero bounds of donor within its crop
        nz = np.where(donor_crop > 20)
        composite = donor_crop.copy()

        if len(nz[0]) > 0:
            top_y, bot_y = nz[0].min(), nz[0].max()
            left_x, right_x = nz[1].min(), nz[1].max()
            mid_x = (left_x + right_x) // 2

            if accent_type == 'acute':
                # Acute accent kreska: diagonal stroke leaning right-to-left above character
                # Height: 2 to 4 pixels above top_y
                kreska_h = 3 if h_px > 30 else 2
                for dy in range(kreska_h):
                    ay = max(0, top_y - kreska_h + dy)
                    ax = mid_x + (kreska_h - 1 - dy)
                    if 0 <= ax < w_px:
                        composite[ay, ax] = 255
                        if ax + 1 < w_px: composite[ay, ax + 1] = 200

            elif accent_type == 'dot':
                # Dot above: 2x2 or 1x1 dot above mid_x
                ay = max(0, top_y - 3)
                composite[ay, mid_x] = 255
                if mid_x + 1 < w_px: composite[ay, mid_x + 1] = 220
                if ay + 1 < top_y: composite[ay + 1, mid_x] = 220

            elif accent_type == 'ogonek':
                # Ogonek hook curving below right_x
                for dy in range(1, 4):
                    ay = min(h_px - 1, bot_y + dy)
                    ax = min(w_px - 1, right_x - 1 + dy)
                    composite[ay, ax] = 255

            elif accent_type == 'stroke':
                # Stroke across middle of L/l
                mid_y = (top_y + bot_y) // 2
                for d in range(-1, 2):
                    sy = mid_y + d
                    sx = mid_x + d
                    if 0 <= sy < h_px and 0 <= sx < w_px:
                        composite[sy, sx] = 255

        # Place composite into atlas at x_cur, y_base
        # Make sure it fits in width
        if x_cur + w_px + 2 >= width:
            x_cur = 4
            y_base += h_px + 4

        arr_a[y_base : y_base + h_px, x_cur : x_cur + w_px] = composite
        
        # New UV coordinates:
        new_u0 = x_cur / float(width)
        new_u1 = (x_cur + w_px) / float(width)
        new_v0 = y_base / float(height)
        new_v1 = (y_base + h_px) / float(height)

        new_glyph_data[code] = {
            'char': ch,
            'uv': (new_u0, new_v0, new_u1, new_v1),
            'donor_idx': donor_idx,
            'w_px': w_px,
            'h_px': h_px,
            'x_pos': x_cur,
            'y_pos': y_base,
            'composite': composite
        }
        x_cur += w_px + 2

    # Save proof image of the modified atlas
    out_proof = proof_dir / f'{font_name}_atlas_with_pl.png'
    Image.fromarray(arr_a, mode='L').save(out_proof)
    print(f"Generated {out_proof} with {len(new_glyph_data)} Polish glyphs!")
    return new_glyph_data, arr_a

# Test on darknessheader_32
specs = ('darknessheader_32', 'Temp/FontCache/darknessheader_32.syn', 'Temp/Temp/FontCache/darknessheader_32.synGlyph_en_f.tga', 512, 256, 111, 184)
data_32, atlas_32 = make_polish_glyphs_for_font(*specs)

# Test on SubtitlesFont
specs_sub = ('SubtitlesFont', 'EE/Menus/Fonts/SubtitlesFont', 'Temp/EE/Menus/Fonts/SubtitlesFontGlyph_en_f.tga', 256, 256, 97, 180)
data_sub, atlas_sub = make_polish_glyphs_for_font(*specs_sub)
