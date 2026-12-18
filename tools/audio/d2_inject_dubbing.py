"""The Darkness II - Audio Dubbing Injector (F.Misc_en).
Encodes Polish dubbed WAV files (24 kHz / 44.1 kHz) to Evolution Engine xWMA packet streams
and injects them directly into F.Misc_en.cache with updated TOC entries in Cache.Windows.
"""

import os
import sys
import struct
import shutil
import subprocess
from concurrent.futures import ThreadPoolExecutor

GAME_CACHE = r"C:\Program Files (x86)\Steam\steamapps\common\Darkness II\Cache.Windows"
FFMPEG = r"C:\Users\Trilex\AppData\Local\Microsoft\WinGet\Packages\Gyan.FFmpeg_Microsoft.Winget.Source_8wekyb3d8bbwe\ffmpeg-9.0.2-full_build\bin\ffmpeg.exe"
VOICEPACK_DIR = r"C:\Users\Trilex\Darkness2VR\audio\polish\story_voicepack_xlingual"
TEMP_DIR = r"C:\Users\Trilex\Darkness2VR\audio\polish\_temp_wma_encode"

ASF_DATA_GUID = bytes.fromhex("36 26 b2 75 8e 66 cf 11 a6 d9 00 aa 00 62 ce 6c")


def encode_wav_to_wma_packet(in_wav, temp_wma):
    """Encodes a single WAV file to WMA v2 via FFmpeg and extracts raw ASF data packets."""
    cmd = [
        FFMPEG,
        "-y",
        "-i",
        in_wav,
        "-c:a",
        "wmav2",
        "-b:a",
        "48k",
        "-ar",
        "44100",
        "-ac",
        "1",
        temp_wma,
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        return None

    try:
        with open(temp_wma, "rb") as f:
            wma = f.read()

        pos = wma.find(ASF_DATA_GUID)
        if pos == -1:
            return None

        obj_size = struct.unpack("<Q", wma[pos + 16 : pos + 24])[0]
        # Raw ASF packets start at pos + 50
        packet_data = wma[pos + 50 : pos + obj_size]
        return packet_data
    finally:
        if os.path.exists(temp_wma):
            try:
                os.remove(temp_wma)
            except Exception:
                pass


def inject_voicepack(game_cache_dir=GAME_CACHE, voicepack_dir=VOICEPACK_DIR):
    """Injects all matching dubbed audio files into F.Misc_en cache."""
    print("=== THE DARKNESS II POLISH AUDIO INJECTOR ===")
    os.makedirs(TEMP_DIR, exist_ok=True)

    f_toc_path = os.path.join(game_cache_dir, "F.Misc_en.toc")
    f_cache_path = os.path.join(game_cache_dir, "F.Misc_en.cache")

    if not (os.path.exists(f_toc_path) and os.path.exists(f_cache_path)):
        raise FileNotFoundError(f"Missing cache files: {f_toc_path}")

    # 1. Backups
    bak_toc = f_toc_path + ".orig_bak"
    bak_cache = f_cache_path + ".orig_bak"
    if not os.path.exists(bak_toc):
        shutil.copy2(f_toc_path, bak_toc)
        print(f"Created backup: {os.path.basename(bak_toc)}")
    if not os.path.exists(bak_cache):
        shutil.copy2(f_cache_path, bak_cache)
        print(f"Created backup: {os.path.basename(bak_cache)}")

    # 2. Map available dubbed files
    dubbed_files = {}
    for fname in os.listdir(voicepack_dir):
        if fname.lower().endswith(".wav"):
            key = fname[:-4].lower()
            dubbed_files[key] = os.path.join(voicepack_dir, fname)

    print(f"Found {len(dubbed_files)} dubbed Polish audio files.")

    # 3. Read TOC
    with open(f_toc_path, "rb") as f:
        toc_data = bytearray(f.read())
    with open(f_cache_path, "rb") as f:
        cache_data = bytearray(f.read())

    num_entries = (len(toc_data) - 8) // 0x60
    entries_to_replace = []

    for i in range(num_entries):
        off = 8 + i * 0x60
        entry = toc_data[off : off + 0x60]
        name = entry[32:].split(b"\x00")[0].decode("latin1", "replace")

        if name.lower().endswith("_en.wav"):
            key = name[:-7].lower()
            if key in dubbed_files:
                entries_to_replace.append({
                    "toc_offset": off,
                    "name": name,
                    "key": key,
                    "wav_path": dubbed_files[key],
                    "entry_bytes": entry,
                })

    print(f"Found {len(entries_to_replace)} matching audio entries in F.Misc_en.toc to replace.")

    # 4. Batch encode in parallel
    print("Encoding audio files to Evolution Engine xWMA packet streams in parallel...")

    def process_item(item):
        temp_wma = os.path.join(TEMP_DIR, f"{item['key']}.tmp.wma")
        pkt = encode_wav_to_wma_packet(item["wav_path"], temp_wma)
        return item, pkt

    encoded_results = []
    with ThreadPoolExecutor(max_workers=8) as executor:
        for res in executor.map(process_item, entries_to_replace):
            encoded_results.append(res)

    print("Encoding finished. Injecting into F.Misc_en.cache...")

    # 5. Inject into cache and update TOC
    injected_count = 0
    total_bytes_added = 0

    for item, pkt_data in encoded_results:
        if not pkt_data or len(pkt_data) == 0:
            continue

        new_offset = len(cache_data)
        new_size = len(pkt_data)

        # Append packet stream
        cache_data.extend(pkt_data)
        total_bytes_added += new_size

        # Update TOC entry (OFFSET, TSTAMP, ZSIZE=SIZE, SIZE, PADDED=0, ID)
        off = item["toc_offset"]
        entry = item["entry_bytes"]
        tstamp = struct.unpack("<Q", entry[8:16])[0]
        id_val = struct.unpack("<I", entry[28:32])[0]
        new_hdr = struct.pack("<QQIIII", new_offset, tstamp, new_size, new_size, 0, id_val)
        toc_data[off : off + 32] = new_hdr
        injected_count += 1

    # 6. Write back to disk
    with open(f_toc_path, "wb") as f:
        f.write(toc_data)
    with open(f_cache_path, "wb") as f:
        f.write(cache_data)

    # Cleanup temp dir
    try:
        shutil.rmtree(TEMP_DIR)
    except Exception:
        pass

    print(f"\n[SUCCESS] Successfully injected {injected_count} Polish audio lines into F.Misc_en.cache!")
    print(f"Total audio stream data injected: {total_bytes_added / (1024*1024):.2f} MB")
    print(f"Updated TOC entries: {injected_count}/{len(entries_to_replace)}")


if __name__ == "__main__":
    inject_voicepack()
