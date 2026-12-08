#pragma once
#include <algorithm>
#include <array>
#include <cmath>

// Streaming true-peak detector (ITU-R BS.1770 Annex 2 method: 4x oversampled peak).
//
// Each input sample yields the largest magnitude of the band-limited signal around the sample
// that entered Half samples earlier: the sample itself, the three 4x interpolated points after
// it (polyphase windowed-sinc FIR, Kaiser window, 2 * Half taps per phase, each phase normalised
// to unity DC gain), and a parabolic refinement of every local maximum of the 4x sequence, which
// removes most of the under-read of a bare 4x grid (cos(pi f / 4 fs), 0.56 dB at 20 kHz / 44.1 kHz).
// A vertex between the last 4x point of a sample and the next sample is reported one call later,
// so a peak is fully read kDelay = Half + 1 samples after it enters.
// Measured against a 16x reference (tests/TruePeakRef.h), TruePeakDetector (Half 32, beta 6):
// within 0.03 dB on noise band-limited to 20 kHz, -0.08 dB on full-band white noise at 48 kHz.
// The input is kept twice in a linear buffer so the filter window is contiguous, and each phase
// sums in eight fixed lanes: the order is fixed (same result on every build) and the compiler
// turns the lanes into SIMD registers.
// Fixed-size state, no allocation, real-time safe.
template <int Half, int BetaTenths>
class TruePeakDetectorT
{
public:
    static constexpr int kDelay = Half + 1;  // input samples until a peak is fully read

    TruePeakDetectorT()
    {
        const double kaiserBeta = BetaTenths / 10.0;
        const double i0b = besselI0(kaiserBeta);
        std::array<double, kTaps> tmp {};
        for (int p = 1; p < 4; ++p)
        {
            double sum = 0.0;
            for (int k = 0; k < kTaps; ++k)
            {
                // tap k multiplies x[n - Half + 1 + k]; the interpolated point sits at n + p / 4
                const double t = static_cast<double>(k - Half + 1) - static_cast<double>(p) / 4.0;
                const double sinc = std::abs(t) < 1.0e-12 ? 1.0 : std::sin(kPi * t) / (kPi * t);
                const double r = t / static_cast<double>(Half);
                const double w = std::abs(r) <= 1.0 ? besselI0(kaiserBeta * std::sqrt(1.0 - r * r)) / i0b : 0.0;
                tmp[static_cast<size_t>(k)] = sinc * w;
                sum += sinc * w;
            }
            for (int k = 0; k < kTaps; ++k)
                coeffs[static_cast<size_t>((p - 1) * kTaps + k)] = static_cast<float>(tmp[static_cast<size_t>(k)] / sum);
        }
        reset();
    }

    void reset() noexcept
    {
        buf.fill(0.0f);
        pos = 0;
        prev2 = prev1 = 0.0;
    }

    // Push one input sample; returns the true-peak magnitude around the sample kDelay samples back.
    float process(float x) noexcept
    {
        buf[static_cast<size_t>(pos)] = x;
        buf[static_cast<size_t>(pos + kTaps)] = x;
        pos = pos + 1 == kTaps ? 0 : pos + 1;
        // window w[0 .. kTaps - 1] = x[n - Half + 1 .. n + Half] around the centre n = newest - Half
        const float* w = &buf[static_cast<size_t>(pos)];

        // the three phases in one pass, eight lanes each: 24 independent sums instead of 3 chains
        float acc[3][kLanes] {};
        const float* c1 = &coeffs[0];
        const float* c2 = &coeffs[static_cast<size_t>(kTaps)];
        const float* c3 = &coeffs[static_cast<size_t>(2 * kTaps)];
        for (int k = 0; k < kTaps; k += kLanes)
            for (int l = 0; l < kLanes; ++l)
            {
                const float v = w[k + l];
                acc[0][l] += c1[k + l] * v;
                acc[1][l] += c2[k + l] * v;
                acc[2][l] += c3[k + l] * v;
            }

        double pk = push(w[Half - 1]);
        for (int p = 0; p < 3; ++p)
        {
            const float* a = acc[p];
            const float y = ((a[0] + a[1]) + (a[2] + a[3])) + ((a[4] + a[5]) + (a[6] + a[7]));
            pk = std::max(pk, push(static_cast<double>(y)));
        }
        return static_cast<float>(pk);
    }

private:
    static constexpr double kPi = 3.14159265358979323846;
    static constexpr int kTaps = 2 * Half;
    static constexpr int kLanes = 8;
    static_assert(kTaps % kLanes == 0, "the summing lanes need kTaps to be a multiple of 8");

    std::array<float, 3 * kTaps> coeffs {};
    std::array<float, 2 * kTaps> buf {};
    int pos = 0;
    double prev2 = 0.0, prev1 = 0.0;

    // Appends one 4x point; returns its magnitude, or the refined vertex if the previous point
    // turned out to be a local extremum.
    double push(double v) noexcept
    {
        double pk = std::abs(v);
        const double a = prev2, b = prev1, c = v;
        const double s = b >= 0.0 ? 1.0 : -1.0;
        const double sa = s * a, sb = s * b, sc = s * c;
        const double curv = 2.0 * sb - sa - sc;
        if (sb >= sa && sb >= sc && curv > 1.0e-12)
            pk = std::max(pk, sb + (sa - sc) * (sa - sc) / (8.0 * curv));
        prev2 = prev1;
        prev1 = v;
        return pk;
    }

    static double besselI0(double x)
    {
        double s = 1.0, t = 1.0;
        for (int k = 1; k < 40; ++k) { t *= (x / (2.0 * k)) * (x / (2.0 * k)); s += t; }
        return s;
    }
};

using TruePeakDetector = TruePeakDetectorT<32, 60>;
