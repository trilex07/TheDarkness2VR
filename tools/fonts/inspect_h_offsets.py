with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\H\EE\Menus\Fonts\SubtitlesFont", "rb") as f:
    h = f.read()

import struct

print("Hex dump around 0x0170:")
print(h[0x160:0x1c0].hex(' '))

ints = struct.unpack("<24I", h[0x160:0x1c0])
for idx, val in enumerate(ints):
    off = 0x160 + idx * 4
    print(f"[{off:04x}] {val} (0x{val:08x})")
