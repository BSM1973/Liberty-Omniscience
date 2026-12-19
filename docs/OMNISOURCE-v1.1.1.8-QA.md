# OMNISOURCE v1.1.1.8 — Multisample final validation gate

Scope: standalone sealed container, loader, SFZ key/velocity mapping, voice pool, and JUCE reference-state round trip. The processor's OMNISOURCE command currently verifies a file and recalls its path; it explicitly does not play the bank in an oscillator. Do not equate green CI with audio-host or commercial qualification.

## Automated gate

- Existing container, checksum, WAV and voice regression retained.
- Consecutive SFZ regions preserve global defaults and group overrides.
- Two distinct sample resources, mono/stereo, key and velocity boundaries, exact decoded sample budget and rejection below budget.
- 64 simultaneous voices, channel-isolated release, release-first stealing, invalid MIDI rejection, reset/unbind, 44.1/48/88.2/96/176.4/192/384 kHz.
- Double accumulation and finite float range guard for extreme finite IEEE-float PCM; no nominal full-scale clipping introduced.
- JUCE QA serializes/restores all 20 oscillator-slot path references (including UTF-8), then verifies stale references clear. This does not resolve or render the bank.

## Remaining blocking qualification

Real oscillator-bank binding and playback, safe realtime ownership/publication, missing/changed bank recovery, audible preset/project recall, and physical AU/VST3/Standalone validation on macOS and VST3/Standalone on Windows. Do not mark the multisample chain fully validated until these are implemented and tested. No notarization at this stage.
