#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include "../voices/DspConstants.h"
#include "TruePeak.h"

// Master true-peak lookahead soft limiter.
//
// Features:
//   1. 1.5 ms lookahead delay line plus the true-peak detector delay (fixed-size RT-safe ring
//      buffer, reported via getLatencySamples())
//   2. True-peak detector: 4x polyphase windowed-sinc interpolation with parabolic refinement
//      (TruePeak.h), measured within 0.02 dB of a 16x reference on sines from 0.5 to 20 kHz.
//      It replaced a Catmull-Rom 4x estimate that under-read high-frequency peaks by up to
//      1.3 dB, so the output reached +0.39 dBTP on EBU Tech 3341 case 22 and +3.35 dBTP on
//      white noise (48 kHz, input at +6 dBTP).
//   3. Peak-hold across the lookahead window + smooth 1.5 ms attack ramp so fast 170 BPM
//      kick transients are attenuated cleanly BEFORE hitting the output stage (no transient crunch)
//   4. Dual release (35 ms transient, 140 ms sustained) + 3 dB soft knee + -0.3 dBTP softCeil
//      safety net on the samples
class MasterLimiter
{
public:
    void prepare(double sr)
    {
        sampleRate       = std::max(8000.0, sr);
        // The detector reads each sample TruePeakDetector::kDelay samples after it enters, so the
        // delay line is that much longer: the gain still gets the full 1.5 ms to come down.
        const int effectiveLookahead = std::clamp(static_cast<int>(std::round(0.0015 * sampleRate)), 1,
                                                  kMaxLookahead - 1 - TruePeakDetector::kDelay);
        lookaheadSamples = effectiveLookahead + TruePeakDetector::kDelay;
        // Attack time constant = lookahead / 4.5 -> reaches ~98.9% of target GR right as transient exits delay
        const double attackSec = static_cast<double>(effectiveLookahead) / (4.5 * sampleRate);
        attackCoef    = static_cast<float>(std::exp(-1.0 / std::max(1.0, attackSec * sampleRate)));
        fastRelCoef   = static_cast<float>(std::exp(-1.0 / (0.035 * sampleRate))); // 35 ms transient recovery
        slowAtkCoef   = static_cast<float>(std::exp(-1.0 / (0.025 * sampleRate))); // 25 ms sustained-program detector
        slowRelCoef   = static_cast<float>(std::exp(-1.0 / (0.140 * sampleRate))); // 140 ms smooth sustained release
        bypassStep    = static_cast<float>(1.0 / std::max(1.0, 0.005 * sampleRate)); // 5 ms click-free bypass ramp
        paramSmooth   = 1.0f - static_cast<float>(std::exp(-1.0 / (0.005 * sampleRate))); // 5 ms trim/ceiling/thresh smoother
        reset();
    }

    void reset()
    {
        envelope  = 0.0f;
        fastEnv   = 0.0f;
        slowEnv   = 0.0f;
        lastGain  = 1.0f;
        writePos  = 0;
        delayL.fill(0.0f);
        delayR.fill(0.0f);
        dequeHead = dequeTail = 0;
        sampleCounter = 0;
        smHeadroomGain = headroomGain;
        smThresholdDb  = thresholdDb;
        cachedThrDb    = smThresholdDb;
        cachedThrLin      = std::pow(10.0f, smThresholdDb * 0.05f);
        cachedKneeLowLin  = std::pow(10.0f, (smThresholdDb - 1.5f) * 0.05f);
        cachedKneeHighLin = std::pow(10.0f, (smThresholdDb + 1.5f) * 0.05f);
        smCeiling      = ceiling;
        activeMix      = bypassed ? 0.0f : 1.0f;
        tpL.reset();
        tpR.reset();
    }

    int getLatencySamples() const noexcept { return lookaheadSamples; }

    void setThreshold(float t)
    {
        threshold = std::clamp(t, 0.5f, 1.0f);
        thresholdDb = 20.0f * std::log10(threshold);
    }
    void setCeiling(float c) { ceiling = std::clamp(c, 0.70f, 0.966f); } // -3.1..-0.3 dBTP
    void setCeilingDb(float dB)
    {
        const float c = std::pow(10.0f, std::clamp(dB, -3.0f, -0.3f) / 20.0f);
        setCeiling(c);
        // Keep limiter knee/threshold tracking the user ceiling proportionally (default -0.3 dBTP -> 0.90)
        setThreshold(std::clamp(c * (0.90f / 0.966f), 0.50f, 0.966f));
    }
    void setBypass(bool b) noexcept { bypassed = b; }
    bool isBypassed() const noexcept { return bypassed; }
    void setHeadroomDb(float dB)
    {
        headroomGain = std::pow(10.0f, std::clamp(dB, -18.0f, 18.0f) / 20.0f);
    }

    void process(float& L, float& R)
    {
        if (!std::isfinite(L)) L = 0.0f;
        if (!std::isfinite(R)) R = 0.0f;

        // Smooth live trim / ceiling / threshold changes (zero clicks)
        smHeadroomGain += paramSmooth * (headroomGain - smHeadroomGain);
        smThresholdDb  += paramSmooth * (thresholdDb  - smThresholdDb);
        smCeiling      += paramSmooth * (ceiling      - smCeiling);

        // Store raw unscaled audio in the lookahead delay line so bypass is bit-exact and immune
        // to MASTER_LIM_TRIM automation spikes, while the detector inspects the trimmed input.
        delayL[static_cast<size_t>(writePos)] = L;
        delayR[static_cast<size_t>(writePos)] = R;
        const int readPos = (writePos - lookaheadSamples) & kMask;
        const float dryDelL = delayL[static_cast<size_t>(readPos)];
        const float dryDelR = delayR[static_cast<size_t>(readPos)];
        writePos = (writePos + 1) & kMask;

        const float inL = L * smHeadroomGain;
        const float inR = R * smHeadroomGain;

        // True peak of the incoming (lookahead) audio
        const float peak = std::max(tpL.process(inL), tpR.process(inR));

        // O(1)-amortized monotonic sliding-window max over the exact lookaheadSamples window
        // (eliminates secondary-peak under-hold of a single holdTimer).
        const uint64_t curIdx = ++sampleCounter;
        while (dequeHead != dequeTail)
        {
            const int prevTail = (dequeTail - 1) & kMask;
            if (dequeVal[static_cast<size_t>(prevTail)] <= peak)
                dequeTail = prevTail;
            else
                break;
        }
        dequeVal[static_cast<size_t>(dequeTail)] = peak;
        dequeIdx[static_cast<size_t>(dequeTail)] = curIdx;
        dequeTail = (dequeTail + 1) & kMask;
        while (dequeHead != dequeTail
               && (curIdx - dequeIdx[static_cast<size_t>(dequeHead)]) >= static_cast<uint64_t>(lookaheadSamples))
        {
            dequeHead = (dequeHead + 1) & kMask;
        }
        const float holdPeak = (dequeHead != dequeTail) ? dequeVal[static_cast<size_t>(dequeHead)] : peak;

        // Dual-stage program-dependent release:
        // fastEnv recovers in 35 ms on short transients (zero 170 BPM pumping),
        // slowEnv tracks sustained bass energy and releases smoothly in 140 ms (zero IMD).
        const float fastCoef = (holdPeak > fastEnv) ? attackCoef : fastRelCoef;
        fastEnv = holdPeak + (fastEnv - holdPeak) * fastCoef;
        const float slowCoef = (holdPeak > slowEnv) ? slowAtkCoef : slowRelCoef;
        slowEnv = holdPeak + (slowEnv - holdPeak) * slowCoef;
        envelope = std::max(fastEnv, slowEnv);

        // C1-continuous quadratic soft-knee (3.0 dB width centered on smThresholdDb, inf:1 above knee)
        constexpr float kKneeDb     = 3.0f;
        constexpr float kHalfKneeDb = 1.5f;
        if (std::abs(smThresholdDb - cachedThrDb) > 1.0e-5f)
        {
            cachedThrDb       = smThresholdDb;
            cachedThrLin      = std::pow(10.0f, smThresholdDb * 0.05f);
            cachedKneeLowLin  = std::pow(10.0f, (smThresholdDb - kHalfKneeDb) * 0.05f);
            cachedKneeHighLin = std::pow(10.0f, (smThresholdDb + kHalfKneeDb) * 0.05f);
        }
        float gain = 1.0f;
        if (envelope >= cachedKneeHighLin && envelope > 1.0e-6f)
        {
            // Above soft knee: exact inf:1 limiting requires zero log10/pow transcendentals
            gain = cachedThrLin / envelope;
        }
        else if (envelope > cachedKneeLowLin && envelope > 1.0e-6f)
        {
            const float envDb  = 20.0f * std::log10(envelope);
            const float overDb = envDb - smThresholdDb;
            if (overDb > -kHalfKneeDb)
            {
                const float x = overDb + kHalfKneeDb;
                const float grDb = (x * x) / (2.0f * kKneeDb);
                if (grDb > 0.0f)
                    gain = std::pow(10.0f, -grDb * 0.05f);
            }
        }
        lastGain = (bypassed && activeMix <= 0.001f) ? 1.0f : gain;

        // Click-free bypass crossfade while preserving constant lookaheadSamples latency
        const float activeTarget = bypassed ? 0.0f : 1.0f;
        activeMix = (activeTarget > activeMix) ? std::min(activeTarget, activeMix + bypassStep)
                                               : std::max(activeTarget, activeMix - bypassStep);

        const float outL = dryDelL * smHeadroomGain * gain;
        const float outR = dryDelR * smHeadroomGain * gain;

        const float limL = softCeil(outL);
        const float limR = softCeil(outR);
        L = dryDelL + activeMix * (limL - dryDelL);
        R = dryDelR + activeMix * (limR - dryDelR);
        if (bypassed && activeMix <= 0.001f)
            lastGain = 1.0f;
    }

    // Zero-transcendental fast check for > 4.0 dB gain reduction (10^(-4/20) = 0.63095734)
    bool isHeavyGainReduction() const noexcept
    {
        return lastGain < 0.63095734f;
    }

    float getGainReductionDb() const
    {
        return (lastGain < 0.9999f) ? (-20.0f * std::log10(std::max(lastGain, 1.0e-6f))) : 0.0f;
    }

private:
    static constexpr int kMaxLookahead = 512; // power of 2 (covers 1.5 ms up to 192+ kHz)
    static constexpr int kMask         = kMaxLookahead - 1;

    float softCeil(float x) const noexcept
    {
        const float ax = std::abs(x);
        if (ax <= smCeiling * 0.95f)
            return x;

        const float knee = smCeiling * 0.95f;
        const float over = ax - knee;
        const float span = std::max(1.0e-4f, smCeiling - knee);
        const float shaped = knee + span * fastTanh(over / span);
        return std::copysign(std::min(shaped, smCeiling), x);
    }

    double sampleRate       = 44100.0;
    int    lookaheadSamples = 66;
    float  attackCoef       = 0.93f;
    float  fastRelCoef      = 0.999f;
    float  slowAtkCoef      = 0.999f;
    float  slowRelCoef      = 0.9998f;
    float  paramSmooth      = 0.0045f;
    float  envelope         = 0.0f;
    float  fastEnv          = 0.0f;
    float  slowEnv          = 0.0f;
    float  lastGain          = 1.0f;
    float  threshold         = 0.92f;
    float  thresholdDb       = -0.72424f; // 20 * log10(0.92)
    float  smThresholdDb     = -0.72424f;
    float  cachedThrDb       = -0.72424f;
    float  cachedThrLin      = 0.92f;
    float  cachedKneeLowLin  = 0.77408f;
    float  cachedKneeHighLin = 1.09339f;
    float  ceiling          = 0.966f; // -0.3 dBTP
    float  smCeiling        = 0.966f;
    float  headroomGain     = 1.0f;
    float  smHeadroomGain   = 1.0f;
    bool   bypassed         = false;
    float  activeMix        = 1.0f;
    float  bypassStep       = 0.0045f;
    int    writePos         = 0;
    std::array<float, kMaxLookahead> delayL {};
    std::array<float, kMaxLookahead> delayR {};
    std::array<float, kMaxLookahead>    dequeVal {};
    std::array<uint64_t, kMaxLookahead> dequeIdx {};
    int      dequeHead     = 0;
    int      dequeTail     = 0;
    uint64_t sampleCounter = 0;
    TruePeakDetector tpL, tpR;
};
