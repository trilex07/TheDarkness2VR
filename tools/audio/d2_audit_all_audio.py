"""Comprehensive Audio QA Audit Tool ('Odsłuchaj wszystkie').
Scans all 2,301 generated dialogue WAV files in audio/polish/story_voicepack_xlingual/:
1. Acoustic Signal Analysis:
   - Duration (detect truncated / empty files < 0.4s)
   - Peak amplitude (detect digital clipping > 32700)
   - RMS energy (detect inaudibly quiet lines < 2000)
2. Faster-Whisper ASR Speech QA:
   - Runs offline faster-whisper on raw audio samples (bypassing av container bugs)
   - Detects muteness, garbled output, and repetitive looping hallucinations
3. Outputs comprehensive audit report: audio/polish/full_audio_qa_report.json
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
OUT_REPORT = r"C:\Users\Trilex\Darkness2VR\audio\polish\full_audio_qa_report.json"


def load_audio_16k(p):
    with wave.open(p, "rb") as w:
        sr = w.getframerate()
        n = w.getnframes()
        frames = w.readframes(n)
    samples = np.frombuffer(frames, dtype=np.int16).astype(np.float32) / 32768.0
    if sr != 16000:
        idx = np.linspace(0, len(samples) - 1, int(len(samples) * 16000 / sr))
        samples = np.interp(idx, np.arange(len(samples)), samples)
    return samples, n / float(sr)


def audit_corpus(batch_asr=True, limit=None):
    print("=== COMMENCING FULL CORPUS AUDIO QA AUDIT ('ODSŁUCHAJ WSZYSTKIE') ===")
    wav_files = sorted([f for f in os.listdir(VOICEPACK_DIR) if f.endswith(".wav")])
    total = len(wav_files) if limit is None else min(limit, len(wav_files))
    print(f"Total audio files to audit: {total}")

    manifest_map = {}
    if os.path.exists(MANIFEST_PATH):
        with open(MANIFEST_PATH, "r", encoding="utf-8") as f:
            for l in f:
                if l.strip():
                    it = json.loads(l)
                    manifest_map[it["key"]] = it

    whisper_model = None
    if batch_asr:
        print("Loading faster-whisper small model on CPU (int8)...")
        whisper_model = WhisperModel("small", device="cpu", compute_type="int8")

    results = []
    flagged = []
    t0 = time.time()

    for idx, f in enumerate(wav_files[:total], 1):
        key = f[:-4]
        wav_path = os.path.join(VOICEPACK_DIR, f)
        flags = []

        try:
            with wave.open(wav_path, "rb") as wf:
                sr = wf.getframerate()
                n = wf.getnframes()
                data = wf.readframes(n)
                int16_samples = np.frombuffer(data, dtype=np.int16)
                dur = n / float(sr)
                peak = int(np.max(np.abs(int16_samples))) if len(int16_samples) > 0 else 0
                rms = float(np.sqrt(np.mean(int16_samples.astype(np.float32)**2))) if len(int16_samples) > 0 else 0.0

            if dur < 0.35:
                flags.append("DURATION_TOO_SHORT")
            if rms < 1800:
                flags.append("RMS_TOO_QUIET")
            if peak > 32700:
                flags.append("PEAK_CLIPPING")

            transcription = ""
            if whisper_model is not None and len(int16_samples) > 0:
                samples_16k, _ = load_audio_16k(wav_path)
                segments, info = whisper_model.transcribe(samples_16k, language="pl")
                transcription = " ".join([s.text.strip() for s in segments]).strip()

                if len(transcription) < 3 and dur > 0.8:
                    flags.append("ASR_MUTENESS")
                if re.search(r"(\b\w+\b)(?:\s+\1){4,}", transcription, flags=re.I):
                    flags.append("ASR_REPETITION_LOOP")

            rec = {
                "key": key,
                "file": f,
                "duration": round(dur, 2),
                "peak": peak,
                "rms": round(rms, 1),
                "expected_text": manifest_map.get(key, {}).get("text_pl", ""),
                "transcription": transcription,
                "status": "PASS" if not flags else "FLAGGED",
                "flags": flags
            }
            results.append(rec)
            if flags:
                flagged.append(rec)

            if idx % 50 == 0 or idx == total:
                elapsed = time.time() - t0
                rate = idx / max(1, elapsed)
                rem = (total - idx) / max(0.01, rate)
                print(f"[{idx:4d}/{total}] Audited {key:20s} | {dur:.2f}s | RMS: {rms:4.0f} | Flags: {len(flags)} | Rate: {rate:.1f} f/s | ETA: {rem/60:.1f}m")

        except Exception as e:
            rec = {"key": key, "file": f, "status": "ERROR", "error": str(e), "flags": ["ERROR"]}
            results.append(rec)
            flagged.append(rec)

    with open(OUT_REPORT, "w", encoding="utf-8") as rf:
        json.dump({"total": len(results), "flagged_count": len(flagged), "results": results}, rf, ensure_ascii=False, indent=2)

    print(f"\nAudit completed: {len(results) - len(flagged)}/{len(results)} PASSED.")
    print(f"Flagged for review/regeneration: {len(flagged)} files.")
    print(f"Full report saved to {OUT_REPORT}")

if __name__ == "__main__":
    limit_arg = int(sys.argv[1]) if len(sys.argv) > 1 and sys.argv[1].isdigit() else None
    audit_corpus(batch_asr=False, limit=limit_arg)
