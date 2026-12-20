# OMNISOURCE v1.1.7.1 — Zero-dropout realtime optimization

This milestone optimizes the real-time path without reducing the 32-voice / eight-part workload or relaxing the strict gate.

## Changes

- Static acoustic playback uses a specialized native renderer only when the patch has acoustic banks, no oscillator requiring hybrid rendering, no active routing/LFO/mod-envelope/Nexus, no dynamic filter modulation and no layer bus output. Mixed/modulated/FX-bus patches fall back to the existing renderer.
- The fast path retains oscillator order, pitch, ADSR and filter clocks (including muted layers), drive, pan, stereo summing, articulation/release and bank-switch transitions. The existing experimentalMatrixFast flag can disable it for A/B tests.
- Paired interpolation within a page now obtains a single bounded reader pin and validates the page key before accessing both samples. No pin survives the call. Cross-page interpolation still uses the individual frame paths; preload and corruption checks remain enabled.
- New paired-read regression verifies pinned and worker pages, boundaries, and concurrent readers under eviction. Native fast/reference exact sample equality covers all six rates, mixed-mode fallback, bank transitions, pedal and pitch, filters and drive. Streaming vs resident/generic output is independently checked.
- The benchmark retains all original deadline counters and strict conditions, reports median callback time, and accepts --reference (generic render path; paired reads still enabled). --scheduler-only measures missed wake slots without rendering, with its own CSV; it rejects --strict because this is not audio qualification.

## Local paced matrix, dense synthetic 1 GB

Separate single-run Linux measurements at the same workload; timing is sensitive to scheduling and caching. The first v1.1.7.1 run precedes the addition of the diagnostic-only flags and finite-level guard. The guard does not change eligibility of the tested finite patch.

| Measure | v1.1.7 | v1.1.7.1 |
|---|---:|---:|
| Finite and structurally valid cases | 36/36 | 36/36 |
| Frame-read cache misses | 0 | 0 |
| Urgent drops | 0 | 0 |
| Skipped callbacks | 1,001 | 673 |
| Callback execution overruns | 3,060 | 540 |
| Deadline misses | 5,111 | 819 |
| Strict pass | 8/36 | 9/36 |

Median of the 36 case-by-case p99 execution-time ratios (new/old) was 0.624, not a controlled hardware benchmark. The strict gate is still red. These are native console measurements, not physical audio-device XRUNs.

A separate scheduler-only 36-case measurement (no engine, no bank, no streaming worker) skipped 1,549 slots across 19 configurations; maximum measured wake lateness 12,956.2 us. It demonstrates that this runner cannot consistently meet the requested pacing even without DSP. The counts from separate runs must not be subtracted to infer causation.

A separate dense 1 GB, 15-second endurance at 48 kHz/64 frames rendered 11,102 of 11,250 callbacks; 1,360 worker pages / 1,232 evictions, zero cache misses or dropped requests, 148 skipped slots, 64 execution overruns and 99 deadline misses (strict FAIL). The corresponding earlier v1.1.7 endurance had 96 skipped slots, 55 overruns and 76 deadline misses; this individual run did not improve timing reliability. Median v1.1.7.1 callback execution was 130.837 us. These results remain scheduler-dependent.

## Reproduction

```sh
./OmnisourceLargeBankQA --scheduler-only --matrix --seconds 1 > scheduler.csv
./OmnisourceLargeBankQA --gb 1 --dense --matrix --seconds 4 --directory /Volumes/MySSD --strict > realtime.csv
./OmnisourceLargeBankQA --gb 1 --dense --rate 192000 --block 64 --seconds 4 --reference > reference.csv
./OmnisourceLargeBankQA --gb 1 --dense --rate 192000 --block 64 --seconds 4 > optimized.csv
```

As in v1.1.7, the OS page cache is not flushed and the harness does not open a physical audio interface. Use real SSD paths, sufficient free capacity, actual instrument banks and host testing to qualify physical performance. No release or notarization is initiated.
