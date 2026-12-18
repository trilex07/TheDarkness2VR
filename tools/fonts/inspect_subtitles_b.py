import struct

with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\B\EE\Menus\Fonts\SubtitlesFont", "rb") as f:
    data = f.read()

print(f"Total size: {len(data)} bytes")

# Check if there are floats, ints
# First 64 bytes:
# 00 00 00 ba 00 00 00 bc 00 00 c0 3a 00 00 ac 3e ...
# Let's unpack as floats:
floats = []
for i in range(0, min(len(data), 128), 4):
    val = struct.unpack("<f", data[i:i+4])[0]
    floats.append(val)

print("First 32 floats:", floats[:32])

# Check if 27508 is divisible by some struct size:
for sz in range(4, 128, 4):
    if len(data) % sz == 0:
        print(f"Divisible by {sz}: count = {len(data) // sz}")
