# OMNISOURCE v1.1.7 — Realtime Streaming & Physical SSD Qualification

## Native streaming changes

- The 128-page cache is now globally shared, with a second-chance clock and a direct, lock-free atomic page-to-slot directory. The old 16-set partition could evict useful pages while other sets were empty. The audio thread performs a bounded reader pin and validates the slot key again before reading PCM.
- The streaming memory budget accounts for the directory (two bytes per page on the target platforms) as well as CRCs, PCM and index storage. Urgent/speculative queues, page CRC and full container verification remain in place.
- Worker idle backoff ramps more slowly to retain responsiveness; no disk I/O, allocation, blocking wait, or lock is introduced in the audio path.
- Control/QA-only cold-cache reset requires all audio readers to be quiescent and joins the worker before removing entries. Pinned attack/loop pages remain available. No file reopening or integrity bypass occurs.
- The native streaming regression tests resident/stream PCM parity, fractional pitch, stereo, crossfades, release, simultaneous readers, eviction, cold-cache reset and corruption recovery.

## Qualification tool

36 absolute-clock cases: 44.1/48/88.2/96/176.4/192 kHz × 32/64/128/256/512/1024 frames. Each case renders eight independent native synth parts with four active voices each; eight synthetic stereo WAV resources share a bank. The fixture sustains looped playback for up to 60 seconds per case. Dense mode writes the entire file; sparse mode is a capacity/addressing test, not a physical storage test.

The CSV distinguishes callback execution overruns, callback deadline misses, skipped slots, wake jitter, frame-read cache misses, dropped requests, page reads and evictions. Process CPU is a percentage of one core and includes the pacing harness and worker. The strict gate rejects any skipped callback, deadline miss, callback overrun, streaming miss or urgent request drop; the hosted CI gate instead checks structural integrity, finite non-silent output for all eight parts, actual streamed page reads and callback accounting. The hosted timing results are always reported, not represented as hardware certification.

## Local measurement — Linux, synthetic dense 1 GB

One second per case, normal guarded-sleep clock; 1,000,001,831 bytes, 1.809 s fixture write, 1.137 s verified load, 5,723,144 accounted streaming bytes, maximum cold probe byte offset 999,100,699.

| Measure | Observed |
|---|---:|
| Structurally valid / finite cases | 36/36 |
| Rendered callbacks | 38,655 |
| Skipped callbacks | 1,001 |
| Frame-read cache misses | 0 |
| Urgent drops | 0 |
| Callback execution overruns | 3,060 |
| Callback deadline misses | 5,111 |
| Strict pass | 8/36 |

The misses and overruns are different counters; they are not additive. This run does **not** establish unconditional real-time performance. The file's recent write and verified load may warm the OS cache; a new application cache does not flush the operating-system cache. These measurements do not measure raw SSD speed or physical audio-device XRUNs.

## Reproduction on a physical machine

The platform CI artifact contains the console executable and the hosted matrix report. On Mac, use the actual mount path for your SSD; choose a size with sufficient free capacity. For example, from the extracted artifact directory:

```sh
chmod +x ./OmnisourceLargeBankQA
./OmnisourceLargeBankQA --directory /Volumes/MySSD --gb 1 --dense --matrix --seconds 4 --strict > omnisource-realtime-1GB.csv
./OmnisourceLargeBankQA --directory /Volumes/MySSD --gb 5 --dense --rate 48000 --block 64 --seconds 60 --strict > omnisource-endurance-5GB.csv
```

Repeat for 10 and 20 GB if capacity permits. Use an actual existing SSD directory (for the internal disk use an existing local directory, e.g. "$HOME") and substitute the .exe on Windows. The utility checks free capacity and deletes only its uniquely named test fixture. It does not erase the drive or alter existing libraries. Exit 10 means the strict timing/streaming gate failed; nonzero exit otherwise indicates a separate validation or fixture error. All 36 results are emitted even when the strict timing gate fails.

Hosted workflow: manual large-bank qualification, select size, dense, matrix, duration and strict mode. Hosted runners are not the user's physical SSD. The console test does not open an audio device; actual Logic/Bitwig/standalone testing on internal and external SSDs with real instrument banks, audio-interface XRUN observation and full strict qualification remain mandatory before a physical green status. No release or notarization is initiated.
