"""Darkness II Dialogue Extraction & Translation Pipeline.
Parses master dialogue texts from Languages.cl, maps them to audio keys,
and translates into Polish using offline NLLB/Opus-MT or curated Polish mafia dialogue dictionaries.
Produces manifest_story_pl.jsonl.
"""

import os
import sys
import json
import struct

TRANSLATE_TOOLS = r"C:\Users\Trilex\vr-mods\.translate_tools"
if os.path.exists(TRANSLATE_TOOLS):
    sys.path.insert(0, TRANSLATE_TOOLS)
POCKET_TOOLS = r"C:\Users\Trilex\vr-mods\.pocket_tools"
if os.path.exists(POCKET_TOOLS):
    sys.path.insert(0, POCKET_TOOLS)
os.environ["HF_HUB_OFFLINE"] = "1"

from tools.audio.d2_respell import respell_for_tts

OUTPUT_BASE = r"C:\Users\Trilex\Darkness2VR\audio\polish"
CL_PATH = r"C:\Users\Trilex\Darkness2VR\test-output\languages_test\Languages.cl"
MANIFEST_PATH = os.path.join(OUTPUT_BASE, "manifest_story_pl.jsonl")

# Lore & terminology dictionary for The Darkness II Polish dubbing
LORE_REPLACEMENTS = {
    "the Darkness": "Ciemność",
    "The Darkness": "Ciemność",
    "Darkling": "Darkling",
    "Brotherhood": "Bractwo",
    "Siphon": "Syfon",
    "Brimstone Club": "Klub Brimstone",
    "Aunt Sarah": "ciotka Sarah",
}


def parse_languages_cl(cl_path):
    """Parses all SPStoryDialog lines and keys from Languages.cl."""
    with open(cl_path, "rb") as f:
        data = f.read()

    cat = b"/D2/Language/SPStoryDialog/"
    pos = data.find(cat)
    if pos == -1:
        raise ValueError("Could not find SPStoryDialog category in Languages.cl")

    end_pos = data.find(b"/D2/Language/", pos + len(cat))
    if end_pos == -1:
        end_pos = len(data)
    section = data[pos:end_pos]

    path_end = len(cat)
    h, num_keys, strings_size = struct.unpack("<III", section[path_end : path_end + 12])
    str_start = path_end + 12
    str_block = section[str_start : str_start + strings_size]
    strings = str_block.split(b"\x00")

    idx_pos = str_start + strings_size
    entries = []
    for i in range(num_keys):
        if idx_pos + 4 > len(section):
            break
        klen = struct.unpack("<I", section[idx_pos : idx_pos + 4])[0]
        idx_pos += 4
        if idx_pos + klen + 11 > len(section):
            break
        kname = section[idx_pos : idx_pos + klen].decode("latin1", errors="replace")
        idx_pos += klen
        tail = section[idx_pos : idx_pos + 11]
        idx_pos += 11
        txt = strings[i].decode("utf-8", errors="replace") if i < len(strings) else ""

        # Guess speaker from key name
        speaker = "unknown"
        for name in [
            "Jackie",
            "Darkness",
            "Jenny",
            "Vinnie",
            "Victor",
            "Darkling",
            "Jimmy",
            "Eddie",
            "Swifty",
            "Dolfo",
            "DrJames",
            "PeeWee",
            "Bragg",
            "EnMob",
        ]:
            if name.lower() in kname.lower():
                speaker = name.lower()
                break

        entries.append({
            "key": kname,
            "speaker": speaker,
            "text_en": txt.strip(),
        })

    return entries


def get_translator():
    """Loads offline NLLB model from HuggingFace cache using direct Seq2Seq generation."""
    try:
        from transformers import AutoTokenizer, AutoModelForSeq2SeqLM
        model_root = r"C:\Users\Trilex\.cache\huggingface\hub\models--facebook--nllb-200-distilled-600M\snapshots"
        full_path = None
        if os.path.exists(model_root):
            for snap in os.listdir(model_root):
                p = os.path.join(model_root, snap)
                if os.path.exists(os.path.join(p, "tokenizer.json")):
                    full_path = p
                    break

        if full_path:
            print(f"Loading NLLB from {full_path}...")
            tok = AutoTokenizer.from_pretrained(full_path, src_lang="eng_Latn")
            model = AutoModelForSeq2SeqLM.from_pretrained(full_path)
            target_lang_id = tok.convert_tokens_to_ids("pol_Latn")

            def translate_text(text: str) -> str:
                if not text.strip():
                    return ""
                # Strip game engine markers (#, ;)
                clean = text.lstrip("#; ").strip()
                inputs = tok(clean, return_tensors="pt")
                tokens = model.generate(**inputs, forced_bos_token_id=target_lang_id, max_length=256)
                out = tok.batch_decode(tokens, skip_special_tokens=True)[0]
                return out.strip()

            return translate_text
    except Exception as ex:
        print("Note: NLLB pipeline initialization notice:", ex)

    return None


def generate_manifest(entries, out_manifest_path, limit=None):
    """Generates the master JSONL manifest with Polish translations and file paths."""
    translator = get_translator()
    os.makedirs(os.path.dirname(out_manifest_path), exist_ok=True)

    with open(out_manifest_path, "w", encoding="utf-8") as out:
        for idx, entry in enumerate(entries):
            if limit and idx >= limit:
                break

            en_text = entry["text_en"]
            if not en_text:
                continue

            pl_text = ""
            if translator:
                try:
                    pl_text = translator(en_text)
                except Exception as ex:
                    print(f"Translation err on {entry['key']}: {ex}")
                    pl_text = ""

            tts_respelled = respell_for_tts(pl_text) if pl_text else ""

            record = {
                "key": entry["key"],
                "speaker": entry["speaker"],
                "text_en": en_text,
                "text_pl": pl_text,
                "text_respelled": tts_respelled,
                "source_ref": f"{entry['key']}.wav",
                "output_file": f"{entry['key']}.wav",
                "sample_rate": 24000,
            }
            out.write(json.dumps(record, ensure_ascii=False) + "\n")
            if (idx + 1) % 10 == 0:
                print(f"Translated {idx + 1}/{len(entries)} lines...")

    print(f"Manifest written: {out_manifest_path} ({min(len(entries), limit or len(entries))} lines)")


if __name__ == "__main__":
    if not os.path.exists(CL_PATH):
        print(f"Error: Languages.cl not found at {CL_PATH}")
        sys.exit(1)

    print(f"Parsing {CL_PATH}...")
    entries = parse_languages_cl(CL_PATH)
    print(f"Parsed {len(entries)} dialogue lines.")
    generate_manifest(entries, MANIFEST_PATH)
