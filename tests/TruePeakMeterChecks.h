#pragma once
// True-peak and loudness gates for the master limiter and the output meter, against the 16x
// reference in TruePeakRef.h and the EBU Tech 3341 (2023) test signals. Run by
// master_output_probe.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "core/MasterLimiter.h"
#include "core/OutputAnalyzer.h"
#include "core/TruePeak.h"
#include "TruePeakRef.h"

namespace tpm
{
using Sig = std::vector<float>;
constexpr double kPi = 3.14159265358979323846;

inline double db(double a) { return 20.0 * std::log10(std::max(a, 1.0e-12)); }

inline double besselI0(double x)
{
    double s = 1.0, t = 1.0;
    for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; }
    return s;
}

// Sine with a linear fade in and out (EBU signals start and end without a step).
inline Sig sine(double fs, double f, double amp, double phaseDeg, double dur, double fadeSec = 0.010)
{
    const size_t n = static_cast<size_t>(dur * fs);
    const size_t fade = static_cast<size_t>(fadeSec * fs);
    Sig s(n);
    for (size_t i = 0; i < n; ++i)
    {
        double g = 1.0;
        if (fade > 0 && i < fade) g = static_cast<double>(i) / static_cast<double>(fade);
        if (fade > 0 && n - 1 - i < fade) g = std::min(g, static_cast<double>(n - 1 - i) / static_cast<double>(fade));
        s[i] = static_cast<float>(g * amp * std::sin(2.0 * kPi * f * static_cast<double>(i) / fs + phaseDeg * kPi / 180.0));
    }
    return s;
}

// Windowed-sinc low-pass (255 taps, Kaiser beta 10), cutoff fc in cycles per sample.
inline Sig lowpass(const std::vector<double>& x, double fc, size_t step = 1, size_t offset = 0)
{
    const int L = 127;
    std::vector<double> h(2 * L + 1);
    const double i0b = besselI0(10.0);
    for (int k = -L; k <= L; ++k)
    {
        const double sinc = k == 0 ? 2.0 * fc : std::sin(2.0 * kPi * fc * k) / (kPi * k);
        const double r = static_cast<double>(k) / L;
        h[static_cast<size_t>(k + L)] = sinc * besselI0(10.0 * std::sqrt(std::max(0.0, 1.0 - r * r))) / i0b;
    }
    Sig y;
    for (size_t i = offset; i < x.size(); i += step)
    {
        double a = 0.0;
        for (int k = -L; k <= L; ++k)
        {
            const long j = static_cast<long>(i) - k;
            if (j >= 0 && j < static_cast<long>(x.size())) a += x[static_cast<size_t>(j)] * h[static_cast<size_t>(k + L)];
        }
        y.push_back(static_cast<float>(a));
    }
    return y;
}

// EBU 3341 cases 20-23: an fs/6 tone at 0.5 FFS containing one period of fs/4 at 1.0 FFS,
// synthesized at 4 fs, low-pass filtered at 0.45 fs and decimated with offset 0..3.
inline Sig ebuCase20(double fs, int offset, double dur)
{
    const double fs4 = 4.0 * fs;
    const size_t n4 = static_cast<size_t>(dur * fs4);
    const size_t perLong = 24, perShort = 16;  // fs/6 and fs/4 periods at 4 fs
    const size_t start = (n4 / 2 / perLong) * perLong;
    const size_t fade = static_cast<size_t>(0.010 * fs4);
    std::vector<double> s4(n4);
    for (size_t i = 0; i < n4; ++i)
    {
        double v;
        if (i < start) v = 0.5 * std::sin(2.0 * kPi * static_cast<double>(i) / perLong);
        else if (i < start + perShort) v = std::sin(2.0 * kPi * static_cast<double>(i - start) / perShort);
        else v = 0.5 * std::sin(2.0 * kPi * static_cast<double>(i - start - perShort) / perLong);
        double g = 1.0;
        if (i < fade) g = static_cast<double>(i) / static_cast<double>(fade);
        if (n4 - 1 - i < fade) g = std::min(g, static_cast<double>(n4 - 1 - i) / static_cast<double>(fade));
        s4[i] = v * g;
    }
    return lowpass(s4, 0.45 / 4.0, 4, static_cast<size_t>(offset));
}

struct TpCase { int id; Sig x; double expectedDbtp; };

inline std::vector<TpCase> ebuTruePeakCases(double fs, double dur)
{
    std::vector<TpCase> c;
    c.push_back({ 15, sine(fs, fs / 4.0, 0.50, 0.0, dur), -6.0 });
    c.push_back({ 16, sine(fs, fs / 4.0, 0.50, 45.0, dur), -6.0 });
    c.push_back({ 17, sine(fs, fs / 6.0, 0.50, 60.0, dur), -6.0 });
    c.push_back({ 18, sine(fs, fs / 8.0, 0.50, 67.5, dur), -6.0 });
    c.push_back({ 19, sine(fs, fs / 4.0, 1.41, 45.0, dur), 3.0 });
    for (int o = 0; o < 4; ++o)
        c.push_back({ 20 + o, ebuCase20(fs, o, dur), 0.0 });
    return c;
}

inline Sig whiteNoise(size_t n, uint32_t seed, float amp)
{
    Sig v(n);
    for (auto& x : v)
    {
        seed = seed * 1664525u + 1013904223u;
        x = amp * static_cast<float>(static_cast<double>(seed >> 8) / 8388608.0 - 1.0);
    }
    return v;
}

inline bool report(bool ok, const char* name)
{
    std::printf("%s: %s\n", name, ok ? "ok" : "FAIL");
    return ok;
}

// Detector readings for x, aligned so that out[i] covers sample i and the points after it.
inline std::vector<double> detect(const Sig& x)
{
    TruePeakDetector d;
    const size_t lag = TruePeakDetector::kDelay - 1;
    std::vector<double> out(x.size(), 0.0);
    for (size_t i = 0; i < x.size() + lag + 1; ++i)
    {
        const double v = d.process(i < x.size() ? x[i] : 0.0f);
        if (i >= lag && i - lag < x.size()) out[i - lag] = std::max(out[i - lag], v);
        if (i >= lag + 1 && i - lag - 1 < x.size()) out[i - lag - 1] = std::max(out[i - lag - 1], v);
    }
    return out;
}

// Worst reading error (dB) of the detector against the reference over windows of w samples.
// A parabolic vertex is placed to within one sample, so the reading of a window may include the
// peak just outside it: under-reading is measured against the window, over-reading against the
// window widened by one sample on each side.
inline void windowErrors(const Sig& x, size_t from, size_t to, size_t w, const TruePeakRef& ref, double& under, double& over)
{
    const auto r = detect(x);
    for (size_t a = std::max<size_t>(from, 1); a + w + 1 <= to; a += w)
    {
        double dp = 0.0;
        for (size_t i = a; i < a + w; ++i) dp = std::max(dp, r[i]);
        under = std::min(under, db(dp) - db(ref.peak(x, a, a + w)));
        over = std::max(over, db(dp) - db(ref.peak(x, a - 1, a + w + 1)));
    }
}

// 1. The detector reads within a tenth of a dB of the 16x reference, in limiter hold windows.
inline bool detectorAccuracy(const TruePeakRef& ref)
{
    double under = 0.0, over = 0.0;
    for (double fs : { 44100.0, 48000.0 })
    {
        const size_t w = static_cast<size_t>(std::lround(0.0015 * fs));
        for (double f = 500.0; f <= 20000.0; f += 500.0)
            for (int ph = 0; ph < 16; ++ph)
            {
                const Sig x = sine(fs, f, 0.5, ph * 360.0 / 16.0, 0.02, 0.0);
                windowErrors(x, 200, 200 + w + 1, w, ref, under, over);
            }
    }
    std::printf("true-peak detector vs 16x reference, sines 0.5-20 kHz at 44.1/48 kHz: %+.3f .. %+.3f dB\n", under, over);
    bool ok = report(under >= -0.10 && over <= 0.05, "true-peak detector reads sines within -0.10/+0.05 dB");

    const double fs = 48000.0;
    const size_t w = 72;
    const Sig white = whiteNoise(24000, 7u, 0.5f);
    std::vector<double> wd(white.begin(), white.end());
    const Sig band = lowpass(wd, 20000.0 / fs);
    double uw = 0.0, ow = 0.0, ub = 0.0, ob = 0.0;
    windowErrors(white, 500, white.size() - 500, w, ref, uw, ow);
    windowErrors(band, 500, band.size() - 500, w, ref, ub, ob);
    std::printf("true-peak detector vs 16x reference, noise in 1.5 ms windows: to 20 kHz %+.3f .. %+.3f dB, full band %+.3f .. %+.3f dB\n",
                ub, ob, uw, ow);
    ok &= report(ub >= -0.10 && ob <= 0.05 && uw >= -0.20 && ow <= 0.10,
                 "true-peak detector reads noise within -0.10/+0.05 dB (to 20 kHz) and -0.20/+0.10 dB (full band)");
    return ok;
}

// 2. The limiter, set as the processor sets it, never lets the output true peak above -0.30 dBTP.
inline bool limiterCeiling(const TruePeakRef& ref)
{
    double worst = -100.0;
    std::string worstName;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        std::vector<std::pair<std::string, Sig>> sigs;
        for (auto& c : ebuTruePeakCases(fs, 0.3))
            sigs.push_back({ "EBU case " + std::to_string(c.id), c.x });
        for (double f : { 100.0, 1000.0, 5000.0, 9000.0, 11000.0, 15000.0, 19000.0 })
            sigs.push_back({ "sine " + std::to_string(static_cast<int>(f)) + " Hz", sine(fs, f, 0.5, 30.0, 0.3) });
        sigs.push_back({ "white noise", whiteNoise(static_cast<size_t>(0.3 * fs), 12345u, 1.0f) });

        for (auto& [name, x] : sigs)
        {
            const double g = std::pow(10.0, 6.0 / 20.0) / std::max(1.0e-9, ref.peak(x));
            MasterLimiter lim;
            lim.prepare(fs);
            lim.setThreshold(0.90f);
            lim.setCeiling(0.966f);
            lim.setHeadroomDb(-1.5f);
            Sig y(x.size() + static_cast<size_t>(lim.getLatencySamples()));
            for (size_t i = 0; i < y.size(); ++i)
            {
                float l = i < x.size() ? static_cast<float>(x[i] * g) : 0.0f, r = l;
                lim.process(l, r);
                y[i] = std::clamp(l, -1.0f, 1.0f);  // as the processor does after the limiter
            }
            const double tp = db(ref.peak(y));
            if (tp > worst) { worst = tp; worstName = name + " at " + std::to_string(static_cast<int>(fs)) + " Hz"; }
        }
    }
    std::printf("limiter output true peak, input at +6 dBTP (EBU 15-23, sines, white noise; 44.1/48/96 kHz): worst %+.2f dBTP (%s)\n",
                worst, worstName.c_str());
    return report(worst <= -0.30, "limiter output stays at or below -0.30 dBTP");
}

// Runs x (same on both channels) through a meter, publishing every 256 samples like a host
// block; returns the short-term reading after each publish.
inline std::vector<double> meterRun(OutputAnalyzer& a, const Sig& x)
{
    std::vector<double> s;
    for (size_t i = 0; i < x.size(); ++i)
    {
        a.process(x[i], x[i]);
        if ((i + 1) % 256 == 0)
        {
            a.publish();
            s.push_back(a.getShortTermLufs());
        }
    }
    return s;
}

inline Sig tone(double fs, double dbfs, double dur) { return sine(fs, 1000.0, std::pow(10.0, dbfs / 20.0), 0.0, dur, 0.0); }

// 3. The meter reads EBU Tech 3341 short-term loudness and true peak within the spec tolerances.
inline bool meterEbu()
{
    bool ok = true;
    for (double fs : { 44100.0, 48000.0, 96000.0 })
    {
        const int sr = static_cast<int>(fs);
        double err12 = 0.0;
        for (double level : { -23.0, -33.0 })  // cases 1 and 2
        {
            OutputAnalyzer a;
            a.prepare(fs);
            const auto s = meterRun(a, tone(fs, level, 4.0));
            err12 = std::max(err12, std::abs(s.back() - level));
        }

        double err9 = 0.0;  // case 9: 1.34 s at -20, 1.66 s at -30, five times: S stays at -23.0
        {
            Sig x;
            for (int k = 0; k < 5; ++k)
                for (const Sig& part : { tone(fs, -20.0, 1.34), tone(fs, -30.0, 1.66) })
                    x.insert(x.end(), part.begin(), part.end());
            OutputAnalyzer a;
            a.prepare(fs);
            const auto s = meterRun(a, x);
            for (size_t b = 0; b < s.size(); ++b)
                if (static_cast<double>(b + 1) * 256.0 / fs > 3.05)
                    err9 = std::max(err9, std::abs(s[b] + 23.0));
        }

        double err11 = 0.0;  // case 11: 20 tones of 3 s at -38..-19 dBFS between silences
        {
            OutputAnalyzer a;
            a.prepare(fs);
            for (int i = 0; i < 20; ++i)
            {
                Sig x(static_cast<size_t>(i * 0.15 * fs), 0.0f);
                const Sig t = tone(fs, -38.0 + i, 3.0);
                x.insert(x.end(), t.begin(), t.end());
                x.resize(x.size() + static_cast<size_t>((3.0 - i * 0.15) * fs), 0.0f);
                const auto s = meterRun(a, x);
                err11 = std::max(err11, std::abs(*std::max_element(s.begin(), s.end()) - (-38.0 + i)));
            }
        }
        std::printf("meter short-term at %d Hz: cases 1-2 err %.3f LU, case 9 err %.3f LU, case 11 err %.3f LU\n", sr, err12, err9, err11);
        ok &= report(err12 <= 0.1 && err9 <= 0.1 && err11 <= 0.1, "meter short-term loudness within EBU 3341 +-0.1 LU (cases 1, 2, 9, 11)");

        double lo = 0.0, hi = 0.0;
        for (auto& c : ebuTruePeakCases(fs, 1.0))
        {
            OutputAnalyzer a;
            a.prepare(fs);
            Sig x = c.x;
            x.resize(x.size() + 2048, 0.0f);
            meterRun(a, x);
            const double e = a.getTruePeakMaxDb() - c.expectedDbtp;
            lo = std::min(lo, e);
            hi = std::max(hi, e);
        }
        std::printf("meter true-peak max at %d Hz, EBU cases 15-23: error %+.3f .. %+.3f dB\n", sr, lo, hi);
        ok &= report(lo >= -0.4 && hi <= 0.2, "meter true peak within EBU 3341 +0.2/-0.4 dB (cases 15-23)");

        OutputAnalyzer a;
        a.prepare(fs);
        meterRun(a, tone(fs, -23.0, 4.0));
        const double psr = a.getPsrDb();
        Sig hot = ebuTruePeakCases(fs, 0.5)[4].x;  // case 19, +3 dBTP
        meterRun(a, hot);
        const double before = a.getTruePeakMaxDb();
        a.resetTruePeakMax();
        meterRun(a, tone(fs, -20.0, 0.2));
        const double after = a.getTruePeakMaxDb();
        std::printf("meter at %d Hz: PSR of a 1 kHz sine %.3f dB; true-peak max %+.2f dBTP, after reset and a -20 dBFS tone %+.2f dBTP\n",
                    sr, psr, before, after);
        ok &= report(std::abs(psr) <= 0.1 && std::abs(after + 20.0) <= 0.1, "meter PSR of a sine is 0 dB and the true-peak max resets");
    }
    return ok;
}

inline bool truePeakAndMeterChecks()
{
    const TruePeakRef ref;
    bool ok = detectorAccuracy(ref);
    ok &= limiterCeiling(ref);
    ok &= meterEbu();
    return ok;
}
} // namespace tpm
