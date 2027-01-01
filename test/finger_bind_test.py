"""Run the hand fixture against the installed uncompressed closed-wrist bind pose."""
import os
from pathlib import Path
import re
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(root / "tools"))
import hands_only_asset as stock

def read(cache, prefix):
    _, offset, size, _, _ = stock.toc_entry((cache / (prefix + ".Misc.toc")).read_bytes())
    with (cache / (prefix + ".Misc.cache")).open("rb") as stream:
        stream.seek(offset)
        return stream.read(size)

def header(data):
    # Single compressed header block, validated against the stock asset.
    result = bytearray()
    p = 4
    while p < len(data):
        t = data[p]
        p += 1
        if t < 32:
            result.extend(data[p:p+t+1])
            p += t+1
            continue
        count = t >> 5
        if count == 7:
            count += data[p]
            p += 1
        distance = (t % 32)*256 + data[p] + 1
        p += 1
        for _ in range(count+2):
            result.append(result[-distance])
    stock.require(stock.sha(result) == stock.HEADER_SHA, "Unknown arm header")
    return result

cache = Path(sys.argv[1])
body = read(cache, "B")[:2690]
stock.require(stock.sha(body) == "1d2977ec1ef6edfed264fdb381f4fb04fc485b502e4a894f344b55b0474d02cd",
              "Expected the locally installed raw arm bind matrices")
names = re.findall(rb"GAME_\w+", header(read(cache, "H")))[:42]
with tempfile.NamedTemporaryFile(delete=False) as temp:
    path = Path(temp.name)
try:
    with path.open("wb") as stream:
        for i, name in enumerate(names):
            stream.write(name.ljust(24, b"\0"))
            stream.write(body[2+i*64:66+i*64])
    subprocess.run(["powershell.exe", "-NoProfile", "-File", str(root / "test/build_protected_hands.ps1"),
                    "-GameExe", str(cache.parent / "DarknessII.exe"), "-NativePacker"],
                   check=True, env=dict(os.environ, D2VR_BIND_TEST=str(path)))
finally:
    path.unlink()
