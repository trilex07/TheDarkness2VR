"""Darkness II Complete Polish Dubbing Pipeline.
1. Translates all SPStoryDialog lines with NLLB + Mobster & Demonic Vulgarity Adaptation.
2. Injects curated Kobra z Piekieł translations for The Darkness.
3. Applies phonetic respelling (Jackie -> Dżeki, Jenny -> Dżeni, Estacado -> Estakado, etc.).
4. Batch-synthesizes all lines with Pocket-TTS Polish 6L using original voice donors.
5. Processes The Darkness audio with Kobra z Piekieł DSP (deep pitch + warm serpent hiss).
"""

import os
import sys
import time
import json
import re
import struct
import subprocess
import wave
import numpy as np

sys.path.insert(0, r"C:\Users\Trilex\Darkness2VR")
POCKET_TOOLS = r"C:\Users\Trilex\vr-mods\.pocket_tools"
if os.path.exists(POCKET_TOOLS):
    sys.path.insert(0, POCKET_TOOLS)
os.environ["HF_HUB_OFFLINE"] = "1"

from tools.audio.d2_respell import respell_for_tts, serpentize_darkness
from tools.audio.d2_darkness_fx import apply_darkness_fx
from tools.audio.d2_translate_pipeline import parse_languages_cl

AUDIO_BASE = r"C:\Users\Trilex\Darkness2VR\audio\polish"
EN_REF_DIR = os.path.join(AUDIO_BASE, "story_en_reference")
DONORS_DIR = os.path.join(AUDIO_BASE, "character_donors")
OUT_DIR = os.path.join(AUDIO_BASE, "story_voicepack_xlingual")
MANIFEST_PL = os.path.join(AUDIO_BASE, "manifest_story_pl.jsonl")
MANIFEST_OUT = os.path.join(OUT_DIR, "manifest_xlingual.jsonl")
CURATED_DARKNESS_FILE = os.path.join(AUDIO_BASE, "darkness_curated_lines.json")
CL_PATH = r"C:\Users\Trilex\Darkness2VR\test-output\languages_test\Languages.cl"

FFMPEG = r"C:\Users\Trilex\AppData\Local\Microsoft\WinGet\Packages\Gyan.FFmpeg_Microsoft.Winget.Source_8wekyb3d8bbwe\ffmpeg-9.0.2-full_build\bin\ffmpeg.exe"

os.makedirs(OUT_DIR, exist_ok=True)
os.makedirs(DONORS_DIR, exist_ok=True)

# Mobster & Street Slang Polish Enhancer
# Injects authentic 18+ gangster/mobster profanity for Cosa Nostra & Darkling
MOBSTER_VULGARISMS = [
    (r"\bwhat the hell\b", "co do kurwy", re.I),
    (r"\bwhat the fuck\b", "co do kurwy", re.I),
    (r"\bwho the hell\b", "kto do kurwy", re.I),
    (r"\bwho the fuck\b", "kto do kurwy", re.I),
    (r"\bget the hell out\b", "spierdalać stąd", re.I),
    (r"\bget the fuck out\b", "wypierdalać stąd", re.I),
    (r"\bdammit\b", "kurwa", re.I),
    (r"\bdamn it\b", "kurwa", re.I),
    (r"\bdamn\b", "kurwa", re.I),
    (r"\bbastards\b", "skurwysyny", re.I),
    (r"\bbastard\b", "skurwiel", re.I),
    (r"\bson of a bitch\b", "skurwysyn", re.I),
    (r"\basshole\b", "chuj", re.I),
    (r"\bassholes\b", "chuje", re.I),
    (r"\bprick\b", "chuj", re.I),
    (r"\bbullshit\b", "pierdolenie", re.I),
    (r"\bshit\b", "gówno", re.I),
]

def adapt_mobster_text(text_pl: str, text_en: str, speaker: str) -> str:
    """Polishes Polish translations for mobsters (Vinnie, Jackie, Johnny, Frankie, thugs, Darkling)
    to match the brutal 18+ gangster underworld tone."""
    t = text_pl

    # Replace mild/stiff Polish translations with authentic mobster expressions
    replacements = [
        (r"\bdo diabła\b", "kurwa"),
        (r"\bdo cholery\b", "do kurwy nędzy"),
        (r"\bcholera\b", "kurwa"),
        (r"\bdraniu\b", "skurwielu"),
        (r"\bdranie\b", "skurwysyny"),
        (r"\bgłupcze\b", "idioto"),
        (r"\bpogrzebany\b", "zakopany"),
        (r"\bwynocha\b", "spieprzaj"),
    ]
    for pat, repl in replacements:
        t = re.sub(pat, repl, t, flags=re.I)

    # Check if original had strong English cursing and ensure Polish has punch
    en_low = text_en.lower()
    if "fuck" in en_low and "kurw" not in t.lower() and "jeb" not in t.lower():
        t = t + ", kurwa!"
    elif "bastard" in en_low and "skurw" not in t.lower():
        t = re.sub(r"\bten facet\b", "ten skurwiel", t, flags=re.I)

    return t


def write_wav_pcm16(path, sample_rate, data):
    """Writes float32 audio tensor/array as standard 16-bit PCM WAV."""
    if hasattr(data, 'numpy'):
        data = data.numpy()
    data = data.squeeze()
    int16_data = (np.clip(data, -1.0, 1.0) * 32767).astype(np.int16)
    with wave.open(path, 'wb') as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sample_rate)
        wf.writeframes(int16_data.tobytes())



def translate_all_lines(entries, limit=None):
    """Batched NLLB translation with curated Darkness injection and mobster vulgarity."""
    print("Loading curated Darkness lines...")
    curated_map = {}
    if os.path.exists(CURATED_DARKNESS_FILE):
        with open(CURATED_DARKNESS_FILE, "r", encoding="utf-8") as f:
            for item in json.load(f):
                curated_map[item["key"]] = item

    print(f"Loaded {len(curated_map)} curated Darkness lines.")

    # Check existing manifest to avoid re-translating lines
    existing = {}
    if os.path.exists(MANIFEST_PL):
        with open(MANIFEST_PL, "r", encoding="utf-8") as f:
            for line in f:
                if line.strip():
                    item = json.loads(line)
                    if item.get("text_pl"):
                        existing[item["key"]] = item

    target_entries = entries[:limit] if limit else entries

    to_translate = []
    for e in target_entries:
        k = e["key"]
        if k in existing:
            continue
        if k in curated_map:
            continue
        to_translate.append(e)

    print(f"Lines to translate via batched NLLB: {len(to_translate)} (Already done / curated: {len(target_entries) - len(to_translate)})")

    if to_translate:
        from transformers import AutoTokenizer, AutoModelForSeq2SeqLM
        full_path = r"C:\Users\Trilex\.cache\huggingface\hub\models--facebook--nllb-200-distilled-600M\snapshots\f8d333a098d19b4fd9a8b18f94170487ad3f821d"
        print(f"Loading NLLB from {full_path}...")
        tok = AutoTokenizer.from_pretrained(full_path, src_lang="eng_Latn")
        model = AutoModelForSeq2SeqLM.from_pretrained(full_path)
        target_lang_id = tok.convert_tokens_to_ids("pol_Latn")

        batch_size = 32
        for i in range(0, len(to_translate), batch_size):
            chunk = to_translate[i : i + batch_size]
            clean_texts = [c["text_en"].lstrip("#; ").strip() for c in chunk]

            # Replace empty with placeholder
            safe_texts = [t if t else "." for t in clean_texts]
            inputs = tok(safe_texts, return_tensors="pt", padding=True, truncation=True, max_length=128)
            tokens = model.generate(**inputs, forced_bos_token_id=target_lang_id, max_length=128, num_beams=1)
            outs = tok.batch_decode(tokens, skip_special_tokens=True)

            for c, pl in zip(chunk, outs):
                pl_clean = pl.strip()
                if pl_clean == ".":
                    pl_clean = ""
                # Adapt mobster / horror tone
                pl_adapted = adapt_mobster_text(pl_clean, c["text_en"], c["speaker"])
                existing[c["key"]] = {
                    "key": c["key"],
                    "speaker": c["speaker"],
                    "text_en": c["text_en"],
                    "text_pl": pl_adapted,
                }

            print(f"Translated {min(i + batch_size, len(to_translate))}/{len(to_translate)} lines...")

    # Build master manifest
    final_manifest = []
    for e in entries:
        k = e["key"]
        speaker = e["speaker"]
        en_text = e["text_en"]

        if k in curated_map:
            pl_text = curated_map[k]["text_pl"]
        elif k in existing:
            pl_text = existing[k]["text_pl"]
        else:
            pl_text = ""

        # Lore fixes
        pl_text = pl_text.replace("the Darkness", "Ciemność").replace("The Darkness", "Ciemność")
        pl_text = pl_text.replace("the Brotherhood", "Bractwo").replace("The Brotherhood", "Bractwo")

        # Phonetic respelling
        tts_text = respell_for_tts(pl_text)

        # Serpentize for Darkness
        if speaker == "darkness" or "darkness" in k.lower():
            tts_text = serpentize_darkness(tts_text)

        final_manifest.append({
            "key": k,
            "speaker": speaker,
            "text_en": en_text,
            "text_pl": pl_text,
            "text_respelled": tts_text,
            "source_ref": f"{k}.wav",
            "output_file": f"{k}.wav",
            "sample_rate": 24000,
        })

    with open(MANIFEST_PL, "w", encoding="utf-8") as f:
        for item in final_manifest:
            f.write(json.dumps(item, ensure_ascii=False) + "\n")

    print(f"Master manifest saved with {len(final_manifest)} lines to {MANIFEST_PL}")
    return final_manifest


def get_donor_path(entry):
    """Finds the best voice donor reference WAV for the given dialogue entry."""
    key = entry["key"]
    speaker = entry.get("speaker", "unknown")

    # The Darkness always uses high-emotion furious delivery donor
    if speaker == "darkness" or "darkness" in key.lower():
        furious = os.path.join(DONORS_DIR, "darkness_base_furious.wav")
        if os.path.exists(furious):
            return furious

    # 1. Exact original self-donor from game audio
    self_wav = os.path.join(EN_REF_DIR, f"{key}.wav")
    if os.path.exists(self_wav) and os.path.getsize(self_wav) > 4000:
        return self_wav

    # Check non-XX fallback
    if key.endswith("XX"):
        base_k = key[:-2]
        base_wav = os.path.join(EN_REF_DIR, f"{base_k}.wav")
        if os.path.exists(base_wav) and os.path.getsize(base_wav) > 4000:
            return base_wav

    # 2. Hero character donor
    hero_wav = os.path.join(DONORS_DIR, f"{speaker}_donor.wav")
    if os.path.exists(hero_wav) and os.path.getsize(hero_wav) > 4000:
        return hero_wav

    # 3. Default fallback donor
    default_donor = os.path.join(DONORS_DIR, "jackie_donor.wav")
    return default_donor if os.path.exists(default_donor) else None


def run_batch_synthesis(manifest_entries, limit=None):
    """Runs Pocket-TTS synthesis across all lines with DSP post-processing."""
    from pocket_tts import TTSModel

    print("Initializing Pocket-TTS Polish 6L...")
    model = TTSModel.load_model(config="hf://shefowl/pocket-tts-polish-6l/config.yaml", temp=0.75, quantize=True)

    done_count = 0
    total = min(len(manifest_entries), limit or len(manifest_entries))
    t_start = time.time()

    for idx, entry in enumerate(manifest_entries):
        if limit and idx >= limit:
            break

        key = entry.get("key", "").strip()
        if not key:
            continue
        speaker = entry.get("speaker", "unknown")
        out_wav = os.path.join(OUT_DIR, f"{key}.wav")

        if os.path.exists(out_wav) and os.path.getsize(out_wav) > 1000:
            done_count += 1
            continue

        tts_text = entry.get("text_respelled", "").strip()
        if not tts_text:
            continue

        donor_wav = get_donor_path(entry)
        if not donor_wav or not os.path.exists(donor_wav):
            continue

        is_darkness = speaker == "darkness" or "darkness" in key.lower()
        temp_raw = out_wav + ".raw.wav"

        try:
            state = model.get_state_for_audio_prompt(donor_wav)
            audio = model.generate_audio(state, tts_text)
            write_wav_pcm16(temp_raw, model.sample_rate, audio)

            if is_darkness:
                apply_darkness_fx(temp_raw, out_wav, preset="serpent_kobra")
            else:
                # Standard normalization to -1 dBFS PCM16 mono
                cmd = [
                    FFMPEG, "-y", "-i", temp_raw,
                    "-af", "loudnorm=I=-16:TP=-1.0:LRA=11",
                    "-ac", "1", "-ar", "24000", out_wav
                ]
                subprocess.run(cmd, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)

            if os.path.exists(temp_raw):
                os.remove(temp_raw)

            done_count += 1
            if done_count % 10 == 0:
                elapsed = time.time() - t_start
                rate = done_count / max(1, elapsed)
                remaining = (total - done_count) / max(0.01, rate)
                print(f"[{done_count}/{total}] Dubbed {key} ({speaker}). Speed: {rate:.1f} lines/s, ETA: {remaining/60:.1f} min")

        except Exception as ex:
            print(f"Error dubbing {key}: {ex}")
            if os.path.exists(temp_raw):
                os.remove(temp_raw)

    print(f"\nDubbing batch complete! Total dubbed files in {OUT_DIR}: {done_count}")


if __name__ == "__main__":
    print("=== THE DARKNESS II POLISH DUBBING PIPELINE ===")
    entries = parse_languages_cl(CL_PATH)
    print(f"Parsed {len(entries)} dialogue lines from {CL_PATH}")

    limit_arg = int(sys.argv[1]) if len(sys.argv) > 1 and sys.argv[1].isdigit() else None

    # Step 1: Translate and build manifest
    manifest = translate_all_lines(entries, limit=limit_arg)

    # Step 2: Run synthesis
    run_batch_synthesis(manifest, limit=limit_arg)
