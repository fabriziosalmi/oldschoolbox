#pragma once
// Reference true peak for the probes: 16x windowed-sinc interpolation (2 x 48 taps per phase,
// Kaiser beta 12), far finer than the 4x a meter or limiter can afford. It reads the EBU
// Tech 3341 true-peak cases 15-19 within 0.02 dB of their nominal values.
#include <algorithm>
#include <cmath>
#include <vector>

class TruePeakRef
{
public:
    static constexpr int H = 48;   // taps on each side of the interpolated point
    static constexpr int P = 16;   // oversampling factor

    TruePeakRef()
    {
        coeffs.resize(static_cast<size_t>(P * 2 * H));
        const double i0b = besselI0(kBeta);
        for (int p = 0; p < P; ++p)
            for (int m = -H + 1; m <= H; ++m)
            {
                const double t = m - static_cast<double>(p) / P;
                const double sinc = std::abs(t) < 1e-12 ? 1.0 : std::sin(kPi * t) / (kPi * t);
                const double r = t / H;
                const double w = std::abs(r) <= 1.0 ? besselI0(kBeta * std::sqrt(1.0 - r * r)) / i0b : 0.0;
                coeffs[static_cast<size_t>(p * 2 * H + (m + H - 1))] = sinc * w;
            }
    }

    // Largest absolute value of the band-limited signal between samples [from, to).
    double peak(const std::vector<float>& x, size_t from = 0, size_t to = 0) const
    {
        const long n = static_cast<long>(x.size());
        const long end = to > 0 ? std::min<long>(n, static_cast<long>(to)) : n;
        double pk = 0.0;
        for (long i = static_cast<long>(from); i < end; ++i)
        {
            pk = std::max(pk, std::abs(static_cast<double>(x[static_cast<size_t>(i)])));
            for (int p = 1; p < P; ++p)
            {
                const double* c = &coeffs[static_cast<size_t>(p * 2 * H)];
                double y = 0.0;
                const long lo = std::max<long>(0, i - H + 1), hi = std::min<long>(n - 1, i + H);
                for (long j = lo; j <= hi; ++j)
                    y += static_cast<double>(x[static_cast<size_t>(j)]) * c[j - i + H - 1];
                pk = std::max(pk, std::abs(y));
            }
        }
        return pk;
    }

    static double toDb(double a) { return 20.0 * std::log10(std::max(a, 1.0e-12)); }

private:
    static constexpr double kPi = 3.14159265358979323846;
    static constexpr double kBeta = 12.0;
    std::vector<double> coeffs;

    static double besselI0(double x)
    {
        double s = 1.0, t = 1.0;
        for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; }
        return s;
    }
};
