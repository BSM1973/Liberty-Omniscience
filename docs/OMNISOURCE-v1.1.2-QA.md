# OMNISOURCE v1.1.2 — Multitimbral & advanced playback engine

## Routing and recall
- Eight independent parts (main instrument plus seven secondary voices), each with four layers and five oscillator positions: 160 assignable slots. Existing per-part MIDI channel, output bus, level, pan, mute and solo route the native stereo signal.
- On the MULTI oscillator page, IMPORT AUDIO offers WAV/AIFF/OMNISOURCE and removal of the selected bank; OMNISOURCE selects Sample mode and enables the layer. The active source name or missing-bank status is displayed.
- Secondary assignments are owned by the pinned MultiVoice, including their path, verified CRC and atomic immutable bank pointer; replacing a preset does not borrow the incoming part's source on the outgoing render path.
- Secondary OSC nodes serialize the optional path and CRC in the existing project/MULTI state format. Legacy states without these fields retain existing behavior. Missing or changed banks stay silent rather than falling back to WAV. A fresh explicit import accepts a replacement.
- Shared per-processor cache preserves the v1.1.1.9 128 MiB accounted budget and 64 MiB decoded per-bank cap. Control lock order is multi then acoustic; render does not acquire these locks. Reclaim is at a quiescent host lifecycle boundary; no callback deletes source storage.

## Advanced playback
- A 5 ms, fixed-memory crossfade between two non-null acoustic assignments continues the outgoing sample during a held note. Rapid replacement cancels the previous fade and starts from its last rendered sample, bounding history. Replacement with the unavailable-bank sentinel fades to silence. Reset/new notes discard transition state.
- The oscillator Drive control now applies normalized soft saturation to acoustic PCM. Existing analog/WAV and factory parameters remain unchanged.
- The transition does not yet crossfade removal to a non-OMNISOURCE oscillator mode, nor guarantee musical continuity when replacing entire presets.

## Regression gates
- OmnisourceFormatQA (existing format/voice suite).
- OmnisourceEngineQA: native rendering, velocity layers, MIDI gaps, stereo, transpose, 32-voice pool, 44.1/48/96/192 kHz, held-note bank transition, interrupted transition, missing-state fade, and drive.
- CosmosPresetQA now exercises all eight channels and stereo buses with independently placed sources, two cached banks, exact state recall, missing-bank isolation, factory preset reset isolation and quiescent cache reclamation.
- Physical DAW/standalone testing is still required. Streaming, SFZ loop/release trigger and unison remain future work. The native synth remains 32 voices per part, not a measured guarantee of 256 concurrently playable voices at every configuration.
