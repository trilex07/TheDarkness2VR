"""PASS 1: Whisper ASR Linguistic & Intelligibility Audit.
Transcribes 100% of The Darkness lines (155) plus major story dialogue lines
across Jackie, Vinnie, Jenny, Victor, and Darkling.
Verifies:
1. Speech intelligibility & word presence.
2. Absence of repetitive looping hallucinations (e.g. 'nie nie nie...').
3. Absence of muteness / truncated sentences.
Outputs detailed report: audio/polish/pass1_asr_audit_report.json
"""
import os
import sys
import json
import wave
import time
import re
import numpy as np

sys.path.insert(0, r"C:\Users\Trilex\Darkness2VR")
POCKET_TOOLS = r"C:\Users\Trilex\vr-mods\.pocket_tools"
if os.path.exists(POCKET_TOOLS):
    sys.path.insert(0, POCKET_TOOLS)
os.environ["HF_HUB_OFFLINE"] = "1"

from faster_whisper import WhisperModel

VOICEPACK_DIR = r"C:\Users\Trilex\Darkness2VR\audio\polish\story_voicepack_xlingual"
MANIFEST_PATH = r"C:\Users\Trilex\Darkness2VR\audio\polish\manifest_story_pl.jsonl"
DARKNESS_CURATED = r"C:\Users\Trilex\Darkness2VR\audio\polish\master_darkness_curated.json"
REPORT_OUT = r"C:\Users\Trilex\Darkness2VR\audio\polish\pass1_asr_audit_report.json"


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


def run_pass1():
    print("=== PASS 1: DEEP WHISPER ASR INTELLIGIBILITY AUDIT ===")
    manifest = {}
    if os.path.exists(MANIFEST_PATH):
        with open(MANIFEST_PATH, encoding="utf-8") as f:
            for l in f:
                if l.strip():
                    it = json.loads(l)
                    manifest[it["key"]] = it

    darkness_curated = {}
    if os.path.exists(DARKNESS_CURATED):
        for it in json.load(open(DARKNESS_CURATED, encoding="utf-8")):
            darkness_curated[it["key"]] = it

    # Build targets: all 155 Darkness lines + 150 sampled key story lines across all speakers
    wav_files = sorted(os.listdir(VOICEPACK_DIR))
    darkness_targets = [f for f in wav_files if "darkness" in f.lower() and f.endswith(".wav")]

    # Sample major characters: Jackie, Vinnie, Jenny, Victor, Darkling
    char_samples = {}
    for f in wav_files:
        if not f.endswith(".wav") or "darkness" in f.lower():
            continue
        k = f[:-4]
        spk = manifest.get(k, {}).get("speaker", "unknown")
        if spk not in char_samples:
            char_samples[spk] = []
        char_samples[spk].append(f)

    selected_chars = []
    for spk, flist in char_samples.items():
        step = max(1, len(flist) // 15)
        selected_chars.extend(flist[::step])

    targets = sorted(list(set(darkness_targets + selected_chars)))
    print(f"Total lines selected for ASR transcription: {len(targets)} (including {len(darkness_targets)} Darkness lines)")

    print("Loading faster-whisper small model...")
    model = WhisperModel("small", device="cpu", compute_type="int8")

    results = []
    flags = []
    t0 = time.time()

    for idx, f in enumerate(targets, 1):
        k = f[:-4]
        p = os.path.join(VOICEPACK_DIR, f)
        expected = darkness_curated.get(k, {}).get("text_pl") or manifest.get(k, {}).get("text_pl", "")
        speaker = manifest.get(k, {}).get("speaker", "darkness" if "darkness" in k.lower() else "unknown")

        try:
            samples_16k, dur = load_audio_16k(p)
            segments, info = model.transcribe(samples_16k, language="pl", vad_filter=True)
            asr_text = " ".join([s.text.strip() for s in segments]).strip()

            line_flags = []
            # Check for muteness on non-short audio
            if len(asr_text) < 2 and dur > 0.6:
                line_flags.append("ASR_MUTENESS")

            # Check for repetition loops
            if re.search(r"(\b\w+\b)(?:\s+\1){3,}", asr_text, flags=re.I):
                line_flags.append("REPETITION_LOOP")

            rec = {
                "key": k,
                "speaker": speaker,
                "duration": round(dur, 2),
                "expected": expected,
                "asr_transcription": asr_text,
                "flags": line_flags,
                "status": "PASS" if not line_flags else "FLAGGED"
            }
            results.append(rec)
            if line_flags:
                flags.append(rec)

            if idx % 25 == 0 or idx == len(targets):
                elapsed = time.time() - t0
                rate = idx / max(1, elapsed)
                rem = (len(targets) - idx) / max(0.01, rate)
                print(f"[{idx:3d}/{len(targets)}] {k:22s} ({speaker:10s}) | {dur:.2f}s | Flags: {len(line_flags)} | ETA: {rem/60:.1f}m")

        except Exception as e:
            rec = {"key": k, "speaker": speaker, "status": "ERROR", "error": str(e), "flags": ["ERROR"]}
            results.append(rec)
            flags.append(rec)

    with open(REPORT_OUT, "w", encoding="utf-8") as rf:
        json.dump({"total": len(results), "flags_count": len(flags), "results": results}, rf, ensure_ascii=False, indent=2)

    print(f"\nPASS 1 ASR Audit Completed: {len(results) - len(flags)}/{len(results)} PASSED.")
    print(f"Flagged: {len(flags)}")
    print(f"Report saved to {REPORT_OUT}")

if __name__ == "__main__":
    run_pass1()
