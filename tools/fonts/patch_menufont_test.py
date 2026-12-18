import struct
import numpy as np
from PIL import Image, ImageDraw
from pathlib import Path

stage = Path(r'C:\Users\Trilex\AppData\Local\Darkness2VR\runtime\polish-format-repair-20261029T182143')
proof_dir = Path(r'C:\Users\Trilex\Darkness2VR\tools\fonts\proofs')
proof_dir.mkdir(parents=True, exist_ok=True)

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

# Load MenuFont
b_path = stage / 'extract/B.Font/EE/Menus/Fonts/MenuFont'
h_path = stage / 'extract/H.Font/EE/Menus/Fonts/MenuFont'
tex_path = stage / 'extract/B.Texture_en/Temp/EE/Menus/Fonts/MenuFontGlyph_en_f.tga'

b_data = bytearray(b_path.read_bytes())
h_data = bytearray(h_path.read_bytes())
raw_tex = bytearray(tex_path.read_bytes())

count = 99
tw, th = 512, 256
codes = list(struct.unpack_from(f'<{count}H', b_data, count*44))

# Decode DXT3
bx_cnt = tw // 4
by_cnt = th // 4
alpha = np.zeros((th, tw), dtype=np.uint8)
for by in range(by_cnt):
    for bx in range(bx_cnt):
        b_idx = by * bx_cnt + bx
        a_data = raw_tex[b_idx*16 : b_idx*16 + 8]
        for y in range(4):
            b0 = a_data[y*2]
            b1 = a_data[y*2 + 1]
            alpha[by*4 + y, bx*4 + 0] = (b0 & 0x0F) * 17
            alpha[by*4 + y, bx*4 + 1] = ((b0 >> 4) & 0x0F) * 17
            alpha[by*4 + y, bx*4 + 2] = (b1 & 0x0F) * 17
            alpha[by*4 + y, bx*4 + 3] = ((b1 >> 4) & 0x0F) * 17

# Extract accent donors from MenuFont itself
# Single quote ' (code 39)
idx_quote = codes.index(39)
qu0, qv0, qu1, qv1 = struct.unpack_from('<4f', b_data, idx_quote*16)
qx0, qx1 = int(round(qu0*tw)), int(round(qu1*tw))
qy0, qy1 = max(0, int(round(qv0*th))), int(round(qv1*th))
quote_crop = alpha[qy0:qy1, qx0:qx1]
q_nz = np.where(quote_crop > 30)
if len(q_nz[0]) > 0:
    acute_patch = quote_crop[q_nz[0].min():q_nz[0].max()+1, q_nz[1].min():q_nz[1].max()+1].copy()
else:
    acute_patch = np.array([[0, 255], [255, 0]], dtype=np.uint8)

# Comma , (code 44)
idx_comma = codes.index(44)
cu0, cv0, cu1, cv1 = struct.unpack_from('<4f', b_data, idx_comma*16)
cx0, cx1 = int(round(cu0*tw)), int(round(cu1*tw))
cy0, cy1 = max(0, int(round(cv0*th))), int(round(cv1*th))
comma_crop = alpha[cy0:cy1, cx0:cx1]
c_nz = np.where(comma_crop > 30)
if len(c_nz[0]) > 0:
    comma_patch = comma_crop[c_nz[0].min():c_nz[0].max()+1, c_nz[1].min():c_nz[1].max()+1].copy()
else:
    comma_patch = np.array([[255, 0], [0, 255]], dtype=np.uint8)

# Period . (code 46)
idx_dot = codes.index(46)
du0, dv0, du1, dv1 = struct.unpack_from('<4f', b_data, idx_dot*16)
dx0, dx1 = int(round(du0*tw)), int(round(du1*tw))
dy0, dy1 = max(0, int(round(dv0*th))), int(round(dv1*th))
dot_crop = alpha[dy0:dy1, dx0:dx1]
d_nz = np.where(dot_crop > 30)
if len(d_nz[0]) > 0:
    dot_patch = dot_crop[d_nz[0].min():d_nz[0].max()+1, d_nz[1].min():d_nz[1].max()+1].copy()
else:
    dot_patch = np.array([[255, 255], [255, 255]], dtype=np.uint8)

print(f"Accent donors: acute {acute_patch.shape}, comma {comma_patch.shape}, dot {dot_patch.shape}")

# Row 2 destination: Y = 170..256 (height 86 px)
# Align y_start to multiple of 4
y_dest = 170
h_dest = 86
x_cursor = 8

new_uvs = {}
new_metrics = {}
rendered_glyphs = {}

for ch, code, donor, accent in PL_LETTERS:
    d_idx = codes.index(ord(donor))
    du0, dv0, du1, dv1 = struct.unpack_from('<4f', b_data, d_idx*16)
    dm = struct.unpack_from('<7f', b_data, count*16 + d_idx*28)
    
    dx0, dx1 = int(round(du0*tw)), int(round(du1*tw))
    dy0, dy1 = max(0, int(round(dv0*th))), int(round(dv1*th))
    dw = dx1 - dx0
    dh = dy1 - dy0
    
    donor_slice = alpha[dy0:dy1, dx0:dx1].copy()
    
    # Extra width padding if needed for right-protruding accents
    extra_w = 4 if accent in ('ogonek', 'stroke', 'acute') else 2
    target_w = dw + extra_w
    # Align target_w to 4 px for DXT3 blocks
    target_w = ((target_w + 3) // 4) * 4
    
    composite = np.zeros((h_dest, target_w), dtype=np.uint8)
    
    # Position base letter inside composite
    # For lowercase or uppercase, maintain baseline
    # Find ink bounds in donor_slice
    d_nz = np.where(donor_slice > 25)
    if len(d_nz[0]) > 0:
        top_y = d_nz[0].min()
        bot_y = d_nz[0].max()
        left_x = d_nz[1].min()
        right_x = d_nz[1].max()
        
        # If uppercase and acute/dot: shift donor down by 4 pixels to leave headroom
        y_offset = 0
        if donor.isupper() and accent in ('acute', 'dot'):
            y_offset = 6
        elif donor.isupper() and accent == 'ogonek':
            y_offset = 0
            
        copy_h = min(dh, h_dest - y_offset)
        composite[y_offset : y_offset + copy_h, :dw] = donor_slice[:copy_h, :]
        
        # Now composite the accent!
        if accent == 'acute':
            # Place acute patch above mid_x
            mid_x = (left_x + right_x) // 2
            pw, ph = acute_patch.shape[1], acute_patch.shape[0]
            ax = max(0, min(target_w - pw, mid_x - pw//2 + 1))
            ay = max(0, y_offset + top_y - ph - 1)
            composite[ay:ay+ph, ax:ax+pw] = np.maximum(composite[ay:ay+ph, ax:ax+pw], acute_patch)
            
        elif accent == 'dot':
            mid_x = (left_x + right_x) // 2
            pw, ph = dot_patch.shape[1], dot_patch.shape[0]
            ax = max(0, min(target_w - pw, mid_x - pw//2))
            ay = max(0, y_offset + top_y - ph - 2)
            composite[ay:ay+ph, ax:ax+pw] = np.maximum(composite[ay:ay+ph, ax:ax+pw], dot_patch)
            
        elif accent == 'ogonek':
            # Ogonek below right leg of A or E/e/a
            pw, ph = comma_patch.shape[1], comma_patch.shape[0]
            ax = max(0, min(target_w - pw, right_x - 1))
            ay = min(h_dest - ph, y_offset + bot_y - 1)
            composite[ay:ay+ph, ax:ax+pw] = np.maximum(composite[ay:ay+ph, ax:ax+pw], comma_patch)
            
        elif accent == 'stroke':
            # Diagonal stroke across L/l
            mid_y = y_offset + (top_y + bot_y) // 2
            mid_x = (left_x + right_x) // 2
            # Draw 3-4 px stroke from bottom-left to top-right
            for d in range(-2, 3):
                sy = mid_y - d
                sx = mid_x + d
                if 0 <= sy < h_dest and 0 <= sx < target_w:
                    composite[sy, sx] = 255
                    if sx + 1 < target_w: composite[sy, sx+1] = 200
    
    # Place composite into atlas at (x_cursor, y_dest)
    alpha[y_dest : y_dest + h_dest, x_cursor : x_cursor + target_w] = composite
    
    # Calculate UV
    u0 = x_cursor / float(tw)
    u1 = (x_cursor + target_w) / float(tw)
    v0 = y_dest / float(th)
    v1 = (y_dest + h_dest) / float(th)
    
    new_uvs[code] = (u0, v0, u1, v1)
    # Metrics: copy donor metrics, slightly adjust advance if target_w > dw
    bearing, base_ratio, s_x, s_y, u4, adv, u6 = dm
    new_adv = adv + (target_w - dw) * 0.5 if extra_w > 0 else adv
    new_metrics[code] = (bearing, base_ratio, s_x, s_y, u4, new_adv, u6)
    
    rendered_glyphs[ch] = composite
    x_cursor += target_w + 4

print(f"Placed 18 Polish glyphs from X=8 to X={x_cursor} in MenuFont (width={tw})!")

# Create preview image of all 18 rendered glyphs
proof_row = np.zeros((h_dest, len(PL_LETTERS) * 32), dtype=np.uint8)
px = 0
for ch, _, _, _ in PL_LETTERS:
    c = rendered_glyphs[ch]
    proof_row[:, px : px + c.shape[1]] = c
    px += c.shape[1] + 6

Image.fromarray(proof_row, mode='L').save(proof_dir / 'MenuFont_18_polish_glyphs.png')
print(f"Saved {proof_dir / 'MenuFont_18_polish_glyphs.png'}!")

# Now create sample word proof images!
def render_word(word, all_uvs, all_metrics, all_codes, atlas_alpha):
    # Calculate total word width
    word_advs = []
    crops = []
    for char in word:
        code = ord(char)
        if code in all_codes:
            idx = all_codes.index(code)
            u0, v0, u1, v1 = all_uvs[idx]
            adv = all_metrics[idx][5]
            x0, x1 = int(round(u0*tw)), int(round(u1*tw))
            y0, y1 = max(0, int(round(v0*th))), int(round(v1*th))
            crop = atlas_alpha[y0:y1, x0:x1]
            crops.append((crop, adv))
        else:
            crops.append((np.zeros((86, 12), dtype=np.uint8), 12.0))
            
    tot_w = int(sum(c[1] for c in crops)) + 20
    out_img = np.zeros((86, tot_w), dtype=np.uint8)
    cur_x = 4
    for crop, adv in crops:
        cw = min(crop.shape[1], tot_w - cur_x)
        if cw > 0:
            out_img[:crop.shape[0], cur_x : cur_x + cw] = np.maximum(out_img[:crop.shape[0], cur_x : cur_x + cw], crop[:, :cw])
        cur_x += int(adv)
    return out_img

# Collect all UVs, metrics, codes
all_uvs = []
all_metrics = []
all_codes = []
for i in range(count):
    all_uvs.append(struct.unpack_from('<4f', b_data, i*16))
    all_metrics.append(struct.unpack_from('<7f', b_data, count*16 + i*28))
    all_codes.append(codes[i])

for ch, code, _, _ in PL_LETTERS:
    all_uvs.append(new_uvs[code])
    all_metrics.append(new_metrics[code])
    all_codes.append(code)

# Sort strictly by code
combined = sorted(zip(all_codes, all_uvs, all_metrics), key=lambda x: x[0])
sorted_codes = [c[0] for c in combined]
sorted_uvs = [c[1] for c in combined]
sorted_metrics = [c[2] for c in combined]

words = [
    ('Menu_TWORCY', 'TWÓRCY'),
    ('Menu_ZAWARTOŚĆ', 'ZAWARTOŚĆ DO POBRANIA'),
    ('Menu_WYJŚCIE', 'WYJŚCIE'),
    ('Menu_OPCJE', 'OPCJE'),
    ('Menu_DŻEKI', 'DŻEKI, UŻYJ MNIE!'),
]

for w_name, w_text in words:
    w_img = render_word(w_text, sorted_uvs, sorted_metrics, sorted_codes, alpha)
    Image.fromarray(w_img, mode='L').save(proof_dir / f'{w_name}.png')
    print(f"Saved proof {proof_dir / f'{w_name}.png'} for '{w_text}'")

print("All MenuFont tests completed successfully!")
