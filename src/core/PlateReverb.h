#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>
#include "../voices/DspConstants.h"

// Jon Dattorro (JAES 1997) Modulated Plate Reverb Tank:
// - 160 Hz input HPF + 8.5 kHz bandwidth LPF (keeps sub-bass out of the plate)
// - 4 series input diffuser allpasses (dense early reflections, zero metallic ping)
// - Figure-8 cross-coupled stereo tank with quadrature LFO-modulated tank allpasses
//   (eliminates metallic comb ringing on long 303/snare tails)
// - Sample-rate-invariant delay scaling & HF damping (44.1..192 kHz)
// - Multi-tap stereo decorrelated readout + 18 Hz output DC blocker
// - 100% RT-safe: all buffers allocated in prepare(), zero runtime allocations.
class PlateReverb
{
public:
    void prepare(double sr)
    {
        sampleRate = std::max(8000.0, sr);
        // Dattorro reference sample rate is 29761 Hz
        const double scale = sampleRate / 29761.0;

        auto alloc = [](DelayLine& dl, int refSamples, double sc, int extraMod = 0) {
            const int base = std::max(4, static_cast<int>(std::round(refSamples * sc)));
            dl.baseLen = base;
            dl.size    = base + extraMod + 8;
            dl.buf.assign(static_cast<size_t>(dl.size), 0.0f);
            dl.writePos = 0;
        };

        // 18 ms pre-delay preserves dry drum/303 attack transients before plate onset
        {
            const int pdBase = std::max(4, static_cast<int>(std::round(0.018 * sampleRate)));
            preDelay.baseLen  = pdBase;
            preDelay.size     = pdBase + 4;
            preDelay.buf.assign(static_cast<size_t>(preDelay.size), 0.0f);
            preDelay.writePos = 0;
        }

        // 4 input diffuser allpasses
        alloc(inAp[0], 142, scale);
        alloc(inAp[1], 107, scale);
        alloc(inAp[2], 379, scale);
        alloc(inAp[3], 277, scale);

        // Tank L & R (modulated AP + delay1 + decay AP + delay2)
        modExcursion = static_cast<float>(std::max(2.0, 8.0 * scale));
        const int modPad = static_cast<int>(std::ceil(modExcursion)) + 4;
        alloc(tankModApL, 672,  scale, modPad);
        alloc(tankModApR, 908,  scale, modPad);
        alloc(tankDel1L,  4453, scale);
        alloc(tankDel1R,  4217, scale);
        alloc(tankDecApL, 1800, scale);
        alloc(tankDecApR, 2656, scale);
        alloc(tankDel2L,  3720, scale);
        alloc(tankDel2R,  3163, scale);

        // Multi-tap readout offsets (scaled from Dattorro 1997 Table 2)
        tapL[0] = std::clamp(static_cast<int>(std::round(266  * scale)), 1, tankDel1R.baseLen - 1);
        tapL[1] = std::clamp(static_cast<int>(std::round(2974 * scale)), 1, tankDel1R.baseLen - 1);
        tapL[2] = std::clamp(static_cast<int>(std::round(1913 * scale)), 1, tankDecApR.baseLen - 1);
        tapL[3] = std::clamp(static_cast<int>(std::round(1996 * scale)), 1, tankDel2R.baseLen - 1);
        tapL[4] = std::clamp(static_cast<int>(std::round(1990 * scale)), 1, tankDel1L.baseLen - 1);
        tapL[5] = std::clamp(static_cast<int>(std::round(187  * scale)), 1, tankDecApL.baseLen - 1);
        tapL[6] = std::clamp(static_cast<int>(std::round(1066 * scale)), 1, tankDel2L.baseLen - 1);

        tapR[0] = std::clamp(static_cast<int>(std::round(353  * scale)), 1, tankDel1L.baseLen - 1);
        tapR[1] = std::clamp(static_cast<int>(std::round(3627 * scale)), 1, tankDel1L.baseLen - 1);
        tapR[2] = std::clamp(static_cast<int>(std::round(1228 * scale)), 1, tankDecApL.baseLen - 1);
        tapR[3] = std::clamp(static_cast<int>(std::round(2673 * scale)), 1, tankDel2L.baseLen - 1);
        tapR[4] = std::clamp(static_cast<int>(std::round(2111 * scale)), 1, tankDel1R.baseLen - 1);
        tapR[5] = std::clamp(static_cast<int>(std::round(335  * scale)), 1, tankDecApR.baseLen - 1);
        tapR[6] = std::clamp(static_cast<int>(std::round(121  * scale)), 1, tankDel2R.baseLen - 1);

        inHpAlpha = static_cast<float>(std::exp(-Dsp::TWO_PI * 160.0 / sampleRate));
        inBwAlpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 8500.0 / sampleRate));
        dcAlpha   = static_cast<float>(std::exp(-Dsp::TWO_PI * 18.0 / sampleRate));
        paramSmooth = 1.0f - static_cast<float>(std::exp(-1.0 / (0.005 * sampleRate)));
        lfoIncL   = static_cast<float>(Dsp::TWO_PI * 0.55 / sampleRate);
        lfoIncR   = static_cast<float>(Dsp::TWO_PI * 0.73 / sampleRate);

        setParams(lastSize, lastDamp);
        smDecay = decay;
        smDampAlpha = dampAlpha;
        reset();
    }

    void reset()
    {
        preDelay.clear();
        for (auto& ap : inAp) ap.clear();
        tankModApL.clear(); tankModApR.clear();
        tankDel1L.clear();  tankDel1R.clear();
        tankDecApL.clear(); tankDecApR.clear();
        tankDel2L.clear();  tankDel2R.clear();
        inHpState = inHpPrev = inBwState = 0.0f;
        dampStateL = dampStateR = 0.0f;
        tankOutL = tankOutR = 0.0f;
        dcPrevL = dcOutL = dcPrevR = dcOutR = 0.0f;
        lfoPhaseL = 0.0f;
        lfoPhaseR = Dsp::HALF_PI_F;
    }

    // size: 0..1 (plate decay). damp: 0..1 (HF damping, sample-rate invariant!).
    void setParams(float size, float damp)
    {
        lastSize = std::clamp(size, 0.0f, 1.0f);
        lastDamp = std::clamp(damp, 0.0f, 1.0f);
        decay    = 0.35f + lastSize * 0.57f; // 0.35 .. 0.92 (rich plate without runaway)
        const float dampHz = 12000.0f * std::pow(1400.0f / 12000.0f, lastDamp);
        dampAlpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * static_cast<double>(dampHz) / sampleRate));
    }

    // Process one stereo sample. Returns wet signal (caller mixes with dry).
    void process(float inL, float inR, float& outL, float& outR)
    {
        if (!std::isfinite(inL)) inL = 0.0f;
        if (!std::isfinite(inR)) inR = 0.0f;

        // 1. Mono sum + 160 Hz HPF + 8.5 kHz bandwidth LPF
        const float monoIn = (inL + inR) * 0.35f;
        inHpState = inHpAlpha * (inHpState + monoIn - inHpPrev);
        inHpPrev  = monoIn;
        inBwState += inBwAlpha * (inHpState - inBwState);

        // 2. 18 ms pre-delay + 4 series input diffusers (g = 0.75, 0.75, 0.625, 0.625)
        float x = tickDelay(preDelay, inBwState);
        x = tickAllpass(inAp[0], x, 0.75f);
        x = tickAllpass(inAp[1], x, 0.75f);
        x = tickAllpass(inAp[2], x, 0.625f);
        x = tickAllpass(inAp[3], x, 0.625f);

        // 3. Quadrature LFOs for tank modulation (kills metallic ringing)
        lfoPhaseL += lfoIncL; if (lfoPhaseL >= Dsp::TWO_PI_F) lfoPhaseL -= Dsp::TWO_PI_F;
        lfoPhaseR += lfoIncR; if (lfoPhaseR >= Dsp::TWO_PI_F) lfoPhaseR -= Dsp::TWO_PI_F;
        const float modL = fastSin(lfoPhaseL) * modExcursion;
        const float modR = fastSin(lfoPhaseR) * modExcursion;

        // 4. Figure-8 Cross-Coupled Stereo Plate Tank (smoothed decay & damping)
        smDecay     += paramSmooth * (decay     - smDecay);
        smDampAlpha += paramSmooth * (dampAlpha - smDampAlpha);

        // Left tank fed by diffused input + Right tank output
        float sL = fastTanh(x + tankOutR * smDecay);
        sL = tickModAllpass(tankModApL, sL, -0.70f, modL);
        const float d1L = tickDelay(tankDel1L, sL);
        dampStateL += smDampAlpha * (d1L - dampStateL);
        float sL2 = dampStateL * smDecay;
        sL2 = tickAllpass(tankDecApL, sL2, 0.50f);
        tankOutL = tickDelay(tankDel2L, sL2);

        // Right tank fed by diffused input + Left tank output
        float sR = fastTanh(x + tankOutL * smDecay);
        sR = tickModAllpass(tankModApR, sR, -0.70f, modR);
        const float d1R = tickDelay(tankDel1R, sR);
        dampStateR += smDampAlpha * (d1R - dampStateR);
        float sR2 = dampStateR * smDecay;
        sR2 = tickAllpass(tankDecApR, sR2, 0.50f);
        tankOutR = tickDelay(tankDel2R, sR2);

        // 5. Dattorro multi-tap stereo decorrelated readout
        float wL =  tankDel1R.readTap(tapL[0])
                  + tankDel1R.readTap(tapL[1])
                  - tankDecApR.readTap(tapL[2])
                  + tankDel2R.readTap(tapL[3])
                  - tankDel1L.readTap(tapL[4])
                  - tankDecApL.readTap(tapL[5])
                  - tankDel2L.readTap(tapL[6]);

        float wR =  tankDel1L.readTap(tapR[0])
                  + tankDel1L.readTap(tapR[1])
                  - tankDecApL.readTap(tapR[2])
                  + tankDel2L.readTap(tapR[3])
                  - tankDel1R.readTap(tapR[4])
                  - tankDecApR.readTap(tapR[5])
                  - tankDel2R.readTap(tapR[6]);

        wL *= 0.32f;
        wR *= 0.32f;

        // 6. 18 Hz DC blocker
        dcOutL = (wL - dcPrevL) + dcAlpha * dcOutL; dcPrevL = wL;
        dcOutR = (wR - dcPrevR) + dcAlpha * dcOutR; dcPrevR = wR;
        outL = std::isfinite(dcOutL) ? dcOutL : 0.0f;
        outR = std::isfinite(dcOutR) ? dcOutR : 0.0f;
    }

private:
    struct DelayLine
    {
        std::vector<float> buf;
        int size    = 8;
        int baseLen = 4;
        int writePos = 0;

        void clear()
        {
            std::fill(buf.begin(), buf.end(), 0.0f);
            writePos = 0;
        }

        inline float readTap(int tapSamples) const noexcept
        {
            int idx = writePos - tapSamples;
            if (idx < 0) idx += size;
            return buf[static_cast<size_t>(idx)];
        }

        inline float readFrac(float delaySamples) const noexcept
        {
            // 4-point Hermite cubic interpolation (avoids linear HF dulling drift at 44.1 vs 96/192 kHz)
            const int di = static_cast<int>(delaySamples);
            const float f = delaySamples - static_cast<float>(di);
            int i1 = writePos - di; if (i1 < 0)    i1 += size;
            int i0 = i1 + 1;        if (i0 >= size) i0 -= size;
            int i2 = i1 - 1;        if (i2 < 0)    i2 += size;
            int i3 = i2 - 1;        if (i3 < 0)    i3 += size;
            const float y0 = buf[static_cast<size_t>(i0)];
            const float y1 = buf[static_cast<size_t>(i1)];
            const float y2 = buf[static_cast<size_t>(i2)];
            const float y3 = buf[static_cast<size_t>(i3)];
            const float c0 = y1;
            const float c1 = 0.5f * (y2 - y0);
            const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * f + c2) * f + c1) * f + c0;
        }

        inline void write(float v) noexcept
        {
            buf[static_cast<size_t>(writePos)] = v;
            if (++writePos >= size) writePos = 0;
        }
    };

    static inline float tickDelay(DelayLine& dl, float in) noexcept
    {
        const float out = dl.readTap(dl.baseLen);
        dl.write(in);
        return out;
    }

    static inline float tickAllpass(DelayLine& dl, float in, float g) noexcept
    {
        const float delayed = dl.readTap(dl.baseLen);
        const float v = in - g * delayed;
        dl.write(v);
        return delayed + g * v;
    }

    static inline float tickModAllpass(DelayLine& dl, float in, float g, float modOffset) noexcept
    {
        const float del = std::clamp(static_cast<float>(dl.baseLen) + modOffset,
                                     2.0f, static_cast<float>(dl.size - 3));
        const float delayed = dl.readFrac(del);
        const float v = in - g * delayed;
        dl.write(v);
        return delayed + g * v;
    }

    double sampleRate   = 44100.0;
    float  lastSize     = 0.55f;
    float  lastDamp     = 0.35f;
    float  decay        = 0.65f;
    float  dampAlpha    = 0.35f;
    float  smDecay      = 0.65f;
    float  smDampAlpha  = 0.35f;
    float  paramSmooth  = 0.0045f;
    float  inHpAlpha    = 0.977f;
    float  inBwAlpha    = 0.70f;
    float  dcAlpha      = 0.997f;
    float  modExcursion = 8.0f;
    float  lfoPhaseL    = 0.0f, lfoPhaseR = Dsp::HALF_PI_F;
    float  lfoIncL      = 0.00008f, lfoIncR = 0.00010f;

    float  inHpState = 0.0f, inHpPrev = 0.0f, inBwState = 0.0f;
    float  dampStateL = 0.0f, dampStateR = 0.0f;
    float  tankOutL = 0.0f, tankOutR = 0.0f;
    float  dcPrevL = 0.0f, dcOutL = 0.0f, dcPrevR = 0.0f, dcOutR = 0.0f;

    DelayLine preDelay {};
    std::array<DelayLine, 4> inAp {};
    DelayLine tankModApL {}, tankModApR {};
    DelayLine tankDel1L  {}, tankDel1R  {};
    DelayLine tankDecApL {}, tankDecApR {};
    DelayLine tankDel2L  {}, tankDel2R  {};
    std::array<int, 7> tapL {};
    std::array<int, 7> tapR {};
};
