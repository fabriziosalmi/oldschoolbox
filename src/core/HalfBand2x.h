#pragma once

// 2x oversampling with a polyphase half-band IIR allpass pair (Laurent de Soras HIIR design,
// 4 coefficients): one state upsamples 1 -> 2, another downsamples 2 -> 1. Used by the master
// drive and by the saturating channel inserts, so a shaper runs at twice the sample rate and
// what it generates above the base Nyquist is filtered out before decimation.
// Measured at 44.1 kHz: up then down is flat within 0.001 dB to 20 kHz; the downsampler rejects
// what would fold to 19 kHz by 37 dB, to 18.1 kHz by 53 dB and to 16 kHz or lower by 69 dB or more.
class HalfBand2x
{
public:
    // One input sample -> two samples at twice the rate.
    inline void upsample(float x, float& u0, float& u1) noexcept
    {
        u0 = a1.tick(a0.tick(x, kA0), kA1);
        u1 = b1.tick(b0.tick(x, kB0), kB1);
    }

    // Two samples at twice the rate -> one output sample.
    inline float downsample(float y0, float y1) noexcept
    {
        // Cross-pair branches (y0 -> B, y1 -> A) so both paths share identical total
        // phase delay (A + B) across the passband and cancel out-of-phase above Nyquist.
        const float d0 = b1.tick(b0.tick(y0, kB0), kB1);
        const float d1 = a1.tick(a0.tick(y1, kA0), kA1);
        return 0.5f * (d0 + d1);
    }

    inline void reset() noexcept
    {
        a0 = {};
        a1 = {};
        b0 = {};
        b1 = {};
    }

private:
    static constexpr float kA0 = 0.07986642623635751f;
    static constexpr float kA1 = 0.5453536510711322f;
    static constexpr float kB0 = 0.28382934487410993f;
    static constexpr float kB1 = 0.8344118914807379f;

    struct ApSection
    {
        float x1 = 0.0f;
        float y1 = 0.0f;

        inline float tick(float x, float c) noexcept
        {
            const float y = c * (x - y1) + x1;
            x1 = x;
            y1 = y;
            return y;
        }
    };

    ApSection a0 {}, a1 {};
    ApSection b0 {}, b1 {};
};
