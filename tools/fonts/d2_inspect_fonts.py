"""Extracts and inspects Darkness II font assets from H.Font and B.Font.
"""

import os
import subprocess
import glob

QUICKBMS = r"C:\Users\Trilex\Darkness2VR\tools\quickbms\quickbms.exe"
BMS_SCRIPT = r"C:\Users\Trilex\Darkness2VR\tools\darkness2.bms"
GAME_CACHE = r"C:\Program Files (x86)\Steam\steamapps\common\Darkness II\Cache.Windows"

OUT_DIR = r"C:\Users\Trilex\Darkness2VR\tools\fonts\extract"
os.makedirs(OUT_DIR, exist_ok=True)

def extract_fonts():
    for part in ["H", "B"]:
        toc = os.path.join(GAME_CACHE, f"{part}.Font.toc")
        out_sub = os.path.join(OUT_DIR, part)
        os.makedirs(out_sub, exist_ok=True)
        for pattern in ["*EE\\Menus\\Fonts*", "*Temp\\FontCache*"]:
            print(f"Extracting {part}.Font with filter {pattern}...")
            cmd = [QUICKBMS, "-o", "-Y", "-f", pattern, BMS_SCRIPT, toc, out_sub]
            subprocess.run(cmd, capture_output=True)

    extracted = glob.glob(os.path.join(OUT_DIR, "**", "*"), recursive=True)
    files = [f for f in extracted if os.path.isfile(f)]
    print(f"Extracted {len(files)} font files.")
    for f in sorted(files):
        print(f"  {os.path.relpath(f, OUT_DIR)} ({os.path.getsize(f)} bytes)")

if __name__ == "__main__":
    extract_fonts()
