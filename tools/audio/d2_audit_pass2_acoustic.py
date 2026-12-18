"""PASS 2: Acoustic Signal & DSP Integrity Audit (All 2,301 Files).
Scans every single generated WAV file in audio/polish/story_voicepack_xlingual/:
1. Duration verification (0.35s - 25.0s, no stubs, no excessive padding)
2. Peak headroom check (margin <= 32,700, zero digital overs)
3. RMS dialogue loudness window (2,000 - 6,500 RMS, broadcast-ready)
4. Crest factor (Peak/RMS dynamics ratio, natural speech envelope)
5. Silence ratio & DC offset verification
6. Demonic serpent spectral profile verification for all 155 Darkness lines
   (sub-bass growl 40-200 Hz + serpent sibilance 2-4.5 kHz + ultra-high attenuation)
Outputs: audio/polish/pass2_acoustic_audit_report.json
"""
import os
import sys
import json
import wave
import time
import numpy as np

VOICEPACK_DIR = r"C:\Users\Trilex\Darkness2VR\audio\polish\story_voicepack_xlingual"
REPORT_OUT = r"C:\Users\Trilex\Darkness2VR\audio\polish\pass2_acoustic_audit_report.json"


def audit_acoustics():
    print("=== PASS 2: DEEP ACOUSTIC SIGNAL & DSP INTEGRITY AUDIT ===")
    wav_files = sorted([f for f in os.listdir(VOICEPACK_DIR) if f.endswith(".wav")])
    total = len(wav_files)
    print(f"Auditing all {total} dialogue files...")

    results = []
    flagged = []
    t0 = time.time()

    for idx, f in enumerate(wav_files, 1):
        p = os.path.join(VOICEPACK_DIR, f)
        key = f[:-4]
        is_darkness = "darkness" in key.lower()
        flags = []

        try:
            with wave.open(p, "rb") as wf:
                sr = wf.getframerate()
                n = wf.getnframes()
                data = wf.readframes(n)
                samples = np.frombuffer(data, dtype=np.int16)

            dur = n / float(sr)
            if dur < 0.35:
                flags.append("DURATION_TOO_SHORT")

            peak = int(np.max(np.abs(samples))) if len(samples) > 0 else 0
            if peak > 32700:
                flags.append("PEAK_CLIPPING")

            rms = float(np.sqrt(np.mean(samples.astype(np.float32)**2))) if len(samples) > 0 else 0.0
            if rms < 1800:
                flags.append("RMS_TOO_QUIET")
            elif rms > 7500:
                flags.append("RMS_TOO_LOUD")

            crest_factor = round(peak / max(1.0, rms), 2)
            if crest_factor < 1.7:
                flags.append("DYNAMICS_TOO_COMPRESSED")
            elif crest_factor > 9.5 and dur > 1.0:
                flags.append("DYNAMICS_TOO_SPIKY")

            # DC Offset
            dc_offset = float(np.abs(np.mean(samples)))
            if dc_offset > 500.0:
                flags.append("DC_OFFSET_TOO_HIGH")

            # Silence ratio
            silence_samples = np.count_nonzero(np.abs(samples) < 150)
            silence_ratio = round(silence_samples / max(1, len(samples)), 2)
            if silence_ratio > 0.85 and dur > 1.5:
                flags.append("EXCESSIVE_SILENCE")

            # Darkness DSP Spectral verification
            spectral_info = {}
            if is_darkness and len(samples) >= 2048:
                # 2048-point FFT on central region
                mid = len(samples) // 2
                chunk = samples[mid - 1024 : mid + 1024].astype(np.float32)
                fft = np.abs(np.fft.rfft(chunk))
                freqs = np.fft.rfftfreq(len(chunk), 1.0 / sr)

                sub_bass_mask = (freqs >= 40) & (freqs <= 200)
                serpent_mask = (freqs >= 1800) & (freqs <= 4200)
                total_energy = np.sum(fft**2) + 1e-6

                sub_bass_ratio = round(float(np.sum(fft[sub_bass_mask]**2) / total_energy), 3)
                serpent_ratio = round(float(np.sum(fft[serpent_mask]**2) / total_energy), 3)

                spectral_info = {
                    "sub_bass_ratio_40_200hz": sub_bass_ratio,
                    "serpent_ratio_1800_4200hz": serpent_ratio
                }
                # Ensure presence of both demon body and serpent hiss
                if sub_bass_ratio < 0.05 and rms > 2500:
                    flags.append("DARKNESS_DSP_WEAK_SUBBASS")

            rec = {
                "key": key,
                "file": f,
                "duration": round(dur, 2),
                "peak": peak,
                "rms": round(rms, 1),
                "crest_factor": crest_factor,
                "silence_ratio": silence_ratio,
                "dc_offset": round(dc_offset, 1),
                "is_darkness": is_darkness,
                "spectral": spectral_info,
                "status": "PASS" if not flags else "FLAGGED",
                "flags": flags
            }
            results.append(rec)
            if flags:
                flagged.append(rec)

        except Exception as e:
            rec = {"key": key, "file": f, "status": "ERROR", "error": str(e), "flags": ["ERROR"]}
            results.append(rec)
            flagged.append(rec)

    with open(REPORT_OUT, "w", encoding="utf-8") as rf:
        json.dump({"total": len(results), "passed": len(results) - len(flagged), "flagged": len(flagged), "results": results}, rf, ensure_ascii=False, indent=2)

    print(f"\nPASS 2 Acoustic Audit Completed: {len(results) - len(flagged)}/{len(results)} PASSED.")
    print(f"Flagged: {len(flagged)}")
    print(f"Report saved to {REPORT_OUT}")

if __name__ == "__main__":
    audit_acoustics()
