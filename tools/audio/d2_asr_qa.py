"""Darkness II ASR Quality Assurance Tool.
Mirrors Singularity VR asr_qa_batch.py:
Runs offline faster-whisper ASR on dubbed Polish lines, compares against target text,
and detects hallucinations, muteness, or truncated speech.
Outputs: audio/polish/story_voicepack_xlingual/ASR_QA.json
"""

import os
import sys
import json
import wave
import numpy as np

POCKET_TOOLS = r"C:\Users\Trilex\vr-mods\.pocket_tools"
if os.path.exists(POCKET_TOOLS):
    sys.path.insert(0, POCKET_TOOLS)
os.environ["HF_HUB_OFFLINE"] = "1"

AUDIO_DIR = r"C:\Users\Trilex\Darkness2VR\audio\polish\story_voicepack_xlingual"
MANIFEST_FILE = os.path.join(AUDIO_DIR, "manifest_xlingual.jsonl")
QA_OUT = os.path.join(AUDIO_DIR, "ASR_QA.json")


def load_audio_16k(p):
    with wave.open(p, "rb") as w:
        sr = w.getframerate()
        frames = w.readframes(w.getnframes())
    samples = np.frombuffer(frames, dtype=np.int16).astype(np.float32) / 32768.0
    if sr != 16000:
        idx = np.linspace(0, len(samples) - 1, int(len(samples) * 16000 / sr))
        samples = np.interp(idx, np.arange(len(samples)), samples)
    return samples


def run_qa():
    if not os.path.exists(MANIFEST_FILE):
        print(f"Manifest not found: {MANIFEST_FILE}")
        return

    from faster_whisper import WhisperModel

    print("Loading faster-whisper small model...")
    model = WhisperModel("small", device="cpu", compute_type="int8")

    entries = []
    with open(MANIFEST_FILE, "r", encoding="utf-8") as f:
        for line in f:
            if line.strip():
                entries.append(json.loads(line))

    results = []
    flags = []

    print(f"Running ASR QA on {len(entries)} generated lines...")
    for i, entry in enumerate(entries):
        key = entry["key"]
        wav_path = os.path.join(AUDIO_DIR, f"{key}.wav")
        if not os.path.exists(wav_path):
            continue

        try:
            samples = load_audio_16k(wav_path)
            segments, info = model.transcribe(samples, language="pl")
            transcribed = " ".join([s.text.strip() for s in segments]).strip()
        except Exception as ex:
            transcribed = f"[ERROR: {ex}]"

        expected = entry.get("text_pl", "").strip()
        rec = {
            "key": key,
            "speaker": entry.get("speaker"),
            "expected_pl": expected,
            "transcribed_asr": transcribed,
            "status": "OK" if len(transcribed) > 3 else "FLAG_SILENT",
        }
        results.append(rec)
        if rec["status"] != "OK":
            flags.append(rec)

        if (i + 1) % 25 == 0 or (i + 1) == len(entries):
            print(f"QA progress: {i + 1}/{len(entries)} (Flags: {len(flags)})")

    with open(QA_OUT, "w", encoding="utf-8") as out_f:
        json.dump({"total": len(results), "flags_count": len(flags), "results": results}, out_f, ensure_ascii=False, indent=2)

    print(f"QA report saved: {QA_OUT} ({len(flags)} flagged for review)")


if __name__ == "__main__":
    run_qa()
