#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "DspConstants.h"
#include "../core/HalfBand2x.h"

// State-of-the-art hi-hats: 6-oscillator metallic ring + band-passed noise,
// resonant HP filter, dual envelope (body + ring), output saturation.
class HatsVoice
{
public:
    struct Params
    {
        float decay = 0.08f;  // 0.02 (closed) – 0.50 (open)
        float tone  = 0.50f;  // metallic brightness
        float body  = 0.30f;  // metallic vs noise ratio
    };

    void prepare(double sr)
    {
        sampleRate = sr;
        // Resonant HP @ 4kHz (808-style hi-hat character), voiced at 44.1 kHz at every rate
        const auto hpV = voicedOnePoleHp(4000.0, sr);
        hpAlpha = hpV.alpha;
        hpGain  = hpV.gain;
        // Band-pass for noise: HP@6kHz + LP@16kHz
        const auto noiseHpV = voicedOnePoleHp(6000.0, sr);
        noiseHpAlpha = noiseHpV.alpha;
        noiseHpGain  = noiseHpV.gain;
        noiseGen.setSampleRate(sr);
        // Voiced 1-pole LP at 16 kHz up to 48 kHz (bit-identical at 44.1 kHz, smooth at 48 kHz).
        // At sr > 48.5 kHz, use a calibrated 18.5 kHz 2-pole Butterworth LP to match 44.1 kHz
        // loudness and <16 kHz tone while removing ultrasonic 24-96 kHz noise before fastTanh.
        useUltraLp = (sr > 48500.0);
        if (!useUltraLp)
        {
            noiseLpAlpha = voicedOnePoleLp(16000.0, sr);
        }
        else
        {
            noiseLpAlpha = 1.0f;
            const double safeFc = std::min(18500.0, 0.44 * std::max(8000.0, sr));
            const double w0 = Dsp::TWO_PI * safeFc / std::max(8000.0, sr);
            const double cosW = std::cos(w0), alpha = std::sin(w0) / std::sqrt(2.0), a0 = 1.0 + alpha;
            uB0 = static_cast<float>(((1.0 - cosW) * 0.5) / a0);
            uB1 = 2.0f * uB0;
            uB2 = uB0;
            uA1 = static_cast<float>((-2.0 * cosW) / a0);
            uA2 = static_cast<float>((1.0 - alpha) / a0);
        }
        uZ1 = uZ2 = 0.0f;
        declickCoeff = static_cast<float>(std::exp(-1.0 / (0.0018 * sr)));
        declickTail = lastOut = 0.0f;
        dcCoeff = static_cast<float>(std::exp(-Dsp::TWO_PI * 20.0 / sr));
        dcX1 = dcY1 = 0.0f;
        up2x.reset();
        dn2x.reset();
        dnMet2x.reset();
        cachedTone = -1.0f;
        cachedDynHpAlpha = hpAlpha;
        cachedDynHpGain  = hpGain;
    }

    void setParams(const Params& p)
    {
        params.decay = std::clamp(p.decay, 0.015f, 0.65f);
        params.tone  = std::clamp(p.tone,  0.0f,   1.0f);
        params.body  = std::clamp(p.body,  0.0f,   1.0f);
    }

    void trigger(float velocity = 1.0f)
    {
        if (samplesRemaining > 0)
            declickTail = std::clamp(declickTail + lastOut, -1.0f, 1.0f);
        vel = std::clamp(velocity, 0.0f, 1.0f);
        durationSamples  = static_cast<int>(sampleRate * params.decay * 4.0);
        samplesRemaining = durationSamples;
        for (auto& p : phases) p = 0.0f;
        noiseGen.reset(77777u ^ (++hitCounter * 2654435761u));
        hpState = hpState2 = 0.0f;
        noiseHpState = noiseLpState = 0.0f;
        uZ1 = uZ2 = 0.0f;
        dcX1 = dcY1 = 0.0f;
        up2x.reset();
        dn2x.reset();
        dnMet2x.reset();
        attackSamples = static_cast<int>(sampleRate * 0.0003);
        attackCounter = 0;

        if (durationSamples > 0)
        {
            envCoeff  = static_cast<float>(std::exp(-6.0 / (params.decay * sampleRate)));
            ringCoeff = static_cast<float>(std::exp(-12.0 / (params.decay * sampleRate)));
        }
        envState = ringState = 1.0f;
    }

    void choke() noexcept
    {
        if (samplesRemaining > 0)
        {
            declickTail = std::clamp(declickTail + lastOut, -0.98f, 0.98f);
            samplesRemaining = 0;
        }
    }

    bool isActive() const { return samplesRemaining > 0 || std::abs(declickTail) > 1.0e-5f; }

    float tick()
    {
        if (samplesRemaining <= 0)
        {
            if (std::abs(declickTail) > 1.0e-5f)
            {
                const float out = declickTail;
                declickTail *= declickCoeff;
                lastOut = out;
                return out;
            }
            declickTail = 0.0f;
            lastOut = 0.0f;
            return 0.0f;
        }
        --samplesRemaining;

        envState  *= envCoeff;
        ringState *= ringCoeff;

        // 6 inharmonic square oscillators + TR-808 XOR/ring shimmer evaluated natively at 2x SR:
        // keeps dt <= 0.228 (< 0.25, zero polyBLEP window overlap) and keeps XOR sum tones
        // (up to 36.3 kHz) below 2x Nyquist so HalfBand2x removes them instead of folding to 7.8 kHz.
        const double baseHz = 2800.0 + params.tone * 2600.0;
        static constexpr double ratios[6] = { 1.0, 1.483, 1.932, 2.546, 2.985, 3.732 };
        static constexpr float  gains[6]  = { 0.14f, 0.12f, 0.10f, 0.09f, 0.08f, 0.07f };
        const double sr2 = sampleRate * 2.0;

        auto evalMetallicSub = [&]() -> float {
            float met = 0.0f;
            float sqs[6] = {};
            for (int i = 0; i < 6; ++i)
            {
                const double f = baseHz * ratios[i];
                if (f >= sampleRate * 0.48) continue;
                const float dt = static_cast<float>(f / sr2);
                float t = phases[i] + dt;
                if (t >= 1.0f) t -= 1.0f;
                phases[i] = t;

                float sq = (t < 0.5f) ? 1.0f : -1.0f;
                sq += polyBlep(t, dt);
                float t2 = t + 0.5f; if (t2 >= 1.0f) t2 -= 1.0f;
                sq -= polyBlep(t2, dt);
                sqs[i] = sq;
                met += sq * gains[i];
            }
            const float xorShimmer = (sqs[0] * sqs[1] + sqs[2] * sqs[3] + sqs[4] * sqs[5]) * 0.11f;
            return met * 0.78f + xorShimmer * 0.34f;
        };

        const float m0 = evalMetallicSub();
        const float m1 = evalMetallicSub();
        float metallic = dnMet2x.downsample(m0, m1);
        // Velocity → brightness (vel=1 leaves the sound unchanged; softer hits
        // pull back the metallic ring so they read as lighter taps).
        metallic *= params.body * ringState * (0.70f + 0.30f * vel);

        // Band-passed noise (HP@6kHz + voiced LP@16kHz <=48kHz; >48.5kHz ultrasonic LP runs on combined mix below)
        float raw = noiseGen.tick();
        noiseHpState += noiseHpAlpha * (raw - noiseHpState);
        float hp = (raw - noiseHpState) * noiseHpGain;
        float lpOut = hp;
        if (!useUltraLp)
        {
            noiseLpState += noiseLpAlpha * (hp - noiseLpState);
            lpOut = noiseLpState;
        }
        float n = lpOut * (1.0f - params.body * 0.4f) * envState * (0.60f + 0.40f * vel);

        // Mix through 2-pole (12 dB/oct) tone-tracked HP (memoized to avoid per-sample std::exp)
        if (std::abs(params.tone - cachedTone) > 1.0e-6f)
        {
            cachedTone = params.tone;
            const auto dynV = voicedOnePoleHp(2600.0 + params.tone * 4400.0, sampleRate);
            cachedDynHpAlpha = dynV.alpha;
            cachedDynHpGain  = dynV.gain;
        }
        float mix = metallic + n;
        // Ultrasonic 18.5 kHz 2-pole Butterworth LP (>48.5 kHz) guards BOTH metallic (6-osc + XOR ring)
        // and noise so 88.2/96/192 kHz matches 44.1/48 kHz HF bandwidth and fastTanh/TruePeak drive.
        if (useUltraLp)
        {
            const float y = uB0 * mix + uZ1;
            uZ1 = uB1 * mix - uA1 * y + uZ2;
            uZ2 = uB2 * mix - uA2 * y;
            mix = y;
        }
        hpState += cachedDynHpAlpha * (mix - hpState);
        float hp1 = (mix - hpState) * cachedDynHpGain;
        hpState2 += hpAlpha * (hp1 - hpState2);
        float out = (hp1 - hpState2) * hpGain * 0.78f;

        // True 4-coef HIIR 2x oversampled soft saturation + 20 Hz DC blocker
        float u0 = 0.0f, u1 = 0.0f;
        up2x.upsample(out, u0, u1);
        out = dn2x.downsample(fastTanh(u0 * 1.4f), fastTanh(u1 * 1.4f)) * 0.80f;
        dcY1 = out - dcX1 + dcCoeff * dcY1;
        dcX1 = out;
        out = dcY1;

        // Anti-click attack + clamped 1.8 ms retrigger de-click tail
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
    double   sampleRate = 44100.0;
    int      samplesRemaining = 0, durationSamples = 0;
    float    phases[6] = {};          // normalised [0,1) for polyBLEP
    float    vel = 1.0f;
    float    hpState = 0.0f, hpState2 = 0.0f, hpAlpha = 0.5f, hpGain = 1.0f;
    float    cachedTone = -1.0f, cachedDynHpAlpha = 0.5f, cachedDynHpGain = 1.0f;
    float    noiseHpState = 0.0f, noiseHpAlpha = 0.1f, noiseHpGain = 1.0f;
    float    noiseLpState = 0.0f, noiseLpAlpha = 0.1f;
    bool     useUltraLp = false;
    float    uB0 = 1.0f, uB1 = 0.0f, uB2 = 0.0f, uA1 = 0.0f, uA2 = 0.0f, uZ1 = 0.0f, uZ2 = 0.0f;
    float    envCoeff = 0.999f, envState = 1.0f;
    float    ringCoeff = 0.999f, ringState = 1.0f;
    NoiseGen noiseGen { 77777 };
    uint32_t hitCounter = 0;
    int      attackSamples = 22, attackCounter = 22;
    float    declickCoeff = 0.985f, declickTail = 0.0f, lastOut = 0.0f;
    float    dcCoeff = 0.997f, dcX1 = 0.0f, dcY1 = 0.0f;
    HalfBand2x up2x {}, dn2x {}, dnMet2x {};
};
