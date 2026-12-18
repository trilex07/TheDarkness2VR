"""Tool to build native Polish font assets for The Darkness II.
Encodes genuine diacritic glyphs directly into DXT3 texture atlases,
calculates exact UV coordinates and metrics, and produces visual proofs.
"""
import struct
import numpy as np
from PIL import Image, ImageDraw
from pathlib import Path

# Polish characters in strict Unicode sort order
PL_GLYPH_SPECS = [
    ('Ó', 0x00d3, 'O', 'acute'),
    ('ó', 0x00f3, 'o', 'acute'),
    ('Ą', 0x0104, 'A', 'ogonek'),
    ('ą', 0x0105, 'a', 'ogonek'),
    ('Ć', 0x0106, 'C', 'acute'),
    ('ć', 0x0107, 'c', 'acute'),
    ('Ę', 0x0118, 'E', 'ogonek'),
    ('ę', 0x0119, 'e', 'ogonek'),
    ('Ł', 0x0141, 'L', 'stroke'),
    ('ł', 0x0142, 'l', 'stroke'),
    ('Ń', 0x0143, 'N', 'acute'),
    ('ń', 0x0144, 'n', 'acute'),
    ('Ś', 0x015a, 'S', 'acute'),
    ('ś', 0x015b, 's', 'acute'),
    ('Ź', 0x0179, 'Z', 'acute'),
    ('ź', 0x017a, 'z', 'acute'),
    ('Ż', 0x017b, 'Z', 'dot'),
    ('ż', 0x017c, 'z', 'dot'),
]

def encode_dxt3_block(alpha_4x4, rgb565_color=0xFFFF):
    """Encodes a 4x4 array of alpha values (0..255) into 16 bytes of DXT3."""
    a_bytes = bytearray(8)
    for y in range(4):
        a0 = int(round(alpha_4x4[y, 0] / 17.0))
        a1 = int(round(alpha_4x4[y, 1] / 17.0))
        a2 = int(round(alpha_4x4[y, 2] / 17.0))
        a3 = int(round(alpha_4x4[y, 3] / 17.0))
        a_bytes[y*2] = (min(15, max(0, a1)) << 4) | min(15, max(0, a0))
        a_bytes[y*2 + 1] = (min(15, max(0, a3)) << 4) | min(15, max(0, a2))
    c_bytes = struct.pack('<HHI', rgb565_color, rgb565_color, 0)
    return bytes(a_bytes + c_bytes)

def decode_dxt3_block(block16):
    """Decodes 16 bytes of DXT3 into a 4x4 array of alpha values (0..255)."""
    alpha = np.zeros((4, 4), dtype=np.uint8)
    for y in range(4):
        b0 = block16[y*2]
        b1 = block16[y*2 + 1]
        alpha[y, 0] = (b0 & 0x0F) * 17
        alpha[y, 1] = ((b0 >> 4) & 0x0F) * 17
        alpha[y, 2] = (b1 & 0x0F) * 17
        alpha[y, 3] = ((b1 >> 4) & 0x0F) * 17
    return alpha
