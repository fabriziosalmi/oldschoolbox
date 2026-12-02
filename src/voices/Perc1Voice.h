#pragma once
#include <algorithm>
#include <cmath>
#include "DspConstants.h"

// State-of-the-art metallic percussion: ring modulation between two
// inharmonic oscillators, pitch sweep, BP filtering, output saturation.
class Perc1Voice
{
public:
    struct Params
    {
        float tune   = 600.0f;
        float decay  = 0.10f;
        float detune = 0.40f;
        float drive  = 0.30f;
    };

    void prepare(double sr)
    {
        sampleRate = sr;
        pitchSweepCoeff = static_cast<float>(std::exp(-1.0 / (0.008 * sr)));
        // BP: HP@800Hz + LP@12kHz (computed at 2x oversampled rate for clean DRIVE)
        const double sr2 = sr * 2.0;
        bpHpAlpha2x = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 800.0 / sr2));
        bpLpAlpha2x = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 12000.0 / sr2));
        outLpAlpha  = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 13500.0 / sr));
        dcCoeff     = static_cast<float>(std::exp(-Dsp::TWO_PI * 30.0 / sr));
        dcX1 = dcY1 = 0.0f;
        declickCoeff = static_cast<float>(std::exp(-1.0 / (0.0018 * sr)));
        declickTail = lastOut = 0.0f;
        decA.reset();
        decB.reset();
    }

    void setParams(const Params& p)
    {
        params.tune   = std::clamp(p.tune,   120.0f, 3200.0f);
        params.decay  = std::clamp(p.decay,  0.02f,  0.60f);
        params.detune = std::clamp(p.detune, 0.0f,   1.0f);
        params.drive  = std::clamp(p.drive,  0.0f,   1.0f);
    }

    void trigger(float velocity = 1.0f)
    {
        if (samplesRemaining > 0)
            declickTail = std::clamp(declickTail + lastOut, -1.0f, 1.0f);

        vel = std::clamp(velocity, 0.0f, 1.0f);
        const double safeDecay = std::max(static_cast<double>(params.decay), 0.02);
        durationSamples  = static_cast<int>(sampleRate * safeDecay * 3.0);
        samplesRemaining = durationSamples;
        phase1 = phase2 = 0.0;
        pitchSweepEnv = 1.0f;
        bpHpState = bpLpState = 0.0f;
        outLpState = 0.0f;
        dcX1 = dcY1 = 0.0f;
        decA.reset();
        decB.reset();
        attackSamples = static_cast<int>(sampleRate * 0.0003);
        attackCounter = 0;

        envCoeff = static_cast<float>(std::exp(-5.5 / (safeDecay * sampleRate)));
        envState = 1.0f;
    }

    bool isActive() const { return samplesRemaining > 0; }

    float tick()
    {
        if (samplesRemaining <= 0) return 0.0f;
        --samplesRemaining;

        envState *= envCoeff;
        pitchSweepEnv *= pitchSweepCoeff;

        // Pitch sweep at attack (metallic "ping").
        // Velocity → ping depth (vel=1 unchanged; soft hits ping less).
        const float sweepMul = 1.0f + pitchSweepEnv * 0.8f * (0.6f + 0.4f * vel);
        const float freq = params.tune * sweepMul;

        const double ratio = 1.0 + static_cast<double>(params.detune) * 1.45;
        const double inc1 = Dsp::TWO_PI * static_cast<double>(freq) / (sampleRate * 2.0);
        const double inc2 = inc1 * ratio;
        const float driveScale = 1.0f + params.drive * 5.0f;
        const float driveComp  = 1.0f / (1.0f + params.drive * 0.5f);
        const bool  hasDrive   = params.drive > 0.01f;

        // 2x oversampled ring-mod + band-pass + DRIVE waveshaper
        auto evalSub = [&]() -> float
        {
            phase1 += inc1;
            phase2 += inc2;
            if (phase1 >= Dsp::TWO_PI) phase1 -= Dsp::TWO_PI;
            if (phase2 >= Dsp::TWO_PI) phase2 -= Dsp::TWO_PI;

            const float osc1 = fastSinD(phase1);
            const float osc2 = fastSinD(phase2);
            const float ring = osc1 * osc2;
            float s = (osc1 * 0.5f + osc2 * 0.3f + ring * 0.4f) * envState;

            bpHpState += bpHpAlpha2x * (s - bpHpState);
            const float hp = s - bpHpState;
            bpLpState += bpLpAlpha2x * (hp - bpLpState);
            s = bpLpState;

            if (hasDrive)
                s = fastTanh(s * driveScale) * driveComp;
            return s;
        };

        // 2x polyphase half-band IIR decimation (replaces 2-tap boxcar for cleaner ring-mod highs)
        const float y0 = evalSub();
        const float y1 = evalSub();
        const float d0 = decB.tick(y0, 0.28382934f);
        const float d1 = decA.tick(y1, 0.07986643f);
        float sig = 0.5f * (d0 + d1);
        outLpState += outLpAlpha * (sig - outLpState);
        float out = outLpState * 0.75f;

        // 30 Hz DC blocker
        dcY1 = out - dcX1 + dcCoeff * dcY1;
        dcX1 = out;
        out = dcY1;

        if (attackCounter < attackSamples)
            out *= static_cast<float>(attackCounter++) / static_cast<float>(attackSamples);

        if (std::abs(declickTail) > 1.0e-5f)
        {
            out = std::clamp(out + declickTail, -0.98f, 0.98f);
            declickTail *= declickCoeff;
        }
        else declickTail = 0.0f;
        lastOut = out;

        return out;
    }

private:
    Params params;
    float  vel = 1.0f;
    double sampleRate = 44100.0;
    int    samplesRemaining = 0, durationSamples = 0;
    double phase1 = 0.0, phase2 = 0.0;
    float  envCoeff = 0.999f, envState = 1.0f;
    float  pitchSweepEnv = 1.0f, pitchSweepCoeff = 0.999f;
    float  bpHpState = 0.0f, bpHpAlpha2x = 0.1f;
    float  bpLpState = 0.0f, bpLpAlpha2x = 0.1f;
    float  outLpState = 0.0f, outLpAlpha = 0.1f;
    float  dcCoeff = 0.996f, dcX1 = 0.0f, dcY1 = 0.0f;
    float  declickCoeff = 0.985f, declickTail = 0.0f, lastOut = 0.0f;
    struct Ap1 {
        float x1 = 0.0f, y1 = 0.0f;
        inline float tick(float x, float c) noexcept { const float y = c * (x - y1) + x1; x1 = x; y1 = y; return y; }
        void reset() noexcept { x1 = y1 = 0.0f; }
    };
    Ap1    decA {}, decB {};
    int    attackSamples = 22, attackCounter = 22;
};
