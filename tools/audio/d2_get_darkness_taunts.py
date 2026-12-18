"""Extracts and translates aggressive, insulting, and menacing lines spoken by The Darkness.
"""

import os
import sys
import json
import re

sys.path.insert(0, r"C:\Users\Trilex\Darkness2VR")
sys.path.insert(0, r"C:\Users\Trilex\Darkness2VR\tools\audio")

from tools.audio.d2_translate_pipeline import parse_languages_cl, get_translator, CL_PATH
from tools.audio.d2_respell import respell_for_tts, serpentize_darkness

def extract_darkness_taunts():
    entries = parse_languages_cl(CL_PATH)
    darkness_lines = [e for e in entries if e["speaker"] == "darkness" or "darkness" in e["key"].lower()]
    print(f"Total Darkness lines in SPStoryDialog: {len(darkness_lines)}")

    keywords = [
        "die", "kill", "burn", "suffer", "tear", "flesh", "blood", "heart", "rip",
        "weak", "fool", "coward", "pathetic", "mine", "fuck", "rot", "hell",
        "scream", "pain", "feed", "devour", "gut", "useless", "corpse", "destroy",
        "eat", "hate", "meat", "break", "beg", "crush", "bleed", "drown", "crawl",
        "feast", "slave", "puny", "lies", "dead", "traitor", "scum", "worm"
    ]

    selected = []
    for e in darkness_lines:
        txt = e["text_en"].strip()
        txt_lower = txt.lower()
        if any(k in txt_lower for k in keywords) or "!" in txt:
            selected.append(e)

    print(f"Filtered {len(selected)} menacing/aggressive lines.")
    
    # Load translator
    translator = get_translator()
    
    results = []
    for e in selected:
        en = e["text_en"].lstrip("#; ").strip()
        pl = translator(en) if translator else ""
        # Clean lore terms
        pl = pl.replace("the Darkness", "Ciemność").replace("The Darkness", "Ciemność")
        pl_respelled = respell_for_tts(pl)
        pl_serpent = serpentize_darkness(pl_respelled)
        
        results.append({
            "key": e["key"],
            "text_en": en,
            "text_pl": pl,
            "text_serpent": pl_serpent
        })

    out_file = r"C:\Users\Trilex\Darkness2VR\audio\polish\darkness_aggressive_lines.json"
    with open(out_file, "w", encoding="utf-8") as f:
        json.dump(results, f, ensure_ascii=False, indent=2)

    print(f"Saved {len(results)} translated lines to {out_file}")

if __name__ == "__main__":
    extract_darkness_taunts()
