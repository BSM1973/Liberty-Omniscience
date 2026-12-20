# OMNISOURCE v1.1.3 — Professional Loop & Articulation Engine

Component milestone; existing container revision and commercial plugin version are unchanged.

## Native playback subset

- `offset` and `end`: source-frame indices, end inclusive. Default is the complete decoded sample.
- `loop_mode=no_loop|loop_continuous|loop_sustain`: continuous keeps cycling during the synthesizer ADSR release; sustain exits into the sample tail on effective note release (including delayed release via CC64).
- Loop modes require explicit `loop_start` and `loop_end` (inclusive). These are validated against the region and decoded PCM, including shared WAV resources. Fractional pitch interpolates across the seam.
- Optional `loop_crossfade` is expressed in seconds of source time. An overlap of at most half the loop is allowed; the overlap shortens the repeated section by its duration. If sustain is released inside an overlap, that overlap completes once before natural tail playback; the synthesizer release envelope begins immediately.
- `trigger=attack|release`: deterministic first matching region per key and note-on velocity, separately for attack and release. A release-only bank is silent until effective note release. Release sample is mixed with the attack tail and remains governed by the native amplitude envelope, not an independent unbounded voice. No re-trigger on repeated pedal-up messages or bank replacement during release.
- Parameters inherit through global/group/region. All unsupported opcodes remain explicit errors; no silent approximation of `one_shot`, keyswitches, round-robin, legato or WAV smpl metadata. Arbitrary discontinuities in authored loops require suitable loop points or the optional crossfade.
- Native processor uses the same oscillator on all multitimbral owners, with immutable bank data, separate prepared attack/release lookup tables and bounded PCM state. The cache budget includes both tables. Project/preset recall continues referencing the verified container; no separate loop state is serialized.
- The standalone C++ test pool exits sustain loops on note-off; the native synth is the production release articulation path.

## Regression gates

Existing CTest targets `OmnisourceFormat` and `OmnisourceNativeEngine` exercise the added features:
- Explicit bounds, inheritance, malformed opcodes, verified-container out-of-range loop points, shared PCM, fractional seam and crossfade, continuous and sustain exit, extreme pitch and seven sample rates (stereo).
- Native release-only bank, CC64, channel isolation, idempotent release and bank switching, plus prior polyphony, velocity, pitch, bank transitions and numerical output regressions.
- Existing host/preset regression remains in CI. Physical DAW/real-library listening and performance qualification remain separate; synthetic fixtures are not a physical host test.
