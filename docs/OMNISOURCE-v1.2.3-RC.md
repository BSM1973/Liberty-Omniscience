# v1.2.3 — Professional Preset Gain Staging

Baseline: v1.2.2 run 51024762097, both native builds and final approval green.
The source measurements are 370 wet processor renders at 48 kHz, MIDI 60, velocity .75, master .61, one second. Both archives were downloaded and SHA-256 verified:
- Windows artifact 17534660842: 51a40230c84f64cb331366c9d4e3d6b71f7b3cbe849a9f60526a1cc4831fae39
- Mac artifact 17533103192: f9f5d612018faf77135b73e32e8d4363d74712ccdeb6fc9d475b31cb575b9e55

The CSV retains both measured RMS/peak inputs, preset order and computed trim. For each, use the larger platform RMS and peak; estimate master .70 via 20 log10(.70/.61); target -26 dBFS RMS (-29 for soft, pads, texture, cinematic, except filter bank), -16 dBFS single-note peak; clamp to 0..30 dB and round downward to 0.1 dB. The result ranges +0.5 to +30 dB, median +17.5 dB. 25 presets hit the cap and may still be quiet. The measured target is an engineering target, not a perceptual LUFS normalization or proof of arbitrary-note headroom.

A saved host parameter Gain preset (dB) is applied after FX and before the existing tanh guard, smoothed over 20 ms. Master automation retains its old range and meaning. The independent MULTI mix and imported user sources bypass factory compensation. Schema 36 and earlier recall with unity trim. No factory FX, synthesis engine, SFZ or streaming sources changed. Existing dry-reference testing explicitly bypasses the new trim. Native QA reports before/after actual default-master measures, four-note spot checks, preset state recall, unchanged historical dry reference, and v1.2.2 regression gates. Chord peaks are reported; the existing soft saturation is not a guarantee of no saturation. No physical listening test, Cello WAV validation, final installer notarization or distribution is claimed.
