import csv, pathlib, subprocess, sys, statistics
root = pathlib.Path.cwd()
out = root / "cosmos-paired"
out.mkdir(exist_ok=True)
build = root / "build"
if sys.platform == "win32":
    build = build / "Release"
suffix = ".exe" if sys.platform == "win32" else ""
data = {"A": [], "B": []}
keys = ("frames", "sample_rate", "mode", "unison", "detune_cents")
metrics = ("mean_budget_pct", "p95_budget_pct", "p99_budget_pct", "max_budget_pct", "deadline_misses")
for i, label in enumerate("ABBABAAB", 1):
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
passed = all(g[m]["pass"] for g in (all_summary,short_summary) for m in required)
rate_summaries = {str(rate): group_summary(sorted(k for k in common if int(k[1]) == rate)) for rate in (44100,48000,88200,96000,176400,192000)}
rate_pass = all(g[m]["pass"] for g in rate_summaries.values() for m in metrics)
gate = {"candidate_version":"0.8.5.56", "platform":sys.platform, "trial_order":"ABBABAAB", "peak_gate_pass":peak_pass and sys.platform == "win32", "combined_master_gate_pass":peak_pass and rate_pass and passed and sys.platform == "win32", "per_rate_gate_pass":rate_pass and sys.platform == "win32", "per_rate":rate_summaries, "configs":len(common),
        "short_buffer_configs":len(short), "all_buffers":all_summary, "short_buffers":short_summary,
        "performance_gate_pass":passed and sys.platform == "win32", "observed_relative_gate_pass":passed, "hardware_certification":False, "candidate_policy":"Windows combined candidate; macOS reference-path control", "active_candidate_platform":"win32", "reference_path_control":sys.platform != "win32",
        "note":"Strict aggregate relative gate; not a hard realtime certification. CI status remains diagnostic."}
(out / "master-approval.json").write_text(json.dumps(gate, indent=2)+"\n", encoding="utf-8")
print("MASTER PERFORMANCE GATE:", "REFERENCE-PATH CONTROL (NOT A CANDIDATE APPROVAL)" if gate["reference_path_control"] else ("PASS" if passed else "NOT APPROVED"))
print(json.dumps(gate, indent=2))
