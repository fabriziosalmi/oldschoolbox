#pragma once
// Gates for the saturating channel inserts (src/core/ChannelInsertFx.h): KICK FX1 over-clip,
// TOM FX2 tape drive, BASS / ACID FX1 RAT. They run 2x oversampled through HalfBand2x (the RAT
// and the tape with first-order ADAA) and keep the small-signal response of the former 2-point
// scheme, 0.75 + 0.25 z^-1. Run by aa_probe.
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "core/ChannelInsertFx.h"
#include "SpectralProbe.h"

namespace insaa
{
constexpr double kPi = 3.14159265358979323846;

struct Insert { const char* name; int ch; int slot; };
inline const Insert kInserts[] = { { "KICK FX1 over-clip", 0, 0 }, { "TOM FX2 tape drive", 3, 1 }, { "ACID FX1 RAT", 7, 0 } };

// Runs x (mono, both sides) through one insert at full depth; the first 20 ms ramp the FX in.
inline std::vector<double> run(const Insert& ins, const std::vector<double>& x, double fs)
{
    ChannelInsertFx fx;
    fx.prepare(fs);
    fx.setEnabled(ins.ch, ins.slot, true);
    const int pre = static_cast<int>(fs * 0.02);
    std::vector<double> y(x.size());
    for (int i = -pre; i < static_cast<int>(x.size()); ++i)
    {
        float L = i < 0 ? 0.0f : static_cast<float>(x[static_cast<size_t>(i)]), R = L;
        fx.processSample(ins.ch, L, R, 130.0f, 0.0);
        if (i >= 0) y[static_cast<size_t>(i)] = L;
    }
    return y;
}

// Band-limited saw whose harmonics sit on multiples of FFT bin k (N-point FFT).
inline std::vector<double> saw(int k, int N, double amp, double fs, size_t len)
{
    const double f0 = k * fs / N;
    std::vector<double> x(len, 0.0);
    for (int h = 1; h * f0 < fs / 2; ++h)
        for (size_t i = 0; i < len; ++i)
            x[i] += amp * (2.0 / kPi) * std::sin(2 * kPi * h * f0 * static_cast<double>(i) / fs) / h * ((h % 2) ? 1 : -1);
    return x;
}

// Energy away from the harmonics of bin k (aliasing), dB re total, on the last N samples.
inline double inharmonicDb(const std::vector<double>& y, int N, int k)
{
    std::vector<std::complex<double>> X(static_cast<size_t>(N));
    const size_t off = y.size() - static_cast<size_t>(N);
    for (int i = 0; i < N; ++i)
        X[static_cast<size_t>(i)] = (0.5 - 0.5 * std::cos(2 * kPi * i / N)) * y[off + static_cast<size_t>(i)];
    spec::fft(X, false);
    double tot = 0.0, inh = 0.0;
    for (int b = 1; b < N / 2; ++b)
    {
        const double p = std::norm(X[static_cast<size_t>(b)]);
        tot += p;
        const int r = b % k;
        if (std::min(r, k - r) > 3) inh += p;
    }
    return 10.0 * std::log10(inh / tot);
}

// The former 2-point scheme of each insert at full depth (shaper averaged over the plain sample
// and the midpoint with the previous one), kept here as the voicing reference.
inline std::vector<double> runFormer(const Insert& ins, const std::vector<double>& x, double fs)
{
    const float a85 = 1.0f - static_cast<float>(std::exp(-2.0 * kPi * 85.0 / fs));
    const float dcA = static_cast<float>(std::exp(-2.0 * kPi * 18.0 / fs));
    float lp = 0.0f, prev = 0.0f, dcPrev = 0.0f, dcOut = 0.0f;
    auto clipHi = [](float v) { return fastTanh(v * 3.8f + 0.14f * v * v) * 0.72f; };
    auto tape = [](float v) { return fastTanh((v + 0.05f) * 2.8f) * 0.72f; };
    auto rat = [](float v) { return (fastTanh(v * 4.2f + 0.14f) - fastTanh(0.14f)) * 0.68f; };
    std::vector<double> y(x.size());
    for (size_t i = 0; i < x.size(); ++i)
    {
        const float v = static_cast<float>(x[i]);
        float out = 0.0f;
        if (ins.ch == 0)
        {
            lp += a85 * (v - lp);
            const float hi = v - lp, m = 0.5f * (prev + hi);
            prev = hi;
            out = lp + 0.5f * (clipHi(m) + clipHi(hi));
        }
        else
        {
            const float m = 0.5f * (prev + v);
            prev = v;
            if (ins.ch == 3) out = 0.5f * (tape(m) + tape(v));
            else
            {
                const float r = 0.5f * (rat(m) + rat(v));
                dcOut = (r - dcPrev) + dcA * dcOut;
                dcPrev = r;
                out = dcOut;
            }
        }
        y[i] = out;
    }
    return y;
}

// Amplitude (dB) of the component at f in the second half of y, by correlation after removing
// the mean (the former TOM tape drive carried a constant 0.10).
inline double toneDb(const std::vector<double>& y, double f, double fs)
{
    double c = 0.0, sn = 0.0, mean = 0.0;
    const size_t from = y.size() / 2;
    for (size_t i = from; i < y.size(); ++i) mean += y[i];
    mean /= static_cast<double>(y.size() - from);
    for (size_t i = from; i < y.size(); ++i)
    {
        const double ph = 2 * kPi * f * static_cast<double>(i) / fs;
        c += (y[i] - mean) * std::cos(ph);
        sn += (y[i] - mean) * std::sin(ph);
    }
    return 20.0 * std::log10(2.0 * std::sqrt(c * c + sn * sn) / static_cast<double>(y.size() - from));
}

inline bool report(bool ok, const char* name)
{
    std::printf("%s: %s\n", name, ok ? "ok" : "FAIL");
    return ok;
}

inline bool insertAaChecks()
{
    bool ok = true;
    const double fs = 44100.0;
    const int N = 65536;
    for (const auto& ins : kInserts)
    {
        // Aliasing on band-limited saws (bass and acid range), against the former scheme.
        double worstNew = -300.0, leastGain = 300.0;
        for (const auto sig : { std::pair<int, double> { 163, 0.5 }, std::pair<int, double> { 325, 0.3 } })
        {
            const auto x = saw(sig.first, N, sig.second, fs, static_cast<size_t>(N + 8192));
            const double now = inharmonicDb(run(ins, x, fs), N, sig.first);
            const double former = inharmonicDb(runFormer(ins, x, fs), N, sig.first);
            std::printf("%s, saw %.1f Hz at %.1f: inharmonic %.1f dB (former scheme %.1f dB)\n",
                        ins.name, sig.first * fs / N, sig.second, now, former);
            worstNew = std::max(worstNew, now);
            leastGain = std::min(leastGain, former - now);
        }
        char name[160];
        std::snprintf(name, sizeof(name), "%s aliasing <= -50 dB and >= 8 dB under the former scheme", ins.name);
        ok &= report(worstNew <= -50.0 && leastGain >= 8.0, name);

        // Voicing: the small-signal response stays the former scheme's (0.1-16 kHz).
        double dev = 0.0;
        for (double f : { 100.0, 300.0, 1000.0, 3000.0, 6000.0, 10000.0, 13000.0, 16000.0 })
        {
            std::vector<double> x(static_cast<size_t>(fs * 0.25));
            for (size_t i = 0; i < x.size(); ++i) x[i] = 0.003 * std::sin(2 * kPi * f * static_cast<double>(i) / fs);
            const double d = toneDb(run(ins, x, fs), f, fs) - toneDb(runFormer(ins, x, fs), f, fs);
            if (std::getenv("INSAA_VERBOSE")) std::printf("  %s %6.0f Hz: %+.3f dB\n", ins.name, f, d);
            dev = std::max(dev, std::abs(d));
        }
        std::printf("%s: small-signal response off the former scheme by at most %.3f dB (0.1-16 kHz)\n", ins.name, dev);
        std::snprintf(name, sizeof(name), "%s keeps the former small-signal response (within 0.2 dB, 0.1-16 kHz)", ins.name);
        ok &= report(dev <= 0.2, name);
    }
    return ok;
}
} // namespace insaa
