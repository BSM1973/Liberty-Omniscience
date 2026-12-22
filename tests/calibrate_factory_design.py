"""Generate v1.2.4 design-only calibration from verified native QA ZIPs.

Historical v1.2.3 calibration is intentionally not an input/output of this tool.
"""
import argparse
import csv
import hashlib
import io
import json
import math
from pathlib import Path
import re
import zipfile

REPORT = "cosmos-preset-sound-design.csv"
CSV_PATH = "docs/OMNISOURCE-v1.2.4-design-gain-calibration.csv"
HEADER_PATH = "Source/FactoryPresetDesignGain.h"
PRESET_COUNT = 370
REMEASURE = {174, 175, 176, 177, 178, 179, 180, 243}
FAILED_INITIAL = {243, 244, 245, 250, 258, 259, 260}
INITIAL_SOURCE = (51064511458, "a3256b750bb1de9ec4b15abb6d7896e7e9489770")
RECOVERY_SOURCE = (51073716617, "4fc5c121ed7b22547702dc8daae66e10522c8a11")
WEAK = {232, 233, 240, 243, 244, 245, 250, 251, 252, 258, 259, 260} | set(range(174, 181))


def expected_failures(stage, run, commit):
    # A red source run can supply measurements, not approval. Only accept
    # these exact known runs/presets, never arbitrary failing native reports.
    if stage == "provisional_recovery":
        if (run, commit) != INITIAL_SOURCE:
            raise ValueError("Unexpected provisional source")
        return FAILED_INITIAL
    if (run, commit) == RECOVERY_SOURCE:
        return {176}
    return set()


def target_for(i):
    cat = ((i - 270 if i >= 270 else i) % 100) // 10
    return -29 if cat in (1, 5, 7, 9) and not 200 <= i < 270 else -26


def derive_trim(i, rms, peak):
    if not (math.isfinite(rms) and math.isfinite(peak) and 0 < rms <= peak <= 1):
        raise ValueError(f"Invalid native levels at preset {i+1}")
    # Report raw values are already at master .70, with zero post-FX gain.
    return math.floor(10 * max(0, min(30, target_for(i) - 20 * math.log10(rms),
                                      -16 - 20 * math.log10(peak)))) / 10


def verify_report(path, artifact_id, expected_sha, allowed_failures):
    expected_sha = expected_sha.removeprefix("sha256:")
    h = hashlib.sha256()
    with Path(path).open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    if h.hexdigest() != expected_sha or artifact_id <= 0:
        raise ValueError("Artifact SHA-256 or identity mismatch")
    with zipfile.ZipFile(path) as z:
        if z.namelist().count(REPORT) != 1:
            raise ValueError("Missing or repeated native report")
        data = z.read(REPORT)  # CRC checked by zipfile
    rows = list(csv.DictReader(io.StringIO(data.decode("utf-8-sig"), newline="")))
    if len(rows) != PRESET_COUNT:
        raise ValueError("Expected 370 native renders")
    failures = set()
    for i, row in enumerate(rows):
        if int(row["preset"]) != i+1 or row["passed"] not in ("0", "1"):
            raise ValueError("Preset order or pass status invalid")
        derive_trim(i, float(row["raw_rms"]), float(row["raw_peak"]))
        if row["passed"] == "0":
            failures.add(i+1)
        for key in ("new_rms", "new_peak", "legacy_rms", "chord_peak", "shape_difference", "recall_error"):
            if not math.isfinite(float(row[key])):
                raise ValueError(f"Nonfinite {key} at preset {i+1}")
        if i+1 == 176 and allowed_failures == {176}:
            # The single source failure was RMS at the old provisional trim;
            # verify the report supports a gain-only correction before freezing.
            rms, peak = float(row["raw_rms"]), float(row["raw_peak"])
            trim = derive_trim(i, rms, peak)
            if not (row["passed"] == "0" and float(row["trim_db"]) == 20
                    and 0 < float(row["new_rms"]) < .01
                    and 0 < float(row["new_peak"]) < .5
                    and float(row["shape_difference"]) > 1e-4
                    and 0 <= float(row["recall_error"]) < 1e-4
                    and rms * 10**(trim/20) >= .01
                    and peak * 10**(trim/20) <= 10**(-16/20)):
                raise ValueError("Preset 176 source does not support gain-only recovery")
    if failures != allowed_failures:
        raise ValueError(f"Unexpected native QA failures: {sorted(failures)}")
    return rows, {"id": artifact_id, "digest": "sha256:"+expected_sha,
                  "report_sha256": hashlib.sha256(data).hexdigest(), "failed_presets": sorted(failures)}


def applied_trim(i, measured, stage):
    # Seven newly quiet granular textures receive a low-pass harmonic support
    # oscillator. Their previous raw measurements cannot calibrate that recipe.
    # Preset 243 is also revoiced; start at its prior peak-limited measured trim.
    if stage == "provisional_recovery" and i+1 in REMEASURE:
        return 20.0 if i+1 != 243 else measured
    return measured


def verify_frozen(root, calibration):
    stage = calibration["stage"]
    if stage not in ("provisional_recovery", "measured_frozen"):
        raise ValueError("Invalid design calibration stage")
    expected = sorted(REMEASURE) if stage == "provisional_recovery" else []
    if calibration["remeasure_presets"] != expected:
        raise ValueError("Unexpected remeasurement set")
    if not re.fullmatch(r"[0-9a-f]{40}", calibration["source_commit"]) or calibration["source_run"] <= 0:
        raise ValueError("Missing source run/commit")
    platforms = calibration["artifacts"]
    if set(platforms) != {"macOS ARM64", "Windows x64"}:
        raise ValueError("Both native measurements required")
    allowed_failures = expected_failures(stage, calibration["source_run"], calibration["source_commit"])
    for a in platforms.values():
        if not (a["id"] > 0 and re.fullmatch(r"sha256:[0-9a-f]{64}", a["digest"])
                and re.fullmatch(r"[0-9a-f]{64}", a["report_sha256"])
                and a["failed_presets"] == sorted(allowed_failures)):
            raise ValueError("Invalid artifact provenance")
    data = (root / CSV_PATH).read_bytes().replace(b"\r\n", b"\n")  # Canonical LF on every runner.
    if hashlib.sha256(data).hexdigest() != calibration["csv_sha256"]:
        raise ValueError("Design calibration CSV digest mismatch")
    rows = list(csv.DictReader(io.StringIO(data.decode("utf-8"), newline="")))
    header = (root / HEADER_PATH).read_text(encoding="utf-8")
    gains = [float(x) for x in re.findall(r"([0-9]+\.[0-9]+)f", header)]
    if len(rows) != PRESET_COUNT or len(gains) != PRESET_COUNT:
        raise ValueError("Design table must cover all 370 presets")
    for i, row in enumerate(rows):
        if int(row["preset"]) != i+1:
            raise ValueError("Design table preset order mismatch")
        mac_rms, mac_peak = float(row["mac_rms"]), float(row["mac_peak"])
        win_rms, win_peak = float(row["windows_rms"]), float(row["windows_peak"])
        derive_trim(i, mac_rms, mac_peak)
        derive_trim(i, win_rms, win_peak)
        measured = derive_trim(i, max(mac_rms,win_rms), max(mac_peak,win_peak))
        actual = applied_trim(i, measured, stage)
        if stage == "measured_frozen":
            factor = 10**(actual/20)
            if max(mac_peak,win_peak) * factor > 10**(-16/20) + 1e-9:
                raise ValueError(f"Projected peak exceeds -16 dBFS at preset {i+1}")
            if i+1 in WEAK and min(mac_rms,win_rms) * factor < .01:
                raise ValueError(f"Projected weak preset below -40 dBFS: {i+1}")
        pending = int(i+1 in expected)
        if not (int(row["target_rms_dbfs"]) == target_for(i)
                and measured == float(row["measured_trim_db"])
                and actual == float(row["trim_db"]) == gains[i]
                and int(row["needs_remeasurement"]) == pending):
            raise ValueError(f"Design calibration mismatch: preset {i+1}")


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--root", type=Path, default=Path(__file__).resolve().parents[1])
    for plat in ("mac", "windows"):
        p.add_argument(f"--{plat}-zip", required=True, type=Path)
        p.add_argument(f"--{plat}-id", required=True, type=int)
        p.add_argument(f"--{plat}-sha256", required=True)
    p.add_argument("--run", required=True, type=int)
    p.add_argument("--commit", required=True)
    p.add_argument("--provisional-recovery", action="store_true")
    args = p.parse_args()
    stage = "provisional_recovery" if args.provisional_recovery else "measured_frozen"
    allowed_failures = expected_failures(stage, args.run, args.commit)
    mac, mac_evidence = verify_report(args.mac_zip,args.mac_id,args.mac_sha256,allowed_failures)
    win, win_evidence = verify_report(args.windows_zip,args.windows_id,args.windows_sha256,allowed_failures)
    path = args.root / CSV_PATH
    gains = []
    with path.open("w", encoding="utf-8", newline="") as stream:
        writer = csv.writer(stream, lineterminator="\n")
        writer.writerow(["preset","mac_rms","mac_peak","windows_rms","windows_peak","target_rms_dbfs","measured_trim_db","trim_db","needs_remeasurement"])
        for i,(m,w) in enumerate(zip(mac,win)):
            rms = max(float(m["raw_rms"]),float(w["raw_rms"]))
            peak = max(float(m["raw_peak"]),float(w["raw_peak"]))
            measured = derive_trim(i,rms,peak)
            trim = applied_trim(i,measured,stage)
            gains.append(trim)
            writer.writerow([i+1,m["raw_rms"],m["raw_peak"],w["raw_rms"],w["raw_peak"],target_for(i),
                             f"{measured:.1f}",f"{trim:.1f}",int(args.provisional_recovery and i+1 in REMEASURE)])
    with (args.root / HEADER_PATH).open("w", encoding="utf-8", newline="\n") as f:
        f.write("#pragma once\n#include <array>\nnamespace cosmos {\n"
                "// Native design measurement table; historical factory trims remain separate.\n"
                "inline constexpr std::array<float,370> factoryPresetDesignGainDb = {\n")
        for i in range(0,len(gains),10):
            f.write("    "+", ".join(f"{g:.1f}f" for g in gains[i:i+10])+",\n")
        f.write("};\n}\n")
    calibration = {"stage":stage,"source_run":args.run,"source_commit":args.commit,
                   "artifacts":{"macOS ARM64":mac_evidence,"Windows x64":win_evidence},
                   "csv_sha256":hashlib.sha256(path.read_bytes()).hexdigest(),
                   "remeasure_presets":sorted(REMEASURE) if args.provisional_recovery else []}
    verify_frozen(args.root,calibration)
    print(json.dumps(calibration,indent=2))


if __name__ == "__main__":
    main()
