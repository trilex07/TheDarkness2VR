"""Phonetic Respelling and Normalization for The Darkness II Polish TTS.
Ensures English proper names and terms are rendered with natural Polish phonetics
so that Pocket-TTS Polish 6L pronounces them accurately (e.g. Jackie -> Dżeki).
"""

import re

# Ordered replacement list: inflected forms first, then base forms
# Format: (pattern, replacement, case_sensitive_flag)
PHONETIC_RULES = [
    # Jackie
    (r"\bJackie['’]ego\b", "Dżekiego"),
    (r"\bJackiego\b", "Dżekiego"),
    (r"\bJackie['’]emu\b", "Dżekiemu"),
    (r"\bJackiemu\b", "Dżekiemu"),
    (r"\bJackie['’]em\b", "Dżekim"),
    (r"\bJackiem\b", "Dżekim"),
    (r"\bJackie['’]a\b", "Dżekiego"),
    (r"\bJackie\b", "Dżeki"),
    (r"\bJACKIE\b", "DŻEKI"),
    (r"\bjackie\b", "dżeki"),
    (r"\bJack\b", "Dżek"),

    # Jenny
    (r"\bJenny['’]s\b", "Dżeni"),
    (r"\bJenny['’]ego\b", "Dżeni"),
    (r"\bJenny\b", "Dżeni"),
    (r"\bJENNY\b", "DŻENI"),
    (r"\bjenny\b", "dżeni"),

    # Estacado
    (r"\bEstacado\b", "Estakado"),
    (r"\bESTACADO\b", "ESTAKADO"),
    (r"\bestacado\b", "estakado"),

    # Vinnie
    (r"\bVinnie['’]ego\b", "Winiego"),
    (r"\bVinniego\b", "Winiego"),
    (r"\bVinnie['’]emu\b", "Winiemu"),
    (r"\bVinniemu\b", "Winiemu"),
    (r"\bVinnie['’]em\b", "Winim"),
    (r"\bVinniem\b", "Winim"),
    (r"\bVinnie\b", "Wini"),
    (r"\bVINNIE\b", "WINI"),

    # Victor
    (r"\bVictora\b", "Wiktora"),
    (r"\bVictorowi\b", "Wiktorowi"),
    (r"\bVictorem\b", "Wiktorem"),
    (r"\bVictorze\b", "Wiktorze"),
    (r"\bVictor\b", "Wiktor"),
    (r"\bVICTOR\b", "WIKTOR"),

    # Jimmy
    (r"\bJimmy['’]ego\b", "Dżimiego"),
    (r"\bJimmiego\b", "Dżimiego"),
    (r"\bJimmy['’]emu\b", "Dżimiemu"),
    (r"\bJimmiemu\b", "Dżimiemu"),
    (r"\bJimmy\b", "Dżimi"),

    # Johnny
    (r"\bJohnny['’]ego\b", "Dżoniego"),
    (r"\bJohnniego\b", "Dżoniego"),
    (r"\bJohnny\b", "Dżoni"),

    # Eddie
    (r"\bEddie['’]ego\b", "Ediego"),
    (r"\bEddiego\b", "Ediego"),
    (r"\bEddie['’]em\b", "Edim"),
    (r"\bEddiem\b", "Edim"),
    (r"\bEddie\b", "Edi"),

    # Valente
    (r"\bValente\b", "Walente"),

    # Swifty
    (r"\bSwifty['’]ego\b", "Słiftiego"),
    (r"\bSwiftyego\b", "Słiftiego"),
    (r"\bSwifty\b", "Słifti"),

    # Paulie
    (r"\bPaulie['’]ego\b", "Poliego"),
    (r"\bPauliego\b", "Poliego"),
    (r"\bPaulie\b", "Poli"),

    # Sarah
    (r"\bSarah\b", "Sara"),
    (r"\bSARAH\b", "SARA"),

    # PeeWee
    (r"\bPeeWee\b", "Pi-Łi"),
    (r"\bPee-Wee\b", "Pi-Łi"),
    (r"\bPeewee\b", "Pi-Łi"),

    # Brimstone
    (r"\bBrimstone['’]a\b", "Brimstołna"),
    (r"\bBrimstone\b", "Brimstołn"),

    # Frankie, Tony, Joey, Tommy
    (r"\bFrankie\b", "Franki"),
    (r"\bTony\b", "Toni"),
    (r"\bJoey\b", "Dżoi"),
    (r"\bTommy\b", "Tomi"),

    # Mafia / locations / lore
    (r"\bFranchetti\b", "Franketti"),
    (r"\bNew York\b", "Nowy Jork"),
    (r"\bNew Yorku\b", "Nowym Jorku"),
    (r"\bBrotherhood\b", "Bractwo"),
    (r"\bSiphon\b", "Syfon"),
    (r"\bSiphona\b", "Syfonu"),
    (r"\bThe Darkness\b", "Ciemność"),
    (r"\bthe Darkness\b", "Ciemność"),
    (r"\bDarkness\b", "Ciemność"),
]


def respell_for_tts(text: str) -> str:
    """Applies phonetic respelling to Polish text before sending to Pocket-TTS.
    Cleans leading game engine subtitle markers (like '#' or ';').
    """
    if not text:
        return ""

    # Clean engine subtitle prefix markers (e.g. #Jackie! -> Jackie!)
    t = text.strip()
    t = re.sub(r"^[#;]+\s*", "", t)

    # Apply phonetic rules in order
    for pattern, repl in [(r[0], r[1]) for r in PHONETIC_RULES]:
        t = re.sub(pattern, repl, t)

    # Clean redundant punctuation or double spaces
    t = re.sub(r"\s+", " ", t).strip()
    return t


def serpentize_darkness(text: str) -> str:
    """Adds serpentine sss-elongations to Polish sibilants (s -> sss, sz -> ssz, etc.)
    specifically for The Darkness lines to create a terrifying snake-demon delivery."""
    if not text:
        return ""
    def repl(m):
        val = m.group(0)
        low = val.lower()
        if low == "sz":
            return "Ssz" if val[0].isupper() else "ssz"
        elif low == "ś":
            return "Śś" if val.isupper() else "śś"
        elif low.startswith("s"):
            return "Sss" if val[0].isupper() else "sss"
        return val

    return re.sub(r"(?i:sz)|[śŚ]|[sS]+", repl, text)


if __name__ == "__main__":
    test_cases = [
        "#Jackie! Come to the DARK...",
        "My name is Jackie Estacado.",
        "Widziałem Jackiego w restauracji z Jenny.",
        "Powiedz Jackiemu, że Vinnie czeka w kuchni.",
        "Victor Valente i Bractwo polują na Jackiego.",
        "Swifty ukrył się w klubie Brimstone.",
        "Jimmy i Johnny gadali z Eddiem.",
        "Aunt Sarah była w Nowym Jorku.",
        "PeeWee narobił problemów.",
    ]

    print("--- PHONETIC RESPELLING TEST ---")
    for case in test_cases:
        res = respell_for_tts(case)
        print(f"IN : {case}")
        print(f"OUT: {res}\n")
