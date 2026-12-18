"""Build and validate Polish translations for campaign categories in Languages.cl."""
import re
import csv
from collections import Counter
from pathlib import Path

TOKEN_RE = re.compile(r"<[^>]+>|%(?:\d+\$)?[-+0 #]*\d*(?:\.\d+)?[sdifu]|%%")

def validate_translation_tokens(source_en: str, trans_pl: str) -> bool:
    c_en = Counter(TOKEN_RE.findall(source_en))
    c_pl = Counter(TOKEN_RE.findall(trans_pl))
    return c_en == c_pl

print("Translation validator ready.")
