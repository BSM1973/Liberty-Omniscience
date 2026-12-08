"""AH11: immutable cross-platform evidence, not a release approval."""
import csv
import json
import math
from pathlib import Path
from collections import defaultdict

RUNS = {"AH4":47974809384, "AH6":47974922257, "AH7":48008795319,
        "AH8":48008886597, "AH9":48008946446, "AH10":48032687176}
PLATFORMS = {"macOS ARM64":"darwin", "Windows x64":"win32"}
METRICS = ("mean_budget_pct","p95_budget_pct","p99_budget_pct","max_budget_pct")
root=Path("ah11-evidence")
out=Path("ah11-results")
out.mkdir(exist_ok=True)
records={}
for phase, run in RUNS.items():
    records[phase]={}
    for name, platform in PLATFORMS.items():
        folder=root/str(run)/("Cosmos-paired-"+name)
        paths=list(folder.rglob("master-approval.json"))
        if len(paths)!=1:
            raise RuntimeError(f"Missing/ambiguous report: {phase} {name}: {paths}")
        g=json.loads(paths[0].read_text())
        if g["platform"]!=platform or g["candidate_version"]!="0.8.5.56" or g["hardware_certification"] is not False:
            raise RuntimeError(f"Unexpected provenance: {phase} {name}")
        expected=180 if phase in ("AH6","AH8","AH9","AH10") else 60
        if g["configs"]!=expected:
            raise RuntimeError(f"Incomplete configuration matrix: {phase} {name}")
        summary={}
        for group in ("all_buffers","short_buffers"):
            summary[group]={m:g[group][m]["mean_relative_delta_pct"] for m in METRICS}
            if not all(isinstance(v,(int,float)) and math.isfinite(v) for v in summary[group].values()):
                raise RuntimeError("Invalid performance statistic")
            summary[group]["deadline_misses"]=g[group]["deadline_misses"]
        combined=g.get("combined_master_gate_pass",False)
        if combined and g.get("reference_path_control"):
            raise RuntimeError("Control incorrectly approved")
        records[phase][platform]={"run":run,"configs":expected,"control":g.get("reference_path_control"),"relative_gate":combined,**summary}
        if phase=="AH10":
            abs_paths=list(folder.rglob("musical-absolute-budget.json"))
            if len(abs_paths)!=1:
                raise RuntimeError("Missing absolute measurements")
            absolute=json.loads(abs_paths[0].read_text())
            rows=[]
            for label in ("A","B"):
                cases=absolute[label]["entries"]
                expected_keys={(str(f),str(r),str(m),"1",t) for f in (32,64,128,256,512) for r in (48000,96000) for m in (2,3) for t in (1,2)}
                actual_keys={(str(c["frames"]),str(c["sample_rate"]),str(c["mode"]),str(c["unison"]),c["trial"]) for c in cases}
                if len(cases)!=40 or actual_keys!=expected_keys:
                    raise RuntimeError("Incomplete musical matrix")
                for c in cases:
                    values=[c[k] for k in (*METRICS,"deadline_misses")]
                    if not all(isinstance(v,(int,float)) and math.isfinite(v) and v>=0 for v in values):
                        raise RuntimeError("Invalid absolute budget")
                    passed=c["deadline_misses"]==0 and c["p99_budget_pct"]<=70
                    if c["pass"]!=passed:
                        raise RuntimeError("Inconsistent absolute gate")
                    rows.append({"platform":platform,"label":label,**c})
                if absolute[label]["passed_cases"]!=sum(c["pass"] for c in cases):
                    raise RuntimeError("Inconsistent reported total")
            records[phase][platform]["absolute"]={label:{"passed":sum(c["pass"] for c in rows if c["label"]==label),"total":40} for label in ("A","B")}
            with (out/("absolute-"+platform+".csv")).open("w",newline="") as f:
                w=csv.DictWriter(f,fieldnames=list(rows[0]))
                w.writeheader()
                w.writerows(sorted(rows,key=lambda c:(c["pass"],-c["deadline_misses"],-c["p99_budget_pct"])))
            grouped=defaultdict(list)
            for c in rows:
                grouped[(c["label"],c["sample_rate"],c["frames"],c["mode"])].append(c)
            records[phase][platform]["blocking_configs"]=[{"label":k[0],"sample_rate":k[1],"frames":k[2],"mode":k[3],"failures":sum(not c["pass"] for c in v),"worst_p99":max(c["p99_budget_pct"] for c in v),"misses":sum(c["deadline_misses"] for c in v)} for k,v in grouped.items() if not all(c["pass"] for c in v)]
# Strict release status is intentionally separate from successful report generation.
decision={"version":"0.8.5.56","main_reference":"5c32006a729a06ae701fa0756e554244acef943a","windows":"AH10 provisional candidate only" if records["AH10"]["win32"]["relative_gate"] else "reference retained","macOS":"reference retained; no optimized candidate approved","absolute_gate_pass":all(records["AH10"][p]["absolute"][label]["passed"]==40 for p in PLATFORMS.values() for label in ("A","B")),"hardware_certification":False,"release_approved":False,"reason":"Physical host qualification and AH12 pending; relative results alone cannot authorize release.","runs":records}
(out/"ah11-selection.json").write_text(json.dumps(decision,indent=2)+"\n")
print(json.dumps({k:v for k,v in decision.items() if k!="runs"},indent=2))
for p in PLATFORMS.values():
    print(p, records["AH10"][p]["absolute"])
    for c in sorted(records["AH10"][p]["blocking_configs"],key=lambda x:-x["worst_p99"])[:8]:
        print(c)
print("AH11 RELEASE GATE: NOT APPROVED; report generation is diagnostic only")
