"""Darkness II Serpent-Demon Hybrid Voice Generator.
Fuses heavy abyssal demonic growl (-7 semitones, 60Hz sub-bass) with organic, dark serpent hiss (2.0-3.5 kHz, lowpass at 4 kHz to eliminate ear fatigue).
Driven by high-energy, aggressive emotional delivery.
"""

import os
import sys
import subprocess
import wave
import numpy as np

POCKET_TOOLS = r"C:\Users\Trilex\vr-mods\.pocket_tools"
if os.path.exists(POCKET_TOOLS):
    sys.path.insert(0, POCKET_TOOLS)
os.environ["HF_HUB_OFFLINE"] = "1"

from pocket_tts import TTSModel
from scipy.io import wavfile

FFMPEG = r"C:\Users\Trilex\AppData\Local\Microsoft\WinGet\Packages\Gyan.FFmpeg_Microsoft.Winget.Source_8wekyb3d8bbwe\ffmpeg-9.0.2-full_build\bin\ffmpeg.exe"
AUDIO_BASE = r"C:\Users\Trilex\Darkness2VR\audio\polish"
OUT_DIR = os.path.join(AUDIO_BASE, "cast_demos")
os.makedirs(OUT_DIR, exist_ok=True)

# User's exact emotional script
LINE_TEXT = "DŻEKI!, wykorzystaj mnie!! Użyj mojej mocy albo zgiń!!!"
LINE_TEXT_HISS = "DŻEKI!, wykorzysssstaj mnie!! Użyj mojej mocy albo sssssgiń!!!"

DONOR_FURIOUS = r"C:\Users\Trilex\Darkness2VR\test-output\donor_furious_jackie.wav"
RAW_OUT = os.path.join(OUT_DIR, "_raw_serpent_furious.wav")

def synthesize_furious_base():
    print("Loading Pocket-TTS with Furious Jackie donor...")
    model = TTSModel.load_model(config="hf://shefowl/pocket-tts-polish-6l/config.yaml", temp=0.75, quantize=True)
    state = model.get_state_for_audio_prompt(DONOR_FURIOUS)
    # Synthesize with intense inflection
    audio = model.generate_audio(state, LINE_TEXT_HISS)
    wavfile.write(RAW_OUT, model.sample_rate, audio.numpy().squeeze())
    print(f"Synthesized furious raw base -> {RAW_OUT}")

# Filtergraphs designed specifically to eliminate ear-piercing harshness:
# Cut off above 4.2 kHz on the sibilants, boost warm reptile throat resonance (2.2 kHz - 3.2 kHz)

# 1. "Wężowy Demon" - Organic Serpent + Deep Beast
FX_WEZOWY_DEMON = (
    "[0:a]asplit=3[voice][demon][snake];"
    "[voice]highpass=f=120,lowpass=f=4500,treble=g=3:f=2800[v_clean];"
    "[demon]rubberband=pitch=0.63,bass=g=17:f=60,asoftclip=type=sin[growl];"
    "[snake]highpass=f=1800,lowpass=f=4200,treble=g=11:f=2800,flanger=delay=2.5:depth=2:regen=20:speed=0.6,asoftclip=type=sin[serpent];"
    "[v_clean][growl][serpent]amix=inputs=3:weights=1.1 1.5 1.1:normalize=0[mixed];"
    "[mixed]aecho=0.8:0.65:30|60:0.22|0.12,alimiter=limit=0.89"
)

# 2. "Kobra z Piekieł" - Dark Slithering Cobra Whisper + Guttural Roar
FX_KOBRA_PIEKIEL = (
    "[0:a]asplit=3[voice][demon][snake];"
    "[voice]highpass=f=140,lowpass=f=4200,treble=g=4:f=2500[v_clean];"
    "[demon]rubberband=pitch=0.60,bass=g=18:f=58,asoftclip=type=atan[growl];"
    "[snake]rubberband=pitch=0.80,highpass=f=1500,lowpass=f=3800,aphaser=in_gain=0.8:out_gain=0.9:delay=3:decay=0.4:speed=0.5,aecho=0.75:0.6:25|50:0.3|0.15[serpent];"
    "[v_clean][growl][serpent]amix=inputs=3:weights=1.0 1.55 1.2:normalize=0[mixed];"
    "[mixed]alimiter=limit=0.89"
)

# 3. "Żmija z Otchłani" - Furious Snake Bite (Aggressive, commanding, textured throat hiss)
FX_ZMIJA_OTCHLANI = (
    "[0:a]asplit=3[voice][demon][snake];"
    "[voice]highpass=f=130,lowpass=f=4600,treble=g=5:f=3000[v_clean];"
    "[demon]rubberband=pitch=0.62,bass=g=19:f=55,asoftclip=type=sin[growl];"
    "[snake]highpass=f=2000,lowpass=f=4000,treble=g=13:f=2600,flanger=delay=1.8:depth=1.5:regen=30,asoftclip=type=atan[serpent];"
    "[v_clean][growl][serpent]amix=inputs=3:weights=0.95 1.6 1.25:normalize=0[mixed];"
    "[mixed]aecho=0.82:0.68:25|55:0.25|0.12,alimiter=limit=0.89"
)

SERPENT_PRESETS = [
    ("demo_darkness_serpent_1_wezowy_demon.wav", FX_WEZOWY_DEMON),
    ("demo_darkness_serpent_2_kobra_z_piekiel.wav", FX_KOBRA_PIEKIEL),
    ("demo_darkness_serpent_3_zmija_z_otchlani.wav", FX_ZMIJA_OTCHLANI),
]

def render_all():
    if not os.path.exists(RAW_OUT):
        synthesize_furious_base()
    
    print("\nApplying Serpent-Demon DSP...")
    for fname, fx in SERPENT_PRESETS:
        dst = os.path.join(OUT_DIR, fname)
        cmd = [FFMPEG, "-y", "-i", RAW_OUT, "-filter_complex", fx, "-ac", "1", "-ar", "24000", dst]
        res = subprocess.run(cmd, capture_output=True, text=True)
        if res.returncode == 0:
            with wave.open(dst, "rb") as w:
                data = np.frombuffer(w.readframes(w.getnframes()), dtype=np.int16)
                peak = np.max(np.abs(data))
                rms = int(np.sqrt(np.mean(data.astype(np.float64)**2)))
                print(f"Generated {fname} -> Peak: {peak}, RMS: {rms} (OK)")
        else:
            print(f"Failed {fname}:\n{res.stderr[-300:]}")

if __name__ == "__main__":
    render_all()
