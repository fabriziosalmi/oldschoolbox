#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include "../voices/DspConstants.h"

// Master true-peak lookahead soft limiter.
//
// Features:
//   1. 1.5 ms lookahead delay line (fixed-size RT-safe ring buffer, reported via getLatencySamples())
//   2. 4-point Catmull-Rom 4× inter-sample True-Peak estimator
//   3. Peak-hold across the lookahead window + smooth 1.5 ms attack ramp so fast 170 BPM
//      kick transients are attenuated cleanly BEFORE hitting the output stage (no transient crunch)
//   4. 80 ms release + -3 dB soft knee + -0.3 dBTP softCeil safety net
class MasterLimiter
{
public:
    void prepare(double sr)
    {
        sampleRate       = std::max(8000.0, sr);
        lookaheadSamples = std::clamp(static_cast<int>(std::round(0.0015 * sampleRate)), 1, kMaxLookahead - 1);
        // Attack time constant = lookahead / 4.5 -> reaches ~98.9% of target GR right as transient exits delay
        const double attackSec = static_cast<double>(lookaheadSamples) / (4.5 * sampleRate);
        attackCoef    = static_cast<float>(std::exp(-1.0 / std::max(1.0, attackSec * sampleRate)));
        fastRelCoef   = static_cast<float>(std::exp(-1.0 / (0.035 * sampleRate))); // 35 ms transient recovery
        slowAtkCoef   = static_cast<float>(std::exp(-1.0 / (0.025 * sampleRate))); // 25 ms sustained-program detector
        slowRelCoef   = static_cast<float>(std::exp(-1.0 / (0.140 * sampleRate))); // 140 ms smooth sustained release
        reset();
    }

    void reset()
    {
        envelope  = 0.0f;
        fastEnv   = 0.0f;
        slowEnv   = 0.0f;
        lastGrDb  = 0.0f;
        holdPeak  = 0.0f;
        holdTimer = 0;
        writePos  = 0;
        delayL.fill(0.0f);
        delayR.fill(0.0f);
        histL = {};
        histR = {};
    }

    int getLatencySamples() const noexcept { return lookaheadSamples; }

    void setThreshold(float t)
    {
        threshold = std::clamp(t, 0.5f, 1.0f);
        thresholdDb = 20.0f * std::log10(threshold);
    }
    void setCeiling(float c) { ceiling = std::clamp(c, 0.80f, 0.966f); } // max -0.3 dBTP
    void setHeadroomDb(float dB)
    {
        headroomGain = std::pow(10.0f, dB / 20.0f);
    }

    void process(float& L, float& R)
    {
        if (!std::isfinite(L)) L = 0.0f;
        if (!std::isfinite(R)) R = 0.0f;

        // Pre-gain (headroom)
        const float inL = L * headroomGain;
        const float inR = R * headroomGain;

        // Write incoming sample into lookahead delay line, read delayed sample
        delayL[static_cast<size_t>(writePos)] = inL;
        delayR[static_cast<size_t>(writePos)] = inR;
        const int readPos = (writePos - lookaheadSamples) & kMask;
        float outL = delayL[static_cast<size_t>(readPos)];
        float outR = delayR[static_cast<size_t>(readPos)];
        writePos = (writePos + 1) & kMask;

        // 4× Catmull-Rom cubic True-Peak estimator on incoming (lookahead) audio
        histL[0] = histL[1]; histL[1] = histL[2]; histL[2] = histL[3]; histL[3] = inL;
        histR[0] = histR[1]; histR[1] = histR[2]; histR[2] = histR[3]; histR[3] = inR;
        const float peakL = cubicTruePeak(histL[0], histL[1], histL[2], histL[3]);
        const float peakR = cubicTruePeak(histR[0], histR[1], histR[2], histR[3]);
        const float peak  = std::max(peakL, peakR);

        // Hold peak across the lookahead window so gain stays down until transient exits
        if (peak >= holdPeak)
        {
            holdPeak  = peak;
            holdTimer = lookaheadSamples;
        }
        else if (holdTimer > 0)
        {
            --holdTimer;
        }
        else
        {
            holdPeak = peak + (holdPeak - peak) * fastRelCoef;
        }

        // Dual-stage program-dependent release:
        // fastEnv recovers in 35 ms on short transients (zero 170 BPM pumping),
        // slowEnv tracks sustained bass energy and releases smoothly in 140 ms (zero IMD).
        const float fastCoef = (holdPeak > fastEnv) ? attackCoef : fastRelCoef;
        fastEnv = holdPeak + (fastEnv - holdPeak) * fastCoef;
        const float slowCoef = (holdPeak > slowEnv) ? slowAtkCoef : slowRelCoef;
        slowEnv = holdPeak + (slowEnv - holdPeak) * slowCoef;
        envelope = std::max(fastEnv, slowEnv);

        // C1-continuous quadratic soft-knee (3.0 dB width centered on thresholdDb, ∞:1 above knee)
        constexpr float kKneeDb     = 3.0f;
        constexpr float kHalfKneeDb = 1.5f;
        float gain = 1.0f;
        float grDb = 0.0f;
        if (envelope > 1.0e-6f)
        {
            const float envDb  = 20.0f * std::log10(envelope);
            const float overDb = envDb - thresholdDb;
            if (overDb > kHalfKneeDb)
            {
                grDb = overDb;
            }
            else if (overDb > -kHalfKneeDb)
            {
                const float x = overDb + kHalfKneeDb;
                grDb = (x * x) / (2.0f * kKneeDb);
            }
            if (grDb > 0.0f)
                gain = std::pow(10.0f, -grDb / 20.0f);
        }
        lastGrDb = grDb;

        outL *= gain;
        outR *= gain;

        L = softCeil(outL);
        R = softCeil(outR);
    }

    float getGainReductionDb() const
    {
        return lastGrDb;
    }

private:
    static constexpr int kMaxLookahead = 512; // power of 2 (covers 1.5 ms up to 192+ kHz)
    static constexpr int kMask         = kMaxLookahead - 1;

    static float cubicTruePeak(float x0, float x1, float x2, float x3) noexcept
    {
        float pk = std::max(std::abs(x1), std::abs(x2));
        const float c0 = x1;
        const float c1 = 0.5f * (x2 - x0);
        const float c2 = x0 - 2.5f * x1 + 2.0f * x2 - 0.5f * x3;
        const float c3 = 0.5f * (x3 - x0) + 1.5f * (x1 - x2);
        const float v25 = ((c3 * 0.25f + c2) * 0.25f + c1) * 0.25f + c0;
        const float v50 = ((c3 * 0.50f + c2) * 0.50f + c1) * 0.50f + c0;
        const float v75 = ((c3 * 0.75f + c2) * 0.75f + c1) * 0.75f + c0;
        pk = std::max(pk, std::abs(v25));
        pk = std::max(pk, std::abs(v50));
        pk = std::max(pk, std::abs(v75));
        return pk;
    }

    float softCeil(float x) const noexcept
    {
        const float ax = std::abs(x);
        if (ax <= ceiling * 0.95f)
            return x;

        const float knee = ceiling * 0.95f;
        const float over = ax - knee;
        const float span = std::max(1.0e-4f, ceiling - knee);
        const float shaped = knee + span * fastTanh(over / span);
        return std::copysign(std::min(shaped, ceiling), x);
    }

    double sampleRate       = 44100.0;
    int    lookaheadSamples = 66;
    float  attackCoef       = 0.93f;
    float  fastRelCoef      = 0.999f;
    float  slowAtkCoef      = 0.999f;
    float  slowRelCoef      = 0.9998f;
    float  envelope         = 0.0f;
    float  fastEnv          = 0.0f;
    float  slowEnv          = 0.0f;
    float  lastGrDb         = 0.0f;
    float  holdPeak         = 0.0f;
    int    holdTimer        = 0;
    float  threshold        = 0.92f;
    float  thresholdDb      = -0.72424f; // 20 * log10(0.92)
    float  ceiling          = 0.966f; // -0.3 dBTP
    float  headroomGain     = 1.0f;
    int    writePos         = 0;
    std::array<float, kMaxLookahead> delayL {};
    std::array<float, kMaxLookahead> delayR {};
    std::array<float, 4> histL {};
    std::array<float, 4> histR {};
};
