from PIL import Image
import numpy as np

# Load BMP
img = Image.open(r"C:\Users\Trilex\Darkness2VR\tools\fonts\subtitles_font.bmp")
arr = np.array(img)
print(f"Image shape: {arr.shape}, mode: {img.mode}")

# Find connected components / bounding boxes of letters
# Let's see rows
row_proj = np.sum(arr > 30, axis=1)
rows = np.where(row_proj > 0)[0]
print(f"Non-empty rows count: {len(rows)}")

# Find distinct row bands
bands = []
in_band = False
start = 0
for y, val in enumerate(row_proj):
    if val > 0 and not in_band:
        in_band = True
        start = y
    elif val == 0 and in_band:
        in_band = False
        bands.append((start, y))
if in_band:
    bands.append((start, len(row_proj)))

print(f"Detected {len(bands)} vertical text bands:")
for i, (y0, y1) in enumerate(bands):
    col_proj = np.sum(arr[y0:y1, :] > 30, axis=0)
    non_zero_cols = np.count_nonzero(col_proj)
    print(f"  Band {i}: Y={y0}..{y1} (height={y1-y0}), width={non_zero_cols}")
