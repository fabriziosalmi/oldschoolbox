#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>
#include "HalfBand2x.h"
#include "../voices/DspConstants.h"

// Spiral Tribe / Freetekno performance FX for PERC 1 + PERC 2 + CHAOS Samples:
// 1) 12 dB/oct HPF @ 300 Hz on send (zero low-end mud)
// 2) Beat-synced metallic Jet Flanger (0.6 - 6.2 ms, resonant feedback)
// 3) Adjustable Distortion / Grit stage (0..100% range)
// 4) Beat-synced 3/16 Gated Decaying Dub Delay (each repeat chopped at 1/16 & fading down cleanly)
// Trigger: Click = 2-beat Throw (captures hits, then lets gated spiral tail decay naturally)
//          Shift+Click = Latch ON/OFF continuous
class SpiralFx
{
public:
    void prepare(double sr)
    {
        sampleRate = std::max(8000.0, sr);

        // Flanger buffer (~25 ms max)
        flangeSize = std::max(64, static_cast<int>(std::ceil(sampleRate * 0.025)) + 4);
        flangeL.assign(static_cast<size_t>(flangeSize), 0.0f);
        flangeR.assign(static_cast<size_t>(flangeSize), 0.0f);
        flangeWrite = 0;

        // Dub delay buffer (2.0 sec max)
        delaySize = std::max(128, static_cast<int>(std::ceil(sampleRate * 2.0)) + 4);
        delayL.assign(static_cast<size_t>(delaySize), 0.0f);
        delayR.assign(static_cast<size_t>(delaySize), 0.0f);
        delayWrite = 0;
        smoothedDelay = -1.0f;

        // Filters & smoothers
        hpAlpha     = static_cast<float>(std::exp(-Dsp::TWO_PI * 300.0 / sampleRate));
        lpAlpha     = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 5800.0 / sampleRate));
        dcAlpha     = static_cast<float>(std::exp(-Dsp::TWO_PI * 18.0 / sampleRate));
        sendAlpha   = 1.0f - static_cast<float>(std::exp(-1.0 / (0.005 * sampleRate)));
        gateAlpha   = 1.0f - static_cast<float>(std::exp(-1.0 / (0.0025 * sampleRate)));
        delayAlpha  = 1.0f - static_cast<float>(std::exp(-1.0 / (0.008 * sampleRate)));
        gritRampStep = static_cast<float>(1.0 / (0.005 * sampleRate));

        resetStates();
    }

    void resetStates()
    {
        std::fill(flangeL.begin(), flangeL.end(), 0.0f);
        std::fill(flangeR.begin(), flangeR.end(), 0.0f);
        std::fill(delayL.begin(), delayL.end(), 0.0f);
        std::fill(delayR.begin(), delayR.end(), 0.0f);
        flangeWrite = 0;
        delayWrite  = 0;
        smoothedDelay = -1.0f;
        gritBypassMix = 0.0f;
        gritWasActive = false;
        hp1L = hp1PrevL = hp2L = hp2PrevL = 0.0f;
        hp1R = hp1PrevR = hp2R = hp2PrevR = 0.0f;
        fbHpL = fbHpPrevL = fbHpR = fbHpPrevR = 0.0f;
        fbLpL = fbLpR = 0.0f;
        dcPrevL = dcOutL = dcPrevR = dcOutR = 0.0f;
        sendEnv = 0.0f;
        gateEnv = 1.0f;
        smDrive = 0.0f;
        tailEnergy = 0.0f;
        contentHold = 0;
        throwSamplesLeft = 0;
        latched.store(false, std::memory_order_release);
        throwRequested.store(false, std::memory_order_release);
        activeVisual.store(false, std::memory_order_relaxed);
        gritUpL.reset(); gritUpR.reset();
        gritDnL.reset(); gritDnR.reset();
        gritU1L = gritU1R = 0.0;
        gritF1L = gritF1R = fastTanhIntegral(0.0);
    }

    // UI thread: 1-click momentary Throw (captures 2 beats, then spirals down in volume)
    void triggerThrow()
    {
        if (latched.load(std::memory_order_acquire))
        {
            latched.store(false, std::memory_order_release);
            return;
        }
        throwRequested.store(true, std::memory_order_release);
    }

    // UI thread: Shift+Click toggles continuous Latch
    void toggleLatch()
    {
        const bool next = !latched.load(std::memory_order_acquire);
        latched.store(next, std::memory_order_release);
    }

    void setLatched(bool on) { latched.store(on, std::memory_order_release); }

    bool isLatched() const { return latched.load(std::memory_order_relaxed); }
    bool isActive()  const { return activeVisual.load(std::memory_order_relaxed); }

    // Audio thread: processes PERC1+PERC2+CHAOS input and ADDS spiral wet return into outL/outR
    void process(const float* inL, const float* inR,
                 float* outL, float* outR,
                 const float* fxDuckBuf,
                 int numSamples, float bpm, double startPpq, float driveAmt)
    {
        const float safeBpm = std::clamp(bpm, 40.0f, 240.0f);
        const double beatSec = 60.0 / static_cast<double>(safeBpm);

        if (throwRequested.exchange(false, std::memory_order_acq_rel))
            throwSamplesLeft = static_cast<int>(std::round(beatSec * 2.0 * sampleRate)); // 2-beat capture window

        const bool isLatch = latched.load(std::memory_order_acquire);
        const bool wantSend = isLatch || (throwSamplesLeft > 0);

        if (!wantSend && tailEnergy < 1.0e-5f && contentHold <= 0)
        {
            activeVisual.store(false, std::memory_order_relaxed);
            return;
        }

        // Beat-synced 3/16 (dotted-16th) dub delay time
        const float targetDelay = std::clamp(static_cast<float>(beatSec * 0.375 * sampleRate),
                                             16.0f, static_cast<float>(delaySize - 3));
        const double ppqPerSample = static_cast<double>(safeBpm) / (60.0 * sampleRate);
        const float targetDrv = std::clamp(driveAmt, 0.0f, 1.0f);

        auto posMod1 = [](double x) noexcept {
            double f = std::fmod(x, 1.0);
            if (f < 0.0) f += 1.0;
            return static_cast<float>(f);
        };

        float blockPeak = 0.0f;

        for (int i = 0; i < numSamples; ++i)
        {
            const bool sending = isLatch || (throwSamplesLeft > 0);
            if (throwSamplesLeft > 0) --throwSamplesLeft;

            const float targetSend = sending ? 1.0f : 0.0f;
            sendEnv += sendAlpha * (targetSend - sendEnv);
            smDrive += sendAlpha * (targetDrv  - smDrive);

            // 1. 12 dB/oct HPF @ 300 Hz on Percs+Samples send (NaN/Inf safe)
            const float sInL = std::isfinite(inL[i]) ? inL[i] : 0.0f;
            const float sInR = std::isfinite(inR[i]) ? inR[i] : 0.0f;
            const float rawL = sInL * sendEnv;
            const float rawR = sInR * sendEnv;
            hp1L = hpAlpha * (hp1L + rawL - hp1PrevL); hp1PrevL = rawL;
            hp2L = hpAlpha * (hp2L + hp1L - hp2PrevL); hp2PrevL = hp1L;
            hp1R = hpAlpha * (hp1R + rawR - hp1PrevR); hp1PrevR = rawR;
            hp2R = hpAlpha * (hp2R + hp1R - hp2PrevR); hp2PrevR = hp1R;

            // 2. Beat-synced Jet Flanger (2-bar sweep, 0.6 - 6.2 ms, stereo phase offset)
            const double curPpq = startPpq + static_cast<double>(i) * ppqPerSample;
            const float flPhaseL = posMod1(curPpq * 0.125); // 1 cycle per 2 bars (8 beats)
            const float flPhaseR = posMod1(curPpq * 0.125 + 0.18);
            const float lfoL = 0.5f - 0.5f * fastSin(Dsp::HALF_PI_F - flPhaseL * Dsp::TWO_PI_F);
            const float lfoR = 0.5f - 0.5f * fastSin(Dsp::HALF_PI_F - flPhaseR * Dsp::TWO_PI_F);

            const float flDelL = (0.0006f + lfoL * 0.0056f) * static_cast<float>(sampleRate);
            const float flDelR = (0.0006f + lfoR * 0.0056f) * static_cast<float>(sampleRate);

            auto readHermite = [](const std::vector<float>& buf, int wPos, int sz, float del) -> float {
                const int di = static_cast<int>(del);
                const float f = del - static_cast<float>(di);
                int i1 = wPos - di;     if (i1 < 0)   i1 += sz;
                int i0 = i1 + 1;        if (i0 >= sz) i0 -= sz;
                int i2 = i1 - 1;        if (i2 < 0)   i2 += sz;
                int i3 = i2 - 1;        if (i3 < 0)   i3 += sz;
                const float y0 = buf[static_cast<size_t>(i0)];
                const float y1 = buf[static_cast<size_t>(i1)];
                const float y2 = buf[static_cast<size_t>(i2)];
                const float y3 = buf[static_cast<size_t>(i3)];
                const float c0 = y1;
                const float c1 = 0.5f * (y2 - y0);
                const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
                const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
                return ((c3 * f + c2) * f + c1) * f + c0;
            };

            const float flTapL = readHermite(flangeL, flangeWrite, flangeSize, flDelL);
            const float flTapR = readHermite(flangeR, flangeWrite, flangeSize, flDelR);

            // Resonant metallic jet flange feedback (soft-limited + NaN/Inf safe)
            const float flWrL = fastTanh(hp2L + flTapL * 0.64f);
            const float flWrR = fastTanh(hp2R + flTapR * 0.64f);
            flangeL[static_cast<size_t>(flangeWrite)] = std::isfinite(flWrL) ? flWrL : 0.0f;
            flangeR[static_cast<size_t>(flangeWrite)] = std::isfinite(flWrR) ? flWrR : 0.0f;
            if (++flangeWrite >= flangeSize) flangeWrite = 0;

            float fL = (hp2L + flTapL * 0.85f) * 0.65f;
            float fR = (hp2R + flTapR * 0.85f) * 0.65f;

            // 3. 2x Oversampled + ADAA Distortion / Grit range (0..100%, smoothed & phase-matched inside 2x)
            if (smDrive > 0.001f)
            {
                gritWasActive = true;
                const float drv = smDrive;
                const float gritEngage = std::min(1.0f, drv * 25.0f);
                const double driveGain = 1.0 + static_cast<double>(drv) * 7.5; // up to ~8.5x saturation
                const float driveComp = 1.0f / (1.0f + drv * 0.58f);           // balanced loudness across 0..100%
                const double driveBias = static_cast<double>(drv) * 0.08;
                const float driveBiasTanh = fastTanh(static_cast<float>(driveBias));

                float u0L = 0.0f, u1L = 0.0f, u0R = 0.0f, u1R = 0.0f;
                gritUpL.upsample(fL, u0L, u1L);
                gritUpR.upsample(fR, u0R, u1R);
                const float s0L = (fastTanhAdaa(static_cast<double>(u0L) * driveGain + driveBias, gritU1L, gritF1L) - driveBiasTanh) * driveComp;
                const float s1L = (fastTanhAdaa(static_cast<double>(u1L) * driveGain + driveBias, gritU1L, gritF1L) - driveBiasTanh) * driveComp;
                const float s0R = (fastTanhAdaa(static_cast<double>(u0R) * driveGain + driveBias, gritU1R, gritF1R) - driveBiasTanh) * driveComp;
                const float s1R = (fastTanhAdaa(static_cast<double>(u1R) * driveGain + driveBias, gritU1R, gritF1R) - driveBiasTanh) * driveComp;
                const float outGritL = gritDnL.downsample(u0L + gritEngage * (s0L - u0L), u1L + gritEngage * (s1L - u1L));
                const float outGritR = gritDnR.downsample(u0R + gritEngage * (s0R - u0R), u1R + gritEngage * (s1R - u1R));
                if (gritBypassMix < 1.0f)
                {
                    gritBypassMix = std::min(1.0f, gritBypassMix + gritRampStep);
                    fL = fL + gritBypassMix * (outGritL - fL);
                    fR = fR + gritBypassMix * (outGritR - fR);
                }
                else
                {
                    fL = outGritL;
                    fR = outGritR;
                }
            }
            else if (gritBypassMix > 0.0f)
            {
                float u0L = 0.0f, u1L = 0.0f, u0R = 0.0f, u1R = 0.0f;
                gritUpL.upsample(fL, u0L, u1L);
                gritUpR.upsample(fR, u0R, u1R);
                const float outGritL = gritDnL.downsample(u0L, u1L);
                const float outGritR = gritDnR.downsample(u0R, u1R);
                gritBypassMix = std::max(0.0f, gritBypassMix - gritRampStep);
                fL = fL + gritBypassMix * (outGritL - fL);
                fR = fR + gritBypassMix * (outGritR - fR);
                if (gritBypassMix <= 0.0f)
                {
                    gritUpL.reset(); gritUpR.reset();
                    gritDnL.reset(); gritDnR.reset();
                    gritU1L = gritU1R = 0.0;
                    gritF1L = gritF1R = fastTanhIntegral(0.0);
                    gritWasActive = false;
                }
            }
            else if (gritWasActive)
            {
                gritUpL.reset(); gritUpR.reset();
                gritDnL.reset(); gritDnR.reset();
                gritU1L = gritU1R = 0.0;
                gritF1L = gritF1R = fastTanhIntegral(0.0);
                gritBypassMix = 0.0f;
                gritWasActive = false;
            }

            // 4. Beat-synced 3/16 Decaying Dub Delay with 300 Hz HPF + 5.8 kHz LP damping in feedback
            if (smoothedDelay < 0.0f)
                smoothedDelay = targetDelay;
            else
                smoothedDelay += delayAlpha * (targetDelay - smoothedDelay);
            const float dL = readHermite(delayL, delayWrite, delaySize, smoothedDelay);
            const float dR = readHermite(delayR, delayWrite, delaySize, smoothedDelay);

            const float fbAmt = isLatch ? 0.80f : 0.76f; // clean progressive volume decay
            const float fbInL = fL + dL * fbAmt;
            const float fbInR = fR + dR * fbAmt;

            fbHpL = hpAlpha * (fbHpL + fbInL - fbHpPrevL); fbHpPrevL = fbInL;
            fbHpR = hpAlpha * (fbHpR + fbInR - fbHpPrevR); fbHpPrevR = fbInR;
            fbLpL += lpAlpha * (fbHpL - fbLpL);
            fbLpR += lpAlpha * (fbHpR - fbLpR);

            const float dlWrL = fastTanh(fbLpL * 1.05f);
            const float dlWrR = fastTanh(fbLpR * 1.05f);
            delayL[static_cast<size_t>(delayWrite)] = std::isfinite(dlWrL) ? dlWrL : 0.0f;
            delayR[static_cast<size_t>(delayWrite)] = std::isfinite(dlWrR) ? dlWrR : 0.0f;
            if (++delayWrite >= delaySize) delayWrite = 0;

            // Keep delay line alive while written echoes travel through the 3/16 buffer
            if (std::max(std::abs(dlWrL), std::abs(dlWrR)) > 1.0e-4f)
                contentHold = static_cast<int>(smoothedDelay) + 8;
            else if (contentHold > 0)
                --contentHold;

            // 5. Beat-synced 1/16 Rhythmic Gate on the decaying spiral wet return (anti-click smoothed)
            const float gatePhase = posMod1(curPpq * 4.0); // 16th-note pulse (pre-roll safe)
            const float targetGate = (gatePhase < 0.56f) ? 1.0f : 0.08f; // deep rhythmic chop (leaves tiny air)
            gateEnv += gateAlpha * (targetGate - gateEnv);

            float wetL = (fL * 0.45f + dL * 0.92f) * gateEnv;
            float wetR = (fR * 0.45f + dR * 0.92f) * gateEnv;
            // 18 Hz DC blocker on spiral wet return (clears any asymmetric grit offset)
            dcOutL = (wetL - dcPrevL) + dcAlpha * dcOutL; dcPrevL = wetL; wetL = dcOutL;
            dcOutR = (wetR - dcPrevR) + dcAlpha * dcOutR; dcPrevR = wetR; wetR = dcOutR;

            // Balanced mono-leaning return (Mid + 35% Side) + subtle kick ducking
            const float mid  = 0.5f * (wetL + wetR);
            const float side = 0.5f * (wetL - wetR) * 0.35f;
            const float duck = (fxDuckBuf != nullptr) ? (0.45f + 0.55f * fxDuckBuf[i]) : 1.0f;

            const float addL = (mid + side) * duck * 0.85f;
            const float addR = (mid - side) * duck * 0.85f;
            outL[i] += addL;
            outR[i] += addR;

            blockPeak = std::max(blockPeak, std::max(std::abs(dL), std::abs(dR)));
            blockPeak = std::max(blockPeak, std::max(std::abs(addL), std::abs(addR)));
        }

        tailEnergy = blockPeak;
        activeVisual.store(wantSend || (tailEnergy > 0.008f), std::memory_order_relaxed);
    }

private:
    double sampleRate = 44100.0;

    std::vector<float> flangeL, flangeR;
    int flangeSize = 64, flangeWrite = 0;

    std::vector<float> delayL, delayR;
    int delaySize = 128, delayWrite = 0;
    float smoothedDelay = 6000.0f;

    float hpAlpha = 0.95f, lpAlpha = 0.45f, dcAlpha = 0.997f;
    float sendAlpha = 0.004f, gateAlpha = 0.01f, delayAlpha = 0.003f;
    float gritRampStep = 1.0f / 220.0f;
    float gritBypassMix = 0.0f;
    bool  gritWasActive = false;

    float hp1L = 0.0f, hp1PrevL = 0.0f, hp2L = 0.0f, hp2PrevL = 0.0f;
    float hp1R = 0.0f, hp1PrevR = 0.0f, hp2R = 0.0f, hp2PrevR = 0.0f;
    float fbHpL = 0.0f, fbHpPrevL = 0.0f, fbHpR = 0.0f, fbHpPrevR = 0.0f;
    float fbLpL = 0.0f, fbLpR = 0.0f;
    float dcPrevL = 0.0f, dcOutL = 0.0f, dcPrevR = 0.0f, dcOutR = 0.0f;

    float sendEnv = 0.0f;
    float gateEnv = 1.0f;
    float smDrive = 0.0f;
    float tailEnergy = 0.0f;
    int   contentHold = 0;
    int   throwSamplesLeft = 0;

    HalfBand2x gritUpL {}, gritUpR {}, gritDnL {}, gritDnR {};
    double gritU1L = 0.0, gritF1L = fastTanhIntegral(0.0);
    double gritU1R = 0.0, gritF1R = fastTanhIntegral(0.0);

    std::atomic<bool> throwRequested { false };
    std::atomic<bool> latched        { false };
    std::atomic<bool> activeVisual   { false };
};
