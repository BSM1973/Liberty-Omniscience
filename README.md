# Liberty Omniscience — v0.8.4.2 COSMOS ARPEGGIATOR FINAL PERFECTION — interface development

Four layers, 20 oscillators, 32 voices, 370 factory presets, 100 native effects in 40 slots and 300 FX profiles. AU/VST3 Apple Silicon and VST3 Windows x64.

- [Manuel français](docs/MANUEL-FR.md)
- [English manual](docs/MANUAL-EN.md)
- [Pre-commercial QC](docs/QC-v0.7.9.md)
- [Roadmap](docs/ROADMAP.md)

Native packaging is performed by the established Liberty Release Center in BSM1973/Liberty-ECHO-86. Manual listening and host validation remain required before commercial delivery.

## UI reset
Original Studio front end, permanent preset browser, Main and layer A–D views, four visible FX modules with access to all 40 slots. Existing expert editors retained. ARP, multitimbral multi/parts, licensed multisample library and bespoke effect panels remain unfinished; no fake controls. Pre-commercial v0.7.9 documentation is retained as historical reference, not a release claim for v0.8.0.

Browser favorites are saved per project; audition requires an active host audio callback. Artwork sidecars: Piano.wav + Piano.png (or .jpg/.jpeg) display the supplied image in the source editor. Factory category art is original vector artwork, not a recording of an acoustic instrument. Multisample engine is not yet implemented.

Integrated WAVE / UNISON / FM / RING MOD / GRAINS parameter banks, selected LFO waveform, editable normalized ADSR and dual filter response. Module selection is separate from the oscillator synthesis mode.

Studio rack: seven visual families, model-specific labels for 100 effects, live sample peak/GR meters, context quality/tempo/freeze and existing expert editor. Automated screenshots for every effect at 1024/1200 widths.

100 authored panel finishes; native cached textures, model identity, BASE/PLUS controls, calibrated profiles and per-visible-spectral-slot telemetry. Nominal delay/RT60 readouts are not measurements. No new FX.

FX model-specific knob finishes, correlation and LFO phase readouts, draggable numbered slots and cross-bank arrow navigation with state verification.

32-step internal arp, 100 factory patterns, MIDI file import/export (monophonic C4-relative), host BPM and chord-triggered timing. Defaults off. No commercial release.

Optional PPQ clock, generated-note capture, MIDI drag/export and up to four pitches per step (shared velocity/gate).

Probability, ratchet, groove templates, independent chord expression and factory pattern audition. Actual host and musical listening qualification pending.

MULTI foundation: eight parts, independent MIDI channels and mixer, additional stereo buses, lazy dry factory synth engines for parts 2–8. Full per-part FX, ARP and deep editing pending.

MULTI v0.8.5.1: layer controls per part, separate factory arpeggiators with PPQ, full project configuration export/import (*.multi). Secondary FX and complete synthesis editing still pending.

MULTI v0.8.5.2: lazy eight-slot serial racks for parts 2–8; cross-part latency alignment and state persistence.
