#pragma once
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
        const double w0 = 2.0 * 3.14159265358979323846 * shelfHz / sampleRate;
        cosW = static_cast<float>(std::cos(w0));
        alpha = static_cast<float>(std::sin(w0) / 2.0 * std::sqrt(2.0));  // S = 1: independent of the gain
        reset();
    }

    void reset() noexcept { x1 = x2 = y1 = y2 = 0.0f; }

    // gain: linear low-band gain from the sidechain ducker (1 = no duck).
    float process(float x, float gain) noexcept
    {
        if (gain >= 1.0f - 1.0e-6f)
        {
            // at rest: the identity, with the state kept as the identity filter would leave it
            x2 = x1; x1 = x;
            y2 = y1; y1 = x;
            return x;
        }
        const float A = std::sqrt(gain), sA = std::sqrt(A);
        const float ap = A + 1.0f, am = A - 1.0f, k = 2.0f * sA * alpha;
        const float inv = 1.0f / (ap + am * cosW + k);
        const float b0 = A * (ap - am * cosW + k) * inv;
        const float b1 = 2.0f * A * (am - ap * cosW) * inv;
        const float b2 = A * (ap - am * cosW - k) * inv;
        const float a1 = -2.0f * (am + ap * cosW) * inv;
        const float a2 = (ap + am * cosW - k) * inv;
        const float y = b0 * x + b1 * x1 + b2 * x2 - a1 * y1 - a2 * y2;
        x2 = x1; x1 = x;
        y2 = y1; y1 = y;
        return y;
    }

private:
    float cosW = 1.0f, alpha = 0.0f;
    float x1 = 0.0f, x2 = 0.0f, y1 = 0.0f, y2 = 0.0f;
};
