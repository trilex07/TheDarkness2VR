with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\B\Temp\FontCache\Corbel_26.syn", "rb") as f:
    b = f.read()

import struct, unicodedata
shorts = struct.unpack(f"<{len(b)//2}H", b[:len(b) - len(b)%2])
start = 2445

chars = []
for i in range(start, len(shorts)):
    val = shorts[i]
    if val == 0:
        break
    chars.append(val)

print(f"Total {len(chars)} characters in Corbel_26.syn:")
for idx, c in enumerate(chars):
    if c > 126:
        name = unicodedata.name(chr(c), "UNKNOWN")
        print(f"  [{idx:03d}] 0x{c:04x} ({c}): {name}")
