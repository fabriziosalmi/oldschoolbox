#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "DspConstants.h"
#include "../core/HalfBand2x.h"

// State-of-the-art Perc2: pitched noise percussion with
// dual-stage pitch sweep, band-passed noise, LP-filtered body,
// output saturation. Good for cowbells, claves, rimshots.
class Perc2Voice
{
public:
    struct Params
    {
        float tune  = 350.0f;
        float decay = 0.12f;
        float noise = 0.50f;
        float pitch = 0.40f;
    };

    void prepare(double sr)
    {
        sampleRate = sr;
        noiseGen.setSampleRate(sr);
        pitchFastCoeff = static_cast<float>(std::exp(-1.0 / (0.008 * sr)));
        pitchSlowCoeff = static_cast<float>(std::exp(-1.0 / (0.040 * sr)));
        // BP noise: voiced HP@1kHz + LP@8kHz
        const auto noiseHpV = voicedOnePoleHp(1000.0, sr);
        noiseHpAlpha = noiseHpV.alpha;
        noiseHpGain  = noiseHpV.gain;
        noiseLpAlpha = voicedOnePoleLp(8000.0, sr);
        // Body LP @ 10kHz (voiced at 44.1 kHz across all host rates)
        bodyLpAlpha = voicedOnePoleLp(10000.0, sr);
        // Output LP @ 13.5kHz + 28 Hz DC blocker
        outLpAlpha = voicedOnePoleLp(13500.0, sr);
        dcCoeff = static_cast<float>(std::exp(-Dsp::TWO_PI * 28.0 / sr));
        dcX1 = dcY1 = 0.0f;
        // 1.8 ms retrigger de-click
        declickCoeff = static_cast<float>(std::exp(-1.0 / (0.0018 * sr)));
        declickTail = lastOut = 0.0f;
        up2x.reset();
        dn2x.reset();
    }

    void setParams(const Params& p)
    {
        params.tune  = std::clamp(p.tune,  120.0f, 2400.0f);
        params.decay = std::clamp(p.decay, 0.02f,  0.60f);
        params.noise = std::clamp(p.noise, 0.0f,   1.0f);
        params.pitch = std::clamp(p.pitch, 0.0f,   1.0f);
    }

    void trigger(float velocity = 1.0f)
    {
        if (samplesRemaining > 0)
            declickTail = std::clamp(declickTail + lastOut, -1.0f, 1.0f);

        vel = std::clamp(velocity, 0.0f, 1.0f);
        durationSamples  = static_cast<int>(sampleRate * params.decay * 3.5);
        samplesRemaining = durationSamples;
        phase = phase2 = 0.0;
        pitchFast = pitchSlow = 1.0f;
        noiseGen.reset(31337u ^ (++hitCounter * 2654435761u));
        noiseHpState = noiseHpState2 = noiseLpState = bodyLpState = outLpState = 0.0f;
        dcX1 = dcY1 = 0.0f;
        up2x.reset();
        dn2x.reset();
        attackSamples = static_cast<int>(sampleRate * 0.0003);
        attackCounter = 0;

        if (durationSamples > 0)
        {
            envCoeff = static_cast<float>(std::exp(-4.5 / (std::max(0.02, static_cast<double>(params.decay)) * sampleRate)));
            noiseEnvCoeff = static_cast<float>(std::exp(-6.0 / (std::max(0.02, static_cast<double>(params.decay)) * sampleRate)));
        }
        envState = noiseEnvState = 1.0f;
    }

    bool isActive() const { return samplesRemaining > 0; }

    float tick()
    {
        if (samplesRemaining <= 0) return 0.0f;
        --samplesRemaining;

        envState *= envCoeff;
        noiseEnvState *= noiseEnvCoeff;

        // Dual-stage pitch sweep
        pitchFast *= pitchFastCoeff;
        pitchSlow *= pitchSlowCoeff;
        // Velocity → pitch-sweep depth (vel=1 unchanged; harder hits ping higher).
        const float sweep = (pitchFast * 0.5f + pitchSlow * 0.5f) * (0.6f + 0.4f * vel);
        const double freq = static_cast<double>(params.tune * (1.0f + params.pitch * 2.5f * sweep));

        phase  += Dsp::TWO_PI * freq / sampleRate;
        phase2 += Dsp::TWO_PI * (freq * 1.482) / sampleRate; // 808 cowbell/clave inharmonic pair
        if (phase  >= Dsp::TWO_PI) phase  -= Dsp::TWO_PI;
        if (phase2 >= Dsp::TWO_PI) phase2 -= Dsp::TWO_PI;

        const float velAmp = 0.55f + 0.45f * vel;
        float tone = (fastSinD(phase) + fastSinD(phase2) * 0.42f) * (1.0f - params.noise * 0.55f) * envState * velAmp;

        // LP filter on tone body
        bodyLpState += bodyLpAlpha * (tone - bodyLpState);
        tone = bodyLpState;

        // 2-pole (12 dB/oct) voiced HP@1kHz + LP@8kHz band-passed noise (tighter clave/rimshot snap)
        float raw = noiseGen.tick();
        noiseHpState  += noiseHpAlpha * (raw - noiseHpState);
        const float hp1 = (raw - noiseHpState) * noiseHpGain;
        noiseHpState2 += noiseHpAlpha * (hp1 - noiseHpState2);
        const float hp = (hp1 - noiseHpState2) * noiseHpGain;
        noiseLpState  += noiseLpAlpha * (hp - noiseLpState);
        float n = noiseLpState * params.noise * noiseEnvState * velAmp;

        // Mix + true 4-coef HIIR 2x oversampled saturation + out LP + 28 Hz DC blocker
        const float preSat = tone + n;
        float u0 = 0.0f, u1 = 0.0f;
        up2x.upsample(preSat, u0, u1);
        float out = dn2x.downsample(fastTanh(u0 * 1.3f), fastTanh(u1 * 1.3f)) * 0.8f;
        outLpState += outLpAlpha * (out - outLpState);
        out = outLpState;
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
    Params   params;
    float    vel = 1.0f;
    double   sampleRate = 44100.0;
    int      samplesRemaining = 0, durationSamples = 0;
    double   phase = 0.0, phase2 = 0.0;
    float    pitchFast = 1.0f, pitchFastCoeff = 0.999f;
    float    pitchSlow = 1.0f, pitchSlowCoeff = 0.9999f;
    float    envCoeff = 0.999f, envState = 1.0f;
    float    noiseEnvCoeff = 0.999f, noiseEnvState = 1.0f;
    float    noiseHpState = 0.0f, noiseHpState2 = 0.0f, noiseHpAlpha = 0.1f, noiseHpGain = 1.0f;
    float    noiseLpState = 0.0f, noiseLpAlpha = 0.1f;
    float    bodyLpState = 0.0f, bodyLpAlpha = 0.1f;
    float    outLpState = 0.0f, outLpAlpha = 0.1f;
    float    dcCoeff = 0.996f, dcX1 = 0.0f, dcY1 = 0.0f;
    float    declickCoeff = 0.985f, declickTail = 0.0f, lastOut = 0.0f;
    HalfBand2x up2x {}, dn2x {};
    NoiseGen noiseGen { 31337 };
    uint32_t hitCounter = 0;
    int      attackSamples = 22, attackCounter = 22;
};
