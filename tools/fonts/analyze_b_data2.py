with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\B\EE\Menus\Fonts\SubtitlesFont", "rb") as f:
    b_data = f.read()

import struct

print(f"Total bytes in SubtitlesFont B: {len(b_data)}")

# Let's inspect where float UVs end and other tables begin
# Let's unpack in 4-float chunks
uv_count = 0
for i in range(0, len(b_data), 16):
    if i + 16 > len(b_data):
        break
    floats = struct.unpack("<4f", b_data[i:i+16])
    # UVs are in range -0.1 to 1.1
    if all(-0.1 <= x <= 1.1 for x in floats):
        uv_count += 1
    else:
        print(f"Float UVs end around offset {i} (count={uv_count}). Next data:", b_data[i:i+32].hex(' '))
        break

print("UV count:", uv_count)
print("Bytes of UVs:", uv_count * 16)
rem_start = uv_count * 16
rem_data = b_data[rem_start:]
print("Remaining bytes:", len(rem_data))

# What is in remaining bytes?
# Integers? Shorts?
shorts = struct.unpack(f"<{len(rem_data)//2}h", rem_data[:len(rem_data) - len(rem_data)%2])
print("Sample shorts:", shorts[:40])
print("Min short:", min(shorts), "Max short:", max(shorts))
