# OMNISOURCE v1.1.7.2 — Real-time scheduling & physical zero-dropout qualification

## What changed

- New separate JUCE 8.0.6 console executable, OmnisourcePhysicalDeviceQA. The --physical mode enumerates native output devices and opens the selected device directly. The driver invokes the native rendering callback; the paced software clock is not used in physical mode. No microphone or plug-in/DAW is opened.
- All eight independent native synth parts / 32 voices render through the same engine as the paced benchmark; the monitored stereo mix is attenuated to 2% of its native amplitude. No DSP or playback quality is reduced. The output device actually receives audio.
- The callback never logs, allocates a test buffer, waits on a software clock, or performs explicit disk I/O. Engines, patches and scratch buffers are prepared before the device starts. Callback statistics are consumed only after device stop.
- The exact requested sample rate and block size must be accepted at both start and finish. Invalid format, device restarts/stops, timeout, non-finite/silent parts, shortened observation span, wrong callback count, missing streamed reads and integrity failure are structural failures.
- Strict qualification additionally requires a known native XRUN counter before and after the observation with no increment/reset, zero callback execution overruns, zero suspicious monotonic callback gaps or host timestamp gaps (>1.5 nominal periods), no timestamp reversal, and zero cache misses or urgent-request drops. A driver that does not report XRUNs (-1) is **not qualified**. Interval screening is conservative: a reported gap is not by itself proof of an audible XRUN. All unsupported configurations are reported, not silently substituted. Physical mode is always strict, even without the --strict flag.
- New 128 dispersed cold application-cache probes check exact PCM values throughout all eight dense WAV resources, not just the short loop region. This is automatic in physical mode and optional via --storage-sweep in the console test. Probe misses are intentional and isolated from real-time counters. OS caching is not bypassed; this is not a raw uncached SSD bandwidth benchmark.
- The test-only accounting regression exercises unsupported/reset/increasing XRUN counters, wrong format, gaps, count mismatch, shortened duration and playback faults. Platform CI builds the physical executable and performs a non-device smoke test. Hosted CI must not open a sound device or be called a physical qualification.

## Local verification

Linux native console, synthetic dense 1 GB, same 8 parts / 32 voices, one second per case. The first 36-case measurement (before the optional spread sweep reporting fields) used the same DSP as v1.1.7.1: 36/36 finite structural, 0 cache misses, 0 urgent drops, 511 skipped callbacks, 411 execution overruns, 627 deadline misses, 12/36 strict. Scheduling is variable; this is NOT a claimed DSP speedup. The strict gate remains red.

A separate dense 1 GB spread-sweep test checked all 128 dispersed probes, worst observed app-cache reload 2,351.894 us (includes polling delay); the following 48 kHz / 256-frame one-second paced native playback passed all strict counters. These measurements do not identify the user's storage or interface.

## Physical test on macOS ARM64

Download the platform run's "Omnisource-LargeBank-QA-macOS ARM64" artifact. Extract it, open Terminal in its directory, adjust the output device volume, and close other audio applications. The QA process may temporarily change the selected hardware sample rate or buffer; some drivers retain their most recent settings, so restore your preferred setup afterward.

```sh
chmod +x ./OmnisourcePhysicalDeviceQA
./OmnisourcePhysicalDeviceQA --list-devices
./OmnisourcePhysicalDeviceQA --physical --gb 1 --dense --directory "$HOME" --rate 48000 --block 64 --seconds 15 > physical-48k64.csv
./OmnisourcePhysicalDeviceQA --physical --gb 1 --dense --directory "$HOME" --matrix --seconds 4 > physical-internal.csv
```

Use the exact driver type and output device name from --list-devices with --device-type "..." and --device-name "...". Without these options the first available backend's default output is selected; the CSV records the selection. To test an external SSD, substitute its actual existing mount directory for "$HOME", then repeat for 5/10/20 GB as free capacity permits. Use --seconds 60 for endurance. Full matrix at 4 seconds per rate and buffer takes at least 144 seconds plus device negotiation, file creation and integrity verification.

Windows x64: use OmnisourcePhysicalDeviceQA.exe with the same arguments and an existing local directory, e.g. D:\QA. The tool does not install ASIO drivers or add support for rates/buffers the device cannot negotiate. If a hardware configuration is unsupported, the result is incomplete, not a pass. If a driver exposes no native XRUN counter, use a driver with that telemetry or independent hardware/host instrumentation; do not mark unsupported as green.

Exit codes: 0 = all requested physical cases strictly passed; 9 = structural/format/incomplete matrix; 10 = structurally valid but strict failure; 1–8 = argument/fixture/integrity errors. The full CSV is printed regardless of strict timing failure (unless fixture creation/validation fails before playback).

Only the QA-owned temporary fixture is removed. Repeated reads may be OS-cache hits. The native direct-device test is not a plug-in in Logic/Bitwig; separate actual DAW validation with real user instrument libraries and internal/external SSDs remains required. No installer release or notarization is initiated.
