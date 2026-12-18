import os, subprocess

QUICKBMS = r"C:\Users\Trilex\Darkness2VR\tools\quickbms\quickbms.exe"
BMS_SCRIPT = r"C:\Users\Trilex\Darkness2VR\tools\darkness2.bms"
GAME_CACHE = r"C:\Program Files (x86)\Steam\steamapps\common\Darkness II\Cache.Windows"

OUT_DIR = r"C:\Users\Trilex\Darkness2VR\tools\fonts\textures_extract"
os.makedirs(OUT_DIR, exist_ok=True)

for part in ["H", "B"]:
    toc = os.path.join(GAME_CACHE, f"{part}.Texture_en.toc")
    out_sub = os.path.join(OUT_DIR, part)
    os.makedirs(out_sub, exist_ok=True)
    cmd = [QUICKBMS, "-o", "-Y", BMS_SCRIPT, toc, out_sub]
    subprocess.run(cmd, capture_output=True)

print("Extracted Texture_en files.")
