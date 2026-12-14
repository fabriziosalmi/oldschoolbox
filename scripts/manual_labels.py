"""Diagram labels (EN and IT) for the OldSchoolBox manual.

Every number printed in a diagram comes from `k`, the constants that
scripts/generate_manuals.py read out of the C++ sources. Text is short on purpose:
manual_diagrams.Svg.box() refuses a label that does not fit its box.
"""

from __future__ import annotations

import math
from typing import Callable

import manual_diagrams as md


def n(x: float) -> str:
    """Shortest exact decimal form: 7.5, 0.055, 18000."""
    s = f"{x:.6g}"
    return s


def khz(hz: float) -> str:
    return f"{hz / 1000.0:g} kHz"


def lcm(a: int, b: int) -> int:
    return a * b // math.gcd(a, b)


def diagrams_for(lang: str, data: dict) -> dict[str, str]:
    k = data["k"]
    v: Callable[[str, int], float] = lambda name, i=0: k[name][i]
    en = lang == "en"

    def T(a: str, b: str) -> str:
        return a if en else b

    # ----------------------------------------------------------------- signal flow
    xo, xot = v("xo_hz"), v("xo_tight_hz")
    sig = {
        "title": T("OldSchoolBox MKII signal flow", "Flusso del segnale di OldSchoolBox MKII"),
        "desc": T(
            "Eight voices pass through pre-fader mono inserts, volume and pan, a low-frequency mono fold, "
            "post-fader stereo inserts and 1S FX, are summed with the two samplers, then run through the master "
            "chain in the order drive (PRE or PST), SpiralFx, delay, reverb, DC blocker, glue compressor, "
            "mono-maker, TIGHT, Chaosillator, isolator, DJ wash, kill sub, output fader, pre-limiter clipper and limiter.",
            "Otto voci passano dagli insert mono pre-fader, volume e pan, mono dei bassi, insert stereo post-fader "
            "e 1S FX, si sommano ai due sampler e attraversano la catena master nell'ordine drive (PRE o PST), "
            "SpiralFx, delay, riverbero, blocco DC, compressore glue, mono-maker, TIGHT, Chaosillator, isolator, "
            "DJ wash, kill sub, fader di uscita, clipper pre-limiter e limiter."),
        "band_channel": T("PER CHANNEL (x8)", "PER CANALE (x8)"),
        "band_sum": T("SUM", "SOMMA"),
        "band_master1": T("MASTER CHAIN 1/3", "CATENA MASTER 1/3"),
        "band_master2": T("MASTER CHAIN 2/3", "CATENA MASTER 2/3"),
        "band_master3": T("MASTER CHAIN 3/3", "CATENA MASTER 3/3"),
        "voices": T("8 VOICES", "8 VOCI"), "voices_2": T("KICK to ACID", "da KICK a ACID"),
        "volpan": T("PRE-FX + VOL/PAN", "PRE-FX + VOL/PAN"), "volpan_2": T("mono sat, eq-pwr", "sat mono, eq-pwr"),
        "fold": T("LOW MONO", "BASSI IN MONO"),
        "fold_2": T(f"below {n(xo)} Hz", f"sotto {n(xo)} Hz"), "fold_3": f"TIGHT: {n(xot)} Hz",
        "insert": T("INSERT + 1S FX", "INSERT + 1S FX"), "insert_2": T("2x insert + 1S", "2 insert + 1S"),
        "aux": T("AUX OUT 1-10", "USCITE AUX 1-10"), "aux_2": T("8 voices + 2 smp", "8 voci + 2 smp"),
        "samplers": T("SAMPLER A + B", "SAMPLER A + B"), "samplers_2": T("4x16 pad grids", "griglie 4x16"),
        "samplers_3": T("kick ducked", "duck dal kick"),
        "main": T("MAIN BUS", "BUS PRINCIPALE"), "main_2": T("voices + samplers", "voci + sampler"),
        "drive": T("MASTER DRIVE", "DRIVE MASTER"), "drive_2": T("2x ADAA (PRE/PST)", "2x ADAA (PRE/PST)"),
        "spiral": "SPIRALFX", "spiral_2": T("flanger + delay", "flanger + delay"),
        "delay": T("MASTER DELAY", "DELAY MASTER"), "delay_2": T("free or synced", "libero o sync"),
        "reverb": T("PLATE REVERB", "RIVERBERO PLATE"), "reverb_2": T("wet kick-ducked", "wet duck dal kick"),
        "dc": T("DC BLOCKER", "BLOCCO DC"), "dc_2": f"{n(v('master_dc_hz'))} Hz",
        "glue": T("GLUE COMP", "COMPRESSORE"), "glue_2": T(f"SC HPF {n(v('gc_sc_hz'))} Hz",
                                                           f"HPF SC {n(v('gc_sc_hz'))} Hz"),
        "mono": "MONO-MAKER", "mono_2": T(f"side HPF {n(v('lr4_hz'))} Hz", f"HPF side {n(v('lr4_hz'))} Hz"),
        "tight": "TIGHT", "tight_2": f"HPF {n(v('tight_hp_hz'))} Hz",
        "xy": "CHAOSILLATOR", "xy_2": T("MASTER target", "target MASTER"),
        "iso": "ISOLATOR", "iso_2": f"{n(v('iso_lo_hz'))} / {n(v('iso_hi_hz'))} Hz",
        "wash": "DJ WASH", "wash_2": T("LP / HP sweep", "sweep LP / HP"),
        "kill": "KILL SUB", "kill_2": f"LR4 {n(v('lr4_hz'))} Hz",
        "mvol": T("OUT + CLP", "OUT + CLP"),
        "mvol_2": T("+1.9 dB, 2x clip", "+1.9 dB, clip 2x"),
        "limiter": "LIMITER", "limiter_2": T(f"lookahead {n(v('lim_look_s') * 1000)} ms",
                                              f"lookahead {n(v('lim_look_s') * 1000)} ms"),
        "limiter_3": T("ceil -3..-0.3", "tetto -3..-0.3"),
        "out": T("MAIN OUT", "USCITA MAIN"), "out_2": "stereo",
        "meters": T("ANALYZER", "ANALIZZATORE"), "meters_2": T("meters, scope", "meter, scope"),
        "spiral_send": T("SEND: PERC 1, PERC 2, SAMPLERS", "SEND: PERC 1, PERC 2, SAMPLER"),
    }

    # ----------------------------------------------------------------- kick
    kick = {
        "title": T("Kick voice block diagram", "Schema a blocchi della voce Kick"),
        "desc": T(
            "Pitch envelopes drive a 2x oversampled sine body with a split-band drive at 85 Hz, decimated back to "
            "the base rate; the body envelope, a phase-locked sub oscillator, a noise click and a beater are mixed, "
            "a rumble network is added, then a DC blocker, an output low-pass and a soft ceiling follow.",
            "Gli inviluppi di intonazione guidano un corpo sinusoidale sovracampionato 2x con drive a bande divise "
            "a 85 Hz, decimato alla frequenza base; inviluppo del corpo, sub agganciato in fase, click di rumore "
            "e beater sono miscelati, si aggiunge una rete rumble, poi seguono blocco DC, passa-basso di uscita e "
            "soft ceiling."),
        "band_pitch": T("PITCH AND BODY SOURCE", "INTONAZIONE E SORGENTE"),
        "band_body": T("BODY AND LAYERS", "CORPO E LAYER"), "band_out": T("OUTPUT STAGE", "STADIO DI USCITA"),
        "trig": "NOTE ON", "trig_2": "velocity 0..1",
        "pitch": T("PITCH ENVELOPES", "INVILUPPI PITCH"),
        "pitch_2": T(f"fast {n(v('k_pitch_fast', 0) * 1000)}-"
                     f"{n((v('k_pitch_fast', 0) + v('k_pitch_fast', 1)) * 1000)} ms",
                     f"veloce {n(v('k_pitch_fast', 0) * 1000)}-"
                     f"{n((v('k_pitch_fast', 0) + v('k_pitch_fast', 1)) * 1000)} ms"),
        "pitch_3": T(f"slow {n(v('k_pitch_slow', 0) * 1000)}+{n(v('k_pitch_slow', 1) * 1000)}*decay ms",
                     f"lento {n(v('k_pitch_slow', 0) * 1000)}+{n(v('k_pitch_slow', 1) * 1000)}*decay ms"),
        "osc": T("BODY OSCILLATOR", "OSCILLATORE CORPO"), "osc_2": T("sine + 2nd + 3rd", "seno + 2a + 3a"),
        "osc_3": T("2x oversampled", "sovracamp. 2x"),
        "split": T("SPLIT-BAND DRIVE", "DRIVE A BANDE DIVISE"), "split_2": T(f"split at {n(v('k_split_hz'))} Hz",
                                                                            f"divisione a {n(v('k_split_hz'))} Hz"),
        "split_3": T("low: tanh, high: valves", "tanh + valvole"),
        "deci": T("DECIMATE 2x", "DECIMAZIONE 2x"), "deci_2": "half-band IIR",
        "body": T("BODY ENVELOPE", "INVILUPPO CORPO"), "body_2": f"tau {n(v('k_body_tau'))}*decay s",
        "mix": "MIX",
        "mix_2": T(f"(body x{n(v('k_mix', 0))} + sub x{n(v('k_mix', 1))}) * vel + click x{n(v('k_mix', 2))}",
                   f"(corpo x{n(v('k_mix', 0))} + sub x{n(v('k_mix', 1))}) * vel + click x{n(v('k_mix', 2))}"),
        "mix_3": T(f"+ beater x{n(v('k_mix', 3))}; click noise HP {n(v('k_click_hz'))} Hz",
                   f"+ beater x{n(v('k_mix', 3))}; rumore del click HP {n(v('k_click_hz'))} Hz"),
        "rumble": "RUMBLE", "rumble_2": T(f"4 taps, LP {n(v('k_rumble_lp'))} Hz", f"4 tap, LP {n(v('k_rumble_lp'))} Hz"),
        "rumble_3": T("ducked at note on", "duck al note on"),
        "dcb": T("DC BLOCKER", "BLOCCO DC"), "dcb_2": f"{n(v('k_dc_hz'))} Hz",
        "lpf": T("OUTPUT LP", "LP DI USCITA"), "lpf_2": khz(v("k_out_hz")),
        "ceil": "SOFT CEILING", "ceil_2": T("tanh, drive-scaled", "tanh, scala col drive"),
        "ceil_3": T("to channel strip", "al canale"),
    }

    # ----------------------------------------------------------------- acid
    acid = {
        "title": T("303 voice block diagram (BASS and ACID)", "Schema a blocchi della voce 303 (BASS e ACID)"),
        "desc": T(
            "A sawtooth and sub oscillator feed a tanh square shaper and a pre-drive, then a diode ladder filter "
            "whose cutoff follows the filter and accent envelopes, a sub compensation tap, a RAT-style clipper with "
            "wavefolder, a FIR decimator, an optional output high-pass, a DC blocker, the amplitude envelope and "
            "the kick sidechain.",
            "Un oscillatore a dente di sega con sub alimenta uno shaper quadro tanh e un pre-drive, poi un filtro "
            "a scala di diodi il cui taglio segue gli inviluppi di filtro e accento, una presa di compensazione "
            "del sub, un clipper stile RAT con wavefolder, un decimatore FIR, un passa-alto opzionale, un blocco "
            "DC, l'inviluppo di ampiezza e il sidechain del kick."),
        "band_osc": T("OSCILLATOR (OVERSAMPLED)", "OSCILLATORE (SOVRACAMPIONATO)"),
        "band_filter": T("FILTER AND SHAPER", "FILTRO E SHAPER"), "band_shape": T("OUTPUT PATH", "PERCORSO DI USCITA"),
        "band_out": T("CHANNEL", "CANALE"),
        "note": T("NOTE + FLAGS", "NOTA + FLAG"), "note_2": "slide, accent", "note_3": T("octave +-12", "ottava +-12"),
        "osc": "SAW + SUB", "osc_2": T("polyBLEP saw", "saw polyBLEP"), "osc_3": T("sub at f/2", "sub a f/2"),
        "sqr": T("SQUARE SHAPER", "SHAPER QUADRO"),
        "sqr_2": f"tanh((saw+{n(v('b_sqr_shape', 0))})*{n(v('b_sqr_shape', 1))})",
        "sqr_3": f"ADAA, HPF {n(v('b_sqr_hp'))} Hz",
        "pre": "PRE-DRIVE", "pre_2": "1 + 1.1*acc + 0.25*res",
        "ladder": T("DIODE LADDER", "SCALA DI DIODI"), "ladder_2": T("cutoff from envelopes", "taglio dagli inviluppi"),
        "ladder_3": f"k = {n(v('b_k', 0))}*res + {n(v('b_k', 1))}*acc",
        "subc": T("SUB COMPENSATION", "COMPENSAZIONE SUB"), "subc_2": T(f"adds LP {n(v('b_sub_lp'))} Hz tap",
                                                                        f"somma presa LP {n(v('b_sub_lp'))} Hz"),
        "rat": T("RAT CLIP + FOLD", "CLIP RAT + FOLD"), "rat_2": "tanh, bias, wavefolder",
        "rat_3": T("oversampled path", "sovracampionato"),
        "fir": T("FIR DECIMATOR", "DECIMATORE FIR"), "fir_2": T(f"{n(v('b_fir_taps'))} taps, 4x to 1x", f"{n(v('b_fir_taps'))} tap, da 4x a 1x"),
        "fir_3": f"fc {khz(v('b_fir_fc'))}",
        "hpf": T("OUTPUT HPF", "HPF DI USCITA"), "hpf_2": f"ACID: {n(v('bass2_hp'))} Hz",
        "dcb": T("DC BLOCKER", "BLOCCO DC"), "dcb_2": f"{n(v('b_dc_hz'))} Hz",
        "amp": T("AMP ENVELOPE", "INVILUPPO AMP"), "amp_2": f"tau {n(v('b_amp_tau', 1))}*decay s",
        "amp_3": T(f"floor {n(v('b_amp_tau', 0) * 1000)} ms", f"minimo {n(v('b_amp_tau', 0) * 1000)} ms"),
        "duck": T("KICK SIDECHAIN", "SIDECHAIN DEL KICK"), "duck_2": "SC BASS1 / SC BASS2",
        "strip": T("CHANNEL STRIP", "CANALE"), "strip_2": "BASS / ACID",
    }

    # ----------------------------------------------------------------- sequencer
    seq = {
        "title": T("Sequencer and pattern structure", "Struttura di sequencer e pattern"),
        "desc": T(
            "The clock gives sixteenth-note steps; each channel indexes its own pattern with the global step "
            "modulo its length, applies swing, micro-timing, probability and velocity, and queues sample-accurate "
            "events for the voice bank, the optional MIDI output and the sampler clock.",
            "Il clock produce step di sedicesimi; ogni canale indicizza il proprio pattern con lo step globale "
            "modulo la sua lunghezza, applica swing, micro-timing, probabilità e velocity, e mette in coda "
            "eventi al campione per il banco voci, l'uscita MIDI opzionale e il clock dei sampler."),
        "band_clock": T("CLOCK AND POSITION", "CLOCK E POSIZIONE"),
        "band_gates": T("PER-STEP DECISIONS", "DECISIONI PER STEP"),
        "band_target": T("DESTINATIONS", "DESTINAZIONI"),
        "clock": "CLOCK", "clock_2": T("host PPQ or internal", "PPQ host o interno"),
        "clock_3": T("1 step = 0.25 beat", "1 step = 0.25 beat"),
        "grid": T("SWING GRID", "GRIGLIA SWING"), "grid_2": T("odd steps delayed", "step dispari ritardati"),
        "grid_3": T("pair = 0.5 beat", "coppia = 0.5 beat"),
        "step": T("CHANNEL STEP", "STEP DEL CANALE"), "step_2": "G mod LEN", "step_3": T("LEN = 1..64", "LEN = 1..64"),
        "data": T("STEP DATA", "DATI DELLO STEP"), "data_2": T("on, velocity, prob.", "on, velocity, prob."),
        "data_3": T("micro, 303 flags", "micro, flag 303"),
        "prob": T("PROBABILITY", "PROBABILITÀ"), "prob_2": T("random < prob %", "random < prob %"),
        "vel": "VELOCITY", "vel_2": T("humanise +-15 %", "humanize +-15 %"),
        "vel_3": T(f"303 accent +{n(v('accent_vel'))}", f"accent 303 +{n(v('accent_vel'))}"),
        "micro": "MICRO-TIMING", "micro_2": T("-50..+50 % of a step", "-50..+50 % di uno step"),
        "micro_3": T("= +-0.125 beat", "= +-0.125 beat"),
        "queue": T("EVENT QUEUE", "CODA EVENTI"), "queue_2": T("sorted by sample", "ordinata al campione"),
        "queue_3": T("splits sub-blocks", "divide i sotto-blocchi"),
        "voice": T("VOICE BANK", "BANCO VOCI"), "voice_2": T("6 drums + 2 x 303", "6 drum + 2 x 303"),
        "midiout": "MIDI OUT", "midiout_2": T("optional", "opzionale"),
        "chaos": T("SAMPLER CLOCK", "CLOCK SAMPLER"), "chaos_2": T("G mod 16 from ch. 1", "G mod 16 dal can. 1"),
        "chaos_3": T("pads A and B", "pad A e B"),
        "scenes": T("SCENES, FILL, AUTO", "SCENE, FILL, AUTO"), "scenes_2": T("rewrite patterns", "riscrivono i pattern"),
        "scenes_3": T("at bar or QNT bounds", "a battuta o limite QNT"),
    }

    la, lb = 16, 12
    span = lcm(la, lb)
    poly = {
        "title": T("Polyrhythm: two pattern lengths on one grid", "Poliritmo: due lunghezze di pattern su una griglia"),
        "desc": T(
            f"A {la}-step pattern and a {lb}-step pattern share the sixteenth-note grid and realign every "
            f"{span} steps. Illustration of the modulo indexing, not a preset.",
            f"Un pattern da {la} step e uno da {lb} step condividono la griglia dei sedicesimi e si riallineano ogni "
            f"{span} step. Illustrazione dell'indicizzazione modulo, non un preset."),
        "row_a": "LEN {n}", "row_b": "LEN {n}",
        "axis": T("sixteenth-note grid, one cell per step; dark cells are step 1 of each pattern",
                  "griglia di sedicesimi, una cella per step; le celle scure sono lo step 1 di ogni pattern"),
        "bar": T("bar {n}", "battuta {n}"),
        "note": T("Both patterns restart together after {span} steps (" + str(span // 16) + " bars).",
                  "I due pattern ripartono insieme dopo {span} step (" + str(span // 16) + " battute)."),
    }

    wash = {
        "title": T("DJ wash filter: cutoff against control position", "Filtro DJ wash: taglio in funzione della posizione"),
        "desc": T(
            "Cutoff frequency on a logarithmic axis against the DJ filter control from -1 to +1: a low-pass falls "
            f"from {n(v('wash_lp_top', 0))} Hz to {n(v('wash_lp_top', 1))} Hz on the negative side, a high-pass "
            f"rises from {n(v('wash_hp', 0))} Hz to {n(v('wash_hp', 0) * v('wash_hp', 1))} Hz on the positive side, "
            "with a bypass zone around the centre.",
            "Frequenza di taglio su asse logaritmico in funzione del controllo DJ filter da -1 a +1: un passa-basso "
            f"scende da {n(v('wash_lp_top', 0))} Hz a {n(v('wash_lp_top', 1))} Hz sul lato negativo, un passa-alto "
            f"sale da {n(v('wash_hp', 0))} Hz a {n(v('wash_hp', 0) * v('wash_hp', 1))} Hz sul lato positivo, "
            "con una zona di bypass al centro."),
        "bypass": "BYPASS",
        "lp_end": f"{n(v('wash_lp_top', 1))} Hz",
        "hp_end": f"{n(round(v('wash_hp', 0) * v('wash_hp', 1)))} Hz",
        "xaxis": T("DJ filter control (dj_filter)", "controllo DJ filter (dj_filter)"),
        "yaxis": T("cutoff", "frequenza di taglio"),
        "lp_label": "LP", "hp_label": "HP",
    }

    drive = {
        "title": T("Drive laws: pre-shaper gain against knob position", "Leggi di drive: guadagno pre-shaper in funzione della manopola"),
        "desc": T(
            "Gain applied before the saturator, 20 log10(1 + s a) in dB, for the three drive laws shown by the host: "
            "master drive (s = 7.5), perc1 drive (s = 5) and kick drive (s = 11).",
            "Guadagno applicato prima del saturatore, 20 log10(1 + s a) in dB, per le tre leggi di drive mostrate "
            "dall'host: drive master (s = 7.5), drive perc1 (s = 5) e drive kick (s = 11)."),
        "xaxis": T("knob position a (0..1)", "posizione manopola a (0..1)"),
        "yaxis": T("pre-shaper gain", "guadagno pre-shaper"),
    }

    # slopes grouped from ParamText kinds
    slopes: dict[float, str] = {}
    for pid, (kind, slope, _dec) in data["kinds"].items():
        if kind == "Drive" and slope not in slopes:
            slopes[slope] = pid
    drive_names = {"master_drive": "MASTER", "perc1_drive": "PERC1", "kick_drive": "KICK"}
    slope_list = sorted(((drive_names.get(pid, pid), s) for s, pid in slopes.items()), key=lambda x: x[1])

    sfx = f"-{lang}.svg"
    return {
        "signal-flow" + sfx: md.signal_flow(sig),
        "kick-voice" + sfx: md.kick_voice(kick),
        "acid-voice" + sfx: md.acid_voice(acid),
        "sequencer" + sfx: md.sequencer(seq),
        "polyrhythm" + sfx: md.polyrhythm(poly, (la, lb), span),
        "dj-wash" + sfx: md.dj_wash_curve(wash, v("wash_lp_top", 0), v("wash_lp_top", 1), v("wash_hp", 0),
                                         v("wash_hp", 1), v("wash_bypass")),
        "drive-laws" + sfx: md.drive_curves(drive, slope_list),
    }
