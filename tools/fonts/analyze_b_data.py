with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\B\EE\Menus\Fonts\SubtitlesFont", "rb") as f:
    b_data = f.read()

import struct

# How many entries of (u0, v0, u1, v1)?
# Let's see:
count = 0
for i in range(0, len(b_data) - 15, 16):
    u0, v0, u1, v1 = struct.unpack("<4f", b_data[i:i+16])
    if abs(v0 - (-0.0078125)) < 0.0001 and abs(v1 - 0.3359375) < 0.0001:
        count += 1
    else:
        print(f"Non-matching at offset {i} (item {count}):", u0, v0, u1, v1)
        break

print(f"Total matching (u0, v0, u1, v1) entries: {count}")
print(f"Remaining bytes after: {len(b_data) - (count * 16)}")
