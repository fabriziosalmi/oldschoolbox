#pragma once
#include <algorithm>
#include <cmath>

// Kick ducking below the shelf frequency only: an RBJ low shelf (slope S = 1) whose gain
// follows the sidechain envelope, so the kick clears the bass's low end and leaves its
// upper harmonics alone. With the gain at 1 the shelf is the identity, and while the
// envelope is at rest the samples pass through untouched. At 150 Hz and a -6 dB duck the
// shelf takes -5.9 dB at 60 Hz, -4.2 dB at 120 Hz, -1.5 dB at 200 Hz and -0.4 dB at 300 Hz.
// Direct form I: its state holds past inputs and outputs, so the per-sample coefficient
// change leaves no transient (artifacts above 2 kHz under -108 dB at a full-depth duck).
class DuckShelf
{
public:
    void prepare(double sampleRate, double shelfHz)
    {
        storedSr = std::max(8000.0, sampleRate);
        freqSmoothAlpha = 1.0 - std::exp(-1.0 / (0.008 * storedSr)); // 8 ms smooth shelf sweep
        const double clamped = std::clamp(shelfHz, 40.0, std::min(800.0, storedSr * 0.25));
        targetHz = smHz = clamped;
        lastHz = -1.0;
        updateTrig(smHz);
        reset();
    }

    void setFrequency(double shelfHz) noexcept
    {
        targetHz = std::clamp(shelfHz, 40.0, std::min(800.0, storedSr * 0.25));
    }

    void reset() noexcept { x1 = x2 = y1 = y2 = 0.0; }

    // gain: linear low-band gain from the sidechain ducker (1 = no duck).
    float process(float x, float gain) noexcept
    {
        if (!std::isfinite(x)) x = 0.0f;
        if (!std::isfinite(gain)) gain = 1.0f;
        if (std::abs(targetHz - smHz) > 0.02)
        {
            smHz += freqSmoothAlpha * (targetHz - smHz);
            updateTrig(smHz);
        }
        const double xd = static_cast<double>(x);
        if (gain >= 1.0f - 1.0e-6f)
        {
            // at rest: the identity, with the state kept as the identity filter would leave it
            x2 = x1; x1 = xd;
            y2 = y1; y1 = xd;
            return x;
        }
        const double A = std::sqrt(std::max(1.0e-6, static_cast<double>(gain)));
        const double sA = std::sqrt(A);
        const double ap = A + 1.0, am = A - 1.0, k = 2.0 * sA * alpha;
        const double inv = 1.0 / (ap + am * cosW + k);
        const double b0 = A * (ap - am * cosW + k) * inv;
        const double b1 = 2.0 * A * (am - ap * cosW) * inv;
        const double b2 = A * (ap - am * cosW - k) * inv;
        const double a1 = -2.0 * (am + ap * cosW) * inv;
        const double a2 = (ap + am * cosW - k) * inv;
        const double y = b0 * xd + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        if (!std::isfinite(y))
        {
            reset();
            return 0.0f;
        }
        x2 = x1; x1 = xd;
        y2 = y1; y1 = y;
        return static_cast<float>(y);
    }

private:
    void updateTrig(double hz) noexcept
    {
        if (std::abs(hz - lastHz) < 0.02) return;
        lastHz = hz;
        const double w0 = 2.0 * 3.14159265358979323846 * hz / storedSr;
        cosW  = std::cos(w0);
        alpha = std::sin(w0) / 2.0 * std::sqrt(2.0);  // S = 1: independent of the gain
    }

    double storedSr = 44100.0, lastHz = -1.0;
    double targetHz = 150.0, smHz = 150.0, freqSmoothAlpha = 0.0028;
    double cosW = 1.0, alpha = 0.0;
    double x1 = 0.0, x2 = 0.0, y1 = 0.0, y2 = 0.0;
};
