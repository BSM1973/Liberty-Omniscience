"""Validate the actual lossless QA report; no timing or DRM claims."""
import argparse
import csv
from pathlib import Path

def verify(path):
    rows = list(csv.reader(path.read_text(encoding="utf-8").splitlines()))
    if len(rows) != 7:
        raise ValueError(f"{path}: expected byte matrix, five PCM tests and PASS")
    if rows[-1] != ["Lossless protected container", " authenticated index and worker streaming: PASS"]:
        raise ValueError(f"{path}: missing native PASS")
    matrix = rows[0]
    if matrix[0] != "LOSSLESS_BYTE_MATRIX" or matrix[1::2] != ["plain_bytes", "container_bytes", "raw_pages", "compressed_pages"]:
        raise ValueError(f"{path}: malformed byte matrix")
    plain, stored, raw, compressed = map(int, matrix[2::2])
    if plain != 524816 or not (0 < stored < plain and raw > 0 and compressed > 0 and raw + compressed == 13):
        raise ValueError(f"{path}: missing measured compression/raw fallback")
    bits = []
    for row in rows[1:6]:
        if row[0] != "LOSSLESS_WORKER" or row[2::2] != ["wave_type", "channels", "plain_bytes", "container_bytes", "memory_bytes", "zones", "samples"]:
            raise ValueError(f"{path}: malformed worker measurement")
        fmt, channels, uncompressed, packed, memory, zones, samples = map(int, row[3::2])
        bits.append((int(row[1]), fmt, channels))
        if not (0 < packed < uncompressed and 0 < memory <= 128*1024*1024 and zones == samples == 1):
            raise ValueError(f"{path}: worker compression/memory/mapping failure")
    if bits != [(8, 1, 1), (16, 1, 2), (24, 1, 2), (32, 1, 1), (32, 3, 2)]:
        raise ValueError(f"{path}: worker format coverage mismatch")
    print(f"{path}: lossless report PASS ({stored}/{plain} bytes, {raw} raw, {compressed} compressed pages)")

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    group = p.add_mutually_exclusive_group(required=True)
    group.add_argument("--report", type=Path)
    group.add_argument("--directory", type=Path)
    args = p.parse_args()
    if args.report:
        verify(args.report)
    else:
        for platform in ("macOS ARM64", "Windows x64"):
            verify(args.directory / f"Omniscience-v1.3.2-RC1-lossless-{platform}" / "omnisource-lossless.csv")
