with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\B\Temp\FontCache\Corbel_26.syn", "rb") as f:
    b = f.read()

import struct
shorts = struct.unpack(f"<{len(b)//2}H", b[:len(b) - len(b)%2])
start = 2445

print("Character count in Corbel_26.syn table:")
chars = []
for i in range(start, len(shorts)):
    val = shorts[i]
    if val == 0:
        break
    chars.append(val)

print(f"Found {len(chars)} characters in charmap:")
for idx, c in enumerate(chars):
    ch_str = chr(c) if 32 <= c <= 126 or 160 <= c <= 0x017f else f"0x{c:04x}"
    if c > 126:
        print(f"  Extended [{idx}]: code={c} (0x{c:04x}) '{ch_str}'")
    elif idx % 20 == 0:
        print(f"  ASCII [{idx}]: code={c} '{ch_str}'")
