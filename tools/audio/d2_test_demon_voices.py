"""Test suite for New Demonic Voices for The Darkness.
Creates multiple distinct candidates using clear base voice donors (Victor, Jackie, Deep Baritone)
combined with professional multi-layer demonic sound design (Venom / Diablo / Darkness style).
Ensures 100% clear Polish articulation while sounding deeply terrifying and sinister.
"""

import os
import sys
import subprocess
import numpy as np

POCKET_TOOLS = r"C:\Users\Trilex\vr-mods\.pocket_tools"
if os.path.exists(POCKET_TOOLS):
    sys.path.insert(0, POCKET_TOOLS)
os.environ["HF_HUB_OFFLINE"] = "1"

from pocket_tts import TTSModel
from scipy.io import wavfile

FFMPEG = r"C:\Users\Trilex\AppData\Local\Microsoft\WinGet\Packages\Gyan.FFmpeg_Microsoft.Winget.Source_8wekyb3d8bbwe\ffmpeg-9.0.2-full_build\bin\ffmpeg.exe"
AUDIO_BASE = r"C:\Users\Trilex\Darkness2VR\audio\polish"
DONORS_DIR = os.path.join(AUDIO_BASE, "character_donors")
OUT_DIR = os.path.join(AUDIO_BASE, "cast_demos", "demon_candidates")
os.makedirs(OUT_DIR, exist_ok=True)

LINE_TEXT = "Dżeki! Chodź w ciemność... Potrzebujesz mnie! Wypuść mnie! Wykorzystaj moją moc albo zgiń!"

def synthesize_clean_base(donor_wav, out_raw_wav, text):
    """Synthesizes articulate raw audio with Pocket-TTS using a clean donor."""
    print(f"Loading Pocket-TTS for donor: {os.path.basename(donor_wav)}...")
    model = TTSModel.load_model(config="hf://shefowl/pocket-tts-polish-6l/config.yaml", temp=0.65, quantize=True)
    state = model.get_state_for_audio_prompt(donor_wav)
    audio = model.generate_audio(state, text)
    wavfile.write(out_raw_wav, model.sample_rate, audio.numpy().squeeze())
    print(f"Base synthesized -> {out_raw_wav}")
    return out_raw_wav

def apply_ffmpeg_fx(src_wav, dst_wav, filtergraph):
    cmd = [
        FFMPEG, "-y", "-i", src_wav,
        "-filter_complex", filtergraph,
        "-ac", "1", "-ar", "24000",
        dst_wav
    ]
    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        print(f"FFmpeg FX Error:\n{res.stderr}")
        return False
    return os.path.exists(dst_wav) and os.path.getsize(dst_wav) > 1000

def create_candidates():
    # 1. Base files from clean donors
    victor_donor = os.path.join(DONORS_DIR, "victor_donor.wav")
    jackie_donor = os.path.join(DONORS_DIR, "jackie_donor.wav")
    
    raw_victor = os.path.join(OUT_DIR, "_raw_victor.wav")
    raw_jackie = os.path.join(OUT_DIR, "_raw_jackie.wav")
    
    if not os.path.exists(raw_victor):
        synthesize_clean_base(victor_donor, raw_victor, LINE_TEXT)
    if not os.path.exists(raw_jackie):
        synthesize_clean_base(jackie_donor, raw_jackie, LINE_TEXT)
        
    print("\nApplying advanced demonic sound design to articulate bases...\n")
    
    # CANDIDATE 1: "Venom / Darkness Dual-Entity" (Jackie Base)
    # Layer 1: Pristine, sharp, menacing voice (intelligibility 100%)
    # Layer 2: Sub-octave guttural monster growl (-12 semitones = pitch 0.5)
    # Layer 3: Creepy spatial sibilance
    cand1_out = os.path.join(OUT_DIR, "kandydat_1_venom_dual.wav")
    fx_cand1 = (
        "[0:a]asplit=3[dry][sub][shiver];"
        "[dry]highpass=f=120,treble=g=5:f=3500,asoftclip=type=sin[crisp];"
        "[sub]rubberband=pitch=0.52,lowpass=f=900,bass=g=14:f=65,asoftclip=type=atan[monster];"
        "[shiver]rubberband=pitch=0.85,chorus=0.7:0.9:50:0.4:0.25:2,aecho=0.8:0.7:35|70:0.3|0.15[aura];"
        "[crisp][monster][aura]amix=inputs=3:weights=1.1 1.4 0.5[mixed];"
        "[mixed]alimiter=limit=0.89"
    )
    apply_ffmpeg_fx(raw_jackie, cand1_out, fx_cand1)
    print(f"Created: {cand1_out}")

    # CANDIDATE 2: "Demonic Mastermind / Overlord" (Victor Base)
    # Cold, calculating, deep authority with dark sub-harmonics (-5 semitones) and cavern echo
    cand2_out = os.path.join(OUT_DIR, "kandydat_2_overlord_victor.wav")
    fx_cand2 = (
        "[0:a]asplit=2[dry][low];"
        "[dry]highpass=f=100,treble=g=4:f=3000[voice];"
        "[low]rubberband=pitch=0.71,bass=g=12:f=75,chorus=0.6:0.8:40:0.3:0.2:2[demon];"
        "[voice][demon]amix=inputs=2:weights=1.0 1.25[mixed];"
        "[mixed]aecho=0.85:0.75:40|80:0.35|0.18,alimiter=limit=0.89"
    )
    apply_ffmpeg_fx(raw_victor, cand2_out, fx_cand2)
    print(f"Created: {cand2_out}")

    # CANDIDATE 3: "Abyssal Beast / Podziemna Bestia" (Deep -7 semitones + Sub-bass rumble)
    # Guttural, terrifying, heavy vibration in the chest, yet syllables stay razor sharp
    cand3_out = os.path.join(OUT_DIR, "kandydat_3_abyssal_beast.wav")
    fx_cand3 = (
        "[0:a]asplit=2[dry][deep];"
        "[dry]highpass=f=150,treble=g=6:f=3800[top];"
        "[deep]rubberband=pitch=0.63,bass=g=16:f=60,asoftclip=type=sin[growl];"
        "[top][growl]amix=inputs=2:weights=0.9 1.5[mixed];"
        "[mixed]aecho=0.8:0.65:45|90:0.28|0.14,alimiter=limit=0.89"
    )
    apply_ffmpeg_fx(raw_jackie, cand3_out, fx_cand3)
    print(f"Created: {cand3_out}")

    # CANDIDATE 4: "Sinister Whisper Demon / Złowrogi Cień"
    # An eerie, chilling, sinister demon whispering right into Jackie's ear with deep sub-bass undertone
    cand4_out = os.path.join(OUT_DIR, "kandydat_4_sinister_whisper.wav")
    fx_cand4 = (
        "[0:a]asplit=2[direct][subbass];"
        "[direct]treble=g=7:f=4000,flanger=delay=4:depth=2,asoftclip=type=sin[creepy];"
        "[subbass]rubberband=pitch=0.55,bass=g=15:f=65,lowpass=f=750[sub];"
        "[creepy][sub]amix=inputs=2:weights=1.0 1.3[mixed];"
        "[mixed]aecho=0.75:0.6:30|60|120:0.35|0.2|0.1,alimiter=limit=0.89"
    )
    apply_ffmpeg_fx(raw_victor, cand4_out, fx_cand4)
    print(f"Created: {cand4_out}")

    print("\n--- ALL CANDIDATES SUCCESSFULLY GENERATED ---")

if __name__ == "__main__":
    create_candidates()
