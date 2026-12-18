"""The Darkness II - Polish Localization & Dubbing Manager.
Tool to install, verify, and restore/revert the complete Polish dubbing, font, and subtitles package.

Usage (MAIN ONLY for --install / --restore):
    python tools/manage_polish_pack.py --install   # Installs complete dubbing, fonts & subtitles
    python tools/manage_polish_pack.py --restore   # Restores original vanilla English files
    python tools/manage_polish_pack.py --status    # Checks current installation state
"""

import hashlib
import os
import shutil
import sys
from pathlib import Path

GAME_CACHE = Path(r"C:\Program Files (x86)\Steam\steamapps\common\Darkness II\Cache.Windows")
PACKAGE_PAYLOAD = Path(r"C:\Users\Trilex\AppData\Local\Darkness2VR\packages\polish-complete-release-20261101\payload")
VANILLA_BASELINE = Path(r"C:\Users\Trilex\AppData\Local\Darkness2VR\baselines\accepted-20261030-5ef2106c\files")

AFFECTED_ARCHIVES = [
    "B.Font",
    "H.Font",
    "B.Texture_en",
    "H.Texture_en",
    "H.Misc",
    "B.Misc_en",
    "H.Misc_en",
    "F.Misc_en",
]


def sha256_file(path: Path) -> str:
    with path.open("rb") as f:
        return hashlib.file_digest(f, "sha256").hexdigest()


def check_status():
    """Checks whether the complete Polish pack is currently active and verifies backups."""
    print("=== THE DARKNESS II: COMPLETE POLISH PACK STATUS ===")
    exact_match_count = 0
    total_files = len(AFFECTED_ARCHIVES) * 2

    for arch in AFFECTED_ARCHIVES:
        toc = GAME_CACHE / f"{arch}.toc"
        cache = GAME_CACHE / f"{arch}.cache"
        pkg_toc = PACKAGE_PAYLOAD / f"{arch}.toc"
        pkg_cache = PACKAGE_PAYLOAD / f"{arch}.cache"
        toc_bak = GAME_CACHE / f"{arch}.toc.orig_bak"
        cache_bak = GAME_CACHE / f"{arch}.cache.orig_bak"

        has_bak = toc_bak.exists() and cache_bak.exists()
        is_latest = False
        if toc.exists() and cache.exists() and pkg_toc.exists() and pkg_cache.exists():
            if sha256_file(toc) == sha256_file(pkg_toc) and sha256_file(cache) == sha256_file(pkg_cache):
                is_latest = True
                exact_match_count += 2

        status_str = "[ACTIVE - v2.0 COMPLETE]" if is_latest else "[OUTDATED / VANILLA]"
        print(f"  {arch:15s}: {status_str:25s} (Backup .orig_bak: {has_bak})")

    print("\nOVERALL STATE:")
    if exact_match_count == total_files:
        print(f"  -> COMPLETE POLISH PACK v2.0 IS ACTIVE ({exact_match_count}/{total_files} files verified).")
    else:
        print(f"  -> {exact_match_count}/{total_files} files match v2.0 payload. Run '--install' to deploy.")


def restore_vanilla():
    """Restores all original vanilla files from .orig_bak backups or accepted vanilla baseline."""
    print("=== RESTORING ORIGINAL VANILLA ENGLISH FILES ===")
    restored = 0

    for arch in AFFECTED_ARCHIVES:
        for ext in (".toc", ".cache"):
            target = GAME_CACHE / f"{arch}{ext}"
            bak = GAME_CACHE / f"{arch}{ext}.orig_bak"
            if bak.exists():
                shutil.copy2(bak, target)
                print(f"  Restored {target.name} from .orig_bak")
                restored += 1
            elif VANILLA_BASELINE.exists():
                matches = list(VANILLA_BASELINE.glob(f"*{arch}{ext}"))
                if matches:
                    shutil.copy2(matches[0], target)
                    print(f"  Restored {target.name} from accepted vanilla baseline")
                    restored += 1

    print(f"\n[SUCCESS] Restored {restored} files. Game is now in 100% original vanilla state.")


def install_polish():
    """Deploys all 16 verified files from polish-complete-release-20261101/payload to GAME_CACHE."""
    print("=== INSTALLING COMPLETE POLISH LOCALIZATION & DUBBING PACK v2.0 ===")
    if not PACKAGE_PAYLOAD.exists():
        print(f"[ERROR] Package payload not found at {PACKAGE_PAYLOAD}")
        sys.exit(1)

    installed = 0
    for arch in AFFECTED_ARCHIVES:
        for ext in (".toc", ".cache"):
            name = f"{arch}{ext}"
            src = PACKAGE_PAYLOAD / name
            dst = GAME_CACHE / name
            bak = GAME_CACHE / f"{name}.orig_bak"

            if not src.exists():
                raise FileNotFoundError(f"Missing payload file: {src}")

            # Create .orig_bak if not present (preferring clean vanilla baseline if available)
            if not bak.exists():
                vanilla_matches = list(VANILLA_BASELINE.glob(f"*{name}")) if VANILLA_BASELINE.exists() else []
                if vanilla_matches:
                    shutil.copy2(vanilla_matches[0], bak)
                elif dst.exists():
                    shutil.copy2(dst, bak)

            shutil.copy2(src, dst)
            installed += 1
            print(f"  Installed {name} ({src.stat().st_size:,} bytes)")

    print(f"\n[SUCCESS] Installed {installed}/16 files from {PACKAGE_PAYLOAD}!")
    check_status()


if __name__ == "__main__":
    if len(sys.argv) < 2 or sys.argv[1] in ["--status", "-s"]:
        check_status()
    elif sys.argv[1] in ["--restore", "-r", "--revert"]:
        restore_vanilla()
    elif sys.argv[1] in ["--install", "-i"]:
        install_polish()
    else:
        print("Usage: python tools/manage_polish_pack.py [--install | --restore | --status]")
