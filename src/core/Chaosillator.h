#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>
#include "HalfBand2x.h"
#include "../voices/DspConstants.h"

// Studio-grade Kaoss-style X-Y live performance FX processor with exclusive routing
// (MASTER, DRUMS, BASS, CHAOS, or single channel KICK..BASS2).
//
// Audio quality engineering:
//   - ModeFilter: Xone/DJM-style dual LP/HP SVF with click-free center deadzone crossfade,
//     soft-saturated resonance feedback, and auto-gain compensation (no +22 dB explosions or center pops)
//   - ModeDub: 4-point Hermite cubic tape delay with 45 ms pitch-glide smoothing, 250 Hz HPF +
//     5.5 kHz LPF inside the feedback loop, and natural dub tail decay after finger release
//   - ModeCrush: Continuous fractional phase-accumulator SR decimator (zero integer step jumps) +
//     continuous bit-depth quantizer + resonant SVF low-pass shaper
//   - ModeGate: Sample-rate-invariant 3.5 ms anti-click beat-synced trance gate + 2x oversampled drive
//   - Global 18 Hz DC blocker, NaN/Inf sanitizer, and clean state reset on mode switches
class Chaosillator
{
public:
    enum Target : int
    {
        TargetMaster   = 0,
        TargetDrums    = 1,
        TargetBass     = 2,
        TargetSamplerA = 3,
        TargetSamplerB = 4,
        TargetKick     = 5, // 5..12 = OsbBus::KICK .. OsbBus::BASS2
        TargetCount    = 13,
        TargetChaos    = TargetSamplerA // legacy alias
    };

    enum Mode : int
    {
        ModeFilter = 0, // X: LP -> dry -> HP sweep, Y: SVF resonance
        ModeDub    = 1, // X: tape delay time (1/32..1/4), Y: feedback + tape sat
        ModeCrush  = 2, // X: continuous SR/bit crush, Y: resonant LP filter
        ModeGate   = 3, // X: rhythmic chopper (1/4..1/32), Y: 2x overdrive
        ModeCount  = 4
    };

    static const char* targetName(int t)
    {
        static const char* kNames[TargetCount] = {
            "MASTER", "DRUMS", "303 GRP", "SMPL A", "SMPL B",
            "KICK", "SNARE", "HATS", "TOM", "PERC1", "PERC2", "BASS", "ACID"
        };
        return kNames[std::clamp(t, 0, TargetCount - 1)];
    }

    static const char* modeName(int m)
    {
        static const char* kNames[ModeCount] = { "FILT", "DUB", "CRUSH", "GATE" };
        return kNames[std::clamp(m, 0, ModeCount - 1)];
    }

    static const char* axisXName(int m)
    {
        static const char* kX[ModeCount] = { "CUTOFF", "TIME", "CRUSH", "RATE" };
        return kX[std::clamp(m, 0, ModeCount - 1)];
    }

    static const char* axisYName(int m)
    {
        static const char* kY[ModeCount] = { "RESO", "FDBK", "LPF", "DRIVE" };
        return kY[std::clamp(m, 0, ModeCount - 1)];
    }

    // UI -> Audio atomics
    std::atomic<bool>  engaged { false }; // true while mouse down on XY pad (or latched)
    std::atomic<bool>  hold    { false }; // keeps effect engaged after mouse release
    std::atomic<float> padX    { 0.5f };  // 0..1
    std::atomic<float> padY    { 0.5f };  // 0..1
    std::atomic<float> wetScale { 1.0f }; // 0..1 overall FX wet blend (XY_MIX)
    std::atomic<int>   mode    { ModeFilter };
    std::atomic<int>   target  { TargetMaster };

    bool isLiveActive() const
    {
        return engaged.load(std::memory_order_relaxed) || hold.load(std::memory_order_relaxed);
    }

    static bool matchesVoiceForTarget(int t, int voiceIdx) noexcept
    {
        if (t == TargetDrums) return voiceIdx >= 0 && voiceIdx <= 5;
        if (t == TargetBass)  return voiceIdx >= 6 && voiceIdx <= 7;
        if (t >= TargetKick)  return voiceIdx == (t - TargetKick);
        return false;
    }

    static bool matchesSamplerAForTarget(int t) noexcept { return t == TargetSamplerA; }
    static bool matchesSamplerBForTarget(int t) noexcept { return t == TargetSamplerB; }

    bool matchesVoice(int voiceIdx) const
    {
        return matchesVoiceForTarget(target.load(std::memory_order_relaxed), voiceIdx);
    }

    bool matchesSamplerA() const
    {
        return matchesSamplerAForTarget(target.load(std::memory_order_relaxed));
    }

    bool matchesSamplerB() const
    {
        return matchesSamplerBForTarget(target.load(std::memory_order_relaxed));
    }

    bool matchesChaos() const
    {
        return matchesSamplerA() || matchesSamplerB();
    }

    void prepare(double sr)
    {
        sampleRate     = std::max(8000.0, sr);
        // CRUSH hold rate is defined in Hz at the 44.1 kHz voicing rate (1.0 at 44.1 kHz exactly)
        crushRateRatio = std::abs(sampleRate - 44100.0) < 1.0e-6 ? 1.0f : static_cast<float>(44100.0 / sampleRate);
        rampStep       = static_cast<float>(1.0 / (0.010 * sampleRate)); // 10 ms anti-click wet ramp
        modeFadeStep   = static_cast<float>(1.0 / (0.005 * sampleRate)); // 5 ms click-free mode crossfade
        smAlpha        = 1.0f - static_cast<float>(std::exp(-1.0 / (0.014 * sampleRate))); // 14 ms XY smoothing
        delSmoothAlpha = 1.0f - static_cast<float>(std::exp(-1.0 / (0.045 * sampleRate))); // 45 ms tape glide
        gateAlpha      = 1.0f - static_cast<float>(std::exp(-1.0 / (0.0035 * sampleRate))); // 3.5 ms gate edge
        dubHpAlpha     = static_cast<float>(std::exp(-Dsp::TWO_PI * 250.0 / sampleRate));
        dubLpAlpha     = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 5500.0 / sampleRate));
        dcAlpha        = static_cast<float>(std::exp(-Dsp::TWO_PI * 18.0 / sampleRate));

        delaySize = std::max(16, static_cast<int>(std::ceil(sampleRate * 1.2)) + 8);
        delayL.assign(static_cast<size_t>(delaySize), 0.0f);
        delayR.assign(static_cast<size_t>(delaySize), 0.0f);
        delayWrite = 0;
        reset();
    }

    void reset()
    {
        wetMix = 0.0f;
        sendEnv = 0.0f;
        dubTailPeak = 0.0f;
        dubTailHoldSamples = 0;
        dubContentHold = 0;
        smX = 0.5f;
        smY = 0.5f;
        smWetScale = std::clamp(wetScale.load(std::memory_order_relaxed), 0.0f, 1.0f);
        smDelaySmp = -1.0f;
        activeMode = -1;
        modeFade = 1.0f;
        freeGatePpq = 0.0;
        lastStartPpq = -1.0;
        resetFilterAndFxStates();
    }

    void processBlock(float* L, float* R, int numSamples, float bpm, double startPpq,
                      bool isTransportPlaying = true)
    {
        const bool want = isLiveActive();
        const int  reqMode = std::clamp(mode.load(std::memory_order_relaxed), 0, ModeCount - 1);
        const int  curMode = (activeMode < 0) ? reqMode : activeMode;
        const bool dubTailAlive = (curMode == ModeDub && (dubTailPeak > 0.0005f || dubTailHoldSamples > 0 || dubContentHold > 0));

        if (!want && wetMix <= 0.0f && !dubTailAlive)
            return;

        const float tx = std::clamp(padX.load(std::memory_order_relaxed), 0.0f, 1.0f);
        const float ty = std::clamp(padY.load(std::memory_order_relaxed), 0.0f, 1.0f);
        const float targetMixAmt = std::clamp(wetScale.load(std::memory_order_relaxed), 0.0f, 1.0f);

        // Rising edge from idle (wetMix == 0): snap XY to finger position & clear stale SVF/ADAA states
        if (want && wetMix <= 0.0f && !dubTailAlive)
        {
            smX = tx;
            smY = ty;
            activeMode = reqMode;
            modeFade = 1.0f;
            freeGatePpq = startPpq;
            resetFilterAndFxStates();
        }
        else if (activeMode < 0)
        {
            activeMode = reqMode;
            modeFade = 1.0f;
            freeGatePpq = startPpq;
            resetFilterAndFxStates();
        }
        const bool transportFrozen = !isTransportPlaying || (std::abs(startPpq - lastStartPpq) < 1.0e-12);
        lastStartPpq = startPpq;
        const float srF = static_cast<float>(sampleRate);
        const float safeBpm = std::clamp(bpm, 40.0f, 240.0f);
        const double beatSec = 60.0 / static_cast<double>(safeBpm);
        const double ppqPerSample = static_cast<double>(safeBpm) / (60.0 * sampleRate);

        // Memoized filter coeffs updated every 4 samples for clean sweep + low CPU
        float lpA1 = 0.5f, lpA2 = 0.2f, lpA3 = 0.1f, lpK = 1.0f;
        float hpA1 = 0.5f, hpA2 = 0.2f, hpA3 = 0.1f, hpK = 1.0f;
        float crA1 = 0.5f, crA2 = 0.2f, crA3 = 0.1f;
        float blockDubPeak = 0.0f;

        auto updateFilterCoeffs = [&](float x, float y) {
            const float k = std::max(0.22f, 1.38f - y * 1.12f); // musical Q up to ~4.5 (never self-destructs)
            // LP cutoff: x=0 -> 60 Hz, x=0.5 -> 18 kHz
            const float lpNorm = std::clamp(x * 2.0f, 0.0f, 1.0f);
            const float lpFc = std::clamp(60.0f * std::pow(300.0f, lpNorm), 35.0f, srF * 0.43f);
            const float gLp = std::tan(Dsp::PI_F * lpFc / srF);
            lpK  = k;
            lpA1 = 1.0f / (1.0f + gLp * (gLp + k));
            lpA2 = gLp * lpA1;
            lpA3 = gLp * lpA2;

            // HP cutoff: x=0.5 -> 35 Hz, x=1.0 -> 10.5 kHz
            const float hpNorm = std::clamp((x - 0.5f) * 2.0f, 0.0f, 1.0f);
            const float hpFc = std::clamp(35.0f * std::pow(300.0f, hpNorm), 25.0f, srF * 0.43f);
            const float gHp = std::tan(Dsp::PI_F * hpFc / srF);
            hpK  = k;
            hpA1 = 1.0f / (1.0f + gHp * (gHp + k));
            hpA2 = gHp * hpA1;
            hpA3 = gHp * hpA2;
        };

        auto updateCrushCoeffs = [&](float y) {
            const float fc = std::clamp(180.0f * std::pow(90.0f, y), 60.0f, srF * 0.43f);
            const float g  = std::tan(Dsp::PI_F * fc / srF);
            constexpr float k = 0.68f;
            crA1 = 1.0f / (1.0f + g * (g + k));
            crA2 = g * crA1;
            crA3 = g * crA2;
        };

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

        float dubMulCached   = 0.125f * std::pow(4.0f, smX);
        float crushSrCached  = std::min(1.0f, std::pow(0.035f, smX) * crushRateRatio);
        float crushStepsCached = std::pow(2.0f, (16.0f - smX * 12.2f) - 1.0f);

        if (activeMode == ModeFilter)      updateFilterCoeffs(smX, smY);
        else if (activeMode == ModeCrush)  updateCrushCoeffs(smY);

        for (int i = 0; i < numSamples; ++i)
        {
            const float dryL = std::isfinite(L[i]) ? L[i] : 0.0f;
            const float dryR = std::isfinite(R[i]) ? R[i] : 0.0f;

            // Click-free 5 ms mode switch crossfade when switching modes while active
            if (reqMode != activeMode)
            {
                modeFade = std::max(0.0f, modeFade - modeFadeStep);
                if (modeFade <= 0.0f)
                {
                    resetFilterAndFxStates();
                    activeMode = reqMode;
                    if (activeMode == ModeFilter)     updateFilterCoeffs(smX, smY);
                    else if (activeMode == ModeCrush) updateCrushCoeffs(smY);
                }
            }
            else if (modeFade < 1.0f)
            {
                modeFade = std::min(1.0f, modeFade + modeFadeStep);
            }
            const int m = activeMode;

            const bool keepWet = want || (m == ModeDub && (dubTailPeak > 0.0005f || dubTailHoldSamples > 0 || dubContentHold > 0));
            wetMix  = keepWet ? std::min(1.0f, wetMix + rampStep) : std::max(0.0f, wetMix - rampStep);
            sendEnv = want    ? std::min(1.0f, sendEnv + rampStep) : std::max(0.0f, sendEnv - rampStep);

            smX += smAlpha * (tx - smX);
            smY += smAlpha * (ty - smY);

            if ((i & 3) == 0)
            {
                if (m == ModeFilter)     updateFilterCoeffs(smX, smY);
                else if (m == ModeDub)   dubMulCached = 0.125f * std::pow(4.0f, smX);
                else if (m == ModeCrush)
                {
                    updateCrushCoeffs(smY);
                    crushSrCached    = std::min(1.0f, std::pow(0.035f, smX) * crushRateRatio);
                    crushStepsCached = std::pow(2.0f, (16.0f - smX * 12.2f) - 1.0f);
                }
            }

            float fxL = dryL;
            float fxR = dryR;

            if (m == ModeFilter)
            {
                // Dual parallel SVF (LP + HP) with smooth deadzone crossfade around X=0.5 (zero center click!)
                auto tickSvf = [](float x, Svf& s, float a1, float a2, float a3, float k, bool isHp, float satAmt) -> float {
                    const float v3 = x - s.ic2;
                    const float v1 = a1 * s.ic1 + a2 * v3;
                    const float v2 = s.ic2 + a2 * s.ic1 + a3 * v3;
                    // Gentle resonance saturation prevents harsh digital peaks at high Y
                    const float nextIc1 = 2.0f * v1 - s.ic1;
                    s.ic1 = (satAmt > 0.01f) ? (fastTanh(nextIc1 * (1.0f + satAmt)) / (1.0f + satAmt)) : nextIc1;
                    s.ic2 = 2.0f * v2 - s.ic2;
                    return isHp ? (x - k * v1 - v2) : v2;
                };

                const float satAmt = smY * 0.45f;
                const float lpL = tickSvf(dryL, svfLpL, lpA1, lpA2, lpA3, lpK, false, satAmt);
                const float lpR = tickSvf(dryR, svfLpR, lpA1, lpA2, lpA3, lpK, false, satAmt);
                const float hpL = tickSvf(dryL, svfHpL, hpA1, hpA2, hpA3, hpK, true,  satAmt);
                const float hpR = tickSvf(dryR, svfHpR, hpA1, hpA2, hpA3, hpK, true,  satAmt);

                // Smooth blend: 0..0.44 = LP, 0.44..0.56 = smooth LP->DRY->HP crossfade, 0.56..1.0 = HP
                const float lpMix = std::clamp((0.50f - smX) / 0.08f, 0.0f, 1.0f);
                const float hpMix = std::clamp((smX - 0.50f) / 0.08f, 0.0f, 1.0f);
                const float dryMix = std::max(0.0f, 1.0f - lpMix - hpMix);
                const float resComp = 1.0f / (1.0f + smY * 0.32f * (lpMix + hpMix));
                fxL = (dryL * dryMix + lpL * lpMix + hpL * hpMix) * resComp;
                fxR = (dryR * dryMix + lpR * lpMix + hpR * hpMix) * resComp;
            }
            else if (m == ModeDub)
            {
                // 4-pt Hermite Tape Dub Delay: 1/32 .. 1/2 beat, 45 ms tape glide, 250 Hz HPF + 5.5 kHz LPF in loop
                const float targetDel = std::clamp(static_cast<float>(beatSec * dubMulCached * sampleRate),
                                                   4.0f, static_cast<float>(delaySize - 4));
                if (smDelaySmp < 0.0f)
                    smDelaySmp = targetDel; // snap on first entry (no pitch dive)
                else
                    smDelaySmp += delSmoothAlpha * (targetDel - smDelaySmp);

                const float dL = readHermite(delayL, delayWrite, delaySize, smDelaySmp);
                const float dR = readHermite(delayR, delayWrite, delaySize, smDelaySmp);

                const float fb = 0.18f + smY * 0.68f; // max 0.86 — musical dub regeneration without runaway
                const float fbInL = dryL * sendEnv + dL * fb;
                const float fbInR = dryR * sendEnv + dR * fb;

                // 250 Hz HPF + 5.5 kHz LPF tape tone inside feedback loop
                dubHpL = dubHpAlpha * (dubHpL + fbInL - dubHpPrevL); dubHpPrevL = fbInL;
                dubHpR = dubHpAlpha * (dubHpR + fbInR - dubHpPrevR); dubHpPrevR = fbInR;
                dubLpL += dubLpAlpha * (dubHpL - dubLpL);
                dubLpR += dubLpAlpha * (dubHpR - dubLpR);

                const float wrL = fastTanh(dubLpL * 1.15f) * 0.92f;
                const float wrR = fastTanh(dubLpR * 1.15f) * 0.92f;
                delayL[static_cast<size_t>(delayWrite)] = wrL;
                delayR[static_cast<size_t>(delayWrite)] = wrR;
                if (++delayWrite >= delaySize) delayWrite = 0;
                if (std::max(std::abs(wrL), std::abs(wrR)) > 1.0e-4f)
                    dubContentHold = static_cast<int>(smDelaySmp) + 8;
                else if (dubContentHold > 0)
                    --dubContentHold;

                blockDubPeak = std::max(blockDubPeak, std::max(std::abs(dL), std::abs(dR)));
                // DC-block wet return only so dry sub-bass stays 100% phase-untouched
                const float wRawL = dL * 0.68f;
                const float wRawR = dR * 0.68f;
                dcOutL = (wRawL - dcPrevL) + dcAlpha * dcOutL; dcPrevL = wRawL;
                dcOutR = (wRawR - dcPrevR) + dcAlpha * dcOutR; dcPrevR = wRawR;
                fxL = dryL + dcOutL;
                fxR = dryR + dcOutR;
            }
            else if (m == ModeCrush)
            {
                // Continuous fractional SR decimator (zero integer step jumps!) + continuous bit-depth reduction
                // Hold rate 44.1 kHz -> 1.54 kHz (0.035 x 44.1 kHz) at every host rate
                crushPhase += crushSrCached;
                if (crushPhase >= 1.0f)
                {
                    crushPhase -= std::floor(crushPhase);
                    const float steps = crushStepsCached;
                    crushHoldL = std::round(dryL * steps) / steps;
                    crushHoldR = std::round(dryR * steps) / steps;
                }

                auto lpSvf = [&](float x, Svf& s) -> float {
                    const float v3 = x - s.ic2;
                    const float v1 = crA1 * s.ic1 + crA2 * v3;
                    const float v2 = s.ic2 + crA2 * s.ic1 + crA3 * v3;
                    s.ic1 = 2.0f * v1 - s.ic1;
                    s.ic2 = 2.0f * v2 - s.ic2;
                    return v2;
                };
                fxL = lpSvf(crushHoldL, svfLpL);
                fxR = lpSvf(crushHoldR, svfLpR);
            }
            else // ModeGate
            {
                // Beat-synced 3.5 ms anti-click trance gate (free-runs when transport is stopped!)
                // + HalfBand2x + 1st-order ADAA warm drive (eliminates 6.5x boxcar aliasing & HF droop)
                if (transportFrozen)
                    freeGatePpq += ppqPerSample;
                const double curPpq = transportFrozen ? freeGatePpq : (startPpq + static_cast<double>(i) * ppqPerSample);
                const double mult = (smX < 0.25f) ? 1.0 : (smX < 0.50f ? 2.0 : (smX < 0.75f ? 4.0 : 8.0));
                double phD = std::fmod(curPpq * mult, 1.0);
                if (phD < 0.0) phD += 1.0;
                const float ph = static_cast<float>(phD);
                const float targetG = (ph < 0.52f) ? 1.0f : 0.03f;
                gateEnv += gateAlpha * (targetG - gateEnv);

                const double drv = static_cast<double>(1.0f + smY * 5.5f);
                const float comp = 1.0f / (1.0f + smY * 0.48f);
                float u0L = 0.0f, u1L = 0.0f, u0R = 0.0f, u1R = 0.0f;
                gateUpL.upsample(dryL, u0L, u1L);
                gateUpR.upsample(dryR, u0R, u1R);
                const float y0L = fastTanhAdaa(static_cast<double>(u0L) * drv, gateAdaaU1L, gateAdaaF1L);
                const float y1L = fastTanhAdaa(static_cast<double>(u1L) * drv, gateAdaaU1L, gateAdaaF1L);
                const float y0R = fastTanhAdaa(static_cast<double>(u0R) * drv, gateAdaaU1R, gateAdaaF1R);
                const float y1R = fastTanhAdaa(static_cast<double>(u1R) * drv, gateAdaaU1R, gateAdaaF1R);
                const float satL = gateDnL.downsample(y0L, y1L) * comp;
                const float satR = gateDnR.downsample(y0R, y1R) * comp;
                fxL = satL * gateEnv;
                fxR = satR * gateEnv;
            }

            // 18 Hz DC blocker (skipped for ModeDub, which already DC-blocked its wet return only)
            // + smooth soft safety ceiling (no hard ±2.5 digital clip)
            if (m != ModeDub)
            {
                dcOutL = (fxL - dcPrevL) + dcAlpha * dcOutL; dcPrevL = fxL;
                dcOutR = (fxR - dcPrevR) + dcAlpha * dcOutR; dcPrevR = fxR;
                fxL = dcOutL;
                fxR = dcOutR;
            }
            fxL = std::isfinite(fxL) ? (2.5f * fastTanh(fxL * 0.4f)) : 0.0f;
            fxR = std::isfinite(fxR) ? (2.5f * fastTanh(fxR * 0.4f)) : 0.0f;

            smWetScale += smAlpha * (targetMixAmt - smWetScale);
            const float effWet = wetMix * modeFade * targetFade * smWetScale;
            L[i] = dryL + effWet * (fxL - dryL);
            R[i] = dryR + effWet * (fxR - dryR);
            if (targetFade < 1.0f)
                targetFade = std::min(1.0f, targetFade + modeFadeStep);
        }

        if (activeMode == ModeDub)
        {
            dubTailPeak = blockDubPeak;
            if (want)
                dubTailHoldSamples = static_cast<int>(smDelaySmp) + static_cast<int>(sampleRate * 0.15);
            else if (dubTailHoldSamples > 0)
                dubTailHoldSamples = std::max(0, dubTailHoldSamples - numSamples);
        }
        else
        {
            dubTailPeak = 0.0f;
            dubTailHoldSamples = 0;
            dubContentHold = 0;
        }
    }

    // Click-free 5 ms target-switch dip when routing changes live
    void notifyTargetChanged() noexcept
    {
        resetFilterAndFxStates();
        targetFade = 0.0f;
    }

private:
    struct Svf { float ic1 = 0.0f, ic2 = 0.0f; };

    void resetFilterAndFxStates()
    {
        svfLpL = {}; svfLpR = {};
        svfHpL = {}; svfHpR = {};
        crushHoldL = crushHoldR = 0.0f;
        crushPhase = 0.0f;
        gateEnv = 1.0f;
        gateUpL.reset(); gateUpR.reset();
        gateDnL.reset(); gateDnR.reset();
        gateAdaaU1L = gateAdaaU1R = 0.0;
        gateAdaaF1L = gateAdaaF1R = fastTanhIntegral(0.0);
        dubHpL = dubHpPrevL = dubHpR = dubHpPrevR = 0.0f;
        dubLpL = dubLpR = 0.0f;
        dcPrevL = dcOutL = dcPrevR = dcOutR = 0.0f;
        dubTailPeak = 0.0f;
        dubTailHoldSamples = 0;
        dubContentHold = 0;
        smDelaySmp = -1.0f;
        std::fill(delayL.begin(), delayL.end(), 0.0f);
        std::fill(delayR.begin(), delayR.end(), 0.0f);
        delayWrite = 0;
    }

    double sampleRate     = 44100.0;
    float  rampStep       = 1.0f / 441.0f;
    float  modeFadeStep   = 1.0f / 220.0f;
    float  smAlpha        = 0.002f;
    float  delSmoothAlpha = 0.0005f;
    float  gateAlpha      = 0.006f;
    float  dubHpAlpha     = 0.96f;
    float  dubLpAlpha     = 0.50f;
    float  dcAlpha        = 0.997f;

    float  wetMix = 0.0f;
    float  modeFade = 1.0f;
    float  targetFade = 1.0f;
    float  sendEnv = 0.0f;
    float  dubTailPeak = 0.0f;
    int    dubTailHoldSamples = 0;
    int    dubContentHold = 0;
    float  smX = 0.5f, smY = 0.5f, smWetScale = 1.0f;
    float  smDelaySmp = 5512.0f;
    int    activeMode = -1;
    double freeGatePpq = 0.0;
    double lastStartPpq = -1.0;

    Svf svfLpL {}, svfLpR {};
    Svf svfHpL {}, svfHpR {};
    float crushHoldL = 0.0f, crushHoldR = 0.0f;
    float crushPhase = 0.0f;
    float crushRateRatio = 1.0f;
    float gateEnv = 1.0f;
    HalfBand2x gateUpL {}, gateUpR {}, gateDnL {}, gateDnR {};
    double gateAdaaU1L = 0.0, gateAdaaF1L = fastTanhIntegral(0.0);
    double gateAdaaU1R = 0.0, gateAdaaF1R = fastTanhIntegral(0.0);
    float dubHpL = 0.0f, dubHpPrevL = 0.0f, dubHpR = 0.0f, dubHpPrevR = 0.0f;
    float dubLpL = 0.0f, dubLpR = 0.0f;
    float dcPrevL = 0.0f, dcOutL = 0.0f, dcPrevR = 0.0f, dcOutR = 0.0f;

    std::vector<float> delayL, delayR;
    int delaySize = 16, delayWrite = 0;
};
