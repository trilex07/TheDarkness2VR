with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\textures_extract\H\Temp\EE\Menus\Fonts\SubtitlesFontGlyph_en_f.tga", "rb") as f:
    data = f.read()

import struct

# Print strings and their offsets
pos = 0
while pos < len(data):
    if data[pos] >= 32 and data[pos] <= 126:
        end = pos
        while end < len(data) and data[end] >= 32 and data[end] <= 126:
            end += 1
        if end - pos >= 3:
            print(f"[{pos:03x}] Str: {data[pos:end].decode('ascii')}")
            pos = end
            continue
    pos += 1

print("\nLast 64 bytes:")
print(data[-64:].hex(' '))
shorts = struct.unpack(f"<{len(data[-64:])//2}H", data[-64:])
print("Shorts:", shorts)
