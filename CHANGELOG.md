# Changelog

All notable changes to OldSchoolBox are documented in this file.

## [0.7.5] - 2026-11-29

### Added
- **PRO HUD Overlay (`Tab` / `[PRO]`):** resizable 3-tab cockpit view (`SEQ PRO` with 64 steps + Velocity / Probability / Micro-Timing / Acid lanes; `SAMPLER PRO` with full-width CRT waveform & Euclidean gate; `CHAOS X-Y` Kaoss-style FX pad with exclusive `MASTER` / `DRUMS` / `BASS` / `CHAOS` / per-channel routing and `HOLD`).
- **3-Band DJ Isolator (`HI` / `MID` / `LOW`):** Linkwitz-Riley LR4 (24 dB/oct) crossover @ 250 Hz / 2.5 kHz with 10 ms click-free kill ramps.
- **Dedicated Chaos Sampler Bay:** moved `PAT LEN` under the central HUD to free the bottom-left bay for always-on Chaos Sampler knobs (`DENS`, `GATE`, `GRIT`, `PTCH`, `VOL`) and left-aligned meter.
- **Top-Bar Update Badge:** checks the latest GitHub release once per session (macOS/Windows) and links directly to the current architecture asset.
- **Keyboard Fader Control:** `Up`/`Down` adjusts the selected channel volume (±2%, or ±8% with `Shift`).

### Fixed
- **Live-Playing Timing:** incoming MIDI notes and Chaos Sample Bus slices now fire at exact `sampleOffset` instead of buffer start (`live_timing_probe`).
- **Click-Free Toggles:** 5 ms ramps and always-warm filter states on channel mute/solo, `TIGHT`, and `MONO <120` (`toggle_click_probe`).
- **DSP Performance & RT-Safety:** zero-allocation pre-allocated MIDI out buffer, hoisted 303 ladder coefficients, SIMD-friendly FIR decimator, and memoized FX coefficients (~20% lower median CPU, ~45% lower p99).
- **Reproducible 303 Tolerance:** fixed per-voice component-tolerance seed for bit-identical loads and exports.

## [0.7.4] - 2026-11-29

### Fixed
- Windows binaries link the MSVC runtime statically and start on machines without the Visual C++ Redistributable.

### Added
- Windows ARM64 release build.
- Release CI gate that fails if Windows binaries import the dynamic MSVC runtime.

## [0.6.1] - 2026-11-26

### Added
- Repository hygiene and governance baseline (`SECURITY.md`, `CONTRIBUTING.md`, `CHANGELOG.md`, GitHub Actions macOS CI).
- Clean single-commit public history release.

## [0.6.0] - 2026-11-26

### Added
- **303 Diode Ladder (18 dB/oct)**: asymmetric square shaper, sub-bass resonance compensation, non-slid attack phase reset, and BASS1/BASS2 role split.
- **Underground Chaos Sample Bus**: 8 procedural Tekno DNA one-shots, lock-free custom WAV/AIFF loader (max 8s, drag & drop), 400 Hz 24 dB/oct HPF + megaphone bandpass, Akai S950 SR reducer/grit, bar-aware triggering, rising-pitch FILL stutter, 1/16 Euclidean auto-gate, kick ducking, auto-panning, and momentary DUB THROW.
- **Master Sound System Chain**: 2x oversampled Mackie 1202 Drive, M/S Mono-Maker (< 120 Hz), FX wet HPF @ 250 Hz + kick ducking, Bipolar DJ Isolator (WASH), Momentary KILL SUB (< 150 Hz), per-sample smoothing, and -0.3 dBTP True-Peak Limiter.
- **DJ & Live Performance**: Quantized Scenes & Mutes (`QNT: 1B / 1/4 / OFF`), Elektron-style Snap-Back `REVERT`, `Alt+Drag` Spring-Back Tweaking, 1-Click MIDI CC Learn, Swipe-to-Paint sequencer, true polyrhythms (`1..64` steps), Acid Scale Lock (`PHR23`/`DMIN`/`HYP2`/`DIM`), Full-QWERTY live control, and zero-dialog 4-bar DAW Drag & Drop (`WAV>` / `MID>`).
- **MKII Hardware UI (60 FPS)**: Recessed CRT bezels, 4-family 23 Underground palette with `RAVE`/`CRT`/`AMB` live theme switcher, Ghost Dots, Live Modulation Rings, real Engineering Units HUD, optical LED persistence, ambient light bleed, hover spotlight, phase-locked CRT oscilloscope, 350 ms CRT power-on sequence, and 70%-200% scaling.
- **Standalone macOS App** + Multi-out routing (1 Main + 8 per-voice aux stereo buses) + sample-accurate MIDI Out + Undo/Redo.
