# OldSchoolBox MKII

A 16-channel procedural Acid / Free Tekno groovebox (8 synthesized synth/drum channels + dual 4-pad sequenced Sampler A & B decks), built with JUCE 8 as a **cross-platform VST3 / AU plugin and Standalone app (macOS Universal, Windows x64 & ARM64, Linux x86_64 & arm64)**.
All 8 synth and drum voices (`KICK`, `SNARE`, `HATS`, `TOM`, `PERC 1`, `PERC 2`, `BASS`, `ACID`) are synthesized from scratch with 8x2 per-channel Insert FX (pre-fader mono saturation/HPF + post-fader stereo time FX) and 10-channel assignable / one-shot FX (`1S`), paired with a dual 4x16 pad-sequenced Chaos Sample Bus (Clean/Duck/Choke/Trim/Antialias), SpiralFx dub unit, DAW-automatable Chaosillator X-Y pad, shaped Sidechain Pro engine, 2x ADAA pre-limiter clipper + true-peak limiter, 12 Factory Presets led by 7 Free Tekno / Teknival kits, 18 hardware skins + custom `.osbtheme` JSON themes, 3 independent knob styles, 5 Visual FX modes (OFF by default with photosensitivity confirmation), and 11 hardware MIDI controller CC presets.

![Platform](https://img.shields.io/badge/platform-macOS%20%7C%20Windows%20%7C%20Linux-lightgrey)
![Format](https://img.shields.io/badge/format-VST3%20%7C%20AU%20%7C%20Standalone-blue)
![License](https://img.shields.io/badge/license-MIT-green)
![Version](https://img.shields.io/badge/version-0.9.9--MKII-orange)

![OldSchoolBox MKII](screenshot.png)

**User Manuals:** [English (Markdown)](docs/manual/OldSchoolBox-Manual-EN.md) | [Italiano (Markdown)](docs/manual/OldSchoolBox-Manual-IT.md) | PDFs attached to every [GitHub Release](https://github.com/fabriziosalmi/oldschoolbox/releases/latest)

---

## Architecture

OldSchoolBox supports **multi-output routing**: 1 stereo Main bus plus 10 optional latency-aligned stereo aux buses (`KICK`, `SNARE`, `HATS`, `TOM`, `PERC 1`, `PERC 2`, `BASS`, `ACID`, `SAMPLER A`, `SAMPLER B`) for individual mixing in your DAW, alongside a free-running internal clock (`PLAY`) for Standalone or stopped-DAW jamming.

The audio engine processes in fixed chunks (max 2048 samples) with 1-sample-accurate sub-block splitting, per-sample parameter smoothing (~10 ms), 120 automatable APVTS parameters, and zero heap allocations in `processBlock`.

Signal chain:

```
8x Voice DSP (KICK, SNARE, HATS, TOM, PERC 1, PERC 2, BASS 303, ACID 303)
  --> Pre-Fader Mono Insert FX (KICK Over-Clip/HPF180, SNARE Crunch, TOM Tape, BASS/ACID RAT/HPF135)
  --> Smoothed VOL + Equal-power PAN + Mono crossover (< 300 Hz / 150 Hz in TIGHT mode)
  --> Post-Fader Stereo Insert FX (SNARE Room, HATS Pan/Phaser, TOM/PERC Delays & Flangers)
  --> 10-Channel Assignable / One-Shot Per-Slot FX (Step-Lock / Momentary / Latch, 8 algorithms)
  --> Latency-aligned Aux stereo buses (1..10, including Sampler A/B) + Sum to Main stereo bus
  --> Dual 4x16 Pad-Sequenced Sampler A & B (8 Tekno DNA banks + 13-tap sinc antialias WAV/AIFF, Clean/Duck/Choke/Trim)
  --> Master Drive ("Mackie 1202 Redline" 2x OS ADAA, switchable PRE-FX or POST-FX)
  --> SpiralFx (4-pt Hermite Jet Flanger + 3/16 gated dub delay + 2x ADAA drive from Perc1/Perc2/Samplers)
  --> Master Delay (4-pt Hermite stereo, BPM-synced or free, wet HPF @ 300 Hz, kick-ducked, DUB THROW)
  --> Master Reverb (parallel send Dattorro 1997 plate tank, 18 ms pre-delay, 160 Hz input HPF, 250 Hz wet HPF, kick-ducked)
  --> Master Glue Compressor (70 Hz 2-pole SC HPF, RMS+Peak, NY parallel mix)
  --> Phase-Coherent M/S Mono-Maker (LR4 Side HPF + AP2 Mid @ 120 Hz) + TIGHT 40 Hz low-cut
  --> Chaosillator X-Y Pad (DAW-automatable, split SMPL A/B targets, 2x OS Gate, 5 ms mode/target fades)
  --> Zero-Notch 3-Band LR4 DJ Isolator (LOW/MID/HIGH) + Bipolar WASH (LP/HP) + Momentary KILL SUB (LR4 @ 120 Hz)
  --> Master FX A/B Bypass + Master VOL + 2x OS ADAA Pre-Limiter Clipper (`CLP`)
  --> C1 Soft-Knee Dual-Release True-Peak Limiter (latency-preserving bypass, -3.0..-0.3 dBTP ceiling, -6..+6 dB trim)
  --> Post-Limiter Mono Check + -18 dB Monitor Dim + Output Analyzer (log dB meter, Limiter GR, LUFS-S/M/I, dBTP, PSR, <120 Hz phase, kick-synced 32 ms scope)
```

Mute/Solo logic is evaluated per voice before rendering.
Muted or non-soloed channels still tick their sidechain envelopes to avoid state drift.

---

## What's New in MKII

### Sound System DSP, 8x2 Channel Insert FX & Dual 4x16 Sampler A/B
- **303 Diode Ladder (18 dB/oct, 4x Oversampled)**: ZDF diode ladder with 96-tap FIR decimator, 4x OS Devil Fish Filter-FM, asymmetric square shaper, sub-bass resonance compensation, phase-reset on non-slid attacks, sample-rate-invariant 18 Hz DC blocker, and `BASS` (sub/offbeat) vs `ACID` (2-pole 135 Hz HPF screaming 303).
- **Calibrated Analog Drum Voices**: polyphase half-band 2x oversampling across all 6 drum voices (`KICK`, `SNARE`, `HATS`, `TOM`, `PERC 1`, and `PERC 2`); 808 XOR metallic shimmer on `HATS`; 3rd modal partial on `SNARE`; `1.58x` modal partial on `TOM`; `1.482x` 808 cowbell pair on `PERC 2`; live per-buffer `KICK` parameter refresh (`DRIVE`, `SUB`, `RUMBLE`).
- **8x2 Per-Channel Insert FX + 10-Channel Assignable One-Shot FX (`1S`)**: pre-fader mono saturation/HPF inserts (`KICK` Over-Clip / HPF 180, `SNARE` Crunch, `TOM` Tape, `BASS`/`ACID` RAT / HPF 135) plus post-fader stereo time FX (`SNARE` Room, `HATS` Pan/Phaser, `TOM`/`PERC` Delays & Flangers), joined by 10 assignable/one-shot FX slots (`BeatRepeat`, `TapeStop`, `DubThrow`, `TransientPunch`, `CombResonator`, `AcidChorus`, `FormantCarve`) with 64-step Step-Lock, Momentary, and Latch modes.
- **Dual 4x16 Pad-Sequenced Sampler A & B (`SAMPLER A` / `SAMPLER B`)**: two independent 4-pad decks (`P1..P4`) in `SMPL` and `PRO HUD` with swipe-to-paint 16-step sequencer lanes, `CLN` full-range bypass, `DCK` kick ducking, `STP` panic stop, `M`/`S` deck controls, Choke Groups (`OFF`/`A`/`B`), End Trim, 13-tap Blackman-sinc pitch-up antialiasing, `Clear Custom WAV`, Aux Buses 9 and 10, and full Scene `A..D` capture/recall.
- **Master Sound System & Sidechain Pro Chain**: 2x OS ADAA Mackie 1202 Drive (`PRE`/`PST` FX), parallel Dattorro Plate Reverb with 18 ms pre-delay, 4-pt Hermite Master Delay & SpiralFx, Glue Compressor with 70 Hz 2-pole SC HPF and `NY` parallel mix, Sidechain Pro engine (`SC`: 0.3 ms attack, Hold, 4 curves, BPM Sync, Ghost Kick, configurable low-band shelf, FX/Sampler/Tom depth), phase-coherent LR4+AP2 `MONO <120`, zero-notch 3-band DJ Isolator + `WASH` + `KILL SUB`, 2x ADAA pre-limiter clipper (`CLP`), latency-preserving `LIM` bypass with adjustable Ceiling & Input Trim, `BYP | LIM | MONO | DIM | PNC` header controls, and log dB / Limiter GR / `LUFS-S/M/I/dBTP` metering.

### DJ, MIDI & Live Performance Controls
- **11 Built-In Hardware MIDI Controller CC Presets**: open the Settings Gear (`[⚙]`) in the top bar for 1-click controller mappings (`Standard / Generic 16-Knob`, `Novation LaunchControl XL`, `Akai MidiMix`, `Live 303 + Master`, `Korg nanoKONTROL2`, `Akai APC40 MKII`, `Behringer BCR2000`, `Allen & Heath Xone:K2`, `Arturia BeatStep`, `Faderfox EC4 / PC12`, `MidiCam DJ`). Mappings persist in DAW state and update at 60 Hz even with the plugin window closed. Right-click any knob or vertical volume fader for 1-click MIDI Learn. See [`daw-templates/`](daw-templates/README.md) for Ableton Live (`UserConfiguration.txt`) and generic DAW CC maps.
- **MIDI Channel 16 Performance Control**: Notes `36..43` toggle Mute (ch `1..8`), `44..51` toggle Solo (ch `1..8`), `52..55` queue Scene `A..D`, `56` toggles Fill, `57` toggles Play/Stop.
- **12 Factory Presets & User Presets (`.osb`)**: open **`PRESET`** in the top bar for 7 Free Tekno / Teknival presets (`SP23 Tribe 170`, `Mental Tekno 175`, `Acidcore 180`, `Hardtek 185`, `Tribecore 190`, `Jungletek / Raggatek`, `Teknival Dub Wall`) plus 5 classic electronic presets (`Detroit Techno`, `Acid House`, `UK Garage`, `Industrial`, `Minimal`), and save/load full `.osb` snapshots.
- **Unified Export (`EXPORT>`)**: left-drag `EXPORT>` directly into Ableton, FL Studio, or Bitwig for a seamless 4-bar 24-bit WAV loop, or click `EXPORT>` for WAV Loop, multi-channel Drums + 303 Acid MIDI clip, or all individual 24-bit stereo bus stems.
- **160 BPM Default + Kick Solo**: starts at 160 BPM with Kick soloed for instant live soundcheck.
- **Snap-Back / Panic Reload (`REVERT` / `V` / `Alt+Scene`)**: `Shift+Click` on `A/B/C/D` saves both sequencer state and all synth/FX knob values; `REVERT` snaps everything back on the next quantized boundary.
- **Quantized Scene & Mute (`QNT: 1B / 1/4 / OFF`)**: queued Mute and Scene buttons flash and snap sample-accurately on the next beat or bar (`Shift+Click` on `M` for instant mute).
- **Spring-Back Tweaking (`Alt+Drag`)**: drag any knob while holding `Alt` and it snaps back to its starting value on release.
- **Surgical Knob Ergonomics**: `Shift+Drag` for fine precision, double-click for musical sweet-spot reset, mouse wheel for instant micro-adjust, and **1-Click MIDI Learn** (`Right-Click` any knob to bind a hardware CC; `Shift+Right-Click` to clear).
- **Swipe-to-Paint Sequencer & True Polyrhythms (`1..64` steps)**: left-click toggles steps and dragging across the `SEQ` velocity lane paints velocity (1-127); right-click or `Alt+Click` on a `SEQ` velocity column toggles per-step `1S FX` Step-Lock; wheel or `Shift`/`Alt+Click` on `LEN` sets exact odd step lengths (e.g. `11S`, `13S`, `15S`).
- **Acid Scale Lock (`PHR23` / `DMIN` / `HYP2` / `DIM`)**: constrains `RND` and `ACID` bass randomizers to underground scales.
- **Full-QWERTY Live Control**: `1`-`8` quantized Mute, `Space` Play/Stop, `F` Fill, `Q`/`W`/`E`/`R` Scenes A-D, `C` Chaos ON/OFF, `K` Kill Sub, `V` Revert, `Cmd+Z` / `Shift+Cmd+Z` Undo/Redo.

### MKII Hardware UI Craft (60 FPS)
- **Studio Minimal Top Bar**: uncluttered 7-control header (`OLDSCHOOLBOX` + version, `PRESET`, `[↺ ↻]`, centered `48.0 kHz` / hover Hint Bar, unified `EXPORT>`, auto-collapsing `AUTO`, Settings Gear `[⚙]`, `?`).
- **18 Hardware Themes + Custom JSON Skins (`.osbtheme`)**: `OBSIDIAN`, `TR-909`, `ACID 303`, `CRT-98`, `SPIRAL`, `PIANO LED`, `PORCELAIN`, `GAMEBOY`, `MIAMI 84`, `AMBER 82`, `TOXIC BIO`, `SAKURA`, `GOLD MK2`, `TEKNIVAL 23`, `ELECTRIBE EMX`, `MACKIE 1202`, `ACID PHOSPHOR`, and `RUST BUNKER`, plus import/export of custom `.osbtheme` JSON themes (`~/Documents/OldSchoolBox/Themes/`) and per-instance DAW/preset XML theme persistence.
- **3 Independent Knob Styles (via Settings Gear `[⚙]`)**: switchable independently of the active theme: `CLASSIC (NOTCH)` (studio knurled), `METALLIC (DOT)` (CNC brushed aluminum with recessed glowing dot), and `VINTAGE (FLUTED)` (6-lobed scalloped skirted knob with brushed silver cap).
- **5 Beat-Synced Visual FX Modes (OFF by default, Photosensitivity Gate)**: 100% UI-thread reactive lighting with zero audio-thread overhead (`0. OFF`, `1. SUBTLE`, `2. RAVE`, `3. STROBE`, `4. NEGATIVE KICK [CTRL]`). Enabling any mode above `OFF` for the first time presents a mandatory photosensitivity & visual comfort confirmation dialog with an explicit consent checkbox.
- **4-Slot Quick Jam Presets (`1 | 2 | 3 | 4` per channel)**: 1-click groove switching per instrument directly on each strip (`Shift+Click` saves custom groove, `Alt+Click` generates a variation).
- **Master Output Fader (`OUT`) + 1176/SSL GR Meter**: dedicated vertical Master fader next to the L/R peak-hold meters, plus Ghost Dots, Live Modulation Rings, and Engineering Units HUD (`55.0 Hz (A1)`, `185 ms`, `+9.0 dB [MACKIE SAT]`).

---

## Voices

### Kick (KickVoice)

- Dual-stage pitch envelope (fast 5 ms snap + slow 60 ms body)
- Sub-oscillator at half frequency, mixed at 30%
- 2x oversampled body oscillator via `fastSin` (parabolic approximation)
- HP-filtered click transient at 3 kHz
- Asymmetric tanh drive with even-harmonic bias
- Level-dependent pitch (808 "sigh"): the body starts 8% sharp at full level and relaxes to the set tune as it decays
- Output LP filter at 12 kHz (bandwidth limiting)

### Snare (SnareVoice)

- Pitched body oscillator with attack-time pitch sweep
- Band-passed noise: HP at 2 kHz, LP at 10 kHz
- Body and noise mixed, then passed through `fastTanh` saturation
- Output LP filter at 14 kHz

### Hats (HatsVoice)

- Six square-wave oscillators at inharmonic frequency ratios derived from the TR-808:
  `1.0, 1.4471, 1.6818, 1.9265, 2.5028, 3.7594`
- Dual envelopes: fast ring (2 ms) for transient, slow body for sustain
- Band-passed noise layer: HP at 6 kHz, LP at 16 kHz
- Resonant HP filter at 4 kHz on the mixed signal

### Tom (TomVoice)

- Dual-stage pitch sweep: fast component (15 ms) + slow component (60 ms), blended 60/40
- LP-filtered body at 8 kHz for warm analog tone
- HP-filtered click transient at 1.5 kHz
- Exponential body envelope with precomputed coefficient
- `fastTanh` output saturation at 1.2x drive

### Perc1 (Perc1Voice) -- Metallic Percussion

- Two inharmonic sine oscillators with configurable detune ratio
- Ring modulation between the two oscillators (metallic sideband generation)
- Pitch sweep at attack (8 ms decay constant)
- Band-pass filter: HP at 800 Hz, LP at 12 kHz
- Configurable `fastTanh` drive with makeup gain

### Perc2 (Perc2Voice) -- Noise Percussion

- Dual-stage pitch sweep: fast 8 ms + slow 40 ms
- Band-passed noise: HP at 1 kHz, LP at 8 kHz
- Separate noise envelope (decays faster than the tonal component)
- LP-filtered tonal body at 10 kHz
- `fastTanh` output saturation

### BASS -- Round Offbeat 303

- Saw oscillator with sub-oscillator at 25% mix
- 4x oversampled ZDF 18 dB/oct diode ladder filter with 96-tap FIR decimator
- 4x oversampled Devil Fish Filter-FM and sample-rate-invariant 18 Hz DC blocker
- Filter envelope modulation with configurable depth and decay
- Sidechain ducking from kick below about 120 Hz only (dynamic low shelf at 150 Hz; configurable amount and release), so the upper harmonics keep their level

### ACID -- Acid 303 Clone

Hardware-modeled 303 emulation with the following techniques:

- **HP resonance feedback**: 150 Hz high-pass in the filter feedback loop (nasal resonance character)
- **Oversampling to 176-192 kHz** (4x up to 48 kHz, 2x at 88.2 / 96 kHz, 1x from 176.4 kHz) with windowed-sinc FIR decimation on the oscillator and nonlinear ladder stage
- **Component tolerance**: per-stage gain mismatch of 0.5%, seeded per instance
- **Thermal drift**: slow LFO at 0.15 Hz modulating pitch by 2 cents
- **Self-oscillation tuning**: feedback gain calibrated for clean sine at high resonance
- **Accent side-effect**: an accented step shortens the filter decay, not just lifts the level
- **Accent sweep follows resonance**: the accent filter sweep decays with a time constant of 15 ms x (1 + 2 x reso), and stacked legato accents accumulate charge
- **Legato filter envelope**: a slid note keeps the running filter sweep instead of reopening it
- **Asymmetric slide**: only slid notes glide, faster ascending than descending; a plain note starts at its own pitch
- **Gate click transient**: 0.5 ms DC bump at note onset
- **VCA bleed**: 0.03% signal leakage when gate is closed
- **Pre-filter drive**: accent-modulated input saturation

---

## Sequencer

Each channel has an independent step sequencer with the following capabilities:

- **Pattern length**: 1 to 64 steps per channel (independent polyrhythms via `LEN` or `PAT LEN`)
- **Per-step velocity**: stored as uint8 (1-127), editable via drag in the `SEQ` / `SEQ PRO` velocity lane
- **Swing**: global parameter, implemented as PPQ-based delay on odd 16th notes
- **Page navigation**: patterns longer than 16 steps are viewed in pages of 16, with auto-follow during playback
- **Transport sync**: driven by `AudioPlayHead` PPQ position, fires voices on step boundaries

### 303 Per-Step Attributes (Bass Channels Only)

Each step on Bass1 and Bass2 carries four independent boolean flags, stored as uint64 bitmasks:

| Attribute | Storage | UI Interaction |
|-----------|---------|----------------|
| Slide     | `bassSlide[0..1]` | Click on SLD sub-row |
| Accent    | `bassAccent[0..1]` | Click on ACC sub-row |
| Octave Up | `bassOctUp[0..1]` | Shift+click on ACC sub-row |
| Octave Down | `bassOctDown[0..1]` | Cmd+click on ACC sub-row |

These attributes are serialized with the project and cleared by CLR and INIT.

### Auto-Variation System

Each channel has a VAR toggle. When enabled, the `TransportSync` module automatically
swaps the channel pattern at musical boundaries using presets from `PatternPresets.h`:

- Fills are injected every 16 bars
- Driving variations occur every 4 bars
- The system cycles through 4 pattern sets (A/B/C/D) over a 64-bar phrase

The current bar position is tracked via `Sequencer::currentBar` and displayed in the UI header.

### Smart Randomizer

The RND button generates musically appropriate patterns per channel type:

| Channel | Rule |
|---------|------|
| Kick | Four-on-the-floor base, 15% chance of extra hits on even steps |
| Snare | Beats 2 and 4, 12% ghost notes at velocity 40-80 |
| Hats | Eighth notes with 40% chance of sixteenth-note fills |
| Tom, Perc1, Perc2 | Sparse, 18% density |
| Bass1, Bass2 | 55% note density, auto-generated slide (25%), accent (20%), octave up (15%), octave down (10%) |

---

## Master FX

The master bus applies the following stages in series:

### Drive

1st-order ADAA `ln(cosh(x))` asymmetric waveshaping ("Mackie 1202 Redline") with smooth 0..1 engagement ramp and automatic makeup gain.

### Delay

Stereo 4-pt Hermite cubic tape delay line with configurable feedback (0-90%), `fastTanh` soft feedback saturation, and wet/dry mix.
Time source is selectable between free-running (manual time knob) and BPM-synced divisions:

| Sync Setting | Division | Multiplier |
|-------------|----------|------------|
| FREE | Manual | -- |
| 1/4 | Quarter note | 1.0x beat |
| 1/8 | Eighth note | 0.5x beat |
| 1/8d | Dotted eighth | 0.75x beat |
| 1/16 | Sixteenth note | 0.25x beat |
| 1/16d | Dotted sixteenth | 0.375x beat |
| 1/32 | Thirty-second note | 0.125x beat |

Maximum delay buffer: 2 seconds at any sample rate.

### Reverb (PlateReverb)

Jon Dattorro (1997) modulated figure-8 plate tank with 18 ms pre-delay, 160 Hz input HPF, 250 Hz wet HPF, 4-point Hermite tank modulation, kick ducking, and sample-rate-invariant delay lines. Runs as a parallel send so dry transients stay untouched. `SIZE` maps to tank decay; `VERB` is the wet send into the master bus.

### Compressor (GlueCompressor)

Stereo bus glue compressor with 70 Hz 2-pole sidechain HPF, RMS+Peak detection, attack from 10 to 5 ms and release from 160 to 110 ms as `COMP` rises, unity makeup (0 dB, preserving true bus compression ratio without sub-peak lift), and `NY` parallel dry/wet mix. A single `COMP` knob maps to threshold, ratio, knee, and timing; stereo-linked detection keeps the image stable under heavy compression.

### Pre-Limiter Clipper & True-Peak Limiter

- **Pre-Limiter Clipper (`MasterClipper`, `CLP`):** 2x oversampled ADAA soft-knee transient clipper (bit-transparent at 0%) that shaves peak spikes before the limiter.
- **Lookahead True-Peak Limiter (`MasterLimiter`, `LIM`):** 1.5 ms lookahead, a 4x oversampled true-peak detector (ITU-R BS.1770 Annex 2 method: polyphase windowed-sinc FIR, 64 taps per phase, with parabolic refinement of each local maximum), C1-continuous 3 dB quadratic soft-knee, dual-stage release (35 ms / 140 ms), latency-preserving bypass, and right-click adjustable Ceiling (`-3.0` to `-0.3 dBTP`) and Input Trim (`-6.0` to `+6.0 dB`). `master_output_probe` drives the EBU Tech 3341 true-peak signals, sines and white noise to +6 dBTP into it at 44.1, 48 and 96 kHz and checks that the output stays at or below -0.30 dBTP; `quality_audit_probe` checks the same on every factory preset, stock and with every level at the top. Latency: 1.5 ms plus 33 samples (99 samples at 44.1 kHz).

### Output Analyzer

Post-limiter tap drives:

- L/R logarithmic dB peak meter (-48 to 0 dB, 300 ms decay envelope) and RMS overlay (30 ms one-pole), plus dedicated Glue and Limiter GR bars and clickable latched `CLIP` LED
- Clickable loudness/ceiling readout cycling `LUFS-S` (EBU Tech 3341 K-weighted 3 s short-term), `LUFS-M` (400 ms momentary), `LUFS-I` (gated integrated), and `dBTP` (4x windowed-sinc true peak) + `PSR`; `master_output_probe` verifies EBU cases 1, 2, 9, 11 and 15 to 23 at 44.1, 48 and 96 kHz
- Full-band and `<120 Hz` low-end stereo phase correlation meters, kick-synced 32 ms oscilloscope, and 8-band spectrum analyzer using unconditionally stable Cytomic TPT SVF bandpasses at 60 / 125 / 250 / 500 / 1k / 2k / 4k / 8k Hz with 150 ms band-peak envelopes

All analyzer outputs are atomic; the UI repaints them at 60 Hz.

---

## Live Performance (Scenes + FILL)

The top "LIVE" row of the master strip exposes four scene buttons (A/B/C/D)
and a FILL trigger:

- **Click a scene** — queues a switch on the next bar. Active scene is shown
  in neon green; the queued scene pulses in neon cyan.
- **Shift+click a scene** — saves a snapshot of the current sequencer state
  (patterns, velocities, lengths, probabilities, micro-timing, 303 attrs,
  humanize flags) into that scene slot.
- **FILL button** — captures a pre-fill snapshot, plays a 1-bar fill on the
  next bar using PatternPresets set D, then restores the previous state.
  Channels with VAR enabled resume their auto-variation logic.

Scenes are persisted with the DAW project as base64-encoded `Snapshot` blobs.

---

## Organic Performance (Probability + Micro-Timing + Humanize)

Each step carries three independent parameters beyond on/off and velocity:

| Parameter | Storage | Range | Default | UI Gesture |
|-----------|---------|-------|---------|------------|
| Velocity | uint8 atomic | 1-127 | 100 | Drag in `SEQ` / `SEQ PRO` VEL lane |
| Probability | uint8 atomic | 0-100% | 100% | Drag in `SEQ` / `SEQ PRO` PROB lane |
| Micro-Timing | int8 atomic | -50..+50 (% of step) | 0 (on grid) | Drag in `SEQ` / `SEQ PRO` NUDGE lane |
| 1S FX Step-Lock | uint64 bitmask | Off / On | Off | Right-click or `Alt+Click` on `SEQ` VEL column |

The step-firing engine in `TransportSync` uses a per-channel lookahead model:
each step has a scheduled PPQ time computed as
`nominal_step_ppq + (microtiming / 100) * 0.25 PPQ`. The engine fires any step
whose scheduled time has passed. Probability gates each fire via the
audio-thread RNG (xorshift32). The Humanize (H) toggle per channel applies
a ±15% velocity jitter to each successful fire.

Visualization: probability scales the alpha of the velocity bar
(0.18 .. 1.0 multiplier), and micro-timing translates the bar horizontally
by up to 40% of the cell width.

---

## Euclidean Generator

Right-click on a channel's label area to open a Euclidean rhythm popup:
two sliders (HITS, ROTATE), a live pattern preview, and APPLY. The pattern
length used is the channel's current length (1..64 steps).

The generator uses a Bresenham/fractional algorithm (one line of math),
which produces patterns indistinguishable from the canonical Bjorklund
distribution for all musically useful (hits, steps) combinations.

---

## Factory Presets

The **`PRESET`** menu in the top bar includes Reset/Init, `.osb` User Preset save/load, and 12 factory snapshots (led by 7 authentic Free Tekno / Teknival kits):

- **SP23 Tribe 170** - rolling Spiral Tribe / tribe-tekno kick, syncopated acid, offbeat hats
- **Mental Tekno 175** - hypnotic mental tribe grooves, resonant 303 sweeps, percussive polyrhythms
- **Acidcore 180** - high-energy 180 BPM acidcore with screaming 303 lines and punchy kick
- **Hardtek 185** - fast hardtek bounce with heavy offbeat bass and tight percussion
- **Tribecore 190** - relentless 190 BPM tribecore drive and distorted bass pressure
- **Jungletek / Raggatek** - break-inflected kicks, syncopated snare/tom hits, sub bass weight
- **Teknival Dub Wall** - deep dub-tekno sound system pressure with spacious percussion
- **Detroit Techno** - four-on-the-floor, 16th hats, classic offbeat acid line
- **Acid House** - 4/4 with clap, busy 303 with slides and octaves
- **UK Garage** - broken kick, syncopated bass, shuffled feel
- **Industrial** - 8th-note kick, accented offbeat bass, full hats
- **Minimal** - sparse, hypnotic patterns for slow builds

Each preset is applied to the live state AND mirrored into all 4 scenes,
giving the user a clean starting point per scene slot.

---

## AUTO Mode (cruise control)

A pure-heuristic "cruise control" that lets the sequencer evolve on its own,
designed for 10+ minute live sets where you want hands-off pattern variation
without monotony or chaos.

When you turn AUTO on, the engine snapshots your current state as an **anchor**.
Every bar boundary it mutates the live patterns around the anchor:

- **Per-channel base mutation rates** — kick mutates rarely (0.04 base),
  hats freely (0.28), bass channels in between
- **MUT knob** — global mutation multiplier
- **DRIFT knob** — mean-reversion strength toward the anchor (0 = free walk,
  1 = strong pull back). Maps directly to the `α` of the random-walk equation
  `z_t = (1−α)·z_{t−1} + α·anchor` for each step
- **Energy coupling** — when `sustainedIntensity` is high (the floor is hot),
  mutations are dampened by up to 75%. When the music is quiet, mutations
  run freely
- **Genre-aware bias** — kick on quarter notes and snare on 2/4 reassert
  themselves softly (not forced 1.0, but a 0.45–0.55 probability nudge)
- **Velocity wobble** — small random drift on active step velocities
- **Bass-specific** — slide / accent / octave attributes also mutate at
  35% of the base channel rate

No ML, no dataset, no extra dependencies — pure C++ + xorshift32 RNG.
The full engine is in `core/AutoMode.h` (~120 lines).

## Rave Floor (Visual Feedback)

The plugin pulses with the music. A `VisualState` struct in the audio thread
tracks per-channel fire timestamps (sample-counter based), kick pulses, and
a sustained-intensity accumulator that rises 1/16 per bar of 3+ kick hits
and falls 1/8 per quiet bar.

- **Channel row glow** — each channel's row lights up in its colour for
  ~200 ms after every trigger; the colour strip on the left edge brightens
  and thickens in proportion to the trigger velocity.
- **Step trail** — the four steps behind the playhead leave a fading neon
  magenta comet tail.
- **Energy meter** — top-left of the title bar; gradient green → yellow →
  magenta. Fills as sustained kicks build up.
- **Title glow** — the OLDSCHOOLBOX logo brightens with sustained intensity
  and pulses on every kick.
- **Window border** — a magenta + cyan border appears around the whole
  editor when sustained intensity > 5%, intensifying as the floor heats up.
- **Spectrum bars** — saturation boosted by sustained intensity; a white
  highlight appears on the top of bars above 80%.

After 16 bars of solid 4/4 the entire UI is glowing — exactly the
Korg Electribe / "muro di suono" vibe.

## TIGHT Master Toggle

A single toggle in the LIVE row, Elektron-style:

- Lowers the per-voice mono-fold crossover from 300 Hz to 150 Hz (tighter low end)
- Applies a one-pole master high-pass at 40 Hz to clean up sub-rumble
- Soft-blends 85% of the HP signal with 15% of dry for character

One click to make the master "ready to play out".

## MIDI Output

When the MIDI toggle (in the LIVE row) is enabled, the plugin emits MIDI
note-on/off events alongside its audio output:

- Drum voices write to channel 10 (GM drum standard) using their canonical
  notes (kick=36, snare=38, hats=42, tom=45, perc1=48, perc2=50)
- Bass voices write to channels 1 and 2 with their pitched note (C3 base
  + per-step octave shifts)

Note-offs are queued and emitted before the next note on the same channel,
and flushed when transport stops. Useful for sequencing external hardware
in lockstep with the internal voices.

---

## UI Controls

### Per-Channel Controls

| Control | Function |
|---------|----------|
| Step cells | Left-click to toggle note on/off (`SEQ` / `MATRIX` / `SEQ PRO`) |
| Velocity | Drag in `SEQ` / `SEQ PRO` VEL lane (`Right-click` / `Alt+Click` toggles `1S FX` Step-Lock) |
| Volume knob | Channel output level (automatable) |
| Pan knob | Stereo position, equal-power law |
| M button | Mute toggle (red when active) |
| S button | Solo toggle (yellow when active; exclusive with other channels) |
| CLR button | Clear all steps on this channel |
| RND button | Smart randomize (musical rules per channel type) |
| C button | Copy pattern to clipboard |
| P button | Paste clipboard pattern to this channel |
| VAR button | Enable auto-variation (yellow glow when active) |
| Length button | Cycle pattern length: 1..64 steps (Click: 16/32/48/64, Wheel: +/-1 step) |
| Page arrows | Navigate pattern pages when length > 16 |
| Param knobs | Per-voice synthesis parameters (tune, decay, drive, etc.) |

### Bass Sub-Rows

Bass channels display two additional thin rows below the main step grid:

- **SLD**: slide toggles per step (orange when active)
- **ACC**: accent/octave toggles per step (magenta = accent, cyan = octave up, purple = octave down)

### Header

- BPM display (read from DAW transport)
- Bar counter showing position within the 64-bar auto-variation cycle
- Swing knob (0 = straight, 1 = maximum shuffle)

### Master Strip

Top row (LIVE):

- Scene buttons A/B/C/D (click = queue, shift-click = save)
- FILL button (1-bar fill on next bar, then restore)
- PRESET button in top bar (Init + 12 factory presets + `.osb` user presets)
- Settings Gear (`[⚙]`) in top bar (18 Themes + `.osbtheme` JSON, 3 Knob Styles, 5 Visual FX modes, Zoom, 11 MIDI Controller CC Presets, Standalone MIDI Input selector + activity LED, MIDI Out, Pro HUD)

Bottom row (master FX + analyzer):

- DRIVE knob: master bus saturation amount
- SIZE / VERB knobs: reverb size and wet send
- COMP knob: glue compressor amount (single-knob threshold/ratio/knee/timing, unity 0 dB makeup, `NY` parallel mix)
- TIME / FDBK / MIX knobs: delay time, feedback, wet/dry
- SYNC button: cycles delay time divisions (FREE, 1/4, 1/8, 1/8d, 1/16, 1/16d, 1/32)
- OUT meters: L/R peak with RMS overlay
- SPEC: 8-band spectrum (60 Hz - 8 kHz, log-spaced)

---

## MIDI Routing

Drum voices respond to note-on messages on any MIDI channel (except channels 1 and 2,
which are reserved for bass, and channel 16, which is reserved for live performance control). Bass voices are monophonic and respond to note-on/note-off.

| MIDI Note | Voice |
|-----------|-------|
| 36 (C2) | Kick |
| 38 (D2) | Snare |
| 42 (F#2) | Hats |
| 45 (A2) | Tom |
| 48 (C3) | Perc1 |
| 50 (D3) | Perc2 |
| Ch 1, any note | Bass1 |
| Ch 2, any note | Bass2 |

---

## State Persistence

All sequencer state is saved and restored with the DAW project:

- Step patterns (uint64 bitmasks per channel)
- Per-step velocities (64 bytes per channel, base64)
- Per-step probabilities (64 bytes per channel, base64)
- Per-step micro-timing (64 bytes per channel, base64)
- Pattern lengths
- Auto-variation, Mute, Solo, Humanize flags
- 303 attributes (slide, accent, octave up, octave down per bass channel)
- Scene snapshots (4 full Snapshot blobs)
- All synthesis and FX parameters (via JUCE AudioProcessorValueTreeState)

---

## DSP Implementation Notes

All oscillators and filters use approximated math for real-time performance:

- `fastSin`: parabolic sine approximation with correction term (max error < 0.001)
- `fastTanh`: Pade approximant, clamped at +/-3 (max error < 0.001 for |x| < 3)
- `NoiseGen`: xorshift32 PRNG, deterministic per seed
- All filter coefficients are precomputed in `prepare()` or `trigger()`, not per sample
- Denormal protection via `juce::ScopedNoDenormals` in `processBlock`

---

## Build

Requirements: macOS, Xcode Command Line Tools, CMake 3.22 or later.

```bash
git clone --recurse-submodules https://github.com/fabriziosalmi/oldschoolbox.git
cd oldschoolbox
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release -j$(sysctl -n hw.logicalcpu)
```

The plugin is installed automatically to:

- `~/Library/Audio/Plug-Ins/VST3/OldSchoolBox.vst3`
- `~/Library/Audio/Plug-Ins/Components/OldSchoolBox.component`

---

## Project Structure

```
src/
  PluginProcessor.cpp/h    Main audio processor, processBlock, state serialization
  PluginEditor.cpp/h       Top-level UI (title bar, master strip, step grid)
  Sequencer.h              Step patterns, velocities, 303 attrs, mute/solo, clipboard

  core/
    BusLayout.h            Voice indices, MIDI note mapping constants
    MidiRouter.h           Stateless MIDI-to-voice dispatcher
    TransportSync.h        DAW sync, step advancement, scenes/fill, auto-var, MIDI out
    VoiceBank.cpp/h        Owns all 8 voices, render/trigger interface
    ParamLayout.cpp/h      APVTS parameter definitions
    ParamIds.h             Compile-time parameter ID strings
    PatternPresets.h       Factory patterns for auto-variation sets
    Scenes.h               Snapshot struct + capture/apply (4 scenes + FILL)
    FactoryPresets.h       12 factory preset Snapshots (7 Free Tekno/Teknival + 5 Classic)
    ChannelInsertFx.h      8x2 RT-safe pre-fader mono + post-fader stereo Insert FX bank
    SlotOneShotFx.h        10-channel assignable & 64-step one-shot per-slot FX engine (8 algorithms)
    MasterClipper.h        2x oversampled ADAA pre-limiter transient clipper
    MasterLimiter.h        Lookahead 4x FIR true-peak limiter with latency-preserving bypass
    BandIsolator.h         Zero-notch 3-band LR4 DJ isolator (250 Hz / 2500 Hz)
    Chaosillator.h         DAW-automatable X-Y live FX pad with split Sampler A/B routing
    HalfBand2x.h           4-coef HIIR polyphase half-band 2x oversampler
    MidiControllerPresets.h 11 built-in hardware MIDI controller CC maps
    Euclidean.h            Bresenham/fractional Euclidean pattern generator
    PlateReverb.h          Jon Dattorro (1997) modulated plate reverb with 18 ms pre-delay
    GlueCompressor.h       Single-knob bus glue compressor (70 Hz 2-pole SC-HPF, NY mix)
    OutputAnalyzer.h       Log dB meter, Limiter GR, EBU LUFS-S/M/I, dBTP, <120 Hz phase, 32 ms scope
    ChaosSampleBus.h       RT-safe async WAV/AIFF loader + 13-tap sinc antialias Tekno DNA sample bus
    SpiralFx.h             Beat-synced Jet Flanger + 3/16 Gated Dub Delay + Drive
    BeatLfo.h              Per-channel beat-synced 32-bar LFO bank
    LoopExporter.h         Atomic 2-pass seamless 4-bar WAV & MIDI exporter
    ChannelPatternPresets.h 4-slot quick jam pattern presets per channel

  voices/
    DspConstants.h         Math constants, fastSin, fastTanh, NoiseGen
    KickVoice.h            Kick drum synthesis
    SnareVoice.h           Snare drum synthesis
    HatsVoice.h            Hi-hat synthesis (6-oscillator)
    TomVoice.h             Tom drum synthesis
    Perc1Voice.h           Metallic percussion (ring modulation)
    Perc2Voice.h           Noise percussion
    BassVoice.h            303-style bass synthesizer

  ui/
    StepGrid.cpp/h         Step grid, channel controls, 303 sub-rows, prob/timing gestures
    SpaceLookAndFeel.h     Custom dark-theme rendering for all widgets
    ParamPanel.h           Per-channel parameter knob grouping
    EuclideanPopup.h       CallOutBox popup for Euclidean rhythm generation
```

Source: 63 files, ~28,400 lines of C++ (excluding vendored JUCE).

---

## License

MIT -- see [LICENSE](LICENSE).
