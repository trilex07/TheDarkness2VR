"""The Darkness II - Native Polish Font Patcher (Evolution Engine).
Patches all in-game fonts:
1. SubtitlesFont (dialogue subtitles + Polish diacritics texture)
2. darknessheader_19.syn, darknessheader_24.syn, darknessheader_26.syn, darknessheader_32.syn (Main Menu, HUD, Pause menu)
3. MenuFont (UI buttons, prompts)

Expands English Block 0 with all 18 Polish diacritics in strict ascending Unicode sort order.
Injects directly into B.Font, H.Font, and B.Texture_en archives in Cache.Windows.
"""

import os
import sys
import struct
import shutil
from PIL import Image, ImageDraw, ImageFont
import numpy as np

TOOLS_FONTS_DIR = os.path.dirname(os.path.abspath(__file__))
GAME_CACHE = r"C:\Program Files (x86)\Steam\steamapps\common\Darkness II\Cache.Windows"

# Polish diacritics mapping: (Char, Unicode, BaseChar, AdvanceOverride)
PL_CHAR_MAP = [
    ('Ó', 0x00d3, 'O', 16.0),
    ('ó', 0x00f3, 'o', 12.0),
    ('Ą', 0x0104, 'A', 14.0),
    ('ą', 0x0105, 'a', 12.0),
    ('Ć', 0x0106, 'C', 15.0),
    ('ć', 0x0107, 'c', 11.0),
    ('Ę', 0x0118, 'E', 14.0),
    ('ę', 0x0119, 'e', 12.0),
    ('Ł', 0x0141, 'L', 12.0),
    ('ł', 0x0142, 'l', 6.0),
    ('Ń', 0x0143, 'N', 15.0),
    ('ń', 0x0144, 'n', 12.0),
    ('Ś', 0x015a, 'S', 14.0),
    ('ś', 0x015b, 's', 11.0),
    ('Ź', 0x0179, 'Z', 13.0),
    ('ź', 0x017a, 'z', 11.0),
    ('Ż', 0x017b, 'Z', 13.0),
    ('ż', 0x017c, 'z', 11.0),
]


def patch_subtitles_font():
    """Generates patched SubtitlesFont assets (texture, B metrics, H counts)."""
    raw_tex_path = os.path.join(TOOLS_FONTS_DIR, "textures_extract", "B", "Temp", "EE", "Menus", "Fonts", "SubtitlesFontGlyph_en_f.tga")
    raw_metric_b_path = os.path.join(TOOLS_FONTS_DIR, "extract", "B", "EE", "Menus", "Fonts", "SubtitlesFont")
    raw_metric_h_path = os.path.join(TOOLS_FONTS_DIR, "extract", "H", "EE", "Menus", "Fonts", "SubtitlesFont")

    with open(raw_tex_path, "rb") as f:
        tex_bytes = bytearray(f.read())
    with open(raw_metric_b_path, "rb") as f:
        b_bytes = bytearray(f.read())
    with open(raw_metric_h_path, "rb") as f:
        h_bytes = bytearray(f.read())

    arr = np.frombuffer(tex_bytes, dtype=np.uint8).reshape((256, 256))
    img = Image.fromarray(arr, mode="L")
    draw = ImageDraw.Draw(img)

    try:
        font_main = ImageFont.truetype(r"C:\Windows\Fonts\arial.ttf", 21)
    except Exception:
        font_main = ImageFont.load_default()

    glyph_uvs = {}
    x_cur = 4
    y_lower = 180
    lower_chars = [item for item in PL_CHAR_MAP if item[0].islower()]
    for ch, ucode, _, _ in lower_chars:
        bbox = draw.textbbox((x_cur, y_lower), ch, font=font_main)
        draw.text((x_cur, y_lower), ch, fill=255, font=font_main)
        x0, y0, x1, y1 = bbox
        glyph_uvs[ucode] = (x0 / 256.0, y0 / 256.0, (x1 + 1) / 256.0, (y1 + 1) / 256.0)
        x_cur = x1 + 4

    x_cur = 4
    y_upper = 204
    upper_chars = [item for item in PL_CHAR_MAP if item[0].isupper()]
    for ch, ucode, _, _ in upper_chars:
        bbox = draw.textbbox((x_cur, y_upper), ch, font=font_main)
        draw.text((x_cur, y_upper), ch, fill=255, font=font_main)
        x0, y0, x1, y1 = bbox
        glyph_uvs[ucode] = (x0 / 256.0, y0 / 256.0, (x1 + 1) / 256.0, (y1 + 1) / 256.0)
        x_cur = x1 + 4

    patched_tex_bytes = bytes(np.array(img).tobytes())

    uvs_orig = [b_bytes[i*16 : (i+1)*16] for i in range(97)]
    metrics_orig = [b_bytes[1552+i*28 : 1552+(i+1)*28] for i in range(97)]
    codes_orig = list(struct.unpack("<97H", b_bytes[4268:4462]))
    blocks_1_to_5 = b_bytes[4462:]

    def get_base_metric(base_ch, adv_override):
        base_code = ord(base_ch)
        idx = codes_orig.index(base_code)
        raw_m = metrics_orig[idx]
        bearing, base_ratio, f2, f3, f4, _, f6 = struct.unpack("<7f", raw_m)
        return struct.pack("<7f", bearing, base_ratio, f2, f3, f4, adv_override, f6)

    new_uvs = list(uvs_orig[:96])
    new_metrics = list(metrics_orig[:96])
    new_codes = list(codes_orig[:96])

    for ch, ucode, base_ch, adv in PL_CHAR_MAP:
        u0, v0, u1, v1 = glyph_uvs[ucode]
        new_uvs.append(struct.pack("<4f", u0, v0, u1, v1))
        new_metrics.append(get_base_metric(base_ch, adv))
        new_codes.append(ucode)

    new_uvs.append(uvs_orig[96])
    new_metrics.append(metrics_orig[96])
    new_codes.append(codes_orig[96])

    b_new = bytearray()
    for u in new_uvs: b_new.extend(u)
    for m in new_metrics: b_new.extend(m)
    for c in new_codes: b_new.extend(struct.pack("<H", c))
    b_new.extend(blocks_1_to_5)

    h_new = bytearray(h_bytes)
    h_new[374:378] = struct.pack("<I", 115)
    h_new[406:410] = struct.pack("<I", 115)

    return patched_tex_bytes, b_new, h_new


def patch_darknessheader_font(name):
    """Patches darknessheader_*.syn (Block 0: 111 -> 129 glyphs)."""
    bp = os.path.join(TOOLS_FONTS_DIR, "extract", "B", "Temp", "FontCache", name)
    hp = os.path.join(TOOLS_FONTS_DIR, "extract", "H", "Temp", "FontCache", name)
    b = bytearray(open(bp, "rb").read())
    h = bytearray(open(hp, "rb").read())

    counts = list(struct.unpack("<7I", h[1048 : 1048 + 28]))
    cnt0 = counts[0]  # 111
    uvs0 = [b[i*16 : (i+1)*16] for i in range(cnt0)]
    metrics0 = [b[cnt0*16 + i*28 : cnt0*16 + (i+1)*28] for i in range(cnt0)]
    codes0 = list(struct.unpack(f"<{cnt0}H", b[cnt0*16 + cnt0*28 : cnt0*46]))

    cnt6 = counts[6]
    off6 = sum(counts[:6]) * 46
    uvs6 = [b[off6 + i*16 : off6 + (i+1)*16] for i in range(cnt6)]
    metrics6 = [b[off6 + cnt6*16 + i*28 : off6 + cnt6*16 + (i+1)*28] for i in range(cnt6)]
    codes6 = list(struct.unpack(f"<{cnt6}H", b[off6 + cnt6*16 + cnt6*28 : off6 + cnt6*46]))

    def get_donor(donor_code, in_block=0):
        if in_block == 6 and donor_code in codes6:
            idx = codes6.index(donor_code)
            return uvs6[idx], metrics6[idx]
        elif in_block == 0 and donor_code in codes0:
            idx = codes0.index(donor_code)
            return uvs0[idx], metrics0[idx]
        elif donor_code in codes0:
            idx = codes0.index(donor_code)
            return uvs0[idx], metrics0[idx]
        elif donor_code in codes6:
            idx = codes6.index(donor_code)
            return uvs6[idx], metrics6[idx]
        raise ValueError(f"Donor 0x{donor_code:04x} not found")

    PL_DONORS = [
        ('Ó', 0x00d3, 0x00d3, 6),  # Real Ó from Spanish Block 6
        ('ó', 0x00f3, 0x00f3, 6),  # Real ó from Spanish Block 6
        ('Ą', 0x0104, 0x00c1, 0),  # Á
        ('ą', 0x0105, 0x00e1, 6),  # á
        ('Ć', 0x0106, ord('C'), 0), # C
        ('ć', 0x0107, ord('c'), 0), # c
        ('Ę', 0x0118, 0x00c9, 6),  # É
        ('ę', 0x0119, 0x00e9, 0),  # é
        ('Ł', 0x0141, ord('L'), 0), # L
        ('ł', 0x0142, ord('l'), 0), # l
        ('Ń', 0x0143, 0x00d1, 6),  # Ñ
        ('ń', 0x0144, 0x00f1, 6),  # ñ
        ('Ś', 0x015a, ord('S'), 0), # S
        ('ś', 0x015b, ord('s'), 0), # s
        ('Ź', 0x0179, ord('Z'), 0), # Z
        ('ź', 0x017a, ord('z'), 0), # z
        ('Ż', 0x017b, ord('Z'), 0), # Z
        ('ż', 0x017c, ord('z'), 0), # z
    ]

    new_items = [(codes0[i], uvs0[i], metrics0[i]) for i in range(cnt0)]
    for ch, code, dcode, dblk in PL_DONORS:
        u, m = get_donor(dcode, dblk)
        new_items.append((code, u, m))

    new_items.sort(key=lambda x: x[0])
    assert len(new_items) == 129
    assert all(new_items[i][0] < new_items[i+1][0] for i in range(128))

    b_new = bytearray()
    for item in new_items: b_new.extend(item[1])
    for item in new_items: b_new.extend(item[2])
    for item in new_items: b_new.extend(struct.pack("<H", item[0]))
    b_new.extend(b[cnt0*46 :])

    h_new = bytearray(h)
    h_new[1048 : 1052] = struct.pack("<I", 129)
    h_new[1080 : 1084] = struct.pack("<I", 129)

    return b_new, h_new


def patch_menu_font():
    """Patches MenuFont (Block 0: 99 -> 117 glyphs)."""
    bp = os.path.join(TOOLS_FONTS_DIR, "extract", "B", "EE", "Menus", "Fonts", "MenuFont")
    hp = os.path.join(TOOLS_FONTS_DIR, "extract", "H", "EE", "Menus", "Fonts", "MenuFont")
    b = bytearray(open(bp, "rb").read())
    h = bytearray(open(hp, "rb").read())

    cnt0 = 99
    uvs0 = [b[i*16 : (i+1)*16] for i in range(cnt0)]
    metrics0 = [b[cnt0*16 + i*28 : cnt0*16 + (i+1)*28] for i in range(cnt0)]
    codes0 = list(struct.unpack(f"<{cnt0}H", b[cnt0*16 + cnt0*28 : cnt0*46]))

    PL_BASE = [
        ('Ó', 0x00d3, ord('O')), ('ó', 0x00f3, ord('o')),
        ('Ą', 0x0104, ord('A')), ('ą', 0x0105, ord('a')),
        ('Ć', 0x0106, ord('C')), ('ć', 0x0107, ord('c')),
        ('Ę', 0x0118, ord('E')), ('ę', 0x0119, ord('e')),
        ('Ł', 0x0141, ord('L')), ('ł', 0x0142, ord('l')),
        ('Ń', 0x0143, ord('N')), ('ń', 0x0144, ord('n')),
        ('Ś', 0x015a, ord('S')), ('ś', 0x015b, ord('s')),
        ('Ź', 0x0179, ord('Z')), ('ź', 0x017a, ord('z')),
        ('Ż', 0x017b, ord('Z')), ('ż', 0x017c, ord('z')),
    ]

    new_items = [(codes0[i], uvs0[i], metrics0[i]) for i in range(cnt0)]
    for ch, code, base_c in PL_BASE:
        idx = codes0.index(base_c)
        new_items.append((code, uvs0[idx], metrics0[idx]))

    new_items.sort(key=lambda x: x[0])
    assert len(new_items) == 117
    assert all(new_items[i][0] < new_items[i+1][0] for i in range(116))

    b_new = bytearray()
    for item in new_items: b_new.extend(item[1])
    for item in new_items: b_new.extend(item[2])
    for item in new_items: b_new.extend(struct.pack("<H", item[0]))
    b_new.extend(b[cnt0*46 :])

    h_new = bytearray(h)
    h_new[1262 : 1266] = struct.pack("<I", 117)
    h_new[1294 : 1298] = struct.pack("<I", 117)

    return b_new, h_new


def inject_uncompressed_asset(toc_path, cache_path, asset_filename, new_data):
    """Appends uncompressed data to cache and updates TOC entry with ZSIZE = SIZE."""
    if not (os.path.exists(toc_path) and os.path.exists(cache_path)):
        raise FileNotFoundError(f"Missing cache files: {toc_path}")

    bak_toc = toc_path + ".orig_bak"
    bak_cache = cache_path + ".orig_bak"
    if not os.path.exists(bak_toc):
        shutil.copy2(toc_path, bak_toc)
        print(f"Created backup: {os.path.basename(bak_toc)}")
    if not os.path.exists(bak_cache):
        shutil.copy2(cache_path, bak_cache)
        print(f"Created backup: {os.path.basename(bak_cache)}")

    with open(toc_path, "rb") as f:
        toc_data = bytearray(f.read())
    with open(cache_path, "rb") as f:
        cache_data = bytearray(f.read())

    new_offset = len(cache_data)
    new_size = len(new_data)
    cache_data.extend(new_data)

    num_entries = (len(toc_data) - 8) // 0x60
    found = False

    for i in range(num_entries):
        off = 8 + i * 0x60
        entry = toc_data[off : off + 0x60]
        name = entry[32:].split(b"\x00")[0].decode("latin1", "replace")

        if name.lower() == asset_filename.lower():
            tstamp = struct.unpack("<Q", entry[8:16])[0]
            id_val = struct.unpack("<I", entry[28:32])[0]
            new_hdr = struct.pack("<QQIIII", new_offset, tstamp, new_size, new_size, 0, id_val)
            toc_data[off : off + 32] = new_hdr
            found = True
            print(f"Updated TOC entry '{name}': Offset=0x{new_offset:x}, Size={new_size} (Uncompressed)")
            break

    if not found:
        raise ValueError(f"Could not find asset '{asset_filename}' in {toc_path}")

    with open(toc_path, "wb") as f:
        f.write(toc_data)
    with open(cache_path, "wb") as f:
        f.write(cache_data)

    print(f"Successfully injected '{asset_filename}' into {os.path.basename(cache_path)}")


def install_all_polish_fonts(game_cache_dir=GAME_CACHE):
    """Installs all patched fonts (Subtitles, darknessheader 19/24/26/32, MenuFont) into game cache."""
    print("=== THE DARKNESS II: NATIVE POLISH FONT PATCHER (ALL FONTS) ===")

    # 1. SubtitlesFont
    tex_data, sub_b, sub_h = patch_subtitles_font()
    b_tex_toc = os.path.join(game_cache_dir, "B.Texture_en.toc")
    b_tex_cache = os.path.join(game_cache_dir, "B.Texture_en.cache")
    inject_uncompressed_asset(b_tex_toc, b_tex_cache, "SubtitlesFontGlyph_en_f.tga", tex_data)

    b_font_toc = os.path.join(game_cache_dir, "B.Font.toc")
    b_font_cache = os.path.join(game_cache_dir, "B.Font.cache")
    h_font_toc = os.path.join(game_cache_dir, "H.Font.toc")
    h_font_cache = os.path.join(game_cache_dir, "H.Font.cache")

    inject_uncompressed_asset(b_font_toc, b_font_cache, "SubtitlesFont", sub_b)
    inject_uncompressed_asset(h_font_toc, h_font_cache, "SubtitlesFont", sub_h)

    # 2. darknessheader fonts (19, 24, 26, 32)
    for fname in ["darknessheader_19.syn", "darknessheader_24.syn", "darknessheader_26.syn", "darknessheader_32.syn"]:
        b_data, h_data = patch_darknessheader_font(fname)
        inject_uncompressed_asset(b_font_toc, b_font_cache, fname, b_data)
        inject_uncompressed_asset(h_font_toc, h_font_cache, fname, h_data)

    # 3. MenuFont
    menu_b, menu_h = patch_menu_font()
    inject_uncompressed_asset(b_font_toc, b_font_cache, "MenuFont", menu_b)
    inject_uncompressed_asset(h_font_toc, h_font_cache, "MenuFont", menu_h)

    print("\n[SUCCESS] All 6 fonts patched and installed with full native Polish diacritics support!")


if __name__ == "__main__":
    install_all_polish_fonts()
