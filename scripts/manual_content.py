"""Manual text for OldSchoolBox MKII (EN and IT), assembled from extracted data.

Every number that is not plain prose comes from `data`, built by scripts/generate_manuals.py from the
C++ sources. Formulas are registered with the source file and symbol they were read from; the manual
ends with the list of those sources, and the generator fails if the cited code changes.

Conventions
  * one T(en, it) call per sentence keeps both languages next to each other;
  * identifiers, UI labels and parameter ids stay in English in both languages (they are what the user sees);
  * no emoji, no em dash, ASCII punctuation only.
"""

from __future__ import annotations

import math
import re
from typing import Callable

import manual_labels
from manual_labels import n


def duck_shelf_db(f: float, f0: float, gain: float, fs: float = 48000.0) -> float:
    """Magnitude in dB of the RBJ low shelf (S = 1) of src/core/DuckShelf.h at frequency f."""
    a = math.sqrt(gain)
    w0 = 2 * math.pi * f0 / fs
    c, al = math.cos(w0), math.sin(w0) / 2 * math.sqrt(2)
    sa = math.sqrt(a)
    b = (a * ((a + 1) - (a - 1) * c + 2 * sa * al), 2 * a * ((a - 1) - (a + 1) * c), a * ((a + 1) - (a - 1) * c - 2 * sa * al))
    d = ((a + 1) + (a - 1) * c + 2 * sa * al, -2 * ((a - 1) + (a + 1) * c), (a + 1) + (a - 1) * c - 2 * sa * al)
    z = complex(math.cos(2 * math.pi * f / fs), math.sin(2 * math.pi * f / fs))
    h = (b[0] + b[1] / z + b[2] / z ** 2) / (d[0] + d[1] / z + d[2] / z ** 2)
    return 20 * math.log10(abs(h))

# Chapter numbers are fixed here so cross-references cannot drift; build_manual() asserts them.
CH = {
    "overview": 1, "start": 2, "voices": 3, "seq": 4, "samplers": 5, "strip": 6,
    "master": 7, "midi": 8, "presets": 9, "host": 10, "ref": 11,
}

PARAM_GROUPS = [
    ("Mixer", "Mixer (channels 1-8)", "Mixer (canali 1-8)"),
    ("Kick", "Kick (channel 1)", "Kick (canale 1)"),
    ("Snare", "Snare (channel 2)", "Snare (canale 2)"),
    ("Hats", "Hats (channel 3)", "Hats (canale 3)"),
    ("Tom", "Tom (channel 4)", "Tom (canale 4)"),
    ("Perc 1", "Perc 1 (channel 5)", "Perc 1 (canale 5)"),
    ("Perc 2", "Perc 2 (channel 6)", "Perc 2 (canale 6)"),
    ("Bass", "Bass, offbeat 303 (channel 7)", "Bass, 303 offbeat (canale 7)"),
    ("Acid", "Acid, 303 (channel 8)", "Acid, 303 (canale 8)"),
    ("Sidechain", "Sidechain (kick to bass)", "Sidechain (da kick a basso)"),
    ("Global", "Global and timing", "Globali e timing"),
    ("Master", "Master chain and sound-system effects", "Catena master ed effetti sound-system"),
    ("AUTO", "AUTO mode", "Modalità AUTO"),
    ("Sampler A", "Sampler A", "Sampler A"),
    ("Sampler B", "Sampler B", "Sampler B"),
    ("Chaosillator", "Chaosillator XY pad", "Pad XY Chaosillator"),
]

# Hz of the shown unit per ParamText kind
UNIT = {
    "Hz": ("Hz (note)", "Hz (nota)"), "Cutoff": ("Hz, log", "Hz, log"), "Seconds": ("s / ms", "s / ms"),
    "Gain": ("dB", "dB"), "Db": ("dB", "dB"), "Pan": ("L / C / R", "L / C / R"), "DjFilter": ("LP / HP, Hz", "LP / HP, Hz"),
    "Drive": ("dB", "dB"), "Percent": ("%", "%"), "int": ("index", "indice"), "bool": ("Off / On", "Off / On"),
}


def pipe(s: str) -> str:
    return s.replace("|", "\\|")


class Doc:
    def __init__(self, lang: str, data: dict, img_prefix: str, pdf: bool):
        self.lang = lang
        self.en = lang == "en"
        self.d = data
        self.k = data["k"]
        self.ht = data["ht"]
        self.img_prefix = img_prefix
        self.pdf = pdf
        self.out: list[str] = []
        self.h1n = 0
        self.h2n = 0
        self.fign = 0
        self.formulas: list[tuple[str, str]] = []

    # ---------------------------------------------------------------- basics
    def T(self, en: str, it: str) -> str:
        return en if self.en else it

    def v(self, name: str, i: int = 0) -> float:
        return self.k[name][i]

    def add(self, *lines: str) -> None:
        self.out.extend(lines)

    def p(self, text: str) -> None:
        self.out.extend([text, ""])

    def h1(self, key: str, en: str, it: str) -> None:
        self.h1n += 1
        self.h2n = 0
        if CH[key] != self.h1n:
            raise AssertionError(f"chapter {key} is number {self.h1n}, expected {CH[key]}")
        if self.h1n > 1:
            self.out.extend(["---", ""])
        self.out.extend([f"# {self.h1n}. {self.T(en, it)}", ""])

    def h2(self, en: str, it: str) -> None:
        self.h2n += 1
        self.out.extend([f"## {self.h1n}.{self.h2n} {self.T(en, it)}", ""])

    def h3(self, text: str) -> None:
        self.out.extend([f"### {text}", ""])

    def bullets(self, items: list[str]) -> None:
        self.out.extend([f"- {i}" for i in items] + [""])

    def numbered(self, items: list[str]) -> None:
        self.out.extend([f"{i + 1}. {t}" for i, t in enumerate(items)] + [""])

    def note(self, text: str) -> None:
        self.out.extend([f"> {text}", ""])

    @staticmethod
    def table_lines(headers: list[str], rows: list[list[str]], weights: list[int] | None = None) -> list[str]:
        w = weights or [1] * len(headers)
        lines = ["| " + " | ".join(headers) + " |", "|" + "|".join("-" * max(3, 4 * x) for x in w) + "|"]
        lines += ["| " + " | ".join(pipe(c) for c in r) + " |" for r in rows]
        return lines + [""]

    def table(self, headers: list[str], rows: list[list[str]], weights: list[int] | None = None) -> None:
        self.out.extend(self.table_lines(headers, rows, weights))

    def fig(self, name: str, caption_en: str, caption_it: str) -> None:
        self.fign += 1
        cap = f"{self.T('Figure', 'Figura')} {self.fign}. {self.T(caption_en, caption_it)}"
        attr = "{width=100%}" if self.pdf else ""
        path = f"{self.img_prefix}diagrams/{name}-{self.lang}.svg"
        self.out.extend([f"![{cap}]({path}){attr}", "", f"*{cap}*", ""])

    def formula(self, tex: str, source: str, title_en: str, title_it: str, **vals: object) -> None:
        for key, val in vals.items():
            tex = tex.replace(f"@{key}@", val if isinstance(val, str) else n(float(val)))
        if "@" in tex:
            raise AssertionError(f"unfilled formula placeholder in {tex!r}")
        self.formulas.append((self.T(title_en, title_it), source))
        self.out.extend(["$$", tex, "$$", ""])

    def ref(self, key: str) -> str:
        return f"{self.T('chapter', 'capitolo')} {CH[key]}"

    # ---------------------------------------------------------------- host text helpers
    def htext(self, p, v: float) -> str:
        kind, slope, dec = self.d["kinds"].get(p.id_str, (None, 0.0, 0))
        if p.unit_kind == "bool":
            return "On" if v >= 0.5 else "Off"
        if p.unit_kind == "int":
            return str(int(v))
        return self.ht.text(kind or "Percent", v, slope, dec)

    def unit(self, p) -> str:
        e, i = UNIT[p.unit_kind]
        return self.T(e, i)


# ---------------------------------------------------------------------------
# Chapters
# ---------------------------------------------------------------------------
def front_matter(doc: Doc) -> list[str]:
    d = doc.d
    c = d["cmake"]
    spec = " | ".join([
        doc.T("8 voices", "8 voci"), doc.T("Dual sampler A/B", "Doppio sampler A/B"),
        f"{len(d['params'])} " + doc.T("automatable parameters", "parametri automatizzabili"),
        f"VST3 / AU ({c['plugin_code']}/{c['mfg_code']}) / Standalone", "MIT",
    ])
    sub = doc.T("Reference Manual: 8-Channel Procedural Acid and Free Tekno Groovebox",
                "Manuale di riferimento: groovebox procedurale Acid e Free Tekno a 8 canali")
    return [
        "---", 'title: "OldSchoolBox MKII"', f'subtitle: "{sub}"', f'version: "{c["version"]}"',
        'author: "Fabrizio Salmi (fabrizio.salmi@gmail.com)"', f'date: "{d["date"]}"', f"lang: {doc.lang}",
        f'toc_title: "{doc.T("Table of Contents", "Indice")}"', 'cover_image: "screenshot.png"',
        f'spec_strip: "{spec}"', "---", "",
    ]


def ch_overview(doc: Doc) -> None:
    d, T, v = doc.d, doc.T, doc.v
    c = d["cmake"]
    doc.h1("overview", "Overview and Signal Flow", "Panoramica e flusso del segnale")
    doc.h2("What OldSchoolBox MKII is", "Che cos'è OldSchoolBox MKII")
    doc.p(T(
        "OldSchoolBox MKII is a cross-platform, real-time procedural Acid and Free Tekno groovebox built on JUCE 8. "
        "Six drum voices and two 303 basslines are synthesized in real time. Two sampler buses (`SAMPLER A` and "
        "`SAMPLER B`) add built-in banks and your own WAV/AIFF files. A `SpiralFx` unit, a `Chaosillator` X-Y pad, a "
        "beat-synced LFO bank and a sound-system master chain complete the instrument.",
        "OldSchoolBox MKII è una groovebox procedurale Acid e Free Tekno, multipiattaforma e in tempo reale, "
        "costruita su JUCE 8. Sei voci di batteria e due linee di basso 303 sono sintetizzate in tempo reale. "
        "Due bus sampler (`SAMPLER A` e `SAMPLER B`) aggiungono banchi interni e file WAV/AIFF personali. "
        "Un'unità `SpiralFx`, un pad X-Y `Chaosillator`, un banco di LFO sincronizzati al tempo e una catena master "
        "da sound system completano lo strumento."))
    doc.p(T(
        "The manual follows the order in which you meet the instrument: signal flow (this chapter), first launch "
        f"({doc.ref('start')}), the eight channels ({doc.ref('voices')}), the sequencer ({doc.ref('seq')}), the "
        f"samplers ({doc.ref('samplers')}), the channel strip ({doc.ref('strip')}), the master chain "
        f"({doc.ref('master')}), MIDI ({doc.ref('midi')}), presets and export ({doc.ref('presets')}), host "
        f"automation ({doc.ref('host')}) and the reference tables ({doc.ref('ref')}).",
        "Il manuale segue l'ordine in cui si incontra lo strumento: flusso del segnale (questo capitolo), primo "
        f"avvio ({doc.ref('start')}), gli otto canali ({doc.ref('voices')}), il sequencer ({doc.ref('seq')}), i "
        f"sampler ({doc.ref('samplers')}), il canale ({doc.ref('strip')}), la catena master "
        f"({doc.ref('master')}), il MIDI ({doc.ref('midi')}), preset ed export ({doc.ref('presets')}), "
        f"l'automazione host ({doc.ref('host')}) e le tabelle di riferimento ({doc.ref('ref')})."))
    doc.note(T(
        "How to read the numbers. Tables, parameter ranges, formulas and diagram labels are generated from the C++ "
        "sources by `scripts/generate_manuals.py`. A formula states the constant exactly as the code uses it; "
        "the last section of the reference chapter lists the source file of every formula. Identifiers, UI labels "
        "and parameter ids are printed in code style and are not translated.",
        "Come leggere i numeri. Tabelle, intervalli dei parametri, formule ed etichette dei diagrammi sono generati "
        "dai sorgenti C++ da `scripts/generate_manuals.py`. Una formula riporta la costante esattamente come la usa "
        "il codice; l'ultima sezione del capitolo di riferimento elenca il file sorgente di ogni formula. "
        "Identificatori, etichette dell'interfaccia e id dei parametri sono in stile codice e non sono tradotti."))

    doc.h2("Technical specifications", "Specifiche tecniche")
    buses = ", ".join(d["buses"])
    tp_delay = int(doc.v("tp_det", 0)) + 1
    lat44 = round(doc.v("lim_look_s") * 44100) + tp_delay
    lat48 = round(doc.v("lim_look_s") * 48000) + tp_delay
    rows = [
        [T("Version", "Versione"), f"`v{c['version']} MKII`"],
        [T("Plugin formats", "Formati plugin"),
         T(f"VST3, Audio Unit (`aumu {c['plugin_code']} {c['mfg_code']}` on macOS), Standalone app",
           f"VST3, Audio Unit (`aumu {c['plugin_code']} {c['mfg_code']}` su macOS), app Standalone")],
        [T("Architectures", "Architetture"),
         T("macOS universal (`arm64` + `x86_64`), Windows (`x64` and `ARM64`, static MSVC runtime), "
           "Linux (`x86_64` and `arm64`)",
           "macOS universal (`arm64` + `x86_64`), Windows (`x64` e `ARM64`, runtime MSVC statico), "
           "Linux (`x86_64` e `arm64`)")],
        [T("Output buses", "Bus di uscita"),
         T(f"1 stereo main bus (`Main`) + 10 optional stereo aux buses ({buses}, SamplerA, SamplerB)",
           f"1 bus stereo principale (`Main`) + 10 bus aux stereo opzionali ({buses}, SamplerA, SamplerB)")],
        [T("Parameters", "Parametri"),
         T(f"{len(d['params'])} automatable APVTS parameters, smoothed with a {n(doc.v('smooth_s') * 1000)} ms "
           "time constant",
           f"{len(d['params'])} parametri APVTS automatizzabili, smussati con costante di tempo di "
           f"{n(doc.v('smooth_s') * 1000)} ms")],
        [T("Sequencer", "Sequencer"),
         T("1 to 64 steps per channel (independent polyrhythms); events are split at their exact sample offset",
           "da 1 a 64 step per canale (poliritmi indipendenti); gli eventi sono divisi al campione esatto")],
        [T("Anti-click", "Anti-click"),
         T(f"{n(doc.v('ramp_s') * 1000)} ms linear ramps on mute, solo, `TIGHT` and `MONO <120`; "
           f"{n(doc.v('iso_ramp_s') * 1000)} ms ramps on the isolator kills and the X-Y pad; "
           f"{n(doc.v('kill_fade_s') * 1000)} ms time constant on `KILL SUB`",
           f"rampe lineari di {n(doc.v('ramp_s') * 1000)} ms su mute, solo, `TIGHT` e `MONO <120`; "
           f"rampe di {n(doc.v('iso_ramp_s') * 1000)} ms sui kill dell'isolator e sul pad X-Y; "
           f"costante di tempo di {n(doc.v('kill_fade_s') * 1000)} ms su `KILL SUB`")],
        [T("Latency", "Latenza"),
         T(f"the limiter lookahead of {n(doc.v('lim_look_s') * 1000)} ms plus the {tp_delay}-sample delay of "
           f"its true-peak detector is reported to the host ({lat44} samples at 44.1 kHz, {lat48} at 48 kHz)",
           f"il lookahead del limiter di {n(doc.v('lim_look_s') * 1000)} ms più il ritardo di {tp_delay} campioni "
           f"del suo rilevatore di true peak è comunicato all'host ({lat44} campioni a 44.1 kHz, {lat48} a 48 kHz)")],
        [T("Output ceiling", "Tetto di uscita"),
         T(f"configurable {n(doc.v('lim_ceil_range', 0))} to {n(doc.v('lim_ceil_range', 1))} dBTP "
           f"(default {n(doc.v('lim_ceil_range', 3))} dBTP) with input trim "
           f"{n(doc.v('lim_trim_range', 0))} to +{n(doc.v('lim_trim_range', 1))} dB and latency-preserving bypass, "
           f"see section {CH['master']}.9",
           f"configurabile da {n(doc.v('lim_ceil_range', 0))} a {n(doc.v('lim_ceil_range', 1))} dBTP "
           f"(predefinito {n(doc.v('lim_ceil_range', 3))} dBTP) con input trim da "
           f"{n(doc.v('lim_trim_range', 0))} a +{n(doc.v('lim_trim_range', 1))} dB e bypass a latenza costante, "
           f"vedi sezione {CH['master']}.9")],
        [T("Real-time safety", "Sicurezza real-time"),
         T("no heap allocation inside `processBlock`; lock-free atomics between UI and audio",
           "nessuna allocazione heap dentro `processBlock`; atomici lock-free tra UI e audio")],
    ]
    doc.table([T("Specification", "Specifica"), T("Value", "Valore")], rows, [1, 4])

    doc.h2("Signal flow", "Flusso del segnale")
    doc.p(T(
        "The diagram follows the order of the processing code in `PluginProcessor.cpp`; the generator checks that "
        "order and stops if it changes. Each voice is rendered, scaled by volume and pan, folded to mono below the "
        "crossover, passed through its two insert effects and added to the main bus. `PERC 1`, `PERC 2` and both "
        "samplers also feed the `SpiralFx` send. Everything after the sum is the master chain, described in "
        f"{doc.ref('master')}.",
        "Il diagramma segue l'ordine del codice di elaborazione in `PluginProcessor.cpp`; il generatore verifica "
        "quell'ordine e si ferma se cambia. Ogni voce viene renderizzata, scalata da volume e pan, resa mono sotto "
        "il crossover, fatta passare nei due effetti insert e sommata al bus principale. Anche `PERC 1`, `PERC 2` "
        "e i due sampler alimentano il send di `SpiralFx`. Tutto ciò che segue la somma è la catena master, "
        f"descritta nel {doc.ref('master')}."))
    doc.fig("signal-flow", "Signal flow from the voices to the main output.",
            "Flusso del segnale dalle voci all'uscita principale.")
    doc.bullets([
        T("**Aux outputs** are tapped after the insert effects and before the sum, so a DAW can record each voice "
          "with its volume, pan and inserts but without the master chain.",
          "Le **uscite aux** sono prelevate dopo gli effetti insert e prima della somma: un DAW può registrare ogni "
          "voce con volume, pan e insert ma senza catena master."),
        T("**Chaosillator routing.** With the target `MASTER` the X-Y pad sits after `TIGHT` as drawn. With any "
          "other target, the selected channel or group is routed through the pad first and re-joins the main bus "
          "before `MASTER DRIVE`.",
          "**Routing del Chaosillator.** Con target `MASTER` il pad X-Y sta dopo `TIGHT` come disegnato. Con "
          "qualunque altro target, il canale o gruppo scelto passa prima dal pad e rientra nel bus principale "
          "prima di `MASTER DRIVE`."),
        T("**Kick ducking.** Each kick hit also triggers an envelope that lowers the wet signal of the delay, the "
          "reverb and the samplers (section 3.4).",
          "**Ducking del kick.** Ogni colpo di kick attiva anche un inviluppo che abbassa il segnale wet di delay, "
          "riverbero e sampler (sezione 3.4)."),
    ])


def ch_start(doc: Doc) -> None:
    d, T = doc.d, doc.T
    ver = d["cmake"]["version"]
    doc.h1("start", "Getting Started", "Per iniziare")
    doc.h2("Installation", "Installazione")
    doc.h3("macOS (Apple Silicon and Intel)")
    doc.numbered([
        T(f"Download `OldSchoolBox-v{ver}-macOS-universal.dmg` (or `.zip`) from GitHub Releases.",
          f"Scarica `OldSchoolBox-v{ver}-macOS-universal.dmg` (o `.zip`) da GitHub Releases."),
        T("Open the DMG and drag `OldSchoolBox.app` into `/Applications`.",
          "Apri il DMG e trascina `OldSchoolBox.app` in `/Applications`."),
        T("Copy `Plugins/OldSchoolBox.vst3` to `~/Library/Audio/Plug-Ins/VST3/`.",
          "Copia `Plugins/OldSchoolBox.vst3` in `~/Library/Audio/Plug-Ins/VST3/`."),
        T("Copy `Plugins/OldSchoolBox.component` to `~/Library/Audio/Plug-Ins/Components/`.",
          "Copia `Plugins/OldSchoolBox.component` in `~/Library/Audio/Plug-Ins/Components/`."),
        T(f"Rescan plugins in your DAW. To check the Audio Unit in Terminal: `auval -v aumu "
          f"{d['cmake']['plugin_code']} {d['cmake']['mfg_code']}`.",
          f"Riesegui la scansione dei plugin nel DAW. Per verificare l'Audio Unit da Terminale: `auval -v aumu "
          f"{d['cmake']['plugin_code']} {d['cmake']['mfg_code']}`."),
    ])
    doc.p(T("From v0.9.7 the app, the VST3, the AU and the DMG are signed with a Developer ID and notarized by "
            "Apple, with the ticket stapled, so Gatekeeper opens them without an online check.",
            "Dalla v0.9.7 l'app, il VST3, l'AU e il DMG sono firmati con un Developer ID e notarizzati da Apple, "
            "con il ticket allegato, quindi Gatekeeper li apre senza bisogno di un controllo online."))
    doc.h3("Windows (x64 and ARM64)")
    doc.numbered([
        T(f"Extract `OldSchoolBox-v{ver}-Windows-x64.zip` (or the `ARM64` zip). The MSVC runtime is linked "
          "statically, so no redistributable is needed.",
          f"Estrai `OldSchoolBox-v{ver}-Windows-x64.zip` (o lo zip `ARM64`). Il runtime MSVC è collegato "
          "staticamente: non serve alcun redistributable."),
        T("Run `OldSchoolBox.exe` for Standalone use.", "Avvia `OldSchoolBox.exe` per l'uso Standalone."),
        T("Copy `OldSchoolBox.vst3` into `C:\\Program Files\\Common Files\\VST3\\`.",
          "Copia `OldSchoolBox.vst3` in `C:\\Program Files\\Common Files\\VST3\\`."),
    ])
    doc.h3("Linux (x86_64 and arm64)")
    doc.numbered([
        T(f"Extract `OldSchoolBox-v{ver}-Linux-x86_64.tar.gz` (or the `arm64` archive).",
          f"Estrai `OldSchoolBox-v{ver}-Linux-x86_64.tar.gz` (o l'archivio `arm64`)."),
        T("Run `./OldSchoolBox` for Standalone use.", "Avvia `./OldSchoolBox` per l'uso Standalone."),
        T("Copy `OldSchoolBox.vst3` into `~/.vst3/`.", "Copia `OldSchoolBox.vst3` in `~/.vst3/`."),
    ])

    doc.h2("First launch", "Primo avvio")
    doc.p(T(
        "OldSchoolBox opens at 160 BPM with the Kick soloed, ready for a soundcheck. Inside a DAW, tempo and "
        "transport follow the host (`AudioPlayHead`). When the host is stopped, or in Standalone, use `PLAY` "
        "(`Space`) and tap tempo (`T`). The tempo is clamped to "
        f"{n(doc.v('bpm_min', 0))} to {n(doc.v('bpm_min', 1))} BPM; when the host is not playing, the nudge control "
        f"can shift it by up to {n(doc.v('nudge_max', 1))} %.",
        "OldSchoolBox si apre a 160 BPM con il Kick in solo, pronto per un soundcheck. Dentro un DAW tempo e "
        "trasporto seguono l'host (`AudioPlayHead`). Con host fermo, o in Standalone, usa `PLAY` (`Space`) e il "
        f"tap tempo (`T`). Il tempo è limitato tra {n(doc.v('bpm_min', 0))} e {n(doc.v('bpm_min', 1))} BPM; con "
        f"l'host fermo il controllo nudge può spostarlo fino a {n(doc.v('nudge_max', 1))} %."))
    doc.p(T("A first groove in five steps:", "Un primo groove in cinque passi:"))
    doc.numbered([
        T("Open `PRESET` in the top bar and pick one of the factory presets (section 9.1).",
          "Apri `PRESET` nella barra superiore e scegli un preset di fabbrica (sezione 9.1)."),
        T("Press `Space` to start the transport.", "Premi `Space` per avviare il trasporto."),
        T("Press `1` to `8` to toggle the mute of channels 1 to 8; mute changes follow the `QNT` setting "
          "(section 4.6).",
          "Premi da `1` a `8` per attivare o disattivare il mute dei canali da 1 a 8; i cambi di mute seguono "
          "l'impostazione `QNT` (sezione 4.6)."),
        T("Turn the four main knobs of a channel; press `FLIP` for pan and the secondary parameters.",
          "Gira le quattro manopole principali di un canale; premi `FLIP` per pan e parametri secondari."),
        T("Drag `EXPORT>` into your DAW to get a 4-bar WAV loop (section 9.3).",
          "Trascina `EXPORT>` nel DAW per ottenere un loop WAV di 4 battute (sezione 9.3)."),
    ])

    doc.h2("Interface layout", "Struttura dell'interfaccia")
    doc.table([T("Zone", "Zona"), T("Contents", "Contenuto")], [
        [T("Top bar", "Barra superiore"),
         T("`OLDSCHOOLBOX` with a clickable version badge, `PRESET` (factory and `.osb` user presets), undo and "
           "redo, a telemetry and hover-hint bar, `EXPORT>`, `AUTO` (`MUT` and `DRF` appear only while active), "
           "the settings gear (themes, knob styles, visual FX, zoom, MIDI) and help (`?`).",
           "`OLDSCHOOLBOX` con badge versione cliccabile, `PRESET` (preset di fabbrica e utente `.osb`), undo e "
           "redo, una barra di telemetria e suggerimenti, `EXPORT>`, `AUTO` (`MUT` e `DRF` compaiono solo se "
           "attivo), l'ingranaggio delle impostazioni (temi, stili manopola, effetti visivi, zoom, MIDI) e "
           "l'aiuto (`?`).")],
        [T("Eight channel strips", "Otto canali"),
         T("Left column `KICK`, `SNARE`, `HATS`, `TOM`; right column `PERC 1`, `PERC 2`, `BASS`, `ACID`. Each strip "
           "has a vertical volume fader, a peak-hold meter, `M` (mute), `S` (solo), two insert effect toggles "
           "(`FX1`, `FX2`), `LFO`, `FLIP` (face A synth knobs, face B pan and secondary parameters), four "
           "quick-jam slots and four main knobs.",
           "Colonna sinistra `KICK`, `SNARE`, `HATS`, `TOM`; colonna destra `PERC 1`, `PERC 2`, `BASS`, `ACID`. "
           "Ogni canale ha un fader di volume verticale, un meter con peak-hold, `M` (mute), `S` (solo), due "
           "toggle per gli effetti insert (`FX1`, `FX2`), `LFO`, `FLIP` (faccia A manopole di sintesi, faccia B "
           "pan e parametri secondari), quattro slot quick-jam e quattro manopole principali.")],
        [T("Center", "Centro"),
         T("Transport (`PLAY/STOP`, BPM, `QNT`, scenes `A` to `D`, `REVERT`, `FILL`), `PAT LEN` and screens: "
           "`SEQ`, `MATRIX`, `MIX`, `LFO`, `SMPL`, `CHAOS` and `SCOPE`.",
           "Trasporto (`PLAY/STOP`, BPM, `QNT`, scene da `A` a `D`, `REVERT`, `FILL`), `PAT LEN` e schermate: "
           "`SEQ`, `MATRIX`, `MIX`, `LFO`, `SMPL`, `CHAOS` e `SCOPE`.")],
        [T("Bottom bar", "Barra inferiore"),
         T("`SAMPLER A` (left), `MASTER` effects with the `OUT` fader and the gain-reduction and L/R meters "
           "(center), `SAMPLER B` (right).",
           "`SAMPLER A` (sinistra), effetti `MASTER` con fader `OUT` e meter di gain reduction e L/R (centro), "
           "`SAMPLER B` (destra).")],
        [T("PRO HUD", "PRO HUD"),
         T("Resizable overlay opened with `Tab` or from the gear menu: `SEQ PRO` (64-step lane editor), "
           "`SAMPLER PRO` (full-width waveform and Euclidean gate) and `CHAOS X-Y`.",
           "Overlay ridimensionabile aperto con `Tab` o dal menu dell'ingranaggio: `SEQ PRO` (editor a corsie "
           "da 64 step), `SAMPLER PRO` (forma d'onda a tutta larghezza e gate euclideo) e `CHAOS X-Y`.")],
    ], [1, 5])

    doc.h2("Knob, fader and mouse gestures", "Gesti su manopole, fader e mouse")
    doc.table([T("Gesture", "Gesto"), T("Behavior", "Comportamento")], [
        ["Drag", T("Continuous edit", "Modifica continua")],
        ["`Shift + Drag`", T("Fine precision", "Precisione fine")],
        ["`Alt + Drag`", T("Spring-back: the value returns to where it was when you release the mouse",
                           "Spring-back: il valore torna a quello di partenza al rilascio del mouse")],
        [T("Double-click", "Doppio clic"), T("Reset to the musical default", "Ripristina il valore predefinito")],
        [T("Mouse wheel", "Rotella del mouse"), T("Micro-adjust the value under the cursor",
                                                    "Regolazione fine del valore sotto il cursore")],
        [T("`Right-click` on a knob", "`Clic destro` su una manopola"),
         T("MIDI CC learn (`Shift + Right-click` clears the binding)",
           "MIDI CC learn (`Shift + clic destro` cancella l'assegnazione)")],
        [T("`Shift + Click` on `M`", "`Shift + Clic` su `M`"),
         T("Mute immediately, ignoring the `QNT` boundary", "Mute immediato, ignora il limite `QNT`")],
        [T("`Right-click` on a strip header", "`Clic destro` sull'intestazione del canale"),
         T("Open the Euclidean generator for that channel (section 4.5)",
           "Apre il generatore euclideo per quel canale (sezione 4.5)")],
        [T("Gear icon", "Icona ingranaggio"),
         T("Themes, knob styles, visual FX, zoom, MIDI presets, MIDI output, `PRO HUD`",
           "Temi, stili manopola, effetti visivi, zoom, preset MIDI, uscita MIDI, `PRO HUD`")],
    ], [2, 4])


def ch_voices(doc: Doc) -> None:
    d, T, v = doc.d, doc.T, doc.v
    doc.h1("voices", "The Eight Channels and Their Voices", "Gli otto canali e le loro voci")
    doc.h2("Channel map", "Mappa dei canali")
    names = ["KICK", "SNARE", "HATS", "TOM", "PERC 1", "PERC 2", "BASS", "ACID"]
    bus = d["buses"]
    classes = ["KickVoice", "SnareVoice", "HatsVoice", "TomVoice", "Perc1Voice", "Perc2Voice", "BassVoice",
               "BassVoice"]
    notes = [d["midi"][k] for k in ("KICK", "SNARE", "HAT", "TOM", "PERC1", "PERC2")]
    rows = []
    for i in range(8):
        trig = (T(f"note {notes[i]}, any channel except 1, 2, 16", f"nota {notes[i]}, qualsiasi canale tranne 1, 2, 16")
                if i < 6 else T(f"any note, MIDI channel {i - 5}", f"qualsiasi nota, canale MIDI {i - 5}"))
        rows.append([str(i + 1), f"**{names[i]}**", f"`{bus[i]}`", f"`{classes[i]}`", trig, f"`vol_{i}`, `pan_{i}`"])
    doc.table([T("Ch", "Can."), T("UI name", "Nome UI"), T("Bus", "Bus"), T("Voice class", "Classe voce"),
               T("MIDI trigger", "Trigger MIDI"), T("Volume, pan", "Volume, pan")], rows, [1, 2, 2, 3, 6, 3])

    doc.h2("Drum voices", "Voci di batteria")
    doc.p(T(
        "The kick is described in detail because it carries the most processing. The other five drum voices are "
        "summarised with the constants found in their source files; knob ranges are in the reference tables "
        f"({doc.ref('ref')}).",
        "Il kick è descritto in dettaglio perché ha l'elaborazione più ricca. Le altre cinque voci di batteria "
        "sono riassunte con le costanti presenti nei loro file sorgente; gli intervalli delle manopole sono nelle "
        f"tabelle di riferimento ({doc.ref('ref')})."))
    doc.h3("KICK (`KickVoice`)")
    doc.fig("kick-voice", "Kick voice block diagram.", "Schema a blocchi della voce Kick.")
    fast0, fast1 = v("k_pitch_fast", 0), v("k_pitch_fast", 1)
    doc.p(T(
        "A fast and a slow pitch envelope are blended and scale the oscillator frequency; the sub oscillator runs at "
        "half that frequency with a floor, so it follows the sweep without dropping below the sound-system range.",
        "Un inviluppo di intonazione veloce e uno lento sono miscelati e modulano la frequenza dell'oscillatore; "
        "il sub gira a metà di quella frequenza con un minimo, così segue il glide senza scendere sotto la gamma "
        "da sound system."))
    doc.formula(
        r"\begin{aligned} f(t) &= \mathrm{clamp}\!\Big(T + T\,P\,(@a@ + @b@\,P)\,\big(@w1@\,e_f(t) + @w2@\,e_s(t)\big),\ 25,\ 1300\Big)\,\big(1 + @sigh@\,b(t)\big) \\ "
        r"f_{sub}(t) &= \max\!\big(@floor@,\ \tfrac{f(t)}{2}\big) \end{aligned}",
        "src/voices/KickVoice.h, KickVoice::tick (extraPitch, pitchSweep, bodyEnv, subFreq)",
        "Kick pitch and sub frequency", "Intonazione e frequenza del sub del kick",
        a=v("k_extra_pitch", 0), b=v("k_extra_pitch", 1), w1=v("k_sweep", 0), w2=v("k_sweep", 1),
        sigh=v("k_sigh"), floor=v("k_sub_floor"))
    doc.p(T(
        f"Here $T$ is `kick_tune` in Hz, $P$ is `kick_pitchenv`, and $e_f$, $e_s$ are exponential envelopes that "
        f"start at 1: $e_f$ has time constant ${n(fast0 * 1000)} + {n(fast1 * 1000)}\\,(1 - P)$ ms and $e_s$ has "
        f"${n(v('k_pitch_slow', 0) * 1000)} + {n(v('k_pitch_slow', 1) * 1000)}\\,D$ ms, with $D$ = `kick_decay` in "
        f"seconds. $b(t)$ is the body envelope (1 at the hit, time constant $\\tau_{{body}}$ below): the body starts "
        f"{n(v('k_sigh') * 100)}% sharp and relaxes to the set pitch as it decays, the level-dependent pitch drop "
        "of an analog bass drum.",
        f"$T$ è `kick_tune` in Hz, $P$ è `kick_pitchenv`, ed $e_f$, $e_s$ sono inviluppi esponenziali che partono "
        f"da 1: $e_f$ ha costante di tempo ${n(fast0 * 1000)} + {n(fast1 * 1000)}\\,(1 - P)$ ms ed $e_s$ ha "
        f"${n(v('k_pitch_slow', 0) * 1000)} + {n(v('k_pitch_slow', 1) * 1000)}\\,D$ ms, con $D$ = `kick_decay` "
        f"in secondi. $b(t)$ è l'inviluppo del corpo (1 al colpo, costante di tempo $\\tau_{{body}}$ qui sotto): il corpo parte "
        f"{n(v('k_sigh') * 100)}% più acuto e scende all'intonazione impostata mentre decade, il calo di "
        "intonazione dipendente dal livello di una cassa analogica."))
    doc.formula(
        r"\tau_{body} = @tb@\,D\ \mathrm{s} \qquad \tau_{sub} = @ts@\,D\ \mathrm{s} \qquad "
        r"y = (@wb@\,\mathrm{body} + @wsub@\,\mathrm{sub})\,v_{body} + @wc@\,\mathrm{click} + @wbe@\,\mathrm{beater}",
        "src/voices/KickVoice.h, KickVoice::noteOn (bodyDecayCoeff, subDecayCoeff) and tick (core dry mix)",
        "Kick envelopes and mix", "Inviluppi e mix del kick",
        tb=v("k_body_tau"), ts=v("k_sub_tau"), wb=v("k_mix", 0), wsub=v("k_mix", 1), wc=v("k_mix", 2),
        wbe=v("k_mix", 3))
    doc.p(T(
        f"Body and sub are scaled by $v_{{body}} = {n(v('k_velbody', 0))} + {n(v('k_velbody', 1))}\\,v$ for the "
        f"hit velocity $v$. The drive acts only above {n(v('k_split_hz'))} Hz: the low band gets a light `tanh`, the high band two "
        f"cascaded saturators whose gain is $1 + {n(v('k_valve_a'))}\\,\\mathrm{{drive}}$ (valve A) and "
        f"$1 + {n(v('k_valve_b'))}\\,\\mathrm{{drive}}$ (valve B). The sub weight survives full drive. The rumble layer "
        f"is a four-tap feedback network (taps at {v_str(d, 'k_rumble_taps')} ms) with a {n(v('k_rumble_lp'))} Hz "
        f"low-pass, ducked at note on. After the mix a {n(v('k_dc_hz'))} Hz DC blocker, a "
        f"{n(v('k_out_hz') / 1000)} kHz low-pass and a `tanh` soft ceiling with gain "
        f"${n(v('k_ceiling', 0))} + {n(v('k_ceiling', 1))}\\,\\mathrm{{drive}}$ close the voice.",
        f"Corpo e sub sono scalati da $v_{{body}} = {n(v('k_velbody', 0))} + {n(v('k_velbody', 1))}\\,v$, con $v$ "
        f"la velocity del colpo. Il drive agisce solo sopra {n(v('k_split_hz'))} Hz: la banda bassa riceve una `tanh` leggera, quella "
        f"alta due saturatori in cascata con guadagno $1 + {n(v('k_valve_a'))}\\,\\mathrm{{drive}}$ (valvola A) e "
        f"$1 + {n(v('k_valve_b'))}\\,\\mathrm{{drive}}$ (valvola B). Il peso del sub sopravvive al drive massimo. "
        f"Il layer rumble è una rete di feedback a quattro tap (tap a {v_str(d, 'k_rumble_taps')} ms) con "
        f"passa-basso a {n(v('k_rumble_lp'))} Hz, abbassata al note on. Dopo il mix chiudono la voce un blocco "
        f"DC a {n(v('k_dc_hz'))} Hz, un passa-basso a {n(v('k_out_hz') / 1000)} kHz e un soft ceiling `tanh` "
        f"con guadagno ${n(v('k_ceiling', 0))} + {n(v('k_ceiling', 1))}\\,\\mathrm{{drive}}$."))
    doc.p(T("The kick note-on also triggers both bass sidechain duckers and the master effects ducking envelope "
            "(section 3.4).",
            "Il note on del kick attiva anche i due ducker sidechain dei bassi e l'inviluppo di ducking degli "
            "effetti master (sezione 3.4)."))

    doc.h3(T("The other drum voices", "Le altre voci di batteria"))
    rows = [
        ["**SNARE**", T(
            f"Pitched body with partials at {n(v('sn_partials', 0))}x and {n(v('sn_partials', 1))}x of the swept "
            f"frequency; sweep depth {n(v('sn_sweep_depth'))}x with a {n(v('sn_sweep_s') * 1000)} ms time constant; "
            f"snap transient {n(v('sn_snap_s') * 1000)} ms; noise high-passed at {n(v('sn_noise_hp'))} Hz and "
            f"low-passed at {n(v('sn_noise_lp'))} Hz; output low-pass {n(v('sn_out_lp'))} Hz; length "
            f"{n(v('sn_len'))} x decay",
            f"Corpo intonato con parziali a {n(v('sn_partials', 0))}x e {n(v('sn_partials', 1))}x della frequenza "
            f"con glide; profondità del glide {n(v('sn_sweep_depth'))}x con costante di {n(v('sn_sweep_s') * 1000)} "
            f"ms; transiente snap {n(v('sn_snap_s') * 1000)} ms; rumore filtrato passa-alto a "
            f"{n(v('sn_noise_hp'))} Hz e passa-basso a {n(v('sn_noise_lp'))} Hz; passa-basso di uscita "
            f"{n(v('sn_out_lp'))} Hz; durata {n(v('sn_len'))} x decay")],
        ["**HATS**", T(
            f"Six band-limited square partials at ratios {v_str(d, 'ha_ratios', 'x')} of "
            f"${n(v('ha_base', 0))} + {n(v('ha_base', 1))}\\,\\mathrm{{tone}}$ Hz; noise layer high-passed at "
            f"{n(v('ha_noise_hp'))} Hz and low-passed at {n(v('ha_noise_lp'))} Hz; tone-tracked high-pass "
            f"${n(v('ha_hp_tone', 0))} + {n(v('ha_hp_tone', 1))}\\,\\mathrm{{tone}}$ Hz; length "
            f"{n(v('ha_len'))} x decay",
            f"Sei parziali quadri limitati in banda con rapporti {v_str(d, 'ha_ratios', 'x')} di "
            f"${n(v('ha_base', 0))} + {n(v('ha_base', 1))}\\,\\mathrm{{tone}}$ Hz; strato di rumore filtrato "
            f"passa-alto a {n(v('ha_noise_hp'))} Hz e passa-basso a {n(v('ha_noise_lp'))} Hz; passa-alto "
            f"inseguito dal tono ${n(v('ha_hp_tone', 0))} + {n(v('ha_hp_tone', 1))}\\,\\mathrm{{tone}}$ Hz; "
            f"durata {n(v('ha_len'))} x decay")],
        ["**TOM**", T(
            f"Two-stage pitch sweep ({n(v('tom_fast_s') * 1000)} ms and {n(v('tom_slow_s') * 1000)} ms); click "
            f"high-passed at {n(v('tom_click_hz'))} Hz; body low-passed at {n(v('tom_lp_hz'))} Hz; length "
            f"{n(v('tom_len'))} x decay",
            f"Glide di intonazione a due stadi ({n(v('tom_fast_s') * 1000)} ms e {n(v('tom_slow_s') * 1000)} ms); "
            f"click filtrato passa-alto a {n(v('tom_click_hz'))} Hz; corpo passa-basso a {n(v('tom_lp_hz'))} Hz; "
            f"durata {n(v('tom_len'))} x decay")],
        ["**PERC 1**", T(
            f"Two inharmonic sines with ratio $1 + {n(v('p1_ratio'))}\\,\\mathrm{{detune}}$; sweep depth "
            f"{n(v('p1_sweep_depth'))} with a {n(v('p1_sweep_s') * 1000)} ms time constant; band-pass "
            f"{n(v('p1_bp_hp'))} Hz to {n(v('p1_bp_lp') / 1000)} kHz; drive gain "
            f"$1 + {n(v('p1_drive'))}\\,\\mathrm{{drive}}$; output low-pass {n(v('p1_out_lp') / 1000)} kHz; length "
            f"{n(v('p1_len'))} x decay. Feeds the `SpiralFx` send",
            f"Due sinusoidi inarmoniche con rapporto $1 + {n(v('p1_ratio'))}\\,\\mathrm{{detune}}$; profondità del "
            f"glide {n(v('p1_sweep_depth'))} con costante di {n(v('p1_sweep_s') * 1000)} ms; passa-banda "
            f"{n(v('p1_bp_hp'))} Hz - {n(v('p1_bp_lp') / 1000)} kHz; guadagno di drive "
            f"$1 + {n(v('p1_drive'))}\\,\\mathrm{{drive}}$; passa-basso di uscita {n(v('p1_out_lp') / 1000)} kHz; "
            f"durata {n(v('p1_len'))} x decay. Alimenta il send di `SpiralFx`")],
        ["**PERC 2**", T(
            f"Tone and noise: two-stage pitch sweep ({n(v('p2_fast_s') * 1000)} ms and "
            f"{n(v('p2_slow_s') * 1000)} ms), pitch factor $1 + {n(v('p2_pitch'))}\\,\\mathrm{{pitch}}\\cdot "
            f"\\mathrm{{sweep}}$, second partial at {n(v('p2_pair'))}x; noise band {n(v('p2_noise_hp'))} Hz to "
            f"{n(v('p2_noise_lp') / 1000)} kHz; body low-pass {n(v('p2_body_lp') / 1000)} kHz; output low-pass "
            f"{n(v('p2_out_lp') / 1000)} kHz; length {n(v('p2_len'))} x decay. Feeds the `SpiralFx` send",
            f"Tono e rumore: glide a due stadi ({n(v('p2_fast_s') * 1000)} ms e {n(v('p2_slow_s') * 1000)} ms), "
            f"fattore di intonazione $1 + {n(v('p2_pitch'))}\\,\\mathrm{{pitch}}\\cdot\\mathrm{{sweep}}$, secondo "
            f"parziale a {n(v('p2_pair'))}x; banda del rumore {n(v('p2_noise_hp'))} Hz - "
            f"{n(v('p2_noise_lp') / 1000)} kHz; passa-basso del corpo {n(v('p2_body_lp') / 1000)} kHz; "
            f"passa-basso di uscita {n(v('p2_out_lp') / 1000)} kHz; durata {n(v('p2_len'))} x decay. "
            "Alimenta il send di `SpiralFx`")],
    ]
    doc.table([T("Voice", "Voce"), T("Constants in the source", "Costanti nel sorgente")], rows, [1, 8])
    doc.p(T("The length is the time after which the voice stops rendering; `decay` is in seconds.",
            "La durata è il tempo dopo il quale la voce smette di essere renderizzata; `decay` è in secondi."))

    doc.h2("The two 303 voices", "Le due voci 303")
    doc.p(T(
        "`BASS` and `ACID` use the same `BassVoice` class with different settings: `BASS` mixes in a sub oscillator "
        f"(level {n(v('bass1_sub'))}) and has no output high-pass; `ACID` leans to the shaped square wave "
        f"(wave mix {n(v('bass2_wave'))}) and has a 2-pole {n(v('bass2_hp'))} Hz output high-pass so it never "
        "competes with the `BASS` sub. Each hit carries the slide, accent and octave flags of the step "
        "(section 4.3).",
        "`BASS` e `ACID` usano la stessa classe `BassVoice` con impostazioni diverse: `BASS` aggiunge un oscillatore "
        f"sub (livello {n(v('bass1_sub'))}) e non ha passa-alto in uscita; `ACID` privilegia l'onda quadra "
        f"modellata (mix d'onda {n(v('bass2_wave'))}) e ha un passa-alto di uscita a 2 poli a "
        f"{n(v('bass2_hp'))} Hz, così non compete con il sub di `BASS`. Ogni colpo porta i flag slide, accent e "
        "ottava dello step (sezione 4.3)."))
    doc.fig("acid-voice", "303 voice block diagram.", "Schema a blocchi della voce 303.")
    doc.formula(
        r"f_c = \mathrm{clamp}\!\Big(\mathrm{clamp}(f_{knob},\,24,\,18000)\cdot 2^{\,@eo@\,m\,e + @ao@\,r\,e},\ 18,\ 16500\Big)",
        "src/voices/BassVoice.h, BassVoice::tick (envOct, accentOct, baseCutoff, modCutoff)",
        "303 filter cutoff", "Frequenza di taglio del filtro 303",
        eo=v("b_env_oct"), ao=v("b_acc_oct"))
    doc.p(T(
        "$m$ is `bassN_envmod`, $e$ the filter envelope (1 at the hit, decaying) and $r$ the accent resonance "
        "envelope scaled by the accent depth, so the envelope opens the filter by up to "
        f"{n(v('b_env_oct'))} octaves and an accent adds up to {n(v('b_acc_oct'))} more. The cutoff knob itself is "
        f"logarithmic: $f_{{knob}} = 20 \\cdot 1000^{{x}}$ Hz for the normalised knob position $x$ (20 Hz to "
        "20 kHz).",
        "$m$ è `bassN_envmod`, $e$ l'inviluppo del filtro (1 al colpo, poi in decadimento) ed $r$ l'inviluppo di "
        "risonanza dell'accent scalato dalla profondità dell'accent: l'inviluppo apre il filtro fino a "
        f"{n(v('b_env_oct'))} ottave e un accent ne aggiunge fino a {n(v('b_acc_oct'))}. La manopola cutoff è "
        f"logaritmica: $f_{{knob}} = 20 \\cdot 1000^{{x}}$ Hz per la posizione normalizzata $x$ (da 20 Hz a "
        "20 kHz)."))
    doc.formula(
        r"R = 1 - (1 - \mathrm{reso})^{@pw@} \qquad k = @k1@\,R + @k2@\,r \qquad "
        r"\tau_{amp} = \max(@amin@\ \mathrm{s},\ @amul@\,D) \qquad \tau_{r} = @as0@\,(1 + @as1@\,\mathrm{reso})\ \mathrm{s}",
        "src/voices/BassVoice.h, BassVoice::tick (cachedBaseReso), computeLadderCoeffs (k), updateEnvelopeCoeffs, accentSweepTau",
        "303 resonance, feedback gain and envelopes", "Risonanza, guadagno di feedback e inviluppi 303",
        pw=v("b_reso_pow"), k1=v("b_k", 0), k2=v("b_k", 1), amin=v("b_amp_tau", 0), amul=v("b_amp_tau", 1),
        as0=v("b_accsweep", 0), as1=v("b_accsweep", 1))
    doc.p(T(
        "The ladder feedback gain $k$ reaches self-oscillation at high resonance. The accent sweep $r$ decays with "
        "$\\tau_r$, so a resonant accent rings longer and a dry one snaps; stacked legato accents add up. Only a "
        "slid note glides: a plain note starts at its own pitch and restarts the filter envelope, while a slid note "
        "keeps the running filter envelope and glides up with a "
        f"{n(v('b_glide_up') * 1000)} ms and down with a {n(v('b_glide_down') * 1000)} ms time constant. The "
        "oscillator and ladder run oversampled: 4x below 80 kHz sample rate, 2x below 160 kHz, 1x above, with a "
        f"{n(v('b_fir_taps'))}-tap FIR decimator. An accent raises the step velocity by {n(v('accent_vel'))} "
        "(section 4.4).",
        "Il guadagno di feedback $k$ del ladder arriva all'auto-oscillazione con risonanza alta. Lo sweep "
        "dell'accent $r$ decade con $\\tau_r$: con risonanza alta l'accent suona più a lungo, senza risonanza è più "
        "secco; gli accent legati in fila si sommano. Solo una nota con slide glissa: una nota normale parte già "
        "alla sua intonazione e riparte con l'inviluppo del filtro, mentre una nota con slide mantiene "
        "l'inviluppo del filtro in corso e sale con costante di "
        f"{n(v('b_glide_up') * 1000)} ms e scende con {n(v('b_glide_down') * 1000)} ms. "
        "Oscillatore e ladder girano sovracampionati: 4x sotto 80 kHz di sample rate, 2x sotto 160 kHz, 1x sopra, "
        f"con un decimatore FIR a {n(v('b_fir_taps'))} tap. Un accent alza la velocity dello step di "
        f"{n(v('accent_vel'))} (sezione 4.4)."))

    doc.h2("Sidechain and effect ducking", "Sidechain e ducking degli effetti")
    f0 = v("duck_shelf_hz")
    shelf = {f: duck_shelf_db(f, f0, 0.5) for f in (60, 120, 200, 300)}
    doc.p(T(
        "Two envelopes follow every kick hit. The bass sidechain ducks `BASS` and `ACID` by the amount set in "
        "`sc_bass1` and `sc_bass2`; the effect ducking lowers the wet signal of the delay, the reverb and the "
        f"samplers. On `BASS` the duck acts on the low end only, where the kick sits: a low shelf at {n(f0)} Hz "
        "whose gain follows the envelope, so the upper harmonics of the bass keep their level. With `sc_bass1` "
        f"at 0.5 the shelf takes {n(round(shelf[60], 1))} dB at 60 Hz, {n(round(shelf[120], 1))} dB at 120 Hz, "
        f"{n(round(shelf[200], 1))} dB at 200 Hz and {n(round(shelf[300], 1))} dB at 300 Hz; at rest it passes the "
        f"bass untouched. `ACID` is ducked over its whole band: its {n(v('bass2_hp'))} Hz high-pass leaves almost "
        "nothing below 120 Hz.",
        "Due inviluppi seguono ogni colpo di kick. Il sidechain dei bassi abbassa `BASS` e `ACID` della quantità "
        "impostata in `sc_bass1` e `sc_bass2`; il ducking degli effetti abbassa il segnale wet di delay, "
        f"riverbero e sampler. Su `BASS` il duck agisce solo sul basso, dove sta il kick: un low shelf a {n(f0)} Hz "
        "il cui guadagno segue l'inviluppo, così le armoniche alte del basso mantengono il loro livello. Con "
        f"`sc_bass1` a 0.5 lo shelf toglie {n(round(shelf[60], 1))} dB a 60 Hz, {n(round(shelf[120], 1))} dB a "
        f"120 Hz, {n(round(shelf[200], 1))} dB a 200 Hz e {n(round(shelf[300], 1))} dB a 300 Hz; a riposo lascia "
        f"passare il basso intatto. `ACID` è abbassato su tutta la banda: il suo passa-alto a {n(v('bass2_hp'))} Hz "
        "lascia quasi nulla sotto 120 Hz."))
    doc.formula(
        r"\begin{aligned} g_{bass} = 1 - e(t)\ (\texttt{BASS}:\ \text{low-shelf gain at}\ @f0@\ \mathrm{Hz},\ S = 1),\quad e \to \min(A,\,@cap@)\ \text{in}\ @att@\ \mathrm{ms},\quad "
        r"\tau_{rel} = \max(10\ \mathrm{ms},\,\mathrm{sc\_release}) \\ "
        r"g_{fx} = 1 - e_{fx}(t),\quad e_{fx} \to @fd@\,v\ \text{sharing}\ \tau_{rel}\ (\mathrm{sc\_release}/\mathrm{sc\_sync}) \end{aligned}",
        "src/core/VoiceBank.h (sidechain ducker), src/core/DuckShelf.h, src/core/VoiceBank.cpp (fxDuck.trigger, fxDuck.prepare)",
        "Kick sidechain and effect ducking", "Sidechain del kick e ducking degli effetti",
        cap=v("sc_cap"), att=v("sc_attack_s") * 1000, fd=v("fxduck_amt"), f0=v("duck_shelf_hz"))
    doc.p(T(
        f"$A$ is `sc_bass1` or `sc_bass2` and $v$ the kick velocity. At full velocity the effect wet signal drops by "
        f"{n(round(-20 * math.log10(1 - v('fxduck_amt')), 1))} dB at the peak of the duck. The `SC` menu in the "
        "Master section exposes Sidechain Pro controls: peak hold (0 to 80 ms), four release curves (`EXP`, `LIN`, "
        "`S-CURVE`, `CONVEX`), tempo-synced release (`FREE`, `1/16`, `1/8`, `1/8d`, `1/4`, `1/2`), ghost kick "
        "(duck even when `KICK` is muted), selectable low-band shelf frequency (`sc_shelf_hz`, 80 to 320 Hz) and "
        "independent ducking depths for master FX (`sc_fx_depth`), samplers (`sc_sampler_depth`) and tom/percussion "
        "buses (`sc_tom_depth`).",
        f"$A$ è `sc_bass1` o `sc_bass2` e $v$ la velocity del kick. A velocity massima il segnale wet degli effetti "
        f"scende di {n(round(-20 * math.log10(1 - v('fxduck_amt')), 1))} dB al picco del duck. Il menu `SC` nella "
        "sezione Master espone i controlli Sidechain Pro: peak hold (da 0 a 80 ms), quattro curve di rilascio "
        "(`EXP`, `LIN`, `S-CURVE`, `CONVEX`), rilascio sincronizzato al BPM (`FREE`, `1/16`, `1/8`, `1/8d`, `1/4`, "
        "`1/2`), ghost kick (duck anche con `KICK` in mute), frequenza del low-band shelf selezionabile "
        "(`sc_shelf_hz`, da 80 a 320 Hz) e profondità indipendenti per effetti master (`sc_fx_depth`), sampler "
        "(`sc_sampler_depth`) e bus tom/percussioni (`sc_tom_depth`)."))


def v_str(d: dict, name: str, suffix: str = "") -> str:
    """Comma list of the numbers of a captured constant (kept as the source writes them)."""
    raw = d["k"][name]
    if isinstance(raw, str):
        parts = [x.strip() for x in raw.split(",") if x.strip()]
    else:
        parts = [n(x) for x in raw]
    return ", ".join(p + suffix for p in parts)


def ch_seq(doc: Doc) -> None:
    d, T, v = doc.d, doc.T, doc.v
    doc.h1("seq", "Sequencer", "Sequencer")
    doc.h2("Pattern model and clock", "Modello dei pattern e clock")
    doc.p(T(
        "Every channel owns a pattern of 1 to 64 steps. The transport counts sixteenth-note steps from the host "
        "position (or the internal clock); channel $c$ plays step $G \\bmod L_c$ of its pattern, where $G$ is the "
        "global step and $L_c$ its length. Different lengths therefore drift against each other and realign after "
        "the least common multiple of the lengths.",
        "Ogni canale possiede un pattern da 1 a 64 step. Il trasporto conta step di sedicesimi dalla posizione "
        "dell'host (o dal clock interno); il canale $c$ suona lo step $G \\bmod L_c$ del suo pattern, dove $G$ è lo "
        "step globale ed $L_c$ la sua lunghezza. Lunghezze diverse quindi scorrono l'una contro l'altra e si "
        "riallineano dopo il minimo comune multiplo delle lunghezze."))
    doc.fig("sequencer", "Sequencer and pattern structure.", "Struttura di sequencer e pattern.")
    doc.h2("Lengths and polyrhythms", "Lunghezze e poliritmi")
    doc.bullets([
        T("Click `LEN` for `1B`, `2B`, `3B`, `4B`, or use the mouse wheel, `Shift+Click` or `Alt+Click` for odd "
          "lengths such as `11S`, `13S` or `15S`.",
          "Clicca `LEN` per `1B`, `2B`, `3B`, `4B`, oppure usa rotella, `Shift+Clic` o `Alt+Clic` per lunghezze "
          "dispari come `11S`, `13S` o `15S`."),
        T("The header `PAT LEN` sets the global bar length (`1B` to `4B`) and shows the step readout.",
          "`PAT LEN` nell'intestazione imposta la lunghezza globale in battute (da `1B` a `4B`) e mostra il numero "
          "di step."),
    ])
    doc.fig("polyrhythm", "A 16-step and a 12-step pattern realign after 48 steps.",
            "Un pattern da 16 step e uno da 12 step si riallineano dopo 48 step.")
    doc.h2("Step editing and lanes", "Modifica degli step e corsie")
    doc.bullets([
        T("**Swipe-to-paint:** left-click toggles a step and dragging across the velocity lane draws velocity "
          "(1 to 127); `Right-click` or `Alt+Click` on a `SEQ` velocity column toggles its per-step `1S FX` "
          "Step-Lock.",
          "**Swipe-to-paint:** il clic sinistro attiva o disattiva uno step e il trascinamento nella corsia velocity "
          "disegna la velocity (da 1 a 127); `Clic destro` o `Alt+Clic` su una colonna velocity in `SEQ` attiva o "
          "disattiva il `1S FX` Step-Lock dello step."),
        T("**Per-step lanes** (in `SEQ` and `SEQ PRO`): velocity (1 to 127), probability (0 to 100 %), micro-timing "
          "(-50 to +50 % of a sixteenth step) and, on the 303 channels, `SLD` (slide), `ACC` (accent), `OCT+`, "
          "`OCT-` and a semitone offset (-24 to +24).",
          "**Corsie per step** (in `SEQ` e `SEQ PRO`): velocity (da 1 a 127), probabilità (da 0 a 100 %), "
          "micro-timing (da -50 a +50 % di uno step di sedicesimo) e, sui canali 303, `SLD` (slide), `ACC` "
          "(accent), `OCT+`, `OCT-` e un offset in semitoni (da -24 a +24)."),
        T("**Quick-jam slots** (`1 | 2 | 3 | 4`): per-channel pattern presets stored with the project and in `.osb` "
          "files. Click loads a slot, `Shift+Click` saves the current pattern into it, `Alt+Click` generates a "
          "variation.",
          "**Slot quick-jam** (`1 | 2 | 3 | 4`): preset di pattern per canale salvati col progetto e nei file "
          "`.osb`. Il clic carica uno slot, `Shift+Clic` vi salva il pattern corrente, `Alt+Clic` genera una "
          "variazione."),
    ])
    doc.h2("Swing, micro-timing, probability and velocity", "Swing, micro-timing, probabilità e velocity")
    doc.p(T(
        "Steps are paired. The even step of a pair always falls on the grid; the odd step is moved by `swing`. "
        "Micro-timing then shifts each step by a fraction of a sixteenth.",
        "Gli step sono a coppie. Lo step pari di una coppia cade sempre sulla griglia; quello dispari è spostato "
        "da `swing`. Il micro-timing sposta poi ogni step di una frazione di sedicesimo."))
    doc.formula(
        r"t_{even} = 0.5\,j \qquad t_{odd} = 0.5\,j + (@sb@ + @sm@\,s)\cdot 0.5 \qquad "
        r"t' = t + \frac{\mu}{100}\cdot 0.25\ \ \text{(beats)}",
        "src/core/TransportSync.h, TransportSync::process (swingFactor, ppqPerPair, nominalPpq, scheduledPpq)",
        "Swing and micro-timing", "Swing e micro-timing",
        sb=v("swing_base", 0), sm=v("swing_base", 1))
    swing1 = (v("swing_base", 0) + v("swing_base", 1)) * 0.5
    doc.p(T(
        f"$j$ is the pair index, $s$ the `swing` parameter (0 to 1) and $\\mu$ the step micro-timing in percent "
        f"(-50 to +50, that is up to 0.125 beat either way). At $s = 0$ the odd step sits at 0.25 beat after the "
        f"even one; at $s = 1$ it sits at {n(swing1)} beat.",
        f"$j$ è l'indice della coppia, $s$ il parametro `swing` (da 0 a 1) e $\\mu$ il micro-timing dello step in "
        f"percentuale (da -50 a +50, cioè fino a 0.125 beat in ciascun verso). Con $s = 0$ lo step dispari cade "
        f"0.25 beat dopo il pari; con $s = 1$ cade a {n(swing1)} beat."))
    doc.formula(
        r"\begin{aligned} \text{fire if } (r \bmod 100) < p\ \ (p < 100) \qquad "
        r"v' = \mathrm{clamp}\!\big(v\,(1 + \tfrac{\delta}{100}),\ 0.05,\ 1\big),\ \ "
        r"\delta \in \{-15,\dots,15\} \\ "
        r"n_{303} = @root@ + o \pm 12 \qquad v'_{acc} = \min(1,\ v + @acc@) \end{aligned}",
        "src/core/TransportSync.h, TransportSync::process (probability gate, humanise, bass note and accent)",
        "Probability, humanise and 303 note", "Probabilità, humanize e nota 303",
        root=v("bass_root"), acc=v("accent_vel"))
    doc.p(T(
        "$p$ is the step probability in percent, $r$ the audio-thread random number, $\\delta$ the humanise offset "
        "(only on channels with humanise on), $o$ the step semitone offset and $n_{303}$ the MIDI note number "
        f"sent to the 303 voice; root note {n(v('bass_root'))} is C3 in the convention where 60 is C4.",
        "$p$ è la probabilità dello step in percentuale, $r$ il numero casuale del thread audio, $\\delta$ "
        "l'offset di humanize (solo sui canali con humanize attivo), $o$ l'offset in semitoni dello step e "
        f"$n_{{303}}$ il numero di nota MIDI inviato alla voce 303; la nota radice {n(v('bass_root'))} è C3 con la "
        "convenzione in cui 60 è C4."))
    doc.h2("Euclidean generator and acid scale lock", "Generatore euclideo e blocco scala acid")
    doc.p(T(
        "`Right-click` on a strip header opens the Euclidean generator. For $H$ hits over $N$ steps, hit $i$ "
        "lands on step",
        "Il `clic destro` sull'intestazione del canale apre il generatore euclideo. Per $H$ colpi su $N$ step, il "
        "colpo $i$ cade sullo step"))
    doc.formula(r"\mathrm{pos}_i = \left\lfloor \frac{i\,N + \lfloor H/2 \rfloor}{H} \right\rfloor,\quad i = 0,\dots,H-1",
                "src/core/Euclidean.h (position of hit i)", "Euclidean hit positions", "Posizioni dei colpi euclidei")
    doc.p(T(
        "The scale lock constrains the `RND` and `ACID` randomizers. The generator picks one of eight table entries "
        "at random, so repeated values are proportionally more likely; offsets are semitones from the root.",
        "Il blocco scala vincola i randomizer `RND` e `ACID`. Il generatore sceglie a caso una delle otto voci "
        "della tabella, quindi i valori ripetuti sono proporzionalmente più probabili; gli offset sono semitoni "
        "dalla nota radice."))
    doc.table([T("Scale", "Scala"), T("Table entries (semitones)", "Voci della tabella (semitoni)"),
               T("Distinct offsets", "Offset distinti")],
              [[f"`{nm}`", ", ".join(map(str, notes)), ", ".join(map(str, sorted(set(notes))))]
               for nm, notes in d["scales"]], [1, 3, 3])
    doc.h2("Quantise, scenes, REVERT, FILL and AUTO", "Quantizzazione, scene, REVERT, FILL e AUTO")
    doc.bullets([
        T("**Quantise (`QNT`):** `1B` (bar), `1/2B`, `1/4` (beat) or `OFF` (immediate). It applies to mute toggles, "
          "scene switches and `REVERT`.",
          "**Quantizzazione (`QNT`):** `1B` (battuta), `1/2B`, `1/4` (movimento) oppure `OFF` (immediata). Vale per "
          "i toggle di mute, i cambi di scena e `REVERT`."),
        T("**Scenes `A` to `D`:** `Shift+Click` stores all eight sequencer tracks and all knob positions. A click "
          "queues a quantised switch.",
          "**Scene da `A` a `D`:** `Shift+Clic` memorizza tutte le otto tracce del sequencer e tutte le posizioni "
          "delle manopole. Un clic mette in coda un cambio quantizzato."),
        T("**`REVERT` (`V`, or `Alt` + scene):** restores the active scene's patterns and knobs at the next "
          "boundary.",
          "**`REVERT` (`V`, oppure `Alt` + scena):** ripristina pattern e manopole della scena attiva al prossimo "
          "limite."),
        T("**`FILL` (`F`, or MIDI channel 16 note 56):** plays a one-bar fill on the next bar, then restores the "
          "original pattern.",
          "**`FILL` (`F`, oppure nota 56 sul canale MIDI 16):** suona un fill di una battuta alla battuta "
          "successiva, poi ripristina il pattern originale."),
        T("**Mute groups (`Shift+1` to `Shift+4`):** quantised presets of the eight mutes.",
          "**Gruppi di mute (da `Shift+1` a `Shift+4`):** preset quantizzati degli otto mute."),
    ])
    doc.table([T("Key", "Tasto"), T("Group", "Gruppo"), T("Muted channels", "Canali in mute")],
              [[f"`Shift+{i + 1}`", f"`{nm}`", mute_text(mask, doc)] for i, (nm, mask) in enumerate(d["mute_groups"])],
              [1, 2, 4])
    doc.p(T(
        "`AUTO` evolves the patterns bar by bar; `auto_mutation` sets how much changes and `auto_drift` how far the "
        "result wanders. `MUT` and `DRF` appear in the top bar while `AUTO` is active.",
        "`AUTO` fa evolvere i pattern battuta dopo battuta; `auto_mutation` imposta quanto cambia e `auto_drift` "
        "quanto il risultato si allontana. `MUT` e `DRF` compaiono nella barra superiore mentre `AUTO` è attivo."))
    doc.h2("Beat-synced LFO bank", "Banco di LFO sincronizzati al tempo")
    lfo = d["lfo"]
    doc.p(T(
        "Each channel has one LFO, locked to the musical position (PPQ), that modulates one of two targets. The "
        "waveform is bipolar and the depth is capped so that the modulation never leaves the useful range.",
        "Ogni canale ha un LFO agganciato alla posizione musicale (PPQ) che modula uno di due target. La forma "
        "d'onda è bipolare e la profondità è limitata, così la modulazione non esce mai dall'intervallo utile."))
    doc.formula(
        r"\varphi = \frac{(\mathrm{ppq} \bmod P)}{P} \qquad \Delta = w(\varphi)\cdot d,\ \ w \in [-0.5,\,0.5] \qquad "
        r"x' = \mathrm{clamp}(x + \Delta,\ 0,\ 1)",
        "src/core/BeatLfo.h (update, evalWave), src/core/VoiceBank.cpp (modulated parameter value)",
        "LFO modulation", "Modulazione LFO")
    doc.p(T(
        f"$P$ is the period in beats, $d$ the depth (0 to {n(v('lfo_depth_max'))}, default "
        f"{n(v('lfo_depth_def'))}) and $x$ the normalised value of the target parameter, so the peak-to-peak "
        f"swing equals $d$ of the parameter range, at most {n(v('lfo_depth_max') * 100)} %.",
        f"$P$ è il periodo in beat, $d$ la profondità (da 0 a {n(v('lfo_depth_max'))}, predefinita "
        f"{n(v('lfo_depth_def'))}) e $x$ il valore normalizzato del parametro target: l'escursione picco-picco è "
        f"quindi $d$ dell'intervallo del parametro, al massimo {n(v('lfo_depth_max') * 100)} %."))
    doc.table([T("Rate", "Rate")] + [f"`{r}`" for r in lfo["rates"]],
              [[T("Period (beats)", "Periodo (beat)")] + [n(b) for b in lfo["beats"]]])
    doc.p(T("Waveforms: " + ", ".join(f"`{w}`" for w in lfo["waves"]) + " (`UP` rises and `DN` falls, both as "
            "sawtooth ramps).",
            "Forme d'onda: " + ", ".join(f"`{w}`" for w in lfo["waves"]) + " (`UP` sale e `DN` scende, entrambe "
            "come rampe a dente di sega)."))
    doc.table([T("Ch", "Can."), T("Channel", "Canale"), T("Primary target", "Target primario"),
               T("Secondary target", "Target secondario")],
              [[str(i + 1), f"**{nm}**", f"`{a}`", f"`{b}`"]
               for i, (nm, (a, b)) in enumerate(zip(d["titles"], lfo["targets"]))], [1, 2, 3, 3])


def mute_text(mask: int, doc: Doc) -> str:
    if mask == 0:
        return doc.T("none", "nessuno")
    chans = [str(i + 1) for i in range(8) if mask & (1 << i)]
    return ", ".join(chans)


def ch_samplers(doc: Doc) -> None:
    d, T, v = doc.d, doc.T, doc.v
    s = d["sampler"]
    doc.h1("samplers", "Samplers A and B", "Sampler A e B")
    doc.h2("Pads, banks and loop modes", "Pad, banchi e modalità di loop")
    doc.p(T(
        "`SAMPLER A` and `SAMPLER B` (`ChaosSampleBus`) are two independent decks of four pads (`P1` to `P4`) "
        "that play on a 4x16 step grid synced to the master clock, giving eight sample lanes. Select the deck with "
        "`[A | B]` in `SMPL` and `SAMPLER PRO`. Swipe-to-paint toggles steps; the right-click pad menu offers "
        "Load WAV/AIFF, Trim/Slice, Reverse, Loop Mode and Clear. Patterns persist in the DAW state and in `.osb` "
        "presets.",
        "`SAMPLER A` e `SAMPLER B` (`ChaosSampleBus`) sono due deck indipendenti da quattro pad (da `P1` a `P4`) "
        "che suonano su una griglia 4x16 sincronizzata al clock master, per otto corsie di campioni. Seleziona il "
        "deck con `[A | B]` in `SMPL` e `SAMPLER PRO`. Lo swipe-to-paint attiva gli step; il menu del clic destro "
        "sul pad offre Load WAV/AIFF, Trim/Slice, Reverse, Loop Mode e Clear. I pattern sono salvati nello stato "
        "del DAW e nei preset `.osb`."))
    doc.table([T("Index", "Indice"), T("Bank", "Banco")], [[str(i), f"`{b}`"] for i, b in enumerate(s["banks"])], [1, 4])
    doc.table([T("Loop mode", "Modalità loop"), T("Loop length (steps)", "Lunghezza del loop (step)")],
              [[f"`{nm}`", T("whole sample", "campione intero") if st == 0 else str(st)]
               for nm, st in zip(s["loops"], s["loop_steps"])], [2, 3])
    doc.p(T(
        f"Custom samples: load any WAV/AIFF of up to {n(v('smp_max_s'))} s from the pad menu or by dropping it on "
        "the plugin window. The file is decoded off the audio thread and swapped in without locks; the paths are "
        "stored in the DAW state and in `.osb` presets.",
        f"Campioni personali: carica qualsiasi WAV/AIFF fino a {n(v('smp_max_s'))} s dal menu del pad o "
        "trascinandolo sulla finestra del plugin. Il file è decodificato fuori dal thread audio e sostituito senza "
        "lock; i percorsi sono salvati nello stato del DAW e nei preset `.osb`."))
    doc.h2("Processing and pitch", "Elaborazione e intonazione")
    doc.bullets([
        T(f"Playback uses 4-point Hermite interpolation for pitch-down/unity and adaptive windowed-sinc "
          f"band-limited resampling when pitching up above 1.02x (preventing alias foldover), with a "
          f"{n(v('smp_fade_s') * 1000)} ms click-free fade-in.",
          f"La riproduzione usa interpolazione Hermite a 4 punti sotto o a velocità unitaria e ricampionamento "
          f"sinc finestrato adattivo a banda limitata nel pitch-up oltre 1.02x (impedendo l'aliasing), con fade-in "
          f"anti-click di {n(v('smp_fade_s') * 1000)} ms."),
        T(f"Per-pad stereo pan, end-trim (`Shift+Click` on waveform), mute and choke groups (`OFF`, `Group A`, "
          f"`Group B`), deck `M` / `S` / `STP` / `WAV` / `FX` controls, a `CLN` full-range bypass switch (bypasses "
          f"the {n(v('smp_hp_hz'))} Hz HPF and megaphone BP for clean sub/vocal playback) and a `DCK` kick-ducking "
          "toggle; deck and pad states are captured and recalled with Scenes `A` to `D`.",
          f"Pan stereo per pad, end-trim (`Shift+Clic` sulla forma d'onda), mute e choke group (`OFF`, `Group A`, "
          f"`Group B`), controlli di deck `M` / `S` / `STP` / `WAV` / `FX`, interruttore `CLN` full-range (bypassa "
          f"l'HPF a {n(v('smp_hp_hz'))} Hz e il BP megafono per sub e voci puliti) e toggle `DCK` per il ducking "
          "dal kick; stato del deck e dei pad vengono salvati e richiamati nelle Scene da `A` a `D`."),
        T(f"`GRIT` also drives a sample-rate reducer and a `tanh` saturator, then a {n(v('smp_lp_hz') / 1000)} kHz "
          "low-pass.",
          f"`GRIT` comanda anche un riduttore di sample rate e un saturatore `tanh`, poi un passa-basso a "
          f"{n(v('smp_lp_hz') / 1000)} kHz."),
        T("A Euclidean `GATE`, a 1/16 `STUT` and the kick ducking (section 3.4) shape the output.",
          "Un `GATE` euclideo, uno `STUT` a 1/16 e il ducking del kick (sezione 3.4) modellano l'uscita."),
    ])
    doc.formula(
        r"\text{rate} = \min\!\big(1,\ @gr@^{\,g}\big) \qquad \text{hold blend} = @gm@\,g \qquad "
        r"y = \tanh\!\big((1 + @gd@\,g)\,x\big)\,/\,(1 + @gc@\,g)",
        "src/core/ChaosSampleBus.h, ChaosSampleBus::process (srStep, sample-and-hold blend, drive)",
        "Sampler GRIT", "GRIT del sampler",
        gr=v("smp_grit_rate"), gm=v("smp_grit_mix"), gd=v("smp_drv"), gc=0.55)
    doc.p(T(
        "$g$ is `chaos_grit` (or `chaos_b_grit`) and the rate is relative to 44.1 kHz. The deck pitch "
        "knob `PTCH` transposes the deck in real time when `AUTO` is off:",
        "$g$ è `chaos_grit` (o `chaos_b_grit`) e il rate è relativo a 44.1 kHz. La manopola `PTCH` traspone il "
        "deck in tempo reale quando `AUTO` è disattivato:"))
    doc.formula(
        r"\text{rate}_{pitch} = 2^{\,(@pa@\,(p - @p0@))/12}",
        "src/core/ChaosSampleBus.h, ChaosSampleBus::process (deckPitchMul)",
        "Sampler deck transpose", "Trasposizione del deck",
        pa=v("smp_ptch", 1), p0=v("smp_ptch", 0))
    lo, hi = v("smp_ptch", 1) * (0 - v("smp_ptch", 0)), v("smp_ptch", 1) * (1 - v("smp_ptch", 0))
    doc.p(T(
        f"$p$ is `chaos_pitch` (0 to 1): the range is {n(round(lo, 1))} to +{n(round(hi, 1))} semitones, and "
        f"$p = {n(v('smp_ptch', 0))}$ is no transposition.",
        f"$p$ è `chaos_pitch` (da 0 a 1): l'intervallo va da {n(round(lo, 1))} a +{n(round(hi, 1))} semitoni e "
        f"$p = {n(v('smp_ptch', 0))}$ significa nessuna trasposizione."))


def ch_strip(doc: Doc) -> None:
    d, T, v = doc.d, doc.T, doc.v
    doc.h1("strip", "Channel Strip and Insert Effects", "Canale ed effetti insert")
    doc.h2("Volume, pan, mute and solo", "Volume, pan, mute e solo")
    doc.p(T(
        f"Every strip scales its voice by `vol_N` and places it with an equal-power pan law. Volume and pan are "
        f"smoothed with a {n(v('smooth_s') * 1000)} ms time constant; mute and solo change a gain with a "
        f"{n(v('ramp_s') * 1000)} ms linear ramp, and a muted voice keeps rendering so its envelopes stay in "
        "time.",
        f"Ogni canale scala la propria voce con `vol_N` e la posiziona con una legge di pan a potenza costante. "
        f"Volume e pan sono smussati con costante di {n(v('smooth_s') * 1000)} ms; mute e solo cambiano un "
        f"guadagno con una rampa lineare di {n(v('ramp_s') * 1000)} ms, e una voce in mute continua a essere "
        "renderizzata, così i suoi inviluppi restano a tempo."))
    doc.formula(
        r"g_L = \sin\!\Big((1 - p)\,\frac{\pi}{2}\Big) \qquad g_R = \sin\!\Big(p\,\frac{\pi}{2}\Big) \qquad "
        r"L_{dB} = 20\log_{10} v",
        "src/PluginProcessor.cpp, processBlock (cL, cR); src/core/ParamText.h (Gain text)",
        "Pan law and volume in dB", "Legge di pan e volume in dB")
    doc.p(T(
        f"At the centre ($p = 0.5$) each side is {n(round(20 * math.log10(math.sin(math.pi / 4)), 2))} dB. The "
        f"default volume 0.8 reads {doc.ht.text('Gain', 0.8)} in the host, full scale 1.0 reads "
        f"{doc.ht.text('Gain', 1.0)}; a value of {n(0.0001)} or below reads `-inf dB`.",
        f"Al centro ($p = 0.5$) ogni lato vale {n(round(20 * math.log10(math.sin(math.pi / 4)), 2))} dB. Il volume "
        f"predefinito 0.8 appare come {doc.ht.text('Gain', 0.8)} nell'host, il fondo scala 1.0 come "
        f"{doc.ht.text('Gain', 1.0)}; un valore di {n(0.0001)} o inferiore appare come `-inf dB`."))
    doc.h2("Low-frequency mono fold", "Mono delle basse frequenze")
    doc.p(T(
        f"After pan, each voice is split with a one-pole low-pass at {n(v('xo_hz'))} Hz: the low part is summed to "
        f"mono and the high part keeps its stereo image. `TIGHT` moves the split to {n(v('xo_tight_hz'))} Hz.",
        f"Dopo il pan, ogni voce è divisa con un passa-basso a un polo a {n(v('xo_hz'))} Hz: la parte bassa è "
        f"sommata in mono e quella alta mantiene l'immagine stereo. `TIGHT` sposta la divisione a "
        f"{n(v('xo_tight_hz'))} Hz."))
    doc.formula(r"y_{L,R} = \tfrac{1}{2}\,(\mathrm{lp}_L + \mathrm{lp}_R) + (x_{L,R} - \mathrm{lp}_{L,R})",
                "src/PluginProcessor.cpp, processBlock (per-voice mono crossover)",
                "Low mono fold", "Mono dei bassi")
    doc.h2("Aux outputs", "Uscite aux")
    doc.p(T(
        "In a plugin host all ten aux stereo buses (`Kick` to `Bass2`, plus `SamplerA` and `SamplerB`) can be "
        "enabled. Each bus is latency-compensated against the master limiter and carries its voice or sampler deck "
        "after volume, pan, low-mono fold, insert effects and assignable `1S FX`, before the master chain.",
        "In un host plugin si possono abilitare tutti i dieci bus aux stereo (da `Kick` a `Bass2`, più `SamplerA` "
        "e `SamplerB`). Ogni bus è compensato in latenza rispetto al limiter master e porta la propria voce o deck "
        "sampler dopo volume, pan, mono dei bassi, effetti insert e `1S FX` assegnabile, prima della catena master."))
    doc.h2("Insert effects (8 x 2) and assignable 1S FX (10 slots)", "Effetti insert (8 x 2) e 1S FX assegnabile (10 slot)")
    doc.p(T(
        "Each strip header has two icon toggles, `FX1` and `FX2`, plus a `[1S]` button before `LFO`. Nonlinear "
        "saturation inserts (`KICK` FX1/FX2, `SNARE` FX2, `TOM` FX2, `BASS`/`ACID` FX1/FX2) run pre-fader in mono so "
        "adjusting the channel `VOL` fader never alters their distortion character; stereo/time inserts run "
        "post-fader. All effects ramp over "
        f"{n(v('ramp_s') * 1000)} ms when toggled, and delay and reverb tails ring out naturally after bypass.",
        "L'intestazione di ogni canale ha due toggle a icona, `FX1` e `FX2`, più un pulsante `[1S]` prima di `LFO`. "
        "Gli insert non lineari di saturazione (`KICK` FX1/FX2, `SNARE` FX2, `TOM` FX2, `BASS`/`ACID` FX1/FX2) girano "
        "pre-fader in mono così muovere il fader `VOL` non cambia la distorsione; gli insert stereo/temporali girano "
        f"post-fader. Tutti gli effetti entrano con una rampa di {n(v('ramp_s') * 1000)} ms e le code di delay e "
        "riverbero si spengono naturalmente dopo il bypass."))
    rows = []
    for i, (a, b) in enumerate(d["channel_fx"]):
        rows.append([str(i + 1), f"**{d['titles'][i]}**", a, b])
    doc.table([T("Ch", "Can."), T("Channel", "Canale"), "FX 1", "FX 2"], rows, [1, 2, 5, 5])
    sfx = d["slot_fx"]
    doc.p(T(
        "In addition, all eight voice strips (`[1S]`) and both sampler bays (`[FX]`) provide an independent "
        "`SlotOneShotFx` engine with 5 ms click-free live hot-swapping. Right-click `[1S]` / `[FX]` to pick one of "
        "the algorithms (" + ", ".join(f"`{t}`" for t in sfx["types"]) + "), wet mix, intensity and trigger mode "
        "(" + ", ".join(f"`{m}`" for m in sfx["modes"]) + "). In `STEP-LOCK` mode, right-click or `Alt+Click` any "
        "step column in `SEQ` to lock the one-shot FX to that step.",
        "Inoltre tutti gli otto canali (`[1S]`) ed entrambi i sampler (`[FX]`) offrono un motore `SlotOneShotFx` "
        "indipendente con cambio algoritmo a caldo anti-click da 5 ms. Fai clic destro su `[1S]` / `[FX]` per "
        "scegliere algoritmo (" + ", ".join(f"`{t}`" for t in sfx["types"]) + "), mix wet, intensità e modalità "
        "(" + ", ".join(f"`{m}`" for m in sfx["modes"]) + "). In modalità `STEP-LOCK`, fai clic destro o `Alt+Clic` "
        "su una colonna step in `SEQ` per agganciare l'effetto one-shot a quello step."))


def ch_master(doc: Doc) -> None:
    d, T, v = doc.d, doc.T, doc.v
    doc.h1("master", "Master Chain", "Catena master")
    doc.p(T(
        "The master chain runs in the order of the signal-flow diagram (section 1.3). Sections 7.1 to 7.9 follow "
        "that order.",
        "La catena master gira nell'ordine del diagramma del flusso del segnale (sezione 1.3). Le sezioni da 7.1 a "
        "7.9 seguono quell'ordine."))

    doc.h2("Master drive", "Drive master")
    doc.p(T(
        "`master_drive` is a console-style saturator ('Mackie 1202 Redline'): a `tanh` with first-order "
        "antiderivative anti-aliasing, run 2x oversampled, with an asymmetric bias, a parallel 'bite' path and a "
        f"{n(v('md_dc_hz'))} Hz DC blocker. Below a knob value of 0.05 the effect fades in smoothly, so engaging "
        "it from zero never jumps.",
        "`master_drive` è un saturatore in stile console ('Mackie 1202 Redline'): una `tanh` con anti-aliasing "
        "ADAA del primo ordine, sovracampionata 2x, con bias asimmetrico, un percorso parallelo 'bite' e un "
        f"blocco DC a {n(v('md_dc_hz'))} Hz. Sotto 0.05 della manopola l'effetto entra in modo graduale, così "
        "inserirlo da zero non provoca salti."))
    doc.formula(
        r"G = 1 + @g@\,a \qquad s = \tanh\!\big(G\,(x + @e@\,a\,x^2 + @b@\,a)\big) - \tanh(@b@\,a\,G) \qquad "
        r"w = (@w0@ + @w1@\,a)\,\min(1,\,@en@\,a)",
        "src/core/MasterDrive.h, saturateMackie (driveGain, pre, shaped, wet, engage)",
        "Master drive", "Drive master",
        g=v("md_gain"), e=v("md_even"), b=v("md_bias"), w0=v("md_wet", 0), w1=v("md_wet", 1), en=v("md_engage"))
    doc.formula(
        r"y = \frac{x\,(1 - @m1@\,w) + @m2@\,w\,s + @m3@\,a\,\tanh\!\big((s - x)(@c0@ + @c1@\,a)\big)}{1 + @cp@\,a}",
        "src/core/MasterDrive.h, saturateMackie (bite, final mix, compensation)",
        "Master drive output mix", "Mix di uscita del drive master",
        m1=v("md_mix", 0), m2=v("md_mix", 1), m3=v("md_mix", 2), c0=v("md_bite", 0), c1=v("md_bite", 1),
        cp=v("md_comp"))
    doc.p(T(
        "$a$ is `master_drive` (0 to 1). The `PRE` / `PST` switch (`master_drive_post`) routes Master Drive before "
        "or after the delay and reverb sends. The gain before the saturator, $G$, is what the host shows: "
        f"{doc.ht.text('Drive', 1.0, 7.5)} at full scale. The kick and `PERC 1` drives use the same display law with "
        "other slopes (figure below).",
        "$a$ è `master_drive` (da 0 a 1). Il selettore `PRE` / `PST` (`master_drive_post`) posiziona il Master Drive "
        "prima o dopo i send di delay e riverbero. Il guadagno prima del saturatore, $G$, è ciò che mostra l'host: "
        f"{doc.ht.text('Drive', 1.0, 7.5)} a fondo scala. I drive di kick e `PERC 1` usano la stessa legge di "
        "visualizzazione con pendenze diverse (figura seguente)."))
    doc.fig("drive-laws", "Pre-shaper gain of the three drive laws.", "Guadagno pre-shaper delle tre leggi di drive.")

    doc.h2("SpiralFx", "SpiralFx")
    doc.p(T(
        "`SpiralFx` is a beat-synced jet flanger plus a gated, decaying dub delay with its own overdrive. Its input "
        "is a send fed only by `PERC 1`, `PERC 2`, `SAMPLER A` and `SAMPLER B`; its return is ducked by the kick. "
        f"Click `SPIRAL` for a {n(v('sp_throw_beats'))}-beat throw, `Shift+Click` to latch. `spiral_drive` sets "
        "the overdrive on the send.",
        "`SpiralFx` è un jet flanger sincronizzato al tempo più un dub delay con gate e decadimento, con "
        "overdrive proprio. Il suo ingresso è un send alimentato solo da `PERC 1`, `PERC 2`, `SAMPLER A` e "
        f"`SAMPLER B`; il suo ritorno subisce il ducking del kick. Clicca `SPIRAL` per un throw di "
        f"{n(v('sp_throw_beats'))} beat, `Shift+Clic` per il latch. `spiral_drive` imposta l'overdrive sul send."))
    doc.formula(
        r"\mathrm{delay} = @db@\ \text{beats} \qquad G_{drv} = 1 + @sg@\,a \qquad \text{feedback} = @f1@\ (\text{latch}),\ @f2@\ (\text{otherwise})",
        "src/core/SpiralFx.h, SpiralFx::process (delay time, driveGain, fbAmt)",
        "SpiralFx parameters", "Parametri di SpiralFx",
        db=v("sp_delay_beats"), sg=v("sp_drive_gain"), f1=v("sp_fb", 0), f2=v("sp_fb", 1))
    doc.p(T(
        f"The dub delay is high-passed at {n(v('sp_hp_hz'))} Hz and low-passed at {n(v('sp_lp_hz'))} Hz; the "
        f"flanger delay moves between {n(v('sp_fl_min', 0) * 1000)} ms and "
        f"{n((v('sp_fl_min', 0) + v('sp_fl_min', 1)) * 1000)} ms.",
        f"Il dub delay è filtrato passa-alto a {n(v('sp_hp_hz'))} Hz e passa-basso a {n(v('sp_lp_hz'))} Hz; il "
        f"ritardo del flanger si muove tra {n(v('sp_fl_min', 0) * 1000)} ms e "
        f"{n((v('sp_fl_min', 0) + v('sp_fl_min', 1)) * 1000)} ms."))

    doc.h2("Master delay", "Delay master")
    doc.p(T(
        "A tape-style delay with 4-point Hermite interpolation. With `delay_sync` at 0 the time is `delay_time` "
        "(seconds); otherwise it is a beat division of the current tempo (before the nudge).",
        "Un delay in stile nastro con interpolazione Hermite a 4 punti. Con `delay_sync` a 0 il tempo è "
        "`delay_time` (secondi); altrimenti è una suddivisione del beat del tempo corrente (prima del nudge)."))
    doc.formula(
        r"t_{delay} = \frac{60}{\max(20,\ \mathrm{BPM})}\cdot m_{sync}",
        "src/PluginProcessor.cpp, processBlock (delayTimeSec, divMul)",
        "Synced delay time", "Tempo del delay sincronizzato")
    doc.table([T("`delay_sync`", "`delay_sync`"), T("Division", "Divisione"), T("Multiplier m (beats)", "Moltiplicatore m (beat)"),
               T("Time at 120 BPM", "Tempo a 120 BPM")],
              [[str(i), f"`{nm}`" if i else T("free (`delay_time`)", "libero (`delay_time`)"), n(m) if i else "-",
                f"{n(round(60 / 120 * m * 1000, 1))} ms" if i else "-"] for i, nm, m in d["delay_sync"]], [1, 2, 2, 2])
    doc.formula(
        r"y_{fb} = \tanh(@a@\,\mathrm{lp}(\mathrm{hp}(x + f\,d)))\cdot @b@ \qquad \mathrm{wet} = \tfrac{1}{2}(d_L + d_R) + @sd@\cdot\tfrac{1}{2}(d_L - d_R)\ \text{(mid + side)}",
        "src/PluginProcessor.cpp, processBlock (delay feedback write, wet return)",
        "Delay feedback saturation and wet return", "Saturazione del feedback e ritorno wet del delay",
        a=v("del_sat", 0), b=v("del_sat", 1), sd=v("del_side"))
    doc.p(T(
        f"The loop is high-passed at {n(v('del_hp_hz'))} Hz (two one-pole sections) and low-passed at "
        f"{n(v('del_lp_hz'))} Hz. The wet return is multiplied by `delay_mix`, the kick ducking and "
        f"{n(v('del_wet_gain'))}. The delay time glides with a {n(v('del_glide_s') * 1000)} ms time constant and "
        f"the maximum time is {n(v('del_max_s'))} s. `TIGHT` scales the feedback by {n(v('del_tight_fb'))}.",
        f"Il loop è filtrato passa-alto a {n(v('del_hp_hz'))} Hz (due sezioni a un polo) e passa-basso a "
        f"{n(v('del_lp_hz'))} Hz. Il ritorno wet è moltiplicato per `delay_mix`, per il ducking del kick e per "
        f"{n(v('del_wet_gain'))}. Il tempo di delay scorre con costante di {n(v('del_glide_s') * 1000)} ms e il "
        f"tempo massimo è {n(v('del_max_s'))} s. `TIGHT` scala il feedback di {n(v('del_tight_fb'))}."))
    doc.p(T(
        f"**Dub throw** (`dub_throw`, or the `AUTO` throw): while it is held the send opens within "
        f"{n(v('del_throw_gate_s') * 1000)} ms, the feedback is raised to at least {n(v('del_throw_fb'))} and the "
        f"mix to at least {n(v('del_throw_mix'))}. After release the send closes but the existing echoes keep "
        "decaying on the beat.",
        f"**Dub throw** (`dub_throw`, o il throw di `AUTO`): finché è tenuto il send si apre in "
        f"{n(v('del_throw_gate_s') * 1000)} ms, il feedback sale ad almeno {n(v('del_throw_fb'))} e il mix ad "
        f"almeno {n(v('del_throw_mix'))}. Dopo il rilascio il send si chiude ma gli echi esistenti continuano a "
        "decadere a tempo."))

    doc.h2("Plate reverb", "Riverbero plate")
    damp = v("rev_damp", 0) * math.pow(v("rev_damp", 1) / v("rev_damp", 2), v("rev_damp_arg"))
    doc.p(T(
        f"A Dattorro-style plate tank with an {n(v('rev_predelay_s') * 1000)} ms pre-delay, a "
        f"{n(v('rev_in_hp_hz'))} Hz input high-pass and a {n(v('rev_bw_hz') / 1000)} kHz input bandwidth. "
        f"The reverb runs as a parallel send (`send = clamp(reverb_mix, 0, 1)`) so the dry signal stays at 100% "
        f"punch; the wet return is high-passed at {n(v('rev_wet_hp_hz'))} Hz, scaled by {n(v('rev_wet_gain'))} and "
        "ducked by the kick.",
        f"Un tank plate in stile Dattorro con pre-delay di {n(v('rev_predelay_s') * 1000)} ms, passa-alto d'ingresso "
        f"a {n(v('rev_in_hp_hz'))} Hz e banda d'ingresso di {n(v('rev_bw_hz') / 1000)} kHz. Il riverbero lavora come "
        f"send parallelo (`send = clamp(reverb_mix, 0, 1)`) così il segnale dry mantiene il 100% di punch; il "
        f"ritorno wet è filtrato passa-alto a {n(v('rev_wet_hp_hz'))} Hz, scalato per {n(v('rev_wet_gain'))} e "
        "sottoposto al ducking del kick."))
    doc.formula(
        r"\mathrm{decay} = @d0@ + @d1@\,z \qquad f_{damp} = @h@\,\big(\tfrac{@l@}{@h@}\big)^{@dm@} \qquad "
        r"y = x_{dry} + @wg@\,e_{fx}\,\mathrm{HP}_{250}\!\big(\mathrm{plate}(m\,x_{dry})\big)",
        "src/core/PlateReverb.h, prepare/setParams; src/PluginProcessor.cpp, processBlock (sendAmt, wetGain)",
        "Reverb decay, damping and parallel send", "Decadimento, smorzamento e send parallelo del riverbero",
        d0=v("rev_decay", 0), d1=v("rev_decay", 1), h=v("rev_damp", 0), l=v("rev_damp", 1), dm=v("rev_damp_arg"),
        wg=v("rev_wet_gain"))
    doc.p(T(
        f"$z$ is `reverb_size`, $m$ is `reverb_mix` and $e_{{fx}}$ the kick ducking gain. The damping argument is "
        f"fixed at {n(v('rev_damp_arg'))}, which gives a damping low-pass near {n(round(damp / 1000, 1))} kHz. "
        f"With `TIGHT` on, the size is scaled by {n(v('rev_tight_scale'))} before it reaches the tank.",
        f"$z$ è `reverb_size`, $m$ è `reverb_mix` ed $e_{{fx}}$ il guadagno del ducking del kick. L'argomento di "
        f"smorzamento è fisso a {n(v('rev_damp_arg'))}, che dà un passa-basso di smorzamento vicino a "
        f"{n(round(damp / 1000, 1))} kHz. Con `TIGHT` attivo la dimensione è scalata di "
        f"{n(v('rev_tight_scale'))} prima di entrare nel tank."))

    doc.h2("Master DC blocker and glue compressor", "Blocco DC master e compressore glue")
    doc.p(T(
        f"An {n(v('master_dc_hz'))} Hz DC blocker precedes the compressor. `comp_amount` ($a$, 0 to 1) is a single "
        "control that moves every compressor setting at once. Both the RMS and peak detectors are fed by the "
        f"sidechain high-passed at {n(v('gc_sc_hz'))} Hz (12 dB/oct Butterworth), mixed "
        f"{n(v('gc_det', 0))} each; the stereo link takes the louder channel. Below 0.001 the compressor is "
        "bypassed.",
        f"Un blocco DC a {n(v('master_dc_hz'))} Hz precede il compressore. `comp_amount` ($a$, da 0 a 1) è un "
        "unico controllo che sposta insieme tutte le impostazioni del compressore. Sia il detector RMS sia "
        f"quello di picco ricevono il sidechain filtrato passa-alto a {n(v('gc_sc_hz'))} Hz (Butterworth 12 dB/oct), "
        f"miscelati al {n(v('gc_det', 0))} ciascuno; il link stereo prende il canale più forte. Sotto 0.001 il "
        "compressore è escluso."))
    doc.formula(
        r"\mathrm{thr} = @t0@ - @t1@\,a\ \mathrm{dB} \quad R = @r0@ + @r1@\,a \quad W = @k0@ + @k1@\,a\ \mathrm{dB} \quad "
        r"\mathrm{makeup} = @mk@\ \mathrm{dB}",
        "src/core/GlueCompressor.h, updateCoeffs (thresholdDb, ratio, kneeDb, makeupDb)",
        "Glue compressor settings", "Impostazioni del compressore glue",
        t0=v("gc_thr", 0), t1=v("gc_thr", 1), r0=v("gc_ratio", 0), r1=v("gc_ratio", 1),
        k0=v("gc_knee", 0), k1=v("gc_knee", 1), mk=v("gc_makeup"))
    doc.formula(
        r"o = E_{dB} - \mathrm{thr} \qquad "
        r"\mathrm{GR} = \begin{cases} o\,(1 - 1/R) & o > W/2 \\ \dfrac{(o + W/2)^2}{2W}\,(1 - 1/R) & |o| \le W/2 \\ 0 & \text{otherwise} \end{cases} \qquad "
        r"g = 10^{\,(\mathrm{makeup} - \mathrm{GR})/20}",
        "src/core/GlueCompressor.h, GlueCompressor::process (soft knee, gain)",
        "Glue compressor gain computer", "Calcolo del guadagno del compressore glue")
    doc.p(T(
        f"Timing also follows $a$: attack ${n(v('gc_attack', 0) * 1000)} - {n(v('gc_attack', 1) * 1000)}\\,a$ ms, "
        f"release ${n(v('gc_release', 0) * 1000)} - {n(v('gc_release', 1) * 1000)}\\,a$ ms, RMS window "
        f"${n(v('gc_rms', 0) * 1000)} - {n(v('gc_rms', 1) * 1000)}\\,a$ ms. $E_{{dB}}$ is the detector level in dB "
        "and $W$ the knee width. At $a = 1$ the threshold is "
        f"{n(v('gc_thr', 0) - v('gc_thr', 1))} dB with ratio {n(v('gc_ratio', 0) + v('gc_ratio', 1))}:1. "
        "The meter next to `GLUE` shows the live applied gain reduction (including the `NY` parallel mix "
        "`master_comp_mix`).",
        f"Anche i tempi seguono $a$: attacco ${n(v('gc_attack', 0) * 1000)} - {n(v('gc_attack', 1) * 1000)}\\,a$ ms, "
        f"rilascio ${n(v('gc_release', 0) * 1000)} - {n(v('gc_release', 1) * 1000)}\\,a$ ms, finestra RMS "
        f"${n(v('gc_rms', 0) * 1000)} - {n(v('gc_rms', 1) * 1000)}\\,a$ ms. $E_{{dB}}$ è il livello del detector in "
        "dB e $W$ l'ampiezza del knee. Con $a = 1$ la soglia è "
        f"{n(v('gc_thr', 0) - v('gc_thr', 1))} dB con rapporto {n(v('gc_ratio', 0) + v('gc_ratio', 1))}:1. "
        "Il meter accanto a `GLUE` mostra la riduzione di guadagno effettivamente applicata (incluso il mix "
        "parallelo `NY` `master_comp_mix`)."))

    doc.h2("Mono-maker and TIGHT", "Mono-maker e TIGHT")
    doc.p(T(
        f"`mono_sub` (`MONO <120`) removes stereo side content below {n(v('lr4_hz'))} Hz: the side signal is "
        "high-passed with a 24 dB/oct Linkwitz-Riley filter (two cascaded Butterworth biquads), while both Mid and "
        f"the dry Side reference pass through a phase-matched 2nd-order all-pass (`AP2` at {n(v('lr4_hz'))} Hz) so "
        "Mid and Side remain phase-coherent across the crossover with zero cancellation notch. "
        f"`tight` blends in a {n(v('tight_hp_hz'))} Hz one-pole low-cut at {n(v('tight_wet') * 100)} % wet and "
        "tightens the per-voice crossover, the delay feedback and the reverb size as noted in their sections.",
        f"`mono_sub` (`MONO <120`) elimina il contenuto stereo laterale sotto {n(v('lr4_hz'))} Hz: il segnale side "
        "è filtrato passa-alto con un filtro Linkwitz-Riley a 24 dB/oct (due biquad Butterworth in cascata), mentre "
        f"sia il Mid sia il riferimento Side dry attraversano un all-pass del 2° ordine allineato in fase (`AP2` a "
        f"{n(v('lr4_hz'))} Hz), mantenendo Mid e Side coerenti in fase al crossover senza notch di cancellazione. "
        f"`tight` miscela un taglio dei bassi a un polo a {n(v('tight_hp_hz'))} Hz con "
        f"{n(v('tight_wet') * 100)} % di wet e stringe il crossover per voce, il feedback del delay e la "
        "dimensione del riverbero come indicato nelle rispettive sezioni."))
    doc.formula(
        r"M' = \mathrm{AP}_2(M),\ S_a = \mathrm{AP}_2(S) \qquad S' = S_a + \sigma\,\big(\mathrm{HP}_{LR4}(S) - S_a\big) \qquad L' = M' + S',\ R' = M' - S'",
        "src/PluginProcessor.cpp, processBlock (M/S mono-maker, midAligned, sideAligned, sideOut)",
        "Mono-maker (phase-aligned AP2/LR4)", "Mono-maker (AP2/LR4 allineato in fase)")
    doc.p(T("$\\sigma$ ramps from 0 to 1 when `mono_sub` is switched on.",
            "$\\sigma$ sale da 0 a 1 quando `mono_sub` viene attivato."))

    doc.h2("Chaosillator X-Y pad", "Pad X-Y Chaosillator")
    xy = d["xy"]
    doc.p(T(
        "The pad has four modes. X and Y mean different things in each mode. The pad works on `MASTER` or on one "
        "exclusive target; it can be touched (momentary) or latched with `HOLD`, with "
        f"{n(v('xy_ramp_s') * 1000)} ms ramps.",
        "Il pad ha quattro modalità. X e Y hanno significati diversi in ciascuna. Il pad lavora su `MASTER` o su "
        "un target esclusivo; si può toccare (momentaneo) o bloccare con `HOLD`, con rampe di "
        f"{n(v('xy_ramp_s') * 1000)} ms."))
    doc.table([T("Mode", "Modalità"), "X", "Y"],
              [[f"`{m}`", f"`{x}`", f"`{y}`"] for m, x, y in zip(xy["modes"], xy["x"], xy["y"])], [1, 1, 1])
    doc.p(T("Exclusive targets: " + ", ".join(f"`{t}`" for t in xy["targets"]) + ".",
            "Target esclusivi: " + ", ".join(f"`{t}`" for t in xy["targets"]) + "."))
    doc.formula(
        r"\text{FILT: } f_{LP} = @l0@\cdot @l1@^{\,\min(1,\,2x)},\ \ f_{HP} = @h0@\cdot @h1@^{\,\mathrm{clamp}(2x - 1)},\ \ \text{damping } k = \max(@q0@,\ @q1@ - @q2@\,y)",
        "src/core/Chaosillator.h, processBlock (FILT mode: lpFc, hpFc, k)",
        "Chaosillator FILT mode", "Chaosillator, modalità FILT",
        l0=v("xy_lp", 0), l1=v("xy_lp", 1), h0=v("xy_hp", 0), h1=v("xy_hp", 1), q0=v("xy_q", 0), q1=v("xy_q", 1),
        q2=v("xy_q", 2))
    doc.formula(
        r"\begin{aligned} \text{DUB: } t = @t0@\cdot @t1@^{\,x}\ \text{beats},\ \ f = @f0@ + @f1@\,y,\ \ \text{return } @wr@ "
        r"\\ \text{CRUSH: } \mathrm{rate} = @c0@^{\,x},\ \ \mathrm{bits} = @b0@ - @b1@\,x \\ "
        r"\text{GATE: open } @go@\ \text{of the cycle},\ G = 1 + @gd@\,y \end{aligned}",
        "src/core/Chaosillator.h, processBlock (DUB, CRUSH, GATE modes)",
        "Chaosillator DUB, CRUSH and GATE modes", "Chaosillator, modalità DUB, CRUSH e GATE",
        t0=v("xy_dub_time", 0), t1=v("xy_dub_time", 1), f0=v("xy_dub_fb", 0), f1=v("xy_dub_fb", 1),
        wr=v("xy_dub_ret"), c0=v("xy_crush_rate"), b0=v("xy_crush_bits", 0), b1=v("xy_crush_bits", 1),
        go=v("xy_gate_open", 0), gd=v("xy_gate_drv"))
    doc.p(T(
        "$x$ and $y$ are the pad position (0 to 1) after smoothing. `FILT` is a low-pass in the left half of the "
        "pad and a high-pass in the right half with a short crossfade around the centre; `DUB` is a feedback delay; "
        "`CRUSH` is a sample-rate and bit-depth reducer followed by a low-pass; `GATE` is a rhythmic gate with "
        "saturation.",
        "$x$ e $y$ sono la posizione sul pad (da 0 a 1) dopo lo smussamento. `FILT` è un passa-basso nella metà "
        "sinistra del pad e un passa-alto in quella destra con un breve crossfade al centro; `DUB` è un delay "
        "con feedback; `CRUSH` è un riduttore di sample rate e di profondità di bit seguito da un passa-basso; "
        "`GATE` è un gate ritmico con saturazione."))

    doc.h2("Isolator, DJ wash and kill sub", "Isolator, DJ wash e kill sub")
    doc.p(T(
        f"The three-band isolator splits the signal at {n(v('iso_lo_hz'))} Hz and {n(v('iso_hi_hz'))} Hz "
        "(Linkwitz-Riley); `iso_kill_low`, `iso_kill_mid` and `iso_kill_high` mute a band with a "
        f"{n(v('iso_ramp_s') * 1000)} ms ramp.",
        f"L'isolator a tre bande divide il segnale a {n(v('iso_lo_hz'))} Hz e {n(v('iso_hi_hz'))} Hz "
        "(Linkwitz-Riley); `iso_kill_low`, `iso_kill_mid` e `iso_kill_high` silenziano una banda con una rampa di "
        f"{n(v('iso_ramp_s') * 1000)} ms."))
    doc.p(T(
        "`dj_filter` is a bipolar filter on the master: negative values sweep a low-pass down, positive values "
        "sweep a high-pass up, and the centre is a bypass. The filter is a 2-pole state-variable filter with a "
        "slight resonance that falls as the sweep opens.",
        "`dj_filter` è un filtro bipolare sul master: i valori negativi spazzolano un passa-basso verso il basso, "
        "quelli positivi un passa-alto verso l'alto, e il centro è un bypass. Il filtro è uno state-variable a 2 "
        "poli con una leggera risonanza che diminuisce man mano che lo sweep si apre."))
    doc.formula(
        r"f_{LP} = @a@\,\Big(\tfrac{@b@}{@a@}\Big)^{|w|}\ \ (w < 0) \qquad f_{HP} = @h@\cdot @hg@^{\,w}\ \ (w > 0) \qquad "
        r"\mathrm{damping} = @k0@ - @k1@\,|w| \qquad \mathrm{mix} = \min(1,\ @mx@\,|w|)",
        "src/PluginProcessor.cpp, processBlock (cachedDjK, cachedDjMix, fc); src/core/ParamText.h (djCutoffHz)",
        "DJ wash cutoff, damping and mix", "Taglio, smorzamento e mix del DJ wash",
        a=v("wash_lp_top", 0), b=v("wash_lp_top", 1), h=v("wash_hp", 0), hg=v("wash_hp", 1), k0=v("wash_k", 0),
        k1=v("wash_k", 1), mx=v("wash_mix"))
    doc.fig("dj-wash", "DJ wash cutoff against control position.", "Taglio del DJ wash in funzione della posizione.")
    doc.p(T(
        f"$w$ is `dj_filter` (-1 to +1). The host shows `BYPASS` for $|w| \\le {n(v('wash_bypass'))}$; the "
        f"high-pass tops out at {n(round(v('wash_hp', 0) * v('wash_hp', 1)))} Hz. The wet signal fades in over "
        f"the first {n(round(100 / v('wash_mix'), 1))} % of travel so leaving the centre never clicks.",
        f"$w$ è `dj_filter` (da -1 a +1). L'host mostra `BYPASS` per $|w| \\le {n(v('wash_bypass'))}$; il "
        f"passa-alto arriva al massimo a {n(round(v('wash_hp', 0) * v('wash_hp', 1)))} Hz. Il segnale wet entra "
        f"nel primo {n(round(100 / v('wash_mix'), 1))} % della corsa, così lasciare il centro non produce click."))
    doc.p(T(
        f"`KILL SUB` (key `K`, momentary) crossfades to a {n(v('lr4_hz'))} Hz 24 dB/oct Linkwitz-Riley (`LR4`, two "
        f"cascaded Butterworth biquads) high-pass with a {n(v('kill_fade_s') * 1000)} ms time constant.",
        f"`KILL SUB` (tasto `K`, momentaneo) fa un crossfade verso un passa-alto Linkwitz-Riley (`LR4`, due biquad "
        f"Butterworth in cascata) a 24 dB/oct a {n(v('lr4_hz'))} Hz, con costante di tempo di "
        f"{n(v('kill_fade_s') * 1000)} ms."))

    doc.h2("Output fader, clipper, limiter, header controls and meters", "Fader di uscita, clipper, limiter, controlli master e meter")
    thr_db = 20 * math.log10(v("lim_thr"))
    doc.p(T(
        "The Master header strip provides five live mastering utilities: `BYP` (`master_fx_bypass`, latency-aligned "
        "A/B bypass of the master FX chain), `LIM` (`master_lim_on`, latency-preserving limiter bypass; right-click "
        "for ceiling and trim), `MONO` (`master_mono_check`, full-band mono compatibility check), `DIM` "
        "(`master_dim`, -18 dB monitor dim) and `PNC` (Panic: clears all reverb, delay, Spiral, Chaosillator, "
        "isolator and sampler tails). "
        "The `OUT` fader (`master_vol`, 0 to 1.25) scales the signal into a pre-limiter 2x oversampled transient "
        "soft-clipper (`CLP` / `master_clip`, bit-transparent at 0) and then the true-peak limiter. The limiter has "
        f"a {n(v('lim_look_s') * 1000)} ms lookahead and reads inter-sample peaks with a 4x oversampled true-peak "
        f"detector, the method of ITU-R BS.1770 Annex 2: a polyphase windowed-sinc filter with "
        f"{2 * int(v('tp_det', 0))} taps per phase (Kaiser window, beta {n(v('tp_det', 1) / 10)}) and a parabolic "
        f"refinement of each local maximum. It combines a nominal {n(v('lim_head_db'))} dB headroom with a "
        f"configurable input trim (`master_lim_trim`, {n(v('lim_trim_range', 0))} to "
        f"+{n(v('lim_trim_range', 1))} dB), a configurable ceiling (`master_lim_ceil`, "
        f"{n(v('lim_ceil_range', 0))} to {n(v('lim_ceil_range', 1))} dBTP, default "
        f"{n(v('lim_ceil_range', 3))} dBTP), a threshold of {n(round(thr_db, 2))} dB and dual-stage release "
        f"(fast {n(v('lim_fast_rel_s') * 1000)} ms for transients, slow {n(v('lim_slow_rel_s') * 1000)} ms for "
        "sustained bass; the larger envelope wins). `master_output_probe` drives EBU Tech 3341 true-peak signals, "
        "sines and white noise to +6 dBTP into it at 44.1, 48 and 96 kHz and checks that the output stays at or "
        "below -0.30 dBTP.",
        "La barra superiore del Master offre cinque utilità live: `BYP` (`master_fx_bypass`, bypass A/B a latenza "
        "allineata della catena FX master), `LIM` (`master_lim_on`, bypass del limiter a latenza costante; clic "
        "destro per tetto e trim), `MONO` (`master_mono_check`, controllo mono a banda intera), `DIM` "
        "(`master_dim`, attenuazione monitor -18 dB) e `PNC` (Panic: azzera tutte le code di riverbero, delay, "
        "Spiral, Chaosillator, isolator e sampler). "
        "Il fader `OUT` (`master_vol`, da 0 a 1.25) scala il segnale verso un soft-clipper di transienti "
        "sovracampionato 2x pre-limiter (`CLP` / `master_clip`, trasparente a 0) e poi nel limiter true-peak. Il "
        f"limiter ha un lookahead di {n(v('lim_look_s') * 1000)} ms e legge i picchi inter-campione con un "
        f"rilevatore true-peak sovracampionato 4x (ITU-R BS.1770 Allegato 2: filtro polifase sinc finestrato con "
        f"{2 * int(v('tp_det', 0))} coefficienti per fase, finestra di Kaiser beta {n(v('tp_det', 1) / 10)}, più "
        f"affinamento parabolico). Combina un headroom nominale di {n(v('lim_head_db'))} dB con un input trim "
        f"configurabile (`master_lim_trim`, da {n(v('lim_trim_range', 0))} a +{n(v('lim_trim_range', 1))} dB), un "
        f"tetto configurabile (`master_lim_ceil`, da {n(v('lim_ceil_range', 0))} a {n(v('lim_ceil_range', 1))} "
        f"dBTP, predefinito {n(v('lim_ceil_range', 3))} dBTP), una soglia di {n(round(thr_db, 2))} dB e un rilascio "
        f"a due stadi (veloce {n(v('lim_fast_rel_s') * 1000)} ms per i transienti, lento "
        f"{n(v('lim_slow_rel_s') * 1000)} ms per i bassi sostenuti; vince l'inviluppo maggiore). "
        "`master_output_probe` spinge i segnali true-peak EBU Tech 3341, seni e rumore bianco a +6 dBTP a 44.1, 48 "
        "e 96 kHz e verifica che l'uscita resti a -0.30 dBTP o sotto."))
    doc.formula(
        r"o = E_{dB} - \mathrm{thr} \qquad \mathrm{GR} = \begin{cases} o & o > @hk@ \\ \dfrac{(o + @hk@)^2}{2\cdot @kn@} & |o| \le @hk@ \\ 0 & \text{otherwise} \end{cases} "
        r"\qquad \text{ceiling} \in [@clo@,\,@chi@]\ \mathrm{dBTP}",
        "src/core/MasterLimiter.h, process (soft knee, softCeil); src/PluginProcessor.cpp (setCeilingDb, setHeadroomDb)",
        "Limiter gain reduction and ceiling", "Gain reduction e tetto del limiter",
        hk=v("lim_knee") / 2, kn=v("lim_knee"), clo=v("lim_ceil_range", 0), chi=v("lim_ceil_range", 1))
    doc.p(T(
        f"The analyzer feeds logarithmic (-48..0 dB) L/R peak meters with 500 ms hold, dedicated Glue and Limiter "
        f"GR meters, a clickable loudness readout cycling `LUFS-S`, `LUFS-M`, `LUFS-I` and `dBTP max` (right-click "
        f"resets), a latched `CLIP` LED, full-band and sub (`<120 Hz`) phase correlation meters, an 8-band spectrum "
        "and a kick-synced oscilloscope. Short-term loudness (`LUFS-S`) is K-weighted power over "
        f"{n(v('lufs_blocks') * v('lufs_sub_s'))} s ({int(v('lufs_blocks'))} sub-blocks of "
        f"{n(v('lufs_sub_s') * 1000)} ms, no gating); momentary (`LUFS-M`) uses 400 ms; integrated (`LUFS-I`) "
        "accumulates from transport start or manual reset. `master_output_probe` checks EBU Tech 3341 cases 1, 2, 9 "
        "and 11 (within 0.1 LU) and 15 to 23 (within +0.2/-0.4 dB) at 44.1, 48 and 96 kHz.",
        f"L'analizzatore alimenta meter L/R logaritmici (-48..0 dB) con hold di 500 ms, meter GR dedicati per Glue "
        f"e Limiter, una lettura loudness cliccabile che cicla tra `LUFS-S`, `LUFS-M`, `LUFS-I` e `dBTP max` (clic "
        f"destro azzera), un LED `CLIP` con latch, correlazione di fase full-band e sub (`<120 Hz`), uno spettro a "
        "8 bande e un oscilloscopio agganciato al kick. La loudness a breve termine (`LUFS-S`) è la potenza pesata "
        f"K su {n(v('lufs_blocks') * v('lufs_sub_s'))} s ({int(v('lufs_blocks'))} sotto-blocchi da "
        f"{n(v('lufs_sub_s') * 1000)} ms, senza gating); la momentanea (`LUFS-M`) usa 400 ms; l'integrata (`LUFS-I`) "
        "accumula dall'avvio o dal reset manuale. `master_output_probe` verifica i casi EBU Tech 3341 1, 2, 9 e 11 "
        "(entro 0.1 LU) e da 15 a 23 (entro +0.2/-0.4 dB) a 44.1, 48 e 96 kHz."))
    doc.formula(
        r"\mathrm{LUFS}_{S} = \mathrm{clamp}\Big(@o@ + 10\log_{10} \frac{1}{N M}\sum_{j=1}^{N} P_j,\ @lo@,\ +@hi@\Big)"
        r"\qquad N = @nb@,\ M = @ms@\ \mathrm{ms}\cdot f_s",
        "src/core/OutputAnalyzer.h, closeSubBlock (P_j: sum of the K-weighted L^2 + R^2 of sub-block j)",
        "Short-term loudness readout", "Lettura della loudness a breve termine",
        o=v("lufs_off", 0), lo=v("lufs_off", 1), hi=v("lufs_off", 2), nb=int(v("lufs_blocks")),
        ms=v("lufs_sub_s") * 1000)


def ch_midi(doc: Doc) -> None:
    d, T = doc.d, doc.T
    m = d["midi"]
    doc.h1("midi", "MIDI and Controllers", "MIDI e controller")
    doc.h2("Incoming note map", "Mappa delle note in ingresso")
    doc.table([T("Target", "Target"), T("MIDI channel", "Canale MIDI"), T("Note numbers", "Note")], [
        [T("Drums (`Kick`, `Snare`, `Hats`, `Tom`, `Perc1`, `Perc2`)", "Batteria (`Kick`, `Snare`, `Hats`, `Tom`, `Perc1`, `Perc2`)"),
         T("any channel except 1, 2, 16", "qualsiasi canale tranne 1, 2, 16"),
         ", ".join(str(m[k]) for k in ("KICK", "SNARE", "HAT", "TOM", "PERC1", "PERC2"))],
        ["`Bass1` (offbeat 303)", str(m["BASS1_CH"]), "0 .. 127"],
        ["`Bass2` (acid 303)", str(m["BASS2_CH"]), "0 .. 127"],
    ], [4, 3, 3])
    doc.h2("Channel 16 performance control", "Controllo performance sul canale 16")
    doc.table([T("Note on channel 16", "Nota sul canale 16"), T("Action", "Azione")], [
        ["36 .. 43", T("Toggle mute of channels 1 to 8 (`Kick` to `Bass2`)", "Mute dei canali da 1 a 8 (da `Kick` a `Bass2`)")],
        ["44 .. 51", T("Toggle solo of channels 1 to 8", "Solo dei canali da 1 a 8")],
        ["52 .. 55", T("Queue scene `A` to `D`", "Mette in coda la scena da `A` a `D`")],
        ["56", T("Toggle the one-bar fill", "Attiva o disattiva il fill di una battuta")],
        ["57", T("Toggle internal play and stop", "Play e stop interni")],
    ], [2, 6])
    doc.table([T("CC on channel 16", "CC sul canale 16"), T("Action (quantised)", "Azione (quantizzata)")], [
        ["`CC 110`", T("Mute mask, channels 1 to 4 (bits 0 to 3, 1 = muted)", "Maschera di mute, canali da 1 a 4 (bit da 0 a 3, 1 = in mute)")],
        ["`CC 111`", T("Mute mask, channels 5 to 8 (bits 4 to 7, 1 = muted)", "Maschera di mute, canali da 5 a 8 (bit da 4 a 7, 1 = in mute)")],
        ["`CC 112`", T("Quantise division: 0 = `OFF`, 1 = `1/4B`, 2 = `1B`, 3 = `1/2B`",
                       "Divisione di quantizzazione: 0 = `OFF`, 1 = `1/4B`, 2 = `1B`, 3 = `1/2B`")],
    ], [2, 6])
    doc.h2("CC learn and controller presets", "CC learn e preset di controller")
    names = ", ".join(f"`{k}`" for k in d["midi_presets"])
    doc.p(T(
        "`Right-click` a knob to learn the next incoming CC (`Shift + Right-click` clears it). Open the gear menu "
        f"and choose **MIDI Controller CC Presets** to load a ready map for one of {len(d['midi_presets'])} "
        f"controllers: {names}. The full CC lists are in section {CH['ref']}.2. Mappings persist in the DAW "
        "state and are applied at 60 Hz even with the editor closed. Ready-made Ableton Live "
        "(`UserConfiguration.txt`) and generic CSV/JSON maps are in `daw-templates/`.",
        "Il `clic destro` su una manopola impara il prossimo CC in arrivo (`Shift + clic destro` lo cancella). "
        "Apri il menu dell'ingranaggio e scegli **MIDI Controller CC Presets** per caricare una mappa pronta per "
        f"uno di {len(d['midi_presets'])} controller: {names}. Gli elenchi completi dei CC sono nella sezione "
        f"{CH['ref']}.2. Le mappature restano nello stato del DAW e sono applicate a 60 Hz anche con l'editor "
        "chiuso. Mappe pronte per Ableton Live (`UserConfiguration.txt`) e CSV/JSON generici sono in "
        "`daw-templates/`."))
    doc.h2("Standalone MIDI inputs and activity LED", "Ingressi MIDI Standalone e LED di attività")
    doc.bullets([
        T("**MIDI Input Devices:** under **MIDI & HARDWARE** in the gear menu, a list of the OS MIDI input ports; "
          "click a port to toggle it. The choice persists.",
          "**MIDI Input Devices:** sotto **MIDI & HARDWARE** nel menu dell'ingranaggio, l'elenco delle porte MIDI "
          "d'ingresso del sistema; clicca una porta per attivarla o disattivarla. La scelta è persistente."),
        T("**Auto-Connect New MIDI Inputs** (on by default, saved in `OldSchoolBox.settings`): polls every 500 ms "
          "so hot-plugged controllers connect without overriding ports you disabled. When an `OldSchoolBox "
          "Webcam` or `MidiCam` port connects and no CC mapping is active, the `MidiCam DJ` preset is loaded.",
          "**Auto-Connect New MIDI Inputs** (attivo di default, salvato in `OldSchoolBox.settings`): interroga ogni "
          "500 ms così i controller collegati a caldo si connettono senza sovrascrivere le porte disattivate. "
          "Quando si connette una porta `OldSchoolBox Webcam` o `MidiCam` e nessuna mappatura CC è attiva, viene "
          "caricato il preset `MidiCam DJ`."),
        T("**Audio / MIDI Settings...:** opens the native device selector.",
          "**Audio / MIDI Settings...:** apre il selettore nativo dei dispositivi."),
        T("**MIDI IN activity LED:** a green indicator on the gear icon pulses when MIDI arrives.",
          "**LED di attività MIDI IN:** un indicatore verde sull'icona dell'ingranaggio pulsa quando arriva MIDI."),
    ])
    doc.p(T("In AU and VST3 builds MIDI input comes from the host and the menu shows `MIDI In: Routed from DAW Host`.",
            "Nelle build AU e VST3 il MIDI in ingresso arriva dall'host e il menu mostra `MIDI In: Routed from "
            "DAW Host`."))
    doc.h2("MIDI output", "Uscita MIDI")
    doc.p(T(
        "With `midi_out` on, the sequencer sends its notes to the host: drums on MIDI channel 10, `BASS` on "
        "channel 1 and `ACID` on channel 2. Note timing includes swing and micro-timing.",
        "Con `midi_out` attivo il sequencer invia le sue note all'host: batteria sul canale MIDI 10, `BASS` sul "
        "canale 1 e `ACID` sul canale 2. Il timing delle note include swing e micro-timing."))


def ch_presets(doc: Doc) -> None:
    d, T, v = doc.d, doc.T, doc.v
    doc.h1("presets", "Presets, Themes and Export", "Preset, temi ed export")
    doc.h2("Factory and user presets", "Preset di fabbrica e utente")
    doc.p(T(
        "Open `PRESET` in the top bar to load a factory preset or to save and load complete `.osb` snapshots: "
        "parameters, the eight-track sequencer, the 8x2 insert effects, the 4x16 sampler sequences, the four "
        "scenes and their knobs, the eight LFOs, the quick-jam slots, the MIDI CC mappings, the Chaosillator "
        "state and custom sampler WAV paths. Files saved in `~/Documents/OldSchoolBox/Presets/` appear in the "
        "menu for one-click recall.",
        "Apri `PRESET` nella barra superiore per caricare un preset di fabbrica o per salvare e caricare "
        "snapshot `.osb` completi: parametri, sequencer a otto tracce, effetti insert 8x2, sequenze dei sampler "
        "4x16, le quattro scene con le loro manopole, gli otto LFO, gli slot quick-jam, le mappature MIDI CC, lo "
        "stato del Chaosillator e i percorsi dei WAV personali dei sampler. I file salvati in "
        "`~/Documents/OldSchoolBox/Presets/` compaiono nel menu per il richiamo con un clic."))
    doc.p(T(
        f"The {len(d['presets'])} factory presets are levelled to the same loudness, {n(v('lufs_target'))} LUFS "
        "(measured on a full mix of 8 bars at the preset tempo with `AUTO` off), so switching live never jumps by "
        "several dB. Each preset stores the correction in dB:",
        f"I {len(d['presets'])} preset di fabbrica sono livellati alla stessa loudness, {n(v('lufs_target'))} LUFS "
        "(misurata su un mix completo di 8 battute al tempo del preset con `AUTO` disattivato), così cambiare "
        "preset dal vivo non produce salti di diversi dB. Ogni preset memorizza la correzione in dB:"))
    doc.table([T("Preset", "Preset"), T("Loudness trim (dB)", "Correzione di loudness (dB)"),
               T("Gain factor", "Fattore di guadagno")],
              [[f"`{nm}`", f"{t:+.1f}", f"{10 ** (t / 20):.3f}"] for nm, t in d["presets"]], [4, 3, 3])
    doc.formula(
        r"g = 10^{\,\Delta/20} \qquad \text{cut } (g \le 1):\ M' = g\,M \qquad \text{boost } (g > 1):\ M' = \min(g\,M,\ 1.25)",
        "src/core/FactoryPresets.h, applyLoudnessTrim",
        "Preset loudness trim", "Correzione di loudness dei preset")
    doc.p(T(
        "$\\Delta$ is the preset trim in dB and $M$ the master fader. The trim is ignored when $|\\Delta| < "
        f"{n(v('trim_floor'))}$ dB. A boost first raises the master fader up to its maximum (1.25); the remainder is "
        "spread as one common factor over all channel volumes and the sampler A volume, so the balance of the mix "
        "does not change. Any boost beyond the available headroom is left out rather than changing the sound "
        "design.",
        "$\\Delta$ è la correzione del preset in dB ed $M$ il fader master. La correzione è ignorata quando "
        f"$|\\Delta| < {n(v('trim_floor'))}$ dB. Un boost alza prima il fader master fino al massimo (1.25); il "
        "resto è distribuito come un fattore comune su tutti i volumi dei canali e sul volume del sampler A, così "
        "il bilanciamento del mix non cambia. L'eventuale boost oltre il margine disponibile viene scartato "
        "invece di alterare il sound design."))
    doc.h2("Themes, knob styles and visual FX", "Temi, stili di manopola ed effetti visivi")
    doc.p(T(
        f"Built-in themes ({len(d['themes'])}): " + ", ".join(f"`{t}`" for t in d["themes"]) + ". Custom JSON themes "
        "(`.osbtheme`) can be imported and exported from the gear menu or placed in "
        "`~/Documents/OldSchoolBox/Themes/`. Each plugin instance stores its theme and knob style and saves them "
        "in the DAW project and in `.osb` presets.",
        f"Temi integrati ({len(d['themes'])}): " + ", ".join(f"`{t}`" for t in d["themes"]) + ". I temi JSON "
        "personalizzati (`.osbtheme`) si importano ed esportano dal menu dell'ingranaggio o si mettono in "
        "`~/Documents/OldSchoolBox/Themes/`. Ogni istanza del plugin memorizza tema e stile delle manopole e li "
        "salva nel progetto del DAW e nei preset `.osb`."))
    doc.bullets([
        T(f"**Knob styles** ({len(d['knob_styles'])}, independent of the theme): "
          + ", ".join(f"`{s}`" for s in d["knob_styles"]) + ".",
          f"**Stili delle manopole** ({len(d['knob_styles'])}, indipendenti dal tema): "
          + ", ".join(f"`{s}`" for s in d["knob_styles"]) + "."),
        T(f"**Visual FX** (`VIZ`, {len(d['viz'])} modes, drawn on the UI thread with no audio cost): "
          + ", ".join(f"`{s}`" for s in d["viz"]) + ". Before leaving `OFF` for the first time a photosensitivity "
          "confirmation with an explicit consent checkbox is shown.",
          f"**Effetti visivi** (`VIZ`, {len(d['viz'])} modalità, disegnati sul thread UI senza costo audio): "
          + ", ".join(f"`{s}`" for s in d["viz"]) + ". Prima di uscire da `OFF` per la prima volta compare una "
          "conferma di fotosensibilità con una casella di consenso esplicita."),
        T(f"**Window zoom:** {n(d['zoom'][0] * 100)} % to {n(d['zoom'][1] * 100)} %. Default theme, knob style, VIZ "
          "and zoom for new instances are saved in `OldSchoolBox/OldSchoolBox.settings`.",
          f"**Zoom della finestra:** da {n(d['zoom'][0] * 100)} % a {n(d['zoom'][1] * 100)} %. Tema, stile "
          "manopole, VIZ e zoom predefiniti per le nuove istanze sono salvati in "
          "`OldSchoolBox/OldSchoolBox.settings`."),
    ])
    doc.h2("Export", "Export")
    doc.bullets([
        T("**Left-drag `EXPORT>`:** renders a seamless 2-pass, 4-bar, 24-bit stereo WAV through the full master "
          "chain, the insert effects, both samplers, `SpiralFx` and the LFOs, and drops it into your DAW.",
          "**Trascinamento sinistro di `EXPORT>`:** renderizza un WAV stereo a 24 bit, 4 battute, senza giunture e "
          "in 2 passate, attraverso tutta la catena master, gli effetti insert, entrambi i sampler, `SpiralFx` e "
          "gli LFO, e lo rilascia nel DAW."),
        T("**Click `EXPORT>`:** menu with the 4-bar WAV loop, a 4-bar Standard MIDI File (drums on channel 10, "
          "`BASS` on 1, `ACID` on 2, with swing, micro-timing and 303 slide, accent and octave) and all 24-bit "
          "stereo stems (`01_KICK` to `08_BASS2`, plus `09_SAMPLER_A` and `10_SAMPLER_B` when active).",
          "**Clic su `EXPORT>`:** menu con il loop WAV di 4 battute, uno Standard MIDI File di 4 battute "
          "(batteria sul canale 10, `BASS` sul 1, `ACID` sul 2, con swing, micro-timing e slide, accent e ottava "
          "della 303) e tutti gli stem stereo a 24 bit (da `01_KICK` a `08_BASS2`, più `09_SAMPLER_A` e "
          "`10_SAMPLER_B` quando attivi)."),
    ])
    doc.h2("Keyboard shortcuts", "Scorciatoie da tastiera")
    doc.table([T("Key", "Tasto"), T("Action", "Azione")], [
        ["`Space`", T("Internal play / stop", "Play / stop interno")],
        ["`1` .. `8`", T("Quantised mute toggle of channels 1 to 8", "Mute quantizzato dei canali da 1 a 8")],
        ["`Shift+1` .. `Shift+4`", T("Quantised mute groups (section 4.6)", "Gruppi di mute quantizzati (sezione 4.6)")],
        ["`Q` `W` `E` `R`", T("Queue scene `A` `B` `C` `D`", "Mette in coda la scena `A` `B` `C` `D`")],
        ["`F`", T("Arm the one-bar fill on the next bar", "Arma il fill di una battuta alla battuta successiva")],
        ["`V`", T("Quantised `REVERT`", "`REVERT` quantizzato")],
        ["`C`", T("Toggle sampler A (`CHAOS`)", "Attiva o disattiva il sampler A (`CHAOS`)")],
        ["`K`", T("`KILL SUB` (momentary)", "`KILL SUB` (momentaneo)")],
        ["`T`", T("Tap tempo (4-tap rolling average, Standalone or host stopped)",
                  "Tap tempo (media mobile su 4 tap, Standalone o host fermo)")],
        ["`[` / `]`", T("Rotate the selected channel's pattern left or right by one step",
                        "Ruota il pattern del canale selezionato a sinistra o a destra di uno step")],
        ["`Up` / `Down`", T("Selected channel volume +/-2 % (`Shift`: +/-8 %)",
                            "Volume del canale selezionato +/-2 % (`Shift`: +/-8 %)")],
        ["`Tab` / `Esc`", T("Open / close `PRO HUD`", "Apre / chiude `PRO HUD`")],
        ["`Cmd/Ctrl + Z`", T("Undo a sequencer edit (`Shift + Cmd/Ctrl + Z`: redo)",
                             "Annulla una modifica del sequencer (`Shift + Cmd/Ctrl + Z`: ripeti)")],
    ], [2, 6])


def ch_host(doc: Doc) -> None:
    d, T, v = doc.d, doc.T, doc.v
    ht = doc.ht
    doc.h1("host", "Host Automation and Parameter Units", "Automazione host e unità dei parametri")
    doc.p(T(
        f"All {len(d['params'])} parameters are exposed to the host as normalised automation lanes. The text the "
        "host shows next to a lane comes from `ParamText.h` and depends on the kind of the parameter. The stored "
        "(raw) value is the one in the reference tables: Hz for tunes and cutoffs, seconds for decays, and "
        "0 to 1 (or -1 to +1 for `dj_filter`) for gains, pans, drives and amounts.",
        f"Tutti i {len(d['params'])} parametri sono esposti all'host come lane di automazione normalizzate. Il "
        "testo che l'host mostra accanto a una lane viene da `ParamText.h` e dipende dal tipo di parametro. Il "
        "valore memorizzato (raw) è quello delle tabelle di riferimento: Hz per intonazioni e cutoff, secondi per "
        "i decadimenti, e da 0 a 1 (o da -1 a +1 per `dj_filter`) per guadagni, pan, drive e quantità."))
    kinds = d["kinds"]
    by_kind: dict[tuple[str, float], list[str]] = {}
    for pid, (kind, slope, _dec) in kinds.items():
        by_kind.setdefault((kind, slope), []).append(pid)

    def collapse(ids: list[str]) -> str:
        out, seen = [], set()
        for i in ids:
            m = re.match(r"(vol|pan)_\d$", i)
            key = f"{m.group(1)}_0..7" if m else i
            if key not in seen:
                seen.add(key)
                out.append(f"`{key}`")
        return ", ".join(out)

    rows = []
    desc = {
        "Hz": (T("frequency with the nearest note name", "frequenza con il nome della nota più vicina"),
               ht.text("Hz", 60.0, 0, 1)),
        "Cutoff": (T("frequency, Hz below 1 kHz and kHz above", "frequenza, Hz sotto 1 kHz e kHz sopra"),
                   f"{ht.text('Cutoff', 450.0)}, {ht.text('Cutoff', 8000.0)}"),
        "Seconds": (T("time, ms below 1 s and s above", "tempo, ms sotto 1 s e s sopra"),
                    f"{ht.text('Seconds', 0.45)}, {ht.text('Seconds', 2.0)}"),
        "Gain": (T("linear gain as dB, `-inf dB` at or below 0.0001", "guadagno lineare in dB, `-inf dB` a 0.0001 o meno"),
                 f"{ht.text('Gain', 0.8)}, {ht.text('Gain', 1.25)}"),
        "Db": (T("direct decibel value (limiter ceiling and trim)", "valore diretto in decibel (tetto e trim del limiter)"),
               f"{ht.text('Db', -0.3)}, {ht.text('Db', 3.0)}"),
        "Pan": (T("left, centre, right in percent", "sinistra, centro, destra in percentuale"),
                f"{ht.text('Pan', 0.2)}, {ht.text('Pan', 0.5)}"),
        "DjFilter": (T("`BYPASS`, or LP / HP with the cutoff", "`BYPASS`, oppure LP / HP con il taglio"),
                     f"{ht.text('DjFilter', 0.0)}, {ht.text('DjFilter', -1.0)}, {ht.text('DjFilter', 0.5)}"),
        "Drive": (T("pre-shaper gain as dB, `Off` below 0.005", "guadagno pre-shaper in dB, `Off` sotto 0.005"),
                  f"{ht.text('Drive', 1.0, 7.5)}, {ht.text('Drive', 0.0, 7.5)}"),
        "Percent": (T("value as a percentage of the range", "valore in percentuale dell'intervallo"),
                    ht.text("Percent", 0.5)),
    }
    order = ["Hz", "Cutoff", "Seconds", "Gain", "Db", "Pan", "DjFilter", "Drive"]
    for kind in order:
        for spec, ids in sorted(by_kind.items(), key=lambda kv: kv[0][1]):
            if spec[0] == kind:
                extra = f" ({T('slope', 'pendenza')} {n(spec[1])})" if kind == "Drive" else ""
                ex = f"{ht.text('Drive', 1.0, spec[1])}, {ht.text('Drive', 0.0, spec[1])}" if kind == "Drive" else desc[kind][1]
                rows.append([f"`{kind}`{extra}", desc[kind][0], ex, collapse(ids)])
    rows.append(["`Percent`", desc["Percent"][0], desc["Percent"][1],
                 T("every other float parameter", "ogni altro parametro float")])
    int_ids = ", ".join(f"`{p.id_str}`" for p in d["params"] if p.unit_kind == "int")
    rows.append(["`Int`, `Bool`", T("whole index; `Off` / `On`", "indice intero; `Off` / `On`"), "`3`, `On`",
                 T(f"{int_ids}; switches", f"{int_ids}; interruttori")])
    doc.h2("Display kinds", "Tipi di visualizzazione")
    doc.table([T("Kind", "Tipo"), T("Shows", "Mostra"), T("Example", "Esempio"), T("Parameters", "Parametri")], rows,
              [2, 4, 3, 5])
    doc.h2("Conversions", "Conversioni")
    doc.formula(
        r"L_{dB} = 20\log_{10} v \qquad D_{dB} = 20\log_{10}(1 + s\,a) \qquad "
        r"f_{wash}(w) = \begin{cases} @a@\,(@b@/@a@)^{|w|} & w < 0 \\ @h@\cdot @hg@^{\,w} & w > 0 \end{cases}",
        "src/core/ParamText.h (Gain, Drive, djCutoffHz)",
        "Host text conversions", "Conversioni del testo host",
        a=v("wash_lp_top", 0), b=v("wash_lp_top", 1), h=v("wash_hp", 0), hg=v("wash_hp", 1))
    doc.p(T(
        "$v$ is a gain, $a$ a drive amount and $s$ the slope of its law: "
        + ", ".join(f"`{pid}` {n(sl)}" for sl, pid in sorted((spec[1], pid) for spec, ids in by_kind.items()
                                                              if spec[0] == "Drive" for pid in ids))
        + ". Hz values show a note name from the MIDI number $\\mathrm{round}(69 + 12\\log_2(f / 440))$, "
        "for example 60 Hz reads `60.0 Hz (B1)`. The host also accepts typed text and converts it back.",
        "$v$ è un guadagno, $a$ una quantità di drive ed $s$ la pendenza della sua legge: "
        + ", ".join(f"`{pid}` {n(sl)}" for sl, pid in sorted((spec[1], pid) for spec, ids in by_kind.items()
                                                              if spec[0] == "Drive" for pid in ids))
        + ". I valori in Hz mostrano un nome di nota dal numero MIDI $\\mathrm{round}(69 + 12\\log_2(f / 440))$, "
        "per esempio 60 Hz appare come `60.0 Hz (B1)`. L'host accetta anche testo digitato e lo riconverte."))
    doc.note(T(
        "Verification: the generator mirrors the display rules in Python and checks the example strings against "
        "the ones asserted in `tests/state_probe.cpp` (`testParamTextRoundTrip`); it stops if they differ.",
        "Verifica: il generatore replica in Python le regole di visualizzazione e confronta le stringhe di esempio "
        "con quelle verificate in `tests/state_probe.cpp` (`testParamTextRoundTrip`); si ferma se differiscono."))


def ch_ref(doc: Doc) -> None:
    d, T = doc.d, doc.T
    doc.h1("ref", "Reference Tables", "Tabelle di riferimento")
    doc.h2("APVTS parameters", f"Parametri APVTS")
    doc.p(T(
        "Range and default are shown the way the host displays them (section 10.1); the raw value is the one "
        "stored. The type is `Float`, `Log Hz` (logarithmic cutoff, 20 Hz to 20 kHz), `Int` or `Bool`.",
        "Intervallo e valore predefinito sono mostrati come li visualizza l'host (sezione 10.1); il valore raw è "
        "quello memorizzato. Il tipo è `Float`, `Log Hz` (cutoff logaritmico, da 20 Hz a 20 kHz), `Int` o `Bool`."))
    by_group: dict[str, list] = {}
    for p in d["params"]:
        by_group.setdefault(p.group, []).append(p)
    hdr = [T("Parameter", "Parametro"), "ID", T("Type", "Tipo"), T("Range", "Intervallo"),
           T("Default", "Predefinito"), T("Unit", "Unità")]
    for key, en, it in PARAM_GROUPS:
        ps = by_group.pop(key)
        doc.h3(T(en, it))
        rows = []
        for p in ps:
            if p.unit_kind == "bool":
                rng = "Off / On"
            elif p.unit_kind == "int":
                rng = f"{int(p.lo)} .. {int(p.hi)}"
            else:
                rng = f"{doc.htext(p, p.lo)} .. {doc.htext(p, p.hi)}"
            rows.append([p.name, f"`{p.id_str}`", p.kind, rng, f"`{doc.htext(p, p.default)}`", doc.unit(p)])
        doc.table(hdr, rows, [3, 3, 2, 5, 3, 2])
        if key == "Master":
            doc.p(T("`delay_sync` is an index into the divisions of section 7.3: `0` = free, "
                    + ", ".join(f"`{i}` = `{nm}`" for i, nm, _ in d["delay_sync"] if i) + ".",
                    "`delay_sync` è un indice nelle suddivisioni della sezione 7.3: `0` = libero, "
                    + ", ".join(f"`{i}` = `{nm}`" for i, nm, _ in d["delay_sync"] if i) + "."))
        if key in ("Sampler A", "Sampler B"):
            doc.p(T("Bank index: " + ", ".join(f"`{i}` = `{b}`" for i, b in enumerate(d["sampler"]["banks"])) + ".",
                    "Indice del banco: " + ", ".join(f"`{i}` = `{b}`" for i, b in enumerate(d["sampler"]["banks"])) + "."))
    if by_group:
        raise AssertionError(f"parameter groups not documented: {sorted(by_group)}")

    doc.h2("MIDI controller CC presets", "Preset CC dei controller MIDI")
    doc.p(T("Each table lists the CC number and the parameter id it controls.",
            "Ogni tabella elenca il numero di CC e l'id del parametro che controlla."))
    for name, entries in d["midi_presets"].items():
        doc.h3(name)
        half = (len(entries) + 1) // 2
        rows = []
        for i in range(half):
            a = entries[i]
            b = entries[i + half] if i + half < len(entries) else None
            rows.append([f"CC {a[0]}", f"`{a[1]}`", f"CC {b[0]}" if b else "", f"`{b[1]}`" if b else ""])
        doc.table(["CC", T("Parameter ID", "ID parametro"), "CC", T("Parameter ID", "ID parametro")], rows, [1, 3, 1, 3])

    doc.h2("Where each formula comes from", "Da dove viene ogni formula")
    doc.p(T(
        "File and symbol of the C++ source for every formula in this manual. At generation time the generator "
        "reads the numbers from these files and refuses to continue if the cited code has changed.",
        "File e simbolo del sorgente C++ per ogni formula di questo manuale. In fase di generazione il "
        "generatore legge i numeri da questi file e si rifiuta di proseguire se il codice citato è cambiato."))
    # formulas are collected while the chapters are built; rendered in build_manual
    doc.out.append("@@FORMULA_SOURCES@@")


def build_manual(lang: str, data: dict, img_prefix: str = "", pdf: bool = False) -> str:
    doc = Doc(lang, data, img_prefix, pdf)
    doc.out.extend(front_matter(doc))
    for chapter in (ch_overview, ch_start, ch_voices, ch_seq, ch_samplers, ch_strip, ch_master, ch_midi,
                    ch_presets, ch_host, ch_ref):
        chapter(doc)
    rows = [[f"{i + 1}", title, f"`{src}`"] for i, (title, src) in enumerate(doc.formulas)]
    marker = doc.out.index("@@FORMULA_SOURCES@@")
    doc.out[marker:marker + 1] = Doc.table_lines([doc.T("N", "N"), doc.T("Formula", "Formula"),
                                                   doc.T("Source", "Sorgente")], rows, [1, 5, 8])
    text = "\n".join(doc.out).rstrip() + "\n"
    return re.sub(r"\n{3,}", "\n\n", text)


def diagrams_for(lang: str, data: dict, md=None) -> dict[str, str]:
    return manual_labels.diagrams_for(lang, data)
