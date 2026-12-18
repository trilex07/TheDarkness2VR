import os, shutil, subprocess

QUICKBMS = r"C:\Users\Trilex\Darkness2VR\tools\quickbms\quickbms.exe"
BMS_SCRIPT = r"C:\Users\Trilex\Darkness2VR\tools\darkness2.bms"

TEST_DIR = r"C:\Users\Trilex\Darkness2VR\tools\fonts\test_reimport"
os.makedirs(TEST_DIR, exist_ok=True)

SRC_DIR = r"C:\Program Files (x86)\Steam\steamapps\common\Darkness II\Cache.Windows"

# Copy B.Texture_en.toc and B.Texture_en.cache
shutil.copy2(os.path.join(SRC_DIR, "B.Texture_en.toc"), os.path.join(TEST_DIR, "B.Texture_en.toc"))
shutil.copy2(os.path.join(SRC_DIR, "B.Texture_en.cache"), os.path.join(TEST_DIR, "B.Texture_en.cache"))

# Test reimporting extracted folder
extract_folder = r"C:\Users\Trilex\Darkness2VR\tools\fonts\textures_extract\B"

print("Testing QuickBMS reimport (-w -r)...")
cmd = [QUICKBMS, "-w", "-r", "-r", "-Y", BMS_SCRIPT, os.path.join(TEST_DIR, "B.Texture_en.toc"), extract_folder]
res = subprocess.run(cmd, input="y\n\n\n\n", capture_output=True, text=True)
print("Exit code:", res.returncode)
print("Stdout:\n", res.stdout[-1500:] if len(res.stdout) > 1500 else res.stdout)
if res.stderr:
    print("Stderr:\n", res.stderr)
