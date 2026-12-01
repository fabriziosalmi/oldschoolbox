---
title: "OldSchoolBox MKII - User Manual"
subtitle: "8-Channel Procedural Acid & Free Tekno Groovebox (v0.8.5)"
author: "Fabrizio Salmi <fabrizio.salmi@gmail.com>"
date: "2026-12-01"
lang: en
---

# OldSchoolBox MKII - User Manual

**Version:** 0.8.5 MKII  
**Formats:** VST3, Audio Unit (AU, macOS), Standalone App  
**Platforms:** macOS Universal (arm64 + x86_64), Windows (x64 & ARM64, static runtime), Linux (x86_64 & arm64)  
**License:** MIT  
**Author:** Fabrizio Salmi (fabrizio.salmi@gmail.com)  
**Source & Releases:** https://github.com/fabriziosalmi/oldschoolbox

---

## 1. Overview & Signal Architecture

OldSchoolBox MKII is an 8-channel procedural Acid and Free Tekno groovebox paired with dual underground sample buses (`SAMPLER A` / `SAMPLER B`), a dedicated `SpiralFx` dub unit, a `Chaosillator` X-Y performance FX pad, a beat-synced per-channel LFO bank, and a full sound-system master chain. Every drum and bass voice is synthesized from scratch in real time.

### Multi-Output Bus Layout

- **Bus 0 (Main):** Stereo master output with full Master FX chain.
- **Buses 1 to 8 (Optional Aux Stereo Outs):** Individual pre-master stereo outputs for `Kick`, `Snare`, `Hats`, `Tom`, `Perc1`, `Perc2`, `Bass1`, and `Bass2` for separate DAW mixing.

### Signal Flow

```text
8x Synthesized Voices (Kick, Snare, Hats, Tom, Perc1, Perc2, Bass1, Bass2)
  -> Equal-power pan (-3 dB) + Mono crossover (< 300 Hz, or < 150 Hz in TIGHT)
  -> Optional per-voice aux stereo buses (1..8) + Sum to Main stereo bus
  -> Master Drive ("Mackie 1202 Redline", 2x oversampled saturation)
  -> Dual Sampler A & B (8 Tekno DNA banks + custom WAV/AIFF, kick-ducked)
  -> SpiralFx (Jet Flanger + 3/16 gated dub delay + drive from Perc1/Perc2/Samplers)
  -> Master Delay (4-pt Hermite stereo, BPM-synced or free, 300 Hz HPF, 6 kHz LP, DUB THROW)
  -> Master Reverb (Freeverb plate, 250 Hz wet HPF, kick-ducked)
  -> Master 8 Hz DC Blocker -> Glue Compressor (65 Hz SC HPF)
  -> LR4 M/S Mono-Maker (< 120 Hz Side HPF) + TIGHT 40 Hz low-cut
  -> Chaosillator X-Y FX (when routed to MASTER; or exclusive per-bus/channel)
  -> 3-Band LR4 DJ Isolator (LOW / MID / HIGH) + Bipolar WASH (LP/HP) + Momentary KILL SUB
  -> Master Output Fader (OUT) -> True-Peak Limiter (-0.3 dBTP ceiling)
  -> Output Analyzer (L/R Peak + RMS meter, CRT oscilloscope, 8-band spectrum)
```

---

## 2. Installation

### macOS (Universal: Apple Silicon & Intel)

1. Open `OldSchoolBox-v0.8.5-macOS-universal.dmg` (or extract the `.zip`).
2. Drag `OldSchoolBox.app` into `/Applications` for Standalone use.
3. Copy `Plugins/OldSchoolBox.vst3` to `~/Library/Audio/Plug-Ins/VST3/`.
4. Copy `Plugins/OldSchoolBox.component` to `~/Library/Audio/Plug-Ins/Components/`.
5. Rescan plugins in your DAW. (If macOS Gatekeeper warns on an ad-hoc signed build, right-click the app or run `xattr -cr` on the installed bundle.)

### Windows (x64 & ARM64)

1. Extract `OldSchoolBox-v0.8.5-Windows-x64.zip` (or `ARM64.zip`). No Visual C++ Redistributable is required (static MSVC runtime).
2. Run `OldSchoolBox.exe` for Standalone use.
3. Copy `OldSchoolBox.vst3` to `C:\Program Files\Common Files\VST3\`.

### Linux (x86_64 & arm64)

1. Extract `OldSchoolBox-v0.8.5-Linux-x86_64.tar.gz` (or `arm64.tar.gz`).
2. Run `./OldSchoolBox` for Standalone use.
3. Copy `OldSchoolBox.vst3` to `~/.vst3/`.

---

## 3. Startup State & Interface Layout

OldSchoolBox starts at **160 BPM with Kick soloed** for immediate live soundcheck.

- **Top Bar:** `PLAY/STOP`, BPM display, Quantize (`QNT: 1B / 1/4 / OFF`), Scenes `A / B / C / D`, `REVERT`, `FILL`, `UNDO`, `INIT` (Factory & `.osb` User Presets), `WAV>` / `MID>` direct DAW drag-and-drop, `MIDI` Out & controller presets, `PRO` HUD toggle, `THEME` (13 skins), `VIZ` (`OFF / SUB / RAVE`), and Help (`?`).
- **Left & Right Columns (8 Channel Strips):** Channels 1-4 on the left (`KICK`, `SNARE`, `HATS`, `TOM`), Channels 5-8 on the right (`PERC1`, `PERC2`, `BASS1`, `BASS2`). Each strip provides a vertical volume fader, optical peak-hold meter, `M` (Mute), `S` (Solo), `VAR` (Auto-Variation), `H` (Humanize), `LFO` toggle, `FLIP` (Face A synth knobs / Face B Pan & secondary params), 4 quick-jam preset slots (`1 | 2 | 3 | 4`), and 4 main rotary knobs.
- **Center Command Core (1U Status + 3U Screen):** Switchable via tabs between `SEQ`, `MATRIX`, `MIX`, `LFO`, `SMPL` (Sampler A/B), `CHAOS` (X-Y pad), and `SCOPE`.
- **Bottom Bar (3 Symmetric Bays):** `SAMPLER A` (left), `MASTER` FX + `OUT` fader + GR/L/R meters (center), `SAMPLER B` (right).
- **PRO HUD Overlay (`Tab` or `PRO`):** Full-window 3-tab cockpit (`SEQ PRO` with 64 steps and Velocity / Probability / Micro-Timing / Acid lanes; `SAMPLER PRO` with full-width waveform & Euclidean gate; `CHAOS X-Y` pad).

### Knob & UI Ergonomics

| Gesture | Action |
|---------|--------|
| Drag | Standard parameter edit |
| `Shift + Drag` | Fine surgical precision |
| `Alt + Drag` | Spring-Back tweaking (snaps back to starting value on release) |
| Double-click | Reset knob or fader to musical default |
| Mouse wheel | Micro-adjust value |
| `Right-Click` on knob | 1-Click MIDI CC Learn (`Shift + Right-Click` clears mapping) |
| `Shift + Click` on `THEME` | Open menu with all 13 hardware skins |

---

## 4. The 8 Synthesized Voices

| Ch | Voice | Core Parameters | Notes |
|----|-------|-----------------|-------|
| 1 | **KICK** | `TUNE`, `DECAY`, `PUNCH`, `PITCHENV`, `DRIVE`, `SUB` | Dual-stage pitch sweep, 34 Hz sub floor, 2x oversampled drive, triggers bass & FX sidechain. |
| 2 | **SNARE** | `TUNE`, `DECAY`, `SNAP`, `NOISE` | Pitched body + 14 ms high-passed transient snap, deterministic noise seed rotation, 1.8 ms retrigger de-click. |
| 3 | **HATS** | `DECAY`, `TONE`, `BODY` | 6 band-limited inharmonic TR-808 square partials kept below Nyquist + tone-tracked 12 dB/oct HPF. |
| 4 | **TOM** | `TUNE`, `DECAY`, `PITCHENV`, `ATTACK` | Dual-stage pitch sweep with layered punch transient and analog LP body. |
| 5 | **PERC1** | `TUNE`, `DECAY`, `DETUNE`, `DRIVE` | Dual inharmonic FM/ring-mod metallic percussion with 2x oversampled drive. Routed to SpiralFx send. |
| 6 | **PERC2** | `TUNE`, `DECAY`, `NOISE`, `PITCH` | Dual-stage tonal + band-passed noise percussion. Routed to SpiralFx send. |
| 7 | **BASS1** | `CUTOFF`, `RESO`, `ENVMOD`, `DECAY`, `ACCENT` | Round offbeat 303 diode ladder (4x oversampled) with sub mix and kick sidechain (`SC_BASS1`). |
| 8 | **BASS2** | `CUTOFF`, `RESO`, `ENVMOD`, `DECAY`, `ACCENT` | Screaming acid 303 diode ladder (4x oversampled + 135 Hz 2-pole HPF, capacitor accumulation, asymmetric slide, kick sidechain `SC_BASS2`). |

---

## 5. Sequencer, Polyrhythms, Scenes & Beat LFO

- **Per-Channel Step Length (`1..64` steps):** Use `1B..4B` or mouse wheel / `Shift+Click` / `Alt+Click` on `LEN` for odd polyrhythmic lengths (e.g. `11S`, `13S`, `15S`).
- **Swipe-to-Paint:** Left-drag paints steps ON/OFF, right-drag erases, `Shift + Left-Drag` vertically edits step velocity (`1..127`).
- **303 Step Attributes (Bass1 & Bass2):** Per-step `SLD` (Slide), `ACC` (Accent), `OCT+` (`Shift+Click` on ACC), `OCT-` (`Cmd/Ctrl+Click` on ACC), and semitone note offset (`-24..+24`).
- **Acid Scale Lock (`PHR23`, `DMIN`, `HYP2`, `DIM`):** Constrains `RND` and `ACID` bass randomizers to underground scales.
- **Quick-Jam Slots (`1 | 2 | 3 | 4`):** Click to load a per-channel groove, `Shift+Click` to save your current channel pattern into that slot (persisted in DAW state & `.osb`), `Alt+Click` to generate a variation.
- **Scenes (`A / B / C / D`) & `REVERT`:** `Shift+Click` saves both sequencer patterns and all synth/FX knob positions. Clicking a scene queues a quantized switch (`QNT: 1B / 1/4 / OFF`). `REVERT` (`V` or `Alt+Scene`) snaps patterns and knobs back at the next quantized boundary.
- **Auto-Variation (`VAR`) & `AUTO` Mode:** `VAR` cycles pattern variations over a 64-bar phrase; `AUTO` stochastically evolves patterns around a captured anchor (`MUTATION`, `DRIFT`).
- **Beat-Synced LFO Bank (`LFO`):** 8 independent per-channel LFOs phase-locked to host/internal PPQ (`1/2B` to `32B`, waveforms `SIN / TRI / UP / DN`, max 50% musical depth cap, 2 targets per channel).

---

## 6. Dual Sampler A/B, SpiralFx, Chaosillator & Master Chain

- **Dual Sampler A & B:** Each deck provides 8 built-in procedural Tekno DNA one-shots (`WHISTLE_98`, `SIREN_23`, `RADIO_VOX`, `ACID_GLITCH`, `IND_CLANG`, `LASER_8B`, `TRAIN_HRN`, `METAL_SCRP`) plus lock-free custom WAV/AIFF loading (up to 8 s via `DROP WAV` or drag-and-drop anywhere on the window). Includes Euclidean auto-gate, Akai S950 grit/SR reduction, click-to-slice start point, reverse, momentary 1/16 stutter, and kick ducking.
- **SpiralFx (`SPIRAL` + `DRV`):** Beat-synced Jet Flanger + 3/16 gated decaying dub delay + distortion fed exclusively from `PERC1`, `PERC2`, `SAMPLER A`, and `SAMPLER B`. Click triggers a 2-beat throw; `Shift+Click` latches.
- **Chaosillator X-Y Pad (`CHAOS`):** 4 modes (`FILT`, `DUB`, `CRUSH`, `GATE`) with exclusive routing (`MASTER`, `DRUMS`, `BASS`, `CHAOS`, or any single channel `KICK..BASS2`), 10 ms anti-click ramps, and `HOLD`.
- **Master Controls:** `DRIVE` (Mackie 1202 2x oversampled), `DELAY` (free or BPM-synced `1/4`..`1/32` + momentary `DUB` throw), `REVERB` (plate), `COMP` (bus glue with 65 Hz SC HPF), `MONO <120` (LR4 Side HPF), `TIGHT` (150 Hz mono fold + 40 Hz HPF + tighter drum decays), 3-band LR4 DJ Isolator (`LOW / MID / HIGH`), bipolar `WASH` filter, momentary `KILL SUB`, `OUT` fader, and `-0.3 dBTP` True-Peak Limiter.

---

## 7. MIDI Mapping & Performance Control

### Incoming Note Map

| Target | MIDI Channel | Notes |
|--------|--------------|-------|
| Drums (`Kick`, `Snare`, `Hats`, `Tom`, `Perc1`, `Perc2`) | Any channel except 1, 2, 16 | `36`, `38`, `42`, `45`, `48`, `50` |
| `Bass1` (Round Offbeat 303) | Channel 1 | Any note (`0..127`) |
| `Bass2` (Acid 303) | Channel 2 | Any note (`0..127`) |

### Channel 16 Live Performance Control

| MIDI Ch 16 Note | Action |
|-----------------|--------|
| `36..43` | Toggle Mute for channels `1..8` |
| `44..51` | Toggle Solo for channels `1..8` |
| `52..55` | Queue Scene `A..D` |
| `56` | Toggle 1-bar Fill (captures pre-fill pattern and fires on next bar) |
| `57` | Toggle Internal Play/Stop |

### MIDI CC Learn & Hardware Presets

- Right-click any knob to bind a hardware MIDI CC; mappings persist in DAW state and `.osb` presets and flush at 60 Hz even with the plugin window closed.
- Right-click the **`MIDI`** button in the top bar for 1-click controller presets: `Standard / Generic 16-Knob`, `Novation LaunchControl XL`, `Akai MidiMix`, and `Live 303 + Master`.
- Ready-to-use Ableton Live (`UserConfiguration.txt`) and generic CSV/JSON CC maps are included in `daw-templates/`.

---

## 8. Export, Presets & Global Preferences

- **Direct DAW Drag & Drop (`WAV>` / `MID>`):**
  - Left-drag **`WAV>`** to drop a seamless 4-bar 24-bit stereo WAV rendered 1:1 through the full Master FX, Sampler A/B, SpiralFx, and BeatLFO chain.
  - Right-click **`WAV>`** to export individual 24-bit 4-bar stereo stems (`01_KICK..08_BASS2`, plus `09_SAMPLER_A` and `10_SAMPLER_B` when active).
  - Left-drag **`MID>`** to drop a 4-bar Standard MIDI File (Drums on Ch 10, Bass1 on Ch 1, Bass2 on Ch 2) with swing, micro-timing, and 303 slide/accent/octave data.
- **User Presets (`.osb`):** Open the **`INIT`** menu to save/load full `.osb` snapshots. Presets saved in `~/Documents/OldSchoolBox/Presets/` appear directly in the `INIT` menu for 1-click recall (plus `Open Presets Folder`).
- **Global User Preferences:** Your selected **Theme**, **VIZ** mode, and **Window Zoom** are automatically saved to `OldSchoolBox/OldSchoolBox.settings` and restored across new plugin instances and DAW sessions.

---

## 9. QWERTY Keyboard Shortcuts

| Key | Action |
|-----|--------|
| `Space` | Internal Play / Stop |
| `1` to `8` | Quantized Mute toggle for channels 1 to 8 |
| `Q / W / E / R` | Queue Scene A / B / C / D |
| `F` | Arm 1-bar Fill on next bar |
| `V` | Quantized Snap-Back `REVERT` |
| `C` | Toggle Sampler A (`CHAOS`) |
| `K` | Toggle `KILL SUB` |
| `T` | Tap Tempo (Standalone / when DAW transport is stopped) |
| `Up / Down` | Selected channel volume +/-2% (`Shift`: +/-8%) |
| `Tab` / `Esc` | Open / close `PRO HUD` overlay |
| `Cmd/Ctrl + Z` | Undo sequencer edit (`Shift + Cmd/Ctrl + Z`: Redo) |
