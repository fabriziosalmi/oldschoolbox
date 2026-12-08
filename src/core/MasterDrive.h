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

    float processOversampled(float x, HalfBand2x& up, HalfBand2x& dn,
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
    HalfBand2x upL {}, upR {};
    HalfBand2x dnL {}, dnR {};
    bool wasActive = false;
};
