#pragma once
#include <algorithm>
#include <cmath>
#include "../voices/DspConstants.h"

// Stereo Master Drive — "Mackie 1202 Redline" emulation (2× polyphase half-band IIR oversampled).
// Asymmetric analog console soft-clipper + parallel bite + DC blocker.
//
// Uses a 4-coefficient polyphase allpass half-band filter pair (HIIR-style 8th-order elliptic
// equivalent: >60 dB stopband attenuation, flat passband <0.01 dB up to ~0.43 Fs) for both
// 1->2 upsampling and 2->1 downsampling, eliminating boxcar HF droop and heavy-drive aliasing.
class MasterDrive
{
public:
    void prepare(double sr)
    {
        sampleRate = sr;
        dcAlpha = static_cast<float>(std::exp(-Dsp::TWO_PI * 14.0 / std::max(8000.0, sampleRate)));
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
        adaaPrevXL = adaaPrevAd1L = 0.0f;
        adaaPrevXR = adaaPrevAd1R = 0.0f;
        wasActive = false;
    }

    void process(float& L, float& R, float amount)
    {
        if (!std::isfinite(L)) L = 0.0f;
        if (!std::isfinite(R)) R = 0.0f;
        amount = std::clamp(amount, 0.0f, 1.0f);
        if (amount < 0.001f)
        {
            if (wasActive)
                reset();
            return;
        }
        wasActive = true;

        L = processOversampled(L, upL, dnL, dcPrevL, dcOutL, adaaPrevXL, adaaPrevAd1L, amount);
        R = processOversampled(R, upR, dnR, dcPrevR, dcOutR, adaaPrevXR, adaaPrevAd1R, amount);
    }

private:
    // 2-branch, 4-coefficient polyphase half-band IIR allpass coefficients
    // (Laurent de Soras HIIR / Krukowski design for 2× oversampling).
    static constexpr float kA0 = 0.07986642623635751f;
    static constexpr float kA1 = 0.5453536510711322f;
    static constexpr float kB0 = 0.28382934487410993f;
    static constexpr float kB1 = 0.8344118914807379f;

    struct ApSection
    {
        float x1 = 0.0f;
        float y1 = 0.0f;

        inline float tick(float x, float c) noexcept
        {
            const float y = c * (x - y1) + x1;
            x1 = x;
            y1 = y;
            return y;
        }
    };

    struct HalfBandState
    {
        ApSection a0 {}, a1 {};
        ApSection b0 {}, b1 {};

        inline void upsample(float x, float& u0, float& u1) noexcept
        {
            u0 = a1.tick(a0.tick(x, kA0), kA1);
            u1 = b1.tick(b0.tick(x, kB0), kB1);
        }

        inline float downsample(float y0, float y1) noexcept
        {
            // Cross-pair branches (y0 -> B, y1 -> A) so both paths share identical total
            // phase delay (A + B) across the passband and cancel out-of-phase above Nyquist.
            const float d0 = b1.tick(b0.tick(y0, kB0), kB1);
            const float d1 = a1.tick(a0.tick(y1, kA0), kA1);
            return 0.5f * (d0 + d1);
        }
    };

    // Overflow-safe 1st antiderivative of tanh(x): AD1(x) = ln(cosh(x)) = |x| + ln(1 + e^(-2|x|)) - ln(2)
    static inline float ad1Tanh(float x) noexcept
    {
        const float ax = std::abs(x);
        return ax + std::log1p(std::exp(-2.0f * ax)) - 0.69314718f;
    }

    // 1st-order Antiderivative Antialiasing (Parker/Zavalishin/Chowdhury, DAFx-16) for tanh(x)
    static inline float adaaTanh(float x, float& prevX, float& prevAd1) noexcept
    {
        const float ad1 = ad1Tanh(x);
        const float dx  = x - prevX;
        const float y   = (std::abs(dx) > 1.0e-4f)
            ? ((ad1 - prevAd1) / dx)
            : fastTanh(0.5f * (x + prevX));
        prevX   = x;
        prevAd1 = ad1;
        return y;
    }

    static float saturateMackie(float x, float amount, float& prevX, float& prevAd1) noexcept
    {
        // Smooth 0..1 engagement across amount in [0, 0.05] so engaging drive from 0 never jumps to 20% wet
        const float engage = std::min(1.0f, amount * 20.0f);
        const float driveGain = 1.0f + amount * 7.5f;
        const float wet = (0.20f + amount * 0.68f) * engage;
        const float bias = amount * 0.065f;
        const float pre = x + x * x * amount * 0.055f + bias;
        const float shaped = adaaTanh(pre * driveGain, prevX, prevAd1) - fastTanh(bias * driveGain);
        const float bite = fastTanh((shaped - x) * (1.4f + amount * 3.2f));

        float y = x * (1.0f - wet * 0.50f)
                + shaped * wet * 0.78f
                + bite * amount * 0.14f;

        y *= 1.0f / (1.0f + amount * 0.42f);
        return y;
    }

    float processOversampled(float x, HalfBandState& up, HalfBandState& dn,
                             float& dcPrev, float& dcOut,
                             float& prevX, float& prevAd1, float amount) noexcept
    {
        float u0 = 0.0f, u1 = 0.0f;
        up.upsample(x, u0, u1);

        const float y0 = saturateMackie(u0, amount, prevX, prevAd1);
        const float y1 = saturateMackie(u1, amount, prevX, prevAd1);
        const float y  = dn.downsample(y0, y1);

        // Post-saturation DC blocker (~14 Hz)
        dcOut = (y - dcPrev) + dcAlpha * dcOut;
        dcPrev = y;
        const float engage = std::min(1.0f, amount * 20.0f);
        return x + engage * (dcOut - x);
    }

    double sampleRate = 44100.0;
    float dcAlpha = 0.998f;
    float dcPrevL = 0.0f, dcPrevR = 0.0f;
    float dcOutL = 0.0f, dcOutR = 0.0f;
    float adaaPrevXL = 0.0f, adaaPrevAd1L = 0.0f;
    float adaaPrevXR = 0.0f, adaaPrevAd1R = 0.0f;
    HalfBandState upL {}, upR {};
    HalfBandState dnL {}, dnR {};
    bool wasActive = false;
};
