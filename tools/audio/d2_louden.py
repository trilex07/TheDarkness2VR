"""Darkness II Audio Normalization Tool (louden).
Mirrors Singularity VR louden_xlingual.py:
Converts float32 WAVs from Pocket-TTS into standard PCM16 mono 24 kHz with peak normalized to -1 dBFS.
In-place, idempotent, reproducible.
"""

import os
import sys
import struct
import array

TARGET_PEAK = 10 ** (-1.0 / 20)  # ~0.891


def read_float_wav(path):
    with open(path, "rb") as fh:
        raw = fh.read()
    if not (raw[0:4] == b"RIFF" and raw[8:12] == b"WAVE"):
        return None, None, None

    pos = 12
    sr = ch = bits = tag = 0
    data = None
    while pos + 8 <= len(raw):
        cid = raw[pos : pos + 4]
        sz = struct.unpack("<I", raw[pos + 4 : pos + 8])[0]
        body = raw[pos + 8 : pos + 8 + sz]
        if cid == b"fmt ":
            tag, ch, sr, _, _, bits = struct.unpack("<HHIIHH", body[:16])
        elif cid == b"data":
            data = body
        pos += 8 + sz + (sz & 1)

    if tag != 3 or bits != 32 or data is None:
        return None, None, None  # already PCM16 or non-float

    n = len(data) // 4
    samples = struct.unpack(f"<{n}f", data[: n * 4])
    return sr, ch, samples


def write_pcm16(path, sr, samples):
    body = array.array(
        "h", [max(-32768, min(32767, int(round(x * 32767)))) for x in samples]
    ).tobytes()
    with open(path, "wb") as fh:
        fh.write(b"RIFF" + struct.pack("<I", 36 + len(body)) + b"WAVEfmt ")
        fh.write(struct.pack("<IHHIIHH", 16, 1, 1, sr, sr * 2, 2, 16))
        fh.write(b"data" + struct.pack("<I", len(body)))
        fh.write(body)


def normalize_directory(target_dir):
    if not os.path.exists(target_dir):
        print(f"Directory {target_dir} does not exist.")
        return

    files = sorted(f for f in os.listdir(target_dir) if f.endswith(".wav"))
    print(f"Normalizing {len(files)} files in {target_dir} to PCM16 -1 dBFS...")

    processed = 0
    for fname in files:
        fpath = os.path.join(target_dir, fname)
        sr, ch, s = read_float_wav(fpath)
        if s is None:
            continue

        if ch == 2:
            s = [(a + b) / 2 for a, b in zip(s[0::2], s[1::2])]
        if sr != 24000:
            idx = [
                i * (len(s) - 1) / (int(len(s) * 24000 / sr) - 1)
                for i in range(int(len(s) * 24000 / sr))
            ]
            s = [s[int(k)] for k in idx]
            sr = 24000

        peak = max(abs(x) for x in s) or 1e-6
        gain = TARGET_PEAK / peak
        s_norm = [x * gain for x in s]
        write_pcm16(fpath, sr, s_norm)
        processed += 1

    print(f"Successfully normalized {processed} float32 files to PCM16.")


if __name__ == "__main__":
    target = (
        sys.argv[1]
        if len(sys.argv) > 1
        else r"C:\Users\Trilex\Darkness2VR\audio\polish\story_voicepack_xlingual"
    )
    normalize_directory(target)
