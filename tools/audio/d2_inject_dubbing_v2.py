"""The Darkness II - Audio Dubbing Injector v2 (Evolution Engine).
Encodes Polish dubbed WAV files to exact Evolution Engine xWMA packet streams:
- Packet size: exactly 1487 bytes (-packet_size 1487)
- Bitrate: 32 kbps mono, 44100 Hz
- Synchronizes both F.Misc_en (audio data packets) AND H.Misc_en (packet counts & audio file sizes).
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
H_EXTRACT_DIR = r"C:\Users\Trilex\Darkness2VR\audio\polish\_temp_raw_extract\H"
TEMP_DIR = r"C:\Users\Trilex\Darkness2VR\audio\polish\_temp_wma_encode_v2"

ASF_DATA_GUID = bytes.fromhex("36 26 b2 75 8e 66 cf 11 a6 d9 00 aa 00 62 ce 6c")


def encode_wav_to_1487_packet(in_wav, temp_wma):
    """Encodes a single WAV file to WMA v2 with packet_size 1487 and extracts raw packet data."""
    cmd = [
        FFMPEG,
        "-y",
        "-i",
        in_wav,
        "-c:a",
        "wmav2",
        "-b:a",
        "32k",
        "-ar",
        "44100",
        "-ac",
        "1",
        "-packet_size",
        "1487",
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
        packet_data = wma[pos + 50 : pos + obj_size]
        if len(packet_data) % 1487 != 0:
            return None
        return packet_data
    finally:
        if os.path.exists(temp_wma):
            try:
                os.remove(temp_wma)
            except Exception:
                pass


def update_h_data(h_raw, f_size_old, new_f_size, new_pkts):
    """Updates packet count and audio size fields in decompressed H header."""
    h_new = bytearray(h_raw)
    old_pkts = f_size_old // 1487

    # 1. Look for exact (old_pkts, f_size_old) uint32 pair
    target = struct.pack("<II", old_pkts, f_size_old)
    pos = h_new.find(target)
    if pos != -1:
        h_new[pos : pos + 8] = struct.pack("<II", new_pkts, new_f_size)
    else:
        # If not adjacent, replace occurrences of old_pkts near tail
        for i in range(len(h_new) - 8, max(0, len(h_new) - 200), -4):
            if struct.unpack("<I", h_new[i : i + 4])[0] == old_pkts:
                h_new[i : i + 4] = struct.pack("<I", new_pkts)
                break

    # 2. Replace all occurrences of f_size_old with new_f_size
    for i in range(len(h_new) - 4):
        if struct.unpack("<I", h_new[i : i + 4])[0] == f_size_old:
            h_new[i : i + 4] = struct.pack("<I", new_f_size)

    return bytes(h_new)


def inject_voicepack_v2(game_cache_dir=GAME_CACHE, voicepack_dir=VOICEPACK_DIR):
    """Encodes and injects Polish audio into F.Misc_en and synchronizes H.Misc_en."""
    print("=== THE DARKNESS II: POLISH AUDIO INJECTOR V2 (XWMA 1487 SYNC) ===")
    os.makedirs(TEMP_DIR, exist_ok=True)

    f_toc_path = os.path.join(game_cache_dir, "F.Misc_en.toc")
    f_cache_path = os.path.join(game_cache_dir, "F.Misc_en.cache")
    h_toc_path = os.path.join(game_cache_dir, "H.Misc_en.toc")
    h_cache_path = os.path.join(game_cache_dir, "H.Misc_en.cache")

    # 1. Always restore from vanilla .orig_bak before clean rebuild
    for path in [f_toc_path, f_cache_path, h_toc_path, h_cache_path]:
        bak = path + ".orig_bak"
        if not os.path.exists(bak):
            shutil.copy2(path, bak)
            print(f"Created backup: {os.path.basename(bak)}")
        else:
            # Restore vanilla base
            shutil.copy2(bak, path)

    print("Restored clean vanilla baseline from .orig_bak backups.")

    # 2. Build H lookup table from extracted files
    h_map = {}
    for root, dirs, files in os.walk(H_EXTRACT_DIR):
        for f in files:
            if f.lower().endswith(".wav"):
                h_map[f.lower()] = os.path.join(root, f)

    # 3. Build Dubbed WAVs map
    dubbed_files = {}
    for fname in os.listdir(voicepack_dir):
        if fname.lower().endswith(".wav"):
            key = fname[:-4].lower()
            dubbed_files[key] = os.path.join(voicepack_dir, fname)

    # 4. Read F.Misc_en TOC
    with open(f_toc_path, "rb") as f: f_toc_data = bytearray(f.read())
    with open(f_cache_path, "rb") as f: f_cache_data = bytearray(f.read())
    with open(h_toc_path, "rb") as f: h_toc_data = bytearray(f.read())
    with open(h_cache_path, "rb") as f: h_cache_data = bytearray(f.read())

    # Map H.Misc_en.toc entries by lowercase name
    num_h_entries = (len(h_toc_data) - 8) // 0x60
    h_toc_indices = {}
    for i in range(num_h_entries):
        off = 8 + i * 0x60
        entry = h_toc_data[off : off + 0x60]
        name = entry[32:].split(b"\x00")[0].decode("latin1", "replace").lower()
        if name.endswith(".wav"):
            h_toc_indices[name] = off

    # Find matching F entries to replace
    num_f_entries = (len(f_toc_data) - 8) // 0x60
    entries_to_replace = []

    for i in range(num_f_entries):
        off = 8 + i * 0x60
        entry = f_toc_data[off : off + 0x60]
        name = entry[32:].split(b"\x00")[0].decode("latin1", "replace")
        name_lower = name.lower()

        if name_lower.endswith("_en.wav"):
            key = name_lower[:-7]
            if key in dubbed_files and name_lower in h_map and name_lower in h_toc_indices:
                f_size_old = struct.unpack("<I", entry[24:28])[0]
                entries_to_replace.append({
                    "f_toc_offset": off,
                    "h_toc_offset": h_toc_indices[name_lower],
                    "name": name,
                    "key": key,
                    "wav_path": dubbed_files[key],
                    "h_path": h_map[name_lower],
                    "f_size_old": f_size_old,
                    "f_entry_bytes": entry,
                    "h_entry_bytes": h_toc_data[h_toc_indices[name_lower] : h_toc_indices[name_lower] + 0x60],
                })

    print(f"Found {len(entries_to_replace)} audio lines matching F and H to re-encode and inject.")

    # 5. Parallel WMA encoding with packet_size 1487
    print("Encoding audio files in parallel to 1487-byte xWMA streams...")

    def process_item(item):
        temp_wma = os.path.join(TEMP_DIR, f"{item['key']}.tmp.wma")
        pkt = encode_wav_to_1487_packet(item["wav_path"], temp_wma)
        return item, pkt

    encoded_results = []
    with ThreadPoolExecutor(max_workers=8) as executor:
        for res in executor.map(process_item, entries_to_replace):
            encoded_results.append(res)

    print("Encoding complete. Injecting into F.Misc_en and H.Misc_en caches...")

    injected_count = 0
    total_f_bytes = 0
    total_h_bytes = 0

    for item, pkt_data in encoded_results:
        if not pkt_data or len(pkt_data) == 0:
            continue

        new_f_size = len(pkt_data)
        new_pkts = new_f_size // 1487

        # 1. Update H data
        with open(item["h_path"], "rb") as hf:
            h_raw = hf.read()
        h_patched = update_h_data(h_raw, item["f_size_old"], new_f_size, new_pkts)
        new_h_size = len(h_patched)

        # 2. Append to F.Misc_en.cache
        new_f_offset = len(f_cache_data)
        f_cache_data.extend(pkt_data)
        total_f_bytes += new_f_size

        # 3. Update F.Misc_en.toc entry
        f_off = item["f_toc_offset"]
        f_ent = item["f_entry_bytes"]
        f_tstamp = struct.unpack("<Q", f_ent[8:16])[0]
        f_id = struct.unpack("<I", f_ent[28:32])[0]
        new_f_hdr = struct.pack("<QQIIII", new_f_offset, f_tstamp, new_f_size, new_f_size, 0, f_id)
        f_toc_data[f_off : f_off + 32] = new_f_hdr

        # 4. Append to H.Misc_en.cache
        new_h_offset = len(h_cache_data)
        h_cache_data.extend(h_patched)
        total_h_bytes += new_h_size

        # 5. Update H.Misc_en.toc entry
        h_off = item["h_toc_offset"]
        h_ent = item["h_entry_bytes"]
        h_tstamp = struct.unpack("<Q", h_ent[8:16])[0]
        h_id = struct.unpack("<I", h_ent[28:32])[0]
        new_h_hdr = struct.pack("<QQIIII", new_h_offset, h_tstamp, new_h_size, new_h_size, 0, h_id)
        h_toc_data[h_off : h_off + 32] = new_h_hdr

        injected_count += 1

    # 6. Write caches and TOCs back to disk
    with open(f_toc_path, "wb") as f: f.write(f_toc_data)
    with open(f_cache_path, "wb") as f: f.write(f_cache_data)
    with open(h_toc_path, "wb") as f: f.write(h_toc_data)
    with open(h_cache_path, "wb") as f: f.write(h_cache_data)

    try:
        shutil.rmtree(TEMP_DIR)
    except Exception:
        pass

    print(f"\n[SUCCESS] Successfully injected {injected_count} Polish audio lines with 1487-byte xWMA streams!")
    print(f"Total F.Misc_en audio payload: {total_f_bytes / (1024*1024):.2f} MB")
    print(f"Total H.Misc_en metadata payload: {total_h_bytes / (1024*1024):.2f} MB")
    print(f"Synchronized TOC entries: {injected_count}/{len(entries_to_replace)}")


if __name__ == "__main__":
    inject_voicepack_v2()
