# OldSchoolBox: Status & Roadmap

Current baseline: **v1.0.0 MKII** (cross-platform VST3 / AU / Standalone: macOS Universal, Windows x64/ARM64 static CRT, Linux x86_64/arm64).

## Completed Milestones

- **303 Acid Engine (4x Oversampled ZDF Diode Ladder):** windowed-sinc FIR decimator, asymmetric square shaper, sub-bass resonance compensation, capacitor accumulation, Devil Fish Filter-FM, fixed component-tolerance seed for bit-identical renders (`acid303_probe`, `aa_probe`).
- **Calibrated Analog Drum Voices:** 2x oversampled Split-Band Kick + Rumble, Perc1 drive, Snare time-based snap + retrigger de-click, 808 XOR Nyquist-safe Hats partials, velocity-to-timbre mapping across all voices (`kick_probe`, `hats_probe`).
- **8x2 Per-Channel Insert FX, 10-Channel One-Shot FX & Dual 4x16 Sampler A/B:** pre-fader mono saturation/HPF inserts + post-fader stereo time FX, 10-channel assignable/one-shot FX (`SlotOneShotFx`, 8 algorithms, 64-step Step-Lock/Momentary/Latch), Dual Sampler A/B with `CLN` full-range bypass, `DCK`, Choke Groups, End Trim, 13-tap Blackman-sinc pitch-up antialias, Aux Buses 9-10, Scene `A..D` capture/recall, Hermite SpiralFx, DAW-automatable Chaosillator X-Y pad with split SMPL A/B routing, zero-notch 3-band LR4 DJ Isolator, bipolar WASH, momentary LR4 KILL SUB.
- **Master & Sidechain Pro Chain:** 2x ADAA Mackie 1202 Drive (`PRE`/`PST`), parallel Dattorro plate reverb with 18 ms pre-delay, GlueCompressor with 70 Hz 2-pole SC HPF + NY parallel mix, Sidechain Pro engine (0.3 ms attack, Hold, 4 curves, BPM sync, Ghost Kick, Low-Band Shelf, FX/Sampler/Tom depth), phase-coherent LR4+AP2 M/S Mono-Maker (< 120 Hz), 2x ADAA pre-limiter clipper (`MasterClipper`), latency-preserving `MasterLimiter` bypass with adjustable Ceiling & Input Trim, `BYP | LIM | MONO | DIM | PNC` header controls, and log dB / Limiter GR / `LUFS-S/M/I/dBTP` metering (`master_output_probe`, `p0_quality_probe`).
- **Theme System & Visuals:** 18 built-in hardware skins + custom `.osbtheme` JSON import/export, 3 independent knob styles, 5 Visual FX modes with photosensitivity safety gate, 3U HUD header `PAT LEN`.
- **RT-Safety, Timing, Live MIDI & Persistence:** 1-sample-accurate sub-block splitting (`live_timing_probe`), half-open PPQ boundary tracking for `1/4` / `1/2B` / `1B` quantization, 5 ms click-free toggles (`toggle_click_probe`), 4.60% RT CPU @ 44.1 kHz / 512 samples (4.64% @ 32 samples) with 0 `new` / 0 `malloc` in `processBlock` (`perf_bench`), full DAW/preset state round-trip (`state_probe`), 75-check audio quality gate (`p0_quality_probe`), Standalone MIDI Input selector + activity LED, 11 MIDI CC presets, MIDI Ch16 performance + Gridlock CC 110..112 control, 1:1 Master WAV + 10-stem export, global `UserPrefs`, and `auval` validation in CI.

## Next Milestones

- **Bi-directional MIDI CC Feedback:** LED sync toward hardware controllers (LaunchControl XL, MidiMix, APC40) and virtual surfaces (MidiCam).
- **Standalone MIDI Clock In/Out Sync:** tight clock sync with external hardware drum machines and desktop apps.
- **Ear-guided A/B tuning** against local 303/808/909 reference WAVs (`ref303_probe` with optional `references/`).
- **CLAP / LV2** format evaluation once JUCE 8 native support stabilizes.
