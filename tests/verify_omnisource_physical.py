"""Check consistency of reported physical QA CSV; does not authenticate hardware."""
import argparse
import csv
import math
from pathlib import Path

RATES = (44100, 48000, 88200, 96000, 176400, 192000)
BLOCKS = (32, 64, 128, 256, 512, 1024)

def validate(rows, full_matrix=True):
    failures = []
    observed = set()
    devices = set()
    for i, row in enumerate(rows, 1):
        try:
            def integer(k): return int(row[k])
            def real(k):
                v = float(row[k])
                if not math.isfinite(v): raise ValueError(k)
                return v
            rate, block = integer("requested_rate"), integer("requested_block")
            key = (rate, block)
            duration = integer("requested_seconds")
            expected = duration * rate // block
            device = (row["device_type"], row["device_name"])
            zero = ("invalid_blocks", "callback_overruns", "host_timestamp_gaps",
                    "host_timestamp_invalid", "callback_arrival_gaps", "reference_path",
                    "cache_misses", "urgent_drops")
            ok = (
                key not in observed and rate in RATES and block in BLOCKS
                and all(device) and duration >= 4
                and integer("file_bytes") >= 1_000_000_000
                and integer("dense") == 1 and integer("dense_spread_probes") == 128
                and integer("actual_rate") == rate and integer("actual_block") == block
                and integer("parts") == 8 and integer("voices") == 32
                and integer("expected_callbacks") == expected
                and integer("rendered_callbacks") == expected
                and real("observed_span_seconds") >= (expected - 2) * block / rate - .00005
                and 0 <= real("max_callback_us") <= block * 1_000_000 / rate + .005
                and 0 <= real("max_callback_interval_us") <= 1.5 * block * 1_000_000 / rate + .005
                and 0 <= real("max_host_interval_us") <= 1.5 * block * 1_000_000 / rate + .005
                and integer("xruns_before") >= 0 and integer("xruns_after") == integer("xruns_before")
                and integer("worker_pages") > 0
                and all(integer(k) == 0 for k in zero)
                and all(integer(k) == 1 for k in ("finite_audio", "structural_pass", "strict_pass"))
                and row["status"] == "completed"
            )
            if not ok: failures.append(f"row {i}: incomplete or failed ({rate}/{block})")
            observed.add(key); devices.add(device)
        except (KeyError, ValueError, ZeroDivisionError, TypeError) as e:
            failures.append(f"row {i}: invalid or missing field: {e}")
    if not observed: failures.append("No physical cases")
    if len(devices) != 1: failures.append("Expected one consistent device per matrix")
    if full_matrix and observed != {(r,b) for r in RATES for b in BLOCKS}:
        failures.append("Missing or unexpected rate/buffer pairs")
    return failures

def self_test():
    base = dict(requested_rate="48000", requested_block="64", requested_seconds="4",
                file_bytes="1000001000", dense="1", dense_spread_probes="128",
                device_type="SYNTHETIC",device_name="UNIT TEST ONLY", actual_rate="48000",actual_block="64",
                parts="8",voices="32",expected_callbacks="3000",rendered_callbacks="3000",
                observed_span_seconds="3.998",max_callback_us="100",max_callback_interval_us="1334",
                max_host_interval_us="1334",xruns_before="0",xruns_after="0",worker_pages="100",
                finite_audio="1",structural_pass="1",strict_pass="1",status="completed")
    for key in ("invalid_blocks","callback_overruns","host_timestamp_gaps","host_timestamp_invalid",
                "callback_arrival_gaps","reference_path","cache_misses","urgent_drops"): base[key]="0"
    assert not validate([base], False)
    assert validate([base], True)
    for k,v in (("xruns_before","-1"),("xruns_after","1"),("strict_pass","0"),
                ("cache_misses","1"),("actual_block","128"),("observed_span_seconds","1"),
                ("max_callback_us","NaN"),("file_bytes","64000000"),("dense_spread_probes","0")):
        assert validate([{**base,k:v}], False), k
    assert validate([base,base], False)
    print("Physical CSV accounting self-test PASS (synthetic only)")

if __name__ == "__main__":
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument("csv_file",nargs="?",type=Path)
    p.add_argument("--single",action="store_true",help="Check a subset without declaring matrix qualification")
    p.add_argument("--self-test",action="store_true")
    args=p.parse_args()
    if args.self_test: self_test()
    elif args.csv_file:
        with args.csv_file.open(encoding="utf-8-sig",newline="") as stream:
            errors=validate(list(csv.DictReader(stream)),not args.single)
        if errors:
            print("\n".join(errors))
            raise SystemExit(1)
        print("CSV consistent with strict reported results; physical provenance and DAW evidence still require confirmation.")
    else: p.error("Provide a CSV file or --self-test")
