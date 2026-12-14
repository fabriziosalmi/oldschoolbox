#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>
#include "../voices/DspConstants.h"
#include "HalfBand2x.h"

// Per-Channel Insert FX Bank (8 channels x 2 toggleable icon FX, 100% RT-safe).
// Every FX uses 5 ms anti-click ramps, zero runtime allocations, NaN/Inf guards,
// and natural tail preservation on delay/reverb FX when switched off.
//
// Channel mapping:
//   CH 0 KICK  : FX1 = Hard Tekno Over-Clip (2x OS >85 Hz) | FX2 = Build-Up HPF 180 Hz
//   CH 1 SNARE : FX1 = Short Dub Room/Plate (0.55 s)       | FX2 = SP-1200 Crunch (6-bit)
//   CH 2 HATS  : FX1 = Stereo Beat Auto-Pan                | FX2 = Metallic Phaser Sweep
//   CH 3 TOM   : FX1 = Tribal Dub Delay 3/16 (BPM sync)    | FX2 = Analog Tape Drive
//   CH 4 PERC1 : FX1 = Jet Flanger (Hermite 4-pt)          | FX2 = Dub Delay 2/3 beat (BPM sync)
//   CH 5 PERC2 : FX1 = Jet Flanger (Hermite 4-pt)          | FX2 = Dub Delay 2/3 beat (BPM sync)
//   CH 6 BASS1 : FX1 = RAT Acid Overdrive (2x OS)          | FX2 = Bass HPF 135 Hz
//   CH 7 BASS2 : FX1 = RAT Acid Overdrive (2x OS)          | FX2 = Bass HPF 135 Hz
class ChannelInsertFx
{
public:
    static constexpr int NUM_CHANNELS = 8;

    static const char* fxTooltip(int ch, int slot) noexcept
    {
        static const char* kTips[NUM_CHANNELS][2] = {
            { "KICK FX1: Hard Tekno Over-Clip (2x OS >85 Hz, sub intact)", "KICK FX2: Build-Up HPF 180 Hz (instant low-cut)" },
            { "SNARE FX1: Short Dub Plate / Room (0.55 s)",                "SNARE FX2: SP-1200 Crunch (6-bit / grit)" },
            { "HATS FX1: Stereo Beat Auto-Pan (L/R motion)",               "HATS FX2: Metallic Phaser Sweep (2-bar)" },
            { "TOM FX1: Tribal Dub Delay 3/16 (BPM synced)",               "TOM FX2: Analog Tape Drive (warm saturation)" },
            { "PERC 1 FX1: Jet Flanger (beat-synced Hermite)",             "PERC 1 FX2: Dub Delay 2/3 Beat (BPM synced)" },
            { "PERC 2 FX1: Jet Flanger (beat-synced Hermite)",             "PERC 2 FX2: Dub Delay 2/3 Beat (BPM synced)" },
            { "BASS FX1: RAT Acid Overdrive (2x OS diode clip)",           "BASS FX2: Bass Filter HPF 135 Hz (kick clearance)" },
            { "ACID FX1: RAT Acid Overdrive (2x OS diode clip)",           "ACID FX2: Bass Filter HPF 135 Hz (kick clearance)" }
        };
        const int c = std::clamp(ch, 0, NUM_CHANNELS - 1);
        const int s = std::clamp(slot, 0, 1);
        return kTips[c][s];
    }

    void prepare(double sr)
    {
        sampleRate = std::max(8000.0, sr);
        rampStep   = static_cast<float>(1.0 / (0.005 * sampleRate)); // 5 ms anti-click ramp
        dcAlpha    = static_cast<float>(std::exp(-Dsp::TWO_PI * 18.0 / sampleRate));
        split85Alpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 85.0 / sampleRate));
        hp180Alpha = static_cast<float>(std::exp(-Dsp::TWO_PI * 180.0 / sampleRate));
        hp135Alpha = static_cast<float>(std::exp(-Dsp::TWO_PI * 135.0 / sampleRate));
        hp280Alpha = static_cast<float>(std::exp(-Dsp::TWO_PI * 280.0 / sampleRate));
        lp5500Alpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 5500.0 / sampleRate));
        lpSnareDampAlpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 6500.0 / sampleRate));
        lpFlangeDampAlpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 12000.0 / sampleRate));
        delSmoothAlpha = 1.0f - static_cast<float>(std::exp(-1.0 / (0.025 * sampleRate)));
        snareTailDecay = static_cast<float>(std::exp(-1.0 / (0.015 * sampleRate)));
        delTailDecay   = static_cast<float>(std::exp(-1.0 / (0.0227 * sampleRate)));
        isVoicingSr    = std::abs(sampleRate - VOICING_SR) < 1.0e-6;
        voicingPlainAlpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 13400.0 / sampleRate));
        voicingAdaaAlpha  = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 17500.0 / sampleRate));

        // HATS phaser feedback delay: one sample at the 44.1 kHz voicing rate (22.7 us), kept constant
        // in time. 4-point Lagrange on past outputs only (taps phFbTap .. phFbTap + 3); at 44.1 kHz the
        // weights are exactly 1, 0, 0, 0, so the phaser is bit-identical there.
        {
            const double d = std::clamp(sampleRate / 44100.0, 1.0, 12.0);
            phFbTap = std::max(1, static_cast<int>(std::floor(d)) - 1);
            const double x = d - phFbTap;
            for (int k = 0; k < 4; ++k)
            {
                double w = 1.0;
                for (int m = 0; m < 4; ++m)
                    if (m != k) w *= (x - m) / static_cast<double>(k - m);
                phFbW[static_cast<size_t>(k)] = static_cast<float>(w);
            }
        }

        // Snare short room combs (4 prime-ish ms lengths)
        static constexpr double kCombMs[4] = { 17.3, 23.1, 29.7, 37.9 };
        // Right-channel decorrelation offset: 11 samples at the 44.1 kHz voicing rate (0.25 ms),
        // kept constant in time so the room width does not narrow at 96 kHz.
        const int rightOffset = static_cast<int>(std::round(11.0 * sampleRate / 44100.0));
        snareCombMaxLen = 0;
        for (int k = 0; k < 4; ++k)
        {
            const int len = std::max(8, static_cast<int>(std::round(kCombMs[k] * 0.001 * sampleRate)));
            snareCombL[static_cast<size_t>(k)].assign(static_cast<size_t>(len), 0.0f);
            snareCombR[static_cast<size_t>(k)].assign(static_cast<size_t>(len + rightOffset), 0.0f);
            snareCombMaxLen = std::max(snareCombMaxLen, len + rightOffset);
            snareCombPosL[static_cast<size_t>(k)] = 0;
            snareCombPosR[static_cast<size_t>(k)] = 0;
        }

        // Delay buffers (up to 1.6 s -> covers 2/3 beat down to 40 BPM) for Tom (ch 3), Perc1 (ch 4), Perc2 (ch 5)
        const int maxDel = std::max(64, static_cast<int>(std::ceil(sampleRate * 1.6)) + 8);
        for (int d = 0; d < 3; ++d)
        {
            auto& dl = delays[static_cast<size_t>(d)];
            dl.bufL.assign(static_cast<size_t>(maxDel), 0.0f);
            dl.bufR.assign(static_cast<size_t>(maxDel), 0.0f);
            dl.size = maxDel;
            dl.writePos = 0;
            dl.smDelay = -1.0f;
        }

        // Flanger buffers (~16 ms) for Perc1 (0) and Perc2 (1)
        const int maxFl = std::max(32, static_cast<int>(std::ceil(sampleRate * 0.016)) + 8);
        for (int f = 0; f < 2; ++f)
        {
            auto& fl = flangers[static_cast<size_t>(f)];
            fl.bufL.assign(static_cast<size_t>(maxFl), 0.0f);
            fl.bufR.assign(static_cast<size_t>(maxFl), 0.0f);
            fl.size = maxFl;
            fl.writePos = 0;
        }

        resetStates();
    }

    void resetStates()
    {
        for (auto& st : chState) st = {};
        for (int k = 0; k < 4; ++k)
        {
            std::fill(snareCombL[static_cast<size_t>(k)].begin(), snareCombL[static_cast<size_t>(k)].end(), 0.0f);
            std::fill(snareCombR[static_cast<size_t>(k)].begin(), snareCombR[static_cast<size_t>(k)].end(), 0.0f);
            snareCombPosL[static_cast<size_t>(k)] = 0;
            snareCombPosR[static_cast<size_t>(k)] = 0;
            snareDampL[static_cast<size_t>(k)] = 0.0f;
            snareDampR[static_cast<size_t>(k)] = 0.0f;
        }
        for (auto& dl : delays)
        {
            std::fill(dl.bufL.begin(), dl.bufL.end(), 0.0f);
            std::fill(dl.bufR.begin(), dl.bufR.end(), 0.0f);
            dl.writePos = 0;
            dl.smDelay = -1.0f;
            dl.hpL = dl.hpPrevL = dl.hpR = dl.hpPrevR = dl.lpL = dl.lpR = 0.0f;
            dl.tailPeak = 0.0f;
            dl.tailHold = 0;
            dl.contentHold = 0;
        }
        for (auto& fl : flangers)
        {
            std::fill(fl.bufL.begin(), fl.bufL.end(), 0.0f);
            std::fill(fl.bufR.begin(), fl.bufR.end(), 0.0f);
            fl.writePos = 0;
            fl.lpL = fl.lpR = 0.0f;
            fl.contentHold = 0;
        }
        snareTailPeak = 0.0f;
        snareTailHold = 0;
        snareContentHold = 0;
    }

    // True while the room (snare) or dub delay (tom, perc 1, perc 2) of a channel still holds
    // audible echoes. The processor keeps running the channel's insert chain on silence while
    // this is true, so tails ring out after the voice has finished instead of freezing and
    // resuming on the next hit. Based on what was written into the line during the last delay
    // period, not on the output peak, which dips between echoes.
    bool hasAudibleTail(int ch) const noexcept
    {
        if (ch == 0)
        {
            const auto& st = chState[0];
            return st.env1 > 0.0f && (std::abs(st.dcOutL) > 5.0e-5f || std::abs(st.dcOutR) > 5.0e-5f);
        }
        if (ch == 1) return snareContentHold > 0;
        if (ch == 3)
        {
            const auto& st = chState[3];
            return delays[0].contentHold > 0
                || (st.env2 > 0.0f && (std::abs(st.dcOutL) > 5.0e-5f || std::abs(st.dcOutR) > 5.0e-5f));
        }
        if (ch == 4 || ch == 5)
            return delays[static_cast<size_t>(ch - 3)].contentHold > 0
                || flangers[static_cast<size_t>(ch - 4)].contentHold > 0;
        if (ch == 6 || ch == 7)
        {
            const auto& st = chState[static_cast<size_t>(ch)];
            return st.env1 > 0.0f && (std::abs(st.dcOutL) > 5.0e-5f || std::abs(st.dcOutR) > 5.0e-5f);
        }
        return false;
    }

    bool isEnabled(int ch, int slot) const noexcept
    {
        const int c = std::clamp(ch, 0, NUM_CHANNELS - 1);
        return (slot == 0)
            ? fx1On[static_cast<size_t>(c)].load(std::memory_order_relaxed)
            : fx2On[static_cast<size_t>(c)].load(std::memory_order_relaxed);
    }

    void setEnabled(int ch, int slot, bool on) noexcept
    {
        const int c = std::clamp(ch, 0, NUM_CHANNELS - 1);
        if (slot == 0) fx1On[static_cast<size_t>(c)].store(on, std::memory_order_release);
        else           fx2On[static_cast<size_t>(c)].store(on, std::memory_order_release);
    }

    void toggle(int ch, int slot) noexcept
    {
        setEnabled(ch, slot, !isEnabled(ch, slot));
    }

    uint8_t getMask(int slot) const noexcept
    {
        uint8_t m = 0;
        for (int c = 0; c < NUM_CHANNELS; ++c)
            if (isEnabled(c, slot)) m |= static_cast<uint8_t>(1u << c);
        return m;
    }

    void setMask(int slot, uint8_t mask) noexcept
    {
        for (int c = 0; c < NUM_CHANNELS; ++c)
            setEnabled(c, slot, ((mask >> c) & 1u) != 0);
    }

    // Block-rate fast-skip check: avoids per-sample atomic loads when both inserts are off and idle
    bool isChannelIdleOff(int ch) const noexcept
    {
        if (ch < 0 || ch >= NUM_CHANNELS) return true;
        const size_t ci = static_cast<size_t>(ch);
        const auto& st = chState[ci];
        return !fx1On[ci].load(std::memory_order_relaxed)
            && !fx2On[ci].load(std::memory_order_relaxed)
            && st.env1 <= 0.0f && st.env2 <= 0.0f
            && !hasAudibleTail(ch);
    }

    // Audio thread: advance FX1/FX2 toggle ramps while voice & tail are idle so switching
    // an insert ON/OFF during silence settles cleanly before the next transient attack.
    void advanceRampsWhenIdle(int ch, int numSamples) noexcept
    {
        if (ch < 0 || ch >= NUM_CHANNELS || numSamples <= 0) return;
        const size_t ci = static_cast<size_t>(ch);
        auto& st = chState[ci];
        const float delta = rampStep * static_cast<float>(numSamples);
        const bool want1 = fx1On[ci].load(std::memory_order_relaxed);
        const bool want2 = fx2On[ci].load(std::memory_order_relaxed);
        st.env1 = want1 ? std::min(1.0f, st.env1 + delta) : std::max(0.0f, st.env1 - delta);
        st.env2 = want2 ? std::min(1.0f, st.env2 + delta) : std::max(0.0f, st.env2 - delta);
    }

    // Pre-fader mono saturation / EQ insert stage (runs before channel VOL/PAN so drive
    // threshold is 100% independent of fader level and 2x OS runs once on mono instead of L+R).
    // Covers: CH0 FX1/FX2, CH1 FX2 (Crunch), CH3 FX2 (Tape), CH6/7 FX1/FX2 (RAT/HPF135).
    void processPreFaderMono(int ch, float& s) noexcept
    {
        if (ch < 0 || ch >= NUM_CHANNELS) return;
        if (ch == 2 || ch == 4 || ch == 5) return;
        const size_t ci = static_cast<size_t>(ch);
        auto& st = chState[ci];

        if (!std::isfinite(s)) s = 0.0f;

        if (ch == 0)
        {
            const bool want1 = fx1On[ci].load(std::memory_order_relaxed);
            const bool want2 = fx2On[ci].load(std::memory_order_relaxed);
            if (!want1 && !want2 && st.env1 <= 0.0f && st.env2 <= 0.0f) return;
            st.env1 = want1 ? std::min(1.0f, st.env1 + rampStep) : std::max(0.0f, st.env1 - rampStep);
            st.env2 = want2 ? std::min(1.0f, st.env2 + rampStep) : std::max(0.0f, st.env2 - rampStep);

            if (st.env1 > 0.0f)
            {
                st.lp1L += split85Alpha * (s - st.lp1L);
                auto clipHi = [](float x) noexcept {
                    const float v = x * 3.8f;
                    return fastTanh(v + 0.14f * x * x) * 0.72f;
                };
                const float hi = voicingPlain(oversample2x(s - st.lp1L, st.upL, st.dnL, clipHi), st.toneL);
                const float sum = st.lp1L + hi;
                st.dcOutL = (sum - st.dcPrevL) + dcAlpha * st.dcOutL; st.dcPrevL = sum;
                s += st.env1 * (st.dcOutL - s);
            }
            if (st.env2 > 0.0f)
            {
                st.hp1L = hp180Alpha * (st.hp1L + s - st.hp1PrevL); st.hp1PrevL = s;
                st.hp2L = hp180Alpha * (st.hp2L + st.hp1L - st.hp2PrevL); st.hp2PrevL = st.hp1L;
                s += st.env2 * (st.hp2L - s);
            }
        }
        else if (ch == 1)
        {
            const bool want2 = fx2On[ci].load(std::memory_order_relaxed);
            if (!want2 && st.env2 <= 0.0f) return;
            st.env2 = want2 ? std::min(1.0f, st.env2 + rampStep) : std::max(0.0f, st.env2 - rampStep);
            if (st.env2 > 0.0f)
            {
                st.phase += static_cast<float>(14000.0 / sampleRate);
                if (st.phase >= 1.0f)
                {
                    st.phase -= std::floor(st.phase);
                    st.holdL = std::round(s * 24.0f) / 24.0f;
                }
                const float cr = fastTanh(st.holdL * 1.65f) * 0.85f;
                s += st.env2 * (cr - s);
            }
        }
        else if (ch == 3)
        {
            const bool want2 = fx2On[ci].load(std::memory_order_relaxed);
            if (!want2 && st.env2 <= 0.0f) return;
            st.env2 = want2 ? std::min(1.0f, st.env2 + rampStep) : std::max(0.0f, st.env2 - rampStep);
            if (st.env2 > 0.0f)
            {
                auto tape = [&st](float x) noexcept { return (fastTanhAdaa(2.8 * x + kShaperBias, st.adaaU1L, st.adaaF1L) - fastTanh(0.14f)) * 0.72f; };
                const float d = voicingAdaa(oversample2x(s, st.upL, st.dnL, tape), st.toneL);
                st.dcOutL = (d - st.dcPrevL) + dcAlpha * st.dcOutL; st.dcPrevL = d;
                s += st.env2 * (st.dcOutL - s);
            }
        }
        else if (ch == 6 || ch == 7)
        {
            const bool want1 = fx1On[ci].load(std::memory_order_relaxed);
            const bool want2 = fx2On[ci].load(std::memory_order_relaxed);
            if (!want1 && !want2 && st.env1 <= 0.0f && st.env2 <= 0.0f) return;
            st.env1 = want1 ? std::min(1.0f, st.env1 + rampStep) : std::max(0.0f, st.env1 - rampStep);
            st.env2 = want2 ? std::min(1.0f, st.env2 + rampStep) : std::max(0.0f, st.env2 - rampStep);
            if (st.env1 > 0.0f)
            {
                auto rat = [&st](float x) noexcept { return (fastTanhAdaa(4.2 * x + kShaperBias, st.adaaU1L, st.adaaF1L) - fastTanh(0.14f)) * 0.68f; };
                const float r = voicingAdaa(oversample2x(s, st.upL, st.dnL, rat), st.toneL);
                st.dcOutL = (r - st.dcPrevL) + dcAlpha * st.dcOutL; st.dcPrevL = r;
                s += st.env1 * (st.dcOutL - s);
            }
            if (st.env2 > 0.0f)
            {
                st.hp1L = hp135Alpha * (st.hp1L + s - st.hp1PrevL); st.hp1PrevL = s;
                st.hp2L = hp135Alpha * (st.hp2L + st.hp1L - st.hp2PrevL); st.hp2PrevL = st.hp1L;
                s += st.env2 * (st.hp2L - s);
            }
        }

        if (!std::isfinite(s)) s = 0.0f;
    }

    // Audio-thread per-sample stereo insert processing.
    // Pass postFaderOnly = true when processPreFaderMono() already ran before VOL/PAN.
    void processSample(int ch, float& L, float& R, float bpm, double curPpq, bool postFaderOnly = false) noexcept
    {
        if (ch < 0 || ch >= NUM_CHANNELS) return;
        if (postFaderOnly && (ch == 0 || ch == 6 || ch == 7)) return;
        const size_t ci = static_cast<size_t>(ch);
        auto& st = chState[ci];

        const bool want1 = fx1On[ci].load(std::memory_order_relaxed);
        const bool want2 = fx2On[ci].load(std::memory_order_relaxed);
        const bool runSlot2 = !(postFaderOnly && (ch == 1 || ch == 3));

        // Check if channel has an active delay/reverb/flanger tail that must decay naturally
        // Include contentHold so inter-echo silences never early-return and deadlock hasAudibleTail().
        bool tailAlive = false;
        if (ch == 1) tailAlive = (snareTailPeak > 0.0005f || snareTailHold > 0 || snareContentHold > 0);
        else if (ch >= 3 && ch <= 5)
        {
            const auto& dl = delays[static_cast<size_t>(ch - 3)];
            tailAlive = (dl.tailPeak > 0.0005f || dl.tailHold > 0 || dl.contentHold > 0);
            if (ch >= 4) tailAlive = tailAlive || (flangers[static_cast<size_t>(ch - 4)].contentHold > 0);
        }

        if (!want1 && (!runSlot2 || !want2) && st.env1 <= 0.0f && (!runSlot2 || st.env2 <= 0.0f) && !tailAlive)
            return;

        st.env1 = want1 ? std::min(1.0f, st.env1 + rampStep) : std::max(0.0f, st.env1 - rampStep);
        if (runSlot2)
            st.env2 = want2 ? std::min(1.0f, st.env2 + rampStep) : std::max(0.0f, st.env2 - rampStep);

        const float safeBpm = std::clamp(bpm, 40.0f, 240.0f);
        const double beatSec = 60.0 / static_cast<double>(safeBpm);

        if (!std::isfinite(L)) L = 0.0f;
        if (!std::isfinite(R)) R = 0.0f;

        switch (ch)
        {
            case 0: // KICK: FX1 = Hard Tekno Over-Clip (>85 Hz, 2x OS) | FX2 = Build-Up HPF 180 Hz
            {
                if (st.env1 > 0.0f)
                {
                    st.lp1L += split85Alpha * (L - st.lp1L);
                    st.lp1R += split85Alpha * (R - st.lp1R);
                    auto clipHi = [](float x) noexcept {
                        const float v = x * 3.8f;
                        return fastTanh(v + 0.14f * x * x) * 0.72f;
                    };
                    // 2x oversampled + 18 Hz DC blocker on the summed output (no lo/hi phase mismatch,
                    // <= 0.14 dB @ 100 Hz, decays <-63 dBFS in 40 ms after strip stops)
                    const float hiL = voicingPlain(oversample2x(L - st.lp1L, st.upL, st.dnL, clipHi), st.toneL);
                    const float hiR = voicingPlain(oversample2x(R - st.lp1R, st.upR, st.dnR, clipHi), st.toneR);
                    const float sumL = st.lp1L + hiL;
                    const float sumR = st.lp1R + hiR;
                    st.dcOutL = (sumL - st.dcPrevL) + dcAlpha * st.dcOutL; st.dcPrevL = sumL;
                    st.dcOutR = (sumR - st.dcPrevR) + dcAlpha * st.dcOutR; st.dcPrevR = sumR;
                    L += st.env1 * (st.dcOutL - L);
                    R += st.env1 * (st.dcOutR - R);
                }
                if (st.env2 > 0.0f)
                {
                    st.hp1L = hp180Alpha * (st.hp1L + L - st.hp1PrevL); st.hp1PrevL = L;
                    st.hp2L = hp180Alpha * (st.hp2L + st.hp1L - st.hp2PrevL); st.hp2PrevL = st.hp1L;
                    st.hp1R = hp180Alpha * (st.hp1R + R - st.hp1PrevR); st.hp1PrevR = R;
                    st.hp2R = hp180Alpha * (st.hp2R + st.hp1R - st.hp2PrevR); st.hp2PrevR = st.hp1R;
                    L += st.env2 * (st.hp2L - L);
                    R += st.env2 * (st.hp2R - R);
                }
                break;
            }
            case 1: // SNARE: FX1 = Short Dub Room/Plate | FX2 = SP-1200 Crunch
            {
                if (runSlot2 && st.env2 > 0.0f)
                {
                    // Continuous fractional ~14 kHz SR decimation + crunch to steps of 1/24
                    // (49 levels over +-1, about 6 bits)
                    st.phase += static_cast<float>(14000.0 / sampleRate);
                    if (st.phase >= 1.0f)
                    {
                        st.phase -= std::floor(st.phase);
                        st.holdL = std::round(L * 24.0f) / 24.0f;
                        st.holdR = std::round(R * 24.0f) / 24.0f;
                    }
                    const float crL = fastTanh(st.holdL * 1.65f) * 0.85f;
                    const float crR = fastTanh(st.holdR * 1.65f) * 0.85f;
                    L += st.env2 * (crL - L);
                    R += st.env2 * (crR - R);
                }
                if (want1 || st.env1 > 0.0f || snareTailPeak > 0.0005f || snareTailHold > 0 || snareContentHold > 0)
                {
                    const float inM = 0.5f * (L + R) * st.env1;
                    st.hp1L = hp280Alpha * (st.hp1L + inM - st.hp1PrevL); st.hp1PrevL = inM;
                    float sumL = 0.0f, sumR = 0.0f, written = 0.0f;
                    for (int k = 0; k < 4; ++k)
                    {
                        const size_t ki = static_cast<size_t>(k);
                        auto& bL = snareCombL[ki]; auto& bR = snareCombR[ki];
                        int& pL = snareCombPosL[ki]; int& pR = snareCombPosR[ki];
                        const float oL = bL[static_cast<size_t>(pL)];
                        const float oR = bR[static_cast<size_t>(pR)];
                        // 6.5 kHz damping inside comb loop tames SP-1200 Crunch HF fizz
                        snareDampL[ki] += lpSnareDampAlpha * (oL - snareDampL[ki]);
                        snareDampR[ki] += lpSnareDampAlpha * (oR - snareDampR[ki]);
                        const float wrL = fastTanh(st.hp1L + snareDampL[ki] * 0.60f);
                        const float wrR = fastTanh(st.hp1L + snareDampR[ki] * 0.60f);
                        bL[static_cast<size_t>(pL)] = wrL;
                        bR[static_cast<size_t>(pR)] = wrR;
                        written = std::max(written, std::max(std::abs(wrL), std::abs(wrR)));
                        if (++pL >= static_cast<int>(bL.size())) pL = 0;
                        if (++pR >= static_cast<int>(bR.size())) pR = 0;
                        // Same-polarity alternating comb sum: decorrelated stereo via 0.25 ms R offset
                        // without L/R phase inversion (mono-compatible across all frequencies).
                        const float sign = (k & 1) ? -1.0f : 1.0f;
                        sumL += sign * oL;
                        sumR += sign * oR;
                    }
                    const float wL = sumL * 0.19f;
                    const float wR = sumR * 0.19f;
                    L += wL;
                    R += wR;
                    const float pk = std::max(std::abs(wL), std::abs(wR));
                    snareTailPeak = std::max(pk, snareTailPeak * snareTailDecay);
                    if (want1) snareTailHold = static_cast<int>(sampleRate * 0.12);
                    else if (snareTailHold > 0) --snareTailHold;
                    if (written > kTailFloor) snareContentHold = snareCombMaxLen + 2;
                    else if (snareContentHold > 0) --snareContentHold;
                }
                break;
            }
            case 2: // HATS: FX1 = Stereo Beat Auto-Pan | FX2 = Metallic Phaser Sweep
            {
                if (st.env2 > 0.0f)
                {
                    // Positive-modulo phase wrap (safe on negative DAW pre-roll PPQ) + quadrature L/R
                    // LFO with same-sign summing so stereo sweep is wide AND mono sum keeps wet notches.
                    const float phL = posMod1(curPpq * 0.125);
                    const float phR = posMod1(curPpq * 0.125 + 0.25);
                    const float phLfoL = 0.5f - 0.5f * fastSin(phL * Dsp::TWO_PI_F);
                    const float phLfoR = 0.5f - 0.5f * fastSin(phR * Dsp::TWO_PI_F);
                    const float fcL = 700.0f + phLfoL * 5600.0f;
                    const float fcR = 700.0f + phLfoR * 5600.0f;
                    const float tL = std::tan(Dsp::PI_F * std::min(fcL, static_cast<float>(sampleRate) * 0.42f) / static_cast<float>(sampleRate));
                    const float tR = std::tan(Dsp::PI_F * std::min(fcR, static_cast<float>(sampleRate) * 0.42f) / static_cast<float>(sampleRate));
                    const float cL = (tL - 1.0f) / (tL + 1.0f);
                    const float cR = (tR - 1.0f) / (tR + 1.0f);
                    auto ap = [](float x, float& z, float c) noexcept {
                        const float y = c * x + z;
                        z = x - c * y;
                        return y;
                    };
                    float fbL = 0.0f, fbR = 0.0f;
                    for (int k = 0; k < 4; ++k)
                    {
                        const int idx = (st.phPos + kPhHist - phFbTap - k) & (kPhHist - 1);
                        fbL += phFbW[static_cast<size_t>(k)] * st.phHistL[static_cast<size_t>(idx)];
                        fbR += phFbW[static_cast<size_t>(k)] * st.phHistR[static_cast<size_t>(idx)];
                    }
                    const float aL = ap(ap(L + fbL * 0.45f, st.ap1L, cL), st.ap2L, cL);
                    const float aR = ap(ap(R + fbR * 0.45f, st.ap1R, cR), st.ap2R, cR);
                    st.phHistL[static_cast<size_t>(st.phPos)] = aL;
                    st.phHistR[static_cast<size_t>(st.phPos)] = aR;
                    st.phPos = (st.phPos + 1) & (kPhHist - 1);
                    L += st.env2 * (0.55f * (L + aL) - L);
                    R += st.env2 * (0.55f * (R + aR) - R);
                }
                if (st.env1 > 0.0f)
                {
                    const float pan = 0.5f + 0.42f * fastSin(posMod1(curPpq * 0.5) * Dsp::TWO_PI_F);
                    const float gL = fastSin((1.0f - pan) * Dsp::HALF_PI_F) * 1.414f;
                    const float gR = fastSin(pan * Dsp::HALF_PI_F) * 1.414f;
                    L += st.env1 * (L * gL - L);
                    R += st.env1 * (R * gR - R);
                }
                break;
            }
            case 3: // TOM: FX1 = Tribal Dub Delay 3/16 | FX2 = Analog Tape Drive
            {
                if (runSlot2 && st.env2 > 0.0f)
                {
                    // fastTanh((x + 0.05) * 2.8), 2x oversampled with first-order ADAA. The bias makes the
                    // curve asymmetric (even harmonics); its resting value fastTanh(0.14) is subtracted,
                    // as in the RAT, so silence stays silent: when the voice ends the processor stops the
                    // strip, and a resting 0.10 would step to zero there (-21.5 dBFS at the output).
                    auto tapeL = [&st](float x) noexcept { return (fastTanhAdaa(2.8 * x + kShaperBias, st.adaaU1L, st.adaaF1L) - fastTanh(0.14f)) * 0.72f; };
                    auto tapeR = [&st](float x) noexcept { return (fastTanhAdaa(2.8 * x + kShaperBias, st.adaaU1R, st.adaaF1R) - fastTanh(0.14f)) * 0.72f; };
                    const float dL = voicingAdaa(oversample2x(L, st.upL, st.dnL, tapeL), st.toneL);
                    const float dR = voicingAdaa(oversample2x(R, st.upR, st.dnR, tapeR), st.toneR);
                    st.dcOutL = (dL - st.dcPrevL) + dcAlpha * st.dcOutL; st.dcPrevL = dL;
                    st.dcOutR = (dR - st.dcPrevR) + dcAlpha * st.dcOutR; st.dcPrevR = dR;
                    L += st.env2 * (st.dcOutL - L);
                    R += st.env2 * (st.dcOutR - R);
                }
                processDubDelay(delays[0], L, R, want1, st.env1, beatSec * 0.375, 0.62f, 0.58f);
                break;
            }
            case 4: // PERC 1: FX1 = Jet Flanger | FX2 = Dub Delay 2/3 beat (BPM sync)
            case 5: // PERC 2: FX1 = Jet Flanger | FX2 = Dub Delay 2/3 beat (BPM sync)
            {
                const size_t fi = static_cast<size_t>(ch - 4);
                const size_t di = static_cast<size_t>(ch - 3); // delays[1] = Perc1, delays[2] = Perc2
                if (st.env1 > 0.0f || flangers[fi].contentHold > 0)
                    processFlanger(flangers[fi], L, R, st.env1, curPpq);
                processDubDelay(delays[di], L, R, want2, st.env2, beatSec * (2.0 / 3.0), 0.66f, 0.62f);
                break;
            }
            case 6: // BASS 1: FX1 = RAT Acid Overdrive (2x OS) | FX2 = Bass HPF 135 Hz
            case 7: // BASS 2: FX1 = RAT Acid Overdrive (2x OS) | FX2 = Bass HPF 135 Hz
            {
                if (st.env1 > 0.0f)
                {
                    // (fastTanh(4.2x + 0.14) - fastTanh(0.14)) * 0.68, 2x oversampled with first-order ADAA
                    auto ratL = [&st](float x) noexcept { return (fastTanhAdaa(4.2 * x + kShaperBias, st.adaaU1L, st.adaaF1L) - fastTanh(0.14f)) * 0.68f; };
                    auto ratR = [&st](float x) noexcept { return (fastTanhAdaa(4.2 * x + kShaperBias, st.adaaU1R, st.adaaF1R) - fastTanh(0.14f)) * 0.68f; };
                    const float rL = voicingAdaa(oversample2x(L, st.upL, st.dnL, ratL), st.toneL);
                    const float rR = voicingAdaa(oversample2x(R, st.upR, st.dnR, ratR), st.toneR);
                    st.dcOutL = (rL - st.dcPrevL) + dcAlpha * st.dcOutL; st.dcPrevL = rL;
                    st.dcOutR = (rR - st.dcPrevR) + dcAlpha * st.dcOutR; st.dcPrevR = rR;
                    L += st.env1 * (st.dcOutL - L);
                    R += st.env1 * (st.dcOutR - R);
                }
                if (st.env2 > 0.0f)
                {
                    st.hp1L = hp135Alpha * (st.hp1L + L - st.hp1PrevL); st.hp1PrevL = L;
                    st.hp2L = hp135Alpha * (st.hp2L + st.hp1L - st.hp2PrevL); st.hp2PrevL = st.hp1L;
                    st.hp1R = hp135Alpha * (st.hp1R + R - st.hp1PrevR); st.hp1PrevR = R;
                    st.hp2R = hp135Alpha * (st.hp2R + st.hp1R - st.hp2PrevR); st.hp2PrevR = st.hp1R;
                    L += st.env2 * (st.hp2L - L);
                    R += st.env2 * (st.hp2R - R);
                }
                break;
            }
            default: break;
        }

        if (!std::isfinite(L)) L = 0.0f;
        if (!std::isfinite(R)) R = 0.0f;
    }

private:
    // Resting input of the ADAA shapers: 4.2 * 0 + 0.14 (RAT) and (0 + 0.05) * 2.8 (tape).
    static constexpr double kShaperBias = 0.14;
    // The saturating inserts used to average the shaper over the plain sample and the midpoint
    // with the previous one. Its small-signal response, 0.75 + 0.25 z^-1 (-1.7 dB at 10 kHz,
    // -6 dB at Nyquist), is part of their voicing: a 2-tap filter on the oversampled output keeps
    // it. With ADAA, which adds its own two-point mean at twice the rate (cos(w / 4)), 0.833
    // matches it within 0.07 dB up to 18 kHz.
    static constexpr float kVoicingPlain = 0.75f;
    static constexpr float kVoicingAdaa  = 0.833f;

    // A memoryless shaper run 2x oversampled: up through one half-band, shape both samples in
    // order (an ADAA shaper carries state from one to the next), down through the other.
    template <class Shaper>
    static inline float oversample2x(float x, HalfBand2x& up, HalfBand2x& dn, Shaper&& shape) noexcept
    {
        float u0 = 0.0f, u1 = 0.0f;
        up.upsample(x, u0, u1);
        const float y0 = shape(u0);
        const float y1 = shape(u1);
        return dn.downsample(y0, y1);
    }

    static inline float posMod1(double x) noexcept
    {
        double f = std::fmod(x, 1.0);
        if (f < 0.0) f += 1.0;
        return static_cast<float>(f);
    }

    inline float voicingPlain(float y, float& state) const noexcept
    {
        if (isVoicingSr)
        {
            const float out = kVoicingPlain * y + (1.0f - kVoicingPlain) * state;
            state = y;
            return out;
        }
        state += voicingPlainAlpha * (y - state);
        return state;
    }

    inline float voicingAdaa(float y, float& state) const noexcept
    {
        if (isVoicingSr)
        {
            const float out = kVoicingAdaa * y + (1.0f - kVoicingAdaa) * state;
            state = y;
            return out;
        }
        state += voicingAdaaAlpha * (y - state);
        return state;
    }

    static constexpr int kPhHist = 16; // HATS phaser feedback history: delay up to 12 samples + 3 taps

    struct ChState
    {
        float env1 = 0.0f, env2 = 0.0f;
        float lp1L = 0.0f, lp1R = 0.0f;
        float hp1L = 0.0f, hp1PrevL = 0.0f, hp2L = 0.0f, hp2PrevL = 0.0f;
        float hp1R = 0.0f, hp1PrevR = 0.0f, hp2R = 0.0f, hp2PrevR = 0.0f;
        std::array<float, kPhHist> phHistL {}, phHistR {};
        int phPos = 0;
        float ap1L = 0.0f, ap2L = 0.0f, ap1R = 0.0f, ap2R = 0.0f;
        float phase = 0.0f, holdL = 0.0f, holdR = 0.0f;
        float dcPrevL = 0.0f, dcOutL = 0.0f, dcPrevR = 0.0f, dcOutR = 0.0f;
        // 2x oversampling, ADAA and voicing state of the saturating inserts (KICK FX1, TOM FX2, BASS / ACID FX1)
        HalfBand2x upL {}, upR {}, dnL {}, dnR {};
        double adaaU1L = kShaperBias, adaaF1L = fastTanhIntegral(kShaperBias);
        double adaaU1R = kShaperBias, adaaF1R = fastTanhIntegral(kShaperBias);
        float toneL = 0.0f, toneR = 0.0f;
    };

    struct DubDelay
    {
        std::vector<float> bufL, bufR;
        int size = 64, writePos = 0;
        float smDelay = 11025.0f;
        float hpL = 0.0f, hpPrevL = 0.0f, hpR = 0.0f, hpPrevR = 0.0f;
        float lpL = 0.0f, lpR = 0.0f;
        float tailPeak = 0.0f;
        int   tailHold = 0;
        int   contentHold = 0;     // samples left before the line holds nothing audible
    };

    struct Flanger
    {
        std::vector<float> bufL, bufR;
        int size = 32, writePos = 0;
        float lpL = 0.0f, lpR = 0.0f;
        int contentHold = 0;
    };

    static inline float readHermite(const std::vector<float>& buf, int wPos, int sz, float del) noexcept
    {
        const int di = static_cast<int>(del);
        const float f = del - static_cast<float>(di);
        int i1 = wPos - di;     if (i1 < 0)   i1 += sz;
        int i0 = i1 + 1;        if (i0 >= sz) i0 -= sz;
        int i2 = i1 - 1;        if (i2 < 0)   i2 += sz;
        int i3 = i2 - 1;        if (i3 < 0)   i3 += sz;
        const float y0 = buf[static_cast<size_t>(i0)];
        const float y1 = buf[static_cast<size_t>(i1)];
        const float y2 = buf[static_cast<size_t>(i2)];
        const float y3 = buf[static_cast<size_t>(i3)];
        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + c0;
    }

    void processFlanger(Flanger& fl, float& L, float& R, float env, double curPpq) noexcept
    {
        const float phL = posMod1(curPpq * 0.125);
        const float phR = posMod1(curPpq * 0.125 + 0.25);
        const float lfoL = 0.5f - 0.5f * fastSin(Dsp::HALF_PI_F - phL * Dsp::TWO_PI_F);
        const float lfoR = 0.5f - 0.5f * fastSin(Dsp::HALF_PI_F - phR * Dsp::TWO_PI_F);
        const float delL = std::clamp((0.0007f + lfoL * 0.0048f) * static_cast<float>(sampleRate), 2.0f, static_cast<float>(fl.size - 4));
        const float delR = std::clamp((0.0007f + lfoR * 0.0048f) * static_cast<float>(sampleRate), 2.0f, static_cast<float>(fl.size - 4));

        const float tapL = readHermite(fl.bufL, fl.writePos, fl.size, delL);
        const float tapR = readHermite(fl.bufR, fl.writePos, fl.size, delR);

        // 12 kHz feedback damping prevents metallic HF buildup and controls Flanger+DubDelay headroom
        fl.lpL += lpFlangeDampAlpha * (tapL - fl.lpL);
        fl.lpR += lpFlangeDampAlpha * (tapR - fl.lpR);
        const float wrL = fastTanh(L * env + fl.lpL * 0.60f);
        const float wrR = fastTanh(R * env + fl.lpR * 0.60f);
        fl.bufL[static_cast<size_t>(fl.writePos)] = wrL;
        fl.bufR[static_cast<size_t>(fl.writePos)] = wrR;
        if (++fl.writePos >= fl.size) fl.writePos = 0;

        if (std::max(std::abs(wrL), std::abs(wrR)) > kTailFloor)
            fl.contentHold = fl.size + 4;
        else if (fl.contentHold > 0)
            --fl.contentHold;

        L += env * (tapL * 0.52f);
        R += env * (tapR * 0.52f);
    }

    void processDubDelay(DubDelay& dl, float& L, float& R, bool wantSend, float sendEnv,
                         double targetSec, float fb, float wetGain) noexcept
    {
        if (!wantSend && sendEnv <= 0.0f && dl.tailPeak <= 0.0005f && dl.tailHold <= 0 && dl.contentHold <= 0)
            return;

        const float targetSmp = std::clamp(static_cast<float>(targetSec * sampleRate),
                                           4.0f, static_cast<float>(dl.size - 4));
        if (dl.smDelay < 0.0f)
            dl.smDelay = targetSmp;
        else
            dl.smDelay += delSmoothAlpha * (targetSmp - dl.smDelay);

        const float dL = readHermite(dl.bufL, dl.writePos, dl.size, dl.smDelay);
        const float dR = readHermite(dl.bufR, dl.writePos, dl.size, dl.smDelay);

        // Subtle ping-pong cross-feedback for spacious club dub feel
        const float inL = L * sendEnv + (dL * 0.65f + dR * 0.35f) * fb;
        const float inR = R * sendEnv + (dR * 0.65f + dL * 0.35f) * fb;

        dl.hpL = hp280Alpha * (dl.hpL + inL - dl.hpPrevL); dl.hpPrevL = inL;
        dl.hpR = hp280Alpha * (dl.hpR + inR - dl.hpPrevR); dl.hpPrevR = inR;
        dl.lpL += lp5500Alpha * (dl.hpL - dl.lpL);
        dl.lpR += lp5500Alpha * (dl.hpR - dl.lpR);

        const float wrL = fastTanh(dl.lpL * 1.05f) * 0.94f;
        const float wrR = fastTanh(dl.lpR * 1.05f) * 0.94f;
        dl.bufL[static_cast<size_t>(dl.writePos)] = wrL;
        dl.bufR[static_cast<size_t>(dl.writePos)] = wrR;
        if (++dl.writePos >= dl.size) dl.writePos = 0;
        if (std::max(std::abs(wrL), std::abs(wrR)) > kTailFloor)
            dl.contentHold = static_cast<int>(dl.smDelay) + 4;
        else if (dl.contentHold > 0)
            --dl.contentHold;

        L += dL * wetGain;
        R += dR * wetGain;

        const float pk = std::max(std::abs(dL), std::abs(dR));
        dl.tailPeak = std::max(pk, dl.tailPeak * delTailDecay);
        if (wantSend)
            dl.tailHold = static_cast<int>(dl.smDelay) + static_cast<int>(sampleRate * 0.15);
        else if (dl.tailHold > 0)
            --dl.tailHold;
    }

    double sampleRate    = 44100.0;
    int    phFbTap       = 1;                          // HATS phaser feedback: first tap (samples back)
    std::array<float, 4> phFbW { 1.0f, 0.0f, 0.0f, 0.0f }; // and its Lagrange weights
    float  rampStep      = 1.0f / 220.0f;
    float  dcAlpha       = 0.997f;
    float  split85Alpha  = 0.012f;
    float  hp180Alpha    = 0.974f;
    float  hp135Alpha    = 0.981f;
    float  hp280Alpha    = 0.961f;
    float  lp5500Alpha   = 0.54f;
    float  lpSnareDampAlpha = 0.60f;
    float  lpFlangeDampAlpha = 0.82f;
    float  delSmoothAlpha = 0.001f;
    float  snareTailDecay = 0.9985f;
    float  delTailDecay   = 0.9990f;
    bool   isVoicingSr    = true;
    float  voicingPlainAlpha = 0.75f;
    float  voicingAdaaAlpha  = 0.833f;

    std::array<std::atomic<bool>, NUM_CHANNELS> fx1On {};
    std::array<std::atomic<bool>, NUM_CHANNELS> fx2On {};
    std::array<ChState, NUM_CHANNELS>           chState {};

    std::array<std::vector<float>, 4> snareCombL {}, snareCombR {};
    std::array<int, 4>                snareCombPosL {}, snareCombPosR {};
    std::array<float, 4>              snareDampL {}, snareDampR {};
    float snareTailPeak = 0.0f;
    int   snareTailHold = 0;
    int   snareContentHold = 0;    // samples left before the room combs hold nothing audible
    int   snareCombMaxLen = 0;
    static constexpr float kTailFloor = 1.0e-4f;   // -80 dBFS

    std::array<DubDelay, 3> delays {};
    std::array<Flanger, 2>  flangers {};
};
