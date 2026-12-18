"""Darkness II Demonic DSP Audio Processor for The Darkness.
Transforms voice-cloned lines into the iconic dark, guttural, demonic voice of The Darkness (Mike Patton).
Applies multi-layered pitch-shifting, sub-harmonic reinforcement, demonic chorus, cavernous echo, and saturation.
Outputs PCM16 mono 24 kHz normalized to -1 dBFS.
"""

import os
import sys
import subprocess
import shutil

FFMPEG = r"C:\Users\Trilex\AppData\Local\Microsoft\WinGet\Packages\Gyan.FFmpeg_Microsoft.Winget.Source_8wekyb3d8bbwe\ffmpeg-9.0.2-full_build\bin\ffmpeg.exe"

# Preset Filtergraphs:
# Preset 1: "patton_demonic" - Multi-layer: Dry crisp rasp + -5 semitone guttural growl + sub-bass + sinister echo
FILTER_PATTON_DEMONIC = (
    "[0:a]asplit=2[dry][growl];"
    "[dry]highpass=f=100,treble=g=4:f=3200,asoftclip=type=sin[crisp];"
    "[growl]rubberband=pitch=0.749153,lowpass=f=1200,bass=g=11:f=75,chorus=0.7:0.9:50:0.4:0.25:2[deep];"
    "[crisp][deep]amix=inputs=2:weights=1.0 1.25[mixed];"
    "[mixed]aecho=0.8:0.7:38|76:0.32|0.16,alimiter=limit=0.89"
)

# Preset 2: "abyssal_beast" - Deep guttural beast (-7 semitones) + sub-bass 60Hz + heavy cavern reverb
FILTER_ABYSSAL_BEAST = (
    "[0:a]asplit=2[dry][deep];"
    "[dry]highpass=f=150,treble=g=6:f=3800[top];"
    "[deep]rubberband=pitch=0.63,bass=g=16:f=60,asoftclip=type=sin[growl];"
    "[top][growl]amix=inputs=2:weights=0.9 1.5[mixed];"
    "[mixed]aecho=0.8:0.65:45|90:0.28|0.14,alimiter=limit=0.89"
)

# Preset 2b: "abyssal_beast_hiss" (Rekomendowany) - Abyssal Beast + dedykowana jadowita warstwa syczenia (Serpent Sibilance)
FILTER_ABYSSAL_BEAST_HISS = (
    "[0:a]asplit=3[voice][deep][hiss];"
    "[voice]highpass=f=140,treble=g=7:f=3500[v_clean];"
    "[deep]rubberband=pitch=0.63,bass=g=16:f=60,asoftclip=type=sin[growl];"
    "[hiss]highpass=f=2800,treble=g=18:f=5200,aexciter=amount=3:drive=8.0:freq=3000,crystalizer=i=2.5,asoftclip=type=atan,aecho=0.75:0.55:20|40:0.35|0.18[serpent];"
    "[v_clean][growl][serpent]amix=inputs=3:weights=0.9 1.45 1.35:normalize=0[mixed];"
    "[mixed]aecho=0.8:0.65:40|80:0.25|0.12,alimiter=limit=0.89"
)

# Preset 3: "sinister_dual" - Triple-branch: Crisp rasp + -6 semitone demon + slapback whisper
FILTER_SINISTER_DUAL = (
    "[0:a]asplit=3[dry][sub][whisper];"
    "[dry]highpass=f=120,treble=g=5:f=3000[v_dry];"
    "[sub]rubberband=pitch=0.707106,bass=g=14:f=65,lowpass=f=1000[v_sub];"
    "[whisper]flanger=delay=3:depth=1.5,aecho=0.75:0.65:30|60:0.35|0.2[v_whisp];"
    "[v_dry][v_sub][v_whisp]amix=inputs=3:weights=1.0 1.3 0.6[mixed];"
    "[mixed]asoftclip=type=sin,alimiter=limit=0.89"
)

# Preset 4: "serpent_kobra" (Rekomendowany) - Połączenie bestii z wężem: potężny ryk -8 st + aksamitny szept kobry (lowpass 4.2kHz, zero kłucia w uszy) + makeup loudnorm
FILTER_SERPENT_KOBRA = (
    "[0:a]asplit=3[voice][demon][snake];"
    "[voice]highpass=f=140,lowpass=f=4200,treble=g=4:f=2500[v_clean];"
    "[demon]rubberband=pitch=0.60,bass=g=18:f=58,asoftclip=type=atan[growl];"
    "[snake]rubberband=pitch=0.80,highpass=f=1500,lowpass=f=3600,aphaser=in_gain=0.8:out_gain=0.9:delay=3:decay=0.4:speed=0.5,aecho=0.75:0.6:25|50:0.3|0.15[serpent];"
    "[v_clean][growl][serpent]amix=inputs=3:weights=1.0 1.55 1.2:normalize=0[mixed];"
    "[mixed]aecho=0.8:0.65:30|60:0.22|0.12,alimiter=limit=0.89,loudnorm=I=-16:TP=-1.0:LRA=11"
)

# Preset 5: "serpent_demon" - Zbalansowana fuzja demona i żmii o gardłowym, organicznym syczeniu
FILTER_SERPENT_DEMON = (
    "[0:a]asplit=3[voice][demon][snake];"
    "[voice]highpass=f=120,lowpass=f=4500,treble=g=3:f=2800[v_clean];"
    "[demon]rubberband=pitch=0.63,bass=g=17:f=60,asoftclip=type=sin[growl];"
    "[snake]highpass=f=1800,lowpass=f=4000,treble=g=10:f=2600,flanger=delay=2.5:depth=2:regen=20:speed=0.6,asoftclip=type=sin[serpent];"
    "[v_clean][growl][serpent]amix=inputs=3:weights=1.1 1.5 1.1:normalize=0[mixed];"
    "[mixed]aecho=0.8:0.65:30|60:0.22|0.12,alimiter=limit=0.89,loudnorm=I=-16:TP=-1.0:LRA=11"
)

PRESETS = {
    "serpent_kobra": FILTER_SERPENT_KOBRA,
    "serpent_demon": FILTER_SERPENT_DEMON,
    "abyssal_beast_hiss": FILTER_ABYSSAL_BEAST_HISS,
    "abyssal_beast": FILTER_ABYSSAL_BEAST,
    "patton_demonic": FILTER_PATTON_DEMONIC,
    "sinister_dual": FILTER_SINISTER_DUAL,
}


def apply_darkness_fx(src_wav, dst_wav, preset="serpent_kobra", target_sr=24000):
    """Processes an audio file through the demonic DSP filtergraph."""
    if not os.path.exists(src_wav):
        raise FileNotFoundError(f"Source file not found: {src_wav}")

    filtergraph = PRESETS.get(preset, FILTER_PATTON_DEMONIC)

    cmd = [
        FFMPEG,
        "-y",
        "-i",
        src_wav,
        "-filter_complex",
        filtergraph,
        "-ac",
        "1",
        "-ar",
        str(target_sr),
        dst_wav,
    ]

    res = subprocess.run(cmd, capture_output=True, text=True)
    if res.returncode != 0:
        print(f"Demonic FX error for {src_wav}:\n{res.stderr}")
        return False
    return os.path.exists(dst_wav) and os.path.getsize(dst_wav) > 1000


if __name__ == "__main__":
    if len(sys.argv) < 3:
        # Default self-test on test files
        test_in = r"c:\Users\Trilex\Darkness2VR\test-output\darkness_raw_pl.wav"
        if os.path.exists(test_in):
            out_base = r"c:\Users\Trilex\Darkness2VR\audio\polish\cast_demos"
            os.makedirs(out_base, exist_ok=True)
            for pname in PRESETS:
                out_path = os.path.join(out_base, f"demo_darkness_{pname}.wav")
                ok = apply_darkness_fx(test_in, out_path, preset=pname)
                print(f"Preset '{pname}': success={ok} -> {out_path}")
        else:
            print("Usage: python d2_darkness_fx.py <input.wav> <output.wav> [preset]")
    else:
        src = sys.argv[1]
        dst = sys.argv[2]
        preset = sys.argv[3] if len(sys.argv) > 3 else "patton_demonic"
        ok = apply_darkness_fx(src, dst, preset)
        print(f"Darkness FX result: {ok}")
