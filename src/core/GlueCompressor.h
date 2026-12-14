#pragma once
#include <cmath>
#include <algorithm>

// Stereo "glue" bus compressor.
// Single AMOUNT knob maps to threshold/ratio/makeup with a soft knee.
// Uses a 2-pole Butterworth 70 Hz sidechain HPF (12 dB/oct, SSL/API thrust style)
// so sub-50 Hz rumble never pumps hats/303 while gluing 55-90 Hz kick punch, plus
// parallel NY wet/dry blend to preserve punchy micro-transients.
class GlueCompressor
{
public:
    void prepare(double sr)
    {
        sampleRate      = std::max(8000.0, sr);
        mixSmoothAlpha  = 1.0f - static_cast<float>(std::exp(-1.0 / (0.005 * sampleRate)));
        smMix           = mix;
        resetDetector();

        // 2-pole Butterworth HPF @ 70 Hz (Q = 0.7071, 12 dB/oct) for both RMS and Peak sidechain detectors
        // Rejects <50 Hz sub-rumble while still gluing 55-90 Hz Tekno kick punch cleanly.
        const double w0    = 6.283185307179586 * 70.0 / sampleRate;
        const double cosW  = std::cos(w0);
        const double sinW  = std::sin(w0);
        const double alpha = sinW / (2.0 * 0.7071067811865476);
        const double a0    = 1.0 + alpha;
        scB0 = static_cast<float>(((1.0 + cosW) * 0.5) / a0);
        scB1 = static_cast<float>((-(1.0 + cosW)) / a0);
        scB2 = scB0;
        scA1 = static_cast<float>((-2.0 * cosW) / a0);
        scA2 = static_cast<float>((1.0 - alpha) / a0);

        updateCoeffs();
    }

    void reset() noexcept
    {
        resetDetector();
        wasActive = false;
        smMix     = mix;
    }

    void setAmount(float a)
    {
        const float clamped = std::clamp(a, 0.0f, 1.0f);
        const bool crossingBypass = (clamped < 0.001f) != (amount < 0.001f);
        if (!crossingBypass && std::abs(clamped - amount) <= 5.0e-4f)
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
        if (amount < 0.001f)
        {
            if (wasActive)
            {
                resetDetector();
                wasActive = false;
            }
            return;
        }
        wasActive = true;
        if (!std::isfinite(L)) L = 0.0f;
        if (!std::isfinite(R)) R = 0.0f;

        // 70 Hz 2-pole Butterworth Sidechain HPF on BOTH RMS and Peak detectors
        // (keeps <50 Hz sub-rumble from pumping hats/303 via peak bypass).
        const float hpL = tickScBiquad(L, scL);
        const float hpR = tickScBiquad(R, scR);

        const float hpPeak = std::max(std::abs(hpL), std::abs(hpR));
        rmsState = hpPeak * hpPeak + (rmsState - hpPeak * hpPeak) * rmsCoeff;
        const float rms = std::sqrt(std::max(0.0f, rmsState));
        const float detector = rms * 0.50f + hpPeak * 0.50f;

        const float coef = (detector > envelope) ? attackCoeff : releaseCoeff;
        envelope = detector + (envelope - detector) * coef;

        // Static calibrated makeup (does NOT cancel instantaneous gain reduction).
        float reductionDb = 0.0f;
        if (envelope > kneeLowLin)
        {
            const float envDb = 20.0f * std::log10(std::max(envelope, 1.0e-6f));
            const float overDb = envDb - thresholdDb;
            if (overDb > halfKnee)
            {
                reductionDb = overDb * ratioFactor;
            }
            else if (overDb > -halfKnee)
            {
                const float kneePos = overDb + halfKnee;
                reductionDb = (kneePos * kneePos / (2.0f * kneeDb)) * ratioFactor;
            }
        }

        lastReductionDb = reductionDb;
        const float netDb = makeupDb - reductionDb;
        const float gain = (std::abs(netDb) < 1.0e-5f) ? 1.0f : std::pow(10.0f, netDb * 0.05f);
        lastGain = gain;

        smMix += mixSmoothAlpha * (mix - smMix);
        const float wetL = L * gain;
        const float wetR = R * gain;
        L = L + smMix * (wetL - L);
        R = R + smMix * (wetR - R);
    }

    // Reduction from the gain computer, before the makeup.
    float getGainReductionDb() const
    {
        return lastReductionDb;
    }

    // Gain the signal loses after the makeup (dB, positive = quieter): what the GR meter shows.
    // Computed on demand at block rate instead of per-sample log10 in process().
    float getAppliedReductionDb() const
    {
        if (lastReductionDb <= 0.0f && makeupDb == 0.0f)
            return 0.0f;
        if (smMix >= 0.9999f)
            return lastReductionDb - makeupDb;
        return -20.0f * std::log10(std::max(1.0e-6f, 1.0f + smMix * (lastGain - 1.0f)));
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

    void resetDetector() noexcept
    {
        envelope        = 0.0f;
        rmsState        = 0.0f;
        lastReductionDb = 0.0f;
        lastGain        = 1.0f;
        scL = {};
        scR = {};
    }

    double sampleRate      = 44100.0;
    float  envelope        = 0.0f;
    float  rmsState        = 0.0f;
    float  attackCoeff     = 0.99f;
    float  releaseCoeff    = 0.999f;
    float  rmsCoeff        = 0.999f;
    float  amount          = 0.0f;
    float  mix             = 1.0f;
    float  smMix           = 1.0f;
    float  mixSmoothAlpha  = 0.0045f;
    bool   wasActive       = false;
    float  lastReductionDb = 0.0f;
    float  lastGain        = 1.0f;
    float  scB0 = 1.0f, scB1 = 0.0f, scB2 = 0.0f, scA1 = 0.0f, scA2 = 0.0f;
    BiquadState scL {}, scR {};
    float  thresholdDb     = -6.0f;
    float  kneeDb          = 5.0f;
    float  halfKnee        = 2.5f;
    float  kneeLowLin      = 0.375f;
    float  ratioFactor     = 0.0f;
    float  makeupDb        = 0.0f;

    void updateCoeffs()
    {
        const double attackMs = 0.010 - amount * 0.005;   // 10ms → 5ms
        const double releaseMs = 0.160 - amount * 0.050;  // 160ms → 110ms
        const double rmsMs = 0.026 - amount * 0.010;      // 26ms → 16ms
        attackCoeff = static_cast<float>(std::exp(-1.0 / (attackMs * sampleRate)));
        releaseCoeff = static_cast<float>(std::exp(-1.0 / (releaseMs * sampleRate)));
        rmsCoeff = static_cast<float>(std::exp(-1.0 / (rmsMs * sampleRate)));
        thresholdDb = -6.0f - amount * 9.5f;
        const float ratio = 1.30f + amount * 3.30f;
        kneeDb      = 5.0f + amount * 5.0f;
        halfKnee    = kneeDb * 0.5f;
        kneeLowLin  = std::pow(10.0f, (thresholdDb - halfKnee) / 20.0f);
        // Smooth C1 engage over amount in [0, 0.05] eliminates the +1.4 dB step click crossing 0.001
        const float engage = std::min(1.0f, amount * 20.0f);
        ratioFactor = (1.0f - 1.0f / ratio) * engage;
        makeupDb    = 0.0f; // unity makeup: 100% honest compression ratio, zero sub-peak boost
    }
};
