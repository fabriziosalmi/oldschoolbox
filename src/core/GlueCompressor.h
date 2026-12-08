#pragma once
#include <cmath>
#include <algorithm>

// Stereo "glue" bus compressor.
// Single AMOUNT knob maps to threshold/ratio/makeup with a soft knee.
// Uses a 2-pole Butterworth 90 Hz sidechain HPF (12 dB/oct, SSL/API thrust style)
// so sub-50/60 Hz kick fundamentals never pump hats/303, plus parallel NY wet/dry blend
// to preserve punchy micro-transients.
class GlueCompressor
{
public:
    void prepare(double sr)
    {
        sampleRate      = std::max(8000.0, sr);
        envelope        = 0.0f;
        rmsState        = 0.0f;
        lastReductionDb = 0.0f;
        lastAppliedDb   = 0.0f;

        // 2-pole Butterworth HPF @ 90 Hz (Q = 0.7071, 12 dB/oct) for RMS sidechain detector
        const double w0    = 6.283185307179586 * 90.0 / sampleRate;
        const double cosW  = std::cos(w0);
        const double sinW  = std::sin(w0);
        const double alpha = sinW / (2.0 * 0.7071067811865476);
        const double a0    = 1.0 + alpha;
        scB0 = static_cast<float>(((1.0 + cosW) * 0.5) / a0);
        scB1 = static_cast<float>((-(1.0 + cosW)) / a0);
        scB2 = scB0;
        scA1 = static_cast<float>((-2.0 * cosW) / a0);
        scA2 = static_cast<float>((1.0 - alpha) / a0);
        scL = {};
        scR = {};

        updateCoeffs();
    }

    void setAmount(float a)
    {
        const float clamped = std::clamp(a, 0.0f, 1.0f);
        if (std::abs(clamped - amount) <= 1.0e-7f)
            return;
        amount = clamped;
        updateCoeffs();
    }

    // Parallel New York compression blend (0 = dry, 1 = full wet; default 1.0)
    void setMix(float m)
    {
        mix = std::clamp(m, 0.0f, 1.0f);
    }

    void process(float& L, float& R)
    {
        if (amount < 0.001f) return;
        if (!std::isfinite(L)) L = 0.0f;
        if (!std::isfinite(R)) R = 0.0f;

        // 90 Hz 2-pole Butterworth Sidechain HPF on RMS body detector
        const float hpL = tickScBiquad(L, scL);
        const float hpR = tickScBiquad(R, scR);

        const float hpPeak  = std::max(std::abs(hpL), std::abs(hpR));
        const float rawPeak = std::max(std::abs(L), std::abs(R));
        rmsState = hpPeak * hpPeak + (rmsState - hpPeak * hpPeak) * rmsCoeff;
        const float rms = std::sqrt(std::max(0.0f, rmsState));
        const float detector = rms * 0.50f + rawPeak * 0.50f;

        const float coef = (detector > envelope) ? attackCoeff : releaseCoeff;
        envelope = detector + (envelope - detector) * coef;

        // Fast-path: below knee onset, zero gain reduction -> skip log10/pow completely
        if (envelope <= kneeLowLin)
        {
            lastReductionDb = 0.0f;
            lastAppliedDb   = 0.0f;
            return;
        }

        const float envDb = 20.0f * std::log10(std::max(envelope, 1.0e-6f));
        const float overDb = envDb - thresholdDb;
        float reductionDb = 0.0f;

        if (overDb > halfKnee)
        {
            reductionDb = overDb * ratioFactor;
        }
        else if (overDb > -halfKnee)
        {
            const float kneePos = overDb + halfKnee;
            reductionDb = (kneePos * kneePos / (2.0f * kneeDb)) * ratioFactor;
        }

        lastReductionDb = reductionDb;
        const float makeupScale = std::clamp(reductionDb / 6.0f, 0.0f, 1.0f);
        const float gain = std::pow(10.0f, (makeupDb * makeupScale - reductionDb) / 20.0f);

        const float wetL = L * gain;
        const float wetR = R * gain;
        L = L + mix * (wetL - L);
        R = R + mix * (wetR - R);
        // What the signal actually loses: the makeup grows with the reduction (up to 6 dB of it),
        // so at amount 1 it gives back 90 % of it and only 10 % reaches the output.
        lastAppliedDb = (mix >= 1.0f) ? (reductionDb - makeupDb * makeupScale)
                                      : -20.0f * std::log10(std::max(1.0e-6f, 1.0f + mix * (gain - 1.0f)));
    }

    // Reduction from the gain computer, before the makeup.
    float getGainReductionDb() const
    {
        return lastReductionDb;
    }

    // Gain the signal loses after the makeup (dB, positive = quieter): what the GR meter shows.
    float getAppliedReductionDb() const
    {
        return lastAppliedDb;
    }

private:
    struct BiquadState { float z1 = 0.0f, z2 = 0.0f; };

    inline float tickScBiquad(float x, BiquadState& st) const noexcept
    {
        const float y = scB0 * x + st.z1;
        st.z1 = scB1 * x - scA1 * y + st.z2;
        st.z2 = scB2 * x - scA2 * y;
        return y;
    }

    double sampleRate      = 44100.0;
    float  envelope        = 0.0f;
    float  rmsState        = 0.0f;
    float  attackCoeff     = 0.99f;
    float  releaseCoeff    = 0.999f;
    float  rmsCoeff        = 0.999f;
    float  amount          = 0.0f;
    float  mix             = 1.0f;
    float  lastReductionDb = 0.0f;
    float  lastAppliedDb   = 0.0f;
    float  scB0 = 1.0f, scB1 = 0.0f, scB2 = 0.0f, scA1 = 0.0f, scA2 = 0.0f;
    BiquadState scL {}, scR {};
    float  thresholdDb     = -6.0f;
    float  kneeDb          = 5.0f;
    float  halfKnee        = 2.5f;
    float  kneeLowLin      = 0.375f;
    float  ratioFactor     = 1.0f - 1.0f / 1.30f;
    float  makeupDb        = 0.0f;

    void updateCoeffs()
    {
        const double attackMs = 0.010 - amount * 0.006;   // 10ms → 4ms
        const double releaseMs = 0.180 - amount * 0.060;  // 180ms → 120ms
        const double rmsMs = 0.026 - amount * 0.010;      // 26ms → 16ms
        attackCoeff = static_cast<float>(std::exp(-1.0 / (attackMs * sampleRate)));
        releaseCoeff = static_cast<float>(std::exp(-1.0 / (releaseMs * sampleRate)));
        rmsCoeff = static_cast<float>(std::exp(-1.0 / (rmsMs * sampleRate)));
        thresholdDb = -6.0f - amount * 9.5f;
        const float ratio = 1.30f + amount * 3.30f;
        kneeDb      = 5.0f + amount * 5.0f;
        halfKnee    = kneeDb * 0.5f;
        kneeLowLin  = std::pow(10.0f, (thresholdDb - halfKnee) / 20.0f);
        ratioFactor = 1.0f - 1.0f / ratio;
        makeupDb    = amount * 5.4f;
    }
};
