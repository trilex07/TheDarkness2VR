with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\H\EE\Menus\Fonts\SubtitlesFont", "rb") as f:
    h = f.read()

with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\B\EE\Menus\Fonts\SubtitlesFont", "rb") as f:
    b = f.read()

import struct

print("H size:", len(h), "B size:", len(b))

# Let's inspect the non-float section of B:
# Remember from offset 1552 to 27508:
rem = b[1552:]
print("Remaining size in B:", len(rem))

# Look for character codes: ASCII 32 to 126, or Unicode 0x0100+
# Check for 2-byte unsigned shorts or 4-byte ints:
shorts = struct.unpack(f"<{len(rem)//2}H", rem[:len(rem) - len(rem)%2])
# Check how many values match ASCII 32..126
ascii_matches = [i for i, s in enumerate(shorts) if 32 <= s <= 126]
print("ASCII short matches in B remainder:", len(ascii_matches))
if ascii_matches:
    print("First 20 ASCII shorts in B:", [(i, shorts[i], chr(shorts[i])) for i in ascii_matches[:20]])

# Also check H for character mapping
h_shorts = struct.unpack(f"<{len(h)//2}H", h[:len(h) - len(h)%2])
h_ascii = [i for i, s in enumerate(h_shorts) if 32 <= s <= 126]
print("ASCII shorts in H:", len(h_ascii))
