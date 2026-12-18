with open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract\B\EE\Menus\Fonts\SubtitlesFont", "rb") as f:
    b = f.read()

import struct

# Table of 97 codes starts at offset 4268:
off_codes = 4268
codes = struct.unpack("<97H", b[off_codes : off_codes + 97*2])

# Table of 97 UVs starts at offset 0:
uvs = [struct.unpack("<4f", b[i*16 : (i+1)*16]) for i in range(97)]

# The 18 symbols we can replace:
candidate_symbols = ['#', '$', '%', '*', '+', '<', '=', '>', '@', '[', '\\', ']', '^', '_', '`', '{', '|', '}']

print(f"Finding UVs for candidate symbols:")
for sym in candidate_symbols:
    code = ord(sym)
    idx = codes.index(code)
    u0, v0, u1, v1 = uvs[idx]
    # Convert UV to 256x256 pixel coordinates:
    x0 = round(u0 * 256)
    y0 = round(v0 * 256)
    x1 = round(u1 * 256)
    y1 = round(v1 * 256)
    print(f"Sym '{sym}' (code {code}): idx={idx}, UV=({u0:.3f}, {v0:.3f}, {u1:.3f}, {v1:.3f}) -> Pixels: X={x0}..{x1} (w={x1-x0}), Y={y0}..{y1} (h={y1-y0})")
