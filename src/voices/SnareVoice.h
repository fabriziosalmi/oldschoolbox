#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "DspConstants.h"
#include "../core/HalfBand2x.h"

// State-of-the-art snare: dual-tone body with pitch sweep, band-passed noise,
// snap transient, output saturation, LP/HP shaping.
class SnareVoice
{
public:
    struct Params
    {
        float tune  = 185.0f;
        float decay = 0.18f;
        float snap  = 0.50f;
        float noise = 0.60f;
    };

    void prepare(double sr)
    {
        sampleRate = sr;
        // Noise band-pass: HP@2kHz + LP@10kHz for realistic snare sizzle
        const auto noiseHpV = voicedOnePoleHp(2000.0, sr);   // voiced at 44.1 kHz at every rate
        noiseHpAlpha = noiseHpV.alpha;
        noiseHpGain  = noiseHpV.gain;
        noiseGen.setSampleRate(sr);
        noiseLpAlpha = voicedOnePoleLp(10000.0, sr);
        // Ultrasonic noise guard ONLY at sr > 48 kHz (2-pole Butterworth LP @ 20 kHz: flat <0.05 dB
        // up to 16 kHz, stops 24-96 kHz ultrasonic noise from over-driving fastTanh).
        useUltraLp = (sr > 48500.0);
        if (useUltraLp)
        {
            const double w0 = Dsp::TWO_PI * 20000.0 / sr;
            const double cosW = std::cos(w0), alpha = std::sin(w0) / std::sqrt(2.0), a0 = 1.0 + alpha;
            uB0 = static_cast<float>(((1.0 - cosW) * 0.5) / a0);
            uB1 = 2.0f * uB0;
            uB2 = uB0;
            uA1 = static_cast<float>((-2.0 * cosW) / a0);
            uA2 = static_cast<float>((1.0 - alpha) / a0);
        }
        uZ1 = uZ2 = 0.0f;
        // Output LP @ 14kHz (voiced at 44.1 kHz across all host rates)
        outLpAlpha = voicedOnePoleLp(14000.0, sr);
        // 20 Hz DC blocker (keeps post-tanh output centered, zero sub-mud)
        dcCoeff = static_cast<float>(std::exp(-Dsp::TWO_PI * 20.0 / sr));
        dcX1 = dcY1 = 0.0f;
        // 1.8 ms retrigger de-click
        declickCoeff = static_cast<float>(std::exp(-1.0 / (0.0018 * sr)));
        declickTail = lastOut = 0.0f;
        // Pitch sweep coefficient (5ms — snappy) + fixed transient envelope rates
        pitchSweepCoeff = static_cast<float>(std::exp(-1.0 / (0.005 * sr)));
        snapEnvCoeff    = static_cast<float>(std::exp(-1.0 / (0.014 * sr)));
        bodyPunchCoeff  = static_cast<float>(std::exp(-1.0 / (0.006 * sr)));
        noiseFastCoeff  = static_cast<float>(std::exp(-1.0 / (0.010 * sr)));
        up2x.reset();
        dn2x.reset();
    }

    void setParams(const Params& p)
    {
        params.tune  = std::clamp(p.tune,  80.0f, 450.0f);
        params.decay = std::clamp(p.decay, 0.03f, 0.80f);
        params.snap  = std::clamp(p.snap,  0.0f,  1.0f);
        params.noise = std::clamp(p.noise, 0.0f,  1.0f);
    }

    void trigger(float velocity = 1.0f)
    {
        if (samplesRemaining > 0)
            declickTail = std::clamp(declickTail + lastOut, -1.0f, 1.0f);

        vel = std::clamp(velocity, 0.0f, 1.0f);
        durationSamples  = static_cast<int>(sampleRate * params.decay * 3.5);
        samplesRemaining = durationSamples;
        phase1 = phase2 = phase3 = 0.0;
        // Deterministic per-hit seed rotation to prevent machine-gunning on fast rolls
        noiseGen.reset(99991u ^ (++hitCounter * 2654435761u));
        noiseHpState = noiseHpState2 = noiseLpState = 0.0f;
        uZ1 = uZ2 = 0.0f;
        outLpState = 0.0f;
        dcX1 = dcY1 = 0.0f;
        up2x.reset();
        dn2x.reset();
        pitchSweepEnv = 1.0f;
        attackSamples = static_cast<int>(sampleRate * 0.0003);
        attackCounter = 0;

        if (durationSamples > 0)
        {
            bodyEnvCoeff  = static_cast<float>(std::exp(-18.0 / durationSamples));
            noiseEnvCoeff = static_cast<float>(std::exp(-14.0 / durationSamples));
        }
        bodyEnvState = noiseEnvState = snapEnvState = 1.0f;
        bodyPunchEnv = noiseFastEnv = 1.0f;
    }

    bool isActive() const { return samplesRemaining > 0; }

    float tick()
    {
        if (samplesRemaining <= 0) return 0.0f;
        --samplesRemaining;

        // Envelopes
        bodyEnvState  *= bodyEnvCoeff;
        noiseEnvState *= noiseEnvCoeff;
        snapEnvState  *= snapEnvCoeff;
        pitchSweepEnv *= pitchSweepCoeff;
        bodyPunchEnv  *= bodyPunchCoeff;
        noiseFastEnv  *= noiseFastCoeff;

        // Pitch sweep: brief upward at attack (adds punch)
        const float sweepFreq = params.tune * (1.0f + pitchSweepEnv * 1.5f);

        // Three-mode snare shell body (fundamental + 1.47x + fast 2.13x modal shell partial)
        phase1 += Dsp::TWO_PI * static_cast<double>(sweepFreq)        / sampleRate;
        phase2 += Dsp::TWO_PI * static_cast<double>(sweepFreq * 1.47f) / sampleRate;
        phase3 += Dsp::TWO_PI * static_cast<double>(sweepFreq * 2.13f) / sampleRate;
        if (phase1 >= Dsp::TWO_PI) phase1 -= Dsp::TWO_PI;
        if (phase2 >= Dsp::TWO_PI) phase2 -= Dsp::TWO_PI;
        if (phase3 >= Dsp::TWO_PI) phase3 -= Dsp::TWO_PI;

        float body = (fastSinD(phase1) + fastSinD(phase2) * 0.6f + fastSinD(phase3) * 0.24f * bodyPunchEnv)
                     * bodyEnvState * (1.0f - params.noise * 0.5f);
        body *= 1.0f + bodyPunchEnv * (0.25f + 0.65f * params.snap) * (0.55f + 0.45f * vel);   // snap- + velocity-driven attack thwack

        // 2-pole (12 dB/oct) HP@2kHz + LP@10kHz band-passed noise (tighter, cleaner snare wires)
        float raw = noiseGen.tick();
        noiseHpState  += noiseHpAlpha * (raw - noiseHpState);
        const float hp1 = (raw - noiseHpState) * noiseHpGain;
        noiseHpState2 += noiseHpAlpha * (hp1 - noiseHpState2);
        const float hp = (hp1 - noiseHpState2) * noiseHpGain;
        noiseLpState  += noiseLpAlpha * (hp - noiseLpState);
        // Two-stage noise: fast "crack" burst (velocity-driven) over the slower
        // wire-buzz tail.
        float n = noiseLpState * params.noise * (noiseEnvState + noiseFastEnv * 0.7f * (0.55f + 0.45f * vel));

        // Snap transient (14 ms crack, HP@2kHz; ultrasonic 20 kHz Butterworth guard only > 48 kHz)
        float snapSrc = hp;
        if (useUltraLp)
        {
            const float y = uB0 * snapSrc + uZ1;
            uZ1 = uB1 * snapSrc - uA1 * y + uZ2;
            uZ2 = uB2 * snapSrc - uA2 * y;
            snapSrc = y;
        }
        float snap = snapSrc * params.snap * snapEnvState * 1.15f * (0.45f + 0.55f * vel);

        // Mix + true 4-coef HIIR 2x oversampled soft saturation (eliminates HF wire intermodulation)
        const float preSat = body * 0.5f + n * 0.7f + snap;
        float u0 = 0.0f, u1 = 0.0f;
        up2x.upsample(preSat, u0, u1);
        float out = dn2x.downsample(fastTanh(u0 * 1.3f), fastTanh(u1 * 1.3f)) * 0.85f;

        // Output LP + DC blocker
        outLpState += outLpAlpha * (out - outLpState);
        out = outLpState;
        dcY1 = out - dcX1 + dcCoeff * dcY1;
        dcX1 = out;
        out = dcY1;

        // Anti-click attack ramp + retrigger crossfade tail
        if (attackCounter < attackSamples)
            out *= static_cast<float>(attackCounter++) / static_cast<float>(attackSamples);

        if (std::abs(declickTail) > 1.0e-5f)
        {
            out = std::clamp(out + declickTail, -0.98f, 0.98f);
            declickTail *= declickCoeff;
        }
        else
        {
            declickTail = 0.0f;
        }
        lastOut = out;

        return out;
    }

private:
    Params   params;
    float    vel              = 1.0f;
    double   sampleRate       = 44100.0;
    int      samplesRemaining = 0;
    int      durationSamples  = 0;
    double   phase1 = 0.0, phase2 = 0.0, phase3 = 0.0;
    HalfBand2x up2x {}, dn2x {};
    float    bodyEnvCoeff = 0.999f, noiseEnvCoeff = 0.999f, snapEnvCoeff = 0.99f;
    float    bodyEnvState = 1.0f, noiseEnvState = 1.0f, snapEnvState = 1.0f;
    float    bodyPunchEnv = 0.0f, bodyPunchCoeff = 0.99f;   // fast attack thwack
    float    noiseFastEnv = 0.0f, noiseFastCoeff = 0.99f;   // fast noise crack
    float    pitchSweepEnv = 1.0f, pitchSweepCoeff = 0.999f;
    float    noiseHpState = 0.0f, noiseHpState2 = 0.0f, noiseHpAlpha = 0.1f, noiseHpGain = 1.0f;
    float    noiseLpState = 0.0f, noiseLpAlpha = 0.1f;
    bool     useUltraLp = false;
    float    uB0 = 1.0f, uB1 = 0.0f, uB2 = 0.0f, uA1 = 0.0f, uA2 = 0.0f, uZ1 = 0.0f, uZ2 = 0.0f;
    float    outLpState = 0.0f, outLpAlpha = 0.1f;
    float    dcCoeff = 0.997f, dcX1 = 0.0f, dcY1 = 0.0f;
    float    declickCoeff = 0.985f, declickTail = 0.0f, lastOut = 0.0f;
    NoiseGen noiseGen { 99991 };
    uint32_t hitCounter = 0;
    int      attackSamples = 22;
    int      attackCounter = 22;
};
