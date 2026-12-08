#pragma once
// Gates for the low-band kick ducking of the bass (src/core/DuckShelf.h). Run by
// master_output_probe.
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstdio>
#include <vector>

#include "core/DuckShelf.h"
#include "SpectralProbe.h"

namespace duckchk
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kShelfHz = 150.0;  // VoiceBank::kDuckShelfHz

inline bool report(bool ok, const char* name)
{
    std::printf("%s: %s\n", name, ok ? "ok" : "FAIL");
    return ok;
}

// Steady-state gain (dB) of the shelf at frequency f with a fixed duck gain.
inline double staticGainDb(double fs, double f, float gain)
{
    DuckShelf s;
    s.prepare(fs, kShelfHz);
    const int n = static_cast<int>(fs * 1.0);
    const int skip = static_cast<int>(fs * 0.5);
    double ein = 0.0, eout = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const float x = static_cast<float>(0.5 * std::sin(2.0 * kPi * f * i / fs));
        const float y = s.process(x, gain);
        if (i >= skip) { ein += static_cast<double>(x) * x; eout += static_cast<double>(y) * y; }
    }
    return 10.0 * std::log10(eout / ein);
}

// The sidechain envelope as SidechainDucker makes it: 1 ms attack to the amount, then release.
inline std::vector<float> duckGain(double fs, int n, int period, float amount, double releaseSec)
{
    const float att = 1.0f - static_cast<float>(std::exp(-1.0 / (0.001 * fs)));
    const float rel = static_cast<float>(std::exp(-1.0 / (releaseSec * fs)));
    std::vector<float> g(static_cast<size_t>(n));
    float env = 0.0f, target = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        if (i % period == 0) target = amount;
        if (target > env)
        {
            env += att * (target - env);
            if (target - env < 0.01f) target = 0.0f;
        }
        else
            env *= rel;
        g[static_cast<size_t>(i)] = 1.0f - env;
    }
    return g;
}

inline bool duckShelfChecks()
{
    bool ok = true;
    const double fs = 44100.0;

    // 1. At rest the bass passes bit for bit.
    {
        DuckShelf s;
        s.prepare(fs, kShelfHz);
        uint32_t seed = 99u;
        bool exact = true;
        for (int i = 0; i < 44100; ++i)
        {
            seed = seed * 1664525u + 1013904223u;
            const float x = static_cast<float>(static_cast<double>(seed >> 8) / 8388608.0 - 1.0);
            exact = exact && (s.process(x, 1.0f) == x);
        }
        ok &= report(exact, "duck shelf at rest passes the bass bit for bit");
    }

    // 2. A -6 dB duck (SC 0.5) acts below about 120 Hz and never boosts.
    {
        const double g60 = staticGainDb(fs, 60.0, 0.5f), g120 = staticGainDb(fs, 120.0, 0.5f);
        const double g300 = staticGainDb(fs, 300.0, 0.5f), g1k = staticGainDb(fs, 1000.0, 0.5f);
        double worstBoost = -100.0;
        for (double f = 20.0; f < 20000.0; f *= 1.25)
            worstBoost = std::max(worstBoost, staticGainDb(fs, f, 0.5f));
        std::printf("duck shelf at -6 dB: 60 Hz %+.2f dB, 120 Hz %+.2f dB, 300 Hz %+.2f dB, 1 kHz %+.3f dB, max over 20 Hz-20 kHz %+.3f dB\n",
                    g60, g120, g300, g1k, worstBoost);
        ok &= report(g60 <= -5.5 && g120 <= -3.8 && g300 >= -0.5 && g1k >= -0.05 && worstBoost <= 0.01,
                     "duck shelf cuts the kick's range (60 Hz <= -5.5 dB, 120 Hz <= -3.8 dB), spares 300 Hz up, never boosts");
    }

    // 3. Ducking at full depth on every 170 BPM beat leaves no artifact above 2 kHz on a 1 kHz tone.
    {
        const int n = static_cast<int>(fs * 1.0), period = static_cast<int>(fs * 60.0 / 170.0);
        const auto g = duckGain(fs, n, period, 0.98f, 0.15);
        DuckShelf s;
        s.prepare(fs, kShelfHz);
        std::vector<double> x(static_cast<size_t>(n)), r(static_cast<size_t>(n));
        for (int i = 0; i < n; ++i)
        {
            x[static_cast<size_t>(i)] = 0.5 * std::sin(2.0 * kPi * 1000.0 * i / fs);
            r[static_cast<size_t>(i)] = s.process(static_cast<float>(x[static_cast<size_t>(i)]), g[static_cast<size_t>(i)]) - x[static_cast<size_t>(i)];
        }
        // Hann-windowed spectra of the residual and of the tone over 16384 samples
        const int m = 16384, off = 4096;
        std::vector<std::complex<double>> R(static_cast<size_t>(m)), X(static_cast<size_t>(m));
        for (int i = 0; i < m; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * i / (m - 1));
            R[static_cast<size_t>(i)] = w * r[static_cast<size_t>(off + i)];
            X[static_cast<size_t>(i)] = w * x[static_cast<size_t>(off + i)];
        }
        spec::fft(R, false);
        spec::fft(X, false);
        double worst = 0.0, ref = 0.0;
        for (int k = 1; k < m / 2; ++k)
        {
            ref = std::max(ref, std::abs(X[static_cast<size_t>(k)]));
            if (k * fs / m >= 2000.0) worst = std::max(worst, std::abs(R[static_cast<size_t>(k)]));
        }
        const double artDb = 20.0 * std::log10(std::max(worst, 1.0e-30) / ref);
        std::printf("duck shelf at full depth on every beat, 1 kHz tone: largest residual above 2 kHz %.1f dB re tone\n", artDb);
        ok &= report(artDb <= -90.0, "duck shelf modulation leaves no artifact above 2 kHz (<= -90 dB)");
    }
    return ok;
}
} // namespace duckchk
