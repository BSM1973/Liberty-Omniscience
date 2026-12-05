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
for i, label in enumerate("ABBA", 1):
    folder = out / f"{i}-{label}"
    folder.mkdir(exist_ok=True)
    name = "CosmosPresetQAReference" if label == "A" else "CosmosPresetQA"
    subprocess.run([str(build / (name + suffix)), "--load-only"], cwd=folder, check=True)
    with (folder / "cosmos-fmam-load-matrix.csv").open(newline="") as f:
        rows = list(csv.DictReader(f))
    matrix = {tuple(r[k] for k in keys): r for r in rows}
    if len(rows) != 60 or len(matrix) != 60 or any(r["finite"] != "1" or r["all_buses_energy"] != "1" or r["callbacks"] != "512" for r in rows):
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
