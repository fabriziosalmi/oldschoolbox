#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>
#include "../voices/DspConstants.h"

// Kaoss-style X-Y live performance FX processor with exclusive routing
// (MASTER, DRUMS, BASS, CHAOS, or single channel KICK..BASS2) and 10 ms
// click-free engage/release ramps.
class Chaosillator
{
public:
    enum Target : int
    {
        TargetMaster = 0,
        TargetDrums  = 1,
        TargetBass   = 2,
        TargetChaos  = 3,
        TargetKick   = 4, // 4..11 = OsbBus::KICK .. OsbBus::BASS2
        TargetCount  = 12
    };

    enum Mode : int
    {
        ModeFilter = 0, // X: LP->HP cutoff sweep, Y: SVF resonance
        ModeDub    = 1, // X: delay time (1/32..1/4), Y: feedback + saturation
        ModeCrush  = 2, // X: SR decimator, Y: resonant LP filter
        ModeGate   = 3, // X: rhythmic chopper (1/8..1/32), Y: overdrive
        ModeCount  = 4
    };

    static const char* targetName(int t)
    {
        static const char* kNames[TargetCount] = {
            "MASTER", "DRUMS", "BASS", "CHAOS",
            "KICK", "SNARE", "HATS", "TOM", "PERC1", "PERC2", "BASS1", "BASS2"
        };
        return kNames[std::clamp(t, 0, TargetCount - 1)];
    }

    static const char* modeName(int m)
    {
        static const char* kNames[ModeCount] = { "FILT", "DUB", "CRUSH", "GATE" };
        return kNames[std::clamp(m, 0, ModeCount - 1)];
    }

    static const char* axisXName(int m)
    {
        static const char* kX[ModeCount] = { "CUTOFF", "TIME", "CRUSH", "RATE" };
        return kX[std::clamp(m, 0, ModeCount - 1)];
    }

    static const char* axisYName(int m)
    {
        static const char* kY[ModeCount] = { "RESO", "FDBK", "LPF", "DRIVE" };
        return kY[std::clamp(m, 0, ModeCount - 1)];
    }

    // UI -> Audio atomics
    std::atomic<bool>  engaged { false }; // true while mouse down on XY pad (or latched)
    std::atomic<bool>  hold    { false }; // keeps effect engaged after mouse release
    std::atomic<float> padX    { 0.5f };  // 0..1
    std::atomic<float> padY    { 0.5f };  // 0..1
    std::atomic<int>   mode    { ModeFilter };
    std::atomic<int>   target  { TargetMaster };

    bool isLiveActive() const
    {
        return engaged.load(std::memory_order_relaxed) || hold.load(std::memory_order_relaxed);
    }

    bool matchesVoice(int voiceIdx) const
    {
        const int t = target.load(std::memory_order_relaxed);
        if (t == TargetDrums) return voiceIdx >= 0 && voiceIdx <= 5;
        if (t == TargetBass)  return voiceIdx >= 6 && voiceIdx <= 7;
        if (t >= TargetKick)  return voiceIdx == (t - TargetKick);
        return false;
    }

    bool matchesChaos() const
    {
        return target.load(std::memory_order_relaxed) == TargetChaos;
    }

    void prepare(double sr)
    {
        sampleRate = std::max(8000.0, sr);
        rampStep   = static_cast<float>(1.0 / (0.010 * sampleRate)); // 10 ms anti-click
        smAlpha    = 1.0f - static_cast<float>(std::exp(-1.0 / (0.012 * sampleRate)));
        delaySize  = std::max(16, static_cast<int>(std::ceil(sampleRate * 1.2)) + 4);
        delayL.assign(static_cast<size_t>(delaySize), 0.0f);
        delayR.assign(static_cast<size_t>(delaySize), 0.0f);
        delayWrite = 0;
        reset();
    }

    void reset()
    {
        wetMix = 0.0f;
        smX = 0.5f;
        smY = 0.5f;
        svfL = {}; svfR = {};
        crushHoldL = crushHoldR = 0.0f;
        crushCounter = 0;
        gateEnv = 1.0f;
        std::fill(delayL.begin(), delayL.end(), 0.0f);
        std::fill(delayR.begin(), delayR.end(), 0.0f);
        delayWrite = 0;
    }

    void processBlock(float* L, float* R, int numSamples, float bpm, double startPpq)
    {
        const bool want = isLiveActive();
        if (!want && wetMix <= 0.0f)
            return;

        const float tx = std::clamp(padX.load(std::memory_order_relaxed), 0.0f, 1.0f);
        const float ty = std::clamp(padY.load(std::memory_order_relaxed), 0.0f, 1.0f);
        const int   m  = std::clamp(mode.load(std::memory_order_relaxed), 0, ModeCount - 1);
        const float srF = static_cast<float>(sampleRate);
        const float safeBpm = std::clamp(bpm, 40.0f, 240.0f);
        const double beatSec = 60.0 / static_cast<double>(safeBpm);
        const double ppqPerSample = static_cast<double>(safeBpm) / (60.0 * sampleRate);

        for (int i = 0; i < numSamples; ++i)
        {
            wetMix = want ? std::min(1.0f, wetMix + rampStep)
                          : std::max(0.0f, wetMix - rampStep);
            smX += smAlpha * (tx - smX);
            smY += smAlpha * (ty - smY);

            const float dryL = L[i];
            const float dryR = R[i];
            float fxL = dryL;
            float fxR = dryR;

            if (m == ModeFilter)
            {
                // X: 0..0.5 = LP (16k -> 80 Hz), 0.5..1.0 = HP (60 Hz -> 9k)
                const bool isHp = (smX >= 0.5f);
                const float amt = std::abs(smX - 0.5f) * 2.0f;
                const float fc = isHp
                    ? (60.0f * std::pow(150.0f, amt))
                    : (16000.0f * std::pow(80.0f / 16000.0f, 1.0f - amt * 0.95f));
                const float g  = std::tan(Dsp::PI_F * std::clamp(fc, 30.0f, srF * 0.44f) / srF);
                const float k  = std::max(0.08f, 1.35f - smY * 1.25f);
                const float a1 = 1.0f / (1.0f + g * (g + k));
                const float a2 = g * a1;
                const float a3 = g * a2;
                auto runSvf = [&](float x, Svf& s) {
                    const float v3 = x - s.ic2;
                    const float v1 = a1 * s.ic1 + a2 * v3;
                    const float v2 = s.ic2 + a2 * s.ic1 + a3 * v3;
                    s.ic1 = 2.0f * v1 - s.ic1;
                    s.ic2 = 2.0f * v2 - s.ic2;
                    return isHp ? (x - k * v1 - v2) : v2;
                };
                fxL = runSvf(dryL, svfL);
                fxR = runSvf(dryR, svfR);
            }
            else if (m == ModeDub)
            {
                // X: delay time 1/32 .. 1/4 beat, Y: feedback 0.15 .. 0.88
                const float mul = 0.125f + smX * 0.875f;
                const float delSmp = std::clamp(static_cast<float>(beatSec * mul * sampleRate),
                                                4.0f, static_cast<float>(delaySize - 3));
                const int di = static_cast<int>(delSmp);
                const float fr = delSmp - static_cast<float>(di);
                int r0 = delayWrite - di;     if (r0 < 0) r0 += delaySize;
                int r1 = r0 - 1;              if (r1 < 0) r1 += delaySize;
                const float dL = delayL[static_cast<size_t>(r0)] * (1.0f - fr) + delayL[static_cast<size_t>(r1)] * fr;
                const float dR = delayR[static_cast<size_t>(r0)] * (1.0f - fr) + delayR[static_cast<size_t>(r1)] * fr;
                const float fb = 0.15f + smY * 0.73f;
                delayL[static_cast<size_t>(delayWrite)] = std::tanh(dryL + dL * fb);
                delayR[static_cast<size_t>(delayWrite)] = std::tanh(dryR + dR * fb);
                if (++delayWrite >= delaySize) delayWrite = 0;
                fxL = dryL * 0.75f + dL * 0.75f;
                fxR = dryR * 0.75f + dR * 0.75f;
            }
            else if (m == ModeCrush)
            {
                const int div = 1 + static_cast<int>(smX * 22.0f);
                if (++crushCounter >= div)
                {
                    crushCounter = 0;
                    crushHoldL = dryL;
                    crushHoldR = dryR;
                }
                const float fc = 250.0f * std::pow(60.0f, smY);
                const float g  = std::tan(Dsp::PI_F * std::clamp(fc, 60.0f, srF * 0.44f) / srF);
                const float k  = 0.55f;
                const float a1 = 1.0f / (1.0f + g * (g + k));
                const float a2 = g * a1;
                const float a3 = g * a2;
                auto lpSvf = [&](float x, Svf& s) {
                    const float v3 = x - s.ic2;
                    const float v1 = a1 * s.ic1 + a2 * v3;
                    const float v2 = s.ic2 + a2 * s.ic1 + a3 * v3;
                    s.ic1 = 2.0f * v1 - s.ic1;
                    s.ic2 = 2.0f * v2 - s.ic2;
                    return v2;
                };
                fxL = lpSvf(crushHoldL, svfL);
                fxR = lpSvf(crushHoldR, svfR);
            }
            else // ModeGate
            {
                const double curPpq = startPpq + static_cast<double>(i) * ppqPerSample;
                const double mult = (smX < 0.33f) ? 2.0 : (smX < 0.66f ? 4.0 : 8.0); // 1/8, 1/16, 1/32
                const float ph = static_cast<float>(std::fmod(curPpq * mult, 1.0));
                const float targetG = (ph < 0.52f) ? 1.0f : 0.04f;
                gateEnv += 0.015f * (targetG - gateEnv);
                const float drv = 1.0f + smY * 6.5f;
                const float comp = 1.0f / (1.0f + smY * 0.55f);
                fxL = std::tanh(dryL * drv) * comp * gateEnv;
                fxR = std::tanh(dryR * drv) * comp * gateEnv;
            }

            L[i] = dryL + wetMix * (fxL - dryL);
            R[i] = dryR + wetMix * (fxR - dryR);
        }
    }

private:
    struct Svf { float ic1 = 0.0f, ic2 = 0.0f; };

    double sampleRate = 44100.0;
    float  rampStep   = 1.0f / 441.0f;
    float  smAlpha    = 0.002f;
    float  wetMix     = 0.0f;
    float  smX = 0.5f, smY = 0.5f;

    Svf svfL {}, svfR {};
    float crushHoldL = 0.0f, crushHoldR = 0.0f;
    int   crushCounter = 0;
    float gateEnv = 1.0f;

    std::vector<float> delayL, delayR;
    int delaySize = 16, delayWrite = 0;
};
