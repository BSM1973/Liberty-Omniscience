# v1.2.7 — MULTI & MASTER AUDIO RECOVERY

Baseline v1.2.6 RC1, native run 51287659650, both builds and final approval green.
Didier reproduced the silence with MULTI enabled and the part-1 fader at minimum;
raising it restored audio and disabling MULTI restored normal preset level.
This is a routing/mix issue, not evidence that the audio device or SFZ engine is broken.

- Existing part faders, mutes, solos, routing and state recall are preserved, including intentional zero gain.
- Faders default to unity and double-click returns to unity (0 dB). SORTIE warns if part 1 is silent, offers explicit fader recovery and allows leaving MULTI without destroying the mix.
- MULTI MASTER is now a common post-mix level for all active output buses. The .70 historical reference is unity; part 1 uses that established pre-FX reference in MULTI. Single-mode master path and factory calibration remain unchanged.
- General compensation applies to all MULTI buses, smoothed with a soft ceiling. Acoustic-specific compensation remains single-mode to avoid boosting unrelated parts.
- Permanent main-output L/R peak meter is displayed; this measures processor output, not the physical device.
- New native processor QA exercises main and auxiliary bus, compensation, master zero, silent fader, intentional saved zero, MIDI and browser preview recovery in simple and MULTI modes. Historical tests and tables are unchanged.

No notarization/publication or physical-sound claim. The actual Mac audio-device and musical qualification remains Didier's task. Private WAVs untouched. 

## QA fixture correction

Initial native run 51307738597 failed the new MULTI output recovery aggregate (both native preset renders were 370/370). The headless fixture called `prepareToPlay` directly without setting JUCE's host-side sample rate/block details. In JUCE 8.0.6 `getSampleRate()` starts at zero; browser preview therefore expired in its first 128-frame callback before the attack was rendered. Initialize the fixture with the actual 48 kHz/128 host details before preparing each measurement and restore the prior host details afterwards. Print per-bus energy for all eleven cases. All test thresholds and production audio/UI paths are unchanged. The corrective native run must still verify the complete gate.
