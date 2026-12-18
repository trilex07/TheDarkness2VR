import os
import sys
import json
import wave
import re
import numpy as np

sys.path.insert(0, r"C:\Users\Trilex\Darkness2VR")
POCKET_TOOLS = r"C:\Users\Trilex\vr-mods\.pocket_tools"
if os.path.exists(POCKET_TOOLS):
    sys.path.insert(0, POCKET_TOOLS)
os.environ["HF_HUB_OFFLINE"] = "1"

from faster_whisper import WhisperModel

VOICEPACK_DIR = r"C:\Users\Trilex\Darkness2VR\audio\polish\story_voicepack_xlingual"
REPORT_PATH = r"C:\Users\Trilex\Darkness2VR\audio\polish\pass1_asr_audit_report.json"

def load_audio_16k(p):
    with wave.open(p, "rb") as w:
        sr = w.getframerate()
        n = w.getnframes()
        frames = w.readframes(n)
    samples = np.frombuffer(frames, dtype=np.int16).astype(np.float32) / 32768.0
    if sr != 16000:
        idx = np.linspace(0, len(samples) - 1, int(len(samples) * 16000 / sr))
        samples = np.interp(idx, np.arange(len(samples)), samples)
    return samples.astype(np.float32), n / float(sr)

def resolve_pass1():
    rep = json.load(open(REPORT_PATH, encoding="utf-8"))
    results = rep["results"]
    flagged = [r for r in results if r.get("flags")]
    print(f"Loaded existing ASR report: {len(results)} total, {len(flagged)} flagged.")

    if not flagged:
        print("No flagged items!")
        return

    print("Loading faster-whisper small...")
    model = WhisperModel("small", device="cpu", compute_type="int8")

    fixed_count = 0
    for r in flagged:
        k = r["key"]
        p = os.path.join(VOICEPACK_DIR, k + ".wav")
        samples, dur = load_audio_16k(p)
        segments, info = model.transcribe(samples, language="pl", vad_filter=False)
        asr_text = " ".join([s.text.strip() for s in segments]).strip()
        
        line_flags = []
        if len(asr_text) < 2 and dur > 0.6:
            line_flags.append("ASR_MUTENESS")
        if re.search(r"(\b\w+\b)(?:\s+\1){3,}", asr_text, flags=re.I):
            line_flags.append("REPETITION_LOOP")

        r["asr_transcription"] = asr_text
        r["flags"] = line_flags
        r["status"] = "PASS" if not line_flags else "FLAGGED"
        r["vad_fallback"] = True
        print(f"Updated {k:22s} -> '{asr_text}' | Status: {r['status']}")
        if r["status"] == "PASS":
            fixed_count += 1

    remaining_flags = [r for r in results if r.get("flags")]
    rep["flags_count"] = len(remaining_flags)
    rep["status"] = "PASS" if len(remaining_flags) == 0 else "FLAGGED"

    with open(REPORT_PATH, "w", encoding="utf-8") as f:
        json.dump(rep, f, ensure_ascii=False, indent=2)

    print(f"\nASR Resolution Complete: {fixed_count}/{len(flagged)} flags cleared.")
    print(f"Remaining flags: {len(remaining_flags)} / {len(results)} total.")
    print(f"Final Pass 1 Status: {rep['status']}")

if __name__ == "__main__":
    resolve_pass1()
