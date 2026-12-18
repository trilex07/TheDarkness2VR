"""The Darkness II - Native Polish Font Patcher (Evolution Engine).
Generates and injects native Polish diacritics (ą, ć, ę, ł, ń, ó, ś, ź, ż, Ą, Ć, Ę, Ł, Ń, Ó, Ś, Ź, Ż)
directly into the Evolution Engine font texture sheets and character metric tables.

Solves the 14-year-old limitation where Polish fan translations had to strip 'ogonki'.
Uses native Evolution Engine multi-lingual font block expansion (English Block 0: 97 -> 115 glyphs).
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
# Sorted in strict ascending Unicode order:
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


def generate_patched_font_assets():
    """Renders Polish glyphs into SubtitlesFont texture and updates metric/charmap tables."""
    raw_tex_path = os.path.join(TOOLS_FONTS_DIR, "textures_extract", "B", "Temp", "EE", "Menus", "Fonts", "SubtitlesFontGlyph_en_f.tga")
    raw_metric_b_path = os.path.join(TOOLS_FONTS_DIR, "extract", "B", "EE", "Menus", "Fonts", "SubtitlesFont")
    raw_metric_h_path = os.path.join(TOOLS_FONTS_DIR, "extract", "H", "EE", "Menus", "Fonts", "SubtitlesFont")

    if not (os.path.exists(raw_tex_path) and os.path.exists(raw_metric_b_path) and os.path.exists(raw_metric_h_path)):
        raise FileNotFoundError("Raw font assets not found. Run d2_inspect_fonts.py first.")

    with open(raw_tex_path, "rb") as f:
        tex_bytes = bytearray(f.read())
    with open(raw_metric_b_path, "rb") as f:
        b_bytes = bytearray(f.read())
    with open(raw_metric_h_path, "rb") as f:
        h_bytes = bytearray(f.read())

    # 1. Modify Texture Sheet (256x256, 8-bit alpha)
    arr = np.frombuffer(tex_bytes, dtype=np.uint8).reshape((256, 256))
    img = Image.fromarray(arr, mode="L")
    draw = ImageDraw.Draw(img)

    try:
        font_main = ImageFont.truetype(r"C:\Windows\Fonts\arial.ttf", 21)
    except Exception:
        font_main = ImageFont.load_default()

    # Empty bands in SubtitlesFontGlyph_en_f.tga:
    # Lowercase: Y=180..202
    # Uppercase: Y=204..226
    glyph_uvs = {}

    # Lowercase Polish letters
    x_cur = 4
    y_lower = 180
    lower_chars = [item for item in PL_CHAR_MAP if item[0].islower()]
    for ch, ucode, _, _ in lower_chars:
        bbox = draw.textbbox((x_cur, y_lower), ch, font=font_main)
        draw.text((x_cur, y_lower), ch, fill=255, font=font_main)
        x0, y0, x1, y1 = bbox
        glyph_uvs[ucode] = (x0 / 256.0, y0 / 256.0, (x1 + 1) / 256.0, (y1 + 1) / 256.0)
        x_cur = x1 + 4

    # Uppercase Polish letters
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

    # 2. Modify B Metric/Charmap Table
    # Block 0 originally has 97 glyphs:
    # UVs: 0..1552 (97 * 16)
    # Metrics: 1552..4268 (97 * 28)
    # Codes: 4268..4462 (97 * 2)
    # Remaining blocks 1..5: 4462..27508 (23046 bytes)

    uvs_orig = [b_bytes[i*16 : (i+1)*16] for i in range(97)]
    metrics_orig = [b_bytes[1552+i*28 : 1552+(i+1)*28] for i in range(97)]
    codes_orig = list(struct.unpack("<97H", b_bytes[4268:4462]))
    blocks_1_to_5 = b_bytes[4462:]

    # Base char index helper
    def get_base_metric(base_ch, adv_override):
        base_code = ord(base_ch)
        idx = codes_orig.index(base_code)
        raw_m = metrics_orig[idx]
        bearing, base_ratio, f2, f3, f4, _, f6 = struct.unpack("<7f", raw_m)
        return struct.pack("<7f", bearing, base_ratio, f2, f3, f4, adv_override, f6)

    # Insert 18 Polish glyphs before 0x221e (which is at index 96)
    # All 18 Polish codes are in sorted ascending order (0x00d3 to 0x017c)
    # So inserting at index 96 preserves 100% strict monotonic ascending sort!
    new_uvs = list(uvs_orig[:96])
    new_metrics = list(metrics_orig[:96])
    new_codes = list(codes_orig[:96])

    for ch, ucode, base_ch, adv in PL_CHAR_MAP:
        u0, v0, u1, v1 = glyph_uvs[ucode]
        new_uvs.append(struct.pack("<4f", u0, v0, u1, v1))
        new_metrics.append(get_base_metric(base_ch, adv))
        new_codes.append(ucode)

    # Append the last glyph (0x221e infinity)
    new_uvs.append(uvs_orig[96])
    new_metrics.append(metrics_orig[96])
    new_codes.append(codes_orig[96])

    assert len(new_uvs) == 115
    assert len(new_metrics) == 115
    assert len(new_codes) == 115
    assert all(new_codes[i] < new_codes[i+1] for i in range(len(new_codes)-1)), "Codes array must be strictly sorted!"

    # Assemble new B.Font payload
    b_new = bytearray()
    for u in new_uvs:
        b_new.extend(u)
    for m in new_metrics:
        b_new.extend(m)
    for c in new_codes:
        b_new.extend(struct.pack("<H", c))
    b_new.extend(blocks_1_to_5)

    # 3. Modify H.Font Header (Counts for _en: 97 -> 115)
    # H[374] = 115 (glyph count for _en)
    # H[406] = 115 (shadow glyph count for _en)
    h_new = bytearray(h_bytes)
    h_new[374:378] = struct.pack("<I", 115)
    h_new[406:410] = struct.pack("<I", 115)

    out_tex_path = os.path.join(TOOLS_FONTS_DIR, "SubtitlesFontGlyph_en_f.tga.patched")
    out_b_path = os.path.join(TOOLS_FONTS_DIR, "SubtitlesFont.patched")
    out_h_path = os.path.join(TOOLS_FONTS_DIR, "SubtitlesFont_H.patched")

    with open(out_tex_path, "wb") as f:
        f.write(patched_tex_bytes)
    with open(out_b_path, "wb") as f:
        f.write(b_new)
    with open(out_h_path, "wb") as f:
        f.write(h_new)

    print(f"Patched texture ready: {out_tex_path} ({len(patched_tex_bytes)} bytes)")
    print(f"Patched B font ready: {out_b_path} ({len(b_new)} bytes, 115 glyphs)")
    print(f"Patched H font ready: {out_h_path} ({len(h_new)} bytes, counts=115)")
    return out_tex_path, out_b_path, out_h_path


def inject_uncompressed_asset(toc_path, cache_path, asset_filename, new_data):
    """Appends uncompressed data to cache and updates TOC entry with ZSIZE = SIZE."""
    if not (os.path.exists(toc_path) and os.path.exists(cache_path)):
        raise FileNotFoundError(f"Missing cache files: {toc_path}")

    # Backup if not backed up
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

    # Append uncompressed data to cache
    cache_data.extend(new_data)

    # Update TOC entry
    num_entries = (len(toc_data) - 8) // 0x60
    found = False

    for i in range(num_entries):
        off = 8 + i * 0x60
        entry = toc_data[off : off + 0x60]
        name = entry[32:].split(b"\x00")[0].decode("latin1", "replace")

        if name.lower() == asset_filename.lower():
            # Update: OFFSET(8B), TSTAMP(8B), ZSIZE(4B), SIZE(4B), PADDED(4B), ID(4B)
            # When ZSIZE == SIZE, Evolution Engine treats entry as raw uncompressed
            tstamp = struct.unpack("<Q", entry[8:16])[0]
            id_val = struct.unpack("<I", entry[28:32])[0]
            new_hdr = struct.pack("<QQIIII", new_offset, tstamp, new_size, new_size, 0, id_val)
            toc_data[off : off + 32] = new_hdr
            found = True
            print(f"Updated TOC entry '{name}': Offset=0x{new_offset:x}, Size={new_size} (Uncompressed)")
            break

    if not found:
        raise ValueError(f"Could not find asset '{asset_filename}' in {toc_path}")

    # Write back to disk
    with open(toc_path, "wb") as f:
        f.write(toc_data)
    with open(cache_path, "wb") as f:
        f.write(cache_data)

    print(f"Successfully injected '{asset_filename}' into {os.path.basename(cache_path)}")


def install_polish_fonts(game_cache_dir=GAME_CACHE):
    """Generates patched font assets and installs them into game cache."""
    print("=== THE DARKNESS II NATIVE POLISH FONT PATCHER ===")
    tex_patched, b_patched, h_patched = generate_patched_font_assets()

    with open(tex_patched, "rb") as f:
        tex_data = f.read()
    with open(b_patched, "rb") as f:
        b_data = f.read()
    with open(h_patched, "rb") as f:
        h_data = f.read()

    # 1. Inject SubtitlesFontGlyph_en_f.tga into B.Texture_en
    b_tex_toc = os.path.join(game_cache_dir, "B.Texture_en.toc")
    b_tex_cache = os.path.join(game_cache_dir, "B.Texture_en.cache")
    inject_uncompressed_asset(b_tex_toc, b_tex_cache, "SubtitlesFontGlyph_en_f.tga", tex_data)

    # 2. Inject SubtitlesFont into B.Font
    b_font_toc = os.path.join(game_cache_dir, "B.Font.toc")
    b_font_cache = os.path.join(game_cache_dir, "B.Font.cache")
    inject_uncompressed_asset(b_font_toc, b_font_cache, "SubtitlesFont", b_data)

    # 3. Inject SubtitlesFont into H.Font
    h_font_toc = os.path.join(game_cache_dir, "H.Font.toc")
    h_font_cache = os.path.join(game_cache_dir, "H.Font.cache")
    inject_uncompressed_asset(h_font_toc, h_font_cache, "SubtitlesFont", h_data)

    print("\n[SUCCESS] Native Polish font patch installed successfully!")
    print("All 18 Polish diacritics (ą, ć, ę, ł, ń, ó, ś, ź, ż, Ą, Ć, Ę, Ł, Ń, Ó, Ś, Ź, Ż) are now active in the Evolution Engine.")


if __name__ == "__main__":
    install_polish_fonts()
