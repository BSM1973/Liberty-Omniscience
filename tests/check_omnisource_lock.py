"""Verify the frozen Gold Master source tree and package provenance."""
import argparse
import csv
import math
import hashlib
import json
import os
from pathlib import Path
import plistlib
import re
import struct
import tempfile
import subprocess
import zipfile
from calibrate_factory_design import verify_frozen

ROOT = Path(__file__).resolve().parents[1]
LOCK = ROOT / "docs" / "OMNISOURCE-v1.3.9-lock.json"

def git(*args):
    return subprocess.check_output(["git", "-C", str(ROOT), *args], text=True).strip()

def load_lock():
    manifest = json.loads(LOCK.read_text(encoding="utf-8"))
    cmake = (ROOT / "CMakeLists.txt").read_text(encoding="utf-8")
    match = re.search(r"project\(LibertyOmniscience VERSION ([0-9.]+) ", cmake)
    if not match or match[1] != manifest["release"]:
        raise ValueError("Release candidate version mismatch")
    for identity in ("BUNDLE_ID com.libertymusicsoftware.omniscience", "PLUGIN_MANUFACTURER_CODE Lbty", "PLUGIN_CODE Omns"):
        if identity not in cmake:
            raise ValueError("Plugin identity changed: " + identity)
    previous = json.loads((ROOT / "docs" / "OMNISOURCE-v1.3.8-lock.json").read_text(encoding="utf-8"))
    prev, now = previous["source_git_blobs"], manifest["source_git_blobs"]
    changed = sorted(k for k in prev.keys() | now.keys() if prev.get(k) != now.get(k))
    if changed != manifest["reviewed_changes"] or changed != ["Source/CosmosEngine.h", "Source/CosmosStudioUI.h", "Source/HybridOscillator.h", "Source/OmnisourceLoader.h", "Source/OmnisourceStream.h", "Source/Plugin.cpp"]:
        raise ValueError("Unexpected change outside reviewed correction scope")
    evidence = manifest["previous_candidate"]
    if (evidence["release"], evidence["candidate"]) != (previous["release"], previous["candidate"]):
        raise ValueError("Previous candidate identity mismatch")
    entries = evidence["artifacts"]
    if len(entries) != 2 or {a["platform"] for a in entries} != {"macOS ARM64", "Windows x64"}:
        raise ValueError("Both prior CI platforms required")
    for a in entries:
        if a["conclusion"] != "success" or not re.fullmatch(r"sha256:[0-9a-f]{64}", a["digest"]) or a["id"] <= 0 or a["job_id"] <= 0:
            raise ValueError("Missing prior CI evidence")
    approval = evidence["approval"]
    if approval["conclusion"] != "success" or not re.fullmatch(r"sha256:[0-9a-f]{64}", approval["digest"]) or approval["id"] <= 0 or approval["job_id"] <= 0:
        raise ValueError("Missing prior Gold Master approval")
    # Recompute the checked-in table from measured, cross-platform QA inputs.
    with (ROOT / "docs" / "OMNISOURCE-v1.2.3-gain-calibration.csv").open(encoding="utf-8", newline="") as stream:
        rows = list(csv.DictReader(stream))
    header = (ROOT / "Source" / "FactoryPresetGain.h").read_text(encoding="utf-8")
    gains = [float(x) for x in re.findall(r"([0-9]+\.[0-9]+)f", header)]
    if len(rows) != 370 or len(gains) != 370:
        raise ValueError("Factory gain table must cover all 370 presets")
    for i, row in enumerate(rows):
        if int(row["preset"]) != i + 1:
            raise ValueError("Factory gain preset order mismatch")
        rms = max(float(row["windows_rms"]), float(row["mac_rms"]))
        peak = max(float(row["windows_peak"]), float(row["mac_peak"]))
        cat = ((i - 270 if i >= 270 else i) % 100) // 10
        target = -29 if cat in (1, 5, 7, 9) and not 200 <= i < 270 else -26
        master = 20 * math.log10(.7 / .61)
        trim = math.floor(10 * max(0, min(30, target - 20 * math.log10(rms) - master,
                                          -16 - 20 * math.log10(peak) - master))) / 10
        if not (0 < rms <= peak <= 1 and int(row["target_rms_dbfs"]) == target
                and trim == float(row["trim_db"]) == gains[i]):
            raise ValueError("Factory gain calibration mismatch: " + str(i + 1))
    if manifest["design_calibration"] != previous["design_calibration"]:
        raise ValueError("Frozen v1.2.4 calibration changed")
    verify_frozen(ROOT, manifest["design_calibration"])
    return manifest

def check_source(manifest):
    expected = manifest["source_git_blobs"]
    if (ROOT / ".git").exists():
        # Git objects avoid checkout line-ending conversions on Windows.
        actual = {}
        for line in git("ls-tree", "-r", "HEAD", "Source").splitlines():
            meta, path = line.split("\t", 1)
            mode, kind, sha = meta.split()
            if kind == "blob": actual[path] = sha
        if git("diff", "HEAD", "--name-only", "--", "Source") or git("ls-files", "--others", "--exclude-standard", "--", "Source"):
            raise ValueError("Uncommitted source changes")
    else:
        actual = {}
        for path in (ROOT / "Source").rglob("*"):
            if path.is_file():
                data = path.read_bytes()
                actual[path.relative_to(ROOT).as_posix()] = hashlib.sha1(b"blob " + str(len(data)).encode() + b"\0" + data).hexdigest()
    if actual != expected:
        differing = sorted(k for k in actual.keys() | expected.keys() if actual.get(k) != expected.get(k))
        raise ValueError("Frozen sources changed: " + ", ".join(differing))
    for path, digest in manifest["qualification_git_blobs"].items():
        if (ROOT / ".git").exists():
            if git("rev-parse", "HEAD:" + path) != digest or git("diff", "HEAD", "--name-only", "--", path):
                raise ValueError("Frozen qualification changed: " + path)
        else:
            data = (ROOT / path).read_bytes()
            if hashlib.sha1(b"blob " + str(len(data)).encode() + b"\0" + data).hexdigest() != digest:
                raise ValueError("Frozen qualification changed: " + path)
    print("OMNISOURCE source lock PASS:", len(expected), "files")

def package_manifest(manifest, archive, platform, output):
    version = manifest["release"]
    with zipfile.ZipFile(archive) as z:
        if z.testzip() is not None:
            raise ValueError("Corrupt ZIP member")
        names = z.namelist()
        def find(suffix):
            matches = [n for n in names if n == suffix or n.endswith("/" + suffix)]
            if len(matches) != 1: raise ValueError("Missing or repeated package member: " + suffix)
            return matches[0]
        if platform == "macOS ARM64":
            formats = ("AU", "VST3", "Standalone")
            for bundle in ("Omniscience.component", "Omniscience.vst3", "Omniscience.app"):
                plist = plistlib.loads(z.read(find(bundle + "/Contents/Info.plist")))
                if plist.get("CFBundleShortVersionString") != version:
                    raise ValueError(f"{bundle}: unexpected version {plist.get('CFBundleShortVersionString')}")
                find(bundle + "/Contents/MacOS/Omniscience")
            # Architecture is separately verified by lipo before packaging.
        elif platform == "Windows x64":
            formats = ("VST3", "Standalone")
            for member in ("Omniscience.exe", "Omniscience.vst3/Contents/x86_64-win/Omniscience.vst3"):
                with z.open(find(member)) as stream:
                    header = stream.read(64)
                    if len(header) != 64 or header[:2] != b"MZ": raise ValueError("Invalid PE image")
                    offset = struct.unpack_from("<I", header, 60)[0]
                    if not 64 <= offset <= 1024*1024: raise ValueError("Invalid PE header offset")
                    stream.seek(offset)
                    pe = stream.read(6)
                    if pe != b"PE\0\0\x64\x86": raise ValueError("Not a Windows x64 PE image")
        else: raise ValueError("Unknown platform")
    sha = hashlib.sha256()
    with archive.open("rb") as f:
        for chunk in iter(lambda: f.read(1024*1024), b""): sha.update(chunk)
    result = {
        "version": version, "candidate": manifest["candidate"],
        "platform": platform, "formats": formats,
        "commit": os.environ.get("GITHUB_SHA") or git("rev-parse", "HEAD"),
        "run_id": os.environ.get("GITHUB_RUN_ID"),
        "source_lock_sha256": hashlib.sha256(json.dumps(manifest, sort_keys=True, separators=(",", ":")).encode("utf-8")).hexdigest(),
        "archive": archive.name, "archive_size": archive.stat().st_size,
        "archive_sha256": sha.hexdigest(),
        "previous_gm_commit": manifest["baseline"],
        "previous_gm_run": manifest["baseline_ci"],
        "distribution": "development archive; not a signed/notarized installer",
        "design_calibration_stage": manifest["design_calibration"]["stage"],
        "physical_evidence": "v1.3.9 acoustic oscillator trim, dynamic response, full representative PCM overview and pre-FX voice peak; synthetic QA only for this candidate; no private bank or production keys bundled",
    }
    output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print("Release candidate package manifest written:", output)

def approve_packages(manifest, directory, output):
    # Revalidate downloaded archives independently, not merely their reported checksums.
    approved = []
    with tempfile.TemporaryDirectory() as tmp:
        recomputed = Path(tmp) / "manifest.json"
        for slug, platform in (("macOS-ARM64", "macOS ARM64"), ("Windows-x64", "Windows x64")):
            name = f"Omniscience-v{manifest['release']}-{manifest['candidate'].upper()}-{slug}"
            archive = directory / name / (name + ".zip")
            recorded = json.loads((directory / name / (name + ".json")).read_text(encoding="utf-8"))
            package_manifest(manifest, archive, platform, recomputed)
            actual = json.loads(recomputed.read_text(encoding="utf-8"))
            if recorded != actual:
                raise ValueError("Package provenance mismatch: " + name)
            approved.append(actual)
    result = {
        "status": "ci-approved-development-candidate",
        "release": manifest["release"], "candidate": manifest["candidate"],
        "commit": approved[0]["commit"], "run_id": approved[0]["run_id"],
        "previous_candidate": manifest["previous_candidate"],
        "design_calibration_stage": manifest["design_calibration"]["stage"],
        "packages": approved,
        "distribution": "not published; commercial signing and notarization pending",
        "physical_evidence": approved[0]["physical_evidence"],
    }
    output.write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print("Gold Master cross-platform CI approval PASS:", output)

def self_test(manifest):
    # Synthetic archive metadata only; never claim it is a real plugin build.
    version = manifest["release"]
    with tempfile.TemporaryDirectory() as tmp:
        tmp = Path(tmp)
        previous = os.environ.get("GITHUB_SHA")
        os.environ["GITHUB_SHA"] = "SYNTHETIC-SELF-TEST"
        try:
            mac, win, output = tmp/"mac.zip", tmp/"win.zip", tmp/"manifest.json"
            def write_mac(v):
                with zipfile.ZipFile(mac, "w") as z:
                    for bundle in ("Omniscience.component", "Omniscience.vst3", "Omniscience.app"):
                        z.writestr(bundle+"/Contents/Info.plist", plistlib.dumps({"CFBundleShortVersionString":v}))
                        z.writestr(bundle+"/Contents/MacOS/Omniscience", b"fixture")
            def write_win(machine):
                pe = bytearray(134);pe[:2]=b"MZ";struct.pack_into("<I",pe,60,128)
                pe[128:132]=b"PE\0\0";struct.pack_into("<H",pe,132,machine)
                with zipfile.ZipFile(win,"w") as z:
                    z.writestr("Omniscience.exe",pe)
                    z.writestr("Omniscience.vst3/Contents/x86_64-win/Omniscience.vst3",pe)
            write_mac(version);package_manifest(manifest,mac,"macOS ARM64",output)
            write_win(0x8664);package_manifest(manifest,win,"Windows x64",output)
            assert json.loads(output.read_text())["archive_sha256"]==hashlib.sha256(win.read_bytes()).hexdigest()
            # Exercise successful dual-platform approval, then reject corrupt provenance.
            root = tmp / "packages"
            for slug, archive, platform in (("macOS-ARM64", mac, "macOS ARM64"), ("Windows-x64", win, "Windows x64")):
                name = f"Omniscience-v{version}-{manifest['candidate'].upper()}-{slug}"
                target = root / name
                target.mkdir(parents=True)
                final_archive = target / (name + ".zip")
                final_archive.write_bytes(archive.read_bytes())
                package_manifest(manifest, final_archive, platform, target / (name + ".json"))
            approve_packages(manifest, root, output)
            assert json.loads(output.read_text())["status"] == "ci-approved-development-candidate"
            wrong = json.loads((target / (name + ".json")).read_text())
            wrong["commit"] = "WRONG-COMMIT"
            (target / (name + ".json")).write_text(json.dumps(wrong))
            try: approve_packages(manifest, root, output)
            except ValueError: pass
            else: raise AssertionError("Mismatched provenance accepted")
            for writer,arg,archive,platform in ((write_mac,"0.0.0",mac,"macOS ARM64"),(write_win,0x14c,win,"Windows x64")):
                writer(arg)
                try: package_manifest(manifest,archive,platform,output)
                except ValueError: pass
                else: raise AssertionError("Invalid fixture accepted")
        finally:
            if previous is None: os.environ.pop("GITHUB_SHA",None)
            else: os.environ["GITHUB_SHA"]=previous
    print("Release package validator self-test PASS (synthetic metadata only)")

if __name__ == "__main__":
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument("--self-test", action="store_true")
    p.add_argument("--approve-dir", type=Path)
    p.add_argument("--archive", type=Path)
    p.add_argument("--platform", choices=["macOS ARM64", "Windows x64"])
    p.add_argument("--output", type=Path)
    args = p.parse_args()
    m = load_lock()
    check_source(m)
    if args.self_test: self_test(m)
    if args.archive:
        if not args.platform or not args.output: p.error("--archive requires --platform and --output")
        package_manifest(m, args.archive, args.platform, args.output)
    if args.approve_dir:
        if not args.output: p.error("--approve-dir requires --output")
        approve_packages(m, args.approve_dir, args.output)

