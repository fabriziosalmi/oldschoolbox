# OldSchoolBox — Status & Roadmap

Current baseline: **v0.9.2 MKII** (cross-platform VST3 / AU / Standalone: macOS Universal, Windows x64/ARM64 static CRT, Linux x86_64/arm64).

## Completed Milestones

- **303 Acid Engine (4x Oversampled ZDF Diode Ladder):** windowed-sinc FIR decimator, asymmetric square shaper, sub-bass resonance compensation, capacitor accumulation, Devil Fish Filter-FM, fixed component-tolerance seed for bit-identical renders (`acid303_probe`, `aa_probe`).
- **Calibrated Analog Drum Voices:** 2x oversampled Split-Band Kick + Rumble, Perc1 drive, Snare time-based snap + retrigger de-click, 808 XOR Nyquist-safe Hats partials, velocity-to-timbre mapping across all voices (`kick_probe`, `hats_probe`).
- **8x2 Per-Channel Insert FX & Dual 4x16 Pad-Sequenced Sampler A/B:** toggleable click-free per-channel insert FX, 8 procedural Tekno DNA banks + lock-free custom WAV/AIFF loader, 4x16 pad sequencer, Euclidean auto-gate, Hermite SpiralFx, Chaosillator X-Y pad with exclusive routing, 3-band LR4 DJ Isolator, bipolar WASH, momentary KILL SUB.
- **Master Chain:** ADAA 2x oversampled Mackie 1202 Drive, Dattorro modulated plate reverb, GlueCompressor with 90 Hz 2-pole sidechain HPF, LR4 M/S Mono-Maker (< 120 Hz), C1-continuous dual-release `-0.3 dBTP` True-Peak Limiter (`master_output_probe`).
- **Theme System & Visuals:** 18 built-in hardware skins + custom `.osbtheme` JSON import/export, 3 independent knob styles, 5 Visual FX modes with photosensitivity safety gate, 3U HUD header `PAT LEN`.
- **RT-Safety, Timing, Live MIDI & Persistence:** 1-sample-accurate sub-block splitting (`live_timing_probe`), half-open PPQ boundary tracking for `1/4` / `1/2B` / `1B` quantization, 5 ms click-free toggles (`toggle_click_probe`), ~2.8% RT CPU @ 44.1 kHz / 512 samples with 0 `new`/0 `malloc` in `processBlock` (`perf_bench`), full DAW/preset state round-trip (`state_probe`), Standalone MIDI Input selector + activity LED, 11 MIDI CC presets, MIDI Ch16 performance + Gridlock CC 110..112 control, 1:1 Master WAV + 10-stem export, global `UserPrefs`, and `auval` validation in CI.

## Next Milestones

- **Bi-directional MIDI CC Feedback:** LED sync toward hardware controllers (LaunchControl XL, MidiMix, APC40) and virtual surfaces (MidiCam).
- **Standalone MIDI Clock In/Out Sync:** tight clock sync with external hardware drum machines and desktop apps.
- **Ear-guided A/B tuning** against local 303/808/909 reference WAVs (`ref303_probe` with optional `references/`).
- **CLAP / LV2** format evaluation once JUCE 8 native support stabilizes.
