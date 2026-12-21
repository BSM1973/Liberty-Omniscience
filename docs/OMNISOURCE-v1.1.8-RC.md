# OMNISOURCE v1.1.8 — Engine final lock & Release Candidate 1

## Entry gate

- v1.1.7.3 baseline commit adc1e25985b6417199d4b9fc08bcd2d76fbac8cd.
- GitHub Actions run 50763496478: verified successful macOS ARM64 and Windows x64 jobs.
- Didier confirmed physical tests OK, explicitly reconfirming external SSDs, Logic Pro and Bitwig in conversation on 21 December 2026. This is user-attested hardware/host evidence, not a raw measured timing report. CSVs, exact combinations, device XRUN counts and separate Windows physical qualification were not provided. Automated strict physical 36/36 is not asserted.

## Frozen candidate

The entire 33-file Source tree is identical to the validated v1.1.7.3 baseline. Every source Git blob is listed in OMNISOURCE-v1.1.8-lock.json and checked before builds. Changes are limited to release metadata, QA tooling and packaging. Any future source change requires an explicit reviewed lock revision and new qualification. JUCE remains pinned to 8.0.6; product name, bundle ID, manufacturer and plugin codes are preserved. CMake/JUCE plugin version is 1.1.8; candidate label RC1 distinguishes development artifacts from commercial distribution.

Existing native, streaming, articulation, loop, corruption, memory, preset, processor, timing, physical accounting, dense-sweep and DAW fixture regression gates remain in place. Hosted timing is reported separately from the strict physical gate. The source-lock and package-validator self-tests are added to the existing platform pipeline.

## Candidate delivery

Platform CI produces independently validated development ZIPs with JSON manifests:
- Omniscience-v1.1.8-RC1-macOS-ARM64.zip: AU, VST3, Standalone. lipo checks ARM64; archive validation checks all three bundles and actual Info.plist version.
- Omniscience-v1.1.8-RC1-Windows-x64.zip: VST3, Standalone. Archive validation checks both PE x64 images.
- Each manifest records the candidate, commit, run, platform, formats, canonical source-lock SHA-256, archive SHA-256 and length. ZIP integrity is checked before packaging artifacts are uploaded.

These are development archives, not signed/notarized installers or a public release. The v1.1.8 builds and archive validation must complete on both platforms before RC1 is considered CI-qualified. Commercial packaging and notarization via LIBERTY RELEASE CENTER are a separate step, after master approval. No new branches, automated release or publication.
