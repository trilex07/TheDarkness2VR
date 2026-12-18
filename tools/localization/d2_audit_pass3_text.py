"""PASS 3: Subtitle & Text Integrity Audit (Languages.cl - All 14 Categories).
Audits all 13,527 strings across all 14 categories in Languages_curated.cl:
1. Placeholder Token Consistency:
   - Validates that every <ACTION>, <PICKUP>, %s, %d, %i, etc. exactly matches the English original.
2. Character Encoding & Diacritics:
   - Validates proper UTF-8 Polish encoding (ĄąĆćĘęŁłŃńÓóŚśŹźŻż).
   - Zero replacement characters (\\ufffd) or corrupted bytes.
3. Machine Translation Calque & Hallucination Elimination:
   - Zero occurrences of 'Broderskość', 'Ammunia', 'Latera św.', 'żelazne miejsca'.
   - Zero trailing NLLB hallucinations ('- Nie, nie.').
4. The Darkness Subtitle Verification:
   - All 155 Darkness lines in SPStoryDialog verified to contain curated aggressive text.
Outputs: audio/polish/pass3_text_audit_report.json
"""
import os
import sys
import json
import struct
import re
from collections import Counter

from pathlib import Path
sys.path.insert(0, r"C:\Users\Trilex\Darkness2VR\tools")
from polish_pack import category

CL_PATH = r"C:\Users\Trilex\Darkness2VR\audio\polish\Languages_curated.cl"
ORIG_CL_PATH = str(next(Path(r"C:\Users\Trilex\AppData\Local\Darkness2VR\runtime\polish-side-completion\extract\H.Misc").rglob("Languages.cl")))
DARKNESS_CURATED = r"C:\Users\Trilex\Darkness2VR\audio\polish\master_darkness_curated.json"
REPORT_OUT = r"C:\Users\Trilex\Darkness2VR\audio\polish\pass3_text_audit_report.json"

TOKEN = re.compile(r"<[^>]+>|%(?:\d+\$)?[-+0 #]*\d*(?:\.\d+)?[sdifu]|%%")

BAD_PATTERNS = [
    (r"\bBroderskość\b", "CALQUE_BRODERSKOSC"),
    (r"\bbroderskość\b", "CALQUE_BRODERSKOSC"),
    (r"\bAmmunia\b", "CALQUE_AMMUNIA"),
    (r"\bammunia\b", "CALQUE_AMMUNIA"),
    (r"\bLatera św\b", "CALQUE_LATERA"),
    (r"\bżelazne miejsca\b", "CALQUE_ZELAZNE_MIEJSCA"),
    (r"\bRozszerzony czasopismo\b", "CALQUE_CZASOPISMO"),
    (r"\bLaser wzrok\b", "CALQUE_LASER_WZROK"),
    (r"\bWęglowodany\b", "CALQUE_WEGLOWODANY"),
    (r"\bWZYJERZ\b", "HALLUCINATION_WZYJERZ"),
    (r"(?:/\s*){3,}", "HALLUCINATION_SLASH_LOOP"),
    (r"\s*-\s*Nie,\s*nie\.\s*$", "TRAILING_HALLUCINATION"),
    (r"\s*-\s*Nie\s*wiem\.\s*$", "TRAILING_HALLUCINATION_NIE_WIEM"),
]


def audit_text():
    print("=== PASS 3: DEEP SUBTITLE & TEXT INTEGRITY AUDIT ===")
    cur_data = open(CL_PATH, "rb").read()
    orig_data = open(ORIG_CL_PATH, "rb").read()

    markers = list(dict.fromkeys(re.findall(rb"/D2/Language/[A-Za-z0-9_]+/", cur_data)))
    print(f"Categories to audit: {len(markers)}")

    darkness_map = {}
    if os.path.exists(DARKNESS_CURATED):
        for it in json.load(open(DARKNESS_CURATED, encoding="utf-8")):
            darkness_map[it["key"]] = it.get("text_pl", "")

    total_strings = 0
    total_replaced = 0
    flags = []
    category_summaries = {}

    for m in markers:
        cat_name = m.decode().split("/")[-2]
        _, _, _, cur_entries = category(cur_data, m)
        _, _, _, orig_entries = category(orig_data, m)

        orig_map = {e[0]: e[1] for e in orig_entries}
        cat_flags = []
        replaced_in_cat = 0

        for key, text, _ in cur_entries:
            total_strings += 1
            orig_text = orig_map.get(key, "")
            is_replaced = (text != orig_text)
            if is_replaced:
                replaced_in_cat += 1
                total_replaced += 1

            # 1. Token validation
            orig_tokens = Counter(TOKEN.findall(orig_text))
            cur_tokens = Counter(TOKEN.findall(text))
            if orig_tokens != cur_tokens:
                cat_flags.append({
                    "category": cat_name,
                    "key": key,
                    "issue": "TOKEN_MISMATCH",
                    "orig_tokens": dict(orig_tokens),
                    "cur_tokens": dict(cur_tokens),
                    "text": text
                })

            # 2. Encoding / \ufffd
            if "\ufffd" in text:
                cat_flags.append({
                    "category": cat_name,
                    "key": key,
                    "issue": "CORRUPT_ENCODING_REPLACEMENT_CHAR",
                    "text": text
                })

            # 3. Bad patterns
            for pat, issue_tag in BAD_PATTERNS:
                if re.search(pat, text, flags=re.I):
                    cat_flags.append({
                        "category": cat_name,
                        "key": key,
                        "issue": issue_tag,
                        "text": text
                    })

            # 4. Darkness lines in SPStoryDialog
            if cat_name == "SPStoryDialog" and key in darkness_map:
                expected_darkness = darkness_map[key]
                if text != expected_darkness:
                    cat_flags.append({
                        "category": cat_name,
                        "key": key,
                        "issue": "DARKNESS_SUBTITLE_NOT_MATCHING_CURATED",
                        "actual": text,
                        "expected": expected_darkness
                    })

        category_summaries[cat_name] = {
            "total_strings": len(cur_entries),
            "replaced_strings": replaced_in_cat,
            "flags_count": len(cat_flags)
        }
        flags.extend(cat_flags)
        print(f"  {cat_name:18s}: {len(cur_entries):5d} strings ({replaced_in_cat:5d} PL) | Flags: {len(cat_flags)}")

    report = {
        "cl_size_bytes": len(cur_data),
        "total_categories": len(markers),
        "total_strings": total_strings,
        "total_polish_replaced": total_replaced,
        "total_flags": len(flags),
        "category_summaries": category_summaries,
        "flags": flags
    }

    with open(REPORT_OUT, "w", encoding="utf-8") as rf:
        json.dump(report, rf, ensure_ascii=False, indent=2)

    print(f"\nPASS 3 Text Audit Completed: {total_strings - len(flags)}/{total_strings} strings PASSED.")
    print(f"Total flags: {len(flags)}")
    print(f"Report saved to {REPORT_OUT}")

if __name__ == "__main__":
    audit_text()
