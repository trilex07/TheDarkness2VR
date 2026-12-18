with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\H\Temp\FontCache\Corbel_26.syn", "rb") as f:
    h = f.read()

with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\B\Temp\FontCache\Corbel_26.syn", "rb") as f:
    b = f.read()

print(f"Corbel_26.syn H size: {len(h)}, B size: {len(b)}")

# Read strings from H
import string
s = []
curr = []
for byte in h:
    if chr(byte) in string.printable and byte >= 32:
        curr.append(chr(byte))
    else:
        if len(curr) >= 3:
            s.append(''.join(curr))
        curr = []
print("Strings in H:", s)

# Inspect B
import struct
shorts = struct.unpack(f"<{len(b)//2}H", b[:len(b) - len(b)%2])
# Check for ASCII character sequence:
for i in range(len(shorts) - 10):
    if shorts[i] == 32 and shorts[i+1] == 33 and shorts[i+2] == 34:
        print(f"Found ASCII sequence at short index {i} (byte offset {i*2})")
        print("Sequence:", [(j, shorts[i+j], chr(shorts[i+j]) if 32 <= shorts[i+j] <= 126 else shorts[i+j]) for j in range(30)])
        break
