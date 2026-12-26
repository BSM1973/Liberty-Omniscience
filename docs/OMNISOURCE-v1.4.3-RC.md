# v1.4.3 RC1 — OMNISOURCE INTELLIGENT LOUDNESS & PERFORMANCE ENGINE

Base: v1.4.2 RC3, 51804225237. Existing factory audition balance, UTF-8 fixes,
DSP, CC1/CC11, SFZ, recall, memory and protection remain intact.

Optional per-oscillator action in SOURCES / Expression acoustique and MULTI:
Équilibrer la banque. It measures up to 32 evenly spaced attack regions in mapping
order, with authored region gain. The median RMS targets -24 dBFS, observed peak
targets -6 dBFS, trim rounded down to tenths and capped at ±18 dB. The UI shows
measured range, median, observed peak and coverage; insufficient data yields no
recommendation. One shared persisted trim, not separate gain per instrument,
sample, velocity or articulation. No automatic change on load, no bank rewrite.
The selected trim holds across the existing sampler MIDI/MULTI route; this does
not change factory preview gain or claim identical final output across all routes.
It is not integrated LUFS or a true-peak/polyphonic output measurement.

Performance: a pinned attack-page lookup occurs once per measured region, not
once per frame. Bounded control-side scan (4096 zones maximum; at most 32 x
4096 frames), fixed scratch array, no new callback work or resident bank memory,
no disk I/O. Existing streaming scheduler and thresholds unchanged: prior RC3
strict timing failures in Windows runners include scheduler-only delays.
No proven physical SSD/dropout improvement. Private Cello/Horn not retested.

QA: OmnisourceIntelligentLoudness (median/outlier, authored gain, cap, silence,
articulation filter, bounded coverage, resident/streamed parity), native processor
menu application main/MULTI, all existing tests and reports preserved. Native
CI and physical musician approval remain separate.
