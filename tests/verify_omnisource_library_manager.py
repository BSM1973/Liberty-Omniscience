"""Require the complete native manager QA result from both runners."""
import argparse
from pathlib import Path
p=argparse.ArgumentParser()
p.add_argument("--directory",type=Path,required=True)
args=p.parse_args()
expected="Library manager: verified install, exact protected bytes, no overwrite, missing/wrong key, CRC relocation, ambiguous refusal, corruption and cleanup PASS"
for platform in ("macOS ARM64","Windows x64"):
    file=args.directory/f"Omniscience-v1.4.0-RC1-library-manager-{platform}"/"omnisource-library-manager.txt"
    if file.read_text(encoding="utf-8").strip()!="Acoustic playback: resident/streaming PCM preview parity and exact duplicate reuse PASS\n"+expected:
        raise ValueError(f"{platform}: missing exact native manager QA result")
    print(f"{platform}: library manager PASS")
