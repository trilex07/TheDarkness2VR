import struct

with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\textures_extract\H\Temp\EE\Menus\Fonts\SubtitlesFontGlyph_en_f.tga", "rb") as f:
    data = f.read()

print("H texture header size:", len(data))
# Unpack ints/shorts from header
ints = struct.unpack(f"<{len(data)//4}I", data[:len(data) - (len(data)%4)])
for i, val in enumerate(ints[:20]):
    print(f"[{i*4:02x}] {val} (0x{val:08x})")
