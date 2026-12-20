# OMNISOURCE v1.1.4 — Advanced Articulation & Performance Engine

Component milestone, existing verified container format and commercial version unchanged.

## Supported mapping subset

- `sw_lokey`, `sw_hikey`, `sw_last`, `sw_default`: one consistent inclusive reserved switch range per bank. Switches are latched per active oscillator slot and MIDI channel. A key reserved by any active OMNISOURCE slot is consumed for that synth part; it is not musical input and never enters its arpeggiator. The same note on a different multitimbral part is independent. A switch may select any authored articulation (e.g. staccato, pizzicato, sustain).
- `seq_length` / `seq_position`: lengths 1–32, deterministic cyclic selection per oscillator, channel and MIDI key. New musical note-ons advance the counter, whether or not a region matches. A changed switch resets the channel's sequences; repeated same switch does not. Bank replacement, engine reset or immediate all-sound-off reinitializes the affected state.
- `trigger=first|legato`: first considers no other physically held key on the channel; legato requires another physically held key. Pedal-held notes alone do not count. In arpeggiated mode the context follows generated musical notes. This selects authored samples, not synthesized note-to-note transition audio or monophonic portamento. Staccato is authored via a switch/region rather than predicted from future note duration.
- `pitch_random` (0–1200 cents) and `amp_random` (0–12 dB): symmetric deterministic note-on variation, stable for the voice lifetime, no global RNG or timing jitter. Bounds are an explicit OMNISOURCE subset, not a promise of complete SFZ compatibility.
- Conditional selection priority: explicit switch, then first/legato, then sequence; ties retain source order. Attack/release select separately with the same latched note-on switch, sequence, velocity, legato and seed. Generic regions act as fallbacks. Switches do not change notes already sounding. Release remains governed by the native ADSR from v1.1.3.
- Immutable bounded per-key region index (max 4096 regions; no per-sample mapping scan). Loader verifies and prepares lookup before exposing a bank. Candidate memory is included in cache accounting. Runtime state is preallocated off the audio callback and not serialized; the verified bank's switch default applies after prepare/reset. Changes of bank while a note is held use existing bounded crossfade and the new bank's default mapping; new events use the live channel context.
- Existing legacy mappings, loops and release samples continue working. The standalone low-level pool remains a simple baseline, not the production performance event path.

## Qualification

OmnisourceFormatQA: sealed-container parsing, sequence wrap, contextual selection, invalid switch ranges and values, deterministic random bounds.
OmnisourceEngineQA: native event dispatch, channel/slot isolation, sequence cycling, silent reserved keys, switch change during held note, latched release, first/legato and pedal, panic/reset, legacy regressions.
CosmosPresetQA: actual processor with eight stereo output buses, switch and round robin isolation, preset/CRC and missing-bank regressions. Requires JUCE and platform CI.
Physical host playing tests and real instrument library listening remain to be done separately.
