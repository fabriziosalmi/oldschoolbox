#!/usr/bin/env python3
"""Deterministic SVG diagram engine for the OldSchoolBox manuals.

Pure standard library, no network, no timestamps: the same input always gives
byte-identical output, so `git diff --exit-code docs/manual/` stays a valid CI gate.

The engine knows only geometry (boxes on a grid, orthogonal arrows, plots). Every
number that appears in a diagram label is passed in by scripts/generate_manuals.py,
which reads it from the C++ sources; nothing in this file describes the DSP.
"""

from __future__ import annotations

import html
import math

FONT = "'Helvetica Neue', Helvetica, Arial, 'Liberation Sans', 'DejaVu Sans', sans-serif"
INK = "#18181b"
MUTED = "#52525b"
RULE = "#a1a1aa"
TEAL = "#0f766e"
DARK = "#111318"

# Box tints. Meaning is also carried by the text, never by colour alone.
FILLS = {
    "voice": ("#f4f5f7", "#3f3f46"),
    "strip": ("#ffffff", "#3f3f46"),
    "master": ("#ecfdf5", TEAL),
    "sampler": ("#fff7ed", "#9a3412"),
    "io": ("#e4e4e7", DARK),
    "fx": ("#eff6ff", "#1d4ed8"),
    "note": ("#ffffff", RULE),
}

CHAR_W = 0.60  # conservative average glyph width in em, so a wider fallback font still fits


def _n(x: float) -> str:
    """Compact, deterministic number formatting for SVG coordinates."""
    s = f"{x:.1f}"
    if s.endswith(".0"):
        s = s[:-2]
    return "0" if s == "-0" else s


class Svg:
    def __init__(self, width: int, height: int, title: str, desc: str, font_size: float = 12.5):
        self.w = width
        self.h = height
        self.title = title
        self.desc = desc
        self.fs = font_size
        self.parts: list[str] = []
        self.boxes: dict[str, tuple[float, float, float, float]] = {}

    # -- primitives ---------------------------------------------------------
    def text(self, x: float, y: float, s: str, size: float | None = None, weight: str = "normal",
             anchor: str = "start", fill: str = INK, spacing: float = 0.0) -> None:
        size = size or self.fs
        extra = f' letter-spacing="{_n(spacing)}"' if spacing else ""
        self.parts.append(
            f'<text x="{_n(x)}" y="{_n(y)}" font-size="{_n(size)}" font-weight="{weight}" '
            f'text-anchor="{anchor}" fill="{fill}"{extra}>{html.escape(s, quote=False)}</text>'
        )

    def rect(self, x: float, y: float, w: float, h: float, fill: str, stroke: str, sw: float = 1.0,
             rx: float = 4.0, dash: str = "") -> None:
        d = f' stroke-dasharray="{dash}"' if dash else ""
        self.parts.append(
            f'<rect x="{_n(x)}" y="{_n(y)}" width="{_n(w)}" height="{_n(h)}" rx="{_n(rx)}" '
            f'fill="{fill}" stroke="{stroke}" stroke-width="{_n(sw)}"{d}/>'
        )

    def line(self, x1: float, y1: float, x2: float, y2: float, stroke: str = RULE, sw: float = 1.0,
             dash: str = "") -> None:
        d = f' stroke-dasharray="{dash}"' if dash else ""
        self.parts.append(
            f'<line x1="{_n(x1)}" y1="{_n(y1)}" x2="{_n(x2)}" y2="{_n(y2)}" stroke="{stroke}" '
            f'stroke-width="{_n(sw)}"{d}/>'
        )

    def polyline(self, pts: list[tuple[float, float]], stroke: str, sw: float = 1.6, dash: str = "",
                 arrow: bool = False) -> None:
        d = f' stroke-dasharray="{dash}"' if dash else ""
        m = ' marker-end="url(#ah)"' if arrow else ""
        p = " ".join(f"{_n(x)},{_n(y)}" for x, y in pts)
        self.parts.append(
            f'<polyline points="{p}" fill="none" stroke="{stroke}" stroke-width="{_n(sw)}" '
            f'stroke-linejoin="round"{d}{m}/>'
        )

    # -- boxes and arrows ---------------------------------------------------
    def box(self, key: str, x: float, y: float, w: float, h: float, lines: list[str], kind: str = "strip",
            bold_first: bool = True, dash: str = "") -> None:
        fill, stroke = FILLS[kind]
        self.rect(x, y, w, h, fill, stroke, 1.2, dash=dash)
        lh = self.fs * 1.28
        top = y + (h - lh * len(lines)) / 2 + self.fs * 0.92
        for i, line in enumerate(lines):
            need = len(line) * self.fs * CHAR_W
            if need > w - 8:
                raise ValueError(f"diagram text does not fit its box ({need:.0f} > {w - 8:.0f}px): {line!r}")
            self.text(x + w / 2, top + i * lh, line, anchor="middle",
                      weight="bold" if (bold_first and i == 0) else "normal")
        self.boxes[key] = (x, y, w, h)

    def _anchor(self, key: str, side: str, off: float = 0.0) -> tuple[float, float]:
        x, y, w, h = self.boxes[key]
        if side == "r":
            return (x + w, y + h / 2 + off)
        if side == "l":
            return (x, y + h / 2 + off)
        if side == "t":
            return (x + w / 2 + off, y)
        return (x + w / 2 + off, y + h)

    def arrow(self, a: str, b: str, sides: tuple[str, str], via: list[tuple[float, float]] | None = None,
              dash: str = "", aoff: float = 0.0, boff: float = 0.0, stroke: str = DARK) -> None:
        p0 = self._anchor(a, sides[0], aoff)
        p1 = self._anchor(b, sides[1], boff)
        pts = [p0] + (via or []) + [p1]
        self.polyline(pts, stroke, 1.6, dash, arrow=True)

    # -- output -------------------------------------------------------------
    def render(self) -> str:
        head = (
            f'<svg xmlns="http://www.w3.org/2000/svg" width="{self.w}" height="{self.h}" '
            f'viewBox="0 0 {self.w} {self.h}" role="img" font-family="{FONT}">\n'
            f"<title>{html.escape(self.title, quote=False)}</title>\n"
            f"<desc>{html.escape(self.desc, quote=False)}</desc>\n"
            '<defs><marker id="ah" viewBox="0 0 10 10" refX="9" refY="5" markerWidth="7" markerHeight="7" '
            f'orient="auto-start-reverse"><path d="M 0 0 L 10 5 L 0 10 z" fill="{DARK}"/></marker></defs>\n'
            f'<rect width="{self.w}" height="{self.h}" fill="#ffffff"/>\n'
        )
        return head + "\n".join(self.parts) + "\n</svg>\n"


# ---------------------------------------------------------------------------
# Grid helper
# ---------------------------------------------------------------------------
class Grid:
    """Places boxes on a fixed column/row grid and returns pixel rectangles."""

    def __init__(self, cols: int, rows: int, width: int, margin: int = 20, box_h: int = 58,
                 row_pitch: int = 104, top: int = 46):
        self.cols = cols
        self.margin = margin
        self.box_h = box_h
        self.row_pitch = row_pitch
        self.top = top
        gap = 26
        self.gap = gap
        self.col_w = (width - 2 * margin - gap * (cols - 1)) / cols
        self.width = width
        self.height = top + rows * row_pitch + 4

    def rect(self, col: int, row: int, span: int = 1) -> tuple[float, float, float, float]:
        x = self.margin + col * (self.col_w + self.gap)
        w = span * self.col_w + (span - 1) * self.gap
        y = self.top + row * self.row_pitch
        return (x, y, w, self.box_h)


def place(svg: Svg, grid: Grid, key: str, col: int, row: int, lines: list[str], kind: str = "strip",
          span: int = 1, dash: str = "") -> None:
    x, y, w, h = grid.rect(col, row, span)
    svg.box(key, x, y, w, h, lines, kind, dash=dash)


def band(svg: Svg, grid: Grid, row: int, label: str, rows: int = 1) -> None:
    y = grid.top + row * grid.row_pitch - 22
    h = rows * grid.row_pitch - 6
    svg.rect(8, y, grid.width - 16, h, "#fafafa", "#e4e4e7", 1.0, rx=6)
    svg.text(16, y + 13, label, size=10.5, weight="bold", fill=MUTED, spacing=0.6)


# ---------------------------------------------------------------------------
# Diagram builders. All labels arrive through `L`, a dict of strings per language.
# ---------------------------------------------------------------------------
def signal_flow(L: dict[str, str]) -> str:
    g = Grid(5, 5, 840)
    s = Svg(g.width, g.height, L["title"], L["desc"])
    band(s, g, 0, L["band_channel"])
    band(s, g, 1, L["band_sum"])
    band(s, g, 2, L["band_master1"])
    band(s, g, 3, L["band_master2"])
    band(s, g, 4, L["band_master3"])

    place(s, g, "voices", 0, 0, [L["voices"], L["voices_2"]], "voice")
    place(s, g, "volpan", 1, 0, [L["volpan"], L["volpan_2"]], "strip")
    place(s, g, "fold", 2, 0, [L["fold"], L["fold_2"], L["fold_3"]], "strip")
    place(s, g, "insert", 3, 0, [L["insert"], L["insert_2"]], "fx")
    place(s, g, "aux", 4, 0, [L["aux"], L["aux_2"]], "io", dash="5 3")
    s.arrow("voices", "volpan", ("r", "l"))
    s.arrow("volpan", "fold", ("r", "l"))
    s.arrow("fold", "insert", ("r", "l"))
    s.arrow("insert", "aux", ("r", "l"), dash="5 3")

    place(s, g, "samplers", 2, 1, [L["samplers"], L["samplers_2"], L["samplers_3"]], "sampler")
    place(s, g, "main", 3, 1, [L["main"], L["main_2"]], "io")
    place(s, g, "drive", 4, 1, [L["drive"], L["drive_2"]], "master")
    s.arrow("insert", "main", ("b", "t"))
    s.arrow("samplers", "main", ("r", "l"))
    s.arrow("main", "drive", ("r", "l"))

    # row 2 runs right to left
    place(s, g, "spiral", 4, 2, [L["spiral"], L["spiral_2"]], "master")
    place(s, g, "delay", 3, 2, [L["delay"], L["delay_2"]], "master")
    place(s, g, "reverb", 2, 2, [L["reverb"], L["reverb_2"]], "master")
    place(s, g, "dc", 1, 2, [L["dc"], L["dc_2"]], "master")
    place(s, g, "glue", 0, 2, [L["glue"], L["glue_2"]], "master")
    s.arrow("drive", "spiral", ("b", "t"), aoff=-30, boff=-30)
    s.arrow("spiral", "delay", ("l", "r"))
    s.arrow("delay", "reverb", ("l", "r"))
    s.arrow("reverb", "dc", ("l", "r"))
    s.arrow("dc", "glue", ("l", "r"))
    # spiral send (dashed), routed through the gap between rows 1 and 2
    sx, sy, sw, sh = s.boxes["samplers"]
    gap_y = sy + sh + (g.row_pitch - g.box_h) / 2 + 8
    px, py, pw, ph = s.boxes["spiral"]
    s.polyline([(sx + 30, sy + sh), (sx + 30, gap_y), (px + pw / 2 + 30, gap_y), (px + pw / 2 + 30, py)],
               DARK, 1.4, "5 3", arrow=True)
    s.text(sx + 38, gap_y - 4, L["spiral_send"], size=10.5, fill=MUTED)

    # row 3 runs left to right
    place(s, g, "mono", 0, 3, [L["mono"], L["mono_2"]], "master")
    place(s, g, "tight", 1, 3, [L["tight"], L["tight_2"]], "master")
    place(s, g, "xy", 2, 3, [L["xy"], L["xy_2"]], "master")
    place(s, g, "iso", 3, 3, [L["iso"], L["iso_2"]], "master")
    place(s, g, "wash", 4, 3, [L["wash"], L["wash_2"]], "master")
    s.arrow("glue", "mono", ("b", "t"), aoff=55, boff=55)
    s.arrow("mono", "tight", ("r", "l"))
    s.arrow("tight", "xy", ("r", "l"))
    s.arrow("xy", "iso", ("r", "l"))
    s.arrow("iso", "wash", ("r", "l"))

    # row 4 runs right to left
    place(s, g, "kill", 4, 4, [L["kill"], L["kill_2"]], "master")
    place(s, g, "mvol", 3, 4, [L["mvol"], L["mvol_2"]], "master")
    place(s, g, "limiter", 2, 4, [L["limiter"], L["limiter_2"], L["limiter_3"]], "master")
    place(s, g, "out", 1, 4, [L["out"], L["out_2"]], "io")
    place(s, g, "meters", 0, 4, [L["meters"], L["meters_2"]], "note", dash="5 3")
    s.arrow("wash", "kill", ("b", "t"))
    s.arrow("kill", "mvol", ("l", "r"))
    s.arrow("mvol", "limiter", ("l", "r"))
    s.arrow("limiter", "out", ("l", "r"))
    s.arrow("out", "meters", ("l", "r"), dash="5 3")
    return s.render()


def kick_voice(L: dict[str, str]) -> str:
    g = Grid(4, 3, 840, row_pitch=112)
    s = Svg(g.width, g.height, L["title"], L["desc"])
    band(s, g, 0, L["band_pitch"])
    band(s, g, 1, L["band_body"])
    band(s, g, 2, L["band_out"])

    place(s, g, "trig", 0, 0, [L["trig"], L["trig_2"]], "io")
    place(s, g, "pitch", 1, 0, [L["pitch"], L["pitch_2"], L["pitch_3"]], "voice")
    place(s, g, "osc", 2, 0, [L["osc"], L["osc_2"], L["osc_3"]], "voice")
    place(s, g, "split", 3, 0, [L["split"], L["split_2"], L["split_3"]], "voice")
    s.arrow("trig", "pitch", ("r", "l"))
    s.arrow("pitch", "osc", ("r", "l"))
    s.arrow("osc", "split", ("r", "l"))

    # row 1 runs right to left; the mix box spans the two left columns
    place(s, g, "deci", 3, 1, [L["deci"], L["deci_2"]], "voice")
    place(s, g, "body", 2, 1, [L["body"], L["body_2"]], "voice")
    place(s, g, "mix", 0, 1, [L["mix"], L["mix_2"], L["mix_3"]], "strip", span=2)
    s.arrow("split", "deci", ("b", "t"))
    s.arrow("deci", "body", ("l", "r"))
    s.arrow("body", "mix", ("l", "r"))

    # row 2 runs left to right
    place(s, g, "rumble", 0, 2, [L["rumble"], L["rumble_2"], L["rumble_3"]], "voice")
    place(s, g, "dcb", 1, 2, [L["dcb"], L["dcb_2"]], "voice")
    place(s, g, "lpf", 2, 2, [L["lpf"], L["lpf_2"]], "voice")
    place(s, g, "ceil", 3, 2, [L["ceil"], L["ceil_2"], L["ceil_3"]], "io")
    half = (g.col_w + g.gap) / 2
    s.arrow("mix", "rumble", ("b", "t"), aoff=-half + 50, boff=50)
    s.arrow("rumble", "dcb", ("r", "l"))
    s.arrow("dcb", "lpf", ("r", "l"))
    s.arrow("lpf", "ceil", ("r", "l"))
    return s.render()


def acid_voice(L: dict[str, str]) -> str:
    g = Grid(4, 4, 840, row_pitch=112)
    s = Svg(g.width, g.height, L["title"], L["desc"])
    band(s, g, 0, L["band_osc"])
    band(s, g, 1, L["band_filter"])
    band(s, g, 2, L["band_shape"])
    band(s, g, 3, L["band_out"])

    place(s, g, "note", 0, 0, [L["note"], L["note_2"], L["note_3"]], "io")
    place(s, g, "osc", 1, 0, [L["osc"], L["osc_2"], L["osc_3"]], "voice")
    place(s, g, "sqr", 2, 0, [L["sqr"], L["sqr_2"], L["sqr_3"]], "voice")
    place(s, g, "pre", 3, 0, [L["pre"], L["pre_2"]], "voice")
    s.arrow("note", "osc", ("r", "l"))
    s.arrow("osc", "sqr", ("r", "l"))
    s.arrow("sqr", "pre", ("r", "l"))

    # row 1 runs right to left
    place(s, g, "ladder", 3, 1, [L["ladder"], L["ladder_2"], L["ladder_3"]], "voice")
    place(s, g, "subc", 2, 1, [L["subc"], L["subc_2"]], "voice")
    place(s, g, "rat", 1, 1, [L["rat"], L["rat_2"], L["rat_3"]], "voice")
    place(s, g, "fir", 0, 1, [L["fir"], L["fir_2"], L["fir_3"]], "voice")
    s.arrow("pre", "ladder", ("b", "t"))
    s.arrow("ladder", "subc", ("l", "r"))
    s.arrow("subc", "rat", ("l", "r"))
    s.arrow("rat", "fir", ("l", "r"))

    # row 2 runs left to right
    place(s, g, "hpf", 0, 2, [L["hpf"], L["hpf_2"]], "voice")
    place(s, g, "dcb", 1, 2, [L["dcb"], L["dcb_2"]], "voice")
    place(s, g, "amp", 2, 2, [L["amp"], L["amp_2"], L["amp_3"]], "voice")
    place(s, g, "duck", 3, 2, [L["duck"], L["duck_2"]], "strip")
    s.arrow("fir", "hpf", ("b", "t"), aoff=55, boff=55)
    s.arrow("hpf", "dcb", ("r", "l"))
    s.arrow("dcb", "amp", ("r", "l"))
    s.arrow("amp", "duck", ("r", "l"))

    place(s, g, "strip", 3, 3, [L["strip"], L["strip_2"]], "io")
    s.arrow("duck", "strip", ("b", "t"))
    return s.render()


def sequencer(L: dict[str, str]) -> str:
    g = Grid(4, 3, 840, row_pitch=112)
    s = Svg(g.width, g.height, L["title"], L["desc"])
    band(s, g, 0, L["band_clock"])
    band(s, g, 1, L["band_gates"])
    band(s, g, 2, L["band_target"])

    place(s, g, "clock", 0, 0, [L["clock"], L["clock_2"], L["clock_3"]], "io")
    place(s, g, "grid", 1, 0, [L["grid"], L["grid_2"], L["grid_3"]], "strip")
    place(s, g, "step", 2, 0, [L["step"], L["step_2"], L["step_3"]], "strip")
    place(s, g, "data", 3, 0, [L["data"], L["data_2"], L["data_3"]], "strip")
    s.arrow("clock", "grid", ("r", "l"))
    s.arrow("grid", "step", ("r", "l"))
    s.arrow("step", "data", ("r", "l"))

    # row 1 runs right to left
    place(s, g, "prob", 3, 1, [L["prob"], L["prob_2"]], "fx")
    place(s, g, "vel", 2, 1, [L["vel"], L["vel_2"], L["vel_3"]], "fx")
    place(s, g, "micro", 1, 1, [L["micro"], L["micro_2"], L["micro_3"]], "fx")
    place(s, g, "queue", 0, 1, [L["queue"], L["queue_2"], L["queue_3"]], "fx")
    s.arrow("data", "prob", ("b", "t"))
    s.arrow("prob", "vel", ("l", "r"))
    s.arrow("vel", "micro", ("l", "r"))
    s.arrow("micro", "queue", ("l", "r"))

    place(s, g, "voice", 0, 2, [L["voice"], L["voice_2"]], "voice")
    place(s, g, "midiout", 1, 2, [L["midiout"], L["midiout_2"]], "io")
    place(s, g, "chaos", 2, 2, [L["chaos"], L["chaos_2"], L["chaos_3"]], "sampler")
    place(s, g, "scenes", 3, 2, [L["scenes"], L["scenes_2"], L["scenes_3"]], "note", dash="5 3")
    s.arrow("queue", "voice", ("b", "t"))
    s.arrow("queue", "midiout", ("b", "t"), via=[(s.boxes["queue"][0] + s.boxes["queue"][2] / 2 + 40,
                                                  s.boxes["queue"][1] + s.boxes["queue"][3] + 22),
                                                 (s.boxes["midiout"][0] + s.boxes["midiout"][2] / 2,
                                                  s.boxes["queue"][1] + s.boxes["queue"][3] + 22)],
            aoff=40)
    s.arrow("queue", "chaos", ("b", "t"), via=[(s.boxes["queue"][0] + s.boxes["queue"][2] / 2 + 70,
                                                s.boxes["queue"][1] + s.boxes["queue"][3] + 14),
                                               (s.boxes["chaos"][0] + s.boxes["chaos"][2] / 2,
                                                s.boxes["queue"][1] + s.boxes["queue"][3] + 14)],
            aoff=70)
    return s.render()


def polyrhythm(L: dict[str, str], lengths: tuple[int, int], span: int) -> str:
    """Pattern lengths drawn against the shared 16th-note grid (illustration, not a preset)."""
    w, left, top, cell = 840, 150, 56, 12.0
    rows = [(L["row_a"].format(n=lengths[0]), lengths[0]), (L["row_b"].format(n=lengths[1]), lengths[1])]
    h = top + 40 + 62 * len(rows) + 40
    s = Svg(w, h, L["title"], L["desc"])
    s.text(left, 24, L["axis"], size=11, fill=MUTED, weight="bold")
    for i in range(span):
        x = left + i * cell
        if i % 16 == 0:
            s.line(x, 32, x, h - 34, stroke=DARK, sw=1.2)
            s.text(x + 2, 44, L["bar"].format(n=i // 16 + 1), size=10.5, fill=MUTED)
        elif i % 4 == 0:
            s.line(x, 48, x, h - 38, stroke="#d4d4d8", sw=0.8)
    s.line(left + span * cell, 32, left + span * cell, h - 34, stroke=DARK, sw=1.2)
    for r, (label, n) in enumerate(rows):
        y = top + 28 + r * 62
        s.text(14, y + 14, label, size=12, weight="bold")
        for i in range(span):
            x = left + i * cell
            start = (i % n == 0)
            s.rect(x + 1, y, cell - 2, 24, "#0f766e" if start else "#e4e4e7", "#52525b" if start else "#a1a1aa",
                   0.8, rx=2)
    y_note = h - 14
    s.text(left, y_note, L["note"].format(span=span), size=11, fill=MUTED)
    return s.render()


def _log_y(f: float, lo: float, hi: float, y0: float, y1: float) -> float:
    return y1 - (math.log10(f) - math.log10(lo)) / (math.log10(hi) - math.log10(lo)) * (y1 - y0)


def dj_wash_curve(L: dict[str, str], lp_top: float, lp_end: float, hp_start: float, hp_gain: float,
                  bypass: float) -> str:
    """Cutoff versus control position. lp_top/lp_end in Hz, hp_start in Hz, hp_gain is the ratio 215."""
    w, h = 840, 420
    x0, x1, y0, y1 = 90, 800, 40, 350
    s = Svg(w, h, L["title"], L["desc"])
    lo, hi = 20.0, 20000.0

    def px(a: float) -> float:
        return x0 + (a + 1.0) / 2.0 * (x1 - x0)

    for f, lab in ((20, "20 Hz"), (100, "100 Hz"), (1000, "1 kHz"), (10000, "10 kHz"), (20000, "20 kHz")):
        y = _log_y(f, lo, hi, y0, y1)
        s.line(x0, y, x1, y, stroke="#e4e4e7", sw=0.8)
        s.text(x0 - 8, y + 4, lab, size=11, anchor="end", fill=MUTED)
    for a in (-1.0, -0.5, 0.0, 0.5, 1.0):
        x = px(a)
        s.line(x, y0, x, y1, stroke="#e4e4e7", sw=0.8)
        s.text(x, y1 + 18, f"{a:+.1f}".replace("+0.0", "0.0").replace("-0.0", "0.0"), size=11, anchor="middle",
               fill=MUTED)
    s.line(x0, y1, x1, y1, stroke=DARK, sw=1.2)
    s.line(x0, y0, x0, y1, stroke=DARK, sw=1.2)
    # bypass band
    s.rect(px(-bypass), y0, px(bypass) - px(-bypass), y1 - y0, "#fee2e2", "#fca5a5", 0.6, rx=0)
    s.text(px(0), y0 - 8, L["bypass"], size=11, anchor="middle", fill="#991b1b", weight="bold")
    lp, hp = [], []
    steps = 100
    for i in range(steps + 1):
        t = i / steps
        a = -1.0 + t * (1.0 - bypass)
        f = lp_top * math.pow(lp_end / lp_top, abs(a))
        lp.append((px(a), _log_y(f, lo, hi, y0, y1)))
        a2 = bypass + t * (1.0 - bypass)
        f2 = hp_start * math.pow(hp_gain, a2)
        hp.append((px(a2), _log_y(f2, lo, hi, y0, y1)))
    s.polyline(lp, TEAL, 2.4)
    s.polyline(hp, "#1d4ed8", 2.4, dash="7 4")
    s.text(px(-0.98), lp[0][1] + 20, L["lp_end"], size=11.5, fill=TEAL, weight="bold")
    s.text(px(0.98), hp[-1][1] - 8, L["hp_end"], size=11.5, anchor="end", fill="#1d4ed8", weight="bold")
    s.text((x0 + x1) / 2, y1 + 40, L["xaxis"], size=12, anchor="middle")
    s.text(14, 24, L["yaxis"], size=12)
    s.text(px(-0.5), _log_y(2500, lo, hi, y0, y1), L["lp_label"], size=12, anchor="middle", fill=TEAL, weight="bold")
    s.text(px(0.5), _log_y(150, lo, hi, y0, y1), L["hp_label"], size=12, anchor="middle", fill="#1d4ed8",
           weight="bold")
    return s.render()


def drive_curves(L: dict[str, str], slopes: list[tuple[str, float]]) -> str:
    """Pre-shaper gain in dB against the knob position for each drive law (1 + slope * a)."""
    w, h = 840, 400
    x0, x1, y0, y1 = 80, 800, 30, 330
    ymax = 24.0
    s = Svg(w, h, L["title"], L["desc"])

    def px(a: float) -> float:
        return x0 + a * (x1 - x0)

    def py(db: float) -> float:
        return y1 - db / ymax * (y1 - y0)

    for db in (0, 6, 12, 18, 24):
        s.line(x0, py(db), x1, py(db), stroke="#e4e4e7", sw=0.8)
        s.text(x0 - 8, py(db) + 4, f"{db} dB", size=11, anchor="end", fill=MUTED)
    for a in (0.0, 0.25, 0.5, 0.75, 1.0):
        s.line(px(a), y0, px(a), y1, stroke="#e4e4e7", sw=0.8)
        s.text(px(a), y1 + 18, f"{a:.2f}", size=11, anchor="middle", fill=MUTED)
    s.line(x0, y1, x1, y1, stroke=DARK, sw=1.2)
    s.line(x0, y0, x0, y1, stroke=DARK, sw=1.2)
    styles = [(DARK, ""), (TEAL, "7 4"), ("#1d4ed8", "2 4")]
    for (name, slope), (col, dash) in zip(slopes, styles):
        pts = []
        for i in range(101):
            a = i / 100
            pts.append((px(a), py(20.0 * math.log10(1.0 + slope * a))))
        s.polyline(pts, col, 2.4, dash=dash)
        end_db = 20.0 * math.log10(1.0 + slope)
        s.text(x1 - 6, py(end_db) - 7, f"{name}: +{end_db:.1f} dB", size=11.5, anchor="end", fill=col, weight="bold")
    s.text((x0 + x1) / 2, y1 + 40, L["xaxis"], size=12, anchor="middle")
    s.text(14, 20, L["yaxis"], size=12)
    return s.render()
