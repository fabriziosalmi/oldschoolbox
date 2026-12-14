#pragma once
#include <algorithm>
#include <cmath>
#include "HalfBand2x.h"
#include "../voices/DspConstants.h"

// Pre-limiter 2x oversampled transient clipper (double-precision 1st-order ADAA).
// Shaves sharp drum/kick peaks 0..4 dB BEFORE MasterLimiter so the limiter delivers
// +2..3 LUFS cleaner club loudness without pumping. Bypassed bit-transparently at amount <= 0.001.
class MasterClipper
{
public:
    void prepare(double sr)
    {
        sampleRate = std::max(8000.0, sr);
        actDecay   = static_cast<float>(std::exp(-1.0 / (0.080 * sampleRate))); // 80 ms meter hold
        bypassRampStep = static_cast<float>(1.0 / (0.001 * sampleRate)); // 1 ms click-free engage
        reset();
    }

    void reset()
    {
        upL.reset(); upR.reset();
        dnL.reset(); dnR.reset();
        u1L = u1R = 0.0;
        f1L = f1R = fastTanhIntegral(0.0);
        activity  = 0.0f;
        wasActive = false;
        bypassMix = 0.0f;
    }

    // amount in [0, 1]: 0 = bit-transparent bypass, 1 = tight -3.5 dB soft-knee shave + makeup
    void process(float& L, float& R, float amount) noexcept
    {
        if (amount <= 0.001f)
        {
            if (bypassMix > 0.0f)
            {
                if (!std::isfinite(L)) L = 0.0f;
                if (!std::isfinite(R)) R = 0.0f;
                float s0L = 0.0f, s1L = 0.0f, s0R = 0.0f, s1R = 0.0f;
                upL.upsample(L, s0L, s1L);
                upR.upsample(R, s0R, s1R);
                const float outL = dnL.downsample(s0L, s1L);
                const float outR = dnR.downsample(s0R, s1R);
                bypassMix = std::max(0.0f, bypassMix - bypassRampStep);
                L = L + bypassMix * (outL - L);
                R = R + bypassMix * (outR - R);
                if (bypassMix <= 0.0f)
                    reset();
                else
                    activity *= actDecay;
                return;
            }
            if (wasActive)
            {
                upL.reset(); upR.reset();
                dnL.reset(); dnR.reset();
                u1L = u1R = 0.0;
                f1L = f1R = fastTanhIntegral(0.0);
                wasActive = false;
                bypassMix = 0.0f;
            }
            activity *= actDecay;
            return;
        }
        wasActive = true;
        if (!std::isfinite(L)) L = 0.0f;
        if (!std::isfinite(R)) R = 0.0f;

        const float a = std::clamp(amount, 0.0f, 1.0f);
        // Smooth engagement over [0, 0.04] inside the 2x domain so dry and wet share identical
        // HalfBand2x allpass phase (zero comb-filter notches at HF and zero click on engage).
        const float engage = std::min(1.0f, a * 25.0f);
        // Drive 1.0..1.75 (+0..+4.9 dB) into normalized ceiling ~0.92 so peaks shave cleanly
        const double preDrive  = 1.0 + static_cast<double>(a) * 0.75;
        const double ceilLevel = 0.92;
        const double invCeil   = 1.0 / ceilLevel;

        float maxShave = 0.0f;
        auto clipChan = [&](float x, HalfBand2x& up, HalfBand2x& dn, double& u1, double& f1) noexcept -> float {
            float s0 = 0.0f, s1 = 0.0f;
            up.upsample(x, s0, s1);

            const double d0 = static_cast<double>(s0) * preDrive * invCeil;
            const double d1 = static_cast<double>(s1) * preDrive * invCeil;
            const float  c0 = fastTanhAdaa(d0, u1, f1) * static_cast<float>(ceilLevel);
            const float  c1 = fastTanhAdaa(d1, u1, f1) * static_cast<float>(ceilLevel);
            const float  y0 = s0 + engage * (c0 - s0);
            const float  y1 = s1 + engage * (c1 - s1);

            // Measure shave activity inside the 2x domain (immune to HalfBand2x HF phase shift!)
            const float sh0 = std::abs(s0 * static_cast<float>(preDrive) - c0);
            const float sh1 = std::abs(s1 * static_cast<float>(preDrive) - c1);
            maxShave = std::max(maxShave, std::max(sh0, sh1));

            return dn.downsample(y0, y1);
        };

        const float outL = clipChan(L, upL, dnL, u1L, f1L);
        const float outR = clipChan(R, upR, dnR, u1R, f1R);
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

        // Track transient shave activity (0..1) for CLIP/shave LED feedback
        const float instAct = std::clamp(maxShave * 2.5f * engage, 0.0f, 1.0f);
        activity = (instAct > activity) ? instAct : (activity * actDecay);
    }

    float getActivity() const noexcept { return activity; }

private:
    double     sampleRate = 44100.0;
    float      actDecay   = 0.9997f;
    float      bypassRampStep = 1.0f / 220.0f;
    float      bypassMix  = 0.0f;
    float      activity   = 0.0f;
    bool       wasActive  = false;
    HalfBand2x upL, upR, dnL, dnR;
    double     u1L = 0.0, u1R = 0.0;
    double     f1L = fastTanhIntegral(0.0), f1R = fastTanhIntegral(0.0);
};
