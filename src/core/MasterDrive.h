#pragma once
#include <algorithm>
#include <cmath>
#include "../voices/DspConstants.h"
#include "HalfBand2x.h"

// Stereo Master Drive — "Mackie 1202 Redline" emulation (2× polyphase half-band IIR oversampled).
// Asymmetric analog console soft-clipper + parallel bite + DC blocker.
//
// Runs 2x oversampled through HalfBand2x (4-coefficient polyphase allpass half-band pair, see
// HalfBand2x.h for its measured response), eliminating boxcar HF droop and heavy-drive aliasing.
class MasterDrive
{
public:
    void prepare(double sr)
    {
        sampleRate = std::max(8000.0, sr);
        dcAlpha = static_cast<float>(std::exp(-Dsp::TWO_PI * 14.0 / sampleRate));
        bypassRampStep = static_cast<float>(1.0 / (0.005 * sampleRate)); // 5 ms click-free engage
        reset();
    }

    void reset()
    {
        dcPrevL = dcPrevR = 0.0f;
        dcOutL = dcOutR = 0.0f;
        upL = {};
        upR = {};
        dnL = {};
        dnR = {};
        chL = {};
        chR = {};
        wasActive = false;
        bypassMix = 0.0f;
        cachedAmount = -1.0f;
        cachedBiasTanh = 0.0f;
    }

    bool isBypassRamping() const noexcept { return bypassMix > 0.0f; }

    void process(float& L, float& R, float amount)
    {
        if (!std::isfinite(L)) L = 0.0f;
        if (!std::isfinite(R)) R = 0.0f;
        amount = std::clamp(amount, 0.0f, 1.0f);
        if (amount < 0.001f)
        {
            if (bypassMix > 0.0f)
            {
                // Click-free 5 ms HF phase disengage ramp through HalfBand2x at unity dry
                const float dryL = L, dryR = R;
                float u0L = 0.0f, u1L = 0.0f, u0R = 0.0f, u1R = 0.0f;
                upL.upsample(dryL, u0L, u1L);
                upR.upsample(dryR, u0R, u1R);
                const float yL = dnL.downsample(u0L, u1L);
                const float yR = dnR.downsample(u0R, u1R);
                dcOutL = (yL - dcPrevL) + dcAlpha * dcOutL; dcPrevL = yL;
                dcOutR = (yR - dcPrevR) + dcAlpha * dcOutR; dcPrevR = yR;
                bypassMix = std::max(0.0f, bypassMix - bypassRampStep);
                L = dryL + bypassMix * (dcOutL - dryL);
                R = dryR + bypassMix * (dcOutR - dryR);
                if (bypassMix <= 0.0f)
                    reset();
                return;
            }
            if (wasActive)
                reset();
            return;
        }
        wasActive = true;

        // Hoist per-sample shaper constants (eliminates 4x std::tanh(bias*driveGain) per stereo sample)
        const float engage = std::min(1.0f, amount * 20.0f);
        const double driveGain = 1.0 + static_cast<double>(amount) * 7.5;
        const float wet = (0.20f + amount * 0.68f) * engage;
        const double bias = static_cast<double>(amount) * 0.065;
        if (std::abs(amount - cachedAmount) > 1.0e-5f)
        {
            cachedAmount   = amount;
            cachedBiasTanh = static_cast<float>(std::tanh(bias * driveGain));
        }
        const ShaperParams sp {
            amount, engage, driveGain, wet, bias, cachedBiasTanh,
            1.4 + static_cast<double>(amount) * 3.2,
            1.0f / (1.0f + amount * 0.42f)
        };

        const float outL = processOversampled(L, upL, dnL, dcPrevL, dcOutL, chL, sp);
        const float outR = processOversampled(R, upR, dnR, dcPrevR, dcOutR, chR, sp);
        // Time-ramped 5 ms engage solely on bypass exit: eliminates cold HalfBand2x step clicks
        // while reaching bypassMix == 1.0 for every steady amount >= 0.001 (zero static fs/4 comb notch).
        if (bypassMix < 1.0f)
        {
            bypassMix = std::min(1.0f, bypassMix + bypassRampStep);
            L = L + bypassMix * (outL - L);
            R = R + bypassMix * (outR - R);
        }
        else
        {
            L = outL;
            R = outR;
        }
    }

private:
    struct ShaperParams
    {
        float  amount;
        float  engage;
        double driveGain;
        float  wet;
        double bias;
        float  biasTanh;
        double biteMul;
        float  invComp;
    };
    struct ShaperState
    {
        double prevX = 0.0;
        double prevAd1 = 0.0;
        double prevRawX = 0.0;
        double biteU1 = 0.0;
        double biteF1 = fastTanhIntegral(0.0);
    };

    // Double-precision overflow-safe 1st antiderivative of tanh(x): AD1(x) = ln(cosh(x))
    static inline double ad1Tanh(double x) noexcept
    {
        const double ax = std::abs(x);
        return ax + std::log1p(std::exp(-2.0 * ax)) - 0.6931471805599453;
    }

    // 1st-order Antiderivative Antialiasing in double precision (eliminates float32 -65 dB floor)
    static inline float adaaTanh(double x, double& prevX, double& prevAd1) noexcept
    {
        const double ad1 = ad1Tanh(x);
        const double dx  = x - prevX;
        const double y   = (std::abs(dx) > 1.0e-5)
            ? ((ad1 - prevAd1) / dx)
            : std::tanh(0.5 * (x + prevX));
        prevX   = x;
        prevAd1 = ad1;
        return static_cast<float>(y);
    }

    static float saturateMackie(float x, const ShaperParams& sp, ShaperState& st) noexcept
    {
        const double xd = static_cast<double>(x);
        const double pre = xd + xd * xd * static_cast<double>(sp.amount) * 0.055 + sp.bias;
        const float shaped = adaaTanh(pre * sp.driveGain, st.prevX, st.prevAd1) - sp.biasTanh;
        // Align 0.5-sample ADAA group delay before forming the parallel bite difference,
        // and antialias the bite shaper with first-order ADAA as well.
        const double xMid = 0.5 * (xd + st.prevRawX);
        st.prevRawX = xd;
        const double biteIn = (static_cast<double>(shaped) - xMid) * sp.biteMul;
        const float bite = fastTanhAdaa(biteIn, st.biteU1, st.biteF1);

        const float y = static_cast<float>(xMid) * (1.0f - sp.wet * 0.50f)
                      + shaped * sp.wet * 0.78f
                      + bite * sp.amount * 0.14f;

        return y * sp.invComp;
    }

    float processOversampled(float x, HalfBand2x& up, HalfBand2x& dn,
                             float& dcPrev, float& dcOut,
                             ShaperState& st, const ShaperParams& sp) noexcept
    {
        float u0 = 0.0f, u1 = 0.0f;
        up.upsample(x, u0, u1);

        // Dry/wet blending happens inside saturateMackie (in the 2x HalfBand2x domain)
        // so both paths share identical allpass phase with zero HF comb notches.
        const float y0 = saturateMackie(u0, sp, st);
        const float y1 = saturateMackie(u1, sp, st);
        const float y  = dn.downsample(y0, y1);

        // Post-saturation DC blocker (~14 Hz)
        dcOut = (y - dcPrev) + dcAlpha * dcOut;
        dcPrev = y;
        return dcOut;
    }

    double sampleRate = 44100.0;
    float dcAlpha = 0.998f;
    float bypassRampStep = 1.0f / 220.0f;
    float bypassMix = 0.0f;
    float dcPrevL = 0.0f, dcPrevR = 0.0f;
    float dcOutL = 0.0f, dcOutR = 0.0f;
    ShaperState chL {}, chR {};
    HalfBand2x upL {}, upR {};
    HalfBand2x dnL {}, dnR {};
    float cachedAmount = -1.0f;
    float cachedBiasTanh = 0.0f;
    bool wasActive = false;
};
