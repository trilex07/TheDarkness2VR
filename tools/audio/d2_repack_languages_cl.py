"""The Darkness II - Subtitle & Menu Repacker (Languages.cl).
Injects full Polish dialogue translations (with native diacritics) into /D2/Language/SPStoryDialog/
and Polish UI / Menu translations into /D2/Language/Menu/.
Installs the repacked Languages.cl into H.Misc.cache / H.Misc.toc in Cache.Windows.
"""

import os
import sys
import struct
import shutil
import json

GAME_CACHE = r"C:\Program Files (x86)\Steam\steamapps\common\Darkness II\Cache.Windows"
SRC_CL = r"C:\Users\Trilex\Darkness2VR\test-output\languages_test\Languages.cl"
MANIFEST_PATH = r"C:\Users\Trilex\Darkness2VR\audio\polish\manifest_story_pl.jsonl"
OUT_CL = r"C:\Users\Trilex\Darkness2VR\audio\polish\Languages_pl.cl"

MENU_TRANSLATIONS = {
    # Main Menu
    "MainMenu_Title": "The Darkness II",
    "MainMenu_BestCompleted": "Najlepsze ukończenie: %s",
    "MainMenu_Item_SinglePlayer": "Nowa gra",
    "MainMenu_Item_NewGamePlus": "Nowa gra+",
    "MainMenu_Item_Continue": "Kontynuuj",
    "MainMenu_Item_MultiPlayer": "Vendettas",
    "MainMenu_Item_DLC": "Zawartość do pobrania",
    "MainMenu_Item_Options": "Opcje",
    "MainMenu_Item_Credits": "Twórcy",
    "MainMenu_Item_Quit": "Wyjście",
    "MainMenu_QuitConfirm": "Czy na pewno chcesz wyjść z gry?",
    "MainMenu_NewGameConfirm": "[Wszystkie wcześniej zapisane dane kampanii dla jednego gracza zostaną usunięte. Czy na pewno chcesz kontynuować?]",
    "MainMenu_NewGamePlusConfirm": "[Nowa Gra+ pozwala rozpocząć dowolny rozdział z zachowaniem reliktów, talentów i esencji. Twój dotychczasowy stan zapisu zostanie usunięty; kontynuować?]",
    "MainMenu_SelectDifficulty": "Wybierz poziom trudności",
    "MainMenu_Item_Darkness1": "The Darkness I",
    "MainMenu_Darkness1Confirm": "Czy na pewno chcesz wyjść?",
    "MainMenu_Status_LoadContinue": "<MENU_CANCEL>Wczytaj ostatni zapis",
    "MainMenu_FromTheBeginning": "Od początku",
    "MainMenu_ChapterSelect": "Wybierz rozdział",
    "MainMenuConfirm": "Czy na pewno chcesz wrócić do Menu Głównego? Niezapisane postępy przepadną.",
    "Pause_Item_MainMenu": "Menu główne",

    # Options Main Menu
    "Options_Main_Title": "Opcje",
    "Options_Main_Display": "Obraz",
    "Options_Main_Controls": "Sterowanie",
    "Options_Main_Audio": "Dźwięk",
    "Options_Main_Game": "Rozgrywka",
    "Options_Main_Secrets": "Tajemnice",

    # Display Options
    "Options_Display_Title": "Obraz",
    "Options_Display_Brightness": "Jasność",
    "Options_Display_Contrast": "Kontrast",
    "Options_Display_Subtitles": "Napisy",
    "Options_Display_NewGameVideoConfirm": "Obejrzeć wprowadzenie fabularne?",
    "Options_DisplayCustomize_Title": "Ustawienia obrazu",
    "Options_DisplayCustomize_VideoResolution": "Rozdzielczość",
    "Options_DisplayCustomize_DisplayMode": "Tryb wyświetlania",
    "Options_DisplayCustomize_AspectRatio": "Proporcje ekranu",
    "Options_DisplayCustomize_FOV": "Kąt widzenia (FOV)",
    "Options_DisplayCustomize_DisplayModeWindowed": "W oknie",
    "Options_DisplayCustomize_DisplayModeFullScreen": "Pełny ekran",
    "Options_DisplayCustomize_TextureQuality": "Pamięć tekstur",
    "Options_DisplayCustomize_ShadowQuality": "Jakość cieni",
    "Options_DisplayCustomize_Low": "Niska",
    "Options_DisplayCustomize_Medium": "Średnia",
    "Options_DisplayCustomize_High": "Wysoka",
    "Options_DisplayCustomize_VerticalSync": "Synchronizacja pionowa",
    "Options_DisplayCustomize_Decals": "Dynamiczne ślady",
    "Options_DisplayCustomize_Apply": "Zastosuj",
    "Options_DisplayCustomize_ApplyNow": "Zastosuj teraz",
    "Options_DisplayCustomize_DiscardChanges": "Odrzuć zmiany",
    "Options_DisplayCustomize_On": "Wł.",
    "Options_DisplayCustomize_Off": "Wył.",
    "Options_DisplayCustomize_Auto": "Auto",
    "Options_DisplayCustomize_KeepRes": "Zachowaj",
    "Options_DisplayCustomize_RevertRes": "Przywróć",
    "Options_DisplayCustomize_ResolutionPopupQuestion": "Zachować nową rozdzielczość?",
    "Options_DisplayCustomize_ResolutionPopupTimer": "Przywrócenie za %d sek...",

    # Controls Options
    "Options_Controls_Title": "Sterowanie",
    "Options_Controls_AimSensitivity": "Czułość celowania",
    "Options_Controls_AimAssist": "Wspomaganie celowania",
    "Options_Controls_AimAssistPC": "Wspomaganie celowania (pad)",
    "Options_Controls_Vibration": "Wibracje",
    "Options_Controls_InvertY": "Odwróć oś Y",
    "Options_Controls_SouthPaw": "Układ dla leworęcznych",
    "Options_Controls_SwapFireButtonsWhenDualWielding": "Zamień strzał broni (mysz)",
    "Options_Controls_ControllerLayout": "Układ kontrolera",
    "Options_Controls_CustomizeControls": "Klawiatura i mysz",
    "Options_Controls_StickLayout": "Układ drążków",
    "Options_Controls_StickLayout1": "Domyślny",
    "Options_Controls_StickLayout2": "Dla leworęcznych",

    # Audio Options - clearly labels active Polish dubbing
    "Options_Audio_Title": "Dźwięk",
    "Options_Audio_Music": "Głośność muzyki",
    "Options_Audio_Effects": "Głośność efektów",
    "Options_Audio_Voice": "Głośność dialogów",
    "Options_Audio_VoiceOverEnglish": "Polski dubbing (aktywny)",
    "Options_Audio_VoiceOverEnglishConfirm": "[Polski dubbing jest na stałe włączony jako domyślna ścieżka dźwiękowa gry.]",
    "Options_Audio_SteamVoiceVolume": "Czat głosowy",
    "Options_Audio_DeviceType": "Urządzenie dźwiękowe",

    # Game Options
    "Options_Game_Title": "Rozgrywka",
    "Options_Game_Gore": "Flaki i krew (Gore)",
    "Options_Game_Hints": "Podpowiedzi",
    "Options_Game_HUD": "Interfejs (HUD)",
    "Options_Game_EssenceMessages": "Komunikaty esencji",
    "Options_Game_SubTitles": "Napisy włączone",
    "Options_Game_Difficulty": "Poziom trudności",
    "Options_Game_SelectDifficulty": "Wybierz poziom trudności",
    "Options_Game_Difficulty_VeryEasy": "Zbir",
    "Options_Game_Difficulty_Easy": "Mafiozo",
    "Options_Game_Difficulty_Medium": "Płatny zabójca",
    "Options_Game_Difficulty_Hard": "Don",
    "Options_Game_Difficulty_VeryEasy_Description": "Opowiedz mi historię (najłatwiejszy).",
    "Options_Game_Difficulty_Easy_Description": "Daj mi walkę (łatwy).",
    "Options_Game_Difficulty_Medium_Description": "Daj mi wyzwanie (normalny).",
    "Options_Game_Difficulty_Hard_Description": "Wyślij mnie na śmierć (najtrudniejszy).",
    "Options_Game_Darkling_Personality": "Osobowość Darklinga",

    # Shared UI Buttons
    "Shared_Back": "<MENU_CANCEL>Wstecz",
    "Shared_Advance": "<MENU_SELECT>Dalej",
    "Shared_Select": "<MENU_SELECT>Wybierz",
    "Shared_Defaults": "<MENU_GENERIC1>Domyślne",
    "Shared_HToggle": "<GAMEPAD_LR>Przełącz",
    "Objectives_Title": "Cele misji",
    "Objectives_Heading": "Nazwa",
    "Objectives_Description": "Opis",
    "Objectives_NoObjectives": "Brak celów do wyświetlenia.",
    "Tutorials_Title": "Samouczki",
    "Tutorials_Heading": "Nazwa",
    "Tutorials_Description": "Opis",
    "Tutorials_NoTutorials": "Brak samouczków.",
}


def repack_category(data, cat_bytes, translations_map):
    """Repacks a single string category in Languages.cl."""
    pos = data.find(cat_bytes)
    if pos == -1:
        raise ValueError(f"Category {cat_bytes} not found")

    path_end = pos + len(cat_bytes)
    h, num_keys, old_strings_size = struct.unpack("<III", data[path_end : path_end + 12])
    str_start = path_end + 12
    idx_pos = str_start + old_strings_size

    # Original strings
    orig_strings = data[str_start : str_start + old_strings_size].split(b"\x00")[:-1]

    new_str_block = bytearray()
    new_idx_block = bytearray()

    matched = 0
    for i in range(num_keys):
        klen = struct.unpack("<I", data[idx_pos : idx_pos + 4])[0]
        idx_pos += 4
        kname = data[idx_pos : idx_pos + klen].decode("latin1")
        idx_pos += klen
        h_val, zero_u32, zero_b, old_len = struct.unpack("<IIBH", data[idx_pos : idx_pos + 11])
        idx_pos += 11

        if kname in translations_map:
            txt_pl = translations_map[kname]
            matched += 1
        elif i < len(orig_strings):
            txt_pl = orig_strings[i].decode("utf-8", "replace")
        else:
            txt_pl = ""

        txt_bytes = txt_pl.encode("utf-8")
        new_str_block.extend(txt_bytes + b"\x00")

        # Build updated index entry
        new_idx_block.extend(struct.pack("<I", klen))
        new_idx_block.extend(kname.encode("latin1"))
        new_idx_block.extend(struct.pack("<IIBH", h_val, zero_u32, zero_b, len(txt_bytes)))

    next_cat_pos = idx_pos
    prefix = data[:path_end]
    new_header = struct.pack("<III", h, num_keys, len(new_str_block))
    suffix = data[next_cat_pos:]

    repacked_data = prefix + new_header + new_str_block + new_idx_block + suffix
    print(f"Category {cat_bytes.decode()}: {matched}/{num_keys} strings replaced. Size: {old_strings_size} -> {len(new_str_block)} bytes")
    return repacked_data


def repack_all_languages(src_cl_path=SRC_CL, manifest_path=MANIFEST_PATH, out_path=OUT_CL):
    """Repacks both SPStoryDialog and Menu in Languages.cl with Polish translations."""
    print("=== REPACKING LANGUAGES.CL WITH POLISH SUBTITLES & MENUS ===")

    # 1. Load dialogue manifest
    story_translations = {}
    with open(manifest_path, "r", encoding="utf-8") as f:
        for line in f:
            item = json.loads(line)
            story_translations[item["key"]] = item.get("text_pl", item.get("text_en", ""))

    print(f"Loaded {len(story_translations)} story dialogue lines from manifest.")

    with open(src_cl_path, "rb") as f:
        data = f.read()

    # Repack Menu first (earlier in file)
    data = repack_category(data, b"/D2/Language/Menu/", MENU_TRANSLATIONS)

    # Repack SPStoryDialog second
    data = repack_category(data, b"/D2/Language/SPStoryDialog/", story_translations)

    os.makedirs(os.path.dirname(out_path), exist_ok=True)
    with open(out_path, "wb") as f:
        f.write(data)
    print(f"Saved complete Polish Languages.cl to: {out_path} ({len(data)} bytes)")
    return data


def inject_languages_cl(repacked_data, game_cache_dir=GAME_CACHE):
    """Injects repacked Languages.cl into H.Misc.cache and updates all TOC entries."""
    toc_path = os.path.join(game_cache_dir, "H.Misc.toc")
    cache_path = os.path.join(game_cache_dir, "H.Misc.cache")

    if not (os.path.exists(toc_path) and os.path.exists(cache_path)):
        raise FileNotFoundError(f"Missing cache files: {toc_path}")

    # Backups
    bak_toc = toc_path + ".orig_bak"
    bak_cache = cache_path + ".orig_bak"
    if not os.path.exists(bak_toc):
        shutil.copy2(toc_path, bak_toc)
        print(f"Created backup: {os.path.basename(bak_toc)}")
    if not os.path.exists(bak_cache):
        shutil.copy2(cache_path, bak_cache)
        print(f"Created backup: {os.path.basename(bak_cache)}")

    with open(toc_path, "rb") as f:
        toc_data = bytearray(f.read())
    with open(cache_path, "rb") as f:
        cache_data = bytearray(f.read())

    new_offset = len(cache_data)
    new_size = len(repacked_data)

    # Append uncompressed data to cache
    cache_data.extend(repacked_data)

    num_entries = (len(toc_data) - 8) // 0x60
    updated = 0

    for i in range(num_entries):
        off = 8 + i * 0x60
        entry = toc_data[off : off + 0x60]
        name = entry[32:].split(b"\x00")[0].decode("latin1", "replace")

        if name.lower() == "languages.cl":
            tstamp = struct.unpack("<Q", entry[8:16])[0]
            id_val = struct.unpack("<I", entry[28:32])[0]
            new_hdr = struct.pack("<QQIIII", new_offset, tstamp, new_size, new_size, 0, id_val)
            toc_data[off : off + 32] = new_hdr
            updated += 1
            print(f"Updated TOC entry #{updated} '{name}': Offset=0x{new_offset:x}, Size={new_size} (Uncompressed)")

    if updated == 0:
        raise ValueError("No Languages.cl entries found in H.Misc.toc")

    with open(toc_path, "wb") as f:
        f.write(toc_data)
    with open(cache_path, "wb") as f:
        f.write(cache_data)

    print(f"\n[SUCCESS] Successfully injected Polish Languages.cl into H.Misc.cache ({updated} TOC entries updated).")


if __name__ == "__main__":
    data = repack_all_languages()
    inject_languages_cl(data)
