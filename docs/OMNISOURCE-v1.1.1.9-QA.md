# OMNISOURCE v1.1.1.9 — Native multisample playback

## Scope
- Main instrument: 4 layers x 5 independent oscillator slots. Import menu **Charger OMNISOURCE…** selects Sample mode and enables the layer. The UI shows the bank name/zone count or an unavailable-bank message. The nearby Remove command detaches the selected source. Loading WAV/AIFF in that slot detaches OMNISOURCE.
- Existing MIDI note/velocity mapping, root transposition, stereo interpolation, layer envelopes, oscillator level, transpose, pitch bend, routing and effects are integrated with the native 32-voice synth. The independent 64-slot pool is not the host engine's voice limit.
- Validated sealed banks are decoded on the control side. Immutable bank pointers publish atomically; fixed MIDI lookup avoids linear region scans during note start. Audio callback never opens or decodes files or frees banks. Retained PCM/index accounting is bounded by 128 MiB per processor, with a 64 MiB decoded PCM per-bank limit and 4096 region limit. Reclaim occurs only after host callbacks stop and voices reset.
- Host state persists the absolute path and verified CRC32. A missing, corrupt or changed source retains its reference but is silent in Sample mode. An explicit reimport accepts the replacement. CRC32 detects accidental mismatch, not malicious tampering. Old reference-only states without CRC remain readable.
- Factory program changes clear OMNISOURCE assignments; non-Sample oscillator modes do not play those banks. Existing oscillator mode indices are unchanged.

## Gates
- OmnisourceFormatQA: container/WAV/integrity, independent pool and memory regression.
- OmnisourceEngineQA: native engine stereo, MIDI mapping, 32 simultaneous voices, transpose, missing bank, release and rates from 44.1 to 192 kHz.
- CosmosPresetQA: actual JUCE processBlock, sample-accurate MIDI onset, independent third oscillator, mono/stereo velocity layers, project audio round-trip, changed/missing-bank rejection, cache reuse and quiescent reclamation, alongside all existing factory/audio tests.

## Remaining
- Host CI and physical AU/VST3/Standalone testing required. No claim of physical DAW validation.
- This step covers the main instrument (Multi part 1). Additional Multi parts, advanced SFZ opcodes/loops, streaming, and seamless hot replacement/crossfade of held notes are not qualified.
- Unison, drift, ring, sync and oscillator drive are not implemented for the multisample source itself; the layer filter/FX remain active.
