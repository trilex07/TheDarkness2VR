with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\B\EE\Menus\Fonts\SubtitlesFont", "rb") as f:
    b = f.read()

import struct

# Short index 1358 in rem (offset 1552):
off = 1552 + 1358 * 2
print(f"Offset in B: {off} (0x{off:04x})")

# Unpack 128 shorts from off
chars = struct.unpack("<128H", b[off : off + 256])
print("Characters starting at offset:")
for idx, ch in enumerate(chars):
    char_str = chr(ch) if 32 <= ch <= 126 else f"0x{ch:04x}"
    print(f"  [{idx:02d}] code={ch} ({char_str})")
