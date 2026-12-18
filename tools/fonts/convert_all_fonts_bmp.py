import os, glob, struct
import numpy as np

base = r"C:\Users\Trilex\Darkness2VR\tools\fonts\textures_extract\B"
out_dir = r"C:\Users\Trilex\Darkness2VR\tools\fonts\bmp_view"
os.makedirs(out_dir, exist_ok=True)

files = glob.glob(os.path.join(base, "**", "*_f.tga"), recursive=True)
for p in files:
    sz = os.path.getsize(p)
    if sz not in [16384, 32768, 65536, 131072, 262144]:
        continue
    
    # Dimensions:
    dim_map = {
        16384: (128, 128),
        32768: (256, 128),
        65536: (256, 256),
        131072: (512, 256),
        262144: (512, 512)
    }
    w, h = dim_map[sz]
    
    with open(p, "rb") as f:
        raw = f.read()
        
    file_size = 54 + 1024 + sz
    bmp_hdr = b"BM" + struct.pack("<IHHI", file_size, 0, 0, 54 + 1024)
    dib_hdr = struct.pack("<IiiHHIIIIII", 40, w, -h, 1, 8, 0, sz, 2835, 2835, 256, 256)
    palette = b"".join([bytes([i, i, i, 0]) for i in range(256)])
    
    name = os.path.basename(p).replace("_f.tga", ".bmp")
    out_path = os.path.join(out_dir, name)
    with open(out_path, "wb") as out:
        out.write(bmp_hdr + dib_hdr + palette + raw)
        
    print(f"Exported {name} ({w}x{h})")
