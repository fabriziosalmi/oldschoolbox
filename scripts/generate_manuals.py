#!/usr/bin/env python3
"""Procedural Manual Generator for OldSchoolBox MKII.

Single source of truth: extracts version, plugin codes, all APVTS parameters
(ranges, steps, defaults), bus layout, MIDI note & 10 CC controller presets,
BeatLFO rates/waves/targets, 8x2 Channel Insert FX, ChaosSampleBus banks/loops,
Chaosillator modes/targets, Acid Scales, 12 Factory Presets, and all 18 hardware
themes directly from C++.

Generates:
  - docs/manual/OldSchoolBox-Manual-EN.md
  - docs/manual/OldSchoolBox-Manual-IT.md
  - Optional hardware-grade PDFs (via pandoc + typst template) into --out-dir
    so PDFs stay out of Git history and ship as GitHub Release assets.
"""

from __future__ import annotations

import argparse
import datetime
import pathlib
import re
import subprocess
import sys
from dataclasses import dataclass

ROOT = pathlib.Path(__file__).resolve().parent.parent


@dataclass
class Param:
    id_str: str
    name: str
    kind: str
    range_str: str
    default: str
    group: str


def read_text(rel: str) -> str:
    return (ROOT / rel).read_text(encoding="utf-8")


def extract_cmake() -> dict[str, str]:
    txt = read_text("CMakeLists.txt")
    ver = re.search(r"project\(OldSchoolBox\s+VERSION\s+([0-9.]+)\)", txt)
    comp = re.search(r'COMPANY_NAME\s+"([^"]+)"', txt)
    mcode = re.search(r"PLUGIN_MANUFACTURER_CODE\s+(\w+)", txt)
    pcode = re.search(r"PLUGIN_CODE\s+(\w+)", txt)
    return {
        "version": ver.group(1) if ver else "0.0.0",
        "company": comp.group(1) if comp else "Fabrizio Salmi",
        "mfg_code": mcode.group(1) if mcode else "Fblb",
        "plugin_code": pcode.group(1) if pcode else "Osb0",
    }


def extract_param_ids() -> dict[str, str]:
    txt = read_text("src/core/ParamIds.h")
    out: dict[str, str] = {}
    for m in re.finditer(r'constexpr\s+const\s+char\*\s+(\w+)\s*=\s*"([^"]+)"', txt):
        out[m.group(1)] = m.group(2)
    return out


def extract_buses() -> tuple[list[str], dict[str, int]]:
    txt = read_text("src/core/BusLayout.h")
    m_names = re.search(r"NAMES\[\]\s*=\s*\{([^}]+)\}", txt)
    buses = re.findall(r'"([^"]+)"', m_names.group(1)) if m_names else []
    midi: dict[str, int] = {}
    m_ns = re.search(r"namespace\s+MidiMap\s*\{([^}]+)\}", txt, re.S)
    if m_ns:
        for m in re.finditer(r"constexpr\s+int\s+(\w+)\s*=\s*(\d+)", m_ns.group(1)):
            midi[m.group(1)] = int(m.group(2))
    return buses, midi


def clean_num(s: str) -> str:
    s = s.strip().rstrip("fF")
    if s.endswith("."):
        s += "0"
    return s


def extract_params(id_map: dict[str, str], buses: list[str]) -> list[Param]:
    txt = read_text("src/core/ParamLayout.cpp")
    params: list[Param] = []

    # 8 channel volumes & pans
    for i, b in enumerate(buses):
        params.append(Param(f"vol_{i}", f"{b} Volume", "Float", "0.0 .. 1.0", "0.8", "Mixer (Channels 1-8)"))
    for i, b in enumerate(buses):
        params.append(Param(f"pan_{i}", f"{b} Pan", "Float", "0.0 (L) .. 0.5 (C) .. 1.0 (R)", "0.5", "Mixer (Channels 1-8)"))

    group_map = [
        ("KICK_", "Voice 1: KICK"),
        ("SNARE_", "Voice 2: SNARE"),
        ("HATS_", "Voice 3: HATS"),
        ("TOM_", "Voice 4: TOM"),
        ("PERC1_", "Voice 5: PERC 1 (Metallic FM)"),
        ("PERC2_", "Voice 6: PERC 2 (Noise/Tone)"),
        ("BASS1_", "Voice 7: BASS (303 Offbeat)"),
        ("BASS2_", "Voice 8: ACID (303 Acid)"),
        ("SC_", "Sidechain (Kick -> Bass)"),
        ("SWING", "Global & Timing"),
        ("MIDI_OUT", "Global & Timing"),
        ("AUTO_", "AUTO Mode (Heuristic Evolution)"),
        ("CHAOS_B_", "Sampler B (Underground Sample Bus B)"),
        ("CHAOS_", "Sampler A (Underground Sample Bus A)"),
        ("MASTER_", "Master Chain & Sound System FX"),
        ("DELAY_", "Master Chain & Sound System FX"),
        ("REVERB_", "Master Chain & Sound System FX"),
        ("COMP_", "Master Chain & Sound System FX"),
        ("TIGHT", "Master Chain & Sound System FX"),
        ("DUB_THROW", "Master Chain & Sound System FX"),
        ("SPIRAL_", "Master Chain & Sound System FX"),
        ("MONO_SUB", "Master Chain & Sound System FX"),
        ("DJ_FILTER", "Master Chain & Sound System FX"),
        ("ISO_KILL_", "Master Chain & Sound System FX"),
    ]

    def classify(sym: str) -> str:
        for pref, g in group_map:
            if sym.startswith(pref):
                return g
        return "Other"

    # Preserve declaration order in ParamLayout.cpp
    pattern = re.compile(
        r'addF\(ParamId::(\w+),\s*"([^"]+)",\s*([^,]+),\s*([^,]+),\s*([^,]+),\s*([^)]+)\)'
        r'|AudioParameterFloat>\(\s*juce::ParameterID\{\s*ParamId::(\w+),\s*1\s*\},\s*"([^"]+)",\s*makeLogCutoffRange\(\),\s*([^,)]+)[,)]'
        r'|AudioParameterInt>\(\s*juce::ParameterID\{\s*ParamId::(\w+),\s*1\s*\},\s*"([^"]+)",\s*([^,]+),\s*([^,]+),\s*([^)]+)\)'
        r'|AudioParameterBool>\(\s*juce::ParameterID\{\s*ParamId::(\w+),\s*1\s*\},\s*"([^"]+)",\s*(true|false)\)',
        re.S,
    )

    for m in pattern.finditer(txt):
        if m.group(1):
            sym, name, lo, hi, step, df = m.group(1), m.group(2), m.group(3), m.group(4), m.group(5), m.group(6)
            params.append(Param(id_map.get(sym, sym), name, "Float",
                                f"{clean_num(lo)} .. {clean_num(hi)} (step {clean_num(step)})",
                                clean_num(df), classify(sym)))
        elif m.group(7):
            sym, name, df = m.group(7), m.group(8), m.group(9)
            params.append(Param(id_map.get(sym, sym), name, "Log Hz",
                                "20.0 .. 20000.0 Hz (log)", f"{clean_num(df)} Hz", classify(sym)))
        elif m.group(10):
            sym, name, lo, hi, df = m.group(10), m.group(11), m.group(12), m.group(13), m.group(14)
            params.append(Param(id_map.get(sym, sym), name, "Int",
                                f"{lo.strip()} .. {hi.strip()}", df.strip(), classify(sym)))
        elif m.group(15):
            sym, name, df = m.group(15), m.group(16), m.group(17)
            params.append(Param(id_map.get(sym, sym), name, "Bool",
                                "Off / On", "On" if df == "true" else "Off", classify(sym)))

    return params


def extract_midi_presets(id_map: dict[str, str]) -> dict[str, list[tuple[int, str]]]:
    txt = read_text("src/core/MidiControllerPresets.h")
    presets: dict[str, list[tuple[int, str]]] = {}
    names = {
        "Generic16": "Standard / Generic 16-Knob",
        "LaunchControlXL": "Novation LaunchControl XL",
        "AkaiMidiMix": "Akai MidiMix",
        "CompactLive303": "Live 303 + Master (Compact 16)",
        "KorgNanoKontrol2": "Korg nanoKONTROL2",
        "AkaiApc40Mk2": "Akai APC40 MKII",
        "BehringerBcr2000": "Behringer BCR2000 (32-Rot Tekno)",
        "AllenHeathXoneK2": "Allen & Heath Xone:K2",
        "ArturiaBeatStep": "Arturia BeatStep (16 Encoders)",
        "FaderfoxEc4": "Faderfox EC4 / PC12",
        "MidiCamDj": "MidiCam DJ (Webcam Air Controller)",
    }
    for key, label in names.items():
        m = re.search(rf"case\s+PresetId::{key}:(.*?)break;", txt, re.S)
        if not m:
            continue
        entries: list[tuple[int, str]] = []
        for em in re.finditer(r'\{\s*(\d+),\s*(?:ParamId::(\w+)|"([^"]+)")\s*\}', m.group(1)):
            cc = int(em.group(1))
            pid = id_map.get(em.group(2), em.group(2)) if em.group(2) else em.group(3)
            entries.append((cc, pid))
        presets[label] = entries
    return presets


def extract_lfo() -> dict[str, object]:
    txt = read_text("src/core/BeatLfo.h")
    rates = re.findall(r'"([^"]+)"', re.search(r"rateName.*?\{([^}]+)\}", txt, re.S).group(1))
    waves = re.findall(r'"([^"]+)"', re.search(r"waveName.*?\{([^}]+)\}", txt, re.S).group(1))
    t_block = re.search(r"kTargets\[NUM_CH\]\[2\]\s*=\s*\{(.*?)\};", txt, re.S).group(1)
    targets = re.findall(r'\{\s*"([^"]+)",\s*"([^"]+)"\s*\}', t_block)
    return {"rates": rates, "waves": waves, "targets": targets}


def extract_sampler() -> dict[str, list[str]]:
    txt = read_text("src/core/ChaosSampleBus.h")
    banks = re.findall(r'"([^"]+)"', re.search(r"bankName.*?\{([^}]+)\}", txt, re.S).group(1))
    loops = re.findall(r'"([^"]+)"', re.search(r"loopModeName.*?\{([^}]+)\}", txt, re.S).group(1))
    return {"banks": banks, "loops": loops}


def extract_chaosillator() -> dict[str, list[str]]:
    txt = read_text("src/core/Chaosillator.h")
    targets = re.findall(r'"([^"]+)"', re.search(r"targetName.*?\{([^}]+)\}", txt, re.S).group(1))
    modes = re.findall(r'"([^"]+)"', re.search(r"modeName.*?\{([^}]+)\}", txt, re.S).group(1))
    return {"targets": targets, "modes": modes}


def extract_themes() -> list[str]:
    txt = read_text("src/ui/SpaceLookAndFeel.h")
    m = re.search(r"static\s+const\s+ThemePalette\s+kThemes\[NUM_THEMES\]\s*=\s*\{(.*?)\n\s*\};", txt, re.S)
    if not m:
        return []
    return re.findall(r'^\s*"([A-Z0-9 -]+)",', m.group(1), re.M)


def extract_factory_presets() -> list[str]:
    txt = read_text("src/core/FactoryPresets.h")
    return re.findall(r'^\s*"([A-Za-z0-9 /+-]+)",\s*$', txt, re.M)


def extract_channel_fx() -> list[tuple[str, str]]:
    txt = read_text("src/core/ChannelInsertFx.h")
    m = re.search(r"kTips\[NUM_CHANNELS\]\[2\]\s*=\s*\{(.*?)\};", txt, re.S)
    if not m:
        return []
    return re.findall(r'\{\s*"([^"]+)",\s*"([^"]+)"\s*\}', m.group(1))


def extract_release_date() -> str:
    txt = read_text("CHANGELOG.md")
    m = re.search(r"##\s+\[[0-9.]+\]\s*-\s*([0-9]{4}-[0-9]{2}-[0-9]{2})", txt)
    return m.group(1) if m else "2026-12-01"


def extract_acid_scales() -> list[tuple[str, list[int]]]:
    txt = read_text("src/Sequencer.h")
    names = re.findall(r'case\s+\d+:\s*return\s+"([^"]+)";', txt)
    m = re.search(r"kScales\[4\]\[8\]\s*=\s*\{(.*?)\};", txt, re.S)
    rows = re.findall(r"\{([^}]+)\}", m.group(1)) if m else []
    out: list[tuple[str, list[int]]] = []
    for n, r in zip(names, rows):
        vals = sorted({int(x.strip()) for x in r.split(",") if x.strip()})
        out.append((n, vals))
    return out


def render_param_tables(params: list[Param], lang: str) -> str:
    headers = (
        "| Parameter | APVTS ID | Type | Range | Default |"
        if lang == "en"
        else "| Parametro | ID APVTS | Tipo | Range | Default |"
    )
    sep = "|-----------|----------|------|-------|---------|"
    by_group: dict[str, list[Param]] = {}
    for p in params:
        by_group.setdefault(p.group, []).append(p)
    lines: list[str] = []
    for grp, items in by_group.items():
        lines.append(f"### {grp}\n")
        lines.append(headers)
        lines.append(sep)
        for p in items:
            lines.append(f"| {p.name} | `{p.id_str}` | {p.kind} | {p.range_str} | `{p.default}` |")
        lines.append("")
    return "\n".join(lines)


def render_midi_presets(presets: dict[str, list[tuple[int, str]]], lang: str) -> str:
    hdr = "| CC | Parameter ID | CC | Parameter ID |" if lang == "en" else "| CC | ID Parametro | CC | ID Parametro |"
    sep = "|----|--------------|----|--------------|"
    out: list[str] = []
    for name, entries in presets.items():
        out.append(f"### {name}\n")
        out.append(hdr)
        out.append(sep)
        half = (len(entries) + 1) // 2
        for i in range(half):
            c1, p1 = entries[i]
            if i + half < len(entries):
                c2, p2 = entries[i + half]
                out.append(f"| CC {c1} | `{p1}` | CC {c2} | `{p2}` |")
            else:
                out.append(f"| CC {c1} | `{p1}` | | |")
        out.append("")
    return "\n".join(out)


def build_manual(lang: str, data: dict) -> str:
    ver = data["cmake"]["version"]
    mfg = data["cmake"]["mfg_code"]
    pcode = data["cmake"]["plugin_code"]
    buses = data["buses"]
    midi = data["midi"]
    params = data["params"]
    lfo = data["lfo"]
    sampler = data["sampler"]
    xy = data["xy"]
    themes = data["themes"]
    fpresets = data["factory_presets"]
    scales = data["scales"]
    ch_fx = data["channel_fx"]
    today = extract_release_date()

    is_en = lang == "en"
    param_count = len(params)

    ui_names = ["KICK", "SNARE", "HATS", "TOM", "PERC 1", "PERC 2", "BASS", "ACID"]
    lfo_rows = "\n".join(
        f"| {i + 1} | **{ui_names[i]}** | `{lfo['targets'][i][0]}` | `{lfo['targets'][i][1]}` |"
        for i in range(len(buses))
    )
    ch_fx_rows = "\n".join(
        f"| {i + 1} | **{ui_names[i]}** | {ch_fx[i][0].split(': ', 1)[-1]} | {ch_fx[i][1].split(': ', 1)[-1]} |"
        for i in range(min(len(ui_names), len(ch_fx)))
    )
    scale_rows = "\n".join(
        f"| `{name}` | `{', '.join(str(x) for x in intervals)}` |"
        for name, intervals in scales
    )
    themes_inline = ", ".join(f"`{t}`" for t in themes)
    banks_inline = ", ".join(f"`{b}`" for b in sampler["banks"])
    loops_inline = ", ".join(f"`{l}`" for l in sampler["loops"])
    xy_targets_inline = ", ".join(f"`{t}`" for t in xy["targets"])
    xy_modes_inline = ", ".join(f"`{m}`" for m in xy["modes"])
    fpresets_inline = ", ".join(f"`{p}`" for p in fpresets)

    if is_en:
        return f"""---
title: "OldSchoolBox MKII"
subtitle: "8-Channel Procedural Acid & Free Tekno Groovebox - Reference Manual"
version: "{ver}"
author: "Fabrizio Salmi (fabrizio.salmi@gmail.com)"
date: "{today}"
lang: en
toc_title: "Table of Contents"
cover_image: "screenshot.png"
spec_strip: "8 Voices · Dual Sampler A/B · {param_count} APVTS Parameters · VST3 / AU ({pcode}/{mfg}) / Standalone · MIT"
---

# 1. System Overview & Audio Architecture

OldSchoolBox MKII is a cross-platform, real-time procedural Acid and Free Tekno groovebox built on JUCE 8. Every drum voice and both 303 basslines are synthesized from scratch with zero static sample packs required, paired with two independent underground sample buses (`SAMPLER A` and `SAMPLER B`), a dedicated `SpiralFx` dub unit, a `Chaosillator` X-Y performance FX pad, a beat-synced 8-channel LFO bank, and a sound-system master chain.

## 1.1 Technical Specifications

| Specification | Value |
|---------------|-------|
| Version | `v{ver} MKII` |
| Plugin Formats | VST3, Audio Unit (`aumu {pcode} {mfg}` on macOS), Standalone App |
| Supported Architectures | macOS Universal (`arm64` + `x86_64`), Windows (`x64` & `ARM64`, static MSVC runtime), Linux (`x86_64` & `arm64`) |
| Output Bus Layout | 1 Stereo Main Bus (`Main`) + 8 Optional Per-Voice Aux Stereo Buses (`{', '.join(buses)}`) |
| Automatable Parameters | {param_count} APVTS parameters (10 ms per-sample smoothing, zero zipper noise) |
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

1. Download `OldSchoolBox-v{ver}-macOS-universal.dmg` (or `.zip`) from GitHub Releases.
2. Open the DMG and drag `OldSchoolBox.app` into `/Applications`.
3. Copy `Plugins/OldSchoolBox.vst3` to `~/Library/Audio/Plug-Ins/VST3/`.
4. Copy `Plugins/OldSchoolBox.component` to `~/Library/Audio/Plug-Ins/Components/`.
5. Rescan plugins in your DAW. You can verify the Audio Unit installation in Terminal with `auval -v aumu {pcode} {mfg}`.

## 2.2 Windows (x64 & ARM64)

1. Extract `OldSchoolBox-v{ver}-Windows-x64.zip` (or `ARM64.zip`). The MSVC runtime is statically linked (no redistributable required).
2. Run `OldSchoolBox.exe` for Standalone operation.
3. Copy `OldSchoolBox.vst3` into `C:\\Program Files\\Common Files\\VST3\\`.

## 2.3 Linux (x86_64 & arm64)

1. Extract `OldSchoolBox-v{ver}-Linux-x86_64.tar.gz` (or `arm64.tar.gz`).
2. Run `./OldSchoolBox` for Standalone operation.
3. Copy `OldSchoolBox.vst3` into `~/.vst3/`.

## 2.4 Startup State

By default, OldSchoolBox opens at **160 BPM with Kick soloed** for immediate soundcheck. When loaded inside a DAW, tempo and transport follow `AudioPlayHead`; when stopped or in Standalone, use `PLAY` (`Space`) and tap tempo (`T`).

---

# 3. Hardware Interface & Ergonomics

## 3.1 Layout Zones

- **Studio Minimal Top Bar:** `OLDSCHOOLBOX` + clickable version badge, `PRESET` ({len(fpresets)} Factory Presets + `.osb` User Presets), Undo/Redo (`[↺ ↻]`), centered Telemetry / Hover Hint Bar (`48.0 kHz` / live control description), unified `EXPORT>` (left-drag 4-bar WAV, click menu for WAV Loop / MIDI Clip / All Stems), auto-collapsing `AUTO` (`MUT`/`DRF` appear only when active), Settings Gear (`[⚙]` for {len(themes)} Themes + `.osbtheme`, 3 Knob Styles, 5 Visual FX modes, Zoom `65%..200%`, {len(data['midi_presets'])} MIDI CC Presets, MIDI In/Out, `PRO HUD`), and Help (`?`).
- **8 Channel Strips (4 Left + 4 Right):** Left column holds `KICK`, `SNARE`, `HATS`, `TOM`; right column holds `PERC 1`, `PERC 2`, `BASS`, `ACID`. Each strip contains a vertical Volume fader, optical Peak-Hold meter, `M` (Mute), `S` (Solo), 2 icon-only header Insert FX toggles (`FX1` / `FX2`) before `LFO`, `FLIP` (Face A synth knobs / Face B Pan & secondary parameters), 4 Quick-Jam slots (`1 | 2 | 3 | 4`), and 4 main rotary knobs.
- **Center Command Core (1U Status + 3U Screen):** Transport (`PLAY/STOP`, BPM, `QNT: 1B / 1/2B / 1/4 / OFF`, Scenes `A / B / C / D`, `REVERT`, `FILL`), header `PAT LEN` (`1B..4B` + step readout), and switchable screens: `SEQ`, `MATRIX`, `MIX`, `LFO`, `SMPL` (4x16 Pad-Sequenced Sampler A/B), `CHAOS` (X-Y pad), and `SCOPE`.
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
| Click Gear (`[⚙]`) | Open Themes ({len(themes)}), Visual FX (6), Zoom, MIDI CC Presets ({len(data['midi_presets'])}), MIDI Out, Pro HUD |

## 3.3 Hardware Themes ({len(themes)} Skins + Custom `.osbtheme`), 3 Knob Styles & Visual FX (5 Modes)

Available built-in themes: {themes_inline}. Custom JSON themes (`.osbtheme`) can be imported, exported, or placed in `~/Documents/OldSchoolBox/Themes/` via the Settings Gear (`[⚙]`). Each plugin instance stores its own theme and knob style independently and persists them in DAW project XML and `.osb` presets.

**Knob Styles (independent of Theme):** `CLASSIC (NOTCH)` (satin-aluminum knurled), `METALLIC (DOT)` (CNC brushed bezel with recessed glowing dot), and `VINTAGE (FLUTED)` (6-lobed scalloped skirted knob with brushed silver cap).

Visual FX (`VIZ`) runs 100% on the UI thread at 60 FPS with zero audio-thread cost across 5 modes: `0. OFF` (default), `1. SUBTLE`, `2. RAVE`, `3. STROBE`, and `4. NEGATIVE KICK [CTRL]` (full-console photographic negative inversion on kick hits). Before switching away from `OFF` for the first time, OldSchoolBox displays a mandatory photosensitivity & visual comfort confirmation dialog with an explicit consent checkbox. Default **Theme**, **Knob Style**, **VIZ**, and **Window Zoom** (`65%..200%`) are saved globally to `OldSchoolBox/OldSchoolBox.settings` for new instances.

## 3.4 Per-Channel Header Insert FX (8x2 Icon Toggles)

Each channel strip header includes two icon-only Insert FX toggles immediately before `LFO`. Every FX uses 5 ms anti-click ramps, zero heap allocations, and preserves natural delay/reverb tails when bypassed:

| Ch | Channel | FX 1 (Left Icon) | FX 2 (Right Icon) |
|----|---------|------------------|-------------------|
{ch_fx_rows}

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
{scale_rows}

## 5.3 Scenes (`A..D`), Quantization, `REVERT`, `FILL` & `AUTO`

- **Quantize (`QNT`):** `1B` (bar boundary), `1/4` (beat boundary), or `OFF` (immediate). Applies to Mute toggles, Scene switches, and `REVERT`.
- **Scenes (`A / B / C / D`):** `Shift+Click` captures both all 8 sequencer tracks and all APVTS knob positions (`sceneParams`). Clicking a scene queues a quantized switch.
- **Snap-Back (`REVERT` / `V` / `Alt+Scene`):** Restores the active scene's saved patterns and knob values on the next quantized boundary.
- **1-Bar Fill (`FILL` / `F` / MIDI Ch16 Note 56):** Captures `preFillSnapshot`, plays a 1-bar fill pattern on the next bar, and restores the original pattern on the following bar.
- **Factory Presets ({len(fpresets)}):** {fpresets_inline}.

## 5.4 Beat-Synced LFO Bank (`BeatLfoBank`)

8 independent per-channel LFOs phase-locked to PPQ (`1/2B` to `32B`), hard-capped to `50%` parameter depth so modulation stays musical.

- **Rates:** {', '.join(f'`{r}`' for r in lfo['rates'])}
- **Waveforms:** {', '.join(f'`{w}`' for w in lfo['waves'])}

| Ch | Channel | Primary Target | Secondary Target |
|----|---------|----------------|------------------|
{lfo_rows}

---

# 6. Dual Sampler A/B, SpiralFx, Chaosillator & Master Chain

- **Dual 4x16 Pad-Sequenced Sampler A & B (`ChaosSampleBus`):** Two independent 4-pad sample decks (`P1..P4`) selectable via `[A | B]` in `SMPL` and `SAMPLER PRO`, giving 8 sample sequencer lanes synced to the master clock.
  - **4x16 Pad Sequencer (`SMPL`):** Swipe-to-paint step toggles across `P1..P4`, compact 48 px waveform preview, right-click pad menu (Load WAV/AIFF, Trim/Slice, Reverse, Loop Mode, Clear). Patterns persist in DAW state (`sq0..sq3`) and `.osb` presets.
  - **Banks:** {banks_inline}
  - **Loop Modes:** {loops_inline}
  - **Custom Samples:** Load any WAV/AIFF (up to 8 s) via pad right-click or drag-and-drop anywhere on the plugin window. Decoded off-thread and swapped lock-free; file paths persist in DAW state and `.osb` presets.
  - **Processing:** 4-pt Hermite interpolation with 1.5 ms click-free attack/loop fade-in, active per-pad stereo pan, 24 dB/oct 400 Hz HPF + megaphone resonant bandpass, continuous Akai S950 `GRIT` + 13.5 kHz analog LP, Euclidean 1/16 `GATE`, 1/16 `STUT`, live `PTCH` deck transpose (all active with or without `AUTO`), and kick ducking.
- **SpiralFx (`SPIRAL` + `DRV`):** Beat-synced Jet Flanger + 3/16 gated decaying dub delay + overdrive fed exclusively by `PERC1`, `PERC2`, `SAMPLER A`, and `SAMPLER B`. Click = 2-beat throw; `Shift+Click` = latch.
- **Chaosillator X-Y Pad:**
  - **Modes:** {xy_modes_inline}
  - **Exclusive Targets:** {xy_targets_inline}
  - Supports momentary touch or `HOLD` latch with 10 ms anti-click ramps.

---

# 7. MIDI Implementation & Hardware Controller Presets

## 7.1 Incoming Note Map

| Target | MIDI Channel | Note Numbers |
|--------|--------------|--------------|
| Drums (`Kick`, `Snare`, `Hats`, `Tom`, `Perc1`, `Perc2`) | Any channel except `1`, `2`, `16` | `{midi['KICK']}`, `{midi['SNARE']}`, `{midi['HAT']}`, `{midi['TOM']}`, `{midi['PERC1']}`, `{midi['PERC2']}` |
| `Bass1` (Offbeat 303) | Channel `{midi['BASS1_CH']}` | `0..127` |
| `Bass2` (Acid 303) | Channel `{midi['BASS2_CH']}` | `0..127` |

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
- **Auto-Connect New MIDI Inputs:** persisted in `OldSchoolBox.settings` (enabled by default). Polls every 500 ms so newly hot-plugged controllers or restarted virtual ports connect automatically without overriding ports you manually disabled. When a `OldSchoolBox Webcam` / `MidiCam` port connects and no CC mappings are active, OldSchoolBox loads the `MidiCam DJ` preset and notifies the HUD.
- **Audio / MIDI Settings...:** opens the native JUCE audio/MIDI device selector dialog.
- **MIDI IN Activity LED:** a lock-free atomic counter (`midiInCount`) in `processBlock` pulses a green LED indicator on the `[⚙]` gear icon whenever incoming MIDI messages are received.

In AU/VST3 plugin builds, MIDI input is routed from the DAW host and displays `MIDI In: Routed from DAW Host`.

## 7.4 Built-In MIDI Controller CC Presets ({len(data['midi_presets'])} Controllers)

Open the Settings Gear (`[⚙]`) in the top bar and choose **MIDI Controller CC Presets (`N mapped`)** to load any hardware mapping in 1 click (mappings persist in DAW state and flush at 60 Hz even with the editor closed). Ready-to-use Ableton Live (`UserConfiguration.txt`) and generic CSV/JSON maps live in `daw-templates/`.

{render_midi_presets(data['midi_presets'], 'en')}

---

# 8. Export, User Presets & Keyboard Shortcuts

## 8.1 Direct DAW Drag & Drop & Stems (`EXPORT>`)

- **Left-drag `EXPORT>`:** Renders a seamless 2-pass, 4-bar, 24-bit stereo WAV **1:1 through the full Master FX, 8x2 Channel Insert FX, Dual Sampler A/B, SpiralFx, and BeatLFO chain**.
- **Click `EXPORT>`:** Opens the export menu for 4-bar WAV Loop, 4-bar Standard MIDI File (Drums Ch 10, `BASS` Ch 1, `ACID` Ch 2 with `SWING`, micro-timing, and 303 slide/accent/octave), or All 24-bit Stereo Stems (`01_KICK..08_BASS2` plus `09_SAMPLER_A` and `10_SAMPLER_B` whenever active).

## 8.2 User Presets (`.osb`)

Open **`PRESET`** in the top bar to load any of the {len(fpresets)} Factory Presets or save/load complete `.osb` snapshots (including APVTS knobs, 8-track sequencer, 8x2 Channel Insert FX, 4x16 Sampler A/B sequences, 4 scenes + scene knobs, 8 BeatLFOs, custom Quick-Jam slots, MIDI CC mappings, Chaosillator state, and custom Sampler WAV paths). Files saved in `~/Documents/OldSchoolBox/Presets/` are listed directly inside the `PRESET` menu for 1-click recall.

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

# 9. Complete APVTS Parameter Reference ({param_count} Parameters)

{render_param_tables(params, 'en')}
"""

    # ITALIAN VERSION
    return f"""---
title: "OldSchoolBox MKII"
subtitle: "Groovebox Procedurale Acid & Free Tekno a 8 Canali - Manuale di Riferimento"
version: "{ver}"
author: "Fabrizio Salmi (fabrizio.salmi@gmail.com)"
date: "{today}"
lang: it
toc_title: "Indice"
cover_image: "screenshot.png"
spec_strip: "8 Voci · Dual Sampler A/B · {param_count} Parametri APVTS · VST3 / AU ({pcode}/{mfg}) / Standalone · MIT"
---

# 1. Panoramica di Sistema e Architettura Audio

OldSchoolBox MKII e una groovebox procedurale Acid e Free Tekno multipiattaforma costruita su JUCE 8. Tutte le 6 voci percussive ed entrambi i bassi 303 sono sintetizzati in tempo reale da zero, affiancati da due bus sampler underground indipendenti (`SAMPLER A` e `SAMPLER B`), un'unita dub dedicata `SpiralFx`, un pad performance X-Y `Chaosillator`, un banco di 8 LFO beat-synced e una catena master da sound system.

## 1.1 Specifiche Tecniche

| Specifica | Valore |
|-----------|--------|
| Versione | `v{ver} MKII` |
| Formati Plugin | VST3, Audio Unit (`aumu {pcode} {mfg}` su macOS), App Standalone |
| Architetture Supportate | macOS Universal (`arm64` + `x86_64`), Windows (`x64` e `ARM64`, runtime MSVC statico), Linux (`x86_64` e `arm64`) |
| Layout Bus di Uscita | 1 Bus Stereo Principale (`Main`) + 8 Bus Aux Stereo Opzionali (`{', '.join(buses)}`) |
| Parametri Automabili | {param_count} parametri APVTS (smoothing per-sample 10 ms, zero zipper noise) |
| Risoluzione Sequencer | 1..64 step per canale (poliritmi indipendenti), sub-block splitting accurato al singolo campione |
| Protezione Anti-Click | Rampe lineari 5 ms su Mute/Solo/`TIGHT`/`MONO <120`, 10 ms su Isolatore e Pad X-Y, 12 ms su `KILL SUB` |
| Sicurezza Real-Time | Zero allocazioni heap (`operator new`) in `processBlock`, atomici lock-free tra UI e audio |
| Ceiling di Uscita | `-0.3 dBTP` (`0.966` lineare) True-Peak soft limiter 2x |

## 1.2 Flusso del Segnale

```text
[8 Voci Sintetizzate: KICK, SNARE, HATS, TOM, PERC 1, PERC 2, BASS, ACID]
  -> 8x2 Insert FX per Canale in Header (RT-safe, rampe anti-click 5 ms, code delay/reverb naturali)
  -> Volume per voce & Pan Equal-Power (-3 dB) + rampa anti-click 5 ms Mute/Solo
  -> Crossover Mono per voce (< 300 Hz, oppure < 150 Hz in modalita TIGHT)
  -> Uscite Aux Stereo Opzionali (Bus 1..8) + Somma sul Bus Stereo Main
  -> Master Drive ("Mackie 1202 Redline", saturazione asimmetrica ADAA 1o ordine ln(cosh(x)))
  -> Dual Sampler A & B con Pad Sequencer 4x16 (8 banchi Tekno DNA + WAV/AIFF custom <= 8 s, ducking da Kick)
  -> SpiralFx (Jet Flanger Hermite 4 punti + dub delay 3/16 gated + drive fastTanh da Perc1/Perc2/Sampler)
  -> Master Delay (tape delay cubico Hermite 4 punti, libero o sync BPM, HPF 300 Hz, LP 6 kHz, DUB THROW)
  -> Master Reverb (plate tank figure-8 modulato Dattorro 1997, HPF ingresso 160 Hz, HPF wet 250 Hz, ducking da Kick)
  -> DC Blocker Master 8 Hz -> Glue Compressor (SC HPF 65 Hz, detector RMS+Peak)
  -> M/S Mono-Maker LR4 24 dB/oct (Side HPF @ 120 Hz) + TIGHT low-cut 40 Hz
  -> Chaosillator X-Y Pad (SVF LP+HP parallelo, Dub Hermite 4-pt, Crush continuo, Gate 2x OS; MASTER o routing esclusivo)
  -> Isolatore DJ 3 Bande LR4 (LOW <250 Hz / MID 250..2500 Hz / HIGH >2500 Hz)
  -> Filtro DJ WASH Bipolare (SVF LP <-> Bypass <-> HP) + KILL SUB momentaneo (HPF 24 dB/oct @ 120 Hz)
  -> Fader Uscita Master (OUT, 0..1.25) -> True-Peak Limiter C1 Soft-Knee Dual-Release (-0.3 dBTP)
  -> Output Analyzer (meter L/R Peak+RMS, meter GR, oscilloscopio CRT phase-locked, spettro 8 bande)
```

---

# 2. Installazione e Primo Avvio

## 2.1 macOS (Universal: Apple Silicon & Intel)

1. Scarica `OldSchoolBox-v{ver}-macOS-universal.dmg` (o `.zip`) da GitHub Releases.
2. Apri il DMG e trascina `OldSchoolBox.app` dentro `/Applications`.
3. Copia `Plugins/OldSchoolBox.vst3` in `~/Library/Audio/Plug-Ins/VST3/`.
4. Copia `Plugins/OldSchoolBox.component` in `~/Library/Audio/Plug-Ins/Components/`.
5. Riesegui la scansione plugin nella DAW. Puoi verificare l'Audio Unit da Terminale con `auval -v aumu {pcode} {mfg}`.

## 2.2 Windows (x64 & ARM64)

1. Estrai `OldSchoolBox-v{ver}-Windows-x64.zip` (o `ARM64.zip`). Il runtime MSVC e linkato staticamente (non serve alcun redistributable).
2. Avvia `OldSchoolBox.exe` per l'uso Standalone.
3. Copia `OldSchoolBox.vst3` in `C:\\Program Files\\Common Files\\VST3\\`.

## 2.3 Linux (x86_64 & arm64)

1. Estrai `OldSchoolBox-v{ver}-Linux-x86_64.tar.gz` (o `arm64.tar.gz`).
2. Avvia `./OldSchoolBox` per l'uso Standalone.
3. Copia `OldSchoolBox.vst3` in `~/.vst3/`.

## 2.4 Stato Iniziale

All'apertura OldSchoolBox parte a **160 BPM con il Kick in Solo**, pronto per il soundcheck immediato. In DAW segue tempo e trasporto via `AudioPlayHead`; a DAW ferma o in Standalone usa `PLAY` (`Space`) e Tap Tempo (`T`).

---

# 3. Interfaccia Hardware ed Ergonomia

## 3.1 Zone dell'Interfaccia

- **Barra Superiore Studio Minimal:** `OLDSCHOOLBOX` + badge versione cliccabile, `PRESET` ({len(fpresets)} Factory Preset + Preset Utente `.osb`), Undo/Redo (`[↺ ↻]`), barra Telemetria / Hover centrata (`48.0 kHz` / descrizione live del controllo), `EXPORT>` unificato (trascina per loop WAV 4 battute, click per menu WAV / MIDI / Tutti gli Stem), `AUTO` auto-collassante (`MUT`/`DRF` visibili solo quando attivo), Ingranaggio (`[⚙]` con {len(themes)} Temi + `.osbtheme`, 3 Stili Knob, 5 Visual FX, Zoom `65%..200%`, {len(data['midi_presets'])} Preset MIDI CC, MIDI In/Out, `PRO HUD`) e Guida (`?`).
- **8 Channel Strip (4 Sinistra + 4 Destra):** A sinistra `KICK`, `SNARE`, `HATS`, `TOM`; a destra `PERC 1`, `PERC 2`, `BASS`, `ACID`. Ogni strip integra fader Volume verticale, meter ottico Peak-Hold, `M` (Mute), `S` (Solo), 2 pulsanti icona Insert FX in header (`FX1` / `FX2`) prima di `LFO`, `FLIP` (Faccia A synth / Faccia B Pan e parametri secondari), 4 slot Quick-Jam (`1 | 2 | 3 | 4`) e 4 potenziometri principali.
- **Core Centrale (Status 1U + Schermo 3U):** Trasporto (`PLAY/STOP`, BPM, `QNT: 1B / 1/2B / 1/4 / OFF`, Scene `A / B / C / D`, `REVERT`, `FILL`), `PAT LEN` in header (`1B..4B` + step) e schermate `SEQ`, `MATRIX`, `MIX`, `LFO`, `SMPL` (Sampler A/B con Pad Sequencer 4x16), `CHAOS` (pad X-Y) e `SCOPE`.
- **Barra Inferiore (3 Bay Simmetriche 416 px):** `SAMPLER A` (sinistra), `MASTER` FX + fader `OUT` + meter GR/L/R (centro), `SAMPLER B` (destra).
- **PRO HUD Overlay (`Tab` / Menu Ingranaggio):** Cockpit ridimensionabile a 3 tab (`SEQ PRO` 64 step, `SAMPLER PRO` waveform estesa e gate euclideo, `CHAOS X-Y`).

## 3.2 Gesti su Potenziometri, Fader e Controlli

| Gesto | Comportamento |
|-------|---------------|
| Trascinamento | Regolazione continua standard |
| `Shift + Drag` | Precisione fine |
| `Alt + Drag` | Spring-Back (torna al valore di partenza al rilascio del mouse) |
| Doppio click | Reset al valore musicale di default |
| Rotella mouse | Micro-regolazione diretta sotto il cursore |
| `Click Destro` su knob | MIDI CC Learn in 1 click (`Shift + Click Destro` rimuove il binding) |
| `Shift + Click` su `M` | Mute istantaneo (ignora il confine `QNT`) |
| `Click Destro` su Header Strip | Apre il generatore di ritmi Euclidei per il canale |
| Click Ingranaggio (`[⚙]`) | Apre Temi ({len(themes)}), Visual FX (6), Zoom, Preset MIDI CC ({len(data['midi_presets'])}), MIDI Out, Pro HUD |

## 3.3 Temi Hardware ({len(themes)} Skin + `.osbtheme` Custom), 3 Stili Knob ed Effetti Visivi (5 Modalita)

Temi integrati disponibili: {themes_inline}. I temi JSON personalizzati (`.osbtheme`) possono essere importati, esportati o inseriti in `~/Documents/OldSchoolBox/Themes/` dal menu Ingranaggio (`[⚙]`). Ogni istanza del plugin mantiene tema e stile knob indipendenti, salvati nello stato XML della DAW e nei preset `.osb`.

**Stili Knob (indipendenti dal Tema):** `CLASSIC (NOTCH)` (zigrinato studio con tacca), `METALLIC (DOT)` (alluminio spazzolato CNC con pallino LED incassato) e `VINTAGE (FLUTED)` (manopola circolare scanalata a 6 lobi con cappuccio argento spazzolato).

Gli effetti visivi (`VIZ`) girano al 100% sul thread UI a 60 FPS senza alcun costo sul thread audio in 5 modalita: `0. OFF` (default), `1. SUBTLE`, `2. RAVE`, `3. STROBE` e `4. NEGATIVE KICK [CTRL]` (inversione negativa fotografica su tutta la console ad ogni colpo di kick). Prima di passare da `OFF` a qualsiasi effetto visivo per la prima volta, OldSchoolBox mostra un avviso obbligatorio su fotosensibilita e comfort visivo con checkbox di consenso esplicito. **Theme**, **Knob Style**, **VIZ** e **Zoom finestra** (`65%..200%`) predefiniti vengono salvati in `OldSchoolBox/OldSchoolBox.settings` per le nuove istanze.

## 3.4 Insert FX per Canale in Header (8x2 Pulsanti Icona)

Ogni header di canale include due pulsanti icona Insert FX prima di `LFO`. Ogni effetto usa rampe anti-click da 5 ms, zero allocazioni heap e preserva naturalmente le code di delay/reverb quando disattivato:

| Ch | Canale | FX 1 (Icona Sinistra) | FX 2 (Icona Destra) |
|----|--------|-----------------------|---------------------|
{ch_fx_rows}

---

# 4. Motore Sonoro (8 Voci Sintetizzate)

1. **KICK (`KickVoice`):** Pitch envelope a 2 stadi (5 ms snap + 60 ms body), sub-oscillatore a mezza frequenza (`34 Hz` floor), corpo 2x oversampled + drive asimmetrico `fastTanh`, transiente click HP 3 kHz, LP uscita 12 kHz. Pilota i due sidechain sui bassi (`SC_BASS1`, `SC_BASS2`) e il ducking Master FX.
2. **SNARE (`SnareVoice`):** Corpo intonato con pitch sweep, transiente snap HP da 14 ms, noise band-pass 2-10 kHz con rotazione deterministica del seed, de-click 1.8 ms su retrigger, saturazione `fastTanh`, LP 14 kHz.
3. **HATS (`HatsVoice`):** 6 onde quadre inarmoniche stile TR-808 band-limited (polyBLEP + guardia Nyquist, rapporti `1.0, 1.4471, 1.6818, 1.9265, 2.5028, 3.7594`), doppio inviluppo ring/body, strato noise 6-16 kHz, HPF risonante 12 dB/oct legato a TONE.
4. **TOM (`TomVoice`):** Pitch sweep a 2 stadi (15 ms + 60 ms), click HP 1.5 kHz + transiente punch di seconda armonica, corpo LP 8 kHz, saturazione `fastTanh`.
5. **PERC 1 (`Perc1Voice`):** Doppio oscillatore sinusoidale inarmonico FM/ring-mod con sweep pitch 8 ms, bandpass 800 Hz-12 kHz, drive `fastTanh` 2x oversampled. Inviata a `SpiralFx`.
6. **PERC 2 (`Perc2Voice`):** Pitch sweep a 2 stadi (8 ms + 40 ms), noise band-pass 1-8 kHz con inviluppo piu rapido, corpo tonale LP 10 kHz. Inviata a `SpiralFx`.
7. **BASS (`BassVoice` - Offbeat 303):** Diode ladder ZDF 18 dB/oct 4x oversampled con decimatore FIR windowed-sinc a 96 tap, Filter-FM Devil Fish 4x OS, mix saw+sub, compensazione sub-bass sulla risonanza, inviluppo risonanza accent, DC blocker 18 Hz invariante al sample rate, sidechain da kick (`SC_BASS1`).
8. **ACID (`BassVoice` - Acid 303):** Diode ladder ZDF 4x oversampled con HPF 2 poli 135 Hz per tagli acid taglienti, shaper quadra asimmetrico, accumulo condensatore su legato, slide asimmetrico, seed fisso di tolleranza componenti per render bit-identici, DC blocker 18 Hz invariante al sample rate, sidechain da kick (`SC_BASS2`).

---

# 5. Sequencer, Poliritmi, Scene e Modulazione

## 5.1 Step Sequencer e Poliritmi

- **Lunghezze (`1..64` step):** Indipendenti per canale. Click su `LEN` per `1B / 2B / 3B / 4B`, oppure rotella / `Shift+Click` / `Alt+Click` per poliritmi dispari (`11S`, `13S`, `15S`, ecc.).
- **Swipe-to-Paint:** Trascina col sinistro per accendere/spegnere step, col destro per cancellare, `Shift + Drag` verticale per disegnare la velocity (`1..127`).
- **Lane per Step (`SEQ` / `SEQ PRO`):** Velocity (`1..127`), Probability (`0..100%`), Micro-Timing (`-50..+50%` di un sedicesimo) e attributi 303 (`SLD`, `ACC`, `OCT+`, `OCT-`, offset semitoni `-24..+24`).
- **Quick-Jam Slot (`1 | 2 | 3 | 4`):** Preset di pattern per canale gestiti nel processor (sopravvivono a chiusura/riapertura editor, reload DAW e file `.osb`). Click carica lo slot; `Shift+Click` salva il pattern corrente come custom; `Alt+Click` genera una variazione.

## 5.2 Acid Scale Lock

Vincola i randomizzatori `RND` e `ACID` dei bassi a intervalli underground (semitoni dalla tonica):

| Scala | Intervalli in Semitoni |
|-------|------------------------|
{scale_rows}

## 5.3 Scene (`A..D`), Quantizzazione, `REVERT`, `FILL` e `AUTO`

- **Quantize (`QNT`):** `1B` (inizio battuta), `1/4` (quarto) o `OFF` (immediato). Si applica a Mute, cambio Scene e `REVERT`.
- **Scene (`A / B / C / D`):** `Shift+Click` cattura sia gli 8 pattern del sequencer sia tutti i parametri APVTS (`sceneParams`). Il click accoda il cambio quantizzato.
- **Snap-Back (`REVERT` / `V` / `Alt+Scene`):** Ripristina pattern e knob salvati della scena attiva al successivo confine quantizzato.
- **Fill di 1 Battuta (`FILL` / `F` / MIDI Ch16 Nota 56):** Cattura `preFillSnapshot`, esegue 1 battuta di fill alla battuta successiva e ripristina il pattern originale subito dopo.
- **Factory Presets ({len(fpresets)}):** {fpresets_inline}.

## 5.4 Banco LFO Beat-Synced (`BeatLfoBank`)

8 LFO indipendenti per canale agganciati al clock PPQ (`1/2B`..`32B`), con escursione limitata al `50%` del range per restare sempre musicali.

- **Rate:** {', '.join(f'`{r}`' for r in lfo['rates'])}
- **Forme d'Onda:** {', '.join(f'`{w}`' for w in lfo['waves'])}

| Ch | Canale | Target Primario | Target Secondario |
|----|--------|-----------------|-------------------|
{lfo_rows}

---

# 6. Dual Sampler A/B, SpiralFx, Chaosillator e Master Chain

- **Dual Sampler A & B con Pad Sequencer 4x16 (`ChaosSampleBus`):** Due deck sampler indipendenti da 4 pad (`P1..P4`) selezionabili con `[A | B]` in `SMPL` e `SAMPLER PRO`, per 8 tracce sample sincronizzate al master clock.
  - **Pad Sequencer 4x16 (`SMPL`):** Swipe-to-paint sugli step di `P1..P4`, waveform compatta da 48 px, click destro su pad per caricare WAV/AIFF, Trim/Slice, Reverse, Loop Mode o Clear. I pattern persistono nello stato DAW (`sq0..sq3`) e nei preset `.osb`.
  - **Banchi:** {banks_inline}
  - **Modalita Loop:** {loops_inline}
  - **Sample Custom:** Carica WAV/AIFF (fino a 8 s) tramite click destro sul pad o drag-and-drop sulla finestra. Decodifica off-thread e swap lock-free; i percorsi file vengono salvati nello stato DAW e nei preset `.osb`.
  - **Catena DSP:** Interpolazione Hermite 4 punti con fade-in anti-click 1.5 ms, pan stereo per pad, HPF 24 dB/oct 400 Hz + bandpass megafono, `GRIT` continuo stile Akai S950 + LP analogico 13.5 kHz, `GATE` euclideo 1/16, `STUT` 1/16, trasposizione pitch live `PTCH` (tutti attivi anche con `AUTO` spento) e ducking da kick.
- **SpiralFx (`SPIRAL` + `DRV`):** Jet Flanger beat-synced + dub delay 3/16 gated + overdrive alimentato esclusivamente da `PERC1`, `PERC2`, `SAMPLER A` e `SAMPLER B`. Click = throw 2 beat; `Shift+Click` = latch.
- **Chaosillator X-Y Pad:**
  - **Modalita:** {xy_modes_inline}
  - **Target Esclusivi:** {xy_targets_inline}
  - Supporta tocco momentaneo o `HOLD` con rampe anti-click da 10 ms.

---

# 7. Implementazione MIDI e Preset Controller Hardware

## 7.1 Mappa Note in Ingresso

| Destinazione | Canale MIDI | Numeri Nota |
|--------------|-------------|-------------|
| Batteria (`Kick`, `Snare`, `Hats`, `Tom`, `Perc1`, `Perc2`) | Qualsiasi canale tranne `1`, `2`, `16` | `{midi['KICK']}`, `{midi['SNARE']}`, `{midi['HAT']}`, `{midi['TOM']}`, `{midi['PERC1']}`, `{midi['PERC2']}` |
| `Bass1` (Offbeat 303) | Canale `{midi['BASS1_CH']}` | `0..127` |
| `Bass2` (Acid 303) | Canale `{midi['BASS2_CH']}` | `0..127` |

## 7.2 Controllo Live su Canale MIDI 16

| Nota MIDI Ch 16 | Azione |
|-----------------|--------|
| `36..43` | Toggle Mute per Canali `1..8` (`Kick..Bass2`) |
| `44..51` | Toggle Solo per Canali `1..8` (`Kick..Bass2`) |
| `52..55` | Accoda Scene `A..D` |
| `56` | Toggle Fill 1 battuta (cattura `preFillSnapshot` e parte su `currentBar + 1`) |
| `57` | Toggle Play / Stop Interno |

| CC MIDI Ch 16 | Azione (Controllo Quantizzato Gridlock) |
|---------------|-----------------------------------------|
| `CC 110` | Maschera Mute assoluta nibble basso (`bit 0..3`: Canali `1..4`, `1` = muto), accodata via `queueMuteGroup()` |
| `CC 111` | Maschera Mute assoluta nibble alto (`bit 4..7`: Canali `5..8`, `1` = muto), accodata via `queueMuteGroup()` |
| `CC 112` | Imposta divisione Quantize (`0` = `OFF`, `1` = `1/4B`, `2` = `1B`, `3` = `1/2B`) |

## 7.3 Selettore MIDI Input Standalone e LED di Attivita

In modalita Standalone, apri l'Ingranaggio (`[⚙]`) sotto **MIDI & HARDWARE**:
- **MIDI Input Devices (`N active`):** elenca tutte le porte MIDI IN disponibili con spunta live; cliccando una porta la attivi/disattivi immediatamente salvando la configurazione.
- **Auto-Connect New MIDI Inputs:** persistito in `OldSchoolBox.settings` (attivo di default). Controlla ogni 500 ms cosi controller hot-plug o porte virtuali riavviate si collegano automaticamente senza sovrascrivere le porte disattivate manualmente. Quando si collega una porta `OldSchoolBox Webcam` / `MidiCam` e non ci sono mappature CC attive, OldSchoolBox carica il preset `MidiCam DJ` e lo notifica sull'HUD.
- **Audio / MIDI Settings...:** apre il pannello nativo JUCE per dispositivi audio e MIDI.
- **LED Attivita MIDI IN:** un contatore atomico lock-free (`midiInCount`) in `processBlock` accende un indicatore LED verde sull'icona `[⚙]` alla ricezione di messaggi MIDI.

Nei formati plugin AU/VST3 l'ingresso MIDI arriva dalla DAW e il menu mostra `MIDI In: Routed from DAW Host`.

## 7.4 Preset MIDI CC Integrati ({len(data['midi_presets'])} Controller)

Apri l'Ingranaggio (`[⚙]`) nella barra superiore e scegli **MIDI Controller CC Presets (`N mapped`)** per caricare una mappatura hardware in 1 click (le mappature persistono nello stato DAW e si aggiornano a 60 Hz anche a finestra chiusa). Template Ableton Live (`UserConfiguration.txt`) e mappe CSV/JSON generiche sono in `daw-templates/`.

{render_midi_presets(data['midi_presets'], 'it')}

---

# 8. Export, Preset Utente e Scorciatoie Tastiera

## 8.1 Drag & Drop diretto verso DAW ed Export Stems (`EXPORT>`)

- **Trascina `EXPORT>` (sinistro):** Renderizza in 2 passaggi seamless un loop WAV stereo 24-bit da 4 battute **1:1 attraverso tutta la catena Master FX, Insert FX 8x2, Dual Sampler A/B, SpiralFx e BeatLFO**.
- **Click `EXPORT>`:** Apre il menu export per Loop WAV 4 battute, Standard MIDI File 4 battute (Batteria Ch 10, `BASS` Ch 1, `ACID` Ch 2 con `SWING`, micro-timing e attributi 303 slide/accent/ottava), oppure Tutti gli Stem stereo 24-bit (`01_KICK..08_BASS2` piu `09_SAMPLER_A` e `10_SAMPLER_B` quando attivi).

## 8.2 Preset Utente (`.osb`)

Apri **`PRESET`** nella barra superiore per caricare uno dei {len(fpresets)} Factory Preset o salvare/caricare snapshot completi `.osb` (parametri APVTS, sequencer 8 tracce, 8x2 Channel Insert FX, sequenze 4x16 Sampler A/B, 4 scene + knob scene, 8 BeatLFO, Quick-Jam custom, mappature MIDI CC, stato Chaosillator e percorsi WAV custom Sampler). I file in `~/Documents/OldSchoolBox/Presets/` compaiono direttamente nel menu `PRESET` in 1 click.

## 8.3 Scorciatoie Tastiera (QWERTY)

| Tasto | Azione |
|-------|--------|
| `Space` | Play / Stop interno |
| `1` .. `8` | Mute quantizzato Canali 1..8 |
| `Q / W / E / R` | Accoda Scene `A / B / C / D` |
| `F` | Arma Fill 1 battuta alla battuta successiva |
| `V` | `REVERT` quantizzato |
| `C` | Attiva / disattiva Sampler A (`CHAOS`) |
| `K` | Toggle `KILL SUB` |
| `T` | Tap Tempo (media mobile 4 tap, Standalone / host fermo) |
| `[` / `]` | Ruota il pattern del canale selezionato a Sinistra / Destra di 1 step |
| `Su / Giu` | Volume canale selezionato +/-2% (`Shift`: +/-8%) |
| `Tab` / `Esc` | Apri / chiudi overlay `PRO HUD` |
| `Cmd/Ctrl + Z` | Undo sequencer (`Shift + Cmd/Ctrl + Z`: Redo) |

---

# 9. Riferimento Completo Parametri APVTS ({param_count} Parametri)

{render_param_tables(params, 'it')}
"""


def main() -> int:
    ap = argparse.ArgumentParser(description="Procedurally generate OldSchoolBox EN/IT manuals from C++ sources.")
    ap.add_argument("--pdf", action="store_true", help="Also compile hardware-styled PDFs via pandoc + typst.")
    ap.add_argument("--out-dir", type=pathlib.Path, default=ROOT / "build", help="Output directory for generated PDFs.")
    ap.add_argument("--tag", type=str, default="", help="Override version tag in PDF filename (e.g. v0.8.5).")
    args = ap.parse_args()

    cmake = extract_cmake()
    id_map = extract_param_ids()
    buses, midi = extract_buses()
    params = extract_params(id_map, buses)
    data = {
        "cmake": cmake,
        "buses": buses,
        "midi": midi,
        "params": params,
        "midi_presets": extract_midi_presets(id_map),
        "lfo": extract_lfo(),
        "sampler": extract_sampler(),
        "xy": extract_chaosillator(),
        "themes": extract_themes(),
        "factory_presets": extract_factory_presets(),
        "scales": extract_acid_scales(),
        "channel_fx": extract_channel_fx(),
    }

    manual_dir = ROOT / "docs" / "manual"
    manual_dir.mkdir(parents=True, exist_ok=True)
    md_en = manual_dir / "OldSchoolBox-Manual-EN.md"
    md_it = manual_dir / "OldSchoolBox-Manual-IT.md"
    md_en.write_text(build_manual("en", data), encoding="utf-8")
    md_it.write_text(build_manual("it", data), encoding="utf-8")
    print(f"Generated Markdown manuals ({len(params)} APVTS params, {len(data['themes'])} themes, {len(data['midi_presets'])} MIDI presets):")
    print(f"  - {md_en.relative_to(ROOT)}")
    print(f"  - {md_it.relative_to(ROOT)}")

    if args.pdf:
        tag = args.tag.strip() or f"v{cmake['version']}"
        args.out_dir.mkdir(parents=True, exist_ok=True)
        tpl = ROOT / "scripts" / "manual_template.typ"
        for code, md_path in (("EN", md_en), ("IT", md_it)):
            pdf_out = args.out_dir / f"OldSchoolBox-{tag}-Manual-{code}.pdf"
            cmd = [
                "pandoc",
                str(md_path),
                "--wrap=none",
                "--pdf-engine=typst",
                f"--template={tpl}",
                "--resource-path", str(ROOT),
                "-o", str(pdf_out),
            ]
            subprocess.run(cmd, check=True, cwd=str(ROOT))
            print(f"  - {pdf_out} ({pdf_out.stat().st_size // 1024} KB)")

    return 0


if __name__ == "__main__":
    sys.exit(main())
