# AH13 — v0.8.5.56 MULTITIMBRAL GOLD MASTER: integration dossier
Status: OPEN / NOT APPROVED. This branch is a planning and evidence inventory, not an integration candidate.
Baseline: MAIN 5c32006a729a06ae701fa0756e554244acef943a (v0.8.5.55).
Audit: 2026-12-08. Latest HEAD and exact workflow SHA must be rechecked before integration.

## Selection register
| Candidate | Exact tested SHA | Workflow run | Disposition |
|---|---|---|---|
| MAIN | 5c32006a729a06ae701fa0756e554244acef943a | 47502919073 | preserve; both full functional CI jobs green |
| Existing release/v0.8.5.56-candidate | c60b5a4c9331b520a0ba3db3b5430a2896c1ddd0 | 47787652998 | earlier candidate; 12 commits ahead of MAIN; do not merge wholesale |
| AH6 Windows | a00812b5da815e30c49d9c7012c69a62798788a2 | 47974922257 | relative candidate only; rerun against actual MAIN and check absolute budget |
| AH10 paired absolute load | db051a249abd3fdeaa91e45fcf410c22115146e3 | 48032687176 | relative Windows gate passed; absolute gate failed; macOS control only |
| AH11 selection | 4ed0566d73a4af47728fd5a42ec7fda5f538038e | 48066617691 | report only, release not approved |
| AH12.4 stable FM/AM history | 049d75937a36000634040ce3027d744f5a76a7fa | 48094744553 | macOS 370/370 PCM comparisons passed, relative gate failed; exclude macOS candidate; Windows pending |
| AH12.5 unmodulated oscillator fast path | 19397fc123c1302dcc47a97eeee1de9ac94727e9 | 48108452494 | both platforms pending |
| AH12.6 voice reset | 2789170873d7f2e405c193e810e1c13bfa65255c | 48113718009 | exact audio hashes 54/54 each; strict relative timing cases Windows 21/54, macOS 18/54; do not enable |
| AH12.7 preset worker | 9d28e4ab3fe06ba52fb7c983e0b9e77c095fc315 | 48074721458 | QA-only worker diagnostic; Windows 10/36 strict, macOS 0/36; not production-ready |
| AH12 recovery | e6859faa2311770dcdaf55c8eeaf95ee41be013c | 48121950216 | original strict endurance branch; both jobs pending |
All links: https://github.com/BSM1973/Liberty-Omniscience/actions/runs/<run-id>.

## Mandatory gates (no relaxation)
1. Reconcile all branch diffs against the exact MAIN head. Retain historical branches and evidence; never bulk-merge contradictory experiments. Earlier audit: 100 fast-diagnostic branch heads matched green runs; green diagnostic status is not performance approval.
2. Select only independently reproducible, audio-equivalent optimizations with favorable per-platform/per-rate results and unchanged strict timing gates. Compare against identical production policies, not a different control path. Do not copy QA-only code into production without separate qualification.
3. Build combined integration candidate from verified MAIN; resolve overlapping edits explicitly, record original SHA and chosen hunks, preserve existing tests. No production multicore or concurrent reclamation.
4. Full fast-diagnostic on exact combined candidate SHA: native builds, DSP, 370 presets, roundtrip, UI, FX, filters, state, packages. Verify real artifact availability and architecture.
5. AH12.8 short buffers 32/64; AH12.9 6 rates x 6 buffers per platform, 100 seconds per case, eight parts and 32 layers; zero skipped/late/overrun/lock misses; all buses finite/audible, all preset changes complete. Report CI scheduler limitations and absolute DSP budget separately; 60 min matrix is not a continuous hardware endurance test.
6. Physical host acceptance: Apple Silicon and Windows x64, AU/VST3 as supported, PDC, multi-output, MIDI, automation, save/reopen, preset changes, 60 min uninterrupted representative sessions, memory and dropout evidence. Record machine/interface/host versions and workload; do not assert unmeasured capabilities. Full processor lifetime/race qualification remains open; production cache deletion stays releaseResources-only.
7. AH14: exact candidate SHA reviewed, full functional CI and strict timing evidence accepted, manual audio/GUI validation, no regression, owner confirmation of hardware test results. Confirm MAIN has not advanced before a controlled merge. Re-run fast-diagnostic on resulting MAIN SHA. No branch deletion, no history rewrite or commercial release.
8. Update version and roadmap only in the actual qualified integration candidate. v0.9 professional performance work is out of this phase.

## Known blockers
- Original AH12 strict endurance failed on both platforms; recovery run not finished.
- AH12.4 macOS functional success is not a performance success.
- AH12.6 timing gate failed despite exact audio.
- AH12.7 asynchronous publication has not passed strict across both platforms and is QA-only.
- No physical DAW evidence or release approval recorded.
