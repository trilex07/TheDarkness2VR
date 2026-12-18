with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\H\EE\Menus\Fonts\SubtitlesFont", "rb") as f:
    h = f.read()

with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\B\EE\Menus\Fonts\SubtitlesFont", "rb") as f:
    b = f.read()

import struct

print("Searching for 97 (0x0061) in H:")
for i in range(0, len(h) - 3):
    val_int = struct.unpack("<I", h[i:i+4])[0]
    val_short = struct.unpack("<H", h[i:i+2])[0]
    if val_int == 97:
        print(f"  H 4-byte int at offset {i} (0x{i:04x})")
    elif val_short == 97:
        print(f"  H 2-byte short at offset {i} (0x{i:04x})")

print("Searching for 97 (0x0061) in B:")
for i in range(0, min(len(b), 500) - 3):
    val_int = struct.unpack("<I", b[i:i+4])[0]
    val_short = struct.unpack("<H", b[i:i+2])[0]
    if val_int == 97:
        print(f"  B 4-byte int at offset {i} (0x{i:04x})")
    elif val_short == 97:
        print(f"  B 2-byte short at offset {i} (0x{i:04x})")
