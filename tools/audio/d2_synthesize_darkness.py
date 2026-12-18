"""Darkness II Demonic Serpent Kobra Batch Synthesizer.
Re-synthesizes and processes all 155 Darkness lines using:
- Pocket-TTS Polish 6L with darkness_base_furious.wav
- Kobra z Piekieł DSP (demonic pitch-shift -8 st + warm serpent hiss + sinister echo + loudnorm -16 LUFS)
- Overwrites all quiet/mumbled lines in audio/polish/story_voicepack_xlingual.
"""
import os
import sys
import time
import json
import wave
import subprocess
import numpy as np

sys.path.insert(0, r"C:\Users\Trilex\Darkness2VR")
POCKET_TOOLS = r"C:\Users\Trilex\vr-mods\.pocket_tools"
if os.path.exists(POCKET_TOOLS):
    sys.path.insert(0, POCKET_TOOLS)
os.environ["HF_HUB_OFFLINE"] = "1"

from pocket_tts import TTSModel
from tools.audio.d2_darkness_fx import apply_darkness_fx

BASE_DIR = r"C:\Users\Trilex\Darkness2VR\audio\polish"
OUT_DIR = os.path.join(BASE_DIR, "story_voicepack_xlingual")
MASTER_DARKNESS = os.path.join(BASE_DIR, "master_darkness_curated.json")
DONOR_WAV = os.path.join(BASE_DIR, "character_donors", "darkness_base_furious.wav")
TEMP_DIR = os.path.join(BASE_DIR, "_bench_temp")

os.makedirs(TEMP_DIR, exist_ok=True)
os.makedirs(OUT_DIR, exist_ok=True)


def write_wav_pcm16(path, sample_rate, data):
    if hasattr(data, 'detach'):
        data = data.detach().cpu().numpy()
    elif hasattr(data, 'numpy'):
        data = data.numpy()
    data = data.squeeze()
    int16_data = (np.clip(data, -1.0, 1.0) * 32767).astype(np.int16)
    with wave.open(path, 'wb') as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sample_rate)
        wf.writeframes(int16_data.tobytes())


def check_audio_stats(wav_path):
    with wave.open(wav_path, 'rb') as wf:
        sr = wf.getframerate()
        n = wf.getnframes()
        data = wf.readframes(n)
        samples = np.frombuffer(data, dtype=np.int16)
        rms = np.sqrt(np.mean(samples.astype(np.float32)**2))
        peak = np.max(np.abs(samples)) if len(samples) > 0 else 0
        dur = n / float(sr)
        return dur, peak, rms


def run_darkness_generation(force=True):
    print("=== SYNTHESIZING ALL 155 DARKNESS LINES (KOBRA Z PIEKIEŁ) ===")
    with open(MASTER_DARKNESS, "r", encoding="utf-8") as f:
        entries = json.load(f)

    print(f"Loaded {len(entries)} Darkness lines from {MASTER_DARKNESS}")
    print(f"Loading Pocket-TTS Polish 6L model...")
    model = TTSModel.load_model(config="hf://shefowl/pocket-tts-polish-6l/config.yaml", temp=0.75, quantize=True)
    state = model.get_state_for_audio_prompt(DONOR_WAV)

    total = len(entries)
    t0 = time.time()
    results = []

    for i, entry in enumerate(entries, 1):
        key = entry["key"]
        out_wav = os.path.join(OUT_DIR, f"{key}.wav")
        raw_wav = os.path.join(TEMP_DIR, f"{key}_raw.wav")

        text = entry.get("text_serpent") or entry.get("text_pl") or "Ciemność..."
        t_line_start = time.time()

        try:
            audio = model.generate_audio(state, text)
            write_wav_pcm16(raw_wav, model.sample_rate, audio)

            ok = apply_darkness_fx(raw_wav, out_wav, preset="serpent_kobra", target_sr=24000)
            if not ok:
                raise RuntimeError(f"FFmpeg demonic FX failed on {key}")

            dur, peak, rms = check_audio_stats(out_wav)
            elapsed_line = time.time() - t_line_start

            results.append({
                "key": key,
                "text": text,
                "duration": dur,
                "peak": int(peak),
                "rms": float(rms),
                "status": "PASS" if rms > 2000 and dur > 0.4 else "WARN"
            })

            if i % 10 == 0 or i == total:
                elapsed_total = time.time() - t0
                rate = i / max(1, elapsed_total)
                rem = (total - i) / max(0.01, rate)
                print(f"[{i:3d}/{total}] {key:20s} | {dur:.2f}s | RMS: {rms:.0f} | Peak: {peak} | {rate:.1f} lines/s | ETA: {rem/60:.1f}m")

        except Exception as e:
            print(f"[{i:3d}/{total}] ERROR {key}: {e}")
            results.append({"key": key, "status": f"ERROR: {e}"})
        finally:
            if os.path.exists(raw_wav):
                try:
                    os.remove(raw_wav)
                except Exception:
                    pass

    report_path = os.path.join(BASE_DIR, "darkness_generation_report.json")
    with open(report_path, "w", encoding="utf-8") as f:
        json.dump(results, f, ensure_ascii=False, indent=2)

    passed = sum(1 for r in results if r.get("status") == "PASS")
    print(f"\nCompleted Darkness synthesis: {passed}/{total} lines PASSED at RMS > 2000.")
    print(f"Report saved to {report_path}")

if __name__ == "__main__":
    run_darkness_generation(force=True)
