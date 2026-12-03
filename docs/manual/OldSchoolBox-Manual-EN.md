---
title: "OldSchoolBox MKII"
subtitle: "8-Channel Procedural Acid & Free Tekno Groovebox - Reference Manual"
version: "0.9.2"
author: "Fabrizio Salmi (fabrizio.salmi@gmail.com)"
date: "2026-12-02"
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
| Version | `v0.9.2 MKII` |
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
[8 Synthesized Voices: KICK, SNARE, HATS, TOM, PERC 1, PERC 2, BASS, ACID]
  -> 8x2 Per-Channel Header Insert FX (RT-safe, 5 ms anti-click, natural delay/reverb tails)
  -> Per-voice Volume & Equal-Power Pan (-3 dB law) + 5 ms click-free Mute/Solo ramp
  -> Per-voice Mono Crossover (< 300 Hz, or < 150 Hz in TIGHT mode)
  -> Optional Per-Voice Aux Stereo Outputs (Buses 1..8) + Sum to Main Stereo Bus
  -> Master Drive ("Mackie 1202 Redline", 1st-order ADAA ln(cosh(x)) asymmetric saturation)
  -> Dual 4x16 Pad-Sequenced Sampler A & B (8 Tekno DNA banks + custom WAV/AIFF <= 8 s, kick-ducked)
  -> SpiralFx (4-pt Hermite Jet Flanger + 3/16 gated decaying dub delay + fastTanh drive from Perc1/Perc2/Samplers)
  -> Master Delay (4-pt Hermite cubic tape delay, free or BPM-synced, 300 Hz HPF, 6 kHz LP, DUB THROW)
  -> Master Reverb (Dattorro 1997 modulated figure-8 plate tank, 160 Hz input HPF, 250 Hz wet HPF, kick-ducked)
  -> Master 8 Hz DC Blocker -> Glue Compressor (65 Hz SC HPF, RMS+Peak detector)
  -> LR4 (24 dB/oct) M/S Mono-Maker (Side HPF @ 120 Hz) + TIGHT 40 Hz low-cut
  -> Chaosillator X-Y Pad (dual parallel LP+HP SVF, 4-pt Hermite Dub, continuous Crush, 2x OS Gate; MASTER or exclusive channel/group routing)
  -> 3-Band LR4 DJ Isolator (LOW <250 Hz / MID 250..2500 Hz / HIGH >2500 Hz)
  -> Bipolar DJ WASH Filter (SVF LP <-> Bypass <-> HP) + Momentary KILL SUB (24 dB/oct HPF @ 120 Hz)
  -> Master Output Fader (OUT, 0..1.25) -> C1 Soft-Knee Dual-Release True-Peak Limiter (-0.3 dBTP)
  -> Output Analyzer (L/R Peak+RMS meters, GR meter, phase-locked CRT oscilloscope, 8-band spectrum)
```

---

# 2. Installation & First Launch

## 2.1 macOS (Universal: Apple Silicon & Intel)

1. Download `OldSchoolBox-v0.9.2-macOS-universal.dmg` (or `.zip`) from GitHub Releases.
2. Open the DMG and drag `OldSchoolBox.app` into `/Applications`.
3. Copy `Plugins/OldSchoolBox.vst3` to `~/Library/Audio/Plug-Ins/VST3/`.
4. Copy `Plugins/OldSchoolBox.component` to `~/Library/Audio/Plug-Ins/Components/`.
5. Rescan plugins in your DAW. You can verify the Audio Unit installation in Terminal with `auval -v aumu Osb0 Fblb`.

## 2.2 Windows (x64 & ARM64)

1. Extract `OldSchoolBox-v0.9.2-Windows-x64.zip` (or `ARM64.zip`). The MSVC runtime is statically linked (no redistributable required).
2. Run `OldSchoolBox.exe` for Standalone operation.
3. Copy `OldSchoolBox.vst3` into `C:\Program Files\Common Files\VST3\`.

## 2.3 Linux (x86_64 & arm64)

1. Extract `OldSchoolBox-v0.9.2-Linux-x86_64.tar.gz` (or `arm64.tar.gz`).
2. Run `./OldSchoolBox` for Standalone operation.
3. Copy `OldSchoolBox.vst3` into `~/.vst3/`.

## 2.4 Startup State

By default, OldSchoolBox opens at **160 BPM with Kick soloed** for immediate soundcheck. When loaded inside a DAW, tempo and transport follow `AudioPlayHead`; when stopped or in Standalone, use `PLAY` (`Space`) and tap tempo (`T`).

---

# 3. Hardware Interface & Ergonomics

## 3.1 Layout Zones

- **Studio Minimal Top Bar:** `OLDSCHOOLBOX` + clickable version badge, `PRESET` (12 Factory Presets + `.osb` User Presets), Undo/Redo (`[↺ ↻]`), centered Telemetry / Hover Hint Bar (`48.0 kHz` / live control description), unified `EXPORT>` (left-drag 4-bar WAV, click menu for WAV Loop / MIDI Clip / All Stems), auto-collapsing `AUTO` (`MUT`/`DRF` appear only when active), Settings Gear (`[⚙]` for 18 Themes + `.osbtheme`, 3 Knob Styles, 5 Visual FX modes, Zoom `65%..200%`, 11 MIDI CC Presets, MIDI In/Out, `PRO HUD`), and Help (`?`).
- **8 Channel Strips (4 Left + 4 Right):** Left column holds `KICK`, `SNARE`, `HATS`, `TOM`; right column holds `PERC 1`, `PERC 2`, `BASS`, `ACID`. Each strip contains a vertical Volume fader, optical Peak-Hold meter, `M` (Mute), `S` (Solo), 2 icon-only header Insert FX toggles (`FX1` / `FX2`) before `LFO`, `FLIP` (Face A synth knobs / Face B Pan & secondary parameters), 4 Quick-Jam slots (`1 | 2 | 3 | 4`), and 4 main rotary knobs.
- **Center Command Core (1U Status + 3U Screen):** Transport (`PLAY/STOP`, BPM, `QNT: 1B / 1/4 / OFF`, Scenes `A / B / C / D`, `REVERT`, `FILL`) and switchable screens: `SEQ`, `MATRIX`, `MIX`, `LFO`, `SMPL` (4x16 Pad-Sequenced Sampler A/B), `CHAOS` (X-Y pad), and `SCOPE`.
- **Bottom Bar (3x416 px Symmetric Bays):** `SAMPLER A` (left), `MASTER` FX + `OUT` fader + GR/L/R meters (center), `SAMPLER B` (right).
- **PRO HUD Overlay (`Tab` / Gear menu):** Resizable 3-tab cockpit (`SEQ PRO` 64-step lane editor, `SAMPLER PRO` full-width CRT waveform & Euclidean gate, `CHAOS X-Y` pad).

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
| Click Gear (`[⚙]`) | Open Themes (18), Visual FX (6), Zoom, MIDI CC Presets (10), MIDI Out, Pro HUD |

## 3.3 Hardware Themes (18 Skins + Custom `.osbtheme`), 3 Knob Styles & Visual FX (5 Modes)

Available built-in themes: `OBSIDIAN`, `TR-909`, `ACID 303`, `CRT-98`, `SPIRAL`, `PIANO LED`, `PORCELAIN`, `GAMEBOY`, `MIAMI 84`, `AMBER 82`, `TOXIC BIO`, `SAKURA`, `GOLD MK2`, `TEKNIVAL 23`, `ELECTRIBE EMX`, `MACKIE 1202`, `ACID PHOSPHOR`, `RUST BUNKER`. Custom JSON themes (`.osbtheme`) can be imported, exported, or placed in `~/Documents/OldSchoolBox/Themes/` via the Settings Gear (`[⚙]`). Each plugin instance stores its own theme and knob style independently and persists them in DAW project XML and `.osb` presets.

**Knob Styles (independent of Theme):** `CLASSIC (NOTCH)` (satin-aluminum knurled), `METALLIC (DOT)` (CNC brushed bezel with recessed glowing dot), and `VINTAGE (FLUTED)` (6-lobed scalloped skirted knob with brushed silver cap).

Visual FX (`VIZ`) runs 100% on the UI thread at 60 FPS with zero audio-thread cost across 5 modes: `0. OFF` (default), `1. SUBTLE`, `2. RAVE`, `3. STROBE`, and `4. NEGATIVE KICK [CTRL]` (full-console photographic negative inversion on kick hits). Before switching away from `OFF` for the first time, OldSchoolBox displays a mandatory photosensitivity & visual comfort confirmation dialog with an explicit consent checkbox. Default **Theme**, **Knob Style**, **VIZ**, and **Window Zoom** (`65%..200%`) are saved globally to `OldSchoolBox/OldSchoolBox.settings` for new instances.

## 3.4 Per-Channel Header Insert FX (8x2 Icon Toggles)

Each channel strip header includes two icon-only Insert FX toggles immediately before `LFO`. Every FX uses 5 ms anti-click ramps, zero heap allocations, and preserves natural delay/reverb tails when bypassed:

| Ch | Channel | FX 1 (Left Icon) | FX 2 (Right Icon) |
|----|---------|------------------|-------------------|
| 1 | **KICK** | Hard Tekno Over-Clip (2x OS >85 Hz, sub intact) | Build-Up HPF 180 Hz (instant low-cut) |
| 2 | **SNARE** | Short Dub Plate / Room (0.55 s) | SP-1200 Crunch (10-bit / grit) |
| 3 | **HATS** | Stereo Beat Auto-Pan (L/R motion) | Metallic Phaser Sweep (2-bar) |
| 4 | **TOM** | Tribal Dub Delay 3/16 (BPM synced) | Analog Tape Drive (warm saturation) |
| 5 | **PERC 1** | Jet Flanger (beat-synced Hermite) | Dub Delay 2/3 Beat (BPM synced) |
| 6 | **PERC 2** | Jet Flanger (beat-synced Hermite) | Dub Delay 2/3 Beat (BPM synced) |
| 7 | **BASS** | RAT Acid Overdrive (2x OS diode clip) | Bass Filter HPF 135 Hz (kick clearance) |
| 8 | **ACID** | RAT Acid Overdrive (2x OS diode clip) | Bass Filter HPF 135 Hz (kick clearance) |

---

# 4. Sound Engine (8 Synthesized Voices)

1. **KICK (`KickVoice`):** Dual-stage pitch envelope (5 ms snap + 60 ms body), half-frequency sub oscillator (`34 Hz` floor), 2x oversampled body + asymmetric `fastTanh` drive, 3 kHz HP click transient, 12 kHz output LP. Triggers both Bass sidechain duckers (`SC_BASS1`, `SC_BASS2`) and the Master FX ducking envelope.
2. **SNARE (`SnareVoice`):** Pitched body oscillator with attack sweep, 14 ms time-based HP snap transient, band-passed noise (2-10 kHz) with deterministic seed rotation, 1.8 ms retrigger de-click, `fastTanh` saturation, 14 kHz LP.
3. **HATS (`HatsVoice`):** 6 band-limited (polyBLEP + Nyquist guard) TR-808 inharmonic square partials (`1.0, 1.4471, 1.6818, 1.9265, 2.5028, 3.7594`), dual ring/body envelopes, 6-16 kHz noise layer, tone-tracked 12 dB/oct resonant HPF.
4. **TOM (`TomVoice`):** Dual-stage pitch sweep (15 ms + 60 ms), 1.5 kHz HP click + 2nd-harmonic punch transient, 8 kHz analog LP body, `fastTanh` saturation.
5. **PERC 1 (`Perc1Voice`):** Dual inharmonic FM/ring-mod sine oscillators with 8 ms attack pitch sweep, 800 Hz-12 kHz bandpass, 2x oversampled `fastTanh` drive. Tapped into `SpiralFx`.
6. **PERC 2 (`Perc2Voice`):** Dual-stage pitch sweep (8 ms + 40 ms), 1-8 kHz band-passed noise with faster noise decay envelope, 10 kHz LP tonal body. Tapped into `SpiralFx`.
7. **BASS (`BassVoice` - Offbeat 303):** 4x oversampled ZDF 18 dB/oct diode ladder with 96-tap windowed-sinc FIR decimator, 4x OS Devil Fish Filter-FM, saw+sub oscillator mix, sub-bass resonance compensation, accent resonance envelope, sample-rate-invariant 18 Hz DC blocker, kick sidechain (`SC_BASS1`).
8. **ACID (`BassVoice` - Acid 303):** 4x oversampled ZDF diode ladder with 2-pole 135 Hz HPF for screaming acid cuts, asymmetric square shaper, capacitor charge accumulation on legato, asymmetric slide portamento, fixed component-tolerance seed for bit-identical renders, sample-rate-invariant 18 Hz DC blocker, kick sidechain (`SC_BASS2`).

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
- **Factory Presets (12):** `SP23 Tribe 170`, `Mental Tekno 175`, `Acidcore 180`, `Hardtek 185`, `Tribecore 190`, `Jungletek / Raggatek`, `Teknival Dub Wall`, `Detroit Techno`, `Acid House`, `UK Garage`, `Industrial`, `Minimal`.

## 5.4 Beat-Synced LFO Bank (`BeatLfoBank`)

8 independent per-channel LFOs phase-locked to PPQ (`1/2B` to `32B`), hard-capped to `50%` parameter depth so modulation stays musical.

- **Rates:** `1/2B`, `1B`, `2B`, `4B`, `8B`, `16B`, `32B`
- **Waveforms:** `SIN`, `TRI`, `UP`, `DN`

| Ch | Channel | Primary Target | Secondary Target |
|----|---------|----------------|------------------|
| 1 | **KICK** | `TUNE` | `DECAY` |
| 2 | **SNARE** | `TUNE` | `SNAP` |
| 3 | **HATS** | `DECAY` | `TONE` |
| 4 | **TOM** | `TUNE` | `DECAY` |
| 5 | **PERC 1** | `TUNE` | `DRIVE` |
| 6 | **PERC 2** | `TUNE` | `PITCH` |
| 7 | **BASS** | `CUTOFF` | `RES` |
| 8 | **ACID** | `CUTOFF` | `RES` |

---

# 6. Dual Sampler A/B, SpiralFx, Chaosillator & Master Chain

- **Dual 4x16 Pad-Sequenced Sampler A & B (`ChaosSampleBus`):** Two independent 4-pad sample decks (`P1..P4`) selectable via `[A | B]` in `SMPL` and `SAMPLER PRO`, giving 8 sample sequencer lanes synced to the master clock.
  - **4x16 Pad Sequencer (`SMPL`):** Swipe-to-paint step toggles across `P1..P4`, compact 48 px waveform preview, right-click pad menu (Load WAV/AIFF, Trim/Slice, Reverse, Loop Mode, Clear). Patterns persist in DAW state (`sq0..sq3`) and `.osb` presets.
  - **Banks:** `WHISTLE_98`, `SIREN_23`, `RADIO_VOX`, `ACID_GLITCH`, `IND_CLANG`, `LASER_8B`, `TRAIN_HRN`, `METAL_SCRP`, `CUSTOM_WAV`
  - **Loop Modes:** `LOOP`, `LOOP 1/4`, `LOOP 1/2`, `LOOP 1B`, `LOOP 2B`
  - **Custom Samples:** Load any WAV/AIFF (up to 8 s) via pad right-click or drag-and-drop anywhere on the plugin window. Decoded off-thread and swapped lock-free; file paths persist in DAW state and `.osb` presets.
  - **Processing:** 4-pt Hermite interpolation with 1.5 ms click-free attack/loop fade-in, active per-pad stereo pan, 24 dB/oct 400 Hz HPF + megaphone resonant bandpass, continuous Akai S950 `GRIT` + 13.5 kHz analog LP, Euclidean 1/16 `GATE`, 1/16 `STUT`, live `PTCH` deck transpose (all active with or without `AUTO`), and kick ducking.
- **SpiralFx (`SPIRAL` + `DRV`):** Beat-synced Jet Flanger + 3/16 gated decaying dub delay + overdrive fed exclusively by `PERC1`, `PERC2`, `SAMPLER A`, and `SAMPLER B`. Click = 2-beat throw; `Shift+Click` = latch.
- **Chaosillator X-Y Pad:**
  - **Modes:** `FILT`, `DUB`, `CRUSH`, `GATE`
  - **Exclusive Targets:** `MASTER`, `DRUMS`, `303 GRP`, `CHAOS`, `KICK`, `SNARE`, `HATS`, `TOM`, `PERC1`, `PERC2`, `BASS`, `ACID`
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

| MIDI Ch 16 CC | Action (Gridlock Quantized Control) |
|---------------|-------------------------------------|
| `CC 110` | Absolute Mute Mask low nibble (`bits 0..3`: Channels `1..4`, `1` = muted), queued via `queueMuteGroup()` |
| `CC 111` | Absolute Mute Mask high nibble (`bits 4..7`: Channels `5..8`, `1` = muted), queued via `queueMuteGroup()` |
| `CC 112` | Set Quantize Division (`0` = `OFF`, `1` = `1/4B`, `2` = `1B`, `3` = `1/2B`) |

## 7.3 Standalone MIDI Input Selector & Activity LED

In Standalone mode, open the Settings Gear (`[⚙]`) under **MIDI & HARDWARE**:
- **MIDI Input Devices (`N active`):** lists all available CoreMIDI / OS MIDI input ports with live checkmarks; clicking a port toggles it immediately and persists the device setup.
- **Auto-Connect New MIDI Inputs:** enabled by default in Standalone. Polls every 500 ms so hot-plugged controllers or restarted virtual ports (such as `OldSchoolBox Webcam`) reconnect automatically. When a `Webcam` port connects and no CC mappings are active, OldSchoolBox automatically applies the `MidiCam DJ` preset.
- **Audio / MIDI Settings...:** opens the native JUCE audio/MIDI device selector dialog.
- **MIDI IN Activity LED:** a lock-free atomic counter (`midiInCount`) in `processBlock` pulses a green LED indicator on the `[⚙]` gear icon whenever incoming MIDI messages are received.

In AU/VST3 plugin builds, MIDI input is routed from the DAW host and displays `MIDI In: Routed from DAW Host`.

## 7.4 Built-In MIDI Controller CC Presets (11 Controllers)

Open the Settings Gear (`[⚙]`) in the top bar and choose **MIDI Controller CC Presets (`N mapped`)** to load any hardware mapping in 1 click (mappings persist in DAW state and flush at 60 Hz even with the editor closed). Ready-to-use Ableton Live (`UserConfiguration.txt`) and generic CSV/JSON maps live in `daw-templates/`.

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

### Live 303 + Master (Compact 16)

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

### Korg nanoKONTROL2

| CC | Parameter ID | CC | Parameter ID |
|----|--------------|----|--------------|
| CC 0 | `vol_0` | CC 16 | `kick_drive` |
| CC 1 | `vol_1` | CC 17 | `kick_rumble` |
| CC 2 | `vol_2` | CC 18 | `bass1_cutoff` |
| CC 3 | `vol_3` | CC 19 | `bass1_reso` |
| CC 4 | `vol_4` | CC 20 | `bass2_cutoff` |
| CC 5 | `vol_5` | CC 21 | `bass2_reso` |
| CC 6 | `vol_6` | CC 22 | `master_drive` |
| CC 7 | `vol_7` | CC 23 | `dj_filter` |

### Akai APC40 MKII

| CC | Parameter ID | CC | Parameter ID |
|----|--------------|----|--------------|
| CC 16 | `bass1_cutoff` | CC 49 | `kick_drive` |
| CC 17 | `bass1_reso` | CC 50 | `kick_rumble` |
| CC 18 | `bass1_envmod` | CC 51 | `master_drive` |
| CC 19 | `bass1_decay` | CC 52 | `comp_amount` |
| CC 20 | `bass2_cutoff` | CC 53 | `dj_filter` |
| CC 21 | `bass2_reso` | CC 54 | `delay_mix` |
| CC 22 | `bass2_envmod` | CC 55 | `reverb_mix` |
| CC 23 | `bass2_decay` | CC 14 | `master_vol` |
| CC 48 | `kick_tune` | CC 15 | `delay_fb` |

### Behringer BCR2000 (32-Rot Tekno)

| CC | Parameter ID | CC | Parameter ID |
|----|--------------|----|--------------|
| CC 81 | `vol_0` | CC 97 | `bass1_cutoff` |
| CC 82 | `vol_1` | CC 98 | `bass1_reso` |
| CC 83 | `vol_2` | CC 99 | `bass1_envmod` |
| CC 84 | `vol_3` | CC 100 | `bass1_decay` |
| CC 85 | `vol_4` | CC 101 | `bass2_cutoff` |
| CC 86 | `vol_5` | CC 102 | `bass2_reso` |
| CC 87 | `vol_6` | CC 103 | `bass2_envmod` |
| CC 88 | `vol_7` | CC 104 | `bass2_decay` |
| CC 89 | `kick_tune` | CC 105 | `master_drive` |
| CC 90 | `kick_decay` | CC 106 | `comp_amount` |
| CC 91 | `kick_punch` | CC 107 | `dj_filter` |
| CC 92 | `kick_drive` | CC 108 | `delay_mix` |
| CC 93 | `kick_rumble` | CC 109 | `delay_fb` |
| CC 94 | `snare_snap` | CC 110 | `reverb_mix` |
| CC 95 | `hats_decay` | CC 111 | `chaos_vol` |
| CC 96 | `perc1_drive` | CC 112 | `master_vol` |

### Allen & Heath Xone:K2

| CC | Parameter ID | CC | Parameter ID |
|----|--------------|----|--------------|
| CC 16 | `vol_0` | CC 8 | `bass1_cutoff` |
| CC 17 | `vol_1` | CC 9 | `bass1_reso` |
| CC 18 | `vol_6` | CC 10 | `bass2_cutoff` |
| CC 19 | `vol_7` | CC 11 | `bass2_reso` |
| CC 4 | `kick_drive` | CC 12 | `delay_mix` |
| CC 5 | `kick_rumble` | CC 13 | `delay_fb` |
| CC 6 | `master_drive` | CC 14 | `reverb_mix` |
| CC 7 | `dj_filter` | CC 15 | `master_vol` |

### Arturia BeatStep (16 Encoders)

| CC | Parameter ID | CC | Parameter ID |
|----|--------------|----|--------------|
| CC 10 | `kick_tune` | CC 114 | `bass1_envmod` |
| CC 74 | `kick_drive` | CC 18 | `bass2_cutoff` |
| CC 71 | `kick_rumble` | CC 19 | `bass2_reso` |
| CC 76 | `snare_snap` | CC 16 | `bass2_envmod` |
| CC 77 | `hats_decay` | CC 17 | `master_drive` |
| CC 93 | `perc1_drive` | CC 91 | `dj_filter` |
| CC 73 | `bass1_cutoff` | CC 79 | `delay_mix` |
| CC 75 | `bass1_reso` | CC 72 | `reverb_mix` |

### Faderfox EC4 / PC12

| CC | Parameter ID | CC | Parameter ID |
|----|--------------|----|--------------|
| CC 0 | `kick_tune` | CC 8 | `bass2_cutoff` |
| CC 1 | `kick_decay` | CC 9 | `bass2_reso` |
| CC 2 | `kick_drive` | CC 10 | `bass2_envmod` |
| CC 3 | `kick_rumble` | CC 11 | `bass2_decay` |
| CC 4 | `bass1_cutoff` | CC 12 | `master_drive` |
| CC 5 | `bass1_reso` | CC 13 | `dj_filter` |
| CC 6 | `bass1_envmod` | CC 14 | `delay_mix` |
| CC 7 | `bass1_decay` | CC 15 | `reverb_mix` |

### MidiCam DJ (Webcam Air Controller)

Superset of `Standard / Generic 16-Knob` adding direct live mappings for `kick_rumble`, `dub_throw`, 3-band DJ Isolator kills, and Dual Sampler A/B levels.

| CC | Parameter ID | CC | Parameter ID |
|----|--------------|----|--------------|
| CC 102 | `vol_0` | CC 26 | `bass1_accent` |
| CC 103 | `vol_1` | CC 27 | `bass2_cutoff` |
| CC 104 | `vol_2` | CC 28 | `bass2_reso` |
| CC 105 | `vol_3` | CC 29 | `bass2_envmod` |
| CC 106 | `vol_4` | CC 30 | `bass2_decay` |
| CC 107 | `vol_5` | CC 31 | `bass2_accent` |
| CC 108 | `vol_6` | CC 40 | `master_drive` |
| CC 109 | `vol_7` | CC 41 | `comp_amount` |
| CC 14 | `kick_tune` | CC 42 | `dj_filter` |
| CC 15 | `kick_decay` | CC 43 | `delay_mix` |
| CC 16 | `kick_punch` | CC 44 | `delay_fb` |
| CC 17 | `kick_drive` | CC 45 | `reverb_mix` |
| CC 18 | `kick_pitchenv` | CC 46 | `reverb_size` |
| CC 19 | `kick_rumble` | CC 47 | `master_vol` |
| CC 22 | `bass1_cutoff` | CC 48 | `dub_throw` |
| CC 23 | `bass1_reso` | CC 49 | `iso_kill_low` |
| CC 24 | `bass1_envmod` | CC 50 | `iso_kill_mid` |
| CC 25 | `bass1_decay` | CC 51 | `iso_kill_high` |
| CC 56 | `chaos_vol` | CC 57 | `chaos_grit` |
| CC 58 | `chaos_b_vol` | | |


---

# 8. Export, User Presets & Keyboard Shortcuts

## 8.1 Direct DAW Drag & Drop & Stems (`EXPORT>`)

- **Left-drag `EXPORT>`:** Renders a seamless 2-pass, 4-bar, 24-bit stereo WAV **1:1 through the full Master FX, 8x2 Channel Insert FX, Dual Sampler A/B, SpiralFx, and BeatLFO chain**.
- **Click `EXPORT>`:** Opens the export menu for 4-bar WAV Loop, 4-bar Standard MIDI File (Drums Ch 10, `BASS` Ch 1, `ACID` Ch 2 with `SWING`, micro-timing, and 303 slide/accent/octave), or All 24-bit Stereo Stems (`01_KICK..08_BASS2` plus `09_SAMPLER_A` and `10_SAMPLER_B` whenever active).

## 8.2 User Presets (`.osb`)

Open **`PRESET`** in the top bar to load any of the 12 Factory Presets or save/load complete `.osb` snapshots (including APVTS knobs, 8-track sequencer, 8x2 Channel Insert FX, 4x16 Sampler A/B sequences, 4 scenes + scene knobs, 8 BeatLFOs, custom Quick-Jam slots, MIDI CC mappings, Chaosillator state, and custom Sampler WAV paths). Files saved in `~/Documents/OldSchoolBox/Presets/` are listed directly inside the `PRESET` menu for 1-click recall.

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

### Voice 1: KICK

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Kick Tune | `kick_tune` | Float | 40.0 .. 120.0 (step 0.1) | `60.0` |
| Kick Decay | `kick_decay` | Float | 0.05 .. 0.80 (step 0.001) | `0.45` |
| Kick Punch | `kick_punch` | Float | 0.0 .. 1.0 (step 0.01) | `0.40` |
| Kick PitchEnv | `kick_pitchenv` | Float | 0.0 .. 1.0 (step 0.01) | `0.80` |
| Kick Drive | `kick_drive` | Float | 0.0 .. 1.0 (step 0.01) | `0.30` |
| Kick Sub | `kick_sub` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| Kick Rumble | `kick_rumble` | Float | 0.0 .. 1.0 (step 0.01) | `0.00` |

### Voice 2: SNARE

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Snare Tune | `snare_tune` | Float | 100.0 .. 400.0 (step 1.0) | `185.0` |
| Snare Decay | `snare_decay` | Float | 0.04 .. 0.40 (step 0.001) | `0.18` |
| Snare Snap | `snare_snap` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| Snare Noise | `snare_noise` | Float | 0.0 .. 1.0 (step 0.01) | `0.60` |

### Voice 3: HATS

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Hats Decay | `hats_decay` | Float | 0.01 .. 0.50 (step 0.001) | `0.08` |
| Hats Tone | `hats_tone` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| Hats Body | `hats_body` | Float | 0.0 .. 1.0 (step 0.01) | `0.30` |

### Voice 4: TOM

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Tom Tune | `tom_tune` | Float | 50.0 .. 200.0 (step 1.0) | `90.0` |
| Tom Decay | `tom_decay` | Float | 0.08 .. 0.60 (step 0.001) | `0.30` |
| Tom PitchEnv | `tom_pitchenv` | Float | 0.0 .. 1.0 (step 0.01) | `0.65` |
| Tom Attack | `tom_attack` | Float | 0.0 .. 1.0 (step 0.01) | `0.20` |

### Voice 5: PERC 1 (Metallic FM)

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Perc1 Tune | `perc1_tune` | Float | 200.0 .. 2000.0 (step 1.0) | `600.0` |
| Perc1 Decay | `perc1_decay` | Float | 0.02 .. 0.30 (step 0.001) | `0.10` |
| Perc1 Detune | `perc1_detune` | Float | 0.0 .. 1.0 (step 0.01) | `0.40` |
| Perc1 Drive | `perc1_drive` | Float | 0.0 .. 1.0 (step 0.01) | `0.30` |

### Voice 6: PERC 2 (Noise/Tone)

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Perc2 Tune | `perc2_tune` | Float | 100.0 .. 800.0 (step 1.0) | `350.0` |
| Perc2 Decay | `perc2_decay` | Float | 0.02 .. 0.35 (step 0.001) | `0.12` |
| Perc2 Noise | `perc2_noise` | Float | 0.0 .. 1.0 (step 0.01) | `0.50` |
| Perc2 Pitch | `perc2_pitch` | Float | 0.0 .. 1.0 (step 0.01) | `0.40` |

### Voice 7: BASS (303 Offbeat)

| Parameter | APVTS ID | Type | Range | Default |
|-----------|----------|------|-------|---------|
| Bass1 Cutoff | `bass1_cutoff` | Log Hz | 20.0 .. 20000.0 Hz (log) | `450.0 Hz` |
| Bass1 Reso | `bass1_reso` | Float | 0.0 .. 1.0 (step 0.01) | `0.55` |
| Bass1 EnvMod | `bass1_envmod` | Float | 0.0 .. 1.0 (step 0.01) | `0.45` |
| Bass1 Decay | `bass1_decay` | Float | 0.01 .. 1.0 (step 0.001) | `0.22` |
| Bass1 Accent | `bass1_accent` | Float | 0.0 .. 1.0 (step 0.01) | `0.35` |

### Voice 8: ACID (303 Acid)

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

