"""Darkness II Polish Dubbing Batch Generator (Pocket-TTS Polish 6L).
Directly mirrors the Singularity VR xlingual dubbing pipeline:
Original EN voice actors serve as voice clone donors speaking Polish text.
Outputs: audio/polish/story_voicepack_xlingual/<key>.wav (24 kHz mono) + manifest_xlingual.jsonl.
"""

import os
import sys
import time
import json
import numpy as np

POCKET_TOOLS = r"C:\Users\Trilex\vr-mods\.pocket_tools"
if os.path.exists(POCKET_TOOLS):
    sys.path.insert(0, POCKET_TOOLS)
os.environ["HF_HUB_OFFLINE"] = "1"

AUDIO_BASE = r"C:\Users\Trilex\Darkness2VR\audio\polish"
EN_REF_DIR = os.path.join(AUDIO_BASE, "story_en_reference")
OUT_DIR = os.path.join(AUDIO_BASE, "story_voicepack_xlingual")
MANIFEST_IN = os.path.join(AUDIO_BASE, "manifest_story_pl.jsonl")
MANIFEST_OUT = os.path.join(OUT_DIR, "manifest_xlingual.jsonl")
DONORS_DIR = os.path.join(AUDIO_BASE, "character_donors")

os.makedirs(OUT_DIR, exist_ok=True)
os.makedirs(DONORS_DIR, exist_ok=True)


def get_donor_wav(entry):
    """Returns the reference audio donor path for the given entry.
    Prefers the line's own original EN audio file (self-donor).
    Falls back to character-specific hero donor if line file is missing or too short.
    """
    key = entry["key"]
    speaker = entry.get("speaker", "unknown")

    # For The Darkness, use high-emotion furious donor + serpent kobra hybrid DSP
    if speaker == "darkness" or "darkness" in key.lower():
        darkness_base = os.path.join(DONORS_DIR, "darkness_base_furious.wav")
        if os.path.exists(darkness_base):
            return darkness_base

    # 1. Self donor
    self_path = os.path.join(EN_REF_DIR, f"{key}.wav")
    if os.path.exists(self_path) and os.path.getsize(self_path) > 4000:
        return self_path

    # Also check if XX version exists for non-XX key
    if not key.endswith("XX"):
        xx_path = os.path.join(EN_REF_DIR, f"{key}XX.wav")
        if os.path.exists(xx_path) and os.path.getsize(xx_path) > 4000:
            return xx_path

    # 2. Hero character donor fallback
    speaker_donor = os.path.join(DONORS_DIR, f"{speaker}_donor.wav")
    if os.path.exists(speaker_donor) and os.path.getsize(speaker_donor) > 4000:
        return speaker_donor

    # 3. Default fallback donor
    default_donor = os.path.join(DONORS_DIR, "jackie_donor.wav")
    if os.path.exists(default_donor):
        return default_donor

    return None


def run_batch(limit=None):
    if not os.path.exists(MANIFEST_IN):
        print(f"Error: Manifest not found at {MANIFEST_IN}")
        return

    entries = []
    with open(MANIFEST_IN, "r", encoding="utf-8") as f:
        for line in f:
            if line.strip():
                entries.append(json.loads(line))
    print(f"Loaded {len(entries)} entries from manifest.")

    # Check already completed
    done = set()
    if os.path.exists(MANIFEST_OUT):
        with open(MANIFEST_OUT, "r", encoding="utf-8") as f:
            for line in f:
                if line.strip():
                    try:
                        done.add(json.loads(line)["key"])
                    except Exception:
                        pass
    print(f"Already completed: {len(done)} lines.")

    from pocket_tts import TTSModel
    from scipy.io import wavfile
    from tools.audio.d2_respell import respell_for_tts, serpentize_darkness
    from tools.audio.d2_darkness_fx import apply_darkness_fx
    import subprocess

    FFMPEG = r"C:\Users\Trilex\AppData\Local\Microsoft\WinGet\Packages\Gyan.FFmpeg_Microsoft.Winget.Source_8wekyb3d8bbwe\ffmpeg-9.0.2-full_build\bin\ffmpeg.exe"

    print("Loading Pocket-TTS Polish 6L model...")
    model = TTSModel.load_model(
        config="hf://shefowl/pocket-tts-polish-6l/config.yaml",
        temp=0.65,
        quantize=True,
    )
    print("Pocket-TTS ready.")

    t_all = time.time()
    made = 0
    with open(MANIFEST_OUT, "a", encoding="utf-8") as out_m:
        for entry in entries:
            key = entry["key"]
            out_file = os.path.join(OUT_DIR, f"{key}.wav")
            if key in done or (os.path.exists(out_file) and os.path.getsize(out_file) > 1000):
                continue

            text_pl = entry.get("text_pl", "").strip()
            if not text_pl:
                continue

            speaker = entry.get("speaker", "").lower()
            is_darkness = speaker == "darkness" or "darkness" in key.lower()

            ref_wav = get_donor_wav(entry)
            if not ref_wav or not os.path.exists(ref_wav):
                print(f"SKIP [NO DONOR]: {key} ({speaker})")
                continue

            # Apply phonetic respelling (e.g. Jackie -> Dżeki, Jenny -> Dżeni, Estacado -> Estakado)
            tts_text = respell_for_tts(text_pl)
            if is_darkness:
                tts_text = serpentize_darkness(tts_text)

            t0 = time.time()
            temp_raw = out_file + ".raw.wav"
            try:
                state = model.get_state_for_audio_prompt(ref_wav)
                audio = model.generate_audio(state, tts_text)
                wavfile.write(temp_raw, model.sample_rate, audio.numpy().squeeze())

                # Post-processing:
                # 1. If Darkness -> apply Serpent-Demon (Kobra z Piekieł) DSP
                # 2. Else -> normalize to PCM16 -1 dBFS
                if is_darkness:
                    apply_darkness_fx(temp_raw, out_file, preset="serpent_kobra")
                else:
                    cmd = [
                        FFMPEG,
                        "-y",
                        "-i",
                        temp_raw,
                        "-filter_complex",
                        "alimiter=limit=0.89",
                        "-ac",
                        "1",
                        "-ar",
                        "24000",
                        out_file,
                    ]
                    subprocess.run(cmd, check=True, capture_output=True)

                if os.path.exists(temp_raw):
                    os.remove(temp_raw)
            except Exception as ex:
                print(f"FAIL: {key} -> {type(ex).__name__}: {ex}")
                if os.path.exists(temp_raw):
                    os.remove(temp_raw)
                continue

            gen_sec = round(time.time() - t0, 2)
            rec = dict(entry)
            rec["donor_used"] = os.path.basename(ref_wav)
            rec["voice_engine"] = "Pocket-TTS Polish 6L temp=0.75" + (" (Serpent-Demon Kobra FX)" if is_darkness else "")
            rec["text_respelled"] = tts_text
            rec["gen_seconds"] = gen_sec
            out_m.write(json.dumps(rec, ensure_ascii=False) + "\n")
            out_m.flush()

            made += 1
            if made % 25 == 0 or made == 1:
                elapsed_min = (time.time() - t_all) / 60
                print(f"Progress: {made} lines generated ({elapsed_min:.1f} min)")

            if limit and made >= limit:
                print(f"Reached test limit of {limit} lines.")
                break

    total_min = (time.time() - t_all) / 60
    print(f"Finished batch: {made} new lines generated in {total_min:.1f} min.")


if __name__ == "__main__":
    limit = int(sys.argv[1]) if len(sys.argv) > 1 else None
    run_batch(limit)
