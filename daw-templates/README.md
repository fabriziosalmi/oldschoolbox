# OldSchoolBox — DAW & Controller Templates

Ready-to-use MIDI CC maps and controller templates for Ableton Live, Bitwig Studio, Logic Pro, Reaper, and FL Studio.

## Quick Setup in OldSchoolBox
Open the **Settings Gear (`[⚙]`)** in the top bar -> **MIDI Controller CC Presets** and select any of the 11 built-in hardware/virtual presets:
- **Standard / Generic 16-Knob** (matches `ableton-live/UserConfiguration.txt` and `generic-daw/`)
- **Novation LaunchControl XL** (Factory Template 1)
- **Akai MidiMix**
- **Live 303 + Master (Compact 16)**
- **Korg nanoKONTROL2**, **Akai APC40 MKII**, **Behringer BCR2000**, **Allen & Heath Xone:K2**, **Arturia BeatStep**, **Faderfox EC4 / PC12**
- **MidiCam DJ (Webcam Air Controller)** (39-CC superset with `kick_rumble`, `dub_throw`, 3-band isolator kills, and Dual Sampler A/B)

All mappings are saved automatically inside your DAW project/preset state and work even with the plugin window closed.

## MIDI Note & Channel Map
| Target | Channel | MIDI Note |
|---|---|---|
| `1 KICK 909` | Any except 1 & 2 (e.g. Ch 10) | `36` (C1) |
| `2 SNARE` | Any except 1 & 2 (e.g. Ch 10) | `38` (D1) |
| `3 HATS` | Any except 1 & 2 (e.g. Ch 10) | `42` (F#1) |
| `4 TOM` | Any except 1 & 2 (e.g. Ch 10) | `45` (A1) |
| `5 PERC 1` | Any except 1 & 2 (e.g. Ch 10) | `48` (C2) |
| `6 PERC 2` | Any except 1 & 2 (e.g. Ch 10) | `50` (D2) |
| `7 BASS 1 303` | **Ch 1** | Melodic Notes (`C1..C4`) |
| `8 BASS 2 303` | **Ch 2** | Melodic Notes (`C1..C4`) |

## Performance Control (MIDI Channel 16)
Send Note-On messages on **MIDI Channel 16** from a pad controller or DAW clip:
- **Notes `36..43`** (`C1..G1`): Toggle **Mute** on Channels `1..8`
- **Notes `44..51`** (`G#1..D#2`): Toggle **Solo** on Channels `1..8`
- **Notes `52..55`** (`E2..G2`): Queue **Scene A..D**
- **Note `56`** (`G#2`): Toggle **FILL**
- **Note `57`** (`A2`): Toggle **Play / Stop**
- **CC `110`** (Ch 16): Absolute Mute Mask low nibble (`bits 0..3`: Channels `1..4`, `1` = muted), queued via `QNT`
- **CC `111`** (Ch 16): Absolute Mute Mask high nibble (`bits 4..7`: Channels `5..8`, `1` = muted), queued via `QNT`
- **CC `112`** (Ch 16): Set Quantize Division (`0` = `OFF`, `1` = `1/4B`, `2` = `1B`, `3` = `1/2B`)

## Ableton Live Installation
1. Copy `daw-templates/ableton-live/UserConfiguration.txt` into:
   - **macOS**: `~/Music/Ableton/User Library/Remote Scripts/OldSchoolBox/UserConfiguration.txt`
   - **Windows**: `Documents\Ableton\User Library\Remote Scripts\OldSchoolBox\UserConfiguration.txt`
2. Restart Ableton Live -> **Settings -> Link, Tempo & MIDI -> Control Surface -> OldSchoolBox**.
3. In OldSchoolBox, open **Settings Gear (`[⚙]`) -> MIDI Controller CC Presets -> Standard / Generic 16-Knob**.

## Other DAWs (Reaper, Bitwig, Logic Pro, FL Studio)
Import or reference `daw-templates/generic-daw/oldschoolbox_cc_map.csv` or `.json`.
