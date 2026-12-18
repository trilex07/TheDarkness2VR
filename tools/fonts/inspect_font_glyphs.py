import struct

with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\H\EE\Menus\Fonts\SubtitlesFont", "rb") as f:
    h_data = f.read()

with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\B\EE\Menus\Fonts\SubtitlesFont", "rb") as f:
    b_data = f.read()

print(f"H size: {len(h_data)}, B size: {len(b_data)}")

# Let's inspect the beginning of B_data:
# 27508 bytes.
# What is 27508?
# Let's see: 27508 = 529 * 52?
# 529 * 52 = 27508! Exactly 529 items of 52 bytes!
# Or 528 items + header?
# Let's check 52 bytes struct:
print("Checking 52 bytes structure:")
for i in range(10):
    chunk = b_data[i*52 : (i+1)*52]
    # Unpack 13 floats or ints:
    floats = struct.unpack("<13f", chunk)
    ints = struct.unpack("<13i", chunk)
    print(f"Item {i}:")
    print("  floats:", [round(x, 4) for x in floats[:6]])
    print("  ints:  ", ints[:6])
