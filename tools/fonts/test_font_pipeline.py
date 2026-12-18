"""Test compositing Polish diacritics onto Darkness II fonts.
"""
import struct
import numpy as np
from PIL import Image, ImageDraw, ImageFont
from pathlib import Path

stage = Path(r'C:\Users\Trilex\AppData\Local\Darkness2VR\runtime\polish-format-repair-20261029T182143')
proof_dir = Path(r'C:\Users\Trilex\Darkness2VR\tools\fonts\proofs')
proof_dir.mkdir(parents=True, exist_ok=True)

from d2_polish_font_builder import PL_GLYPH_SPECS, encode_dxt3_block, decode_dxt3_block

def decode_dxt3_texture(raw, width, height):
    bx_cnt = width // 4
    by_cnt = height // 4
    alpha = np.zeros((height, width), dtype=np.uint8)
    color = np.zeros((height, width, 3), dtype=np.uint8)
    
    def rgb565(c):
        return [((c >> 11) & 0x1F) * 255 // 31, ((c >> 5) & 0x3F) * 255 // 63, (c & 0x1F) * 255 // 31]
        
    for by in range(by_cnt):
        for bx in range(bx_cnt):
            b_idx = by * bx_cnt + bx
            block = raw[b_idx*16 : (b_idx+1)*16]
            a_data, c_data = block[:8], block[8:]
            for y in range(4):
                b0, b1 = a_data[y*2], a_data[y*2 + 1]
                alpha[by*4 + y, bx*4 + 0] = (b0 & 0x0F) * 17
                alpha[by*4 + y, bx*4 + 1] = ((b0 >> 4) & 0x0F) * 17
                alpha[by*4 + y, bx*4 + 2] = (b1 & 0x0F) * 17
                alpha[by*4 + y, bx*4 + 3] = ((b1 >> 4) & 0x0F) * 17
            c0, c1 = struct.unpack_from('<HH', c_data, 0)
            table = [rgb565(c0), rgb565(c1)]
            if c0 > c1:
                table.append([(2*table[0][i] + table[1][i])//3 for i in range(3)])
                table.append([(table[0][i] + 2*table[1][i])//3 for i in range(3)])
            else:
                table.append([(table[0][i] + table[1][i])//2 for i in range(3)])
                table.append([0, 0, 0])
            indices = struct.unpack_from('<I', c_data, 4)[0]
            for y in range(4):
                for x in range(4):
                    idx = (indices >> ((y*4 + x)*2)) & 3
                    color[by*4 + y, bx*4 + x] = table[idx]
    return alpha, color

def encode_dxt3_texture(alpha, color_rgb565, orig_raw):
    height, width = alpha.shape
    bx_cnt = width // 4
    by_cnt = height // 4
    out = bytearray(orig_raw)
    for by in range(by_cnt):
        for bx in range(bx_cnt):
            b_idx = by * bx_cnt + bx
            sub_a = alpha[by*4:(by+1)*4, bx*4:(bx+1)*4]
            # Only encode if this block has non-zero alpha or changed
            if np.any(sub_a > 0):
                block = encode_dxt3_block(sub_a, color_rgb565)
                out[b_idx*16 : (b_idx+1)*16] = block
    return bytes(out)

print("Decode/encode routines defined successfully!")
