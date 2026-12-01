# OldSchoolBox — Status & Roadmap

Current baseline: **v0.8.4+ MKII** (cross-platform VST3 / AU / Standalone: macOS Universal, Windows x64/ARM64 static CRT, Linux x86_64/arm64).

## Completed Milestones

- **303 Acid Engine (4x Oversampled ZDF Diode Ladder):** windowed-sinc FIR decimator, asymmetric square shaper, sub-bass resonance compensation, capacitor accumulation, fixed component-tolerance seed for bit-identical renders (`acid303_probe`, `aa_probe`).
- **Calibrated Analog Drum Voices:** 2x oversampled Kick & Perc1 drive, Snare time-based snap + retrigger de-click, Nyquist-safe Hats partials, velocity-to-timbre mapping across all voices (`kick_probe`, `hats_probe`).
- **Dual Sampler A/B & Performance FX:** 8 procedural Tekno DNA banks + lock-free custom WAV/AIFF loader, Euclidean auto-gate, SpiralFx (Jet Flanger + 3/16 gated dub delay + drive), Chaosillator X-Y pad with exclusive routing, 3-band LR4 DJ Isolator, bipolar WASH, momentary KILL SUB.
- **Master Chain:** 2x oversampled Mackie 1202 Drive, GlueCompressor with 65 Hz sidechain HPF, LR4 M/S Mono-Maker (< 120 Hz), `-0.3 dBTP` peak-following True-Peak Limiter (`master_output_probe`).
- **RT-Safety, Timing & Persistence:** 1-sample-accurate sub-block splitting (`live_timing_probe`), 5 ms click-free toggles (`toggle_click_probe`), ~2.4% RT CPU @ 44.1 kHz / 512 samples (`perf_bench`), full DAW/preset state round-trip (`state_probe`), MIDI Ch16 performance control, 1:1 Master WAV + 10-stem export, global `UserPrefs` (Theme/VIZ/Zoom), inline `.osb` preset browser, Standalone Tap Tempo, and `auval` validation in CI.

## Optional Future Directions

- **Ear-guided A/B tuning** against local 303/808/909 reference WAVs (`ref303_probe` with optional `references/`).
- **Extended MIDI CC feedback** (bi-directional LED sync for hardware controllers like LaunchControl XL / MidiMix).
- **CLAP / LV2** format evaluation once JUCE 8 native support stabilizes.
