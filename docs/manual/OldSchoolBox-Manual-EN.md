---
title: "OldSchoolBox MKII"
subtitle: "8-Channel Procedural Acid & Free Tekno Groovebox - Reference Manual"
version: "0.9.1"
author: "Fabrizio Salmi (fabrizio.salmi@gmail.com)"
date: "2026-12-01"
lang: en
toc_title: "Table of Contents"
cover_image: "screenshot.png"
spec_strip: "8 Voices · Dual Sampler A/B · 91 APVTS Parameters · VST3 / AU (Osb0/Fblb) / Standalone · MIT"
---

# 1. System Overview & Audio Architecture

OldSchoolBox MKII is a cross-platform, real-time procedural Acid and Free Tekno groovebox built on JUCE 8. Every drum voice and both 303 basslines are synthesized from scratch with zero static sample packs required, paired with two independent underground sample buses (`SAMPLER A` and `SAMPLER B`), a dedicated `SpiralFx` dub unit, a `Chaosillator` X-Y performance FX pad, a beat-synced 8-channel LFO bank, and a sound-system master chain.

## 1.1 Technical Specifications

| Specification | Value |
|---------------|-------|
| Version | `v0.9.1 MKII` |
| Plugin Formats | VST3, Audio Unit (`aumu Osb0 Fblb` on macOS), Standalone App |
| Supported Architectures | macOS Universal (`arm64` + `x86_64`), Windows (`x64` & `ARM64`, static MSVC runtime), Linux (`x86_64` & `arm64`) |
| Output Bus Layout | 1 Stereo Main Bus (`Main`) + 8 Optional Per-Voice Aux Stereo Buses (`Kick, Snare, Hats, Tom, Perc1, Perc2, Bass1, Bass2`) |
| Automatable Parameters | 91 APVTS parameters (10 ms per-sample smoothing, zero zipper noise) |
| Sequencer Resolution | 1..64 steps per channel (independent polyrhythms), 1-sample-accurate sub-block event splitting |
| Anti-Click Protection | 5 ms linear ramps on Mute/Solo/`TIGHT`/`MONO <120`, 10 ms ramps on Isolator & X-Y Pad, 12 ms on `KILL SUB` |
| Real-Time Safety | Zero heap allocations (`operator new`) inside `processBlock`, lock-free UI/audio atomics |
| Output Ceiling | `-0.3 dBTP` (`0.966` linear) 2x True-Peak soft limiter |

## 1.2 Signal Flow

```text
[8 Synthesized Voices: Kick, Snare, Hats, Tom, Perc1, Perc2, Bass1, Bass2]
  -> Per-voice Volume & Equal-Power Pan (-3 dB law) + 5 ms click-free Mute/Solo ramp
  -> Per-voice Mono Crossover (< 300 Hz, or < 150 Hz in TIGHT mode)
  -> Optional Per-Voice Aux Stereo Outputs (Buses 1..8) + Sum to Main Stereo Bus
  -> Master Drive ("Mackie 1202 Redline", 2x oversampled asymmetric saturation)
  -> Dual Sampler A & B (8 Tekno DNA banks + custom WAV/AIFF <= 8 s, kick-ducked)
  -> SpiralFx (Jet Flanger + 3/16 gated decaying dub delay + drive from Perc1/Perc2/Samplers)
  -> Master Delay (4-pt Hermite cubic tape delay, free or BPM-synced, 300 Hz HPF, 6 kHz LP, DUB THROW)
  -> Master Reverb (Freeverb plate, 160 Hz input HPF, 250 Hz wet HPF, kick-ducked)
  -> Master 8 Hz DC Blocker -> Glue Compressor (65 Hz SC HPF, RMS+Peak detector)
  -> LR4 (24 dB/oct) M/S Mono-Maker (Side HPF @ 120 Hz) + TIGHT 40 Hz low-cut
  -> Chaosillator X-Y Pad (MASTER or exclusive routing on DRUMS / BASS / CHAOS / single channel)
  -> 3-Band LR4 DJ Isolator (LOW <250 Hz / MID 250..2500 Hz / HIGH >2500 Hz)
  -> Bipolar DJ WASH Filter (SVF LP <-> Bypass <-> HP) + Momentary KILL SUB (24 dB/oct HPF @ 120 Hz)
  -> Master Output Fader (OUT, 0..1.25) -> True-Peak Limiter (-0.3 dBTP)
  -> Output Analyzer (L/R Peak+RMS meters, GR meter, phase-locked CRT oscilloscope, 8-band spectrum)
```

---

# 2. Installation & First Launch

## 2.1 macOS (Universal: Apple Silicon & Intel)

1. Download `OldSchoolBox-v0.9.1-macOS-universal.dmg` (or `.zip`) from GitHub Releases.
2. Open the DMG and drag `OldSchoolBox.app` into `/Applications`.
3. Copy `Plugins/OldSchoolBox.vst3` to `~/Library/Audio/Plug-Ins/VST3/`.
4. Copy `Plugins/OldSchoolBox.component` to `~/Library/Audio/Plug-Ins/Components/`.
5. Rescan plugins in your DAW. You can verify the Audio Unit installation in Terminal with `auval -v aumu Osb0 Fblb`.

## 2.2 Windows (x64 & ARM64)

1. Extract `OldSchoolBox-v0.9.1-Windows-x64.zip` (or `ARM64.zip`). The MSVC runtime is statically linked (no redistributable required).
2. Run `OldSchoolBox.exe` for Standalone operation.
3. Copy `OldSchoolBox.vst3` into `C:\Program Files\Common Files\VST3\`.

## 2.3 Linux (x86_64 & arm64)

1. Extract `OldSchoolBox-v0.9.1-Linux-x86_64.tar.gz` (or `arm64.tar.gz`).
2. Run `./OldSchoolBox` for Standalone operation.
3. Copy `OldSchoolBox.vst3` into `~/.vst3/`.

## 2.4 Startup State

By default, OldSchoolBox opens at **160 BPM with Kick soloed** for immediate soundcheck. When loaded inside a DAW, tempo and transport follow `AudioPlayHead`; when stopped or in Standalone, use `PLAY` (`Space`) and tap tempo (`T`).

---

# 3. Hardware Interface & Ergonomics

## 3.1 Layout Zones

- **Top Command Bar:** `PLAY/STOP`, BPM display, Quantize mode (`QNT: 1B / 1/4 / OFF`), Scenes `A / B / C / D`, `REVERT`, `FILL`, `UNDO`, `INIT` (Factory & `.osb` User Presets), `WAV>` / `MID>` DAW drag-and-drop, `MIDI` Out & controller presets, `PRO` HUD overlay, `THEME`, `VIZ`, and Help (`?`).
- **8 Channel Strips (4 Left + 4 Right):** Left column holds `KICK`, `SNARE`, `HATS`, `TOM`; right column holds `PERC1`, `PERC2`, `BASS1`, `BASS2`. Each strip contains a vertical Volume fader, optical Peak-Hold meter, `M` (Mute), `S` (Solo), `VAR`, `H`, `LFO`, `FLIP` (Face A synth knobs / Face B Pan & secondary parameters), 4 Quick-Jam slots (`1 | 2 | 3 | 4`), and 4 main rotary knobs.
- **Center Command Core (1U Status + 3U Screen):** Switchable screens: `SEQ`, `MATRIX`, `MIX`, `LFO`, `SMPL` (Sampler A/B), `CHAOS` (X-Y pad), and `SCOPE`.
- **Bottom Bar (3x416 px Symmetric Bays):** `SAMPLER A` (left), `MASTER` FX + `OUT` fader + GR/L/R meters (center), `SAMPLER B` (right).
- **PRO HUD Overlay (`Tab` / `PRO`):** Resizable 3-tab cockpit (`SEQ PRO` 64-step lane editor, `SAMPLER PRO` full-width CRT waveform & Euclidean gate, `CHAOS X-Y` pad).

## 3.2 Knob, Fader & UI Gestures

| Gesture | Behavior |
|---------|----------|
| Drag | Standard continuous edit |
| `Shift + Drag` | Surgical fine precision |
| `Alt + Drag` | Spring-Back tweaking (snaps back to original value on mouse release) |
| Double-click | Reset knob or fader to its musical default |
| Mouse wheel | Micro-adjust value directly under cursor |
| `Right-Click` on knob | 1-Click MIDI CC Learn (`Shift + Right-Click` clears CC binding) |
| `Shift + Click` on `M` | Instant Mute bypass (ignores `QNT` boundary) |
| `Right-Click` on Strip Header | Open Euclidean Rhythm Generator popup for that channel |
| `Shift + Click` on `THEME` | Open dropdown menu with all 13 hardware themes |

## 3.3 Hardware Themes (13 Skins) & Visual FX

Available themes: `OBSIDIAN`, `TR-909`, `ACID 303`, `CRT-98`, `SPIRAL`, `PIANO LED`, `PORCELAIN`, `GAMEBOY`, `MIAMI 84`, `AMBER 82`, `TOXIC BIO`, `SAKURA`, `GOLD MK2`.

Visual FX (`VIZ`) runs 100% on the UI thread at 60 FPS with zero audio-thread cost (`VIZ OFF`, `VIZ SUB`, `VIZ RAVE`). Selected **Theme**, **VIZ**, and **Window Zoom** (`65%..200%`) are saved globally to `OldSchoolBox/OldSchoolBox.settings` and restored automatically on every new plugin instance.

---

# 4. Sound Engine (8 Synthesized Voices)

1. **KICK (`KickVoice`):** Dual-stage pitch envelope (5 ms snap + 60 ms body), half-frequency sub oscillator (`34 Hz` floor), 2x oversampled body + asymmetric `fastTanh` drive, 3 kHz HP click transient, 12 kHz output LP. Triggers both Bass sidechain duckers (`SC_BASS1`, `SC_BASS2`) and the Master FX ducking envelope.
2. **SNARE (`SnareVoice`):** Pitched body oscillator with attack sweep, 14 ms time-based HP snap transient, band-passed noise (2-10 kHz) with deterministic seed rotation, 1.8 ms retrigger de-click, `fastTanh` saturation, 14 kHz LP.
3. **HATS (`HatsVoice`):** 6 band-limited (polyBLEP + Nyquist guard) TR-808 inharmonic square partials (`1.0, 1.4471, 1.6818, 1.9265, 2.5028, 3.7594`), dual ring/body envelopes, 6-16 kHz noise layer, tone-tracked 12 dB/oct resonant HPF.
4. **TOM (`TomVoice`):** Dual-stage pitch sweep (15 ms + 60 ms), 1.5 kHz HP click + 2nd-harmonic punch transient, 8 kHz analog LP body, `fastTanh` saturation.
5. **PERC 1 (`Perc1Voice`):** Dual inharmonic FM/ring-mod sine oscillators with 8 ms attack pitch sweep, 800 Hz-12 kHz bandpass, 2x oversampled `fastTanh` drive. Tapped into `SpiralFx`.
6. **PERC 2 (`Perc2Voice`):** Dual-stage pitch sweep (8 ms + 40 ms), 1-8 kHz band-passed noise with faster noise decay envelope, 10 kHz LP tonal body. Tapped into `SpiralFx`.
7. **BASS 1 (`BassVoice` - Offbeat 303):** 4x oversampled ZDF 18 dB/oct diode ladder with 96-tap windowed-sinc FIR decimator, saw+sub oscillator mix, sub-bass resonance compensation, accent resonance envelope, kick sidechain (`SC_BASS1`).
8. **BASS 2 (`BassVoice` - Acid 303):** 4x oversampled ZDF diode ladder with 2-pole 135 Hz HPF for screaming acid cuts, asymmetric square shaper, capacitor charge accumulation on legato, asymmetric slide portamento, fixed component-tolerance seed for bit-identical renders, kick sidechain (`SC_BASS2`).

---

# 5. Sequencer, Polyrhythms, Scenes & Modulation

## 5.1 Step Sequencer & Polyrhythms

- **Lengths (`1..64` steps):** Independent per channel. Click `LEN` for `1B / 2B / 3B / 4B`, or use mouse wheel / `Shift+Click` / `Alt+Click` for odd polyrhythmic lengths (`11S`, `13S`, `15S`, etc.).
- **Swipe-to-Paint:** Left-drag toggles steps ON/OFF, right-drag erases, `Shift + Left-Drag` vertically paints per-step velocity (`1..127`).
- **Per-Step Lanes (in `SEQ` / `SEQ PRO`):** Velocity (`1..127`), Probability (`0..100%`), Micro-Timing (`-50..+50%` of a 16th-note step), and 303 attributes (`SLD`, `ACC`, `OCT+`, `OCT-`, and semitone offset `-24..+24`).
- **Quick-Jam Slots (`1 | 2 | 3 | 4`):** Per-channel pattern presets owned by the processor (persisted across editor close/reopen, DAW projects, and `.osb` files). Click loads slot; `Shift+Click` saves current channel pattern as custom; `Alt+Click` generates a variation.

## 5.2 Acid Scale Lock

Constrains `RND` and `ACID` bass randomizers to underground intervals (semitones from root):

| Scale | Semitone Offsets |
|-------|------------------|
| `PHR23` | `0, 1, 3, 5, 7, 8, 10, 12` |
| `DMIN` | `0, 2, 3, 5, 7, 10, 12` |
| `HYP2` | `0, 1, 12` |
| `DIM` | `0, 3, 6, 9, 12` |

## 5.3 Scenes (`A..D`), Quantization, `REVERT`, `FILL` & `AUTO`

- **Quantize (`QNT`):** `1B` (bar boundary), `1/4` (beat boundary), or `OFF` (immediate). Applies to Mute toggles, Scene switches, and `REVERT`.
- **Scenes (`A / B / C / D`):** `Shift+Click` captures both all 8 sequencer tracks and all APVTS knob positions (`sceneParams`). Clicking a scene queues a quantized switch.
- **Snap-Back (`REVERT` / `V` / `Alt+Scene`):** Restores the active scene's saved patterns and knob values on the next quantized boundary.
- **1-Bar Fill (`FILL` / `F` / MIDI Ch16 Note 56):** Captures `preFillSnapshot`, plays a 1-bar fill pattern on the next bar, and restores the original pattern on the following bar.
- **Factory Presets (5):** `Detroit Techno`, `Acid House`, `UK Garage`, `Industrial`, `Minimal`.

## 5.4 Beat-Synced LFO Bank (`BeatLfoBank`)

8 independent per-channel LFOs phase-locked to PPQ (`1/2B` to `32B`), hard-capped to `50%` parameter depth so modulation stays musical.

- **Rates:** `1/2B`, `1B`, `2B`, `4B`, `8B`, `16B`, `32B`
- **Waveforms:** `SIN`, `TRI`, `UP`, `DN`

| Ch | Channel | Primary Target | Secondary Target |
|----|---------|----------------|------------------|
| 1 | **Kick** | `TUNE` | `DECAY` |
| 2 | **Snare** | `TUNE` | `SNAP` |
| 3 | **Hats** | `DECAY` | `TONE` |
| 4 | **Tom** | `TUNE` | `DECAY` |
| 5 | **Perc1** | `TUNE` | `DRIVE` |
| 6 | **Perc2** | `TUNE` | `PITCH` |
| 7 | **Bass1** | `CUTOFF` | `RES` |
| 8 | **Bass2** | `CUTOFF` | `RES` |

---

# 6. Dual Sampler A/B, SpiralFx, Chaosillator & Master Chain

- **Dual Sampler A & B (`ChaosSampleBus`):** Two independent sample buses selectable via `[A | B]` in `SMPL` and `SAMPLER PRO`.
  - **Banks:** `WHISTLE_98`, `SIREN_23`, `RADIO_VOX`, `ACID_GLITCH`, `IND_CLANG`, `LASER_8B`, `TRAIN_HRN`, `METAL_SCRP`, `CUSTOM_WAV`
  - **Loop Modes:** `LOOP`, `LOOP 1/4`, `LOOP 1/2`, `LOOP 1B`, `LOOP 2B`
  - **Custom Samples:** Load any WAV/AIFF (up to 8 s) via `DROP WAV` or drag-and-drop anywhere on the plugin window. Decoded off-thread and swapped lock-free; file paths persist in DAW state and `.osb` presets.
  - **Processing:** 24 dB/oct 400 Hz HPF + megaphone resonant bandpass, Akai S950 SR reducer/grit + 13.5 kHz analog LP, Euclidean 1/16 auto-gate, click-to-slice start point, reverse, momentary 1/16 stutter, and kick ducking.
- **SpiralFx (`SPIRAL` + `DRV`):** Beat-synced Jet Flanger + 3/16 gated decaying dub delay + overdrive fed exclusively by `PERC1`, `PERC2`, `SAMPLER A`, and `SAMPLER B`. Click = 2-beat throw; `Shift+Click` = latch.
- **Chaosillator X-Y Pad:**
  - **Modes:** `FILT`, `DUB`, `CRUSH`, `GATE`
  - **Exclusive Targets:** `MASTER`, `DRUMS`, `BASS`, `CHAOS`, `KICK`, `SNARE`, `HATS`, `TOM`, `PERC1`, `PERC2`, `BASS1`, `BASS2`
  - Supports momentary touch or `HOLD` latch with 10 ms anti-click ramps.

---

# 7. MIDI Implementation & Hardware Controller Presets

## 7.1 Incoming Note Map

| Target | MIDI Channel | Note Numbers |
|--------|--------------|--------------|
| Drums (`Kick`, `Snare`, `Hats`, `Tom`, `Perc1`, `Perc2`) | Any channel except `1`, `2`, `16` | `36`, `38`, `42`, `45`, `48`, `50` |
| `Bass1` (Offbeat 303) | Channel `1` | `0..127` |
| `Bass2` (Acid 303) | Channel `2` | `0..127` |

## 7.2 Channel 16 Live Performance Control

| MIDI Ch 16 Note | Action |
|-----------------|--------|
| `36..43` | Toggle Mute for Channels `1..8` (`Kick..Bass2`) |
| `44..51` | Toggle Solo for Channels `1..8` (`Kick..Bass2`) |
| `52..55` | Queue Scene `A..D` |
| `56` | Toggle 1-bar Fill (captures `preFillSnapshot` and triggers on `currentBar + 1`) |
| `57` | Toggle Internal Play / Stop |

## 7.3 Built-In MIDI Controller CC Presets

Right-click the **`MIDI`** button in the top bar to load a controller preset in 1 click (mappings persist in DAW state and flush at 60 Hz even with the editor closed). Ready-to-use Ableton Live (`UserConfiguration.txt`) and generic CSV/JSON maps live in `daw-templates/`.

### Standard / Generic 16-Knob

| CC | Parameter ID | CC | Parameter ID |
|----|--------------|----|--------------|
| CC 102 | `vol_0` | CC 23 | `bass1_reso` |
| CC 103 | `vol_1` | CC 24 | `bass1_envmod` |
| CC 104 | `vol_2` | CC 25 | `bass1_decay` |
| CC 105 | `vol_3` | CC 26 | `bass1_accent` |
| CC 106 | `vol_4` | CC 27 | `bass2_cutoff` |
| CC 107 | `vol_5` | CC 28 | `bass2_reso` |
| CC 108 | `vol_6` | CC 29 | `bass2_envmod` |
| CC 109 | `vol_7` | CC 30 | `bass2_decay` |
| CC 14 | `kick_tune` | CC 31 | `bass2_accent` |
| CC 15 | `kick_decay` | CC 40 | `master_drive` |
| CC 16 | `kick_punch` | CC 41 | `comp_amount` |
| CC 17 | `kick_drive` | CC 42 | `dj_filter` |
| CC 18 | `kick_pitchenv` | CC 43 | `delay_mix` |
| CC 19 | `kick_sub` | CC 44 | `delay_fb` |
| CC 20 | `snare_tune` | CC 45 | `reverb_mix` |
| CC 21 | `snare_snap` | CC 46 | `reverb_size` |
| CC 22 | `bass1_cutoff` | CC 47 | `master_vol` |

### Novation LaunchControl XL

| CC | Parameter ID | CC | Parameter ID |
|----|--------------|----|--------------|
| CC 77 | `vol_0` | CC 29 | `bass1_cutoff` |
| CC 78 | `vol_1` | CC 30 | `bass1_reso` |
| CC 79 | `vol_2` | CC 31 | `bass1_envmod` |
| CC 80 | `vol_3` | CC 32 | `bass1_decay` |
| CC 81 | `vol_4` | CC 33 | `bass2_cutoff` |
| CC 82 | `vol_5` | CC 34 | `bass2_reso` |
| CC 83 | `vol_6` | CC 35 | `bass2_envmod` |
| CC 84 | `vol_7` | CC 36 | `bass2_decay` |
| CC 13 | `kick_tune` | CC 49 | `master_drive` |
| CC 14 | `kick_decay` | CC 50 | `comp_amount` |
| CC 15 | `kick_punch` | CC 51 | `dj_filter` |
| CC 16 | `kick_drive` | CC 52 | `delay_mix` |
| CC 17 | `snare_tune` | CC 53 | `delay_fb` |
| CC 18 | `snare_snap` | CC 54 | `reverb_mix` |
| CC 19 | `hats_decay` | CC 55 | `chaos_grit` |
| CC 20 | `hats_tone` | CC 56 | `master_vol` |

### Akai MidiMix

| CC | Parameter ID | CC | Parameter ID |
|----|--------------|----|--------------|
| CC 19 | `vol_0` | CC 17 | `kick_punch` |
| CC 23 | `vol_1` | CC 21 | `kick_sub` |
| CC 27 | `vol_2` | CC 25 | `hats_decay` |
| CC 31 | `vol_3` | CC 29 | `hats_tone` |
| CC 49 | `vol_4` | CC 47 | `bass1_envmod` |
| CC 53 | `vol_5` | CC 51 | `bass1_decay` |
| CC 57 | `vol_6` | CC 55 | `bass2_envmod` |
| CC 61 | `vol_7` | CC 59 | `bass2_decay` |
| CC 62 | `master_vol` | CC 18 | `master_drive` |
| CC 16 | `kick_tune` | CC 22 | `comp_amount` |
| CC 20 | `kick_decay` | CC 26 | `dj_filter` |
| CC 24 | `kick_drive` | CC 30 | `delay_mix` |
| CC 28 | `snare_snap` | CC 48 | `delay_fb` |
| CC 46 | `bass1_cutoff` | CC 52 | `reverb_mix` |
| CC 50 | `bass1_reso` | CC 56 | `chaos_vol` |
| CC 54 | `bass2_cutoff` | CC 60 | `chaos_b_vol` |
| CC 58 | `bass2_reso` | | |

### Live 303 + Master

| CC | Parameter ID | CC | Parameter ID |
|----|--------------|----|--------------|
| CC 70 | `bass1_cutoff` | CC 78 | `kick_tune` |
| CC 71 | `bass1_reso` | CC 79 | `kick_drive` |
| CC 72 | `bass1_envmod` | CC 80 | `master_drive` |
| CC 73 | `bass1_decay` | CC 81 | `comp_amount` |
| CC 74 | `bass2_cutoff` | CC 82 | `dj_filter` |
| CC 75 | `bass2_reso` | CC 83 | `delay_mix` |
| CC 76 | `bass2_envmod` | CC 84 | `reverb_mix` |
| CC 77 | `bass2_decay` | CC 85 | `master_vol` |


---

# 8. Export, User Presets & Keyboard Shortcuts

## 8.1 Direct DAW Drag & Drop & Stems

- **Left-drag `WAV>`:** Renders a seamless 2-pass, 4-bar, 24-bit stereo WAV **1:1 through the full Master FX, Dual Sampler A/B, SpiralFx, and BeatLFO chain**.
- **Right-click `WAV>`:** Exports 24-bit 4-bar stereo stems into a chosen folder: `01_KICK..08_BASS2` plus `09_SAMPLER_A` and `10_SAMPLER_B` whenever active.
- **Left-drag `MID>`:** Exports a 4-bar Standard MIDI File (Drums Ch 10, Bass1 Ch 1, Bass2 Ch 2) including global `SWING`, per-step micro-timing, and 303 slide/accent/octave attributes.

## 8.2 User Presets (`.osb`)

Open **`INIT`** to save or load complete `.osb` snapshots (including APVTS knobs, 8-track sequencer, 4 scenes + scene knobs, 8 BeatLFOs, custom Quick-Jam slots, MIDI CC mappings, Chaosillator state, and custom Sampler WAV paths). Files saved in `~/Documents/OldSchoolBox/Presets/` are listed directly inside the `INIT` menu for 1-click recall.

## 8.3 QWERTY Shortcuts

| Key | Action |
|-----|--------|
| `Space` | Internal Play / Stop |
| `1` .. `8` | Quantized Mute toggle for Channels 1..8 |
| `Q / W / E / R` | Queue Scene `A / B / C / D` |
| `F` | Arm 1-bar Fill on next bar |
| `V` | Quantized Snap-Back `REVERT` |
| `C` | Toggle Sampler A (`CHAOS`) |
| `K` | Toggle `KILL SUB` |
| `T` | Tap Tempo (4-tap rolling average, Standalone / host stopped) |
| `[` / `]` | Rotate selected channel pattern Left / Right by 1 step |
| `Up / Down` | Selected channel volume +/-2% (`Shift`: +/-8%) |
| `Tab` / `Esc` | Open / close `PRO HUD` overlay |
| `Cmd/Ctrl + Z` | Undo sequencer edit (`Shift + Cmd/Ctrl + Z`: Redo) |

---

# 9. Complete APVTS Parameter Reference (91 Parameters)

### Mixer (Channels 1-8)

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Kick Volume | `vol_0` | Float | 0.0 .. 1.0 | `0.8` |
| Snare Volume | `vol_1` | Float | 0.0 .. 1.0 | `0.8` |
| Hats Volume | `vol_2` | Float | 0.0 .. 1.0 | `0.8` |
| Tom Volume | `vol_3` | Float | 0.0 .. 1.0 | `0.8` |
| Perc1 Volume | `vol_4` | Float | 0.0 .. 1.0 | `0.8` |
| Perc2 Volume | `vol_5` | Float | 0.0 .. 1.0 | `0.8` |
| Bass1 Volume | `vol_6` | Float | 0.0 .. 1.0 | `0.8` |
| Bass2 Volume | `vol_7` | Float | 0.0 .. 1.0 | `0.8` |
| Kick Pan | `pan_0` | Float | 0.0 (L) .. 0.5 (C) .. 1.0 (R) | `0.5` |
| Snare Pan | `pan_1` | Float | 0.0 (L) .. 0.5 (C) .. 1.0 (R) | `0.5` |
| Hats Pan | `pan_2` | Float | 0.0 (L) .. 0.5 (C) .. 1.0 (R) | `0.5` |
| Tom Pan | `pan_3` | Float | 0.0 (L) .. 0.5 (C) .. 1.0 (R) | `0.5` |
| Perc1 Pan | `pan_4` | Float | 0.0 (L) .. 0.5 (C) .. 1.0 (R) | `0.5` |
| Perc2 Pan | `pan_5` | Float | 0.0 (L) .. 0.5 (C) .. 1.0 (R) | `0.5` |
| Bass1 Pan | `pan_6` | Float | 0.0 (L) .. 0.5 (C) .. 1.0 (R) | `0.5` |
| Bass2 Pan | `pan_7` | Float | 0.0 (L) .. 0.5 (C) .. 1.0 (R) | `0.5` |

### Voice 1: Kick

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Kick Tune | `kick_tune` | Float | 40.0 .. 120.0 (step 0.1) | `60.0` |
| Kick Decay | `kick_decay` | Float | 0.05 .. 0.80 (step 0.001) | `0.45` |
| Kick Punch | `kick_punch` | Float | 0.0 .. 1.0 (step 0.01) | `0.40` |
| Kick PitchEnv | `kick_pitchenv` | Float | 0.0 .. 1.0 (step 0.01) | `0.80` |
| Kick Drive | `kick_drive` | Float | 0.0 .. 1.0 (step 0.01) | `0.30` |
| Kick Sub | `kick_sub` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| Kick Rumble | `kick_rumble` | Float | 0.0 .. 1.0 (step 0.01) | `0.00` |

### Voice 2: Snare

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Snare Tune | `snare_tune` | Float | 100.0 .. 400.0 (step 1.0) | `185.0` |
| Snare Decay | `snare_decay` | Float | 0.04 .. 0.40 (step 0.001) | `0.18` |
| Snare Snap | `snare_snap` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| Snare Noise | `snare_noise` | Float | 0.0 .. 1.0 (step 0.01) | `0.60` |

### Voice 3: Hats

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Hats Decay | `hats_decay` | Float | 0.01 .. 0.50 (step 0.001) | `0.08` |
| Hats Tone | `hats_tone` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| Hats Body | `hats_body` | Float | 0.0 .. 1.0 (step 0.01) | `0.30` |

### Voice 4: Tom

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Tom Tune | `tom_tune` | Float | 50.0 .. 200.0 (step 1.0) | `90.0` |
| Tom Decay | `tom_decay` | Float | 0.08 .. 0.60 (step 0.001) | `0.30` |
| Tom PitchEnv | `tom_pitchenv` | Float | 0.0 .. 1.0 (step 0.01) | `0.65` |
| Tom Attack | `tom_attack` | Float | 0.0 .. 1.0 (step 0.01) | `0.20` |

### Voice 5: Perc 1 (Metallic FM)

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Perc1 Tune | `perc1_tune` | Float | 200.0 .. 2000.0 (step 1.0) | `600.0` |
| Perc1 Decay | `perc1_decay` | Float | 0.02 .. 0.30 (step 0.001) | `0.10` |
| Perc1 Detune | `perc1_detune` | Float | 0.0 .. 1.0 (step 0.01) | `0.40` |
| Perc1 Drive | `perc1_drive` | Float | 0.0 .. 1.0 (step 0.01) | `0.30` |

### Voice 6: Perc 2 (Noise/Tone)

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Perc2 Tune | `perc2_tune` | Float | 100.0 .. 800.0 (step 1.0) | `350.0` |
| Perc2 Decay | `perc2_decay` | Float | 0.02 .. 0.35 (step 0.001) | `0.12` |
| Perc2 Noise | `perc2_noise` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| Perc2 Pitch | `perc2_pitch` | Float | 0.0 .. 1.0 (step 0.01) | `0.40` |

### Voice 7: Bass 1 (303 Offbeat)

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Bass1 Cutoff | `bass1_cutoff` | Log Hz | 20.0 .. 20000.0 Hz (log) | `450.0 Hz` |
| Bass1 Reso | `bass1_reso` | Float | 0.0 .. 1.0 (step 0.01) | `0.55` |
| Bass1 EnvMod | `bass1_envmod` | Float | 0.0 .. 1.0 (step 0.01) | `0.45` |
| Bass1 Decay | `bass1_decay` | Float | 0.01 .. 1.0 (step 0.001) | `0.22` |
| Bass1 Accent | `bass1_accent` | Float | 0.0 .. 1.0 (step 0.01) | `0.35` |

### Voice 8: Bass 2 (303 Acid)

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Bass2 Cutoff | `bass2_cutoff` | Log Hz | 20.0 .. 20000.0 Hz (log) | `400.0 Hz` |
| Bass2 Reso | `bass2_reso` | Float | 0.0 .. 1.0 (step 0.01) | `0.65` |
| Bass2 EnvMod | `bass2_envmod` | Float | 0.0 .. 1.0 (step 0.01) | `0.55` |
| Bass2 Decay | `bass2_decay` | Float | 0.01 .. 1.0 (step 0.001) | `0.20` |
| Bass2 Accent | `bass2_accent` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |

### Sidechain (Kick -> Bass)

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| SC Bass1 Amt | `sc_bass1` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| SC Bass2 Amt | `sc_bass2` | Float | 0.0 .. 1.0 (step 0.01) | `0.30` |
| SC Release | `sc_release` | Float | 0.01 .. 0.5 (step 0.001) | `0.15` |

### Global & Timing

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Swing | `swing` | Float | 0.0 .. 1.0 (step 0.01) | `0.0` |
| MIDI Out | `midi_out` | Bool | Off / On | `Off` |

### Master Chain & Sound System FX

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Drive | `master_drive` | Float | 0.0 .. 1.0 (step 0.01) | `0.0` |
| Delay Time | `delay_time` | Float | 0.01 .. 2.0 (step 0.001) | `0.375` |
| Delay Feedback | `delay_fb` | Float | 0.0 .. 0.90 (step 0.01) | `0.40` |
| Delay Mix | `delay_mix` | Float | 0.0 .. 1.0 (step 0.01) | `0.0` |
| Delay Sync | `delay_sync` | Int | 0 .. 6 | `0` |
| Reverb Size | `reverb_size` | Float | 0.0 .. 1.0 (step 0.01) | `0.55` |
| Reverb Mix | `reverb_mix` | Float | 0.0 .. 1.0 (step 0.01) | `0.00` |
| Comp Amount | `comp_amount` | Float | 0.0 .. 1.0 (step 0.01) | `0.00` |
| Tight Bass | `tight` | Bool | Off / On | `Off` |
| Dub Throw | `dub_throw` | Bool | Off / On | `Off` |
| Spiral Drive | `spiral_drive` | Float | 0.0 .. 1.0 (step 0.01) | `0.35` |
| Mono <120Hz | `mono_sub` | Bool | Off / On | `On` |
| DJ Wash Filter | `dj_filter` | Float | -1.0 .. 1.0 (step 0.005) | `0.0` |
| Kill Low | `iso_kill_low` | Bool | Off / On | `Off` |
| Kill Mid | `iso_kill_mid` | Bool | Off / On | `Off` |
| Kill High | `iso_kill_high` | Bool | Off / On | `Off` |
| Master Volume | `master_vol` | Float | 0.0 .. 1.25 (step 0.005) | `1.0` |

### AUTO Mode (Heuristic Evolution)

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Auto Mode | `auto_enable` | Bool | Off / On | `Off` |
| Auto Mutation | `auto_mutation` | Float | 0.0 .. 1.0 (step 0.01) | `0.40` |
| Auto Drift | `auto_drift` | Float | 0.0 .. 1.0 (step 0.01) | `0.35` |

### Sampler A (Underground Sample Bus A)

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Chaos Bus | `chaos_enable` | Bool | Off / On | `Off` |
| Chaos Bank | `chaos_bank` | Int | 0 .. 8 | `0` |
| Chaos Density | `chaos_density` | Float | 0.0 .. 1.0 (step 0.01) | `0.45` |
| Chaos Gate | `chaos_gate` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| Chaos Grit | `chaos_grit` | Float | 0.0 .. 1.0 (step 0.01) | `0.45` |
| Chaos Pitch | `chaos_pitch` | Float | 0.0 .. 1.0 (step 0.01) | `0.40` |
| Chaos Volume | `chaos_vol` | Float | 0.0 .. 1.0 (step 0.01) | `0.65` |

### Sampler B (Underground Sample Bus B)

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Sampler B Bus | `chaos_b_enable` | Bool | Off / On | `Off` |
| Sampler B Bank | `chaos_b_bank` | Int | 0 .. 8 | `1` |
| Sampler B Density | `chaos_b_density` | Float | 0.0 .. 1.0 (step 0.01) | `0.40` |
| Sampler B Gate | `chaos_b_gate` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| Sampler B Grit | `chaos_b_grit` | Float | 0.0 .. 1.0 (step 0.01) | `0.35` |
| Sampler B Pitch | `chaos_b_pitch` | Float | 0.0 .. 1.0 (step 0.01) | `0.45` |
| Sampler B Volume | `chaos_b_vol` | Float | 0.0 .. 1.0 (step 0.01) | `0.65` |

