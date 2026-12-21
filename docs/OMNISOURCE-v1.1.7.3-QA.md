# OMNISOURCE v1.1.7.3 — Physical SSD & DAW final validation

Status: test kit implemented; actual customer hardware/DAW qualification remains OPEN. This milestone does not change the production DSP or the strict physical gate.

## Automated checks

The v1.1.7.2 platform CI run 50756664216 passed macOS ARM64 and Windows x64. It uploaded the actual physical-device QA executables and development plugin artefacts. A hosted build is not a physical test.

New --export-daw mode generates a dense, sealed synthetic bank and a standard MIDI file in a uniquely created QA directory on the selected volume. It verifies all 32 distinct mapped notes, eight resources, exact cold tail PCM and normal root playback before retaining the bank. --verify-daw-kit exercises the same generation and validation using a small dense fixture and removes its own files. No user bank is overwritten.

Local Linux verification: dense export 1,000,004,217 bytes (32 mapped notes); independent MIDI parse confirmed format 1, 480 PPQ, 120 BPM, eight channels, four notes/channel, 128 note-ons and 128 note-offs, four 14.5-second phrases separated by 0.5-second gaps, 60 seconds total. The bank size may vary slightly with metadata. These are fixture generation checks, not DAW test results.

The new verify_omnisource_physical.py checks reported CSV consistency (including every rate/buffer pair, 1 GB minimum, actual device/format, 128 dispersed probes, native XRUN counter, callback counts and timing, streaming counters). --self-test uses synthetic rows only; it is not evidence of physical success. --single checks a subset of rows but cannot validate the full matrix. CSV verification cannot authenticate the origin of a report.

## 1. Native physical qualification

Retrieve OmnisourcePhysicalDeviceQA from the platform's Omnisource-LargeBank-QA artifact. Follow the v1.1.7.2 protocol for naming the exact device and selecting the drive. Close DAWs before running native device tests; verify output volume and restore the preferred hardware rate afterward.

```sh
chmod +x ./OmnisourcePhysicalDeviceQA ./OmnisourceLargeBankQA
./OmnisourcePhysicalDeviceQA --list-devices
./OmnisourcePhysicalDeviceQA --physical --gb 1 --dense --directory "$HOME" --matrix --seconds 4 > physical-internal.csv
./OmnisourcePhysicalDeviceQA --physical --gb 1 --dense --directory "$HOME" --rate 48000 --block 64 --seconds 60 > physical-endurance.csv
python3 verify_omnisource_physical.py physical-internal.csv
python3 verify_omnisource_physical.py --single physical-endurance.csv
```

Append --device-type "..." --device-name "..." to the physical commands using the listed names. Repeat the matrix and endurance on an existing external SSD directory, then 5/10/20 GB as capacity permits. Use the .exe on Windows. The native driver must supply XRUN telemetry; a negative counter is unsupported, not a pass. OS file-cache hits may occur even when the file is stored on the selected physical SSD. No destructive disk-cache flushing is performed.

## 2. DAW fixture

Run the new v1.1.7.3 console executable after its platform build is available:

```sh
./OmnisourceLargeBankQA --export-daw --gb 1 --dense --directory "$HOME"
```

The unique printed directory contains Omnisource-DAW-QA.omnisource and Omnisource-8parts-32voices.mid. Generate a second copy on the external volume; do not move the first bank while projects reference it. The generated signal is synthetic, intended for QA, not commercial sound design. Keep headphone/monitor volume low.

In Logic Pro (AU) or Bitwig (VST3), load one Omniscience instance in multi mode. Load eight parts, route MIDI channels 1–8 respectively and select the same generated bank in oscillator 1 of each part. Disable other oscillators, layers, arpeggiators and nonessential processing; set a low output gain. Import the MIDI file at 120 BPM, preserving individual MIDI channels, and ensure the eight tracks reach the same multi instance without rechanneling all notes to channel 1. Use the host's supported multitimbral routing. The fixture uses MIDI note numbers 48–79, four distinct keys per channel. If routing is not supported in a host configuration, record it as unqualified rather than substituting eight instances without labeling the difference.

For each host/format, use 48 kHz at 64 then 128 samples (and 32 if genuinely available); test the other matrix combinations supported by the hardware. Play all 60 seconds in real time, not offline bounce. Record the negotiated format, host audio-overload/XRUN telemetry if available, audible glitches, CPU and peak levels, and whether all eight parts sounded independently. Save and reopen the project, repeat playback and verify that the exact bank recalls for all parts. Close the project before temporarily renaming a QA bank; reopen to verify a missing-bank error and silence rather than substituted sound, then restore its original path and reopen. Never rename a real commercial library for this check.

Repeat with an actual instrument bank and internal/external SSDs; synthetic bank success alone is insufficient. Windows: VST3 with a supported host. Standalone: test separately.

## 3. Evidence and release gate

Record date, OS/architecture, machine/CPU, interface and driver, host/version/format, volume type and actual bank size, actual rate/buffer, file/patch reference, real-time duration, measured XRUN/overload counts (or unsupported), audible dropout count, 8-part routing, recall/missing-bank result. Attach native CSVs, DAW screenshots or diagnostic logs, and a listening report. Unsupported configurations or uninstrumented hosts remain unqualified. A screenshot is not an XRUN measurement.

Final physical gate remains open until the required Mac ARM64 and Windows x64 hardware/host tests are supplied and verified. Do not equate synthetic testing, hosted CI, or a CSV consistency check with actual physical evidence. No release or notarization is initiated.
