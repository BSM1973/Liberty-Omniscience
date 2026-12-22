# v1.2.2 RC1 — Professional SFZ compatibility recovery
Reference: user-supplied Cello_Solo_1.sfz, SHA256
0c726030a9ca2e63dfae667c1337343046e96eca92adce2cfc86ec09ea69ed3e.
Local parser accepted 1080 regions and 540 distinct WAV references. The original
mapping/audio is not committed; the CI topology fixture uses synthetic PCM.
Extensions: labels, per-region dB, tuning, pan, bend range, interpolated velocity
curve, sample ADSR and shaped attack. Legacy synthesizer ADSR and gain remain
in the signal path; exact SFZ-player equivalence of attack shape is not claimed.
24 simultaneous attack and release layers per note for extended mappings,
with explicit rejection above that bound. Existing legacy mappings retain
their single-region selection and contextual performance semantics.
Imports write the sealed v1 container in bounded chunks (64 KiB), validate
WAV layout and preserve source offsets. Maximum container 64 GiB; the existing
128 MiB decoded bank cache and mandatory preload budget still apply. Import
remains synchronous; physical SSD performance and original PCM are not qualified.
Use a sibling matching basename PNG/JPEG or basename-artwork PNG/JPEG to display
the actual instrument photo. No artwork is fabricated or bundled.
Unrecognized opcodes report the name and line; absent WAVs report the sample.
All factory presets and FX algorithms/settings remain unchanged. Gain staging
and sound design are future stages. No commercial release is authorized.
