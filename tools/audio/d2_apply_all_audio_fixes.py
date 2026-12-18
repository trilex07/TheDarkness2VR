"""Synthesizes missing/fixed Polish story lines and injects all 97 resident xWMA +
3 MS-ADPCM (70-byte block) + reviewed/updated streaming dialogue lines into
polish-side-completion/candidate/{H,B,F}.Misc_en.{cache,toc}.
"""
import base64
import hashlib
import json
import os
import shutil
import subprocess
import struct
import sys
import wave
from pathlib import Path
import numpy as np

sys.path.insert(0, r"C:\Users\Trilex\Darkness2VR")
sys.path.insert(0, r"C:\Users\Trilex\Darkness2VR\tools")
POCKET_TOOLS = r"C:\Users\Trilex\vr-mods\.pocket_tools"
if os.path.exists(POCKET_TOOLS):
    sys.path.insert(0, POCKET_TOOLS)
os.environ["HF_HUB_OFFLINE"] = "1"

from polish_pack import Cache, audio_format, chunks, patch_xwma, require
from tools.audio.d2_respell import respell_for_tts

STAGE = Path(r"C:\Users\Trilex\AppData\Local\Darkness2VR\runtime\polish-side-completion")
BASELINE = STAGE / "baseline"
CANDIDATE = STAGE / "candidate"
ENCODED = STAGE / "encoded"
VOICEPACK = Path(r"C:\Users\Trilex\Darkness2VR\audio\polish\story_voicepack_xlingual")
EN_REF_DIR = Path(r"C:\Users\Trilex\Darkness2VR\audio\polish\story_en_reference")
DONORS_DIR = Path(r"C:\Users\Trilex\Darkness2VR\audio\polish\character_donors")

FFMPEG = Path(r"C:\Users\Trilex\AppData\Local\Microsoft\WinGet\Packages\Gyan.FFmpeg_Microsoft.Winget.Source_8wekyb3d8bbwe\ffmpeg-9.0.2-full_build\bin\ffmpeg.exe")
ENCODER = Path(r"C:\Users\Trilex\AppData\Local\Darkness2VR\tools\dxsdk-jun10\xWMAEncode.exe")

# Lines whose spoken Polish text was truncated, mistranslated, or missing (#1453 Sd04460Jenny)
LINES_TO_RESYNTH = {
    "Sd00010Jackie": ("jackie", "Jestem panem tej świątyni. Bogiem tego miejsca. Choć nie mam pewności, czy nie jestem też jej więźniem."),
    "Sd00020Jackie": ("jackie", "Nie pamiętam, jak się tu dostałem. Przynajmniej nie przez większość czasu. I w rzadkich chwilach, które pamiętam, natychmiast pragnę zapomnieć."),
    "Sd00080Eddie": ("eddie", "A z tyłu była ta kelnerka, pamiętasz? Ta z wielkimi cyckami! Jak ona miała na imię, do kurwy nędzy?"),
    "Sd00080Frank": ("frank", "Mówiłem ci już, nie wiedziałem, że to siostra gliniarza. I skąd miałem wiedzieć, że jej brat przyjdzie po nią z całym cholernym komisariatem?"),
    "Sd00220Swifty": ("swifty", "Stawiam dolary przeciwko orzechom, że ma to związek z tymi skurwielami, co wyczyścili nasz schowek na piątej ulicy w zeszłym tygodniu. Paulie miał pilnować tego miejsca, ale znaleźli go martwego w śmietniku za budynkiem. Ktokolwiek to zrobił, ma jaja ze stali, uderzając w rodzinę Franchetti na naszym własnym terenie."),
    "Sd00950Vinnie": ("vinnie", "Nie daj się postrzelić, bo jak cię podziurawią, to sam cię dobiję za robienie bałaganu w papierach. Jasne? No, to bierz się do roboty."),
    "Sd04460Jenny": ("jenny", "Zimno mi, Jackie... tak strasznie zimno."),
    "Sd12610DrJames": ("drjames", "Widzisz, Jackie... Twój umysł stworzył to miejsce jako tarczę obronną. Szpital psychiatryczny to jedyne miejsce, w którym czujesz, że masz kontrolę nad swoim poczuciem winy."),
    "Sd3002Jackie": ("jackie", "Nazywam się Jackie Estacado. Jestem głową rodziny przestępczej Franchetti. Ale ważniejsze niż pieniądze, władza i szacunek na ulicy jest to, co żyje we mnie. Coś starego. Coś głodnego. Nazywają to Ciemnością."),
    "Sd3019Jackie": ("jackie", "Bractwo. Tajne stowarzyszenie, które od wieków poluje na nosicieli Ciemności. Myśleli, że dzięki Syfonowi odbiorą mi moją moc i użyją jej do własnych celów. Pomylili się."),
    "Sd3023Jackie": ("jackie", "Po masakrze w restauracji Vinnie zabrał mnie do starego magazynu, w którym rodzina trzymała broń i gotówkę na czarną godzinę. Musieliśmy się przegrupować i dowiedzieć, kto stoi za zamachem."),
    "Sd3024Jackie": ("jackie", "Johnny Powell był moim człowiekiem od czarnej roboty i jedynym facetem, który wiedział więcej o okultyzmie i Bractwie niż ktokolwiek inny. Jeśli ktoś mógł nam pomóc namierzyć Victora, to właśnie on."),
    "Sd3029Jackie": ("jackie", "Szpital psychiatryczny. Doktor James twierdzi, że wszystko, co przeżyłem, rodzina, strzelaniny, Ciemność, to tylko urojenia mojego chorego umysłu. Ale ja wiem, że Jenny tam jest. I nie spocznę, dopóki jej nie uratuję."),
}

# MS-ADPCM (wFormatTag=0x0002) 70-byte block (128 samples/block) encoder
ADAPTION_TABLE = [
    230, 230, 230, 230, 307, 409, 512, 614,
    768, 614, 512, 409, 307, 230, 230, 230
]
COEFF1 = [256, 512, 0, 192, 240, 460, 392]
COEFF2 = [0, -256, 0, 64, 0, -208, -232]


def encode_ms_adpcm_block_mono(samples_128, bpred=1):
    c1, c2 = COEFF1[bpred], COEFF2[bpred]
    s0, s1 = int(samples_128[0]), int(samples_128[1])
    diffs = [abs(int(samples_128[i]) - int(samples_128[i - 1])) for i in range(1, 128)]
    avg_diff = sum(diffs) // len(diffs) if diffs else 16
    delta = max(16, min(4096, avg_diff // 2))
    out = bytearray(70)
    struct.pack_into("<Bhhh", out, 0, bpred, delta, s1, s0)
    samp2, samp1 = s0, s1
    nibbles = []
    for i in range(2, 128):
        target = int(samples_128[i])
        pred = ((samp1 * c1) + (samp2 * c2)) >> 8
        err = target - pred
        nib = int(round(err / float(delta)))
        if nib > 7:
            nib = 7
        elif nib < -8:
            nib = -8
        recon = pred + nib * delta
        if recon > 32767:
            recon = 32767
        elif recon < -32768:
            recon = -32768
        samp2, samp1 = samp1, recon
        u_nib = nib & 0x0F
        delta = (ADAPTION_TABLE[u_nib] * delta) >> 8
        if delta < 16:
            delta = 16
        nibbles.append(u_nib)
    for j in range(63):
        out[7 + j] = (nibbles[2 * j] << 4) | nibbles[2 * j + 1]
    return bytes(out)


def encode_ms_adpcm_70(samples_i16):
    assert len(samples_i16) % 128 == 0
    nblocks = len(samples_i16) // 128
    res = bytearray(nblocks * 70)
    for b in range(nblocks):
        blk = samples_i16[b * 128 : (b + 1) * 128]
        res[b * 70 : (b + 1) * 70] = encode_ms_adpcm_block_mono(blk, bpred=1)
    return bytes(res)


def write_wav_pcm16(path, sample_rate, data):
    if hasattr(data, "numpy"):
        data = data.numpy()
    data = data.squeeze()
    int16_data = (np.clip(data, -1.0, 1.0) * 32767).astype(np.int16)
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(sample_rate)
        wf.writeframes(int16_data.tobytes())


def get_donor(key, speaker):
    self_wav = EN_REF_DIR / f"{key}.wav"
    if self_wav.is_file() and self_wav.stat().st_size > 4000:
        return self_wav
    hero_wav = DONORS_DIR / f"{speaker}_donor.wav"
    if hero_wav.is_file() and hero_wav.stat().st_size > 4000:
        return hero_wav
    return DONORS_DIR / "jackie_donor.wav"


def resynth_fixed_lines():
    from pocket_tts import TTSModel
    print(f"Synthesizing {len(LINES_TO_RESYNTH)} fixed/missing Polish story lines with Pocket-TTS...")
    model = TTSModel.load_model(config="hf://shefowl/pocket-tts-polish-6l/config.yaml", temp=0.72, quantize=True)
    for key, (speaker, text_pl) in LINES_TO_RESYNTH.items():
        donor = get_donor(key, speaker)
        tts_text = respell_for_tts(text_pl)
        out_wav = VOICEPACK / f"{key}.wav"
        temp_raw = VOICEPACK / f"{key}.raw.wav"
        state = model.get_state_for_audio_prompt(str(donor))
        audio = model.generate_audio(state, tts_text)
        write_wav_pcm16(temp_raw, model.sample_rate, audio)
        subprocess.run([
            str(FFMPEG), "-y", "-i", str(temp_raw),
            "-af", "loudnorm=I=-16:TP=-1.0:LRA=11",
            "-ac", "1", "-ar", "24000", str(out_wav)
        ], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, check=True)
        if temp_raw.exists():
            temp_raw.unlink()
        print(f"  [TTS OK] {key} ({speaker})")


def prepare_pcm_frames(voice_wav: Path, out_wav: Path, rate: int, channels: int, frames: int) -> bytes:
    with wave.open(str(voice_wav)) as v:
        duration = v.getnframes() / v.getframerate()
    tempo = max(1.0, duration / (frames / rate))
    filters = []
    while tempo > 2.0:
        filters.append("atempo=2")
        tempo /= 2.0
    if tempo > 1.000001:
        filters.append(f"atempo={tempo}")
    filters += ["apad", f"atrim=end_sample={frames}"]
    subprocess.run([
        str(FFMPEG), "-v", "error", "-y", "-i", str(voice_wav),
        "-ar", str(rate), "-ac", str(channels),
        "-af", f"aresample={rate}," + ",".join(filters),
        "-c:a", "pcm_s16le", str(out_wav)
    ], check=True)
    with wave.open(str(out_wav)) as v:
        require(v.getnframes() == frames and v.getnchannels() == channels and v.getsampwidth() == 2, "PCM duration")
        return v.readframes(frames)


def encode_single_entry(path: str, voice_wav: Path, header: bytes, bulk: bytes, size: int, fmt: tuple, resident: bool):
    p, rate, channels, samples, avg, align, count, _ = fmt
    key = hashlib.sha256(path.encode()).hexdigest()[:16]
    wav_p = ENCODED / f"{key}.wav"
    enc_p = ENCODED / f"{key}.xwma"
    dec_p = ENCODED / f"{key}.decoded.wav"

    raw = prepare_pcm_frames(voice_wav, wav_p, rate, channels, samples)
    if not count:
        require(len(raw) == size, "PCM stream size")
        return (header, bulk[:-size] + raw if resident else bulk, None if resident else raw, "resident PCM" if resident else "PCM")

    subprocess.run([str(ENCODER), "-b", str(avg * 8), str(wav_p), str(enc_p)], check=True, capture_output=True)
    if resident:
        lower, upper, frames = 1, samples * 3, samples
        for _ in range(25):
            parts = chunks(enc_p.read_bytes())
            actual = len(parts[b"data"]) // align
            if actual == count:
                break
            if actual < count:
                lower = max(lower, frames + 1)
            else:
                upper = min(upper, frames - 1)
            require(lower <= upper, "Cannot fit resident packet count: " + path)
            frames = (lower + upper) // 2
            prepare_pcm_frames(voice_wav, wav_p, rate, channels, frames)
            subprocess.run([str(ENCODER), "-b", str(avg * 8), str(wav_p), str(enc_p)], check=True, capture_output=True)
        parts = chunks(enc_p.read_bytes())
        require(len(parts[b"data"]) == size and len(parts[b"dpds"]) == count * 4, "Resident stream dimensions")
        dpds = struct.unpack("<" + str(count) + "I", parts[b"dpds"])
        b_new = bulk[:len(bulk) - size - count * 4] + parts[b"dpds"] + parts[b"data"]
        h_new = bytearray(header)
        struct.pack_into("<I", h_new, p + 6, dpds[-1] // (channels * 2))
        audio_format(bytes(h_new), b_new, size, True)
        return bytes(h_new), b_new, None, "resident xWMA"
    else:
        h_new, b_new, f_new = patch_xwma(header, bulk, size, enc_p.read_bytes())
        subprocess.run([str(ENCODER), str(enc_p), str(dec_p)], check=True, capture_output=True)
        return h_new, b_new, f_new, "xWMA"


def find_adpcm_format(header: bytes, bulk: bytes, stream_size: int | None, resident: bool):
    for p in range(8, len(header) - 79):
        rate = struct.unpack_from("<I", header, p)[0]
        if not (20000 <= rate <= 48000) or header[p + 4] != 4 or header[p + 5] != 1:
            continue
        samples, avg, align = struct.unpack_from("<III", header, p + 6)
        count, size = struct.unpack_from("<II", header, p + 26)
        bulk_size = struct.unpack_from("<I", header, p + 55)[0]
        if not samples or (stream_size is not None and size != stream_size) or bulk_size != len(bulk):
            continue
        if align == 0x00800046 and size > 0 and size % 70 == 0:
            return p, 44100, 1, (size // 70) * 128, avg, align, count, size
    raise ValueError("Not a 70B MS-ADPCM entry")


def apply_all_audio():
    if "--no-resynth" not in sys.argv:
        resynth_fixed_lines()

    # Ensure XX variants of re-synthesized lines are also updated
    for base_k in ("Sd00010Jackie", "Sd00020Jackie", "Sd12610DrJames"):
        src_w = VOICEPACK / f"{base_k}.wav"
        dst_w = VOICEPACK / f"{base_k}XX.wav"
        if src_w.is_file():
            shutil.copyfile(src_w, dst_w)

    print("Loading baseline and candidate caches...")
    base_caches = {s: Cache(BASELINE, s) for s in ("H.Misc_en", "B.Misc_en", "F.Misc_en")}
    cand_caches = {s: Cache(CANDIDATE, s) for s in ("H.Misc_en", "B.Misc_en", "F.Misc_en")}

    base_bytes = {s: (BASELINE / f"{s}.cache").read_bytes() for s in base_caches}
    cand_bytes = {s: (CANDIDATE / f"{s}.cache").read_bytes() for s in cand_caches}

    output = {s: {} for s in base_caches}

    # 1. Carry over all existing valid candidate replacements first
    for s in ("H.Misc_en", "B.Misc_en", "F.Misc_en"):
        for path, (pos, off, packed, size) in cand_caches[s].entries.items():
            b_ent = base_caches[s].entries.get(path)
            if b_ent and (b_ent[1] != off or b_ent[2] != packed or b_ent[3] != size):
                output[s][path] = cand_bytes[s][off : off + packed]
            elif b_ent:
                # Also check if bytes changed in-place (same size)
                c_slice = cand_bytes[s][off : off + packed]
                b_slice = base_bytes[s][b_ent[1] : b_ent[1] + b_ent[2]]
                if c_slice != b_slice:
                    output[s][path] = c_slice

    print(f"Carried over existing candidate replacements: H={len(output['H.Misc_en'])}, B={len(output['B.Misc_en'])}, F={len(output['F.Misc_en'])}")

    # 2. Apply reviewed-audio-patches.json (Sd05150Vinnie, Sd05160Vinnie) if present
    rev_path = STAGE / "reviewed-audio-patches.json"
    if rev_path.is_file():
        rev = json.loads(rev_path.read_text(encoding="utf-8"))
        items = rev if isinstance(rev, list) else rev.get("patches", [])
        for item in items:
            path = item["path"]
            payloads = item.get("payloads", {})
            for stem in ("H.Misc_en", "B.Misc_en", "F.Misc_en"):
                if stem in payloads:
                    output[stem][path] = base64.b64decode(payloads[stem])
            print(f"  [REVIEWED PATCH OK] {path}")

    # 3. Encode and apply the newly re-synthesized fixed lines + 3 MS-ADPCM + 97 resident xWMA
    resynth_keys = set(LINES_TO_RESYNTH.keys()) | {"Sd00010JackieXX", "Sd00020JackieXX", "Sd12610DrJamesXX"}
    adpcm_count = 0
    resident_xwma_count = 0
    resynth_applied_count = 0

    for path, h_ent in base_caches["H.Misc_en"].entries.items():
        stem_key = Path(path).name.removesuffix("_en.wav")
        voice_wav = VOICEPACK / f"{stem_key}.wav"
        if not voice_wav.is_file():
            continue

        hp = STAGE / "extract/H.Misc_en" / path
        bp = STAGE / "extract/B.Misc_en" / path
        if not hp.is_file() or not bp.is_file():
            continue

        header = hp.read_bytes()
        bulk = bp.read_bytes()
        resident = path not in base_caches["F.Misc_en"].entries
        size = None if resident else base_caches["F.Misc_en"].entries[path][3]

        # Check if this is one of the 3 MS-ADPCM 4-bit (70-byte block, 128 samples/block) files
        try:
            fmt = audio_format(header, bulk, size, resident)
        except ValueError:
            try:
                p, rate, channels, samples, avg, align, count, adpcm_size = find_adpcm_format(header, bulk, size, resident)
            except ValueError:
                continue
            tmp_pcm_wav = ENCODED / f"adpcm_{stem_key}.wav"
            raw_pcm = prepare_pcm_frames(voice_wav, tmp_pcm_wav, rate, 1, samples)
            samples_i16 = np.frombuffer(raw_pcm, dtype=np.int16)
            adpcm_bytes = encode_ms_adpcm_70(samples_i16)
            require(len(adpcm_bytes) == adpcm_size, "Encoded ADPCM size mismatch")

            if resident:
                output["H.Misc_en"][path] = header
                output["B.Misc_en"][path] = bulk[:-adpcm_size] + adpcm_bytes
            else:
                output["H.Misc_en"][path] = header
                output["B.Misc_en"][path] = bulk
                output["F.Misc_en"][path] = adpcm_bytes
            adpcm_count += 1
            print(f"  [MS-ADPCM 70B OK] {path} ({'resident' if resident else 'streaming'}, {adpcm_size} bytes)")
            continue

        if resident:
            size = struct.unpack_from("<I", header, fmt[0] + 30)[0]

        # Re-encode if in resynth_keys
        if stem_key in resynth_keys:
            h_new, b_new, f_new, kind = encode_single_entry(path, voice_wav, header, bulk, size, fmt, resident)
            output["H.Misc_en"][path] = h_new
            output["B.Misc_en"][path] = b_new
            if f_new is not None:
                output["F.Misc_en"][path] = f_new
            resynth_applied_count += 1
            print(f"  [RESYNTH ENCODED OK] {path} ({kind})")
            continue

        # If resident xWMA (count > 0), apply from stage/encoded/<sha256[:16]>.xwma!
        p, rate, channels, samples, avg, align, count, _ = fmt
        if resident and count > 0:
            key_hash = hashlib.sha256(path.encode()).hexdigest()[:16]
            enc_p = ENCODED / f"{key_hash}.xwma"
            if not enc_p.is_file():
                # Encode it now
                h_new, b_new, _, _ = encode_single_entry(path, voice_wav, header, bulk, size, fmt, True)
            else:
                parts = chunks(enc_p.read_bytes())
                require(len(parts[b"data"]) == size and len(parts[b"dpds"]) == count * 4, f"Resident stream dimensions: {path}")
                dpds = struct.unpack("<" + str(count) + "I", parts[b"dpds"])
                require(all(a <= b for a, b in zip((0,) + dpds, dpds)) and dpds[-1] > 0, f"Resident packet table: {path}")
                b_new = bulk[:len(bulk) - size - count * 4] + parts[b"dpds"] + parts[b"data"]
                h_arr = bytearray(header)
                struct.pack_into("<I", h_arr, p + 6, dpds[-1] // (channels * 2))
                h_new = bytes(h_arr)
                require(len(b_new) == len(bulk) and h_new[:p + 6] == header[:p + 6] and h_new[p + 10:] == header[p + 10:], "Resident layout changed")
                audio_format(h_new, b_new, size, True)
            output["H.Misc_en"][path] = h_new
            output["B.Misc_en"][path] = b_new
            resident_xwma_count += 1

    print(f"Applied: {resynth_applied_count} re-synthesized fixed lines, {resident_xwma_count} resident xWMA lines, {adpcm_count} MS-ADPCM 70B lines.")
    print(f"Final replacement counts: H.Misc_en={len(output['H.Misc_en'])}, B.Misc_en={len(output['B.Misc_en'])}, F.Misc_en={len(output['F.Misc_en'])}")

    print("Writing updated H.Misc_en, B.Misc_en, F.Misc_en to candidate...")
    for stem, cache in base_caches.items():
        cache.write(CANDIDATE, output[stem])
    print("Done writing candidate audio caches!")


if __name__ == "__main__":
    apply_all_audio()
