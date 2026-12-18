"""Generates a demo audio file of The Darkness taunt using the approved Kobra z Piekieł preset.
"""

import os
import sys
import wave
import numpy as np

sys.path.insert(0, r"C:\Users\Trilex\Darkness2VR")
POCKET_TOOLS = r"C:\Users\Trilex\vr-mods\.pocket_tools"
if os.path.exists(POCKET_TOOLS):
    sys.path.insert(0, POCKET_TOOLS)
os.environ["HF_HUB_OFFLINE"] = "1"

from pocket_tts import TTSModel
from tools.audio.d2_darkness_fx import apply_darkness_fx

AUDIO_BASE = r"C:\Users\Trilex\Darkness2VR\audio\polish"
OUT_DIR = os.path.join(AUDIO_BASE, "cast_demos")
DONOR = os.path.join(AUDIO_BASE, "character_donors", "darkness_base_furious.wav")

TEXT = "Jej dussza jessst moja! Zabij ich wsszyssstkich! Albo będzie cierpieć w Piekle... na wieki!"
RAW_WAV = os.path.join(OUT_DIR, "_raw_taunt_demo.wav")
FINAL_WAV = os.path.join(OUT_DIR, "demo_darkness_kobra_jej_dusza.wav")

def write_wav_pcm16(path, sample_rate, data):
    if hasattr(data, 'numpy'):
        data = data.numpy()
    data = data.squeeze()
    int16_data = (np.clip(data, -1.0, 1.0) * 32767).astype(np.int16)
    with wave.open(path, 'wb') as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sample_rate)
        wf.writeframes(int16_data.tobytes())

def main():
    print("Loading Pocket-TTS...")
    model = TTSModel.load_model(config="hf://shefowl/pocket-tts-polish-6l/config.yaml", temp=0.75, quantize=True)
    state = model.get_state_for_audio_prompt(DONOR)
    print(f"Synthesizing: {TEXT}")
    audio = model.generate_audio(state, TEXT)
    write_wav_pcm16(RAW_WAV, model.sample_rate, audio)

    print("Applying Kobra z Piekieł DSP...")
    apply_darkness_fx(RAW_WAV, FINAL_WAV, preset="serpent_kobra")
    print(f"Generated demo: {FINAL_WAV}")

if __name__ == "__main__":
    main()
