import csv, pathlib, subprocess, sys, statistics
root = pathlib.Path.cwd()
out = root / "cosmos-paired"
out.mkdir(exist_ok=True)
build = root / "build"
if sys.platform == "win32":
    build = build / "Release"
suffix = ".exe" if sys.platform == "win32" else ""
data = {"A": [], "B": []}
musical = {"A": [], "B": []}
keys = ("frames", "sample_rate", "mode", "unison", "detune_cents")
metrics = ("mean_budget_pct", "p95_budget_pct", "p99_budget_pct", "max_budget_pct", "deadline_misses")
for i, label in enumerate("BAAB", 1):
    folder = out / f"{i}-{label}"
    folder.mkdir(exist_ok=True)
    name = "CosmosPresetQAReference" if label == "A" else "CosmosPresetQA"
    subprocess.run([str(build / (name + suffix)), "--load-only"], cwd=folder, check=True)
    with (folder / "cosmos-fmam-load-matrix.csv").open(newline="") as f:
        rows = list(csv.DictReader(f))
    matrix = {tuple(r[k] for k in keys): r for r in rows}
    if len(rows) != 180 or len(matrix) != 180 or any(r["finite"] != "1" or r["all_buses_energy"] != "1" or r["callbacks"] != "512" for r in rows):
        raise SystemExit("Invalid load matrix")
    data[label].append(matrix)
    with (folder / "cosmos-fmam-musical-matrix.csv").open(newline="") as f:
        profile = list(csv.DictReader(f))
    expected_profile = {(str(fr), str(sr), str(mode), "1") for fr in (32,64,128,256,512) for sr in (48000,96000) for mode in (2,3)}
    actual_profile = {tuple(r[k] for k in ("frames","sample_rate","mode","unison")) for r in profile}
    if len(profile) != 20 or actual_profile != expected_profile or any(r["finite"] != "1" or r["all_buses_energy"] != "1" or r["callbacks"] != "512" for r in profile):
        raise SystemExit("Invalid musical load matrix")
    musical[label].append(profile)
common = set(data["A"][0])
if any(set(m) != common for matrices in data.values() for m in matrices):
    raise SystemExit("Unmatched matrix configurations")
with (out / "comparison.csv").open("w", newline="") as f:
    writer = csv.writer(f)
    writer.writerow([*keys, *[f"{m}_{s}" for m in metrics for s in ("reference", "candidate", "delta_pct")]])
    for k in sorted(common):
        row = list(k)
        for metric in metrics:
            a = statistics.median(float(m[k][metric]) for m in data["A"])
            b = statistics.median(float(m[k][metric]) for m in data["B"])
            row.extend((a, b, (b/a-1)*100 if a else ""))
        writer.writerow(row)
print((out / "comparison.csv").read_text())


# Release candidate diagnostic gate: report separately from compile/audio test success.
import json
def median_metric(label, key, metric):
    return statistics.median(float(m[key][metric]) for m in data[label])
def group_summary(group):
    result = {}
    for metric in metrics:
        aa = [median_metric("A", k, metric) for k in group]
        bb = [median_metric("B", k, metric) for k in group]
        if metric == "deadline_misses":
            result[metric] = {"reference": sum(aa), "candidate": sum(bb), "pass": sum(bb) <= sum(aa)}
        else:
            deltas = [(b/a-1)*100 for a,b in zip(aa,bb) if a > 0]
            delta = statistics.mean(deltas) if deltas else None
            result[metric] = {"mean_relative_delta_pct": delta, "pass": delta is not None and delta <= 0}
    return result
short = sorted(k for k in common if int(k[0]) in (32,64))
all_summary = group_summary(sorted(common))
short_summary = group_summary(short)
required = ("mean_budget_pct", "p95_budget_pct", "p99_budget_pct", "deadline_misses")
peak_pass = all(g["max_budget_pct"]["pass"] for g in (all_summary,short_summary))
rate_summaries = {str(rate): group_summary(sorted(k for k in common if int(k[1]) == rate)) for rate in (44100,48000,88200,96000,176400,192000)}
rate_pass = all(g[m]["pass"] for g in rate_summaries.values() for m in required)
passed = all(g[m]["pass"] for g in (all_summary,short_summary) for m in required)
gate = {"candidate_version":"0.8.5.56", "platform":sys.platform, "peak_gate_pass":peak_pass and sys.platform == "win32", "per_rate_gate_pass":rate_pass and sys.platform == "win32", "combined_master_gate_pass":peak_pass and rate_pass and passed and sys.platform == "win32", "per_rate":rate_summaries, "trial_order":"BAAB", "configs":len(common),
        "short_buffer_configs":len(short), "all_buffers":all_summary, "short_buffers":short_summary,
        "performance_gate_pass":passed and sys.platform == "win32", "observed_relative_gate_pass":passed, "hardware_certification":False, "candidate_policy":"Windows combined candidate; macOS reference-path control", "active_candidate_platform":"win32", "reference_path_control":sys.platform != "win32",
        "note":"Strict aggregate relative gate; not a hard realtime certification. CI status remains diagnostic."}
# Absolute-budget diagnostic: no averaging away any missed deadline or failed trial.
absolute = {}
for label, trials in musical.items():
    entries = []
    for trial, rows in enumerate(trials, 1):
        for r in rows:
            vals = {m: float(r[m]) for m in metrics}
            if not all(__import__("math").isfinite(v) and v >= 0 for v in vals.values()):
                raise SystemExit("Invalid absolute budget measurement")
            entries.append({"trial":trial, **{k:r[k] for k in keys}, **vals,
                            "pass":vals["deadline_misses"] == 0 and vals["p99_budget_pct"] <= 70})
    absolute[label] = {"cases":len(entries), "passed_cases":sum(e["pass"] for e in entries),
                       "all_pass":all(e["pass"] for e in entries), "entries":entries}
gate["musical_absolute_budget_diagnostic"] = {k:{n:v[n] for n in ("cases","passed_cases","all_pass")} for k,v in absolute.items()}
gate["musical_absolute_budget_is_hardware_certification"] = False
# Both binaries use the same platform policy; only the experimental oscillator fast path differs.
gate.update({"peak_gate_pass":peak_pass,"per_rate_gate_pass":rate_pass,"combined_master_gate_pass":peak_pass and rate_pass and passed,"performance_gate_pass":passed,"candidate_policy":"AH12.5 unmodulated oscillator fast path only; matched baseline on each OS","active_candidate_platform":sys.platform,"reference_path_control":False,"hardware_certification":False,"release_approved":False})
(out / "musical-absolute-budget.json").write_text(json.dumps(absolute, indent=2)+"\n", encoding="utf-8")
(out / "master-approval.json").write_text(json.dumps(gate, indent=2)+"\n", encoding="utf-8")
print("AH12.5 RELATIVE DIAGNOSTIC:", "PASS" if gate["combined_master_gate_pass"] else "NOT APPROVED")
print(json.dumps(gate, indent=2))
