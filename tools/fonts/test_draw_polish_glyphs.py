"""Renders Polish diacritic glyphs onto the Darkness II font texture sheet.
Base font: Arial / Corbel extracted from Darkness II.
"""

from PIL import Image, ImageDraw, ImageFont
import numpy as np
import os
import struct

TEXTURE_IN = r"C:\Users\Trilex\Darkness2VR\tools\fonts\textures_extract\B\Temp\EE\Menus\Fonts\SubtitlesFontGlyph_en_f.tga"
OUT_BMP = r"C:\Users\Trilex\Darkness2VR\tools\fonts\subtitles_font_pl.bmp"

with open(TEXTURE_IN, "rb") as f:
    raw = f.read()

arr = np.frombuffer(raw, dtype=np.uint8).reshape((256, 256))
img = Image.fromarray(arr, mode="L")
draw = ImageDraw.Draw(img)

# Try loading Windows Arial.ttf for pixel-matching diacritics
try:
    font = ImageFont.truetype(r"C:\Windows\Fonts\arial.ttf", 22)
except Exception:
    font = None

print("Font loaded:", font is not None)

# Polish letters to render
PL_LETTERS = "ąćęłńóśźżĄĆĘŁŃÓŚŹŻ"
print("Rendering Polish glyphs into empty texture space (Y=180..220)...")

# We place the 18 Polish glyphs on row Y=180
# 18 glyphs across 256 width -> each glyph has ~14 pixels width
glyph_boxes = {}
x_cursor = 2
y_pos = 180

for ch in PL_LETTERS:
    if font:
        # Get bounding box
        bbox = draw.textbbox((x_cursor, y_pos), ch, font=font)
        draw.text((x_cursor, y_pos), ch, fill=255, font=font)
        w = bbox[2] - bbox[0]
        glyph_boxes[ch] = (x_cursor, y_pos, bbox[2], bbox[3])
        x_cursor = bbox[2] + 2
    else:
        glyph_boxes[ch] = (x_cursor, y_pos, x_cursor + 12, y_pos + 22)
        x_cursor += 14

img.save(OUT_BMP)
print(f"Saved modified Polish font texture to {OUT_BMP} with {len(glyph_boxes)} glyphs rendered!")
for ch, box in glyph_boxes.items():
    print(f"  '{ch}' (0x{ord(ch):04x}): X={box[0]}..{box[2]}, Y={box[1]}..{box[3]}")
