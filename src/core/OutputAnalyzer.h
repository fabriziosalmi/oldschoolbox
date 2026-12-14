#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cstddef>
#include <cmath>
#include "../voices/DspConstants.h"
#include "TruePeak.h"

// Output meter (peak + RMS, atomic for UI) + 8-band spectrum analyzer.
// Loudness and true peak follow EBU Tech 3341: short-term loudness is the ITU-R BS.1770
// K-weighted power over a sliding rectangular 3 s window (300 sub-blocks of 10 ms, updated at
// 100 Hz, not gated, no further smoothing); true peak is 4x oversampled (TruePeak.h). PSR is the
// highest true peak of the last 3 s minus the short-term loudness.
// Spectrum uses Chamberlin state-variable bandpass filters per band — cheap,
// no FFT, no FIFO, no threading concerns. Each band drives a peak envelope
// follower written atomically for the UI.
class OutputAnalyzer
{
public:
    static constexpr int NUM_BANDS  = 8;
    static constexpr int NUM_VOICES = 8;
    static constexpr int SCOPE_SIZE = 128;
    // Log-spaced octave centres
    static constexpr float bandFreqs[NUM_BANDS] = { 60.f, 125.f, 250.f, 500.f, 1000.f, 2000.f, 4000.f, 8000.f };

    void prepare(double sr)
    {
        sr = std::max(8000.0, sr);
        sampleRate = sr;
        peakReleaseCoef = static_cast<float>(std::exp(-1.0 / (0.300 * sr)));   // 300ms peak fall
        rmsCoef         = 1.0f - static_cast<float>(std::exp(-1.0 / (0.030 * sr)));  // 30ms RMS smoothing
        voiceBlockDecay = static_cast<float>(std::exp(-256.0 / (0.180 * sr))); // ~180ms fall per 256-sample block
        corrCoef        = 1.0f - static_cast<float>(std::exp(-1.0 / (0.060 * sr)));  // 60ms phase correlation

        // Cytomic TPT SVF bandpasses (Q = 1.5, unconditionally stable down to 8 kHz SR)
        for (int b = 0; b < NUM_BANDS; ++b)
        {
            const auto idx = bandIndex(b);
            const double f = std::min(static_cast<double>(bandFreqs[idx]), sr * 0.45);
            const double g = std::tan(Dsp::PI * f / sr);
            const double k = 1.0 / 1.5; // Q = 1.5
            const double a1 = 1.0 / (1.0 + g * (g + k));
            svfA1[idx] = static_cast<float>(a1);
            svfA2[idx] = static_cast<float>(g * a1);
            svfA3[idx] = static_cast<float>(g * g * a1);
            svfIc1[idx] = 0.0f;
            svfIc2[idx] = 0.0f;
            bandEnv[idx].store(0.0f, std::memory_order_relaxed);
            bandReleaseCoef[idx] = static_cast<float>(std::exp(-1.0 / (0.150 * sr)));  // 150ms band fall
            bandEnvLocal[idx] = 0.0f;
        }

        peakL.store(0.0f, std::memory_order_relaxed);
        peakR.store(0.0f, std::memory_order_relaxed);
        rmsL.store(0.0f, std::memory_order_relaxed);
        rmsR.store(0.0f, std::memory_order_relaxed);
        for (int v = 0; v < NUM_VOICES; ++v)
        {
            voicePeakLocal[static_cast<std::size_t>(v)] = 0.0f;
            voicePeakOut[static_cast<std::size_t>(v)].store(0.0f, std::memory_order_relaxed);
        }
        chaosPeakLocal = 0.0f;
        chaosPeakOut.store(0.0f, std::memory_order_relaxed);
        chaosBPeakLocal = 0.0f;
        chaosBPeakOut.store(0.0f, std::memory_order_relaxed);
        compGrDbOut.store(0.0f, std::memory_order_relaxed);
        limGrDbOut.store(0.0f, std::memory_order_relaxed);
        clipActOut.store(0.0f, std::memory_order_relaxed);
        corrNum = corrDenL = corrDenR = 0.0f;
        phaseCorrOut.store(1.0f, std::memory_order_relaxed);
        lowLpAlpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 120.0 / std::max(8000.0, sr)));
        lowLpL = lowLpR = 0.0f;
        lowCorrNum = lowCorrDenL = lowCorrDenR = 0.0f;
        lowPhaseCorrOut.store(1.0f, std::memory_order_relaxed);

        // ITU-R BS.1770 K-weighting biquads (Stage 1: +4 dB high-shelf @ 1681.97 Hz; Stage 2: RLB HPF @ 38.135 Hz)
        {
            const double fs = std::max(8000.0, sr);
            // Stage 1: pre-filter high-shelf (+4 dB, f0=1681.97445 Hz, Q=0.707175237)
            const double G = std::pow(10.0, 4.0 / 20.0);
            const double K1 = std::tan(Dsp::PI * 1681.974450955533 / fs);
            const double Vh = G;
            const double Vb = std::pow(G, 0.4996667741545416);
            const double Q1 = 0.7071752369554196;
            const double a0_1 = 1.0 + K1 / Q1 + K1 * K1;
            k1B0 = static_cast<float>((Vh + Vb * K1 / Q1 + K1 * K1) / a0_1);
            k1B1 = static_cast<float>(2.0 * (K1 * K1 - Vh) / a0_1);
            k1B2 = static_cast<float>((Vh - Vb * K1 / Q1 + K1 * K1) / a0_1);
            k1A1 = static_cast<float>(2.0 * (K1 * K1 - 1.0) / a0_1);
            k1A2 = static_cast<float>((1.0 - K1 / Q1 + K1 * K1) / a0_1);

            // Stage 2: RLB high-pass (f0=38.13547 Hz, Q=0.500327037)
            const double K2 = std::tan(Dsp::PI * 38.13547087602444 / fs);
            const double Q2 = 0.5003270373238773;
            const double a0_2 = 1.0 + K2 / Q2 + K2 * K2;
            k2B0 = static_cast<float>(1.0 / a0_2);
            k2B1 = static_cast<float>(-2.0 / a0_2);
            k2B2 = static_cast<float>(1.0 / a0_2);
            k2A1 = static_cast<float>(2.0 * (K2 * K2 - 1.0) / a0_2);
            k2A2 = static_cast<float>((1.0 - K2 / Q2 + K2 * K2) / a0_2);

            k1L = {}; k1R = {}; k2L = {}; k2R = {};
            subLen = std::max(1, static_cast<int>(std::lround(0.010 * fs)));
            subCount = 0;
            subPow = 0.0;
            subTp = 0.0f;
            powRing.fill(0.0);
            tpRing.fill(0.0f);
            ringPos = 0;
            shortTermLocal = -60.0f;
            momentaryLocal = -60.0f;
            integratedLocal = -60.0f;
            intPowSum = 0.0;
            intBlockCount = 0;
            tp3sLocal = tpMaxLocal = 0.0f;
            tpL.reset();
            tpR.reset();
            shortTermLufsOut.store(-60.0f, std::memory_order_relaxed);
            momentaryLufsOut.store(-60.0f, std::memory_order_relaxed);
            integratedLufsOut.store(-60.0f, std::memory_order_relaxed);
            truePeakOut.store(0.0f, std::memory_order_relaxed);
            truePeakMaxOut.store(0.0f, std::memory_order_relaxed);
        }

        peakLLocal = peakRLocal = 0.0f;
        rmsLLocal  = rmsRLocal  = 0.0f;
        scopeLocal.fill(0.0f);
        for (auto& s : scopeOut) s.store(0.0f, std::memory_order_relaxed);
        scopeWrite = 0;
        scopeDiv   = 0;
        scopeHead.store(0, std::memory_order_relaxed);
        kickScopeDecim = std::max(1, static_cast<int>(std::lround(0.032 * std::max(8000.0, sr) / SCOPE_SIZE)));
        kickScopeCapturing = false;
        kickScopeIdx = 0;
        kickScopeDiv = 0;
        kickScopeLocal.fill(0.0f);
        for (auto& s : kickScopeOut) s.store(0.0f, std::memory_order_relaxed);
        kickScopeReady.store(false, std::memory_order_relaxed);
    }

    // Audio thread: decay all per-voice & chaos peaks once per block before feeding active voices
    void beginBlock(int numSamples)
    {
        const float decay = static_cast<float>(std::exp(-static_cast<double>(numSamples) / (0.180 * std::max(8000.0, sampleRate))));
        for (int v = 0; v < NUM_VOICES; ++v)
            voicePeakLocal[static_cast<std::size_t>(v)] *= decay;
        chaosPeakLocal *= decay;
        chaosBPeakLocal *= decay;
    }

    // Audio thread: feed post-fader stereo audio for voice 0..7
    void feedVoiceBlock(int voice, const float* L, const float* R, int n)
    {
        if (voice < 0 || voice >= NUM_VOICES || !L || !R) return;
        float pk = 0.0f;
        for (int i = 0; i < n; ++i)
        {
            const float a = std::max(std::abs(L[i]), std::abs(R[i]));
            if (a > pk) pk = a;
        }
        auto& dst = voicePeakLocal[static_cast<std::size_t>(voice)];
        if (pk > dst) dst = pk;
    }

    // Audio thread: feed Chaos Sampler output sample
    void feedChaosSample(float L, float R)
    {
        const float a = std::max(std::abs(L), std::abs(R));
        if (a > chaosPeakLocal) chaosPeakLocal = a;
    }
    void feedChaosBSample(float L, float R)
    {
        const float a = std::max(std::abs(L), std::abs(R));
        if (a > chaosBPeakLocal) chaosBPeakLocal = a;
    }

    // Audio thread: store Glue Compressor & Master Limiter Gain Reduction (dB) + Clipper activity
    void setCompGrDb(float grDb)
    {
        compGrDbOut.store(std::max(0.0f, grDb), std::memory_order_relaxed);
    }
    void setLimGrDb(float grDb)
    {
        limGrDbOut.store(std::max(0.0f, grDb), std::memory_order_relaxed);
    }
    void setClipActivity(float act)
    {
        clipActOut.store(std::clamp(act, 0.0f, 1.0f), std::memory_order_relaxed);
    }
    // Audio thread: arm kick-synced 32 ms scope capture for Kick+Sub phase inspection
    void notifyKickTrigger()
    {
        kickScopeCapturing = true;
        kickScopeIdx = 0;
        kickScopeDiv = 0;
    }

    // Process one stereo sample (post all FX, NaN/Inf sanitized).
    void process(float L, float R)
    {
        if (!std::isfinite(L)) L = 0.0f;
        if (!std::isfinite(R)) R = 0.0f;
        const float aL = std::abs(L), aR = std::abs(R);

        peakLLocal = aL > peakLLocal ? aL : peakLLocal * peakReleaseCoef;
        peakRLocal = aR > peakRLocal ? aR : peakRLocal * peakReleaseCoef;

        rmsLLocal += rmsCoef * (L * L - rmsLLocal);
        rmsRLocal += rmsCoef * (R * R - rmsRLocal);

        // L/R Phase Correlation (-1..+1), full-band + low-end (<120 Hz club sub check)
        corrNum  += corrCoef * (L * R - corrNum);
        corrDenL += corrCoef * (L * L - corrDenL);
        corrDenR += corrCoef * (R * R - corrDenR);
        lowLpL += lowLpAlpha * (L - lowLpL);
        lowLpR += lowLpAlpha * (R - lowLpR);
        lowCorrNum  += corrCoef * (lowLpL * lowLpR - lowCorrNum);
        lowCorrDenL += corrCoef * (lowLpL * lowLpL - lowCorrDenL);
        lowCorrDenR += corrCoef * (lowLpR * lowLpR - lowCorrDenR);

        // ITU-R BS.1770 K-weighted power, summed per 10 ms sub-block
        auto runBq = [](float x, Bq& st, float b0, float b1, float b2, float a1, float a2) -> float {
            const float y = b0 * x + st.z1;
            st.z1 = b1 * x - a1 * y + st.z2;
            st.z2 = b2 * x - a2 * y;
            return y;
        };
        const float kwL = runBq(runBq(L, k1L, k1B0, k1B1, k1B2, k1A1, k1A2), k2L, k2B0, k2B1, k2B2, k2A1, k2A2);
        const float kwR = runBq(runBq(R, k1R, k1B0, k1B1, k1B2, k1A1, k1A2), k2R, k2B0, k2B1, k2B2, k2A1, k2A2);
        subPow += static_cast<double>(kwL) * kwL + static_cast<double>(kwR) * kwR;
        subTp = std::max(subTp, std::max(tpL.process(L), tpR.process(R)));
        if (++subCount >= subLen)
            closeSubBlock();

        // Spectrum: mono mix through 8 SVF bandpasses
        const float mono = (L + R) * 0.5f;
        if ((scopeDiv++ & 1) == 0)
        {
            scopeLocal[static_cast<std::size_t>(scopeWrite)] = mono;
            scopeWrite = (scopeWrite + 1) & (SCOPE_SIZE - 1);
        }
        if (kickScopeCapturing)
        {
            if (kickScopeDiv == 0)
            {
                kickScopeLocal[static_cast<std::size_t>(kickScopeIdx)] = mono;
                if (++kickScopeIdx >= SCOPE_SIZE)
                {
                    kickScopeCapturing = false;
                    kickScopeDirty = true;
                }
            }
            if (++kickScopeDiv >= kickScopeDecim)
                kickScopeDiv = 0;
        }
        for (int b = 0; b < NUM_BANDS; ++b)
        {
            const auto idx = bandIndex(b);
            const float v3 = mono - svfIc2[idx];
            const float v1 = svfA1[idx] * svfIc1[idx] + svfA2[idx] * v3;
            const float v2 = svfIc2[idx] + svfA2[idx] * svfIc1[idx] + svfA3[idx] * v3;
            svfIc1[idx] = 2.0f * v1 - svfIc1[idx];
            svfIc2[idx] = 2.0f * v2 - svfIc2[idx];
            const float mag = std::abs(v1);
            bandEnvLocal[idx] = mag > bandEnvLocal[idx] ? mag : bandEnvLocal[idx] * bandReleaseCoef[idx];
        }
    }

    // Publish atomic snapshots — call once per block (not per sample) to reduce traffic.
    void publish()
    {
        peakL.store(peakLLocal, std::memory_order_relaxed);
        peakR.store(peakRLocal, std::memory_order_relaxed);
        rmsL.store(rmsLLocal,   std::memory_order_relaxed);
        rmsR.store(rmsRLocal,   std::memory_order_relaxed);
        for (int v = 0; v < NUM_VOICES; ++v)
            voicePeakOut[static_cast<std::size_t>(v)].store(voicePeakLocal[static_cast<std::size_t>(v)], std::memory_order_relaxed);
        chaosPeakOut.store(chaosPeakLocal, std::memory_order_relaxed);
        chaosBPeakOut.store(chaosBPeakLocal, std::memory_order_relaxed);

        const float denom = std::sqrt(std::max(1.0e-12f, corrDenL * corrDenR));
        const float corr = (corrDenL + corrDenR > 1.0e-7f) ? std::clamp(corrNum / denom, -1.0f, 1.0f) : 1.0f;
        phaseCorrOut.store(corr, std::memory_order_relaxed);
        const float lowDenom = std::sqrt(std::max(1.0e-12f, lowCorrDenL * lowCorrDenR));
        const float lowCorr = (lowCorrDenL + lowCorrDenR > 1.0e-7f) ? std::clamp(lowCorrNum / lowDenom, -1.0f, 1.0f) : 1.0f;
        lowPhaseCorrOut.store(lowCorr, std::memory_order_relaxed);

        shortTermLufsOut.store(shortTermLocal, std::memory_order_relaxed);
        momentaryLufsOut.store(momentaryLocal, std::memory_order_relaxed);
        integratedLufsOut.store(integratedLocal, std::memory_order_relaxed);
        truePeakOut.store(tp3sLocal, std::memory_order_relaxed);
        truePeakMaxOut.store(tpMaxLocal, std::memory_order_relaxed);

        for (int b = 0; b < NUM_BANDS; ++b)
        {
            const auto idx = bandIndex(b);
            bandEnv[idx].store(bandEnvLocal[idx], std::memory_order_relaxed);
        }
        for (int i = 0; i < SCOPE_SIZE; ++i)
            scopeOut[static_cast<std::size_t>(i)].store(scopeLocal[static_cast<std::size_t>(i)], std::memory_order_relaxed);
        scopeHead.store(scopeWrite, std::memory_order_release);
        if (kickScopeDirty)
        {
            for (int i = 0; i < SCOPE_SIZE; ++i)
                kickScopeOut[static_cast<std::size_t>(i)].store(kickScopeLocal[static_cast<std::size_t>(i)], std::memory_order_relaxed);
            kickScopeReady.store(true, std::memory_order_release);
            kickScopeDirty = false;
        }
    }

    // ── UI thread getters ──
    float getPeakL() const { return peakL.load(std::memory_order_relaxed); }
    float getPeakR() const { return peakR.load(std::memory_order_relaxed); }
    float getRmsL()  const { return std::sqrt(rmsL.load(std::memory_order_relaxed)); }
    float getRmsR()  const { return std::sqrt(rmsR.load(std::memory_order_relaxed)); }
    float getVoicePeak(int v) const
    {
        return (v >= 0 && v < NUM_VOICES) ? voicePeakOut[static_cast<std::size_t>(v)].load(std::memory_order_relaxed) : 0.0f;
    }
    float getChaosPeak()  const { return chaosPeakOut.load(std::memory_order_relaxed); }
    float getChaosBPeak() const { return chaosBPeakOut.load(std::memory_order_relaxed); }
    float getCompGrDb()  const { return compGrDbOut.load(std::memory_order_relaxed); }
    float getLimGrDb()   const { return limGrDbOut.load(std::memory_order_relaxed); }
    float getClipActivity() const { return clipActOut.load(std::memory_order_relaxed); }
    float getPhaseCorr() const { return phaseCorrOut.load(std::memory_order_relaxed); }
    float getLowPhaseCorr() const { return lowPhaseCorrOut.load(std::memory_order_relaxed); }
    // Short-term (3 s), Momentary (400 ms) and gated Integrated loudness in LUFS; -60 means silence.
    float getShortTermLufs() const  { return shortTermLufsOut.load(std::memory_order_relaxed); }
    float getMomentaryLufs() const  { return momentaryLufsOut.load(std::memory_order_relaxed); }
    float getIntegratedLufs() const { return integratedLufsOut.load(std::memory_order_relaxed); }
    // Highest true peak of the last 3 s, and since the last reset, in dBTP.
    float getTruePeakDb() const    { return toDb(truePeakOut.load(std::memory_order_relaxed)); }
    float getTruePeakMaxDb() const { return toDb(truePeakMaxOut.load(std::memory_order_relaxed)); }
    // Peak to short-term loudness ratio in dB; meaningful only while getShortTermLufs() > -60.
    float getPsrDb() const { return getTruePeakDb() - getShortTermLufs(); }
    // UI thread: clears true-peak max and integrated loudness accumulator at next 10 ms sub-block.
    void resetTruePeakMax() { tpMaxResetRequest.store(true, std::memory_order_relaxed); }
    void resetIntegratedLufs() { intResetRequest.store(true, std::memory_order_relaxed); }
    bool hasKickScope() const { return kickScopeReady.load(std::memory_order_acquire); }
    float getKickScopeSample(int i) const
    {
        return kickScopeOut[static_cast<std::size_t>(std::clamp(i, 0, SCOPE_SIZE - 1))].load(std::memory_order_relaxed);
    }
    float getBand(int b) const
    {
        return b >= 0 && b < NUM_BANDS
            ? bandEnv[bandIndex(b)].load(std::memory_order_relaxed)
            : 0.0f;
    }
    int getScopeHead() const { return scopeHead.load(std::memory_order_acquire); }
    float getScopeSample(int i) const
    {
        return scopeOut[static_cast<std::size_t>(i & (SCOPE_SIZE - 1))].load(std::memory_order_relaxed);
    }

private:
    static std::size_t bandIndex(int b) { return static_cast<std::size_t>(b); }
    static float toDb(float a) { return 20.0f * std::log10(std::max(a, 1.0e-6f)); }

    static constexpr int kSubBlocks = 300;  // 300 x 10 ms = 3 s

    void closeSubBlock()
    {
        powRing[static_cast<std::size_t>(ringPos)] = subPow;
        tpRing[static_cast<std::size_t>(ringPos)] = subTp;
        ringPos = (ringPos + 1) % kSubBlocks;
        if (tpMaxResetRequest.exchange(false, std::memory_order_relaxed))
            tpMaxLocal = 0.0f;
        if (intResetRequest.exchange(false, std::memory_order_relaxed))
        {
            intPowSum = 0.0;
            intBlockCount = 0;
            integratedLocal = -60.0f;
        }
        tpMaxLocal = std::max(tpMaxLocal, subTp);
        subPow = 0.0;
        subTp = 0.0f;
        subCount = 0;

        double sum = 0.0;
        float tp = 0.0f;
        for (int i = 0; i < kSubBlocks; ++i)
        {
            sum += powRing[static_cast<std::size_t>(i)];
            tp = std::max(tp, tpRing[static_cast<std::size_t>(i)]);
        }
        const double meanPow = sum / (static_cast<double>(kSubBlocks) * subLen);
        shortTermLocal = meanPow > 1.0e-10
            ? static_cast<float>(std::clamp(-0.691 + 10.0 * std::log10(meanPow), -60.0, 6.0))
            : -60.0f;
        tp3sLocal = tp;

        // Momentary loudness (400 ms = most recent 40 sub-blocks of 10 ms)
        constexpr int kMomBlocks = 40;
        double momSum = 0.0;
        for (int k = 1; k <= kMomBlocks; ++k)
        {
            int idx = ringPos - k;
            if (idx < 0) idx += kSubBlocks;
            momSum += powRing[static_cast<std::size_t>(idx)];
        }
        const double momMean = momSum / (static_cast<double>(kMomBlocks) * subLen);
        momentaryLocal = momMean > 1.0e-10
            ? static_cast<float>(std::clamp(-0.691 + 10.0 * std::log10(momMean), -60.0, 6.0))
            : -60.0f;
        // Gated Integrated loudness (-70 LUFS absolute gate, updated every 100 ms / 10 sub-blocks)
        if ((ringPos % 10) == 0 && momMean > 1.17e-7) // > -70 LUFS
        {
            intPowSum += momMean;
            ++intBlockCount;
            const double intMean = intPowSum / static_cast<double>(intBlockCount);
            integratedLocal = static_cast<float>(std::clamp(-0.691 + 10.0 * std::log10(intMean), -60.0, 6.0));
        }
    }

    double sampleRate     = 44100.0;
    float  peakReleaseCoef = 0.999f;
    float  rmsCoef         = 0.001f;
    float  voiceBlockDecay = 0.95f;
    float  corrCoef        = 0.001f;

    // Audio-thread local state (not atomic)
    float peakLLocal = 0.0f, peakRLocal = 0.0f;
    float rmsLLocal  = 0.0f, rmsRLocal  = 0.0f;
    std::array<float, NUM_VOICES> voicePeakLocal {};
    float chaosPeakLocal = 0.0f, chaosBPeakLocal = 0.0f;
    float corrNum = 0.0f, corrDenL = 0.0f, corrDenR = 0.0f;
    float lowLpAlpha = 0.017f, lowLpL = 0.0f, lowLpR = 0.0f;
    float lowCorrNum = 0.0f, lowCorrDenL = 0.0f, lowCorrDenR = 0.0f;
    float svfIc1[NUM_BANDS] {}, svfIc2[NUM_BANDS] {};
    float svfA1[NUM_BANDS]  {}, svfA2[NUM_BANDS]  {}, svfA3[NUM_BANDS] {};
    float bandEnvLocal[NUM_BANDS] {};
    float bandReleaseCoef[NUM_BANDS] {};

    // UI-thread visible
    std::atomic<float> peakL { 0.0f }, peakR { 0.0f };
    std::atomic<float> rmsL  { 0.0f }, rmsR  { 0.0f };
    std::array<std::atomic<float>, NUM_VOICES> voicePeakOut {};
    std::atomic<float> chaosPeakOut  { 0.0f };
    std::atomic<float> chaosBPeakOut { 0.0f };
    std::atomic<float> compGrDbOut  { 0.0f };
    std::atomic<float> limGrDbOut   { 0.0f };
    std::atomic<float> clipActOut   { 0.0f };
    std::atomic<float> phaseCorrOut { 1.0f };
    std::atomic<float> lowPhaseCorrOut { 1.0f };
    std::atomic<float> shortTermLufsOut { -60.0f };
    std::atomic<float> momentaryLufsOut { -60.0f };
    std::atomic<float> integratedLufsOut { -60.0f };
    struct Bq { float z1 = 0.0f, z2 = 0.0f; };
    float k1B0 = 1.0f, k1B1 = 0.0f, k1B2 = 0.0f, k1A1 = 0.0f, k1A2 = 0.0f;
    float k2B0 = 1.0f, k2B1 = 0.0f, k2B2 = 0.0f, k2A1 = 0.0f, k2A2 = 0.0f;
    Bq    k1L {}, k1R {}, k2L {}, k2R {};
    int subLen = 441, subCount = 0, ringPos = 0;
    double subPow = 0.0, intPowSum = 0.0;
    int intBlockCount = 0;
    float subTp = 0.0f, shortTermLocal = -60.0f, momentaryLocal = -60.0f, integratedLocal = -60.0f;
    float tp3sLocal = 0.0f, tpMaxLocal = 0.0f;
    std::array<double, kSubBlocks> powRing {};
    std::array<float, kSubBlocks> tpRing {};
    TruePeakDetector tpL, tpR;
    std::atomic<float> truePeakOut { 0.0f }, truePeakMaxOut { 0.0f };
    std::atomic<bool> tpMaxResetRequest { false };
    std::atomic<bool> intResetRequest { false };
    std::array<std::atomic<float>, NUM_BANDS> bandEnv;
    std::array<float, SCOPE_SIZE> scopeLocal {};
    std::array<std::atomic<float>, SCOPE_SIZE> scopeOut {};
    int scopeWrite = 0;
    int scopeDiv   = 0;
    std::atomic<int> scopeHead { 0 };
    std::array<float, SCOPE_SIZE> kickScopeLocal {};
    std::array<std::atomic<float>, SCOPE_SIZE> kickScopeOut {};
    int  kickScopeDecim = 11, kickScopeIdx = 0, kickScopeDiv = 0;
    bool kickScopeCapturing = false, kickScopeDirty = false;
    std::atomic<bool> kickScopeReady { false };
};
