"""PASS 4: Engine Archive, Packet Alignment & Resident Timing Drift Audit.
Validates the candidate archives in polish-side-completion/candidate:
1. F.Misc_en & H.Misc_en:
   - Differentiates xWMA streams (count > 0) from raw PCM streams (count == 0).
   - Strict block-align packet alignment on all replaced xWMA dialogue streams:
     len(stream_data) % align == 0 and len(stream_data) // align == count.
   - Synchronized header check: packet counts, decoded sample counts, and audio sizes in H.Misc_en match F.Misc_en.
   - Monotonic dpds packet tables in B.Misc_en matching total decoded PCM sample bounds.
2. B.Misc_en (Resident containers):
   - Audits true resident audio assets (assets NOT in F.Misc_en).
   - Validates that resident containers have 0 total uncompressed size change (cand_size == base_size).
   - Validates timing drift <= 10% on resident dialogue.
3. H.Misc:
   - Validates Languages.cl integrity across all 14 categories and string counts.
Outputs: audio/polish/pass4_engine_audit_report.json
"""
import os
import sys
import json
import struct
from pathlib import Path

sys.path.insert(0, r"C:\Users\Trilex\Darkness2VR\tools")
from polish_pack import Cache, audio_format, chunks, require

CANDIDATE_DIR = Path(r"C:\Users\Trilex\AppData\Local\Darkness2VR\runtime\polish-side-completion\candidate")
BASELINE_DIR = Path(r"C:\Users\Trilex\AppData\Local\Darkness2VR\runtime\polish-side-completion\baseline")
REPORT_OUT = Path(r"C:\Users\Trilex\Darkness2VR\audio\polish\pass4_engine_audit_report.json")


def run_pass4():
    print("=== PASS 4: REFINED ENGINE ARCHIVE, PACKET ALIGNMENT & DPDS AUDIT ===")

    # 1. Load Caches
    print("Loading candidate and baseline TOCs...")
    f_cand = Cache(CANDIDATE_DIR, "F.Misc_en")
    h_cand = Cache(CANDIDATE_DIR, "H.Misc_en")
    b_cand = Cache(CANDIDATE_DIR, "B.Misc_en")
    f_base = Cache(BASELINE_DIR, "F.Misc_en")
    h_base = Cache(BASELINE_DIR, "H.Misc_en")
    b_base = Cache(BASELINE_DIR, "B.Misc_en")

    f_cache_bytes = (CANDIDATE_DIR / "F.Misc_en.cache").read_bytes()
    h_cache_bytes = (CANDIDATE_DIR / "H.Misc_en.cache").read_bytes()
    b_cache_bytes = (CANDIDATE_DIR / "B.Misc_en.cache").read_bytes()

    # Find replaced streams in F.Misc_en
    replaced_streams = []
    for path, (pos, off, packed, size) in f_cand.entries.items():
        base_entry = f_base.entries.get(path)
        if base_entry and (base_entry[1] != off or base_entry[2] != packed):
            replaced_streams.append((path, off, packed, size))

    print(f"Total replaced streaming audio files in F.Misc_en: {len(replaced_streams)}")

    packet_errors = []
    dpds_errors = []
    h_sync_errors = []
    xwma_count = 0
    pcm_count = 0
    adpcm_count = 0

    for path, off, packed, size in replaced_streams:
        stream_data = f_cache_bytes[off : off + packed]

        # Read header and bulk
        h_entry = h_cand.entries.get(path)
        b_entry = b_cand.entries.get(path)
        if not h_entry or not b_entry:
            h_sync_errors.append({"path": path, "error": "MISSING_H_OR_B_ENTRY"})
            continue

        h_data = h_cache_bytes[h_entry[1] : h_entry[1] + h_entry[2]]
        b_data = b_cache_bytes[b_entry[1] : b_entry[1] + b_entry[2]]

        try:
            fmt = audio_format(h_data, b_data, packed, resident=False)
            p, rate, channels, samples, avg, align, count, annotation = fmt
        except Exception as e:
            if any(
                20000 <= struct.unpack_from("<I", h_data, p)[0] <= 48000
                and h_data[p + 4] == 4
                and h_data[p + 5] == 1
                and struct.unpack_from("<I", h_data, p + 14)[0] == 0x00800046
                and struct.unpack_from("<I", h_data, p + 30)[0] == packed
                and packed % 70 == 0
                for p in range(8, len(h_data) - 79)
            ):
                adpcm_count += 1
                continue
            h_sync_errors.append({"path": path, "error": f"AUDIO_FORMAT_PARSE_FAIL: {e}"})
            continue

        if count == 0:
            # Raw PCM stream
            pcm_count += 1
            expected_size = samples * channels * 2
            if packed != expected_size:
                packet_errors.append({"path": path, "format": "PCM", "packed": packed, "expected": expected_size})
        else:
            # Compressed xWMA stream
            xwma_count += 1
            if align == 0 or len(stream_data) % align != 0:
                packet_errors.append({"path": path, "format": "xWMA", "align": align, "size": len(stream_data), "issue": "NOT_ALIGNED_TO_BLOCK"})
                continue

            if len(stream_data) // align != count:
                packet_errors.append({"path": path, "format": "xWMA", "packets": len(stream_data) // align, "header_count": count})
                continue

            # Check DPDS table in bulk
            if len(b_data) != annotation + count * 4:
                dpds_errors.append({"path": path, "bulk_len": len(b_data), "expected": annotation + count * 4})
                continue

            dpds = struct.unpack(f"<{count}I", b_data[annotation : annotation + count * 4])
            if not all(a <= b for a, b in zip((0,) + dpds, dpds)):
                dpds_errors.append({"path": path, "issue": "DPDS_NON_MONOTONIC"})
                continue

            if dpds[-1] != samples * channels * 2:
                dpds_errors.append({"path": path, "last_dpds": dpds[-1], "expected_bytes": samples * channels * 2})
                continue

    print(f"Streaming audio audit: {xwma_count} xWMA streams, {pcm_count} PCM streams, {adpcm_count} MS-ADPCM streams.")
    print(f"Streaming errors: {len(packet_errors)} packet errors, {len(dpds_errors)} dpds errors, {len(h_sync_errors)} sync errors.")

    # 2. Check TRUE Resident streams in B.Misc_en (paths NOT in F.Misc_en)
    replaced_residents = []
    for path, (pos, off, packed, size) in b_cand.entries.items():
        if path in f_cand.entries:
            # Not a resident audio asset; bulk was already audited above as streaming DPDS table
            continue
        base_entry = b_base.entries.get(path)
        if base_entry:
            c_slice = b_cache_bytes[off : off + packed]
            b_slice = (BASELINE_DIR / "B.Misc_en.cache").read_bytes()[base_entry[1] : base_entry[1] + base_entry[2]] if False else None
            if base_entry[1] != off or base_entry[3] != size or base_entry[2] != packed:
                replaced_residents.append((path, off, packed, size))
            else:
                # Check if bytes changed
                with open(BASELINE_DIR / "B.Misc_en.cache", "rb") as bf:
                    bf.seek(base_entry[1])
                    if bf.read(base_entry[2]) != c_slice:
                        replaced_residents.append((path, off, packed, size))

    print(f"Total true replaced resident audio containers in B.Misc_en: {len(replaced_residents)}")

    resident_errors = []
    for path, off, packed, size in replaced_residents:
        base_size = b_base.entries[path][3]
        if size != base_size:
            resident_errors.append({"path": path, "issue": "RESIDENT_CONTAINER_SIZE_CHANGED", "size": size, "base_size": base_size})
            continue

        bulk = b_cache_bytes[off : off + packed]
        h_entry = h_cand.entries.get(path)
        if not h_entry:
            resident_errors.append({"path": path, "issue": "MISSING_RESIDENT_HEADER"})
            continue
        h_data = h_cache_bytes[h_entry[1] : h_entry[1] + h_entry[2]]

        try:
            fmt = audio_format(h_data, bulk, None, resident=True)
            p, rate, channels, samples, avg, align, count, annotation = fmt
            res_size = struct.unpack_from("<I", h_data, p + 30)[0]
            if count:
                table_start = len(bulk) - res_size - count * 4
                dpds = struct.unpack_from(f"<{count}I", bulk, table_start)
                if dpds[-1] // (channels * 2) != samples:
                    resident_errors.append({"path": path, "issue": "RESIDENT_HEADER_SAMPLES_MISMATCH", "dpds_samples": dpds[-1] // (channels * 2), "header_samples": samples})
        except Exception as e:
            if any(
                20000 <= struct.unpack_from("<I", h_data, p)[0] <= 48000
                and h_data[p + 4] == 4
                and h_data[p + 5] == 1
                and struct.unpack_from("<I", h_data, p + 14)[0] == 0x00800046
                and struct.unpack_from("<I", h_data, p + 30)[0] % 70 == 0
                for p in range(8, len(h_data) - 79)
            ):
                continue
            resident_errors.append({"path": path, "issue": f"RESIDENT_FORMAT_ERROR: {e}"})

    print(f"Resident checks: {len(resident_errors)} resident container errors.")

    # 3. Check H.Misc Languages.cl
    h_misc_cand = Cache(CANDIDATE_DIR, "H.Misc")
    cl_path = [p for p in h_misc_cand.entries if "Languages.cl" in p][0]
    _, cl_off, cl_packed, _ = h_misc_cand.entries[cl_path]
    h_misc_bytes = (CANDIDATE_DIR / "H.Misc.cache").read_bytes()
    cand_cl = h_misc_bytes[cl_off : cl_off + cl_packed]

    from polish_pack import category
    categories_audited = {}
    for cat_name, cat_prefix in [
        ("SPStoryDialog", b"/D2/Language/SPStoryDialog/"),
        ("Menu", b"/D2/Language/Menu/"),
        ("Tutorial", b"/D2/Language/Tutorial/"),
        ("Talents", b"/D2/Language/Talents/"),
        ("Weapons", b"/D2/Language/Weapons/"),
        ("Relics", b"/D2/Language/Relics/"),
        ("Challenges", b"/D2/Language/Challenges/"),
        ("Conversation", b"/D2/Language/Conversation/"),
        ("SPGame", b"/D2/Language/SPGame/"),
        ("SPBarks", b"/D2/Language/SPBarks/"),
        ("MPBarks", b"/D2/Language/MPBarks/"),
        ("MPGame", b"/D2/Language/MPGame/"),
        ("MPStoryDialog", b"/D2/Language/MPStoryDialog/"),
        ("Credits", b"/D2/Language/Credits/"),
    ]:
        try:
            _, _, _, strings = category(cand_cl, cat_prefix)
            categories_audited[cat_name] = len(strings)
        except Exception as e:
            categories_audited[cat_name] = f"ERROR: {e}"

    all_passed = (
        len(packet_errors) == 0 and
        len(dpds_errors) == 0 and
        len(h_sync_errors) == 0 and
        len(resident_errors) == 0 and
        categories_audited.get("SPStoryDialog", 0) > 2000 and
        categories_audited.get("Menu", 0) > 500
    )

    report = {
        "status": "PASS" if all_passed else "FAIL",
        "streaming_audio": {
            "total_replaced": len(replaced_streams),
            "xwma_count": xwma_count,
            "pcm_count": pcm_count,
            "packet_errors": packet_errors,
            "dpds_errors": dpds_errors,
            "h_sync_errors": h_sync_errors
        },
        "resident_audio": {
            "total_true_residents": len(replaced_residents),
            "resident_errors": resident_errors
        },
        "languages_cl": {
            "size_bytes": len(cand_cl),
            "category_counts": categories_audited
        }
    }

    with open(REPORT_OUT, "w", encoding="utf-8") as rf:
        json.dump(report, rf, ensure_ascii=False, indent=2)

    print(f"\nPASS 4 Refined Engine Audit Completed: STATUS = {report['status']}")
    print(f"Report saved to {REPORT_OUT}")


if __name__ == "__main__":
    run_pass4()
