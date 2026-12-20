# OMNISOURCE v1.1.6 — Disk Streaming Optimization & Large Bank Qualification

## Changes

- One sequential verified read of the exact bank handle combines container CRC, per-page fingerprints, and preload. Small structural reads are rechecked; the metadata and SFZ bytes must match the verified pass. Unreferenced payloads are still included in the container CRC. No bank is published until the full CRC matches.
- Portable slicing-by-eight CRC-32/ISO-HDLC; unchanged container format and checksum. Independent bitwise and split-update tests included.
- Integer PCM pages are decoded at import only when pinned; floating PCM is still validated for finite values throughout. Worker validates page CRC on demand.
- Separate bounded urgent and speculative queues, urgent-first delivery; up to eight speculative deliveries before checking urgent again. Same 128-page cache with eight-way sets and second-chance replacement; repeat lookahead at quarter-page checkpoints; more lookahead for high pitch rates.
- Faulted banks remain muted until explicit reload; regression verifies rejected corrupt bank, restoration of original bytes, and successful cold read after reload.
- Existing native oscillator, articulation, loop, recall and cache lifetime contracts preserved. No I/O, allocation, or blocking wait in the audio path.

## Measured local qualification

Linux execution environment, synthetic stereo PCM, 48 kHz, 256-frame buffers, 8 independent native synth parts / 32 voices, one second paced rendering per row. Measurements are not a physical DAW/SSD benchmark. The dense row writes the entire file; logical rows use holes and physically stored nonzero PCM at both ends of each of eight WAV resources. All logical bytes were read and verified, including reads beyond 4 GiB. Memory is the accounted streaming storage, not total process RSS.

| File | Allocation | Verified load (s) | Streaming bytes | Max probed offset | p99 callback (us) | Frame-read cache misses | Callback overruns |
|---|---|---:|---:|---:|---:|---:|---:|
| 1 GB | Dense | 1.102 | 5497376 | 999100187 | 2298.293 | 0 | 0 |
| 1 GB | Sparse | 1.106 | 5497376 | 999100187 | 2469.331 | 0 | 1 |
| 5 GB | Sparse | 5.803 | 6473920 | 4999100195 | 2117.541 | 1024 | 0 |
| 10 GB | Sparse | 11.130 | 7694624 | 9999100195 | 2712.371 | 0 | 0 |
| 20 GB | Sparse | 21.744 | 10136032 | 19999100195 | 1447.233 | 0 | 0 |

All rows: correct CRC, 8 non-silent stereo parts, finite native output, cold-page probes matching the original PCM, no urgent request drops. A frame-read cache miss is not a count of physical audible glitches. The strict zero-miss/zero-overrun criterion was not met in the sparse 1 and 5 GB runs. No claim of unconditional real-time performance.

Single-run A/B: same dense 1 GB fixture and local environment, prior v1.1.5 verified load 8.890 s vs v1.1.6 1.102 s (~8.1x faster). OS file caching, CPU scheduling and storage affect these figures; not a controlled hardware throughput benchmark.

## Reproduction on a physical Mac / Windows machine

Build the `OmnisourceLargeBankQA` CMake target (also provided in platform CI artifact). Default 64 MiB smoke runs through CTest. Examples, using the executable appropriate to your OS:

```sh
./OmnisourceLargeBankQA --gb 1 --dense --directory /Volumes/MySSD --seconds 4 --strict
./OmnisourceLargeBankQA --gb 5 --dense --directory /Volumes/MySSD --seconds 4 --strict
./OmnisourceLargeBankQA --gb 10 --dense --directory /Volumes/MySSD --seconds 4 --strict
./OmnisourceLargeBankQA --gb 20 --dense --directory /Volumes/MySSD --seconds 4 --strict
```

On Windows use the .exe and a drive directory, e.g. `D:\\QA`. Dense mode checks free capacity and deletes only its own uniquely named fixture. Default large mode creates sparse files; on Windows the sparse attribute is required explicitly. The manual GitHub workflow can exercise one size on both platforms; hosted storage is not the user's SSD. The four-second max is limited by the synthetic signal region, not a production playback limit.

Physical internal/external SSD performance, real-library endurance, low buffer sizes and a full eight-part physical DAW qualification remain open. No automatic release or notarization. Existing platform pipeline stays in place.
