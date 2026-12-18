import struct
import numpy as np
from PIL import Image
from pathlib import Path

stage = Path(r'C:\Users\Trilex\AppData\Local\Darkness2VR\runtime\polish-format-repair-20261029T182143')
b_path = stage / 'extract/B.Font/EE/Menus/Fonts/MenuFont'
b_data = b_path.read_bytes()
codes = list(struct.unpack_from('<99H', b_data, 99*44))

alpha = np.array(Image.open('tools/fonts/proofs/menufont_PERFECT_alpha.png'))
tw, th = 512, 256

for name, ch in [('quote', "'"), ('comma', ','), ('period', '.')]:
    idx = codes.index(ord(ch))
    u0, v0, u1, v1 = struct.unpack_from('<4f', b_data, idx*16)
    x0, x1 = int(round(u0*tw)), int(round(u1*tw))
    y0, y1 = max(0, int(round(v0*th))), int(round(v1*th))
    crop = alpha[y0:y1, x0:x1]
    nz = np.where(crop > 20)
    if len(nz[0]) > 0:
        y_min, y_max = nz[0].min(), nz[0].max()
        x_min, x_max = nz[1].min(), nz[1].max()
        print(f'{name} ({ch}): w={x_max-x_min+1}, h={y_max-y_min+1}')
        mark = crop[y_min:y_max+1, x_min:x_max+1]
        for r in range(mark.shape[0]):
            print('  ' + ''.join('#' if mark[r, c] > 50 else '.' for c in range(mark.shape[1])))
