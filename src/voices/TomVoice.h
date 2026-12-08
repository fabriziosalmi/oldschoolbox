#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "DspConstants.h"

// State-of-the-art tom: dual-stage pitch sweep, LP filtered body,
// HP-filtered click, output saturation.
class TomVoice
{
public:
    struct Params
    {
        float tune     = 90.0f;
        float decay    = 0.30f;
        float pitchEnv = 0.65f;
        float attack   = 0.20f;
    };

    void prepare(double sr)
    {
        sampleRate = sr;
        noiseGen.setSampleRate(sr);
        pitchFastCoeff = static_cast<float>(std::exp(-1.0 / (0.015 * sr)));
        pitchSlowCoeff = static_cast<float>(std::exp(-1.0 / (0.060 * sr)));
        bodyLpAlpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 8000.0 / sr));
        clickHpAlpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 1500.0 / sr));
        dcCoeff = static_cast<float>(std::exp(-Dsp::TWO_PI * 28.0 / sr));
        dcX1 = dcY1 = 0.0f;
        declickCoeff = static_cast<float>(std::exp(-1.0 / (0.0018 * sr)));
        declickTail = lastOut = 0.0f;
        attackCoeff = static_cast<float>(std::exp(-1.0 / (0.008 * sr)));
        clickCoeff  = static_cast<float>(std::exp(-1.0 / (0.005 * sr)));
        prevPreSat  = 0.0f;
        decA.reset();
        decB.reset();
    }

    void setParams(const Params& p)
    {
        params.tune     = std::clamp(p.tune,     45.0f, 320.0f);
        params.decay    = std::clamp(p.decay,    0.04f, 0.90f);
        params.pitchEnv = std::clamp(p.pitchEnv, 0.0f,  1.0f);
        params.attack   = std::clamp(p.attack,   0.0f,  1.0f);
    }

    void trigger(float velocity = 1.0f)
    {
        if (samplesRemaining > 0)
            declickTail = std::clamp(declickTail + lastOut, -1.0f, 1.0f);
        vel = std::clamp(velocity, 0.0f, 1.0f);
        durationSamples  = static_cast<int>(sampleRate * params.decay * 3.0);
        samplesRemaining = durationSamples;
        endFadeSamples   = std::max(1, std::min(durationSamples, static_cast<int>(VOICE_END_FADE_SEC * sampleRate)));
        phase      = 0.0;
        phaseMem   = 0.0;
        pitchFast  = 1.0f;
        pitchSlow  = 1.0f;
        noiseGen.reset(55555u ^ (++hitCounter * 2654435761u));
        bodyLpState = 0.0f;
        clickHpState = 0.0f;
        dcX1 = dcY1 = 0.0f;
        prevPreSat = 0.0f;
        decA.reset();
        decB.reset();
        attackSamples = static_cast<int>(sampleRate * 0.0003);
        attackCounter = 0;

        // Dual-stage amp envelope: a fast attack punch layered over the slower
        // resonant body tail (shaped attack→body, not a single exponential).
        bodyEnvCoeff = static_cast<float>(std::exp(-1.0 / (params.decay * 0.8 * sampleRate)));
        bodyEnv    = 1.0f;
        attackEnv  = 1.0f;
        clickEnv   = 1.0f;
    }

    bool isActive() const { return samplesRemaining > 0; }

    float tick()
    {
        if (samplesRemaining <= 0) return 0.0f;
        --samplesRemaining;

        bodyEnv *= bodyEnvCoeff;
        attackEnv *= attackCoeff;

        // Dual-stage pitch sweep (fast snap + slow body)
        pitchFast *= pitchFastCoeff;
        pitchSlow *= pitchSlowCoeff;
        const float sweep = pitchFast * 0.6f + pitchSlow * 0.4f;
        // Velocity → pitch-sweep depth (vel=1 unchanged; harder hits snap higher).
        const float extraHz = params.tune * params.pitchEnv * 3.0f * (0.7f + 0.3f * vel);
        const double freq = static_cast<double>(params.tune + extraHz * sweep);

        phase += Dsp::TWO_PI * freq / sampleRate;
        if (phase >= Dsp::TWO_PI) phase -= Dsp::TWO_PI;
        phaseMem += Dsp::TWO_PI * (freq * 1.58) / sampleRate; // 1.58x inharmonic drumhead overtone
        if (phaseMem >= Dsp::TWO_PI) phaseMem -= Dsp::TWO_PI;

        float body = fastSinD(phase) * bodyEnv;
        const float velPunch = 0.6f + 0.4f * vel;
        body *= 1.0f + attackEnv * (0.35f + 0.45f * params.attack) * velPunch; // attack- + velocity-driven punch
        double h2 = phase * 2.0; if (h2 >= Dsp::TWO_PI) h2 -= Dsp::TWO_PI;
        body += fastSinD(h2) * bodyEnv * attackEnv * (0.12f + 0.14f * params.attack) * velPunch;  // 2nd-harmonic thunk at attack
        body += fastSinD(phaseMem) * bodyEnv * attackEnv * 0.18f * velPunch;                       // 909/808 membrane modal overtone

        // LP filter on body @ 8kHz (warm analog tone)
        bodyLpState += bodyLpAlpha * (body - bodyLpState);
        body = bodyLpState;

        // HP-filtered click transient (clean, audible stick attack)
        float click = 0.0f;
        if (clickEnv > 0.0001f)
        {
            float raw = noiseGen.tick() * clickEnv;
            clickHpState += clickHpAlpha * (raw - clickHpState);
            click = (raw - clickHpState) * params.attack * 0.75f * (0.6f + 0.4f * vel);
            clickEnv *= clickCoeff;
        }

        // 2x oversampled polyphase half-band saturation + 0.9x headroom + 28 Hz DC/sub guard
        const float preSat = body * 0.85f + click;
        const float midSat = 0.5f * (prevPreSat + preSat);
        prevPreSat = preSat;
        const float s0 = fastTanh(midSat * 1.2f);
        const float s1 = fastTanh(preSat * 1.2f);
        float out = 0.5f * (decB.tick(s0, 0.28382934f) + decA.tick(s1, 0.07986643f)) * 0.90f;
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
        out *= voiceEndFade(samplesRemaining, endFadeSamples);
        lastOut = out;
        return out;
    }

private:
    Params   params;
    float    vel = 1.0f;
    double   sampleRate = 44100.0;
    int      samplesRemaining = 0, durationSamples = 0;
    double   phase = 0.0, phaseMem = 0.0;
    float    prevPreSat = 0.0f;
    struct Ap1 {
        float x1 = 0.0f, y1 = 0.0f;
        inline float tick(float x, float c) noexcept { const float y = c * (x - y1) + x1; x1 = x; y1 = y; return y; }
        void reset() noexcept { x1 = y1 = 0.0f; }
    };
    Ap1      decA {}, decB {};
    float    pitchFast = 1.0f, pitchFastCoeff = 0.999f;
    float    pitchSlow = 1.0f, pitchSlowCoeff = 0.9999f;
    float    bodyEnv = 0.0f, bodyEnvCoeff = 0.999f;
    float    attackEnv = 0.0f, attackCoeff = 0.99f;   // fast attack-punch stage
    float    clickEnv = 0.0f, clickCoeff = 0.0f;
    float    bodyLpState = 0.0f, bodyLpAlpha = 0.1f;
    float    clickHpState = 0.0f, clickHpAlpha = 0.1f;
    float    dcCoeff = 0.996f, dcX1 = 0.0f, dcY1 = 0.0f;
    NoiseGen noiseGen { 55555 };
    uint32_t hitCounter = 0;
    int      attackSamples = 22, attackCounter = 22;
    int      endFadeSamples = 1;
    float    declickCoeff = 0.985f, declickTail = 0.0f, lastOut = 0.0f;
};
