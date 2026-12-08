#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include "DspConstants.h"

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
        noiseLpAlpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 16000.0 / sr));
        declickCoeff = static_cast<float>(std::exp(-1.0 / (0.0018 * sr)));
        declickTail = lastOut = 0.0f;
        dcCoeff = static_cast<float>(std::exp(-Dsp::TWO_PI * 20.0 / sr));
        dcX1 = dcY1 = 0.0f;
        prevPreSat = 0.0f;
        decA.reset();
        decB.reset();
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
        dcX1 = dcY1 = 0.0f;
        prevPreSat = 0.0f;
        decA.reset();
        decB.reset();
        attackSamples = static_cast<int>(sampleRate * 0.0003);
        attackCounter = 0;

        if (durationSamples > 0)
        {
            envCoeff  = static_cast<float>(std::exp(-6.0 / (params.decay * sampleRate)));
            ringCoeff = static_cast<float>(std::exp(-12.0 / (params.decay * sampleRate)));
        }
        envState = ringState = 1.0f;
    }

    bool isActive() const { return samplesRemaining > 0; }

    float tick()
    {
        if (samplesRemaining <= 0) return 0.0f;
        --samplesRemaining;

        envState  *= envCoeff;
        ringState *= ringCoeff;

        // 6 inharmonic square oscillators (808 hi-hat topology)
        // Frequency ratios from Roland TR-808 analysis.
        // Squares are now BAND-LIMITED via polyBLEP and partials above Nyquist
        // are skipped — the old hard `phase < PI` squares aliased badly
        // (tone=1.0 put the top partial at ~52kHz, folding garbage into the
        // audible band).
        // Keep all 6 inharmonic square partials below Nyquist even at tone=1.0
        // (5.4 kHz * 3.732 = 20.15 kHz), while tone also opens the 2-pole HP cutoff.
        const double baseHz = 2800.0 + params.tone * 2600.0;
        static constexpr double ratios[6] = { 1.0, 1.483, 1.932, 2.546, 2.985, 3.732 };
        static constexpr float  gains[6]  = { 0.14f, 0.12f, 0.10f, 0.09f, 0.08f, 0.07f };
        const float nyq = static_cast<float>(sampleRate) * 0.5f;

        float metallic = 0.0f;
        float sqs[6] = {};
        for (int i = 0; i < 6; ++i)
        {
            const double f = baseHz * ratios[i];
            if (f >= static_cast<double>(nyq) * 0.98) continue;  // would alias — drop it
            const float dt = static_cast<float>(f / sampleRate);
            float t = static_cast<float>(phases[i]) + dt;
            if (t >= 1.0f) t -= 1.0f;
            phases[i] = t;

            float sq = (t < 0.5f) ? 1.0f : -1.0f;
            sq += polyBlep(t, dt);
            float t2 = t + 0.5f; if (t2 >= 1.0f) t2 -= 1.0f;
            sq -= polyBlep(t2, dt);
            sqs[i] = sq;
            metallic += sq * gains[i];
        }
        // Authentic TR-808 XOR/ring-pair metallic shimmer (continuous analog product of band-limited squares)
        const float xorShimmer = (sqs[0] * sqs[1] + sqs[2] * sqs[3] + sqs[4] * sqs[5]) * 0.11f;
        metallic = metallic * 0.78f + xorShimmer * 0.34f;
        // Velocity → brightness (vel=1 leaves the sound unchanged; softer hits
        // pull back the metallic ring so they read as lighter taps).
        metallic *= params.body * ringState * (0.70f + 0.30f * vel);

        // Band-passed noise (HP@6kHz + LP@16kHz — shimmer)
        float raw = noiseGen.tick();
        noiseHpState += noiseHpAlpha * (raw - noiseHpState);
        float hp = (raw - noiseHpState) * noiseHpGain;
        noiseLpState += noiseLpAlpha * (hp - noiseLpState);
        float n = noiseLpState * (1.0f - params.body * 0.4f) * envState * (0.60f + 0.40f * vel);

        // Mix through 2-pole (12 dB/oct) tone-tracked HP (memoized to avoid per-sample std::exp)
        if (std::abs(params.tone - cachedTone) > 1.0e-6f)
        {
            cachedTone = params.tone;
            const auto dynV = voicedOnePoleHp(2600.0 + params.tone * 4400.0, sampleRate);
            cachedDynHpAlpha = dynV.alpha;
            cachedDynHpGain  = dynV.gain;
        }
        float mix = metallic + n;
        hpState += cachedDynHpAlpha * (mix - hpState);
        float hp1 = (mix - hpState) * cachedDynHpGain;
        hpState2 += hpAlpha * (hp1 - hpState2);
        float out = (hp1 - hpState2) * hpGain * 0.78f;

        // 2x oversampled polyphase half-band soft saturation + 20 Hz DC blocker
        // (keeps 6-osc metallic highs crystal clear with zero HF intermodulation foldback)
        const float midSat = 0.5f * (prevPreSat + out);
        prevPreSat = out;
        const float s0 = fastTanh(midSat * 1.4f);
        const float s1 = fastTanh(out    * 1.4f);
        out = 0.5f * (decB.tick(s0, 0.28382934f) + decA.tick(s1, 0.07986643f)) * 0.80f;
        dcY1 = out - dcX1 + dcCoeff * dcY1;
        dcX1 = out;
        out = dcY1;

        // Anti-click attack + 1.8 ms retrigger de-click tail
        if (attackCounter < attackSamples)
            out *= static_cast<float>(attackCounter++) / static_cast<float>(attackSamples);
        if (std::abs(declickTail) > 1.0e-5f)
        {
            out += declickTail;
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
    float    envCoeff = 0.999f, envState = 1.0f;
    float    ringCoeff = 0.999f, ringState = 1.0f;
    NoiseGen noiseGen { 77777 };
    uint32_t hitCounter = 0;
    int      attackSamples = 22, attackCounter = 22;
    float    declickCoeff = 0.985f, declickTail = 0.0f, lastOut = 0.0f;
    float    dcCoeff = 0.997f, dcX1 = 0.0f, dcY1 = 0.0f;
    float    prevPreSat = 0.0f;
    struct Ap1 {
        float x1 = 0.0f, y1 = 0.0f;
        inline float tick(float x, float c) noexcept { const float y = c * (x - y1) + x1; x1 = x; y1 = y; return y; }
        void reset() noexcept { x1 = y1 = 0.0f; }
    };
    Ap1      decA {}, decB {};
};
