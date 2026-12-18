import struct
import numpy as np

with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\textures_extract\B\Temp\EE\Menus\Fonts\SubtitlesFontGlyph_en_f.tga", "rb") as f:
    raw = f.read()

print("Raw length:", len(raw))
arr = np.frombuffer(raw, dtype=np.uint8)
print("Shape:", arr.shape, "Min:", arr.min(), "Max:", arr.max(), "Non-zero count:", np.count_nonzero(arr))

w, h = 256, 256
file_size = 54 + 1024 + 65536
bmp_hdr = b"BM" + struct.pack("<IHHI", file_size, 0, 0, 54 + 1024)
dib_hdr = struct.pack("<IiiHHIIIIII", 40, w, -h, 1, 8, 0, 65536, 2835, 2835, 256, 256)
palette = b"".join([bytes([i, i, i, 0]) for i in range(256)])

out_bmp = r"C:\Users\Trilex\Darkness2VR\tools\fonts\subtitles_font.bmp"
with open(out_bmp, "wb") as out:
    out.write(bmp_hdr + dib_hdr + palette + raw)

print(f"Saved {out_bmp} successfully!")
