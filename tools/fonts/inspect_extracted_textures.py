import os, glob

base = r"C:\Users\Trilex\Darkness2VR\tools\fonts\textures_extract"
files = [f for f in glob.glob(os.path.join(base, "**", "*.*"), recursive=True) if os.path.isfile(f)]
for p in sorted(files):
    sz = os.path.getsize(p)
    rel = os.path.relpath(p, base)
    with open(p, "rb") as f:
        hdr = f.read(32)
    print(f"{rel} ({sz} bytes) -> hex: {hdr[:16].hex(' ')}")
