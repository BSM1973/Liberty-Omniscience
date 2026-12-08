"""Read the original AH12 evidence without relaxing the acceptance criteria."""
import csv, json, math
from pathlib import Path
src=Path("ah12-original/cosmos-ah12-realtime.csv")
with src.open(newline="") as f:
    rows=list(csv.DictReader(f))
expected={(rate,frames) for rate in (44100,48000,88200,96000,176400,192000) for frames in (32,64,128,256,512,1024)}
if len(rows)!=36 or {(int(r["rate"]),int(r["frames"])) for r in rows}!=expected:
    raise RuntimeError("Incomplete original AH12 matrix")
out=[]
for r in rows:
    ints=("rate","frames","expected_callbacks","rendered_callbacks","skipped_callbacks","late_callbacks","callback_overruns","rss_start","rss_peak","rss_end","automation_events","preset_changes","finite","all_buses_audible","strict_deadline_pass")
    floats=("scheduled_seconds","wall_seconds","mean_budget_pct","p95_budget_pct","p99_budget_pct","peak_budget_pct")
    d={k:int(r[k]) for k in ints}
    d.update({k:float(r[k]) for k in floats})
    if any(v<0 or not math.isfinite(v) for v in d.values()):
        raise RuntimeError("Invalid measurement")
    if d["expected_callbacks"]!=d["rate"]*100//d["frames"] or d["rendered_callbacks"]+d["skipped_callbacks"]!=d["expected_callbacks"]:
        raise RuntimeError("Invalid callback accounting")
    if d["late_callbacks"]>d["rendered_callbacks"] or d["callback_overruns"]>d["rendered_callbacks"]:
        raise RuntimeError("Invalid deadline accounting")
    if d["strict_deadline_pass"] and (d["skipped_callbacks"] or d["late_callbacks"] or d["callback_overruns"]):
        raise RuntimeError("Inconsistent original strict gate")
    d["rss_growth_bytes"]=d["rss_end"]-d["rss_start"]
    d["scheduling_or_noncallback_pressure"]=bool(d["skipped_callbacks"] or d["late_callbacks"]>d["callback_overruns"])
    d["callback_budget_failure"]=bool(d["callback_overruns"])
    out.append(d)
summary={"source_run":48056260591,"platform":"Windows x64","configs":len(out),"strict_pass_count":sum(d["strict_deadline_pass"] for d in out),"scheduled_seconds":sum(d["scheduled_seconds"] for d in out),"wall_seconds":sum(d["wall_seconds"] for d in out),"callback_budget_failure_configs":sum(d["callback_budget_failure"] for d in out),"scheduling_or_noncallback_pressure_configs":sum(d["scheduling_or_noncallback_pressure"] for d in out),"nonfinite_configs":sum(not d["finite"] for d in out),"inaudible_configs":sum(not d["all_buses_audible"] for d in out),"all_strict_pass":all(d["strict_deadline_pass"] for d in out),"hardware_certification":False,"note":"Scheduling pressure is a diagnostic flag, not proof of OS jitter. Skipped slots have no measured DSP timing. RSS growth alone is not proof of a leak.","rows":out}
Path("ah12-analysis").mkdir(exist_ok=True)
Path("ah12-analysis/windows.json").write_text(json.dumps(summary,indent=2)+"\n")
print(json.dumps({k:v for k,v in summary.items() if k!="rows"},indent=2))
for d in sorted(out,key=lambda v:(v["strict_deadline_pass"],-v["skipped_callbacks"],-v["callback_overruns"])):
    print(d)
print("Original strict status:", "PASS" if summary["all_strict_pass"] else "FAIL; release remains blocked")
