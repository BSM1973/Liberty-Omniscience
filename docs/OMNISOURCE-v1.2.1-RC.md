# v1.2.1 RC1 — factory FX and acoustic import recovery
The v1.2.0 commercial release is preserved. Factory preset selection previously
reset FX without assigning them. This candidate assigns two or three family-specific
master FX (colour, delay where appropriate, ambience), with variant settings. Saved
user project FX are not migrated or overwritten. All 370 presets must have active
FX, state recall and finite sound; five families additionally require measurable
wet/dry output differences. Listening and professional sound design are still needed.

Studio SFZ / AUDIO and the advanced/multi file selectors accept native OMNISOURCE
and a supported SFZ subset with PCM/float WAV. Imported SFZ is converted into a new
persistent, CRC-sealed OMNISOURCE bank under user application data. No originals are
modified. Current importer is synchronous on the UI/control thread and capped at
256 MiB of sample data; native OMNISOURCE keeps its existing streaming capacity.
Unsupported headers/opcodes and absent files fail visibly rather than silently
misrendering. Same-basename PNG/JPG/JPEG alongside SFZ is embedded as PNG; existing
embedded PNG in native banks is displayed in Studio Sample mode. No photographs are
invented for missing images; the existing procedural illustration is a fallback.
No acoustic factory recordings are included by this change. Real recordings and
photo assets must be licensed or supplied. Large SFZ imports, broader SFZ dialects,
and manual artwork assignment remain follow-up items.

Development archives only, not a commercial installer or a physical approval.

RC1 CI correction: new factory FX exposed residual disabled rack types on
secondary MULTI voices. Both secondary preset and factory setup paths now
initialize empty independent racks, as before factory FX were introduced.
Primary preset FX and explicit secondary rack editing/recall are unchanged.
The MULTI qualification now also asserts that all secondary slots start empty.

Second RC1 CI correction: both platforms passed the 370 preset, processor and
editor checks, then failed the historical v0.5.5 PCM16 comparison (0/270),
because the historical audio was dry and the new factory presets contain FX.
QA now exports separate dry renders of the first 270 presets with rack
parameters reset for the historical comparison, retaining the original wet
renders and all FX/state checks. The immutable reference artifact, same-OS
comparison, 270-preset coverage and maximum four-PCM-count limit are unchanged.
No production source is modified by this correction.
