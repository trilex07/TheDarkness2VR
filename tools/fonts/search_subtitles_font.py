import os, glob, subprocess

QUICKBMS = r"C:\Users\Trilex\Darkness2VR\tools\quickbms\quickbms.exe"
BMS_SCRIPT = r"C:\Users\Trilex\Darkness2VR\tools\darkness2.bms"
GAME_CACHE = r"C:\Program Files (x86)\Steam\steamapps\common\Darkness II\Cache.Windows"

tocs = glob.glob(os.path.join(GAME_CACHE, "*.toc"))
for toc in tocs:
    cmd = [QUICKBMS, "-l", "-f", "*SubtitlesFont*", BMS_SCRIPT, toc]
    res = subprocess.run(cmd, capture_output=True, text=True)
    matches = [line for line in res.stdout.splitlines() if "SubtitlesFont" in line and not line.startswith("-")]
    if matches:
        print(f"=== {os.path.basename(toc)} ===")
        for m in matches:
            print(" ", m.strip())
