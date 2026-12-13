#pragma once
// Gates for the HATS FX2 phaser (src/core/ChannelInsertFx.h). Its feedback goes through a delay of
// one sample at the 44.1 kHz voicing rate (22.7 us), kept constant in time at every sample rate.
// Run by hats_probe.
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "core/ChannelInsertFx.h"

namespace phsr
{
constexpr double kPi = 3.14159265358979323846;

// Pre-roll of silence: the FX2 envelope reaches 1 and the phaser state stays at zero.
inline void preRoll(ChannelInsertFx& fx, double fs, double ppq)
{
    for (int i = 0; i < static_cast<int>(fs * 0.05); ++i) { float L = 0.0f, R = 0.0f; fx.processSample(2, L, R, 130.0f, ppq); }
}

// The former phaser at full depth, feedback through one sample at any rate (the expressions of the
// insert, kept here as the 44.1 kHz reference).
struct FormerPhaser
{
    double fs;
    float prevL = 0.0f, prevR = 0.0f, ap1L = 0.0f, ap2L = 0.0f, ap1R = 0.0f, ap2R = 0.0f;

    void process(float& L, float& R, double curPpq)
    {
        auto posMod1 = [](double x) noexcept {
            double f = std::fmod(x, 1.0);
            if (f < 0.0) f += 1.0;
            return static_cast<float>(f);
        };
        const float phLfoL = 0.5f - 0.5f * fastSin(posMod1(curPpq * 0.125) * Dsp::TWO_PI_F);
        const float phLfoR = 0.5f - 0.5f * fastSin(posMod1(curPpq * 0.125 + 0.25) * Dsp::TWO_PI_F);
        const float fcL = 700.0f + phLfoL * 5600.0f;
        const float fcR = 700.0f + phLfoR * 5600.0f;
        const float tL = std::tan(Dsp::PI_F * std::min(fcL, static_cast<float>(fs) * 0.42f) / static_cast<float>(fs));
        const float tR = std::tan(Dsp::PI_F * std::min(fcR, static_cast<float>(fs) * 0.42f) / static_cast<float>(fs));
        const float cL = (tL - 1.0f) / (tL + 1.0f);
        const float cR = (tR - 1.0f) / (tR + 1.0f);
        auto ap = [](float x, float& z, float c) noexcept {
            const float y = c * x + z;
            z = x - c * y;
            return y;
        };
        const float env2 = 1.0f;
        const float aL = ap(ap(L + prevL * 0.45f, ap1L, cL), ap2L, cL);
        const float aR = ap(ap(R + prevR * 0.45f, ap1R, cR), ap2R, cR);
        prevL = aL; prevR = aR;
        L += env2 * (0.55f * (L + aL) - L);
        R += env2 * (0.55f * (R + aR) - R);
    }
};

// Impulse response of HATS FX2 (L and R) with the LFO frozen at ppq.
inline void impulse(double fs, double ppq, std::vector<double>& yl, std::vector<double>& yr)
{
    ChannelInsertFx fx;
    fx.prepare(fs);
    fx.setEnabled(2, 1, true);
    preRoll(fx, fs, ppq);
    const int n = static_cast<int>(fs * 0.25);
    yl.assign(static_cast<size_t>(n), 0.0);
    yr.assign(static_cast<size_t>(n), 0.0);
    for (int i = 0; i < n; ++i)
    {
        float L = i == 0 ? 1.0f : 0.0f, R = L;
        fx.processSample(2, L, R, 130.0f, ppq);
        yl[static_cast<size_t>(i)] = L;
        yr[static_cast<size_t>(i)] = R;
    }
}

inline double magDb(const std::vector<double>& y, double f, double fs)
{
    std::complex<double> acc = 0.0;
    for (size_t i = 0; i < y.size(); ++i) acc += y[i] * std::polar(1.0, -2.0 * kPi * f * static_cast<double>(i) / fs);
    return 20.0 * std::log10(std::max(std::abs(acc), 1e-12));
}

// RMS (dB) of the response difference against 44.1 kHz, 200 Hz to 16 kHz, both sides, at five
// LFO positions (fc 700 to 6300 Hz); points where the 44.1 kHz response is below -20 dB (notch
// floor) are left out.
inline double responseRmsDb(double fs)
{
    const double ppqs[] = { 2.0, 2.0 / 3.0, 0.0, 14.0 / 3.0, 6.0 };
    double sum = 0.0;
    int m = 0;
    for (double ppq : ppqs)
    {
        std::vector<double> l44, r44, l, r;
        impulse(44100.0, ppq, l44, r44);
        impulse(fs, ppq, l, r);
        for (int k = 0; k <= 60; ++k)
        {
            const double f = 200.0 * std::pow(16000.0 / 200.0, k / 60.0);
            for (int side = 0; side < 2; ++side)
            {
                const double ref = magDb(side ? r44 : l44, f, 44100.0);
                if (ref < -20.0) continue;
                const double d = magDb(side ? r : l, f, fs) - ref;
                sum += d * d;
                ++m;
            }
        }
    }
    return std::sqrt(sum / std::max(1, m));
}

inline bool report(bool ok, const char* name)
{
    std::printf("%s: %s\n", name, ok ? "ok" : "FAIL");
    return ok;
}

inline bool phaserChecks()
{
    bool ok = true;

    // 44.1 kHz: sample for sample the former one-sample-feedback phaser (noise, 2 bars at 130 BPM,
    // LFO moving).
    {
        ChannelInsertFx fx;
        fx.prepare(44100.0);
        fx.setEnabled(2, 1, true);
        preRoll(fx, 44100.0, 0.0);
        FormerPhaser ref { 44100.0 };
        uint32_t seed = 12345;
        long diff = 0;
        const int n = static_cast<int>(44100.0 * 8 * 60.0 / 130.0);
        for (int i = 0; i < n; ++i)
        {
            seed = seed * 1664525u + 1013904223u;
            const float x = (static_cast<float>(seed >> 8) / 16777216.0f - 0.5f) * 0.5f;
            float L = x, R = -0.7f * x, rL = L, rR = R;
            const double ppq = i * 130.0 / 60.0 / 44100.0;
            fx.processSample(2, L, R, 130.0f, ppq);
            ref.process(rL, rR, ppq);
            diff += (L != rL) + (R != rR);
        }
        std::printf("HATS FX2 phaser at 44.1 kHz: %ld of %d samples differ from the one-sample-feedback phaser\n", diff, 2 * n);
        ok &= report(diff == 0, "HATS FX2 phaser is bit-identical at 44.1 kHz");
    }

    // Other rates: the response stays close to the 44.1 kHz one. The residual is the bilinear
    // warping of the two allpass stages, which match the 44.1 kHz ones only at fc. Measured with
    // the constant-time feedback: 0.30 dB at 48 kHz, 1.04 dB at 96 kHz; with one sample of
    // feedback at every rate: 0.50 and 2.45 dB.
    const double r48 = responseRmsDb(48000.0), r96 = responseRmsDb(96000.0);
    std::printf("HATS FX2 phaser response against 44.1 kHz (rms, 0.2-16 kHz): 48 kHz %.2f dB, 96 kHz %.2f dB\n", r48, r96);
    ok &= report(r48 <= 0.4 && r96 <= 1.2, "HATS FX2 phaser response at 48 and 96 kHz within 0.4 and 1.2 dB rms of 44.1 kHz");
    return ok;
}
} // namespace phsr
