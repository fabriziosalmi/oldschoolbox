---
title: "OldSchoolBox MKII"
subtitle: "Reference Manual: 8-Channel Procedural Acid and Free Tekno Groovebox"
version: "0.9.9"
author: "Fabrizio Salmi (fabrizio.salmi@gmail.com)"
date: "2026-12-14"
lang: en
toc_title: "Table of Contents"
cover_image: "screenshot.png"
spec_strip: "8 voices | Dual sampler A/B | 120 automatable parameters | VST3 / AU (Osb0/Fblb) / Standalone | MIT"
---

# 1. Overview and Signal Flow

## 1.1 What OldSchoolBox MKII is

OldSchoolBox MKII is a cross-platform, real-time procedural Acid and Free Tekno groovebox built on JUCE 8. Six drum voices and two 303 basslines are synthesized in real time. Two sampler buses (`SAMPLER A` and `SAMPLER B`) add built-in banks and your own WAV/AIFF files. A `SpiralFx` unit, a `Chaosillator` X-Y pad, a beat-synced LFO bank and a sound-system master chain complete the instrument.

The manual follows the order in which you meet the instrument: signal flow (this chapter), first launch (chapter 2), the eight channels (chapter 3), the sequencer (chapter 4), the samplers (chapter 5), the channel strip (chapter 6), the master chain (chapter 7), MIDI (chapter 8), presets and export (chapter 9), host automation (chapter 10) and the reference tables (chapter 11).

> How to read the numbers. Tables, parameter ranges, formulas and diagram labels are generated from the C++ sources by `scripts/generate_manuals.py`. A formula states the constant exactly as the code uses it; the last section of the reference chapter lists the source file of every formula. Identifiers, UI labels and parameter ids are printed in code style and are not translated.

## 1.2 Technical specifications

| Specification | Value |
|----|----------------|
| Version | `v0.9.9 MKII` |
| Plugin formats | VST3, Audio Unit (`aumu Osb0 Fblb` on macOS), Standalone app |
| Architectures | macOS universal (`arm64` + `x86_64`), Windows (`x64` and `ARM64`, static MSVC runtime), Linux (`x86_64` and `arm64`) |
| Output buses | 1 stereo main bus (`Main`) + 10 optional stereo aux buses (Kick, Snare, Hats, Tom, Perc1, Perc2, Bass1, Bass2, SamplerA, SamplerB) |
| Parameters | 120 automatable APVTS parameters, smoothed with a 10 ms time constant |
| Sequencer | 1 to 64 steps per channel (independent polyrhythms); events are split at their exact sample offset |
| Anti-click | 5 ms linear ramps on mute, solo, `TIGHT` and `MONO <120`; 10 ms ramps on the isolator kills and the X-Y pad; 12 ms time constant on `KILL SUB` |
| Latency | the limiter lookahead of 1.5 ms plus the 33-sample delay of its true-peak detector is reported to the host (99 samples at 44.1 kHz, 105 at 48 kHz) |
| Output ceiling | configurable -3 to -0.3 dBTP (default -0.3 dBTP) with input trim -6 to +6 dB and latency-preserving bypass, see section 7.9 |
| Real-time safety | no heap allocation inside `processBlock`; lock-free atomics between UI and audio |

## 1.3 Signal flow

The diagram follows the order of the processing code in `PluginProcessor.cpp`; the generator checks that order and stops if it changes. Each voice is rendered, scaled by volume and pan, folded to mono below the crossover, passed through its two insert effects and added to the main bus. `PERC 1`, `PERC 2` and both samplers also feed the `SpiralFx` send. Everything after the sum is the master chain, described in chapter 7.

![Figure 1. Signal flow from the voices to the main output.](diagrams/signal-flow-en.svg)

*Figure 1. Signal flow from the voices to the main output.*

- **Aux outputs** are tapped after the insert effects and before the sum, so a DAW can record each voice with its volume, pan and inserts but without the master chain.
- **Chaosillator routing.** With the target `MASTER` the X-Y pad sits after `TIGHT` as drawn. With any other target, the selected channel or group is routed through the pad first and re-joins the main bus before `MASTER DRIVE`.
- **Kick ducking.** Each kick hit also triggers an envelope that lowers the wet signal of the delay, the reverb and the samplers (section 3.4).

---

# 2. Getting Started

## 2.1 Installation

### macOS (Apple Silicon and Intel)

1. Download `OldSchoolBox-v0.9.9-macOS-universal.dmg` (or `.zip`) from GitHub Releases.
2. Open the DMG and drag `OldSchoolBox.app` into `/Applications`.
3. Copy `Plugins/OldSchoolBox.vst3` to `~/Library/Audio/Plug-Ins/VST3/`.
4. Copy `Plugins/OldSchoolBox.component` to `~/Library/Audio/Plug-Ins/Components/`.
5. Rescan plugins in your DAW. To check the Audio Unit in Terminal: `auval -v aumu Osb0 Fblb`.

From v0.9.7 the app, the VST3, the AU and the DMG are signed with a Developer ID and notarized by Apple, with the ticket stapled, so Gatekeeper opens them without an online check.

### Windows (x64 and ARM64)

1. Extract `OldSchoolBox-v0.9.9-Windows-x64.zip` (or the `ARM64` zip). The MSVC runtime is linked statically, so no redistributable is needed.
2. Run `OldSchoolBox.exe` for Standalone use.
3. Copy `OldSchoolBox.vst3` into `C:\Program Files\Common Files\VST3\`.

### Linux (x86_64 and arm64)

1. Extract `OldSchoolBox-v0.9.9-Linux-x86_64.tar.gz` (or the `arm64` archive).
2. Run `./OldSchoolBox` for Standalone use.
3. Copy `OldSchoolBox.vst3` into `~/.vst3/`.

## 2.2 First launch

OldSchoolBox opens at 160 BPM with the Kick soloed, ready for a soundcheck. Inside a DAW, tempo and transport follow the host (`AudioPlayHead`). When the host is stopped, or in Standalone, use `PLAY` (`Space`) and tap tempo (`T`). The tempo is clamped to 40 to 240 BPM; when the host is not playing, the nudge control can shift it by up to 6 %.

A first groove in five steps:

1. Open `PRESET` in the top bar and pick one of the factory presets (section 9.1).
2. Press `Space` to start the transport.
3. Press `1` to `8` to toggle the mute of channels 1 to 8; mute changes follow the `QNT` setting (section 4.6).
4. Turn the four main knobs of a channel; press `FLIP` for pan and the secondary parameters.
5. Drag `EXPORT>` into your DAW to get a 4-bar WAV loop (section 9.3).

## 2.3 Interface layout

| Zone | Contents |
|----|--------------------|
| Top bar | `OLDSCHOOLBOX` with a clickable version badge, `PRESET` (factory and `.osb` user presets), undo and redo, a telemetry and hover-hint bar, `EXPORT>`, `AUTO` (`MUT` and `DRF` appear only while active), the settings gear (themes, knob styles, visual FX, zoom, MIDI) and help (`?`). |
| Eight channel strips | Left column `KICK`, `SNARE`, `HATS`, `TOM`; right column `PERC 1`, `PERC 2`, `BASS`, `ACID`. Each strip has a vertical volume fader, a peak-hold meter, `M` (mute), `S` (solo), two insert effect toggles (`FX1`, `FX2`), `LFO`, `FLIP` (face A synth knobs, face B pan and secondary parameters), four quick-jam slots and four main knobs. |
| Center | Transport (`PLAY/STOP`, BPM, `QNT`, scenes `A` to `D`, `REVERT`, `FILL`), `PAT LEN` and screens: `SEQ`, `MATRIX`, `MIX`, `LFO`, `SMPL`, `CHAOS` and `SCOPE`. |
| Bottom bar | `SAMPLER A` (left), `MASTER` effects with the `OUT` fader and the gain-reduction and L/R meters (center), `SAMPLER B` (right). |
| PRO HUD | Resizable overlay opened with `Tab` or from the gear menu: `SEQ PRO` (64-step lane editor), `SAMPLER PRO` (full-width waveform and Euclidean gate) and `CHAOS X-Y`. |

## 2.4 Knob, fader and mouse gestures

| Gesture | Behavior |
|--------|----------------|
| Drag | Continuous edit |
| `Shift + Drag` | Fine precision |
| `Alt + Drag` | Spring-back: the value returns to where it was when you release the mouse |
| Double-click | Reset to the musical default |
| Mouse wheel | Micro-adjust the value under the cursor |
| `Right-click` on a knob | MIDI CC learn (`Shift + Right-click` clears the binding) |
| `Shift + Click` on `M` | Mute immediately, ignoring the `QNT` boundary |
| `Right-click` on a strip header | Open the Euclidean generator for that channel (section 4.5) |
| Gear icon | Themes, knob styles, visual FX, zoom, MIDI presets, MIDI output, `PRO HUD` |

---

# 3. The Eight Channels and Their Voices

## 3.1 Channel map

| Ch | UI name | Bus | Voice class | MIDI trigger | Volume, pan |
|----|--------|--------|------------|------------------------|------------|
| 1 | **KICK** | `Kick` | `KickVoice` | note 36, any channel except 1, 2, 16 | `vol_0`, `pan_0` |
| 2 | **SNARE** | `Snare` | `SnareVoice` | note 38, any channel except 1, 2, 16 | `vol_1`, `pan_1` |
| 3 | **HATS** | `Hats` | `HatsVoice` | note 42, any channel except 1, 2, 16 | `vol_2`, `pan_2` |
| 4 | **TOM** | `Tom` | `TomVoice` | note 45, any channel except 1, 2, 16 | `vol_3`, `pan_3` |
| 5 | **PERC 1** | `Perc1` | `Perc1Voice` | note 48, any channel except 1, 2, 16 | `vol_4`, `pan_4` |
| 6 | **PERC 2** | `Perc2` | `Perc2Voice` | note 50, any channel except 1, 2, 16 | `vol_5`, `pan_5` |
| 7 | **BASS** | `Bass1` | `BassVoice` | any note, MIDI channel 1 | `vol_6`, `pan_6` |
| 8 | **ACID** | `Bass2` | `BassVoice` | any note, MIDI channel 2 | `vol_7`, `pan_7` |

## 3.2 Drum voices

The kick is described in detail because it carries the most processing. The other five drum voices are summarised with the constants found in their source files; knob ranges are in the reference tables (chapter 11).

### KICK (`KickVoice`)

![Figure 2. Kick voice block diagram.](diagrams/kick-voice-en.svg)

*Figure 2. Kick voice block diagram.*

A fast and a slow pitch envelope are blended and scale the oscillator frequency; the sub oscillator runs at half that frequency with a floor, so it follows the sweep without dropping below the sound-system range.

$$
\begin{aligned} f(t) &= \mathrm{clamp}\!\Big(T + T\,P\,(3 + 3.6\,P)\,\big(0.7\,e_f(t) + 0.3\,e_s(t)\big),\ 25,\ 1300\Big)\,\big(1 + 0.08\,b(t)\big) \\ f_{sub}(t) &= \max\!\big(34,\ \tfrac{f(t)}{2}\big) \end{aligned}
$$

Here $T$ is `kick_tune` in Hz, $P$ is `kick_pitchenv`, and $e_f$, $e_s$ are exponential envelopes that start at 1: $e_f$ has time constant $10 + 16\,(1 - P)$ ms and $e_s$ has $60 + 45\,D$ ms, with $D$ = `kick_decay` in seconds. $b(t)$ is the body envelope (1 at the hit, time constant $\tau_{body}$ below): the body starts 8% sharp and relaxes to the set pitch as it decays, the level-dependent pitch drop of an analog bass drum.

$$
\tau_{body} = 0.3\,D\ \mathrm{s} \qquad \tau_{sub} = 1.35\,D\ \mathrm{s} \qquad y = (0.52\,\mathrm{body} + 0.41\,\mathrm{sub})\,v_{body} + 0.17\,\mathrm{click} + 0.24\,\mathrm{beater}
$$

Body and sub are scaled by $v_{body} = 0.55 + 0.45\,v$ for the hit velocity $v$. The drive acts only above 85 Hz: the low band gets a light `tanh`, the high band two cascaded saturators whose gain is $1 + 11\,\mathrm{drive}$ (valve A) and $1 + 2.8\,\mathrm{drive}$ (valve B). The sub weight survives full drive. The rumble layer is a four-tap feedback network (taps at 19.1, 29.3, 43.7, 91.0 ms) with a 190 Hz low-pass, ducked at note on. After the mix a 20 Hz DC blocker, a 14.5 kHz low-pass and a `tanh` soft ceiling with gain $1.1 + 0.28\,\mathrm{drive}$ close the voice.

The kick note-on also triggers both bass sidechain duckers and the master effects ducking envelope (section 3.4).

### The other drum voices

| Voice | Constants in the source |
|----|--------------------------------|
| **SNARE** | Pitched body with partials at 1.47x and 2.13x of the swept frequency; sweep depth 1.5x with a 5 ms time constant; snap transient 14 ms; noise high-passed at 2000 Hz and low-passed at 10000 Hz; output low-pass 14000 Hz; length 3.5 x decay |
| **HATS** | Six band-limited square partials at ratios 1.0x, 1.483x, 1.932x, 2.546x, 2.985x, 3.732x of $2800 + 2600\,\mathrm{tone}$ Hz; noise layer high-passed at 6000 Hz and low-passed at 16000 Hz; tone-tracked high-pass $2600 + 4400\,\mathrm{tone}$ Hz; length 4 x decay |
| **TOM** | Two-stage pitch sweep (15 ms and 60 ms); click high-passed at 1500 Hz; body low-passed at 8000 Hz; length 3 x decay |
| **PERC 1** | Two inharmonic sines with ratio $1 + 1.45\,\mathrm{detune}$; sweep depth 0.8 with a 8 ms time constant; band-pass 800 Hz to 12 kHz; drive gain $1 + 5\,\mathrm{drive}$; output low-pass 13.5 kHz; length 3 x decay. Feeds the `SpiralFx` send |
| **PERC 2** | Tone and noise: two-stage pitch sweep (8 ms and 40 ms), pitch factor $1 + 2.5\,\mathrm{pitch}\cdot \mathrm{sweep}$, second partial at 1.482x; noise band 1000 Hz to 8 kHz; body low-pass 10 kHz; output low-pass 13.5 kHz; length 3.5 x decay. Feeds the `SpiralFx` send |

The length is the time after which the voice stops rendering; `decay` is in seconds.

## 3.3 The two 303 voices

`BASS` and `ACID` use the same `BassVoice` class with different settings: `BASS` mixes in a sub oscillator (level 0.25) and has no output high-pass; `ACID` leans to the shaped square wave (wave mix 0.65) and has a 2-pole 135 Hz output high-pass so it never competes with the `BASS` sub. Each hit carries the slide, accent and octave flags of the step (section 4.3).

![Figure 3. 303 voice block diagram.](diagrams/acid-voice-en.svg)

*Figure 3. 303 voice block diagram.*

$$
f_c = \mathrm{clamp}\!\Big(\mathrm{clamp}(f_{knob},\,24,\,18000)\cdot 2^{\,4.6\,m\,e + 2.1\,r\,e},\ 18,\ 16500\Big)
$$

$m$ is `bassN_envmod`, $e$ the filter envelope (1 at the hit, decaying) and $r$ the accent resonance envelope scaled by the accent depth, so the envelope opens the filter by up to 4.6 octaves and an accent adds up to 2.1 more. The cutoff knob itself is logarithmic: $f_{knob} = 20 \cdot 1000^{x}$ Hz for the normalised knob position $x$ (20 Hz to 20 kHz).

$$
R = 1 - (1 - \mathrm{reso})^{1.65} \qquad k = 5.2\,R + 1.6\,r \qquad \tau_{amp} = \max(0.045\ \mathrm{s},\ 1.35\,D) \qquad \tau_{r} = 0.015\,(1 + 2\,\mathrm{reso})\ \mathrm{s}
$$

The ladder feedback gain $k$ reaches self-oscillation at high resonance. The accent sweep $r$ decays with $\tau_r$, so a resonant accent rings longer and a dry one snaps; stacked legato accents add up. Only a slid note glides: a plain note starts at its own pitch and restarts the filter envelope, while a slid note keeps the running filter envelope and glides up with a 45 ms and down with a 65 ms time constant. The oscillator and ladder run oversampled: 4x below 80 kHz sample rate, 2x below 160 kHz, 1x above, with a 96-tap FIR decimator. An accent raises the step velocity by 0.35 (section 4.4).

## 3.4 Sidechain and effect ducking

Two envelopes follow every kick hit. The bass sidechain ducks `BASS` and `ACID` by the amount set in `sc_bass1` and `sc_bass2`; the effect ducking lowers the wet signal of the delay, the reverb and the samplers. On `BASS` the duck acts on the low end only, where the kick sits: a low shelf at 150 Hz whose gain follows the envelope, so the upper harmonics of the bass keep their level. With `sc_bass1` at 0.5 the shelf takes -5.9 dB at 60 Hz, -4.2 dB at 120 Hz, -1.5 dB at 200 Hz and -0.4 dB at 300 Hz; at rest it passes the bass untouched. `ACID` is ducked over its whole band: its 135 Hz high-pass leaves almost nothing below 120 Hz.

$$
\begin{aligned} g_{bass} = 1 - e(t)\ (\texttt{BASS}:\ \text{low-shelf gain at}\ 150\ \mathrm{Hz},\ S = 1),\quad e \to \min(A,\,0.98)\ \text{in}\ 0.3\ \mathrm{ms},\quad \tau_{rel} = \max(10\ \mathrm{ms},\,\mathrm{sc\_release}) \\ g_{fx} = 1 - e_{fx}(t),\quad e_{fx} \to 0.45\,v\ \text{sharing}\ \tau_{rel}\ (\mathrm{sc\_release}/\mathrm{sc\_sync}) \end{aligned}
$$

$A$ is `sc_bass1` or `sc_bass2` and $v$ the kick velocity. At full velocity the effect wet signal drops by 5.2 dB at the peak of the duck. The `SC` menu in the Master section exposes Sidechain Pro controls: peak hold (0 to 80 ms), four release curves (`EXP`, `LIN`, `S-CURVE`, `CONVEX`), tempo-synced release (`FREE`, `1/16`, `1/8`, `1/8d`, `1/4`, `1/2`), ghost kick (duck even when `KICK` is muted), selectable low-band shelf frequency (`sc_shelf_hz`, 80 to 320 Hz) and independent ducking depths for master FX (`sc_fx_depth`), samplers (`sc_sampler_depth`) and tom/percussion buses (`sc_tom_depth`).

---

# 4. Sequencer

## 4.1 Pattern model and clock

Every channel owns a pattern of 1 to 64 steps. The transport counts sixteenth-note steps from the host position (or the internal clock); channel $c$ plays step $G \bmod L_c$ of its pattern, where $G$ is the global step and $L_c$ its length. Different lengths therefore drift against each other and realign after the least common multiple of the lengths.

![Figure 4. Sequencer and pattern structure.](diagrams/sequencer-en.svg)

*Figure 4. Sequencer and pattern structure.*

## 4.2 Lengths and polyrhythms

- Click `LEN` for `1B`, `2B`, `3B`, `4B`, or use the mouse wheel, `Shift+Click` or `Alt+Click` for odd lengths such as `11S`, `13S` or `15S`.
- The header `PAT LEN` sets the global bar length (`1B` to `4B`) and shows the step readout.

![Figure 5. A 16-step and a 12-step pattern realign after 48 steps.](diagrams/polyrhythm-en.svg)

*Figure 5. A 16-step and a 12-step pattern realign after 48 steps.*

## 4.3 Step editing and lanes

- **Swipe-to-paint:** left-click toggles a step and dragging across the velocity lane draws velocity (1 to 127); `Right-click` or `Alt+Click` on a `SEQ` velocity column toggles its per-step `1S FX` Step-Lock.
- **Per-step lanes** (in `SEQ` and `SEQ PRO`): velocity (1 to 127), probability (0 to 100 %), micro-timing (-50 to +50 % of a sixteenth step) and, on the 303 channels, `SLD` (slide), `ACC` (accent), `OCT+`, `OCT-` and a semitone offset (-24 to +24).
- **Quick-jam slots** (`1 | 2 | 3 | 4`): per-channel pattern presets stored with the project and in `.osb` files. Click loads a slot, `Shift+Click` saves the current pattern into it, `Alt+Click` generates a variation.

## 4.4 Swing, micro-timing, probability and velocity

Steps are paired. The even step of a pair always falls on the grid; the odd step is moved by `swing`. Micro-timing then shifts each step by a fraction of a sixteenth.

$$
t_{even} = 0.5\,j \qquad t_{odd} = 0.5\,j + (0.5 + 0.25\,s)\cdot 0.5 \qquad t' = t + \frac{\mu}{100}\cdot 0.25\ \ \text{(beats)}
$$

$j$ is the pair index, $s$ the `swing` parameter (0 to 1) and $\mu$ the step micro-timing in percent (-50 to +50, that is up to 0.125 beat either way). At $s = 0$ the odd step sits at 0.25 beat after the even one; at $s = 1$ it sits at 0.375 beat.

$$
\begin{aligned} \text{fire if } (r \bmod 100) < p\ \ (p < 100) \qquad v' = \mathrm{clamp}\!\big(v\,(1 + \tfrac{\delta}{100}),\ 0.05,\ 1\big),\ \ \delta \in \{-15,\dots,15\} \\ n_{303} = 48 + o \pm 12 \qquad v'_{acc} = \min(1,\ v + 0.35) \end{aligned}
$$

$p$ is the step probability in percent, $r$ the audio-thread random number, $\delta$ the humanise offset (only on channels with humanise on), $o$ the step semitone offset and $n_{303}$ the MIDI note number sent to the 303 voice; root note 48 is C3 in the convention where 60 is C4.

## 4.5 Euclidean generator and acid scale lock

`Right-click` on a strip header opens the Euclidean generator. For $H$ hits over $N$ steps, hit $i$ lands on step

$$
\mathrm{pos}_i = \left\lfloor \frac{i\,N + \lfloor H/2 \rfloor}{H} \right\rfloor,\quad i = 0,\dots,H-1
$$

The scale lock constrains the `RND` and `ACID` randomizers. The generator picks one of eight table entries at random, so repeated values are proportionally more likely; offsets are semitones from the root.

| Scale | Table entries (semitones) | Distinct offsets |
|----|------------|------------|
| `PHR23` | 0, 1, 3, 5, 7, 8, 10, 12 | 0, 1, 3, 5, 7, 8, 10, 12 |
| `DMIN` | 0, 0, 2, 3, 5, 7, 10, 12 | 0, 2, 3, 5, 7, 10, 12 |
| `HYP2` | 0, 0, 0, 1, 0, 12, 1, 0 | 0, 1, 12 |
| `DIM` | 0, 3, 6, 9, 12, 0, 3, 6 | 0, 3, 6, 9, 12 |

## 4.6 Quantise, scenes, REVERT, FILL and AUTO

- **Quantise (`QNT`):** `1B` (bar), `1/2B`, `1/4` (beat) or `OFF` (immediate). It applies to mute toggles, scene switches and `REVERT`.
- **Scenes `A` to `D`:** `Shift+Click` stores all eight sequencer tracks and all knob positions. A click queues a quantised switch.
- **`REVERT` (`V`, or `Alt` + scene):** restores the active scene's patterns and knobs at the next boundary.
- **`FILL` (`F`, or MIDI channel 16 note 56):** plays a one-bar fill on the next bar, then restores the original pattern.
- **Mute groups (`Shift+1` to `Shift+4`):** quantised presets of the eight mutes.

| Key | Group | Muted channels |
|----|--------|----------------|
| `Shift+1` | `ALL ON` | none |
| `Shift+2` | `NO KICK` | 1 |
| `Shift+3` | `DRUMS ONLY` | 7, 8 |
| `Shift+4` | `ACID ONLY` | 1, 2, 3, 4, 5, 6 |

`AUTO` evolves the patterns bar by bar; `auto_mutation` sets how much changes and `auto_drift` how far the result wanders. `MUT` and `DRF` appear in the top bar while `AUTO` is active.

## 4.7 Beat-synced LFO bank

Each channel has one LFO, locked to the musical position (PPQ), that modulates one of two targets. The waveform is bipolar and the depth is capped so that the modulation never leaves the useful range.

$$
\varphi = \frac{(\mathrm{ppq} \bmod P)}{P} \qquad \Delta = w(\varphi)\cdot d,\ \ w \in [-0.5,\,0.5] \qquad x' = \mathrm{clamp}(x + \Delta,\ 0,\ 1)
$$

$P$ is the period in beats, $d$ the depth (0 to 0.5, default 0.35) and $x$ the normalised value of the target parameter, so the peak-to-peak swing equals $d$ of the parameter range, at most 50 %.

| Rate | `1/2B` | `1B` | `2B` | `4B` | `8B` | `16B` | `32B` |
|----|----|----|----|----|----|----|----|
| Period (beats) | 2 | 4 | 8 | 16 | 32 | 64 | 128 |

Waveforms: `SIN`, `TRI`, `UP`, `DN` (`UP` rises and `DN` falls, both as sawtooth ramps).

| Ch | Channel | Primary target | Secondary target |
|----|--------|------------|------------|
| 1 | **KICK** | `TUNE` | `DECAY` |
| 2 | **SNARE** | `TUNE` | `SNAP` |
| 3 | **HATS** | `DECAY` | `TONE` |
| 4 | **TOM** | `TUNE` | `DECAY` |
| 5 | **PERC 1** | `TUNE` | `DRIVE` |
| 6 | **PERC 2** | `TUNE` | `PITCH` |
| 7 | **BASS** | `CUTOFF` | `RES` |
| 8 | **ACID** | `CUTOFF` | `RES` |

---

# 5. Samplers A and B

## 5.1 Pads, banks and loop modes

`SAMPLER A` and `SAMPLER B` (`ChaosSampleBus`) are two independent decks of four pads (`P1` to `P4`) that play on a 4x16 step grid synced to the master clock, giving eight sample lanes. Select the deck with `[A | B]` in `SMPL` and `SAMPLER PRO`. Swipe-to-paint toggles steps; the right-click pad menu offers Load WAV/AIFF, Trim/Slice, Reverse, Loop Mode and Clear. Patterns persist in the DAW state and in `.osb` presets.

| Index | Bank |
|----|----------------|
| 0 | `WHISTLE_98` |
| 1 | `SIREN_23` |
| 2 | `RADIO_VOX` |
| 3 | `ACID_GLITCH` |
| 4 | `IND_CLANG` |
| 5 | `LASER_8B` |
| 6 | `TRAIN_HRN` |
| 7 | `METAL_SCRP` |
| 8 | `CUSTOM_WAV` |

| Loop mode | Loop length (steps) |
|--------|------------|
| `LOOP` | whole sample |
| `LOOP 1/4` | 4 |
| `LOOP 1/2` | 8 |
| `LOOP 1B` | 16 |
| `LOOP 2B` | 32 |

Custom samples: load any WAV/AIFF of up to 8 s from the pad menu or by dropping it on the plugin window. The file is decoded off the audio thread and swapped in without locks; the paths are stored in the DAW state and in `.osb` presets.

## 5.2 Processing and pitch

- Playback uses 4-point Hermite interpolation for pitch-down/unity and adaptive windowed-sinc band-limited resampling when pitching up above 1.02x (preventing alias foldover), with a 1.8 ms click-free fade-in.
- Per-pad stereo pan, end-trim (`Shift+Click` on waveform), mute and choke groups (`OFF`, `Group A`, `Group B`), deck `M` / `S` / `STP` / `WAV` / `FX` controls, a `CLN` full-range bypass switch (bypasses the 400 Hz HPF and megaphone BP for clean sub/vocal playback) and a `DCK` kick-ducking toggle; deck and pad states are captured and recalled with Scenes `A` to `D`.
- `GRIT` also drives a sample-rate reducer and a `tanh` saturator, then a 13.5 kHz low-pass.
- A Euclidean `GATE`, a 1/16 `STUT` and the kick ducking (section 3.4) shape the output.

$$
\text{rate} = \min\!\big(1,\ 0.12^{\,g}\big) \qquad \text{hold blend} = 0.65\,g \qquad y = \tanh\!\big((1 + 4.5\,g)\,x\big)\,/\,(1 + 0.55\,g)
$$

$g$ is `chaos_grit` (or `chaos_b_grit`) and the rate is relative to 44.1 kHz. The deck pitch knob `PTCH` transposes the deck in real time when `AUTO` is off:

$$
\text{rate}_{pitch} = 2^{\,(18\,(p - 0.35))/12}
$$

$p$ is `chaos_pitch` (0 to 1): the range is -6.3 to +11.7 semitones, and $p = 0.35$ is no transposition.

---

# 6. Channel Strip and Insert Effects

## 6.1 Volume, pan, mute and solo

Every strip scales its voice by `vol_N` and places it with an equal-power pan law. Volume and pan are smoothed with a 10 ms time constant; mute and solo change a gain with a 5 ms linear ramp, and a muted voice keeps rendering so its envelopes stay in time.

$$
g_L = \sin\!\Big((1 - p)\,\frac{\pi}{2}\Big) \qquad g_R = \sin\!\Big(p\,\frac{\pi}{2}\Big) \qquad L_{dB} = 20\log_{10} v
$$

At the centre ($p = 0.5$) each side is -3.01 dB. The default volume 0.8 reads -1.9 dB in the host, full scale 1.0 reads 0.0 dB; a value of 0.0001 or below reads `-inf dB`.

## 6.2 Low-frequency mono fold

After pan, each voice is split with a one-pole low-pass at 300 Hz: the low part is summed to mono and the high part keeps its stereo image. `TIGHT` moves the split to 150 Hz.

$$
y_{L,R} = \tfrac{1}{2}\,(\mathrm{lp}_L + \mathrm{lp}_R) + (x_{L,R} - \mathrm{lp}_{L,R})
$$

## 6.3 Aux outputs

In a plugin host all ten aux stereo buses (`Kick` to `Bass2`, plus `SamplerA` and `SamplerB`) can be enabled. Each bus is latency-compensated against the master limiter and carries its voice or sampler deck after volume, pan, low-mono fold, insert effects and assignable `1S FX`, before the master chain.

## 6.4 Insert effects (8 x 2) and assignable 1S FX (10 slots)

Each strip header has two icon toggles, `FX1` and `FX2`, plus a `[1S]` button before `LFO`. Nonlinear saturation inserts (`KICK` FX1/FX2, `SNARE` FX2, `TOM` FX2, `BASS`/`ACID` FX1/FX2) run pre-fader in mono so adjusting the channel `VOL` fader never alters their distortion character; stereo/time inserts run post-fader. All effects ramp over 5 ms when toggled, and delay and reverb tails ring out naturally after bypass.

| Ch | Channel | FX 1 | FX 2 |
|----|--------|--------------------|--------------------|
| 1 | **KICK** | Hard Tekno Over-Clip (2x OS >85 Hz, sub intact) | Build-Up HPF 180 Hz (instant low-cut) |
| 2 | **SNARE** | Short Dub Plate / Room (0.55 s) | SP-1200 Crunch (6-bit / grit) |
| 3 | **HATS** | Stereo Beat Auto-Pan (L/R motion) | Metallic Phaser Sweep (2-bar) |
| 4 | **TOM** | Tribal Dub Delay 3/16 (BPM synced) | Analog Tape Drive (warm saturation) |
| 5 | **PERC 1** | Jet Flanger (beat-synced Hermite) | Dub Delay 2/3 Beat (BPM synced) |
| 6 | **PERC 2** | Jet Flanger (beat-synced Hermite) | Dub Delay 2/3 Beat (BPM synced) |
| 7 | **BASS** | RAT Acid Overdrive (2x OS diode clip) | Bass Filter HPF 135 Hz (kick clearance) |
| 8 | **ACID** | RAT Acid Overdrive (2x OS diode clip) | Bass Filter HPF 135 Hz (kick clearance) |

In addition, all eight voice strips (`[1S]`) and both sampler bays (`[FX]`) provide an independent `SlotOneShotFx` engine with 5 ms click-free live hot-swapping. Right-click `[1S]` / `[FX]` to pick one of the algorithms (`OFF`, `REPEAT`, `TAPE STOP`, `DUB THROW`, `PUNCH`, `ACID COMB`, `CHORUS`, `FORMANT`), wet mix, intensity and trigger mode (`STEP-LOCK`, `HOLD`, `LATCH`). In `STEP-LOCK` mode, right-click or `Alt+Click` any step column in `SEQ` to lock the one-shot FX to that step.

---

# 7. Master Chain

The master chain runs in the order of the signal-flow diagram (section 1.3). Sections 7.1 to 7.9 follow that order.

## 7.1 Master drive

`master_drive` is a console-style saturator ('Mackie 1202 Redline'): a `tanh` with first-order antiderivative anti-aliasing, run 2x oversampled, with an asymmetric bias, a parallel 'bite' path and a 14 Hz DC blocker. Below a knob value of 0.05 the effect fades in smoothly, so engaging it from zero never jumps.

$$
G = 1 + 7.5\,a \qquad s = \tanh\!\big(G\,(x + 0.055\,a\,x^2 + 0.065\,a)\big) - \tanh(0.065\,a\,G) \qquad w = (0.2 + 0.68\,a)\,\min(1,\,20\,a)
$$

$$
y = \frac{x\,(1 - 0.5\,w) + 0.78\,w\,s + 0.14\,a\,\tanh\!\big((s - x)(1.4 + 3.2\,a)\big)}{1 + 0.42\,a}
$$

$a$ is `master_drive` (0 to 1). The `PRE` / `PST` switch (`master_drive_post`) routes Master Drive before or after the delay and reverb sends. The gain before the saturator, $G$, is what the host shows: +18.6 dB at full scale. The kick and `PERC 1` drives use the same display law with other slopes (figure below).

![Figure 6. Pre-shaper gain of the three drive laws.](diagrams/drive-laws-en.svg)

*Figure 6. Pre-shaper gain of the three drive laws.*

## 7.2 SpiralFx

`SpiralFx` is a beat-synced jet flanger plus a gated, decaying dub delay with its own overdrive. Its input is a send fed only by `PERC 1`, `PERC 2`, `SAMPLER A` and `SAMPLER B`; its return is ducked by the kick. Click `SPIRAL` for a 2-beat throw, `Shift+Click` to latch. `spiral_drive` sets the overdrive on the send.

$$
\mathrm{delay} = 2\ \text{beats} \qquad G_{drv} = 1 + 7.5\,a \qquad \text{feedback} = 0.8\ (\text{latch}),\ 0.76\ (\text{otherwise})
$$

The dub delay is high-passed at 300 Hz and low-passed at 5800 Hz; the flanger delay moves between 0.6 ms and 6.2 ms.

## 7.3 Master delay

A tape-style delay with 4-point Hermite interpolation. With `delay_sync` at 0 the time is `delay_time` (seconds); otherwise it is a beat division of the current tempo (before the nudge).

$$
t_{delay} = \frac{60}{\max(20,\ \mathrm{BPM})}\cdot m_{sync}
$$

| `delay_sync` | Division | Multiplier m (beats) | Time at 120 BPM |
|----|--------|--------|--------|
| 0 | free (`delay_time`) | - | - |
| 1 | `1/4` | 1 | 500 ms |
| 2 | `1/8` | 0.5 | 250 ms |
| 3 | `1/8d` | 0.75 | 375 ms |
| 4 | `1/16` | 0.25 | 125 ms |
| 5 | `1/16d` | 0.375 | 187.5 ms |
| 6 | `1/32` | 0.125 | 62.5 ms |

$$
y_{fb} = \tanh(0.72\,\mathrm{lp}(\mathrm{hp}(x + f\,d)))\cdot 1.38 \qquad \mathrm{wet} = \tfrac{1}{2}(d_L + d_R) + 0.3\cdot\tfrac{1}{2}(d_L - d_R)\ \text{(mid + side)}
$$

The loop is high-passed at 300 Hz (two one-pole sections) and low-passed at 6000 Hz. The wet return is multiplied by `delay_mix`, the kick ducking and 0.85. The delay time glides with a 55 ms time constant and the maximum time is 2 s. `TIGHT` scales the feedback by 0.75.

**Dub throw** (`dub_throw`, or the `AUTO` throw): while it is held the send opens within 5 ms, the feedback is raised to at least 0.78 and the mix to at least 0.58. After release the send closes but the existing echoes keep decaying on the beat.

## 7.4 Plate reverb

A Dattorro-style plate tank with an 18 ms pre-delay, a 160 Hz input high-pass and a 8.5 kHz input bandwidth. The reverb runs as a parallel send (`send = clamp(reverb_mix, 0, 1)`) so the dry signal stays at 100% punch; the wet return is high-passed at 250 Hz, scaled by 0.85 and ducked by the kick.

$$
\mathrm{decay} = 0.35 + 0.57\,z \qquad f_{damp} = 12000\,\big(\tfrac{1400}{12000}\big)^{0.3} \qquad y = x_{dry} + 0.85\,e_{fx}\,\mathrm{HP}_{250}\!\big(\mathrm{plate}(m\,x_{dry})\big)
$$

$z$ is `reverb_size`, $m$ is `reverb_mix` and $e_{fx}$ the kick ducking gain. The damping argument is fixed at 0.3, which gives a damping low-pass near 6.3 kHz. With `TIGHT` on, the size is scaled by 0.72 before it reaches the tank.

## 7.5 Master DC blocker and glue compressor

An 8 Hz DC blocker precedes the compressor. `comp_amount` ($a$, 0 to 1) is a single control that moves every compressor setting at once. Both the RMS and peak detectors are fed by the sidechain high-passed at 70 Hz (12 dB/oct Butterworth), mixed 0.5 each; the stereo link takes the louder channel. Below 0.001 the compressor is bypassed.

$$
\mathrm{thr} = -6 - 9.5\,a\ \mathrm{dB} \quad R = 1.3 + 3.3\,a \quad W = 5 + 5\,a\ \mathrm{dB} \quad \mathrm{makeup} = 0\ \mathrm{dB}
$$

$$
o = E_{dB} - \mathrm{thr} \qquad \mathrm{GR} = \begin{cases} o\,(1 - 1/R) & o > W/2 \\ \dfrac{(o + W/2)^2}{2W}\,(1 - 1/R) & |o| \le W/2 \\ 0 & \text{otherwise} \end{cases} \qquad g = 10^{\,(\mathrm{makeup} - \mathrm{GR})/20}
$$

Timing also follows $a$: attack $10 - 5\,a$ ms, release $160 - 50\,a$ ms, RMS window $26 - 10\,a$ ms. $E_{dB}$ is the detector level in dB and $W$ the knee width. At $a = 1$ the threshold is -15.5 dB with ratio 4.6:1. The meter next to `GLUE` shows the live applied gain reduction (including the `NY` parallel mix `master_comp_mix`).

## 7.6 Mono-maker and TIGHT

`mono_sub` (`MONO <120`) removes stereo side content below 120 Hz: the side signal is high-passed with a 24 dB/oct Linkwitz-Riley filter (two cascaded Butterworth biquads), while both Mid and the dry Side reference pass through a phase-matched 2nd-order all-pass (`AP2` at 120 Hz) so Mid and Side remain phase-coherent across the crossover with zero cancellation notch. `tight` blends in a 40 Hz one-pole low-cut at 85 % wet and tightens the per-voice crossover, the delay feedback and the reverb size as noted in their sections.

$$
M' = \mathrm{AP}_2(M),\ S_a = \mathrm{AP}_2(S) \qquad S' = S_a + \sigma\,\big(\mathrm{HP}_{LR4}(S) - S_a\big) \qquad L' = M' + S',\ R' = M' - S'
$$

$\sigma$ ramps from 0 to 1 when `mono_sub` is switched on.

## 7.7 Chaosillator X-Y pad

The pad has four modes. X and Y mean different things in each mode. The pad works on `MASTER` or on one exclusive target; it can be touched (momentary) or latched with `HOLD`, with 10 ms ramps.

| Mode | X | Y |
|----|----|----|
| `FILT` | `CUTOFF` | `RESO` |
| `DUB` | `TIME` | `FDBK` |
| `CRUSH` | `CRUSH` | `LPF` |
| `GATE` | `RATE` | `DRIVE` |

Exclusive targets: `MASTER`, `DRUMS`, `303 GRP`, `SMPL A`, `SMPL B`, `KICK`, `SNARE`, `HATS`, `TOM`, `PERC1`, `PERC2`, `BASS`, `ACID`.

$$
\text{FILT: } f_{LP} = 60\cdot 300^{\,\min(1,\,2x)},\ \ f_{HP} = 35\cdot 300^{\,\mathrm{clamp}(2x - 1)},\ \ \text{damping } k = \max(0.22,\ 1.38 - 1.12\,y)
$$

$$
\begin{aligned} \text{DUB: } t = 0.125\cdot 4^{\,x}\ \text{beats},\ \ f = 0.18 + 0.68\,y,\ \ \text{return } 0.68 \\ \text{CRUSH: } \mathrm{rate} = 0.035^{\,x},\ \ \mathrm{bits} = 16 - 12.2\,x \\ \text{GATE: open } 0.52\ \text{of the cycle},\ G = 1 + 5.5\,y \end{aligned}
$$

$x$ and $y$ are the pad position (0 to 1) after smoothing. `FILT` is a low-pass in the left half of the pad and a high-pass in the right half with a short crossfade around the centre; `DUB` is a feedback delay; `CRUSH` is a sample-rate and bit-depth reducer followed by a low-pass; `GATE` is a rhythmic gate with saturation.

## 7.8 Isolator, DJ wash and kill sub

The three-band isolator splits the signal at 250 Hz and 2500 Hz (Linkwitz-Riley); `iso_kill_low`, `iso_kill_mid` and `iso_kill_high` mute a band with a 10 ms ramp.

`dj_filter` is a bipolar filter on the master: negative values sweep a low-pass down, positive values sweep a high-pass up, and the centre is a bypass. The filter is a 2-pole state-variable filter with a slight resonance that falls as the sweep opens.

$$
f_{LP} = 18000\,\Big(\tfrac{160}{18000}\Big)^{|w|}\ \ (w < 0) \qquad f_{HP} = 35\cdot 215^{\,w}\ \ (w > 0) \qquad \mathrm{damping} = 1.15 - 0.55\,|w| \qquad \mathrm{mix} = \min(1,\ 13\,|w|)
$$

![Figure 7. DJ wash cutoff against control position.](diagrams/dj-wash-en.svg)

*Figure 7. DJ wash cutoff against control position.*

$w$ is `dj_filter` (-1 to +1). The host shows `BYPASS` for $|w| \le 0.006$; the high-pass tops out at 7525 Hz. The wet signal fades in over the first 7.7 % of travel so leaving the centre never clicks.

`KILL SUB` (key `K`, momentary) crossfades to a 120 Hz 24 dB/oct Linkwitz-Riley (`LR4`, two cascaded Butterworth biquads) high-pass with a 12 ms time constant.

## 7.9 Output fader, clipper, limiter, header controls and meters

The Master header strip provides five live mastering utilities: `BYP` (`master_fx_bypass`, latency-aligned A/B bypass of the master FX chain), `LIM` (`master_lim_on`, latency-preserving limiter bypass; right-click for ceiling and trim), `MONO` (`master_mono_check`, full-band mono compatibility check), `DIM` (`master_dim`, -18 dB monitor dim) and `PNC` (Panic: clears all reverb, delay, Spiral, Chaosillator, isolator and sampler tails). The `OUT` fader (`master_vol`, 0 to 1.25) scales the signal into a pre-limiter 2x oversampled transient soft-clipper (`CLP` / `master_clip`, bit-transparent at 0) and then the true-peak limiter. The limiter has a 1.5 ms lookahead and reads inter-sample peaks with a 4x oversampled true-peak detector, the method of ITU-R BS.1770 Annex 2: a polyphase windowed-sinc filter with 64 taps per phase (Kaiser window, beta 6) and a parabolic refinement of each local maximum. It combines a nominal -1.5 dB headroom with a configurable input trim (`master_lim_trim`, -6 to +6 dB), a configurable ceiling (`master_lim_ceil`, -3 to -0.3 dBTP, default -0.3 dBTP), a threshold of -0.92 dB and dual-stage release (fast 35 ms for transients, slow 140 ms for sustained bass; the larger envelope wins). `master_output_probe` drives EBU Tech 3341 true-peak signals, sines and white noise to +6 dBTP into it at 44.1, 48 and 96 kHz and checks that the output stays at or below -0.30 dBTP.

$$
o = E_{dB} - \mathrm{thr} \qquad \mathrm{GR} = \begin{cases} o & o > 1.5 \\ \dfrac{(o + 1.5)^2}{2\cdot 3} & |o| \le 1.5 \\ 0 & \text{otherwise} \end{cases} \qquad \text{ceiling} \in [-3,\,-0.3]\ \mathrm{dBTP}
$$

The analyzer feeds logarithmic (-48..0 dB) L/R peak meters with 500 ms hold, dedicated Glue and Limiter GR meters, a clickable loudness readout cycling `LUFS-S`, `LUFS-M`, `LUFS-I` and `dBTP max` (right-click resets), a latched `CLIP` LED, full-band and sub (`<120 Hz`) phase correlation meters, an 8-band spectrum and a kick-synced oscilloscope. Short-term loudness (`LUFS-S`) is K-weighted power over 3 s (300 sub-blocks of 10 ms, no gating); momentary (`LUFS-M`) uses 400 ms; integrated (`LUFS-I`) accumulates from transport start or manual reset. `master_output_probe` checks EBU Tech 3341 cases 1, 2, 9 and 11 (within 0.1 LU) and 15 to 23 (within +0.2/-0.4 dB) at 44.1, 48 and 96 kHz.

$$
\mathrm{LUFS}_{S} = \mathrm{clamp}\Big(-0.691 + 10\log_{10} \frac{1}{N M}\sum_{j=1}^{N} P_j,\ -60,\ +6\Big)\qquad N = 300,\ M = 10\ \mathrm{ms}\cdot f_s
$$

---

# 8. MIDI and Controllers

## 8.1 Incoming note map

| Target | MIDI channel | Note numbers |
|----------------|------------|------------|
| Drums (`Kick`, `Snare`, `Hats`, `Tom`, `Perc1`, `Perc2`) | any channel except 1, 2, 16 | 36, 38, 42, 45, 48, 50 |
| `Bass1` (offbeat 303) | 1 | 0 .. 127 |
| `Bass2` (acid 303) | 2 | 0 .. 127 |

## 8.2 Channel 16 performance control

| Note on channel 16 | Action |
|--------|------------------------|
| 36 .. 43 | Toggle mute of channels 1 to 8 (`Kick` to `Bass2`) |
| 44 .. 51 | Toggle solo of channels 1 to 8 |
| 52 .. 55 | Queue scene `A` to `D` |
| 56 | Toggle the one-bar fill |
| 57 | Toggle internal play and stop |

| CC on channel 16 | Action (quantised) |
|--------|------------------------|
| `CC 110` | Mute mask, channels 1 to 4 (bits 0 to 3, 1 = muted) |
| `CC 111` | Mute mask, channels 5 to 8 (bits 4 to 7, 1 = muted) |
| `CC 112` | Quantise division: 0 = `OFF`, 1 = `1/4B`, 2 = `1B`, 3 = `1/2B` |

## 8.3 CC learn and controller presets

`Right-click` a knob to learn the next incoming CC (`Shift + Right-click` clears it). Open the gear menu and choose **MIDI Controller CC Presets** to load a ready map for one of 11 controllers: `Standard / Generic 16-Knob`, `Novation LaunchControl XL`, `Akai MidiMix`, `Live 303 + Master (Compact 16)`, `Korg nanoKONTROL2`, `Akai APC40 MKII`, `Behringer BCR2000 (32-Rot Tekno)`, `Allen & Heath Xone:K2`, `Arturia BeatStep (16 Encoders)`, `Faderfox EC4 / PC12`, `MidiCam DJ (Webcam Air Controller)`. The full CC lists are in section 11.2. Mappings persist in the DAW state and are applied at 60 Hz even with the editor closed. Ready-made Ableton Live (`UserConfiguration.txt`) and generic CSV/JSON maps are in `daw-templates/`.

## 8.4 Standalone MIDI inputs and activity LED

- **MIDI Input Devices:** under **MIDI & HARDWARE** in the gear menu, a list of the OS MIDI input ports; click a port to toggle it. The choice persists.
- **Auto-Connect New MIDI Inputs** (on by default, saved in `OldSchoolBox.settings`): polls every 500 ms so hot-plugged controllers connect without overriding ports you disabled. When an `OldSchoolBox Webcam` or `MidiCam` port connects and no CC mapping is active, the `MidiCam DJ` preset is loaded.
- **Audio / MIDI Settings...:** opens the native device selector.
- **MIDI IN activity LED:** a green indicator on the gear icon pulses when MIDI arrives.

In AU and VST3 builds MIDI input comes from the host and the menu shows `MIDI In: Routed from DAW Host`.

## 8.5 MIDI output

With `midi_out` on, the sequencer sends its notes to the host: drums on MIDI channel 10, `BASS` on channel 1 and `ACID` on channel 2. Note timing includes swing and micro-timing.

---

# 9. Presets, Themes and Export

## 9.1 Factory and user presets

Open `PRESET` in the top bar to load a factory preset or to save and load complete `.osb` snapshots: parameters, the eight-track sequencer, the 8x2 insert effects, the 4x16 sampler sequences, the four scenes and their knobs, the eight LFOs, the quick-jam slots, the MIDI CC mappings, the Chaosillator state and custom sampler WAV paths. Files saved in `~/Documents/OldSchoolBox/Presets/` appear in the menu for one-click recall.

The 12 factory presets are levelled to the same loudness, -14 LUFS (measured on a full mix of 8 bars at the preset tempo with `AUTO` off), so switching live never jumps by several dB. Each preset stores the correction in dB:

| Preset | Loudness trim (dB) | Gain factor |
|----------------|------------|------------|
| `SP23 Tribe 170` | -3.0 | 0.708 |
| `Mental Tekno 175` | -2.5 | 0.750 |
| `Acidcore 180` | -2.4 | 0.759 |
| `Hardtek 185` | -1.6 | 0.832 |
| `Tribecore 190` | -2.0 | 0.794 |
| `Jungletek / Raggatek` | -0.3 | 0.966 |
| `Teknival Dub Wall` | +0.2 | 1.023 |
| `Detroit Techno` | +4.7 | 1.718 |
| `Acid House` | +0.6 | 1.072 |
| `UK Garage` | +5.5 | 1.884 |
| `Industrial` | -1.9 | 0.804 |
| `Minimal` | +7.4 | 2.344 |

$$
g = 10^{\,\Delta/20} \qquad \text{cut } (g \le 1):\ M' = g\,M \qquad \text{boost } (g > 1):\ M' = \min(g\,M,\ 1.25)
$$

$\Delta$ is the preset trim in dB and $M$ the master fader. The trim is ignored when $|\Delta| < 0.05$ dB. A boost first raises the master fader up to its maximum (1.25); the remainder is spread as one common factor over all channel volumes and the sampler A volume, so the balance of the mix does not change. Any boost beyond the available headroom is left out rather than changing the sound design.

## 9.2 Themes, knob styles and visual FX

Built-in themes (18): `OBSIDIAN`, `TR-909`, `ACID 303`, `CRT-98`, `SPIRAL`, `PIANO LED`, `PORCELAIN`, `GAMEBOY`, `MIAMI 84`, `AMBER 82`, `TOXIC BIO`, `SAKURA`, `GOLD MK2`, `TEKNIVAL 23`, `ELECTRIBE EMX`, `MACKIE 1202`, `ACID PHOSPHOR`, `RUST BUNKER`. Custom JSON themes (`.osbtheme`) can be imported and exported from the gear menu or placed in `~/Documents/OldSchoolBox/Themes/`. Each plugin instance stores its theme and knob style and saves them in the DAW project and in `.osb` presets.

- **Knob styles** (3, independent of the theme): `CLASSIC (NOTCH)`, `METALLIC (DOT)`, `VINTAGE (FLUTED)`.
- **Visual FX** (`VIZ`, 5 modes, drawn on the UI thread with no audio cost): `0. OFF`, `1. SUBTLE`, `2. RAVE`, `3. STROBE`, `4. NEGATIVE KICK [CTRL]`. Before leaving `OFF` for the first time a photosensitivity confirmation with an explicit consent checkbox is shown.
- **Window zoom:** 65 % to 200 %. Default theme, knob style, VIZ and zoom for new instances are saved in `OldSchoolBox/OldSchoolBox.settings`.

## 9.3 Export

- **Left-drag `EXPORT>`:** renders a seamless 2-pass, 4-bar, 24-bit stereo WAV through the full master chain, the insert effects, both samplers, `SpiralFx` and the LFOs, and drops it into your DAW.
- **Click `EXPORT>`:** menu with the 4-bar WAV loop, a 4-bar Standard MIDI File (drums on channel 10, `BASS` on 1, `ACID` on 2, with swing, micro-timing and 303 slide, accent and octave) and all 24-bit stereo stems (`01_KICK` to `08_BASS2`, plus `09_SAMPLER_A` and `10_SAMPLER_B` when active).

## 9.4 Keyboard shortcuts

| Key | Action |
|--------|------------------------|
| `Space` | Internal play / stop |
| `1` .. `8` | Quantised mute toggle of channels 1 to 8 |
| `Shift+1` .. `Shift+4` | Quantised mute groups (section 4.6) |
| `Q` `W` `E` `R` | Queue scene `A` `B` `C` `D` |
| `F` | Arm the one-bar fill on the next bar |
| `V` | Quantised `REVERT` |
| `C` | Toggle sampler A (`CHAOS`) |
| `K` | `KILL SUB` (momentary) |
| `T` | Tap tempo (4-tap rolling average, Standalone or host stopped) |
| `[` / `]` | Rotate the selected channel's pattern left or right by one step |
| `Up` / `Down` | Selected channel volume +/-2 % (`Shift`: +/-8 %) |
| `Tab` / `Esc` | Open / close `PRO HUD` |
| `Cmd/Ctrl + Z` | Undo a sequencer edit (`Shift + Cmd/Ctrl + Z`: redo) |

---

# 10. Host Automation and Parameter Units

All 120 parameters are exposed to the host as normalised automation lanes. The text the host shows next to a lane comes from `ParamText.h` and depends on the kind of the parameter. The stored (raw) value is the one in the reference tables: Hz for tunes and cutoffs, seconds for decays, and 0 to 1 (or -1 to +1 for `dj_filter`) for gains, pans, drives and amounts.

## 10.1 Display kinds

| Kind | Shows | Example | Parameters |
|--------|----------------|------------|--------------------|
| `Hz` | frequency with the nearest note name | 60.0 Hz (B1) | `kick_tune`, `snare_tune`, `tom_tune`, `perc1_tune`, `perc2_tune`, `sc_shelf_hz` |
| `Cutoff` | frequency, Hz below 1 kHz and kHz above | 450 Hz, 8.00 kHz | `bass1_cutoff`, `bass2_cutoff` |
| `Seconds` | time, ms below 1 s and s above | 450 ms, 2.00 s | `sc_hold`, `kick_decay`, `snare_decay`, `hats_decay`, `tom_decay`, `perc1_decay`, `perc2_decay`, `bass1_decay`, `bass2_decay`, `sc_release`, `delay_time` |
| `Gain` | linear gain as dB, `-inf dB` at or below 0.0001 | -1.9 dB, +1.9 dB | `chaos_vol`, `chaos_b_vol`, `master_vol`, `vol_0..7` |
| `Db` | direct decibel value (limiter ceiling and trim) | -0.3 dB, +3.0 dB | `master_lim_ceil`, `master_lim_trim` |
| `Pan` | left, centre, right in percent | L 60%, C | `pan_0..7` |
| `DjFilter` | `BYPASS`, or LP / HP with the cutoff | BYPASS, LP 160 Hz, HP 513 Hz | `dj_filter` |
| `Drive` (slope 5) | pre-shaper gain as dB, `Off` below 0.005 | +15.6 dB, Off | `perc1_drive` |
| `Drive` (slope 7.5) | pre-shaper gain as dB, `Off` below 0.005 | +18.6 dB, Off | `master_drive` |
| `Drive` (slope 11) | pre-shaper gain as dB, `Off` below 0.005 | +21.6 dB, Off | `kick_drive` |
| `Percent` | value as a percentage of the range | 50% | every other float parameter |
| `Int`, `Bool` | whole index; `Off` / `On` | `3`, `On` | `sc_curve`, `sc_sync`, `delay_sync`, `chaos_bank`, `chaos_b_bank`, `xy_mode`, `xy_target`; switches |

## 10.2 Conversions

$$
L_{dB} = 20\log_{10} v \qquad D_{dB} = 20\log_{10}(1 + s\,a) \qquad f_{wash}(w) = \begin{cases} 18000\,(160/18000)^{|w|} & w < 0 \\ 35\cdot 215^{\,w} & w > 0 \end{cases}
$$

$v$ is a gain, $a$ a drive amount and $s$ the slope of its law: `perc1_drive` 5, `master_drive` 7.5, `kick_drive` 11. Hz values show a note name from the MIDI number $\mathrm{round}(69 + 12\log_2(f / 440))$, for example 60 Hz reads `60.0 Hz (B1)`. The host also accepts typed text and converts it back.

> Verification: the generator mirrors the display rules in Python and checks the example strings against the ones asserted in `tests/state_probe.cpp` (`testParamTextRoundTrip`); it stops if they differ.

---

# 11. Reference Tables

## 11.1 APVTS parameters

Range and default are shown the way the host displays them (section 10.1); the raw value is the one stored. The type is `Float`, `Log Hz` (logarithmic cutoff, 20 Hz to 20 kHz), `Int` or `Bool`.

### Mixer (channels 1-8)

| Parameter | ID | Type | Range | Default | Unit |
|------------|------------|--------|--------------------|------------|--------|
| Kick Volume | `vol_0` | Float | -inf dB .. 0.0 dB | `-1.9 dB` | dB |
| Snare Volume | `vol_1` | Float | -inf dB .. 0.0 dB | `-1.9 dB` | dB |
| Hats Volume | `vol_2` | Float | -inf dB .. 0.0 dB | `-1.9 dB` | dB |
| Tom Volume | `vol_3` | Float | -inf dB .. 0.0 dB | `-1.9 dB` | dB |
| Perc1 Volume | `vol_4` | Float | -inf dB .. 0.0 dB | `-1.9 dB` | dB |
| Perc2 Volume | `vol_5` | Float | -inf dB .. 0.0 dB | `-1.9 dB` | dB |
| Bass1 Volume | `vol_6` | Float | -inf dB .. 0.0 dB | `-1.9 dB` | dB |
| Bass2 Volume | `vol_7` | Float | -inf dB .. 0.0 dB | `-1.9 dB` | dB |
| Kick Pan | `pan_0` | Float | L 100% .. R 100% | `C` | L / C / R |
| Snare Pan | `pan_1` | Float | L 100% .. R 100% | `C` | L / C / R |
| Hats Pan | `pan_2` | Float | L 100% .. R 100% | `C` | L / C / R |
| Tom Pan | `pan_3` | Float | L 100% .. R 100% | `C` | L / C / R |
| Perc1 Pan | `pan_4` | Float | L 100% .. R 100% | `C` | L / C / R |
| Perc2 Pan | `pan_5` | Float | L 100% .. R 100% | `C` | L / C / R |
| Bass1 Pan | `pan_6` | Float | L 100% .. R 100% | `C` | L / C / R |
| Bass2 Pan | `pan_7` | Float | L 100% .. R 100% | `C` | L / C / R |

### Kick (channel 1)

| Parameter | ID | Type | Range | Default | Unit |
|------------|------------|--------|--------------------|------------|--------|
| Kick Tune | `kick_tune` | Float | 40.0 Hz (D#1) .. 120.0 Hz (B2) | `60.0 Hz (B1)` | Hz (note) |
| Kick Decay | `kick_decay` | Float | 50 ms .. 800 ms | `450 ms` | s / ms |
| Kick Punch | `kick_punch` | Float | 0% .. 100% | `40%` | % |
| Kick PitchEnv | `kick_pitchenv` | Float | 0% .. 100% | `80%` | % |
| Kick Drive | `kick_drive` | Float | Off .. +21.6 dB | `+12.7 dB` | dB |
| Kick Sub | `kick_sub` | Float | 0% .. 100% | `50%` | % |
| Kick Rumble | `kick_rumble` | Float | 0% .. 100% | `0%` | % |

### Snare (channel 2)

| Parameter | ID | Type | Range | Default | Unit |
|------------|------------|--------|--------------------|------------|--------|
| Snare Tune | `snare_tune` | Float | 100 Hz (G2) .. 400 Hz (G4) | `185 Hz (F#3)` | Hz (note) |
| Snare Decay | `snare_decay` | Float | 40 ms .. 400 ms | `180 ms` | s / ms |
| Snare Snap | `snare_snap` | Float | 0% .. 100% | `50%` | % |
| Snare Noise | `snare_noise` | Float | 0% .. 100% | `60%` | % |

### Hats (channel 3)

| Parameter | ID | Type | Range | Default | Unit |
|------------|------------|--------|--------------------|------------|--------|
| Hats Decay | `hats_decay` | Float | 10 ms .. 500 ms | `80 ms` | s / ms |
| Hats Tone | `hats_tone` | Float | 0% .. 100% | `50%` | % |
| Hats Body | `hats_body` | Float | 0% .. 100% | `30%` | % |

### Tom (channel 4)

| Parameter | ID | Type | Range | Default | Unit |
|------------|------------|--------|--------------------|------------|--------|
| Tom Tune | `tom_tune` | Float | 50 Hz (G1) .. 200 Hz (G3) | `90 Hz (F#2)` | Hz (note) |
| Tom Decay | `tom_decay` | Float | 80 ms .. 600 ms | `300 ms` | s / ms |
| Tom PitchEnv | `tom_pitchenv` | Float | 0% .. 100% | `65%` | % |
| Tom Attack | `tom_attack` | Float | 0% .. 100% | `20%` | % |

### Perc 1 (channel 5)

| Parameter | ID | Type | Range | Default | Unit |
|------------|------------|--------|--------------------|------------|--------|
| Perc1 Tune | `perc1_tune` | Float | 200 Hz (G3) .. 2000 Hz (B6) | `600 Hz (D5)` | Hz (note) |
| Perc1 Decay | `perc1_decay` | Float | 20 ms .. 300 ms | `100 ms` | s / ms |
| Perc1 Detune | `perc1_detune` | Float | 0% .. 100% | `40%` | % |
| Perc1 Drive | `perc1_drive` | Float | Off .. +15.6 dB | `+8.0 dB` | dB |

### Perc 2 (channel 6)

| Parameter | ID | Type | Range | Default | Unit |
|------------|------------|--------|--------------------|------------|--------|
| Perc2 Tune | `perc2_tune` | Float | 100 Hz (G2) .. 800 Hz (G5) | `350 Hz (F4)` | Hz (note) |
| Perc2 Decay | `perc2_decay` | Float | 20 ms .. 350 ms | `120 ms` | s / ms |
| Perc2 Noise | `perc2_noise` | Float | 0% .. 100% | `50%` | % |
| Perc2 Pitch | `perc2_pitch` | Float | 0% .. 100% | `40%` | % |

### Bass, offbeat 303 (channel 7)

| Parameter | ID | Type | Range | Default | Unit |
|------------|------------|--------|--------------------|------------|--------|
| Bass1 Cutoff | `bass1_cutoff` | Log Hz | 20.0 Hz .. 20.00 kHz | `450 Hz` | Hz, log |
| Bass1 Reso | `bass1_reso` | Float | 0% .. 100% | `55%` | % |
| Bass1 EnvMod | `bass1_envmod` | Float | 0% .. 100% | `45%` | % |
| Bass1 Decay | `bass1_decay` | Float | 10 ms .. 1.00 s | `220 ms` | s / ms |
| Bass1 Accent | `bass1_accent` | Float | 0% .. 100% | `35%` | % |

### Acid, 303 (channel 8)

| Parameter | ID | Type | Range | Default | Unit |
|------------|------------|--------|--------------------|------------|--------|
| Bass2 Cutoff | `bass2_cutoff` | Log Hz | 20.0 Hz .. 20.00 kHz | `400 Hz` | Hz, log |
| Bass2 Reso | `bass2_reso` | Float | 0% .. 100% | `65%` | % |
| Bass2 EnvMod | `bass2_envmod` | Float | 0% .. 100% | `55%` | % |
| Bass2 Decay | `bass2_decay` | Float | 10 ms .. 1.00 s | `200 ms` | s / ms |
| Bass2 Accent | `bass2_accent` | Float | 0% .. 100% | `50%` | % |

### Sidechain (kick to bass)

| Parameter | ID | Type | Range | Default | Unit |
|------------|------------|--------|--------------------|------------|--------|
| SC Bass1 Amt | `sc_bass1` | Float | 0% .. 100% | `50%` | % |
| SC Bass2 Amt | `sc_bass2` | Float | 0% .. 100% | `30%` | % |
| SC Release | `sc_release` | Float | 10 ms .. 500 ms | `150 ms` | s / ms |
| SC Hold | `sc_hold` | Float | 0 ms .. 80 ms | `0 ms` | s / ms |
| SC Curve | `sc_curve` | Int | 0 .. 3 | `0` | index |
| SC Sync | `sc_sync` | Int | 0 .. 5 | `0` | index |
| SC Ghost Kick | `sc_ghost` | Bool | Off / On | `On` | Off / On |
| SC Bass1 Low-Band | `sc_bass1_lowband` | Bool | Off / On | `On` | Off / On |
| SC Bass2 Low-Band | `sc_bass2_lowband` | Bool | Off / On | `Off` | Off / On |
| SC Shelf Hz | `sc_shelf_hz` | Float | 80 Hz (D#2) .. 320 Hz (D#4) | `150 Hz (D3)` | Hz (note) |
| SC FX Depth | `sc_fx_depth` | Float | 0% .. 100% | `45%` | % |
| SC Sampler Depth | `sc_sampler_depth` | Float | 0% .. 100% | `45%` | % |
| SC Tom/Perc Depth | `sc_tom_depth` | Float | 0% .. 100% | `0%` | % |

### Global and timing

| Parameter | ID | Type | Range | Default | Unit |
|------------|------------|--------|--------------------|------------|--------|
| Swing | `swing` | Float | 0% .. 100% | `0%` | % |
| MIDI Out | `midi_out` | Bool | Off / On | `Off` | Off / On |

### Master chain and sound-system effects

| Parameter | ID | Type | Range | Default | Unit |
|------------|------------|--------|--------------------|------------|--------|
| Drive | `master_drive` | Float | Off .. +18.6 dB | `Off` | dB |
| Delay Time | `delay_time` | Float | 10 ms .. 2.00 s | `375 ms` | s / ms |
| Delay Feedback | `delay_fb` | Float | 0% .. 90% | `40%` | % |
| Delay Mix | `delay_mix` | Float | 0% .. 100% | `0%` | % |
| Delay Sync | `delay_sync` | Int | 0 .. 6 | `0` | index |
| Reverb Size | `reverb_size` | Float | 0% .. 100% | `55%` | % |
| Reverb Mix | `reverb_mix` | Float | 0% .. 100% | `0%` | % |
| Comp Amount | `comp_amount` | Float | 0% .. 100% | `0%` | % |
| Tight Bass | `tight` | Bool | Off / On | `Off` | Off / On |
| Dub Throw | `dub_throw` | Bool | Off / On | `Off` | Off / On |
| Spiral Drive | `spiral_drive` | Float | 0% .. 100% | `35%` | % |
| Mono <120Hz | `mono_sub` | Bool | Off / On | `On` | Off / On |
| DJ Wash Filter | `dj_filter` | Float | LP 160 Hz .. HP 7.53 kHz | `BYPASS` | LP / HP, Hz |
| Kill Low | `iso_kill_low` | Bool | Off / On | `Off` | Off / On |
| Kill Mid | `iso_kill_mid` | Bool | Off / On | `Off` | Off / On |
| Kill High | `iso_kill_high` | Bool | Off / On | `Off` | Off / On |
| Master Volume | `master_vol` | Float | -inf dB .. +1.9 dB | `0.0 dB` | dB |
| Master Pre-Clip | `master_clip` | Float | 0% .. 100% | `0%` | % |
| Master Limiter | `master_lim_on` | Bool | Off / On | `On` | Off / On |
| Master Ceiling | `master_lim_ceil` | Float | -3.0 dB .. -0.3 dB | `-0.3 dB` | dB |
| Master Lim Trim | `master_lim_trim` | Float | -6.0 dB .. +6.0 dB | `0.0 dB` | dB |
| Glue NY Mix | `master_comp_mix` | Float | 0% .. 100% | `100%` | % |
| Drive Post-FX | `master_drive_post` | Bool | Off / On | `Off` | Off / On |
| Master FX Bypass | `master_fx_bypass` | Bool | Off / On | `Off` | Off / On |
| Master Mono Check | `master_mono_check` | Bool | Off / On | `Off` | Off / On |
| Master Dim -18dB | `master_dim` | Bool | Off / On | `Off` | Off / On |

`delay_sync` is an index into the divisions of section 7.3: `0` = free, `1` = `1/4`, `2` = `1/8`, `3` = `1/8d`, `4` = `1/16`, `5` = `1/16d`, `6` = `1/32`.

### AUTO mode

| Parameter | ID | Type | Range | Default | Unit |
|------------|------------|--------|--------------------|------------|--------|
| Auto Mode | `auto_enable` | Bool | Off / On | `Off` | Off / On |
| Auto Mutation | `auto_mutation` | Float | 0% .. 100% | `40%` | % |
| Auto Drift | `auto_drift` | Float | 0% .. 100% | `35%` | % |

### Sampler A

| Parameter | ID | Type | Range | Default | Unit |
|------------|------------|--------|--------------------|------------|--------|
| Chaos Bus | `chaos_enable` | Bool | Off / On | `Off` | Off / On |
| Chaos Bank | `chaos_bank` | Int | 0 .. 8 | `0` | index |
| Chaos Density | `chaos_density` | Float | 0% .. 100% | `45%` | % |
| Chaos Gate | `chaos_gate` | Float | 0% .. 100% | `50%` | % |
| Chaos Grit | `chaos_grit` | Float | 0% .. 100% | `45%` | % |
| Chaos Pitch | `chaos_pitch` | Float | 0% .. 100% | `35%` | % |
| Chaos Volume | `chaos_vol` | Float | -inf dB .. 0.0 dB | `-3.7 dB` | dB |
| Sampler A Clean | `chaos_clean` | Bool | Off / On | `Off` | Off / On |
| Sampler A Duck | `chaos_duck` | Bool | Off / On | `On` | Off / On |

Bank index: `0` = `WHISTLE_98`, `1` = `SIREN_23`, `2` = `RADIO_VOX`, `3` = `ACID_GLITCH`, `4` = `IND_CLANG`, `5` = `LASER_8B`, `6` = `TRAIN_HRN`, `7` = `METAL_SCRP`, `8` = `CUSTOM_WAV`.

### Sampler B

| Parameter | ID | Type | Range | Default | Unit |
|------------|------------|--------|--------------------|------------|--------|
| Sampler B Bus | `chaos_b_enable` | Bool | Off / On | `Off` | Off / On |
| Sampler B Bank | `chaos_b_bank` | Int | 0 .. 8 | `1` | index |
| Sampler B Density | `chaos_b_density` | Float | 0% .. 100% | `40%` | % |
| Sampler B Gate | `chaos_b_gate` | Float | 0% .. 100% | `50%` | % |
| Sampler B Grit | `chaos_b_grit` | Float | 0% .. 100% | `35%` | % |
| Sampler B Pitch | `chaos_b_pitch` | Float | 0% .. 100% | `35%` | % |
| Sampler B Volume | `chaos_b_vol` | Float | -inf dB .. 0.0 dB | `-3.7 dB` | dB |
| Sampler B Clean | `chaos_b_clean` | Bool | Off / On | `Off` | Off / On |
| Sampler B Duck | `chaos_b_duck` | Bool | Off / On | `On` | Off / On |

Bank index: `0` = `WHISTLE_98`, `1` = `SIREN_23`, `2` = `RADIO_VOX`, `3` = `ACID_GLITCH`, `4` = `IND_CLANG`, `5` = `LASER_8B`, `6` = `TRAIN_HRN`, `7` = `METAL_SCRP`, `8` = `CUSTOM_WAV`.

### Chaosillator XY pad

| Parameter | ID | Type | Range | Default | Unit |
|------------|------------|--------|--------------------|------------|--------|
| XY Pad X | `xy_x` | Float | 0% .. 100% | `50%` | % |
| XY Pad Y | `xy_y` | Float | 0% .. 100% | `50%` | % |
| XY Pad Mix | `xy_mix` | Float | 0% .. 100% | `100%` | % |
| XY Mode | `xy_mode` | Int | 0 .. 3 | `0` | index |
| XY Target | `xy_target` | Int | 0 .. 12 | `0` | index |
| XY Hold | `xy_hold` | Bool | Off / On | `Off` | Off / On |

## 11.2 MIDI controller CC presets

Each table lists the CC number and the parameter id it controls.

### Standard / Generic 16-Knob

| CC | Parameter ID | CC | Parameter ID |
|----|------------|----|------------|
| CC 14 | `kick_tune` | CC 31 | `bass2_accent` |
| CC 15 | `kick_decay` | CC 40 | `master_drive` |
| CC 16 | `kick_punch` | CC 41 | `comp_amount` |
| CC 17 | `kick_drive` | CC 42 | `dj_filter` |
| CC 18 | `kick_pitchenv` | CC 43 | `delay_mix` |
| CC 19 | `kick_sub` | CC 44 | `delay_fb` |
| CC 20 | `snare_tune` | CC 45 | `reverb_mix` |
| CC 21 | `snare_snap` | CC 46 | `reverb_size` |
| CC 22 | `bass1_cutoff` | CC 47 | `master_vol` |
| CC 23 | `bass1_reso` | CC 102 | `vol_0` |
| CC 24 | `bass1_envmod` | CC 103 | `vol_1` |
| CC 25 | `bass1_decay` | CC 104 | `vol_2` |
| CC 26 | `bass1_accent` | CC 105 | `vol_3` |
| CC 27 | `bass2_cutoff` | CC 106 | `vol_4` |
| CC 28 | `bass2_reso` | CC 107 | `vol_5` |
| CC 29 | `bass2_envmod` | CC 108 | `vol_6` |
| CC 30 | `bass2_decay` | CC 109 | `vol_7` |

### Novation LaunchControl XL

| CC | Parameter ID | CC | Parameter ID |
|----|------------|----|------------|
| CC 13 | `kick_tune` | CC 49 | `master_drive` |
| CC 14 | `kick_decay` | CC 50 | `comp_amount` |
| CC 15 | `kick_punch` | CC 51 | `dj_filter` |
| CC 16 | `kick_drive` | CC 52 | `delay_mix` |
| CC 17 | `snare_tune` | CC 53 | `delay_fb` |
| CC 18 | `snare_snap` | CC 54 | `reverb_mix` |
| CC 19 | `hats_decay` | CC 55 | `chaos_grit` |
| CC 20 | `hats_tone` | CC 56 | `master_vol` |
| CC 29 | `bass1_cutoff` | CC 77 | `vol_0` |
| CC 30 | `bass1_reso` | CC 78 | `vol_1` |
| CC 31 | `bass1_envmod` | CC 79 | `vol_2` |
| CC 32 | `bass1_decay` | CC 80 | `vol_3` |
| CC 33 | `bass2_cutoff` | CC 81 | `vol_4` |
| CC 34 | `bass2_reso` | CC 82 | `vol_5` |
| CC 35 | `bass2_envmod` | CC 83 | `vol_6` |
| CC 36 | `bass2_decay` | CC 84 | `vol_7` |

### Akai MidiMix

| CC | Parameter ID | CC | Parameter ID |
|----|------------|----|------------|
| CC 16 | `kick_tune` | CC 47 | `bass1_envmod` |
| CC 17 | `kick_punch` | CC 48 | `delay_fb` |
| CC 18 | `master_drive` | CC 49 | `vol_4` |
| CC 19 | `vol_0` | CC 50 | `bass1_reso` |
| CC 20 | `kick_decay` | CC 51 | `bass1_decay` |
| CC 21 | `kick_sub` | CC 52 | `reverb_mix` |
| CC 22 | `comp_amount` | CC 53 | `vol_5` |
| CC 23 | `vol_1` | CC 54 | `bass2_cutoff` |
| CC 24 | `kick_drive` | CC 55 | `bass2_envmod` |
| CC 25 | `hats_decay` | CC 56 | `chaos_vol` |
| CC 26 | `dj_filter` | CC 57 | `vol_6` |
| CC 27 | `vol_2` | CC 58 | `bass2_reso` |
| CC 28 | `snare_snap` | CC 59 | `bass2_decay` |
| CC 29 | `hats_tone` | CC 60 | `chaos_b_vol` |
| CC 30 | `delay_mix` | CC 61 | `vol_7` |
| CC 31 | `vol_3` | CC 62 | `master_vol` |
| CC 46 | `bass1_cutoff` |  |  |

### Live 303 + Master (Compact 16)

| CC | Parameter ID | CC | Parameter ID |
|----|------------|----|------------|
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
|----|------------|----|------------|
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
|----|------------|----|------------|
| CC 14 | `master_vol` | CC 23 | `bass2_decay` |
| CC 15 | `delay_fb` | CC 48 | `kick_tune` |
| CC 16 | `bass1_cutoff` | CC 49 | `kick_drive` |
| CC 17 | `bass1_reso` | CC 50 | `kick_rumble` |
| CC 18 | `bass1_envmod` | CC 51 | `master_drive` |
| CC 19 | `bass1_decay` | CC 52 | `comp_amount` |
| CC 20 | `bass2_cutoff` | CC 53 | `dj_filter` |
| CC 21 | `bass2_reso` | CC 54 | `delay_mix` |
| CC 22 | `bass2_envmod` | CC 55 | `reverb_mix` |

### Behringer BCR2000 (32-Rot Tekno)

| CC | Parameter ID | CC | Parameter ID |
|----|------------|----|------------|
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
|----|------------|----|------------|
| CC 4 | `kick_drive` | CC 12 | `delay_mix` |
| CC 5 | `kick_rumble` | CC 13 | `delay_fb` |
| CC 6 | `master_drive` | CC 14 | `reverb_mix` |
| CC 7 | `dj_filter` | CC 15 | `master_vol` |
| CC 8 | `bass1_cutoff` | CC 16 | `vol_0` |
| CC 9 | `bass1_reso` | CC 17 | `vol_1` |
| CC 10 | `bass2_cutoff` | CC 18 | `vol_6` |
| CC 11 | `bass2_reso` | CC 19 | `vol_7` |

### Arturia BeatStep (16 Encoders)

| CC | Parameter ID | CC | Parameter ID |
|----|------------|----|------------|
| CC 10 | `kick_tune` | CC 74 | `kick_drive` |
| CC 16 | `bass2_envmod` | CC 75 | `bass1_reso` |
| CC 17 | `master_drive` | CC 76 | `snare_snap` |
| CC 18 | `bass2_cutoff` | CC 77 | `hats_decay` |
| CC 19 | `bass2_reso` | CC 79 | `delay_mix` |
| CC 71 | `kick_rumble` | CC 91 | `dj_filter` |
| CC 72 | `reverb_mix` | CC 93 | `perc1_drive` |
| CC 73 | `bass1_cutoff` | CC 114 | `bass1_envmod` |

### Faderfox EC4 / PC12

| CC | Parameter ID | CC | Parameter ID |
|----|------------|----|------------|
| CC 0 | `kick_tune` | CC 8 | `bass2_cutoff` |
| CC 1 | `kick_decay` | CC 9 | `bass2_reso` |
| CC 2 | `kick_drive` | CC 10 | `bass2_envmod` |
| CC 3 | `kick_rumble` | CC 11 | `bass2_decay` |
| CC 4 | `bass1_cutoff` | CC 12 | `master_drive` |
| CC 5 | `bass1_reso` | CC 13 | `dj_filter` |
| CC 6 | `bass1_envmod` | CC 14 | `delay_mix` |
| CC 7 | `bass1_decay` | CC 15 | `reverb_mix` |

### MidiCam DJ (Webcam Air Controller)

| CC | Parameter ID | CC | Parameter ID |
|----|------------|----|------------|
| CC 14 | `kick_tune` | CC 44 | `delay_fb` |
| CC 15 | `kick_decay` | CC 45 | `reverb_mix` |
| CC 16 | `kick_punch` | CC 46 | `reverb_size` |
| CC 17 | `kick_drive` | CC 47 | `master_vol` |
| CC 18 | `kick_pitchenv` | CC 48 | `dub_throw` |
| CC 19 | `kick_rumble` | CC 49 | `iso_kill_low` |
| CC 22 | `bass1_cutoff` | CC 50 | `iso_kill_mid` |
| CC 23 | `bass1_reso` | CC 51 | `iso_kill_high` |
| CC 24 | `bass1_envmod` | CC 56 | `chaos_vol` |
| CC 25 | `bass1_decay` | CC 57 | `chaos_grit` |
| CC 26 | `bass1_accent` | CC 58 | `chaos_b_vol` |
| CC 27 | `bass2_cutoff` | CC 102 | `vol_0` |
| CC 28 | `bass2_reso` | CC 103 | `vol_1` |
| CC 29 | `bass2_envmod` | CC 104 | `vol_2` |
| CC 30 | `bass2_decay` | CC 105 | `vol_3` |
| CC 31 | `bass2_accent` | CC 106 | `vol_4` |
| CC 40 | `master_drive` | CC 107 | `vol_5` |
| CC 41 | `comp_amount` | CC 108 | `vol_6` |
| CC 42 | `dj_filter` | CC 109 | `vol_7` |
| CC 43 | `delay_mix` |  |  |

## 11.3 Where each formula comes from

File and symbol of the C++ source for every formula in this manual. At generation time the generator reads the numbers from these files and refuses to continue if the cited code has changed.

| N | Formula | Source |
|----|--------------------|--------------------------------|
| 1 | Kick pitch and sub frequency | `src/voices/KickVoice.h, KickVoice::tick (extraPitch, pitchSweep, bodyEnv, subFreq)` |
| 2 | Kick envelopes and mix | `src/voices/KickVoice.h, KickVoice::noteOn (bodyDecayCoeff, subDecayCoeff) and tick (core dry mix)` |
| 3 | 303 filter cutoff | `src/voices/BassVoice.h, BassVoice::tick (envOct, accentOct, baseCutoff, modCutoff)` |
| 4 | 303 resonance, feedback gain and envelopes | `src/voices/BassVoice.h, BassVoice::tick (cachedBaseReso), computeLadderCoeffs (k), updateEnvelopeCoeffs, accentSweepTau` |
| 5 | Kick sidechain and effect ducking | `src/core/VoiceBank.h (sidechain ducker), src/core/DuckShelf.h, src/core/VoiceBank.cpp (fxDuck.trigger, fxDuck.prepare)` |
| 6 | Swing and micro-timing | `src/core/TransportSync.h, TransportSync::process (swingFactor, ppqPerPair, nominalPpq, scheduledPpq)` |
| 7 | Probability, humanise and 303 note | `src/core/TransportSync.h, TransportSync::process (probability gate, humanise, bass note and accent)` |
| 8 | Euclidean hit positions | `src/core/Euclidean.h (position of hit i)` |
| 9 | LFO modulation | `src/core/BeatLfo.h (update, evalWave), src/core/VoiceBank.cpp (modulated parameter value)` |
| 10 | Sampler GRIT | `src/core/ChaosSampleBus.h, ChaosSampleBus::process (srStep, sample-and-hold blend, drive)` |
| 11 | Sampler deck transpose | `src/core/ChaosSampleBus.h, ChaosSampleBus::process (deckPitchMul)` |
| 12 | Pan law and volume in dB | `src/PluginProcessor.cpp, processBlock (cL, cR); src/core/ParamText.h (Gain text)` |
| 13 | Low mono fold | `src/PluginProcessor.cpp, processBlock (per-voice mono crossover)` |
| 14 | Master drive | `src/core/MasterDrive.h, saturateMackie (driveGain, pre, shaped, wet, engage)` |
| 15 | Master drive output mix | `src/core/MasterDrive.h, saturateMackie (bite, final mix, compensation)` |
| 16 | SpiralFx parameters | `src/core/SpiralFx.h, SpiralFx::process (delay time, driveGain, fbAmt)` |
| 17 | Synced delay time | `src/PluginProcessor.cpp, processBlock (delayTimeSec, divMul)` |
| 18 | Delay feedback saturation and wet return | `src/PluginProcessor.cpp, processBlock (delay feedback write, wet return)` |
| 19 | Reverb decay, damping and parallel send | `src/core/PlateReverb.h, prepare/setParams; src/PluginProcessor.cpp, processBlock (sendAmt, wetGain)` |
| 20 | Glue compressor settings | `src/core/GlueCompressor.h, updateCoeffs (thresholdDb, ratio, kneeDb, makeupDb)` |
| 21 | Glue compressor gain computer | `src/core/GlueCompressor.h, GlueCompressor::process (soft knee, gain)` |
| 22 | Mono-maker (phase-aligned AP2/LR4) | `src/PluginProcessor.cpp, processBlock (M/S mono-maker, midAligned, sideAligned, sideOut)` |
| 23 | Chaosillator FILT mode | `src/core/Chaosillator.h, processBlock (FILT mode: lpFc, hpFc, k)` |
| 24 | Chaosillator DUB, CRUSH and GATE modes | `src/core/Chaosillator.h, processBlock (DUB, CRUSH, GATE modes)` |
| 25 | DJ wash cutoff, damping and mix | `src/PluginProcessor.cpp, processBlock (cachedDjK, cachedDjMix, fc); src/core/ParamText.h (djCutoffHz)` |
| 26 | Limiter gain reduction and ceiling | `src/core/MasterLimiter.h, process (soft knee, softCeil); src/PluginProcessor.cpp (setCeilingDb, setHeadroomDb)` |
| 27 | Short-term loudness readout | `src/core/OutputAnalyzer.h, closeSubBlock (P_j: sum of the K-weighted L^2 + R^2 of sub-block j)` |
| 28 | Preset loudness trim | `src/core/FactoryPresets.h, applyLoudnessTrim` |
| 29 | Host text conversions | `src/core/ParamText.h (Gain, Drive, djCutoffHz)` |
