"""Darkness II Audio Extraction & Decoding Tool.
Assembles raw Evolution Engine audio assets (H, B, F caches) into valid xWMA and decodes to WAV.
Outputs 24 kHz mono reference WAVs ready for Pocket-TTS voice cloning.
"""

import os
import sys
import glob
import struct
import subprocess
import shutil

QUICKBMS = r"C:\Users\Trilex\Darkness2VR\tools\quickbms\quickbms.exe"
BMS_SCRIPT = r"C:\Users\Trilex\Darkness2VR\tools\darkness2.bms"
GAME_CACHE = r"C:\Program Files (x86)\Steam\steamapps\common\Darkness II\Cache.Windows"
FFMPEG = r"C:\Users\Trilex\AppData\Local\Microsoft\WinGet\Packages\Gyan.FFmpeg_Microsoft.Winget.Source_8wekyb3d8bbwe\ffmpeg-9.0.2-full_build\bin\ffmpeg.exe"

OUTPUT_BASE = r"C:\Users\Trilex\Darkness2VR\audio\polish"
REF_DIR = os.path.join(OUTPUT_BASE, "story_en_reference")
TEMP_DIR = os.path.join(OUTPUT_BASE, "_temp_raw_extract")

os.makedirs(REF_DIR, exist_ok=True)
os.makedirs(TEMP_DIR, exist_ok=True)


def extract_raw_audio(filter_wildcard="*SPDialog*"):
    """Extracts raw files from H, B, and F Misc_en caches using quickbms."""
    for part in ["H", "B", "F"]:
        toc = os.path.join(GAME_CACHE, f"{part}.Misc_en.toc")
        out_sub = os.path.join(TEMP_DIR, part)
        os.makedirs(out_sub, exist_ok=True)
        print(f"Extracting {part}.Misc_en with filter {filter_wildcard}...")
        cmd = [QUICKBMS, "-o", "-Y", "-f", filter_wildcard, BMS_SCRIPT, toc, out_sub]
        subprocess.run(cmd, check=True)


def parse_h_fmt(h_data):
    """Extracts exact xWMA format parameters from Evolution Engine H chunk."""
    for r in [44100, 22050, 32000, 48000]:
        idx = h_data.find(struct.pack("<I", r))
        if idx != -1:
            rate = r
            bits = h_data[idx + 4]
            ch = h_data[idx + 5]
            avg_bytes, block_align = struct.unpack("<II", h_data[idx + 10 : idx + 18])
            return ch, rate, avg_bytes, block_align, bits
    return 1, 44100, 4000, 1487, 16


def assemble_and_decode(f_path, b_path, h_path, out_wav_path, target_sr=24000):
    """Wraps Evolution Engine audio parts into valid xWMA and decodes via FFmpeg to 24kHz mono WAV."""
    if not (os.path.exists(f_path) and os.path.exists(b_path)):
        return False

    with open(b_path, "rb") as f:
        b_data = f.read()
    with open(f_path, "rb") as f:
        f_data = f.read()

    # Read format from H if available, else default to mono standard
    ch, rate, avg_bytes, block_align, bits = 1, 44100, 4000, 1487, 16
    if h_path and os.path.exists(h_path):
        with open(h_path, "rb") as f:
            ch, rate, avg_bytes, block_align, bits = parse_h_fmt(f.read())

    # dpds chunk is passed from B
    dpds_bytes = b_data

    # Standard xWMA fmt chunk (cbSize = 0)
    fmt_data = struct.pack("<HHIIHHH", 0x0161, ch, rate, avg_bytes, block_align, bits, 0)
    fmt_chunk = b"fmt " + struct.pack("<I", len(fmt_data)) + fmt_data
    dpds_chunk = b"dpds" + struct.pack("<I", len(dpds_bytes)) + dpds_bytes
    data_chunk = b"data" + struct.pack("<I", len(f_data)) + f_data
    riff_payload = b"XWMA" + fmt_chunk + dpds_chunk + data_chunk
    riff_hdr = b"RIFF" + struct.pack("<I", len(riff_payload)) + riff_payload

    temp_xwma = out_wav_path + ".tmp.xwma"
    with open(temp_xwma, "wb") as out:
        out.write(riff_hdr)

    # Decode with FFmpeg directly to PCM16 mono target_sr
    cmd = [
        FFMPEG,
        "-y",
        "-i",
        temp_xwma,
        "-ac",
        "1",
        "-ar",
        str(target_sr),
        out_wav_path,
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if os.path.exists(temp_xwma):
        os.remove(temp_xwma)

    return res.returncode == 0 and os.path.exists(out_wav_path)


def process_all_extracted():
    """Scans extracted F files, pairs them with B and H, and creates clean donor WAVs in story_en_reference."""
    f_root = os.path.join(TEMP_DIR, "F")
    f_files = glob.glob(os.path.join(f_root, "**", "*_en.wav"), recursive=True)
    print(f"Found {len(f_files)} raw audio files to convert.")

    success = 0
    for f_path in f_files:
        rel = os.path.relpath(f_path, f_root)
        b_path = os.path.join(TEMP_DIR, "B", rel)
        h_path = os.path.join(TEMP_DIR, "H", rel)

        base_name = os.path.basename(f_path)
        key_name = base_name.replace("_en.wav", "")
        out_wav = os.path.join(REF_DIR, f"{key_name}.wav")

        if os.path.exists(out_wav) and os.path.getsize(out_wav) > 1000:
            success += 1
            continue

        if assemble_and_decode(f_path, b_path, h_path, out_wav):
            success += 1
            if success % 50 == 0:
                print(f"Decoded {success}/{len(f_files)} donor WAVs...")

    print(f"Completed: {success}/{len(f_files)} voice donor files ready in {REF_DIR}")


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "--extract":
        extract_raw_audio()
    process_all_extracted()
