#pragma once
#include <algorithm>
#include <cstdint>
#include <cmath>

// ── Constants ─────────────────────────────────────────────────────────────────
namespace Dsp
{
    constexpr double PI       = 3.14159265358979323846;
    constexpr double TWO_PI   = 6.28318530717958647692;
    constexpr float  PI_F     = 3.14159265358979f;
    constexpr float  TWO_PI_F = 6.28318530717959f;
    constexpr float  HALF_PI_F = 1.57079632679490f;
}

// ── Fast math (audio-grade approximations) ────────────────────────────────────

// Fast tanh — Padé approximant, max error ~0.001 for |x|<3, clamped beyond.
// Replaces std::tanh which is ~20× slower.
inline float fastTanh(float x)
{
    if (x < -3.0f) return -1.0f;
    if (x >  3.0f) return  1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

// Antiderivative of fastTanh: x(27 + x^2) / (27 + 9x^2) = x/9 + 24x / (9x^2 + 27) integrates
// to x^2/18 + (4/3) ln(9x^2 + 27) inside |x| <= 3; outside, the clamp at +-1 is linear.
// Double precision: the ADAA quotient divides differences of values near 7.
inline double fastTanhIntegral(double x)
{
    const double a = std::abs(x);
    if (a <= 3.0) return x * x / 18.0 + (4.0 / 3.0) * std::log(9.0 * x * x + 27.0);
    static const double F3 = 9.0 / 18.0 + (4.0 / 3.0) * std::log(108.0);
    return F3 + (a - 3.0);
}

// One step of fastTanh with first-order antiderivative anti-aliasing: the mean of fastTanh
// over the segment from the previous input u1 to u. u1 / F1 carry the previous input and its
// antiderivative (start them at the resting input and fastTanhIntegral of it).
inline float fastTanhAdaa(double u, double& u1, double& F1) noexcept
{
    const double Fu = fastTanhIntegral(u);
    const double du = u - u1;
    const float y = std::abs(du) > 1.0e-5 ? static_cast<float>((Fu - F1) / du)
                                          : fastTanh(static_cast<float>(0.5 * (u + u1)));
    u1 = u;
    F1 = Fu;
    return y;
}

// Fast sin — parabolic approximation with correction, max error ~0.001.
// Input: x in [0, TWO_PI].  Replaces std::sin for oscillators.
inline float fastSin(float x)
{
    x -= Dsp::PI_F;  // shift [0, 2π] → [-π, π]
    const float y = (4.0f / Dsp::PI_F) * x
                  - (4.0f / (Dsp::PI_F * Dsp::PI_F)) * x * std::abs(x);
    return 0.225f * (y * std::abs(y) - y) + y;
}

// Overload accepting double phase (common pattern: double accumulator, float output)
inline float fastSinD(double x)
{
    return fastSin(static_cast<float>(x));
}

// polyBLEP residual for band-limiting hard-edged oscillators (saw/square).
// t  = phase in [0,1), dt = phase increment per sample (freq / sampleRate).
// Add it at the rising discontinuity and subtract at the falling one.
inline float polyBlep(float t, float dt)
{
    if (dt <= 0.0f) return 0.0f;
    if (t < dt)        { const float n = t / dt;           return 2.0f * n - n * n - 1.0f; }
    if (t > 1.0f - dt) { const float n = (t - 1.0f) / dt;  return 2.0f * n + n * n + 1.0f; }
    return 0.0f;
}

// ── Sample-rate invariance: 44.1 kHz is the voicing reference ─────────────────
// Every voice was tuned by ear at 44.1 kHz. The helpers below keep that sound at
// any host rate, and return the exact legacy coefficients at 44.1 kHz so the
// reference render stays bit-identical.
constexpr double VOICING_SR = 44100.0;

// White noise of fixed variance spreads its power over fs/2, so at 96 kHz the
// audible band receives 44.1/96 of it (-3.4 dB) and noise-based sounds (snare
// wires, hat shimmer, clicks) turn dull. sqrt(fs / 44.1k) keeps the spectral
// density constant.
inline float noiseDensityGain(double sr)
{
    return sr == VOICING_SR ? 1.0f : static_cast<float>(std::sqrt(sr / VOICING_SR));
}

// Fixed-length voices (kick, tom) stop after a set duration while their envelope is still
// 30-35 dB below peak, which steps the output to zero: an audible click on the last hit
// before a break. The last VOICE_END_FADE_SEC are faded with a raised cosine instead.
// 25 ms is one period of the lowest tune (40 Hz), so the fade adds no energy above the
// fundamental band. `remaining` counts the samples left after the current one (0 = last).
constexpr double VOICE_END_FADE_SEC = 0.025;
inline float voiceEndFade(int remaining, int fadeSamples) noexcept
{
    if (remaining >= fadeSamples) return 1.0f;
    return 0.5f - 0.5f * std::cos(Dsp::PI_F * static_cast<float>(remaining) / static_cast<float>(fadeSamples));
}

// One-pole high-pass written as `lp += alpha * (x - lp); hp = x - lp;`.
// With an impulse-invariant alpha and a cutoff of a few kHz, the LP leaks above
// the cutoff at 44.1 kHz, so the HP also loses level in its pass band: the
// filter is p(1 - z^-1) / (1 - p z^-1), an analog HP with broadband gain
// 2p / (1 + p) and corner fs/pi * atan((1 - p) / (1 + p)). That gain and corner
// are part of the voicing (e.g. -4 dB at 10 kHz per stage for a 4.8 kHz cutoff);
// at 96 kHz the same formula gets closer to ideal and the voice comes out several
// dB louder. Here the corner and the gain of the 44.1 kHz filter are rebuilt at
// the host rate with the bilinear transform: alpha drives the same structure and
// `gain` multiplies its output.
struct VoicedOnePoleHp
{
    float alpha = 0.1f;
    float gain  = 1.0f;
};

inline VoicedOnePoleHp voicedOnePoleHp(double cutoffHz, double sr)
{
    const double pRef = std::exp(-Dsp::TWO_PI * cutoffHz / VOICING_SR);
    if (sr == VOICING_SR)
        return { 1.0f - static_cast<float>(pRef), 1.0f };
    const double gRef   = 2.0 * pRef / (1.0 + pRef);
    const double corner = (VOICING_SR / Dsp::PI) * std::atan((1.0 - pRef) / (1.0 + pRef));
    const double t      = std::tan(Dsp::PI * std::min(corner, 0.45 * sr) / sr);
    const double p      = (1.0 - t) / (1.0 + t);
    return { static_cast<float>(1.0 - p), static_cast<float>(gRef * (1.0 + p) / (2.0 * p)) };
}

// ── Xorshift32 noise ──────────────────────────────────────────────────────────
struct NoiseGen
{
    uint32_t state;
    float    densityGain = 1.0f;   // set by setSampleRate(), see noiseDensityGain()

    explicit NoiseGen(uint32_t seed = 12345) : state(seed) {}

    void reset(uint32_t seed) { state = seed; }
    void setSampleRate(double sr) { densityGain = noiseDensityGain(sr); }

    float tick()
    {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return static_cast<float>(static_cast<int32_t>(state)) / 2147483648.0f * densityGain;
    }
};
