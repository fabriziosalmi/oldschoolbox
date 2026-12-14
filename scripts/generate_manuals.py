#!/usr/bin/env python3
"""Procedural manual generator for OldSchoolBox MKII.

Single source of truth: the C++ sources. This script reads them and writes

  - docs/manual/OldSchoolBox-Manual-EN.md
  - docs/manual/OldSchoolBox-Manual-IT.md
  - docs/manual/diagrams/*.svg   (deterministic, written by scripts/manual_diagrams.py)
  - optionally PDFs (pandoc + Typst template) into --out-dir, so PDFs stay out of Git
    history and ship as GitHub Release assets.

Rules that keep the manual honest:

  * Tables and lists are extracted from the code (parameters, ranges, host text,
    presets, MIDI maps, banks, scales, themes, insert FX, ...).
  * Every number that appears in a formula is either captured from the code with a
    regular expression (the CONSTANTS table below) or guarded: `guard()` checks that the
    exact C++ expression still exists in the cited file. If the DSP changes, generation
    fails loudly with the name of the file and the expression, instead of silently
    producing a manual that describes the old behaviour.
  * Line numbers are never written into the manual, so editing a source file does not
    break the CI gate (`python3 scripts/generate_manuals.py && git diff --exit-code docs/manual/`)
    unless the documented behaviour really changed.

Content lives in scripts/manual_content.py, diagrams in scripts/manual_diagrams.py.
"""

from __future__ import annotations

import argparse
import math
import pathlib
import re
import subprocess
import sys
from dataclasses import dataclass

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))

import manual_content  # noqa: E402
import manual_diagrams  # noqa: E402

ROOT = pathlib.Path(__file__).resolve().parent.parent
MANUAL_DIR = ROOT / "docs" / "manual"
DIAGRAM_DIR = MANUAL_DIR / "diagrams"


class SourceDrift(RuntimeError):
    """The C++ source no longer contains something the manual documents."""


# ---------------------------------------------------------------------------
# Source access
# ---------------------------------------------------------------------------
_SRC: dict[str, str] = {}


def read_text(rel: str) -> str:
    if rel not in _SRC:
        _SRC[rel] = (ROOT / rel).read_text(encoding="utf-8")
    return _SRC[rel]


def _ws(s: str) -> str:
    return re.sub(r"\s+", " ", s)


def guard(rel: str, *snippets: str) -> None:
    """Fail unless every C++ snippet is still present (whitespace-insensitive) in `rel`."""
    text = _ws(read_text(rel))
    for snip in snippets:
        if _ws(snip) not in text:
            raise SourceDrift(f"{rel}: expected code not found: {snip!r}")


def guard_order(rel: str, tokens: list[str]) -> None:
    """Fail unless the tokens appear in this order in `rel` (documents processing order)."""
    text = read_text(rel)
    pos = -1
    for tok in tokens:
        nxt = text.find(tok, pos + 1)
        if nxt < 0:
            raise SourceDrift(f"{rel}: token not found after previous stage: {tok!r}")
        pos = nxt


NUM = r"(-?\d+(?:\.\d+)?)"


def grab(rel: str, pattern: str, groups: int = 1) -> tuple[float, ...]:
    m = re.search(pattern, read_text(rel), re.S)
    if not m:
        raise SourceDrift(f"{rel}: pattern not found: {pattern!r}")
    return tuple(float(m.group(i + 1)) for i in range(groups))


# Every numeric constant used in a formula, with the file and expression it comes from.
# (name, file, regex with NUM capture groups). One entry per quoted number.
PP = "src/PluginProcessor.cpp"
PT = "src/core/ParamText.h"
CONSTANTS: list[tuple[str, str, str, int]] = [
    # Channel strip (PluginProcessor.cpp, prepareToPlay and processBlock voice loop)
    ("xo_hz", PP, r"\bcrossoverAlpha\s*=.*?TWO_PI \* " + NUM, 1),
    ("xo_tight_hz", PP, r"tightCrossoverAlpha\s*=.*?TWO_PI \* " + NUM, 1),
    ("smooth_s", PP, r"paramSmoothAlpha\s*=.*?\(" + NUM + r" \* sampleRate\)", 1),
    ("ramp_s", PP, r"toggleRampStep\s*=.*?\(" + NUM + r" \* sampleRate\)", 1),
    # Master chain (PluginProcessor.cpp)
    ("master_dc_hz", PP, r"masterDcAlpha\s*=.*?TWO_PI \* " + NUM, 1),
    ("lr4_hz", PP, r"const double w0 = Dsp::TWO_PI \* " + NUM + r" / sampleRate;", 1),
    ("tight_hp_hz", PP, r"tightHpAlpha\s*=.*?TWO_PI \* " + NUM, 1),
    ("tight_wet", PP, r"const float wet = " + NUM + r"f \* smTight;", 1),
    ("rev_wet_hp_hz", PP, r"fxWetHpAlpha\s*=.*?TWO_PI \* " + NUM, 1),
    ("rev_tight_scale", PP, r"tightMode \? \(reverbSize \* " + NUM + r"f\)", 1),
    ("rev_damp_arg", PP, r"plateReverb\.setParams\(.*?, " + NUM + r"f\)", 1),
    ("del_hp_hz", PP, r"delHpAlpha\s*=.*?TWO_PI \* " + NUM, 1),
    ("del_lp_hz", PP, r"delLpAlpha\s*=.*?TWO_PI \* " + NUM, 1),
    ("del_glide_s", PP, r"delaySmoothCoeff\s*=.*?\(" + NUM + r" \* sampleRate\)", 1),
    ("del_throw_gate_s", PP, r"delayThrowAlpha\s*=.*?\(" + NUM + r" \* sampleRate\)", 1),
    ("del_tight_fb", PP, r"tightMode \? \(delayFb \* " + NUM + r"f\)", 1),
    ("del_throw_fb", PP, r"std::max\(baseDelayFb, " + NUM + r"f\)", 1),
    ("del_throw_mix", PP, r"std::max\(delayMix, " + NUM + r"f\)", 1),
    ("del_wet_gain", PP, r"smDelayMix \* fxDuckBuf\[i\] \* " + NUM + r"f", 1),
    ("del_sat", PP, r"fastTanh\(delLpL \* " + NUM + r"f\) \* " + NUM + r"f", 2),
    ("del_side", PP, r"wetSide = 0\.5f \* \(dL - dR\) \* " + NUM + r"f", 1),
    ("del_max_s", PP, r"delay\.size = std::max\(2, static_cast<int>\(std::ceil\(sampleRate \* " + NUM, 1),
    ("rev_wet_gain", PP, r"const float wetGain = " + NUM + r"f \* fxDuckBuf\[i\];", 1),
    ("rev_predelay_s", "src/core/PlateReverb.h", r"pdBase = std::max\(4, static_cast<int>\(std::round\(" + NUM + r" \* sampleRate\)\)\)", 1),
    ("kill_fade_s", PP, r"killFadeAlpha\s*=.*?\(" + NUM + r" \* sampleRate\)", 1),
    ("lim_thr", PP, r"masterLimiter\.setThreshold\(" + NUM + r"f\)", 1),
    ("lim_ceil", PP, r"masterLimiter\.setCeiling\(" + NUM + r"f\)", 1),
    ("lim_head_db", PP, r"masterLimiter\.setHeadroomDb\(" + NUM + r"f\)", 1),
    ("lim_ceil_range", "src/core/ParamLayout.cpp", r'MASTER_LIM_CEIL,\s*"Master Ceiling",\s*' + NUM + r"f,\s*" + NUM + r"f,\s*" + NUM + r"f,\s*" + NUM + r"f\)", 4),
    ("lim_trim_range", "src/core/ParamLayout.cpp", r'MASTER_LIM_TRIM,\s*"Master Lim Trim",\s*' + NUM + r"f,\s*" + NUM + r"f,\s*" + NUM + r"f,\s*" + NUM + r"f\)", 4),
    ("bpm_min", PP, r"baseBpm\s*=\s*std::clamp\(currentBpm\.load\(std::memory_order_relaxed\), " + NUM + r"f, " + NUM + r"f\)", 2),
    ("nudge_max", PP, r"std::clamp\(bpmNudgePercent\.load\(std::memory_order_relaxed\), " + NUM + r"f, " + NUM + r"f\)", 2),
    ("wash_lp_top", PP, r"\(" + NUM + r"f \* std::pow\(" + NUM + r"f / " + NUM + r"f, amt\)\)", 3),
    ("wash_hp", PP, r"\(" + NUM + r"f \* std::pow\(" + NUM + r"f, amt\)\)", 2),
    ("wash_k", PP, r"cachedDjK\s*=\s*" + NUM + r"f - " + NUM + r"f \* amt", 2),
    ("wash_mix", PP, r"cachedDjMix\s*=\s*std::clamp\(\(amt - 0\.008f\) \* " + NUM + r"f", 1),
    ("wash_bypass", PP, r"std::abs\(djTarget\) > " + NUM + r"f", 1),
    # Host text (ParamText.h)
    ("pt_wash_lp", PT, r"18000\.0 \* std::pow\(160\.0 / 18000\.0, a\)", 0),
    ("pt_bypass", PT, r"kDjBypass\s*=\s*" + NUM + r"f", 1),
    ("pt_silent", PT, r"kSilentGain\s*=\s*" + NUM + r"e-4f", 1),
    ("pt_drive_off", PT, r"kDriveOff\s*=\s*" + NUM + r"f", 1),
    # Master drive (MasterDrive.h)
    ("md_gain", "src/core/MasterDrive.h", r"driveGain = 1\.0 \+ static_cast<double>\(amount\) \* " + NUM, 1),
    ("md_engage", "src/core/MasterDrive.h", r"engage = std::min\(1\.0f, amount \* " + NUM + r"f\)", 1),
    ("md_wet", "src/core/MasterDrive.h", r"wet = \(" + NUM + r"f \+ amount \* " + NUM + r"f\) \* engage", 2),
    ("md_bias", "src/core/MasterDrive.h", r"bias = static_cast<double>\(amount\) \* " + NUM, 1),
    ("md_even", "src/core/MasterDrive.h", r"xd \* xd \* static_cast<double>\(amount\) \* " + NUM, 1),
    ("md_bite", "src/core/MasterDrive.h", r"biteIn = \(static_cast<double>\(shaped\) - xMid\) \* \(" + NUM + r" \+ static_cast<double>\(amount\) \* " + NUM + r"\)", 2),
    ("md_mix", "src/core/MasterDrive.h", r"\* \(1\.0f - wet \* " + NUM + r"f\)\s*\+ shaped \* wet \* " + NUM + r"f\s*\+ bite \* amount \* " + NUM + r"f", 3),
    ("md_comp", "src/core/MasterDrive.h", r"y \*= 1\.0f / \(1\.0f \+ amount \* " + NUM + r"f\)", 1),
    ("md_dc_hz", "src/core/MasterDrive.h", r"dcAlpha = .*?TWO_PI \* " + NUM, 1),
    # Glue compressor (GlueCompressor.h)
    ("gc_sc_hz", "src/core/GlueCompressor.h", r"const double w0\s*=\s*6\.283185307179586 \* " + NUM + r" / sampleRate", 1),
    ("gc_attack", "src/core/GlueCompressor.h", r"attackMs = " + NUM + r" - amount \* " + NUM, 2),
    ("gc_release", "src/core/GlueCompressor.h", r"releaseMs = " + NUM + r" - amount \* " + NUM, 2),
    ("gc_rms", "src/core/GlueCompressor.h", r"rmsMs = " + NUM + r" - amount \* " + NUM, 2),
    ("gc_thr", "src/core/GlueCompressor.h", r"thresholdDb = " + NUM + r"f - amount \* " + NUM + r"f", 2),
    ("gc_ratio", "src/core/GlueCompressor.h", r"const float ratio = " + NUM + r"f \+ amount \* " + NUM + r"f", 2),
    ("gc_knee", "src/core/GlueCompressor.h", r"kneeDb\s*=\s*" + NUM + r"f \+ amount \* " + NUM + r"f", 2),
    ("gc_makeup", "src/core/GlueCompressor.h", r"makeupDb\s*=\s*" + NUM + r"f", 1),
    ("gc_det", "src/core/GlueCompressor.h", r"detector = rms \* " + NUM + r"f \+ hpPeak \* " + NUM + r"f", 2),
    # Limiter (MasterLimiter.h)
    ("lim_look_s", "src/core/MasterLimiter.h", r"effectiveLookahead = std::clamp\(static_cast<int>\(std::round\(" + NUM + r" \* sampleRate\)\)", 1),
    ("tp_det", "src/core/TruePeak.h", r"using TruePeakDetector = TruePeakDetectorT<" + NUM + r", " + NUM + r">;", 2),
    ("lim_fast_rel_s", "src/core/MasterLimiter.h", r"fastRelCoef\s*=.*?\(" + NUM + r" \* sampleRate\)", 1),
    ("lim_slow_atk_s", "src/core/MasterLimiter.h", r"slowAtkCoef\s*=.*?\(" + NUM + r" \* sampleRate\)", 1),
    ("lim_slow_rel_s", "src/core/MasterLimiter.h", r"slowRelCoef\s*=.*?\(" + NUM + r" \* sampleRate\)", 1),
    ("lim_knee", "src/core/MasterLimiter.h", r"constexpr float kKneeDb\s*=\s*" + NUM + r"f", 1),
    ("lim_soft", "src/core/MasterLimiter.h", r"ax <= smCeiling \* " + NUM + r"f", 1),
    # Isolator (BandIsolator.h)
    ("iso_lo_hz", "src/core/BandIsolator.h", r"calcButterworthLP\(" + NUM + r",\s*lp1\)", 1),
    ("iso_hi_hz", "src/core/BandIsolator.h", r"calcButterworthLP\(" + NUM + r",\s*lp2\)", 1),
    ("iso_ramp_s", "src/core/BandIsolator.h", r"rampStep\s*=.*?\(" + NUM + r" \* sampleRate\)", 1),
    # SpiralFx (SpiralFx.h)
    ("sp_hp_hz", "src/core/SpiralFx.h", r"hpAlpha\s*=.*?TWO_PI \* " + NUM, 1),
    ("sp_lp_hz", "src/core/SpiralFx.h", r"lpAlpha\s*=.*?TWO_PI \* " + NUM, 1),
    ("sp_fl_min", "src/core/SpiralFx.h", r"flDelL = \(" + NUM + r"f \+ lfoL \* " + NUM + r"f\)", 2),
    ("sp_fl_cycle", "src/core/SpiralFx.h", r"flPhaseL = posMod1\(curPpq \* " + NUM, 1),
    ("sp_delay_beats", "src/core/SpiralFx.h", r"beatSec \* " + NUM + r" \* sampleRate\)", 1),
    ("sp_fb", "src/core/SpiralFx.h", r"fbAmt = isLatch \? " + NUM + r"f : " + NUM + r"f", 2),
    ("sp_gate", "src/core/SpiralFx.h", r"\(gatePhase < " + NUM + r"f\) \? 1\.0f : " + NUM + r"f", 2),
    ("sp_drive_gain", "src/core/SpiralFx.h", r"driveGain = 1\.0 \+ static_cast<double>\(drv\) \* " + NUM, 1),
    ("sp_drive_comp", "src/core/SpiralFx.h", r"driveComp = 1\.0f / \(1\.0f \+ drv \* " + NUM + r"f\)", 1),
    ("sp_throw_beats", "src/core/SpiralFx.h", r"beatSec \* " + NUM + r" \* sampleRate\)\); // 2-beat", 1),
    ("sp_ret", "src/core/SpiralFx.h", r"\(fL \* " + NUM + r"f \+ dL \* " + NUM + r"f\) \* gateEnv", 2),
    # Plate reverb (PlateReverb.h)
    ("rev_in_hp_hz", "src/core/PlateReverb.h", r"inHpAlpha = .*?TWO_PI \* " + NUM, 1),
    ("rev_bw_hz", "src/core/PlateReverb.h", r"inBwAlpha = .*?TWO_PI \* " + NUM, 1),
    ("rev_decay", "src/core/PlateReverb.h", r"decay\s*=\s*" + NUM + r"f \+ lastSize \* " + NUM + r"f", 2),
    ("rev_damp", "src/core/PlateReverb.h", r"dampHz = " + NUM + r"f \* std::pow\(" + NUM + r"f / " + NUM + r"f, lastDamp\)", 3),
    # Sidechain and FX ducking (VoiceBank)
    ("sc_attack_s", "src/core/VoiceBank.h", r"attackCoeff = 1\.0f - .*?\(" + NUM + r" \* safeSr\)", 1),
    ("sc_cap", "src/core/VoiceBank.h", r"std::clamp\(amount, 0\.0f, " + NUM + r"f\)", 1),
    ("duck_shelf_hz", "src/core/VoiceBank.h", r"kDuckShelfHz = " + NUM + r";", 1),
    ("fxduck_amt", "src/core/ParamLayout.cpp", r"SC_FX_DEPTH.*?0\.01f,\s*" + NUM + r"f\)", 1),
    ("fxduck_sync", "src/core/VoiceBank.cpp", r"fxDuck\.prepare\(sr, scRel\);", 0),
    ("tight_decay", "src/core/VoiceBank.cpp", r"\? " + NUM + r"f : 1\.0f;", 1),
    ("bass1_sub", "src/core/VoiceBank.cpp", r"bass\[0\]\.setSubMix\(" + NUM + r"f\)", 1),
    ("bass2_wave", "src/core/VoiceBank.cpp", r"bass\[1\]\.setWaveMix\(" + NUM + r"f\)", 1),
    ("bass2_hp", "src/core/VoiceBank.cpp", r"bass\[1\]\.setOutputHighPassHz\(" + NUM + r"f\)", 1),
    # Kick (KickVoice.h)
    ("k_split_hz", "src/voices/KickVoice.h", r"splitLpAlpha = .*?TWO_PI \* " + NUM, 1),
    ("k_click_hz", "src/voices/KickVoice.h", r"clickHpV = voicedOnePoleHp\(" + NUM + r", sampleRate\)", 1),
    ("k_out_hz", "src/voices/KickVoice.h", r"outLpAlpha = voicedOnePoleLp\(" + NUM + r", sampleRate\)", 1),
    ("k_dc_hz", "src/voices/KickVoice.h", r"dcBlockerAlpha = .*?TWO_PI \* " + NUM, 1),
    ("k_sub_floor", "src/voices/KickVoice.h", r"subFreq = std::max\(" + NUM, 1),
    ("k_sigh", "src/voices/KickVoice.h", r"\* \(1\.0 \+ " + NUM + r" \* static_cast<double>\(bodyEnv\)\)", 1),
    ("k_pitch_fast", "src/voices/KickVoice.h", r"fastPitchMs = " + NUM + r" \+ \(1\.0 - params\.pitchEnv\) \* " + NUM, 2),
    ("k_pitch_slow", "src/voices/KickVoice.h", r"pitchSlowCoeff = .*?\(" + NUM + r" \+ params\.decay \* " + NUM + r"\) \* sampleRate", 2),
    ("k_body_tau", "src/voices/KickVoice.h", r"bodyDecayCoeff = .*?\(params\.decay \* " + NUM + r" \* sampleRate", 1),
    ("k_sub_tau", "src/voices/KickVoice.h", r"subDecayCoeff\s*=.*?\(params\.decay \* " + NUM + r" \* sampleRate", 1),
    ("k_len", "src/voices/KickVoice.h", r"sampleRate \* \(params\.decay \* " + NUM + r" \+ extraRumbleSec\)", 1),
    ("k_rumble_extra", "src/voices/KickVoice.h", r"\(" + NUM + r" \+ params\.rumble \* " + NUM + r"\)", 2),
    ("k_valve_a", "src/voices/KickVoice.h", r"valveAIn \* \(1\.0f \+ drv \* " + NUM + r"f\)", 1),
    ("k_valve_b", "src/voices/KickVoice.h", r"vBIn = valveA \* \(1\.0f \+ drv \* " + NUM + r"f\)", 1),
    ("k_clean", "src/voices/KickVoice.h", r"loClean = fastTanh\(lo \* \(1\.0f \+ drv \* " + NUM + r"f\)\)", 1),
    ("k_velbody", "src/voices/KickVoice.h", r"velBody = " + NUM + r"f \+ " + NUM + r"f \* vel;", 2),
    ("k_mix", "src/voices/KickVoice.h", r"\(body \* " + NUM + r"f \+ subOsc \* " + NUM + r"f\) \* velBody \+ click \* " + NUM + r"f \+ beater \* " + NUM + r"f", 4),
    ("k_extra_pitch", "src/voices/KickVoice.h", r"extraPitch = params\.tune \* params\.pitchEnv \* \(" + NUM + r"f \+ params\.pitchEnv \* " + NUM + r"f\)", 2),
    ("k_sweep", "src/voices/KickVoice.h", r"pitchSweep = pitchEnvState \* " + NUM + r"f \+ pitchEnvSlow \* " + NUM + r"f", 2),
    ("k_rumble_taps", "src/voices/KickVoice.h", r"kRumbleMs\[NUM_RUMBLE_TAPS\] = \{ ([\d., ]+) \}", 0),
    ("k_rumble_lp", "src/voices/KickVoice.h", r"rumbleLpAlpha\s*=.*?TWO_PI \* " + NUM, 1),
    ("k_rumble_hp", "src/voices/KickVoice.h", r"rumbleHpAlpha\s*=.*?TWO_PI \* " + NUM, 1),
    ("k_rumble_swell", "src/voices/KickVoice.h", r"rumbleDuckRel\s*=.*?\(" + NUM + r" \* sampleRate", 1),
    ("k_ceiling", "src/voices/KickVoice.h", r"ceilDrive = static_cast<double>\(" + NUM + r"f \+ drv \* " + NUM + r"f\);.*?ceilAdaaF1\) \* \(" + NUM + r"f - drv \* " + NUM + r"f\)", 4),
    ("declick_s", "src/voices/KickVoice.h", r"declickCoeff = .*?\(" + NUM + r" \* sampleRate", 1),
    # Snare, hats, tom, perc
    ("sn_noise_hp", "src/voices/SnareVoice.h", r"voicedOnePoleHp\(" + NUM + r", sr\)", 1),
    ("sn_noise_lp", "src/voices/SnareVoice.h", r"noiseLpAlpha = voicedOnePoleLp\(" + NUM + r", sr\)", 1),
    ("sn_out_lp", "src/voices/SnareVoice.h", r"outLpAlpha = voicedOnePoleLp\(" + NUM + r", sr\)", 1),
    ("sn_sweep_s", "src/voices/SnareVoice.h", r"pitchSweepCoeff = .*?\(" + NUM + r" \* sr\)", 1),
    ("sn_sweep_depth", "src/voices/SnareVoice.h", r"sweepFreq = params\.tune \* \(1\.0f \+ pitchSweepEnv \* " + NUM + r"f\)", 1),
    ("sn_partials", "src/voices/SnareVoice.h", r"sweepFreq \* " + NUM + r"f\) / sampleRate;\s*phase3 \+= Dsp::TWO_PI \* static_cast<double>\(sweepFreq \* " + NUM + r"f\)", 2),
    ("sn_snap_s", "src/voices/SnareVoice.h", r"snapEnvCoeff\s*=.*?\(" + NUM + r" \* sr\)", 1),
    ("sn_len", "src/voices/SnareVoice.h", r"durationSamples\s*=\s*static_cast<int>\(sampleRate \* params\.decay \* " + NUM, 1),
    ("sn_body_exp", "src/voices/SnareVoice.h", r"bodyEnvCoeff\s*=\s*static_cast<float>\(std::exp\(-" + NUM + r" / durationSamples", 1),
    ("sn_noise_exp", "src/voices/SnareVoice.h", r"noiseEnvCoeff = static_cast<float>\(std::exp\(-" + NUM + r" / durationSamples", 1),
    ("ha_base", "src/voices/HatsVoice.h", r"baseHz = " + NUM + r" \+ params\.tone \* " + NUM, 2),
    ("ha_ratios", "src/voices/HatsVoice.h", r"ratios\[6\] = \{ ([\d., ]+) \}", 0),
    ("ha_len", "src/voices/HatsVoice.h", r"durationSamples\s*=\s*static_cast<int>\(sampleRate \* params\.decay \* " + NUM, 1),
    ("ha_env", "src/voices/HatsVoice.h", r"envCoeff\s*=\s*static_cast<float>\(std::exp\(-" + NUM + r" / \(params\.decay", 1),
    ("ha_ring", "src/voices/HatsVoice.h", r"ringCoeff\s*=\s*static_cast<float>\(std::exp\(-" + NUM + r" / \(params\.decay", 1),
    ("ha_noise_hp", "src/voices/HatsVoice.h", r"noiseHpV = voicedOnePoleHp\(" + NUM + r", sr\)", 1),
    ("ha_noise_lp", "src/voices/HatsVoice.h", r"noiseLpAlpha = voicedOnePoleLp\(" + NUM + r", sr\)", 1),
    ("ha_hp_fixed", "src/voices/HatsVoice.h", r"const auto hpV = voicedOnePoleHp\(" + NUM + r", sr\)", 1),
    ("ha_hp_tone", "src/voices/HatsVoice.h", r"voicedOnePoleHp\(" + NUM + r" \+ params\.tone \* " + NUM + r", sampleRate\)", 2),
    ("tom_fast_s", "src/voices/TomVoice.h", r"pitchFastCoeff = .*?\(" + NUM + r" \* sr\)", 1),
    ("tom_slow_s", "src/voices/TomVoice.h", r"pitchSlowCoeff = .*?\(" + NUM + r" \* sr\)", 1),
    ("tom_lp_hz", "src/voices/TomVoice.h", r"bodyLpAlpha = voicedOnePoleLp\(" + NUM + r", sr\)", 1),
    ("tom_click_hz", "src/voices/TomVoice.h", r"clickHpV = voicedOnePoleHp\(" + NUM + r", sr\)", 1),
    ("tom_len", "src/voices/TomVoice.h", r"durationSamples\s*=\s*static_cast<int>\(sampleRate \* params\.decay \* " + NUM, 1),
    ("tom_tau", "src/voices/TomVoice.h", r"bodyEnvCoeff = .*?\(params\.decay \* " + NUM + r" \* sampleRate", 1),
    ("tom_extra", "src/voices/TomVoice.h", r"extraHz = params\.tune \* params\.pitchEnv \* " + NUM, 1),
    ("tom_over", "src/voices/TomVoice.h", r"phaseMem \+= .*?\(freq \* " + NUM + r"\)", 1),
    ("p1_bp_hp", "src/voices/Perc1Voice.h", r"bpHpAlpha2x = .*?TWO_PI \* " + NUM, 1),
    ("p1_bp_lp", "src/voices/Perc1Voice.h", r"bpLpAlpha2x = .*?TWO_PI \* " + NUM, 1),
    ("p1_out_lp", "src/voices/Perc1Voice.h", r"outLpAlpha\s*=\s*voicedOnePoleLp\(" + NUM + r", sr\)", 1),
    ("p1_sweep_s", "src/voices/Perc1Voice.h", r"pitchSweepCoeff = .*?\(" + NUM + r" \* sr\)", 1),
    ("p1_sweep_depth", "src/voices/Perc1Voice.h", r"sweepMul = 1\.0f \+ pitchSweepEnv \* " + NUM + r"f", 1),
    ("p1_ratio", "src/voices/Perc1Voice.h", r"ratio = 1\.0 \+ static_cast<double>\(params\.detune\) \* " + NUM, 1),
    ("p1_drive", "src/voices/Perc1Voice.h", r"driveScale = 1\.0f \+ params\.drive \* " + NUM + r"f", 1),
    ("p1_len", "src/voices/Perc1Voice.h", r"durationSamples\s*=\s*static_cast<int>\(sampleRate \* safeDecay \* " + NUM + r"\)", 1),
    ("p1_env", "src/voices/Perc1Voice.h", r"envCoeff = static_cast<float>\(std::exp\(-" + NUM + r" / \(safeDecay", 1),
    ("p2_fast_s", "src/voices/Perc2Voice.h", r"pitchFastCoeff = .*?\(" + NUM + r" \* sr\)", 1),
    ("p2_slow_s", "src/voices/Perc2Voice.h", r"pitchSlowCoeff = .*?\(" + NUM + r" \* sr\)", 1),
    ("p2_noise_hp", "src/voices/Perc2Voice.h", r"noiseHpV = voicedOnePoleHp\(" + NUM + r", sr\)", 1),
    ("p2_noise_lp", "src/voices/Perc2Voice.h", r"noiseLpAlpha = voicedOnePoleLp\(" + NUM + r", sr\)", 1),
    ("p2_body_lp", "src/voices/Perc2Voice.h", r"bodyLpAlpha = voicedOnePoleLp\(" + NUM + r", sr\)", 1),
    ("p2_out_lp", "src/voices/Perc2Voice.h", r"outLpAlpha = voicedOnePoleLp\(" + NUM + r", sr\)", 1),
    ("p2_pitch", "src/voices/Perc2Voice.h", r"params\.tune \* \(1\.0f \+ params\.pitch \* " + NUM + r"f \* sweep\)", 1),
    ("p2_pair", "src/voices/Perc2Voice.h", r"phase2 \+= .*?\(freq \* " + NUM + r"\)", 1),
    ("p2_len", "src/voices/Perc2Voice.h", r"durationSamples\s*=\s*static_cast<int>\(sampleRate \* params\.decay \* " + NUM, 1),
    ("p2_env", "src/voices/Perc2Voice.h", r"envCoeff = static_cast<float>\(std::exp\(-" + NUM + r" / \(std::max", 1),
    ("p2_noise_env", "src/voices/Perc2Voice.h", r"noiseEnvCoeff = static_cast<float>\(std::exp\(-" + NUM + r" / \(std::max", 1),
    # 303 (BassVoice.h)
    ("b_glide_up", "src/voices/BassVoice.h", r"glideAlphaUp\s*=.*?\(" + NUM + r" \* sr\)", 1),
    ("b_glide_down", "src/voices/BassVoice.h", r"glideAlphaDown\s*=.*?\(" + NUM + r" \* sr\)", 1),
    ("b_fb_hp", "src/voices/BassVoice.h", r"fbHpAlpha = .*?TWO_PI \* " + NUM, 1),
    ("b_sqr_hp", "src/voices/BassVoice.h", r"sqrHpAlpha = .*?TWO_PI \* " + NUM, 1),
    ("b_sub_lp", "src/voices/BassVoice.h", r"subCompLpAlpha = .*?TWO_PI \* " + NUM, 1),
    ("b_dc_hz", "src/voices/BassVoice.h", r"dcBlockerAlpha = .*?TWO_PI \* " + NUM, 1),
    ("b_accsweep", "src/voices/BassVoice.h", r"return " + NUM + r" \* \(1\.0 \+ " + NUM + r" \* std::clamp\(static_cast<double>\(params\.reso\)", 2),
    ("b_release_s", "src/voices/BassVoice.h", r"releaseCoeff = .*?\(" + NUM + r" \* sr\)", 1),
    ("b_env_oct", "src/voices/BassVoice.h", r"envOct\s*=\s*params\.envMod \* filterEnv \* " + NUM, 1),
    ("b_acc_oct", "src/voices/BassVoice.h", r"accentOct = accResAmt \* " + NUM + r"f \* filterEnv", 1),
    ("b_mod_clamp", "src/voices/BassVoice.h", r"modCutoff = std::clamp\(modCutoff, " + NUM + r"f, " + NUM + r"f\)", 2),
    ("b_reso_pow", "src/voices/BassVoice.h", r"1\.0f - std::pow\(1\.0f - clampedReso, " + NUM + r"f\)", 1),
    ("b_k", "src/voices/BassVoice.h", r"const float k\s*=\s*resonance \* " + NUM + r"f \+ accentRes \* " + NUM + r"f", 2),
    ("b_sqr_shape", "src/voices/BassVoice.h", r"rawSqr = shapeSquareAdaa\(\(static_cast<double>\(saw\) \+ " + NUM + r"\) \* " + NUM + r", sqrU1", 2),
    ("b_accent_depth", "src/voices/BassVoice.h", r"accentDepth = " + NUM + r"f \+ std::clamp\(params\.accent, 0\.0f, 1\.0f\) \* " + NUM + r"f", 2),
    ("b_accent_decay", "src/voices/BassVoice.h", r"\(1\.0 - accentDrive \* " + NUM + r"\)", 1),
    ("b_amp_tau", "src/voices/BassVoice.h", r"std::max\(" + NUM + r", static_cast<double>\(params\.decay\) \* " + NUM + r"\)", 2),
    ("b_fir_fc", "src/voices/AntiAlias.h", r"const double fc = std::min\(" + NUM + r",", 1),
    ("b_fir_taps", "src/voices/AntiAlias.h", r"static constexpr int TAPS = " + NUM + r";", 1),
    ("b_os_lo", "src/voices/BassVoice.h", r"osFactor = sr < " + NUM + r" \? 4 : \(sr < " + NUM + r" \? 2 : 1\)", 2),
    # Sequencer and transport
    ("swing_base", "src/core/TransportSync.h", r"swingFactor = " + NUM + r" \+ static_cast<double>\(swing\) \* " + NUM, 2),
    ("accent_vel", "src/core/TransportSync.h", r"vel = std::min\(1\.0f, vel \+ " + NUM + r"f\)", 1),
    ("bass_root", "src/core/TransportSync.h", r"int note = " + NUM + r" \+ seq\.getBassNoteOffset", 1),
    ("humanize", "src/core/TransportSync.h", r"audioRng % " + NUM + r"u\) - " + NUM + r";", 2),
    ("euc_hits", "src/core/ChaosSampleBus.h", r"const int hits = " + NUM + r" \+ static_cast<int>\(rng % " + NUM + r"u\)", 2),
    ("euc_every", "src/core/ChaosSampleBus.h", r"\(currentBar % " + NUM + r" == 0\)\)\s*\{\s*rng = nextRng", 1),
    ("gate_closed", "src/core/ChaosSampleBus.h", r"\(1\.0f - gateAmt \* " + NUM + r"f\)", 1),
    ("chaos_prob", "src/core/ChaosSampleBus.h", r"float prob = density \* " + NUM + r"f", 1),
    ("chaos_turn", "src/core/ChaosSampleBus.h", r"barIn4 == 3\)\s+prob \*= " + NUM + r"f", 1),
    ("chaos_phrase", "src/core/ChaosSampleBus.h", r"barIn16 >= (\d+)\) prob \*= " + NUM + r"f", 2),
    ("chaos_off", "src/core/ChaosSampleBus.h", r"\(stepInBar & 3\) == 2\) prob \*= " + NUM + r"f", 1),
    ("chaos_cap", "src/core/ChaosSampleBus.h", r"r < std::min\(" + NUM + r"f, prob\)", 1),
    ("smp_grit_rate", "src/core/ChaosSampleBus.h", r"cachedSrStep = std::min\(1\.0f, std::pow\(" + NUM + r"f, clampedGrit\)", 1),
    ("smp_grit_mix", "src/core/ChaosSampleBus.h", r"const float gritMix = grit \* " + NUM + r"f", 1),
    ("smp_hp_hz", "src/core/ChaosSampleBus.h", r"hpAlpha\s*=\s*static_cast<float>\(std::exp\(-Dsp::TWO_PI \* " + NUM, 1),
    ("smp_bp", "src/core/ChaosSampleBus.h", r"bpFreq = " + NUM + r"f \+ clampedGrit \* " + NUM + r"f", 2),
    ("smp_drv", "src/core/ChaosSampleBus.h", r"const float drv = 1\.0f \+ grit \* " + NUM + r"f", 1),
    ("smp_lp_hz", "src/core/ChaosSampleBus.h", r"outLpAlpha = .*?TWO_PI \* " + NUM, 1),
    ("smp_duck", "src/core/ParamLayout.cpp", r"SC_SAMPLER_DEPTH.*?0\.01f,\s*" + NUM + r"f\)", 1),
    ("smp_gain", "src/core/ChaosSampleBus.h", r"gateEnv \* duck \* vol \* " + NUM + r"f", 1),
    ("smp_fade_s", "src/core/ChaosSampleBus.h", r"attackInc = .*?\(" + NUM + r" \* sampleRate", 1),
    ("smp_ptch", "src/core/ChaosSampleBus.h", r"clampedDeckPitch - " + NUM + r"f\) \* " + NUM + r" / 12\.0", 2),
    ("smp_max_s", "src/core/ChaosSampleBus.h", r"maxSrcSamples = static_cast<int64_t>\(reader->sampleRate \* " + NUM, 1),
    # Chaosillator
    ("xy_lp", "src/core/Chaosillator.h", r"lpFc = std::clamp\(" + NUM + r"f \* std::pow\(" + NUM + r"f, lpNorm\)", 2),
    ("xy_hp", "src/core/Chaosillator.h", r"hpFc = std::clamp\(" + NUM + r"f \* std::pow\(" + NUM + r"f, hpNorm\)", 2),
    ("xy_q", "src/core/Chaosillator.h", r"const float k = std::max\(" + NUM + r"f, " + NUM + r"f - y \* " + NUM + r"f\)", 3),
    ("xy_dead", "src/core/Chaosillator.h", r"lpMix = std::clamp\(\(" + NUM + r"f - smX\) / " + NUM + r"f", 2),
    ("xy_dub_time", "src/core/Chaosillator.h", r"dubMulCached\s*=\s*" + NUM + r"f \* std::pow\(" + NUM + r"f, smX\)", 2),
    ("xy_dub_fb", "src/core/Chaosillator.h", r"const float fb = " + NUM + r"f \+ smY \* " + NUM + r"f", 2),
    ("xy_dub_ret", "src/core/Chaosillator.h", r"const float wRawL = dL \* " + NUM + r"f", 1),
    ("xy_dub_hp", "src/core/Chaosillator.h", r"dubHpAlpha\s*=.*?TWO_PI \* " + NUM, 1),
    ("xy_dub_lp", "src/core/Chaosillator.h", r"dubLpAlpha\s*=.*?TWO_PI \* " + NUM, 1),
    ("xy_dub_glide", "src/core/Chaosillator.h", r"delSmoothAlpha = .*?\(" + NUM + r" \* sampleRate", 1),
    ("xy_crush_rate", "src/core/Chaosillator.h", r"crushSrCached\s*=\s*std::min\(1\.0f, std::pow\(" + NUM + r"f, smX\)", 1),
    ("xy_crush_bits", "src/core/Chaosillator.h", r"crushStepsCached\s*=\s*std::pow\(2\.0f, \(" + NUM + r"f - smX \* " + NUM + r"f\) - 1\.0f\)", 2),
    ("xy_crush_lp", "src/core/Chaosillator.h", r"fc = std::clamp\(" + NUM + r"f \* std::pow\(" + NUM + r"f, y\)", 2),
    ("xy_gate_open", "src/core/Chaosillator.h", r"targetG = \(ph < " + NUM + r"f\) \? 1\.0f : " + NUM + r"f", 2),
    ("xy_gate_edge", "src/core/Chaosillator.h", r"gateAlpha\s*=.*?\(" + NUM + r" \* sampleRate", 1),
    ("xy_gate_drv", "src/core/Chaosillator.h", r"const double drv\s*=\s*static_cast<double>\(1\.0f \+ smY \* " + NUM + r"f\)", 1),
    ("xy_ramp_s", "src/core/Chaosillator.h", r"rampStep\s*=\s*static_cast<float>\(1\.0 / \(" + NUM + r" \* sampleRate", 1),
    ("xy_smooth_s", "src/core/Chaosillator.h", r"smAlpha\s*=\s*1\.0f - .*?\(" + NUM + r" \* sampleRate", 1),
    # LFO and AUTO
    ("lfo_depth_max", "src/core/BeatLfo.h", r"std::clamp\(c\.depth\.load\(std::memory_order_relaxed\), 0\.0f, " + NUM + r"f\)", 1),
    ("lfo_depth_def", "src/core/BeatLfo.h", r"std::atomic<float> depth\s*\{ " + NUM + r"f \}", 1),
    ("auto_energy", "src/core/AutoMode.h", r"energyFactor = 1\.0f - sustainedEnergy \* " + NUM + r"f", 1),
    ("auto_kick_pull", "src/core/AutoMode.h", r"ch == 0 && \(s % 4\) == 0\).*?frac\(rng\) < " + NUM + r"f", 1),
    ("auto_snare_pull", "src/core/AutoMode.h", r"ch == 1 && \(s % 8\) == 4\).*?frac\(rng\) < " + NUM + r"f", 1),
    ("auto_vel_walk", "src/core/AutoMode.h", r"\(int\)\(rng % " + NUM + r"u\) - " + NUM + r";", 2),
    ("auto_vel_floor", "src/core/AutoMode.h", r"if \(nv < " + NUM + r"\)", 1),
    # Meters
    ("lufs_sub_s", "src/core/OutputAnalyzer.h", r"subLen = std::max\(1, static_cast<int>\(std::lround\(" + NUM + r" \* fs\)\)\)", 1),
    ("lufs_blocks", "src/core/OutputAnalyzer.h", r"static constexpr int kSubBlocks = " + NUM + r";", 1),
    ("lufs_off", "src/core/OutputAnalyzer.h", r"std::clamp\(" + NUM + r" \+ 10\.0 \* std::log10\(meanPow\), " + NUM + r", " + NUM + r"\)", 3),
    # Presets
    ("lufs_target", "src/core/FactoryPresets.h", r"kLoudnessTargetLufs = " + NUM, 1),
    ("trim_floor", "src/core/FactoryPresets.h", r"std::abs\(trimDb\) < " + NUM + r"f", 1),
]


def load_constants() -> dict[str, tuple[float, ...] | str]:
    out: dict[str, tuple[float, ...] | str] = {}
    for name, rel, pat, groups in CONSTANTS:
        if groups == 0:
            m = re.search(pat, read_text(rel), re.S)
            if not m:
                raise SourceDrift(f"{rel}: constant {name!r} not found: {pat!r}")
            out[name] = m.group(1) if m.groups() else ""
        else:
            out[name] = grab(rel, pat, groups)
    return out


# Structural claims: the manual describes these exact expressions, so they must still exist.
def run_guards() -> None:
    guard(PP,
          "cR = fastSin(pSm * Dsp::HALF_PI_F);",
          "cL = fastSin((1.0f - pSm) * Dsp::HALF_PI_F);",
          "const float sendAmt = std::clamp(smReverbMix, 0.0f, 1.0f);",
          "const float wetGain = 0.85f * fxDuckBuf[i];",
          "const float loMono = (cs.lpL + cs.lpR) * 0.5f;",
          "tmpL[i] = loMono + hiL;",
          "const float s = mono * vSm * gSm;",
          "const float wrL = fastTanh(delLpL * 0.72f) * 1.38f;",
          "const float midAligned  = runAp2(mid,  midAp2);",
          "const float sideAligned = runAp2(side, sideAp2);",
          "const float sideOut     = sideAligned + smMonoSub * (sideLr4 - sideAligned);",
          "const float hpL = runKillHp2(runKillHp2(xL, killLr4LA), killLr4LB);",
          "mainL[offset + i] = mainL[offset + i] * (1.0f - mix) + wetL * mix;",
          "mainL[offset + i] = xL * (1.0f - smKillSub) + hpL * smKillSub;",
          "sL *= smMasterVol;",
          "plateReverb.setParams(tightMode ? (reverbSize * 0.72f) : reverbSize, 0.30f);",
          "delayTimeSec = beat * divMul[std::clamp(delaySyncDiv, 0, 6)];",
          "const float beat = 60.0f / std::max(20.0f, activeBpm);",
          "const float inSend = (delayMix > 0.001f) ? 1.0f : dl.throwSendEnv;",
          "const int limLatency = masterLimiter.getLatencySamples();",
          "setLatencySamples(limLatency);")
    guard("src/core/MasterDrive.h",
          "const double pre = xd + xd * xd * static_cast<double>(amount) * 0.055 + bias;",
          "const float shaped = adaaTanh(pre * driveGain, st.prevX, st.prevAd1)")
    guard("src/voices/Perc1Voice.h", "const float driveScale = 1.0f + params.drive * 5.0f;")
    guard("src/voices/BassVoice.h",
          "const float preDrive    = 1.0f + accentAmt * 1.1f + modReso * 0.25f;",
          "const float baseCutoff = std::clamp(smoothCutoff, 24.0f, 18000.0f);",
          "float modCutoff = baseCutoff * std::exp2(totalOct);",
          "const float k    = resonance * 5.2f + accentRes * 1.6f;",
          "if (retrigger) currentFreq = targetFreq;",
          "if (retrigger) filterEnv = 1.0f;",
          "accentResCoeff = accentSweepCoeff();")
    guard("src/voices/KickVoice.h",
          "float valveA = fastTanh(valveAIn * (1.0f + drv * 11.0f));",
          "const float valveAIn = hi + hi * hi * (0.12f * drv);",
          "const float pitchSweep = pitchEnvState * 0.7f + pitchEnvSlow * 0.3f;",
          "const double freq = static_cast<double>(std::clamp(params.tune + extraPitch * pitchSweep, 25.0f, 1300.0f)) * (1.0 + 0.08 * static_cast<double>(bodyEnv));",
          "const double subFreq = std::max(34.0, freq * 0.5);")
    guard("src/core/VoiceBank.h",
          "const float clamped = std::clamp(amount, 0.0f, 0.98f);",
          "return 1.0f - env;")
    guard("src/core/VoiceBank.cpp",
          "const float sLow  = duckShelf[sc].process(s, g);",
          "const float sFull = s * g;")
    guard("src/core/VoiceBank.h", "std::array<bool, 2> lowBandDuck { true, false };")
    guard("src/core/DuckShelf.h",
          "alpha = std::sin(w0) / 2.0 * std::sqrt(2.0);",
          "const double A = std::sqrt(std::max(1.0e-6, static_cast<double>(gain)));",
          "const double b0 = A * (ap - am * cosW + k) * inv;")
    guard("src/core/GlueCompressor.h",
          "reductionDb = (kneePos * kneePos / (2.0f * kneeDb)) * ratioFactor;",
          "ratioFactor = (1.0f - 1.0f / ratio) * engage;",
          "const float netDb = makeupDb - reductionDb;")
    guard("src/core/MasterLimiter.h",
          "grDb = (x * x) / (2.0f * kKneeDb);",
          "const float inL = L * smHeadroomGain;",
          "lookaheadSamples = effectiveLookahead + TruePeakDetector::kDelay;",
          "const float peak = std::max(tpL.process(inL), tpR.process(inR));")
    guard("src/core/TruePeak.h",
          "static constexpr int kDelay = Half + 1;",
          "static constexpr int kTaps = 2 * Half;",
          "pk = std::max(pk, sb + (sa - sc) * (sa - sc) / (8.0 * curv));")
    guard("src/core/OutputAnalyzer.h",
          "subPow += static_cast<double>(kwL) * kwL + static_cast<double>(kwR) * kwR;",
          "subTp = std::max(subTp, std::max(tpL.process(L), tpR.process(R)));",
          "const double meanPow = sum / (static_cast<double>(kSubBlocks) * subLen);",
          "float getPsrDb() const { return getTruePeakDb() - getShortTermLufs(); }")
    guard("src/core/TransportSync.h",
          "const double nominalPpq = static_cast<double>(pIdx) * ppqPerPair + (isOdd ? swingFactor * ppqPerPair : 0.0);",
          "const double scheduledPpq = nominalPpq + (static_cast<double>(mt) / 100.0) * ppqPerStep;",
          "constexpr double ppqPerPair = 0.5;",
          "constexpr double ppqPerStep = 0.25;",
          "const int localStep = static_cast<int>(((G % len) + len) % len);",
          "fire = (audioRng % 100u) < prob;")
    guard("src/core/Euclidean.h", "const int pos = (i * steps + hits / 2) / hits;")
    guard("src/core/BeatLfo.h", "const float offset = evalWave(wIdx, phase) * d;")
    guard("src/core/VoiceBank.cpp", "const float norm = std::clamp(p->convertTo0to1(raw(id)) + off, 0.0f, 1.0f);")
    guard("src/core/ChaosSampleBus.h",
          "s = fastTanhAdaa(static_cast<double>(s) * static_cast<double>(drv), fx.adaaU1, fx.adaaF1) * drvComp;",
          "const double rate = std::pow(2.0, semis / 12.0);",
          "s = s * (1.0f - gritMix) + fx.srHold * gritMix;")
    guard("src/core/FactoryPresets.h",
          "float gain = std::pow(10.0f, trimDb / 20.0f);",
          "const float masterGain = std::min(gain, masterMax / masterNow);",
          "set(master, masterNow * gain);")
    guard("src/core/ParamLayout.cpp", "return lo * std::pow(hi / lo, std::clamp(norm, 0.0f, 1.0f));")
    guard(PT,
          "return v < 0.0 ? 18000.0 * std::pow(160.0 / 18000.0, a) : 35.0 * std::pow(215.0, a);",
          "if (id == MASTER_DRIVE) return { Kind::Drive, 7.5f };",
          "if (id == PERC1_DRIVE)  return { Kind::Drive, 5.0f };",
          "if (id == KICK_DRIVE)   return { Kind::Drive, 11.0f };")
    guard("src/core/Chaosillator.h", "dubMulCached = 0.125f * std::pow(4.0f, smX);")
    # processing order of the main bus (documented as the signal-flow diagram)
    guard_order(PP, [
        "channelFx.processSample(",
        "slotFx.processSample(",
        "bus.process(cL, cR",
        "chaosillator.processBlock(xyBusL",
        "masterDrive.process(",
        "spiralFx.process(",
        "// ── Master Delay",
        "plateReverb.process(",
        "masterDcOutL = (xL - masterDcPrevL)",
        "glueComp.process(",
        "const float sideLr4     = runHp2(",
        "tightHpL = tightHpAlpha",
        "chaosillator.processBlock(mainL + offset",
        "bandIsolator.processBlock(",
        "cachedDjMix = std::clamp(",
        "const float hpL = runKillHp2(",
        "sL *= smMasterVol;",
        "masterClipper.process(",
        "masterLimiter.process(sL, sR);",
        "analyzer.process(sL, sR);",
    ])
    guard_order(PP, [
        "voiceBank.renderBus(voice, tmpL, tmpR",
        "channelFx.processPreFaderMono(voice, mono);",
        "const float s = mono * vSm * gSm;",
        "const float loMono",
        "channelFx.processSample(",
        "auto auxBuf = getBusBuffer(buffer, false, auxIdx);",
        "dstL[i] += tmpL[i];",
    ])


# ---------------------------------------------------------------------------
# Extractors for tables and lists
# ---------------------------------------------------------------------------
@dataclass
class Param:
    id_str: str
    name: str
    kind: str          # Float | Log Hz | Int | Bool
    lo: float
    hi: float
    step: float
    default: float
    group: str
    unit_kind: str     # ParamText kind for floats, "int" or "bool" otherwise


def extract_cmake() -> dict[str, str]:
    txt = read_text("CMakeLists.txt")
    ver = re.search(r"project\(OldSchoolBox\s+VERSION\s+([0-9.]+)\)", txt)
    comp = re.search(r'COMPANY_NAME\s+"([^"]+)"', txt)
    mcode = re.search(r"PLUGIN_MANUFACTURER_CODE\s+(\w+)", txt)
    pcode = re.search(r"PLUGIN_CODE\s+(\w+)", txt)
    if not (ver and mcode and pcode):
        raise SourceDrift("CMakeLists.txt: version or plugin codes not found")
    return {
        "version": ver.group(1),
        "company": comp.group(1) if comp else "Fabrizio Salmi",
        "mfg_code": mcode.group(1),
        "plugin_code": pcode.group(1),
    }


def extract_param_ids() -> dict[str, str]:
    txt = read_text("src/core/ParamIds.h")
    return {m.group(1): m.group(2)
            for m in re.finditer(r'constexpr\s+const\s+char\*\s+(\w+)\s*=\s*"([^"]+)"', txt)}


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


def extract_channel_titles() -> list[str]:
    txt = read_text("src/ui/StepGrid.cpp")
    m = re.search(r"kChannelTitles\[8\]\s*=\s*\{(.*?)\};", txt, re.S)
    if not m:
        raise SourceDrift("src/ui/StepGrid.cpp: kChannelTitles not found")
    return re.findall(r'"([^"]+)"', m.group(1))


def extract_param_text_kinds() -> dict[str, tuple[str, float, int]]:
    """Parse ParamText::specFor into {param id: (kind, drive slope, hz decimals)}."""
    ids = extract_param_ids()
    txt = read_text(PT)
    body = re.search(r"inline Spec specFor\(const juce::String& id\)\s*\{(.*?)\n    \}", txt, re.S)
    if not body:
        raise SourceDrift("ParamText.h: specFor not found")
    res: dict[str, tuple[str, float, int]] = {}
    rx = re.compile(r"if \((.*?)\)\s*return \{ Kind::(\w+)(?:, ([\d.]+)f)?(?:, (\d+))? \};", re.S)
    for m in rx.finditer(body.group(1)):
        cond, kind, slope, dec = m.group(1), m.group(2), m.group(3), m.group(4)
        spec = (kind, float(slope) if slope else 0.0, int(dec) if dec else 0)
        for sym in re.findall(r"id == ([A-Z][A-Z0-9_]+)", cond):
            res[ids[sym]] = spec
        for prefix in re.findall(r'id\.startsWith\("(\w+_)"\)', cond):
            for ch in range(8):
                res[f"{prefix}{ch}"] = spec
    if not res:
        raise SourceDrift("ParamText.h: no specFor rule recognised")
    return res


def extract_params(id_map: dict[str, str], buses: list[str]) -> list[Param]:
    txt = read_text("src/core/ParamLayout.cpp")
    kinds = extract_param_text_kinds()
    params: list[Param] = []

    def kind_of(pid: str) -> str:
        return kinds.get(pid, ("Percent", 0.0, 0))[0]

    for i, b in enumerate(buses):
        params.append(Param(f"vol_{i}", f"{b} Volume", "Float", 0.0, 1.0, 0.0, 0.8, "Mixer", kind_of(f"vol_{i}")))
    for i, b in enumerate(buses):
        params.append(Param(f"pan_{i}", f"{b} Pan", "Float", 0.0, 1.0, 0.0, 0.5, "Mixer", kind_of(f"pan_{i}")))

    group_map = [
        ("KICK_", "Kick"), ("SNARE_", "Snare"), ("HATS_", "Hats"), ("TOM_", "Tom"),
        ("PERC1_", "Perc 1"), ("PERC2_", "Perc 2"), ("BASS1_", "Bass"), ("BASS2_", "Acid"),
        ("SC_", "Sidechain"), ("SWING", "Global"), ("MIDI_OUT", "Global"),
        ("AUTO_", "AUTO"), ("CHAOS_B_", "Sampler B"), ("CHAOS_", "Sampler A"), ("XY_", "Chaosillator"),
        ("MASTER_", "Master"), ("DELAY_", "Master"), ("REVERB_", "Master"), ("COMP_", "Master"),
        ("TIGHT", "Master"), ("DUB_THROW", "Master"), ("SPIRAL_", "Master"), ("MONO_SUB", "Master"),
        ("DJ_FILTER", "Master"), ("ISO_KILL_", "Master"),
    ]

    def classify(sym: str) -> str:
        for pref, g in group_map:
            if sym.startswith(pref):
                return g
        raise SourceDrift(f"ParamLayout.cpp: parameter {sym} has no manual group; extend group_map")

    pattern = re.compile(
        r'addF\(ParamId::(\w+),\s*"([^"]+)",\s*([^,]+),\s*([^,]+),\s*([^,]+),\s*([^)]+)\)'
        r'|AudioParameterFloat>\(\s*juce::ParameterID\{\s*ParamId::(\w+),\s*1\s*\},\s*"([^"]+)",\s*makeLogCutoffRange\(\),\s*([^,)]+)[,)]'
        r'|AudioParameterInt>\(\s*juce::ParameterID\{\s*ParamId::(\w+),\s*1\s*\},\s*"([^"]+)",\s*([^,]+),\s*([^,]+),\s*([^)]+)\)'
        r'|AudioParameterBool>\(\s*juce::ParameterID\{\s*ParamId::(\w+),\s*1\s*\},\s*"([^"]+)",\s*(true|false)\)',
        re.S,
    )
    cut_lo, cut_hi = grab("src/core/ParamLayout.cpp", r"NormalisableRange<float>\(\s*(\d+)\.?f,\s*(\d+)\.?f,", 2)

    def f(s: str) -> float:
        return float(s.strip().rstrip("fF"))

    for m in pattern.finditer(txt):
        if m.group(1):
            sym, name = m.group(1), m.group(2)
            pid = id_map[sym]
            params.append(Param(pid, name, "Float", f(m.group(3)), f(m.group(4)), f(m.group(5)), f(m.group(6)),
                                classify(sym), kind_of(pid)))
        elif m.group(7):
            sym, name = m.group(7), m.group(8)
            pid = id_map[sym]
            params.append(Param(pid, name, "Log Hz", cut_lo, cut_hi, 0.0, f(m.group(9)), classify(sym), kind_of(pid)))
        elif m.group(10):
            sym, name = m.group(10), m.group(11)
            pid = id_map[sym]
            params.append(Param(pid, name, "Int", f(m.group(12)), f(m.group(13)), 1.0, f(m.group(14)),
                                classify(sym), "int"))
        elif m.group(15):
            sym, name = m.group(15), m.group(16)
            pid = id_map[sym]
            params.append(Param(pid, name, "Bool", 0.0, 1.0, 1.0, 1.0 if m.group(17) == "true" else 0.0,
                                classify(sym), "bool"))
    return params


def extract_midi_presets(id_map: dict[str, str]) -> dict[str, list[tuple[int, str]]]:
    txt = read_text("src/core/MidiControllerPresets.h")
    names_block = re.search(r"kNames\[NUM_PRESETS\]\s*=\s*\{(.*?)\};", txt, re.S)
    names = re.findall(r'"([^"]+)"', names_block.group(1)) if names_block else []
    enum_block = re.search(r"enum class PresetId\s*\{(.*?)\};", txt, re.S)
    keys = re.findall(r"(\w+)\s*=\s*\d+", enum_block.group(1)) if enum_block else []
    if len(names) != len(keys) or not names:
        raise SourceDrift("MidiControllerPresets.h: preset names and ids do not match")
    presets: dict[str, list[tuple[int, str]]] = {}
    for key, label in zip(keys, names):
        m = re.search(rf"case\s+PresetId::{key}:(.*?)break;", txt, re.S)
        if not m:
            raise SourceDrift(f"MidiControllerPresets.h: case for {key} not found")
        entries: list[tuple[int, str]] = []
        for em in re.finditer(r'\{\s*(\d+),\s*(?:ParamId::(\w+)|"([^"]+)")\s*\}', m.group(1)):
            pid = id_map.get(em.group(2), em.group(2)) if em.group(2) else em.group(3)
            entries.append((int(em.group(1)), pid))
        presets[label] = sorted(entries)
    return presets


def extract_lfo() -> dict[str, object]:
    txt = read_text("src/core/BeatLfo.h")
    rates = re.findall(r'"([^"]+)"', re.search(r"kNames\[NUM_RATES\]\s*=\s*\{([^}]+)\}", txt).group(1))
    waves = re.findall(r'"([^"]+)"', re.search(r"kNames\[NUM_WAVES\]\s*=\s*\{([^}]+)\}", txt).group(1))
    beats = re.findall(r"[\d.]+", re.search(r"kRateBeats\[NUM_RATES\]\s*=\s*\{([^}]+)\}", txt).group(1))
    t_block = re.search(r"kTargets\[NUM_CH\]\[2\]\s*=\s*\{(.*?)\};", txt, re.S).group(1)
    targets = re.findall(r'\{\s*"([^"]+)",\s*"([^"]+)"\s*\}', t_block)
    return {"rates": rates, "waves": waves, "beats": [float(b) for b in beats], "targets": targets}


def extract_sampler() -> dict[str, list[str]]:
    txt = read_text("src/core/ChaosSampleBus.h")
    banks = re.findall(r'"([^"]+)"', re.search(r"bankName.*?\{([^}]+)\}", txt, re.S).group(1))
    loops = re.findall(r'"([^"]+)"', re.search(r"loopModeName.*?\{([^}]+)\}", txt, re.S).group(1))
    steps = [int(x) for x in re.search(r"kLoopSteps\[5\]\s*=\s*\{([^}]+)\}", txt).group(1).split(",")]
    semis = [float(x) for x in re.search(r"kSemis\[6\]\s*=\s*\{([^}]+)\}", txt).group(1).split(",")]
    return {"banks": banks, "loops": loops, "loop_steps": steps, "semis": semis}


def extract_chaosillator() -> dict[str, list[str]]:
    txt = read_text("src/core/Chaosillator.h")

    def names(var: str) -> list[str]:
        return re.findall(r'"([^"]+)"', re.search(rf"{var}\[[A-Za-z]*\]\s*=\s*\{{([^}}]+)\}}", txt).group(1))

    return {"targets": names("kNames", ) if False else re.findall(
                r'"([^"]+)"', re.search(r"targetName.*?\{(.*?)\};", txt, re.S).group(1)),
            "modes": re.findall(r'"([^"]+)"', re.search(r"modeName.*?\{([^}]+)\}", txt, re.S).group(1)),
            "x": re.findall(r'"([^"]+)"', re.search(r"kX\[ModeCount\]\s*=\s*\{([^}]+)\}", txt).group(1)),
            "y": re.findall(r'"([^"]+)"', re.search(r"kY\[ModeCount\]\s*=\s*\{([^}]+)\}", txt).group(1))}


def extract_themes() -> list[str]:
    txt = read_text("src/ui/SpaceLookAndFeel.h")
    m = re.search(r"static\s+const\s+ThemePalette\s+kThemes\[NUM_THEMES\]\s*=\s*\{(.*?)\n\s*\};", txt, re.S)
    if not m:
        raise SourceDrift("SpaceLookAndFeel.h: kThemes not found")
    return re.findall(r'^\s*"([A-Z0-9 -]+)",', m.group(1), re.M)


def extract_knob_styles() -> list[str]:
    txt = read_text("src/ui/SpaceLookAndFeel.h")
    m = re.search(r"kNames\[NUM_KNOB_STYLES\]\s*=\s*\{(.*?)\};", txt, re.S)
    return re.findall(r'"([^"]+)"', m.group(1))


def extract_viz_modes() -> list[str]:
    txt = read_text("src/ui/SpaceLookAndFeel.h")
    m = re.search(r"kVizNames\[NUM_VIZ_MODES\]\s*=\s*\{(.*?)\};", txt, re.S)
    return re.findall(r'"([^"]+)"', m.group(1))


def extract_zoom() -> tuple[float, float]:
    lo, hi = grab("src/core/UserPrefs.h", r"z >= " + NUM + r" && z <= " + NUM, 2)
    return lo, hi


def extract_factory_presets() -> list[tuple[str, float]]:
    txt = read_text("src/core/FactoryPresets.h")
    body = txt[txt.index("static const std::array<Preset"):]
    out: list[tuple[str, float]] = []
    for m in re.finditer(r'Preset\{\s*"([^"]+)".*?\n\s*(-?\d+(?:\.\d+)?)f\s*//\s*loudness trim', body, re.S):
        out.append((m.group(1), float(m.group(2))))
    count = len(re.findall(r"^\s*Preset\{", body, re.M))
    if len(out) != count:
        raise SourceDrift("FactoryPresets.h: could not read the loudness trim of every preset")
    return out


def extract_channel_fx() -> list[tuple[str, str]]:
    txt = read_text("src/core/ChannelInsertFx.h")
    m = re.search(r"kTips\[NUM_CHANNELS\]\[2\]\s*=\s*\{(.*?)\};", txt, re.S)
    if not m:
        raise SourceDrift("ChannelInsertFx.h: kTips not found")
    return re.findall(r'\{\s*"([^"]+)",\s*"([^"]+)"\s*\}', m.group(1))


def extract_slot_fx() -> dict[str, list[str]]:
    txt = read_text("src/core/SlotOneShotFx.h")
    tm = re.search(r"kNames\[TypeCount\]\s*=\s*\{(.*?)\};", txt, re.S)
    mm = re.search(r"kModes\[ModeCount\]\s*=\s*\{(.*?)\};", txt, re.S)
    if not (tm and mm):
        raise SourceDrift("SlotOneShotFx.h: typeName or modeName table not found")
    return {
        "types": re.findall(r'"([^"]+)"', tm.group(1)),
        "modes": re.findall(r'"([^"]+)"', mm.group(1)),
    }


def extract_release_date() -> str:
    txt = read_text("CHANGELOG.md")
    m = re.search(r"##\s+\[[0-9.]+\]\s*-\s*([0-9]{4}-[0-9]{2}-[0-9]{2})", txt)
    return m.group(1) if m else "2026-12-01"


def extract_acid_scales() -> list[tuple[str, list[int]]]:
    txt = read_text("src/Sequencer.h")
    names = re.findall(r'case\s+\d+:\s*return\s+"([A-Z0-9]+)";', txt)
    m = re.search(r"kScales\[4\]\[8\]\s*=\s*\{(.*?)\};", txt, re.S)
    rows = re.findall(r"\{([^}]+)\}", m.group(1)) if m else []
    comments = re.findall(r"//\s*(.+)$", m.group(1), re.M) if m else []
    out = []
    for n, r in zip(names, rows):
        out.append((n, [int(x.strip()) for x in r.split(",") if x.strip()]))
    return out


def extract_delay_sync() -> list[tuple[int, str, float]]:
    ids = read_text("src/core/ParamIds.h")
    m = re.search(r'DELAY_SYNC\s*=\s*"delay_sync";\s*//\s*(.+)', ids)
    pairs = re.findall(r"(\d)=([\w/]+)", m.group(1)) if m else []
    mul = [float(x) for x in re.search(r"divMul\[\]\s*=\s*\{([^}]+)\}", read_text(PP)).group(1).replace("f", "").split(",")]
    if len(pairs) != len(mul):
        raise SourceDrift("delay sync names (ParamIds.h) and multipliers (PluginProcessor.cpp) differ")
    return [(int(i), name, mul[int(i)]) for i, name in pairs]


def extract_fx_names(ch_fx: list[tuple[str, str]]) -> list[tuple[str, str]]:
    return [(a.split(": ", 1)[-1], b.split(": ", 1)[-1]) for a, b in ch_fx]


def extract_shortcuts() -> None:
    """Guard: the keys the manual documents are still handled in OldSchoolBoxView::keyPressed."""
    txt = read_text("src/PluginEditor.cpp")
    body = txt[txt.index("bool OldSchoolBoxView::keyPressed"):]
    body = body[:body.index("void OldSchoolBoxView::refreshSceneVisuals")]
    for needle in ["spaceKey", "tabKey", "escapeKey", "upKey", "downKey", "'['", "']'"]:
        if needle not in body:
            raise SourceDrift(f"PluginEditor.cpp: shortcut {needle} no longer handled")
    guard("src/PluginEditor.cpp", 'kNames[4] = { "ALL ON", "NO KICK", "DRUMS ONLY", "ACID ONLY" };',
          "static constexpr uint8_t kMasks[4] = { 0x00u, 0x01u, 0xC0u, 0x3Fu };")


def extract_mute_groups() -> list[tuple[str, int]]:
    txt = read_text("src/PluginEditor.cpp")
    masks = re.search(r"kMasks\[4\]\s*=\s*\{([^}]+)\}", txt).group(1)
    names = re.search(r'kNames\[4\]\s*=\s*\{([^}]+)\}', txt[txt.index("Quantized Mute Groups"):]).group(1)
    return list(zip(re.findall(r'"([^"]+)"', names), [int(x.strip().rstrip("uU"), 16) for x in masks.split(",")]))


# ---------------------------------------------------------------------------
# Host text: a Python mirror of src/core/ParamText.h (toText), checked against the
# strings asserted in tests/state_probe.cpp by `--self-check`.
# ---------------------------------------------------------------------------
def lround(x: float) -> int:
    return int(math.floor(abs(x) + 0.5)) * (1 if x >= 0 else -1)


NOTE_NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


class HostText:
    def __init__(self, k: dict):
        self.bypass = k["pt_bypass"][0]
        self.silent = k["pt_silent"][0] * 1e-4
        self.drive_off = k["pt_drive_off"][0]
        self.wash_lp_top, self.wash_lp_end = 18000.0, 160.0
        self.wash_hp_start, self.wash_hp_gain = k["wash_hp"]

    def dj_hz(self, v: float) -> float:
        a = abs(v)
        if v < 0.0:
            return self.wash_lp_top * math.pow(self.wash_lp_end / self.wash_lp_top, a)
        return self.wash_hp_start * math.pow(self.wash_hp_gain, a)

    @staticmethod
    def note(hz: float) -> str:
        if hz <= 8.0:
            return ""
        midi = min(127, max(0, lround(69.0 + 12.0 * math.log2(hz / 440.0))))
        return NOTE_NAMES[midi % 12] + str(midi // 12 - 1)

    @staticmethod
    def hz_text(hz: float) -> str:
        if hz >= 1000.0:
            return f"{hz / 1000.0:.2f} kHz"
        if hz < 100.0:
            return f"{hz:.1f} Hz"
        return f"{lround(hz)} Hz"

    @staticmethod
    def db_text(db: float, decimals: int) -> str:
        scale = 10.0 ** decimals
        r = lround(db * scale) / scale
        if r == 0.0:
            r = 0.0
        n = f"{r:.{decimals}f}" if decimals > 0 else str(int(r))
        return ("+" if r > 0.0 else "") + n + " dB"

    def text(self, kind: str, v: float, slope: float = 0.0, decimals: int = 0) -> str:
        if kind == "Hz":
            scale = 10.0 ** decimals
            shown = lround(v * scale) / scale
            note = self.note(shown)
            hz = f"{shown:.{decimals}f}" if decimals > 0 else str(int(shown))
            return hz + " Hz" + (f" ({note})" if note else "")
        if kind == "Cutoff":
            return self.hz_text(v)
        if kind == "Seconds":
            ms = v * 1000.0
            if lround(ms) >= 1000:
                return f"{v:.2f} s"
            return f"{lround(ms)} ms"
        if kind == "Gain":
            return "-inf dB" if v <= self.silent else self.db_text(20.0 * math.log10(v), 1)
        if kind == "Pan":
            p = lround((v - 0.5) * 200.0)
            if p == 0:
                return "C"
            return ("L " if p < 0 else "R ") + f"{abs(p)}%"
        if kind == "DjFilter":
            if abs(v) <= self.bypass:
                return "BYPASS"
            return ("LP " if v < 0.0 else "HP ") + self.hz_text(self.dj_hz(v))
        if kind == "Drive":
            if v < self.drive_off:
                return "Off"
            return self.db_text(20.0 * math.log10(1.0 + slope * v), 1)
        if kind == "Db":
            return self.db_text(v, 1)
        return f"{lround(v * 100.0)}%"


UNIT_LABEL = {
    "Hz": "Hz (note)", "Cutoff": "Hz (log)", "Seconds": "s", "Gain": "dB", "Db": "dB", "Pan": "L/C/R",
    "DjFilter": "LP/HP Hz", "Drive": "dB", "Percent": "%", "int": "index", "bool": "Off/On",
}


def self_check(ht: HostText) -> None:
    """Expected strings are the ones asserted by testParamTextRoundTrip in tests/state_probe.cpp."""
    cases = [
        (("Seconds", 0.45, 0.0, 0), "450 ms"), (("Seconds", 2.0, 0.0, 0), "2.00 s"),
        (("Gain", 0.8, 0.0, 0), "-1.9 dB"), (("Gain", 0.0, 0.0, 0), "-inf dB"),
        (("Gain", 1.0, 0.0, 0), "0.0 dB"), (("Gain", 0.995, 0.0, 0), "0.0 dB"), (("Gain", 1.25, 0.0, 0), "+1.9 dB"),
        (("Drive", 1.0, 7.5, 0), "+18.6 dB"), (("Drive", 0.0, 7.5, 0), "Off"),
        (("Drive", 1.0, 5.0, 0), "+15.6 dB"), (("Drive", 0.3, 11.0, 0), "+12.7 dB"),
        (("Cutoff", 20.0, 0.0, 0), "20.0 Hz"), (("Cutoff", 450.0, 0.0, 0), "450 Hz"),
        (("Hz", 60.0, 0.0, 1), "60.0 Hz (B1)"),
        (("DjFilter", 0.0, 0.0, 0), "BYPASS"), (("DjFilter", 0.5, 0.0, 0), "HP 513 Hz"),
        (("DjFilter", -1.0, 0.0, 0), "LP 160 Hz"),
        (("Pan", 0.5, 0.0, 0), "C"), (("Pan", 0.2, 0.0, 0), "L 60%"), (("Percent", 0.5, 0.0, 0), "50%"),
    ]
    bad = [(c, ht.text(*c[0]), c[1]) for c in cases if ht.text(*c[0]) != c[1]]
    if bad:
        raise SystemExit(f"host text mirror disagrees with tests/state_probe.cpp: {bad}")
    print(f"self-check: {len(cases)} host-text strings match tests/state_probe.cpp")


# ---------------------------------------------------------------------------
# Data bundle
# ---------------------------------------------------------------------------
def build_data() -> dict:
    run_guards()
    k = load_constants()
    ids = extract_param_ids()
    buses, midi = extract_buses()
    params = extract_params(ids, buses)
    kinds = extract_param_text_kinds()
    ch_fx = extract_channel_fx()
    data = {
        "k": k,
        "cmake": extract_cmake(),
        "ids": ids,
        "buses": buses,
        "midi": midi,
        "titles": extract_channel_titles(),
        "params": params,
        "kinds": kinds,
        "midi_presets": extract_midi_presets(ids),
        "lfo": extract_lfo(),
        "sampler": extract_sampler(),
        "xy": extract_chaosillator(),
        "themes": extract_themes(),
        "knob_styles": extract_knob_styles(),
        "viz": extract_viz_modes(),
        "zoom": extract_zoom(),
        "presets": extract_factory_presets(),
        "scales": extract_acid_scales(),
        "channel_fx": extract_fx_names(ch_fx),
        "slot_fx": extract_slot_fx(),
        "delay_sync": extract_delay_sync(),
        "mute_groups": extract_mute_groups(),
        "date": extract_release_date(),
        "ht": HostText(k),
    }
    extract_shortcuts()
    return data


# ---------------------------------------------------------------------------
# Output
# ---------------------------------------------------------------------------
def write_if_changed(path: pathlib.Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    if not path.exists() or path.read_text(encoding="utf-8") != text:
        path.write_text(text, encoding="utf-8")


def build_diagrams(data: dict) -> dict[str, str]:
    out: dict[str, str] = {}
    for lang in ("en", "it"):
        out.update(manual_content.diagrams_for(lang, data, manual_diagrams))
    return out


def main() -> int:
    ap = argparse.ArgumentParser(description="Procedurally generate OldSchoolBox EN/IT manuals from C++ sources.")
    ap.add_argument("--pdf", action="store_true", help="Also compile hardware-styled PDFs via pandoc + typst.")
    ap.add_argument("--out-dir", type=pathlib.Path, default=ROOT / "build", help="Output directory for generated PDFs.")
    ap.add_argument("--tag", type=str, default="", help="Override version tag in PDF filename (e.g. v0.8.5).")
    ap.add_argument("--self-check", action="store_true", help="Check the host-text mirror against tests/state_probe.cpp and exit.")
    args = ap.parse_args()

    data = build_data()
    if args.self_check:
        self_check(data["ht"])
        return 0
    self_check(data["ht"])

    diagrams = build_diagrams(data)
    for name, svg in diagrams.items():
        write_if_changed(DIAGRAM_DIR / name, svg)
    expected = set(diagrams)
    for stale in sorted(DIAGRAM_DIR.glob("*.svg")):
        if stale.name not in expected:
            stale.unlink()

    md = {lang: manual_content.build_manual(lang, data, img_prefix="") for lang in ("en", "it")}
    md_en = MANUAL_DIR / "OldSchoolBox-Manual-EN.md"
    md_it = MANUAL_DIR / "OldSchoolBox-Manual-IT.md"
    write_if_changed(md_en, md["en"])
    write_if_changed(md_it, md["it"])
    n_params = len(data["params"])
    print(f"Generated Markdown manuals ({n_params} APVTS params, {len(data['themes'])} themes, "
          f"{len(data['midi_presets'])} MIDI presets, {len(diagrams)} diagrams):")
    print(f"  - {md_en.relative_to(ROOT)}")
    print(f"  - {md_it.relative_to(ROOT)}")
    print(f"  - {DIAGRAM_DIR.relative_to(ROOT)}/ ({len(diagrams)} SVG files)")

    if args.pdf:
        tag = args.tag.strip() or f"v{data['cmake']['version']}"
        args.out_dir.mkdir(parents=True, exist_ok=True)
        tpl = ROOT / "scripts" / "manual_template.typ"
        for code, lang in (("EN", "en"), ("IT", "it")):
            pdf_out = args.out_dir / f"OldSchoolBox-{tag}-Manual-{code}.pdf"
            # The PDF text differs from the Markdown only in how a diagram is embedded: GitHub
            # needs a path relative to the .md file, Typst runs from the repository root.
            text = manual_content.build_manual(lang, data, img_prefix="docs/manual/", pdf=True)
            cmd = [
                "pandoc", "-f", "markdown-implicit_figures", "-",
                "--wrap=none",
                "--pdf-engine=typst",
                f"--template={tpl}",
                "--resource-path", str(ROOT),
                "-o", str(pdf_out),
            ]
            subprocess.run(cmd, check=True, cwd=str(ROOT), input=text.encode("utf-8"))
            print(f"  - {pdf_out} ({pdf_out.stat().st_size // 1024} KB)")

    return 0


if __name__ == "__main__":
    sys.exit(main())
