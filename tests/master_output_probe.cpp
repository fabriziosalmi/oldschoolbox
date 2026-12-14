#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <vector>

#include "core/GlueCompressor.h"
#include "core/MasterDrive.h"
#include "core/MasterLimiter.h"
#include "core/Chaosillator.h"
#include "core/PlateReverb.h"
#include "TruePeakMeterChecks.h"
#include "DuckShelfChecks.h"

namespace
{
constexpr double sampleRate = 44100.0;
constexpr double kPi = 3.14159265358979323846;

struct Metrics
{
    float peak = 0.0f;
    double rms = 0.0;
    double mean = 0.0;
    double edge = 0.0;
    double crest = 0.0;
    bool finite = true;
};

Metrics analyse(const std::vector<float>& audio)
{
    Metrics m;
    double sum = 0.0;
    double diff = 0.0;
    float prev = 0.0f;

    for (float s : audio)
    {
        m.finite = m.finite && std::isfinite(s);
        m.peak = std::max(m.peak, std::abs(s));
        m.mean += s;
        sum += static_cast<double>(s) * static_cast<double>(s);
        const double d = static_cast<double>(s) - static_cast<double>(prev);
        diff += d * d;
        prev = s;
    }

    m.mean /= std::max<size_t>(1, audio.size());
    m.rms = std::sqrt(sum / std::max<size_t>(1, audio.size()));
    m.edge = std::sqrt(diff / std::max<size_t>(1, audio.size()));
    m.crest = static_cast<double>(m.peak) / std::max(1.0e-6, m.rms);
    return m;
}

std::vector<float> render(float driveAmount, float compAmount, float inputGain)
{
    MasterDrive drive;
    GlueCompressor comp;
    MasterLimiter limiter;
    drive.prepare(sampleRate);
    comp.prepare(sampleRate);
    comp.setAmount(compAmount);
    limiter.prepare(sampleRate);
    limiter.setThreshold(0.90f);
    limiter.setCeiling(0.975f);
    limiter.setHeadroomDb(-1.5f);

    std::vector<float> out(static_cast<size_t>(sampleRate * 0.6));
    double ph1 = 0.0;
    double ph2 = 0.0;
    for (int i = 0; i < static_cast<int>(out.size()); ++i)
    {
        ph1 += 2.0 * kPi * 55.0 / sampleRate;
        ph2 += 2.0 * kPi * 730.0 / sampleRate;
        if (ph1 >= 2.0 * kPi) ph1 -= 2.0 * kPi;
        if (ph2 >= 2.0 * kPi) ph2 -= 2.0 * kPi;

        float L = inputGain * static_cast<float>(std::sin(ph1) * 0.72 + std::sin(ph2) * 0.14);
        float R = inputGain * static_cast<float>(std::sin(ph1 + 0.2) * 0.72 + std::sin(ph2 + 0.5) * 0.14);
        drive.process(L, R, driveAmount);
        comp.process(L, R);
        limiter.process(L, R);
        out[static_cast<size_t>(i)] = (L + R) * 0.5f;
    }
    return out;
}

std::vector<float> renderPulsed(float compAmount)
{
    GlueCompressor comp;
    comp.prepare(sampleRate);
    comp.setAmount(compAmount);

    std::vector<float> out(static_cast<size_t>(sampleRate * 0.9));
    double tone = 0.0;
    double kick = 0.0;
    for (int i = 0; i < static_cast<int>(out.size()); ++i)
    {
        tone += 2.0 * kPi * 92.0 / sampleRate;
        kick += 2.0 * kPi * 54.0 / sampleRate;
        if (tone >= 2.0 * kPi) tone -= 2.0 * kPi;
        if (kick >= 2.0 * kPi) kick -= 2.0 * kPi;

        const int step = i % static_cast<int>(sampleRate * 0.125);
        const float hitEnv = std::exp(-static_cast<float>(step) / static_cast<float>(sampleRate * 0.018));
        const float bed = 0.25f * static_cast<float>(std::sin(tone));
        const float hit = hitEnv * static_cast<float>(std::sin(kick)) * 1.35f;
        float L = bed + hit;
        float R = bed * 0.96f + hit * 0.94f;
        comp.process(L, R);
        out[static_cast<size_t>(i)] = (L + R) * 0.5f;
    }
    return out;
}

bool check(bool ok, const char* name)
{
    std::printf("%s: %s\n", name, ok ? "ok" : "FAIL");
    return ok;
}
}

int main()
{
    const auto clean = analyse(render(0.0f, 0.0f, 0.95f));
    const auto driven = analyse(render(0.85f, 0.0f, 0.95f));
    const auto hot = analyse(render(1.0f, 0.0f, 3.20f));
    const auto uncompressedPulse = analyse(renderPulsed(0.0f));
    const auto compressedPulse = analyse(renderPulsed(0.72f));

    std::printf("clean peak=%.6f rms=%.6f crest=%.6f edge=%.6f mean=%.8f\n", clean.peak, clean.rms, clean.crest, clean.edge, clean.mean);
    std::printf("driven peak=%.6f rms=%.6f crest=%.6f edge=%.6f mean=%.8f\n", driven.peak, driven.rms, driven.crest, driven.edge, driven.mean);
    std::printf("hot peak=%.6f rms=%.6f crest=%.6f edge=%.6f mean=%.8f\n", hot.peak, hot.rms, hot.crest, hot.edge, hot.mean);
    std::printf("pulse raw peak=%.6f rms=%.6f crest=%.6f comp peak=%.6f rms=%.6f crest=%.6f\n",
                uncompressedPulse.peak, uncompressedPulse.rms, uncompressedPulse.crest,
                compressedPulse.peak, compressedPulse.rms, compressedPulse.crest);

    bool ok = true;
    ok &= check(clean.finite && driven.finite && hot.finite && uncompressedPulse.finite && compressedPulse.finite, "finite output");
    ok &= check(std::abs(driven.mean) < 0.010 && std::abs(hot.mean) < 0.015, "dc controlled");
    ok &= check(driven.edge > clean.edge * 1.18, "drive adds edge");
    ok &= check(hot.peak < 1.0f, "limiter bounded");
    ok &= check(hot.rms > clean.rms * 0.75, "hot signal not crushed silent");
    ok &= check(compressedPulse.peak < uncompressedPulse.peak * 0.95, "compressor controls peaks");
    ok &= check(compressedPulse.rms > uncompressedPulse.rms * 0.82, "compressor keeps body");

    // 1. Half-band IIR oversampling HF preservation (14 kHz tone @ light drive must not droop like 2-tap boxcar)
    {
        MasterDrive drv;
        drv.prepare(sampleRate);
        double inSq = 0.0, outSq = 0.0;
        const int n = 4096;
        for (int i = 0; i < n; ++i)
        {
            const float x = 0.20f * static_cast<float>(std::sin(2.0 * kPi * 14000.0 * i / sampleRate));
            float L = x, R = x;
            drv.process(L, R, 0.05f);
            if (i >= 512)
            {
                inSq  += static_cast<double>(x) * x;
                outSq += static_cast<double>(L) * L;
            }
        }
        const double hfRatio = std::sqrt(outSq / std::max(1.0e-12, inSq));
        std::printf("drive 14kHz HF ratio=%.4f\n", hfRatio);
        ok &= check(hfRatio > 0.88, "half-band drive preserves 14kHz air");
    }

    // 2. Lookahead limiter catches sudden 2.5x transient cleanly within ceiling and reports its
    //    latency: 1.5 ms of lookahead plus the true-peak detector's delay
    {
        MasterLimiter lim;
        lim.prepare(sampleRate);
        lim.setThreshold(0.90f);
        lim.setCeiling(0.966f);
        lim.setHeadroomDb(0.0f);
        const int lat = lim.getLatencySamples();
        float maxOut = 0.0f;
        float grAtTransient = 0.0f;
        for (int i = 0; i < 400; ++i)
        {
            float L = (i >= 100 && i < 120) ? 2.5f : 0.0f;
            float R = L;
            lim.process(L, R);
            maxOut = std::max(maxOut, std::abs(L));
            if (i == 100 + lat)
                grAtTransient = lim.getGainReductionDb();
        }
        std::printf("limiter lat=%d maxOut=%.5f grAtTransient=%.2f dB\n", lat, maxOut, grAtTransient);
        ok &= check(lat == 66 + TruePeakDetector::kDelay && maxOut <= 0.9661f && grAtTransient > 6.0f,
                    "lookahead limiter tames transient before exit");
    }

    // 3. GlueCompressor 70 Hz 2-pole SC HPF reduces GR on 45 Hz sub compared to 500 Hz mid
    {
        auto measureGr = [](double freqHz) -> float {
            GlueCompressor c;
            c.prepare(sampleRate);
            c.setAmount(0.80f);
            const int n = static_cast<int>(sampleRate * 0.4);
            for (int i = 0; i < n; ++i)
            {
                float L = 0.65f * static_cast<float>(std::sin(2.0 * kPi * freqHz * i / sampleRate));
                float R = L;
                c.process(L, R);
            }
            return c.getGainReductionDb();
        };
        const float gr45  = measureGr(45.0);
        const float gr500 = measureGr(500.0);
        std::printf("glue SC HPF GR: 45Hz=%.2f dB  500Hz=%.2f dB\n", gr45, gr500);
        ok &= check(gr500 > gr45 + 1.5f, "glue 70Hz 2-pole SC HPF rejects sub pumping");
    }

    // 3b. The GR meter shows what the signal loses after the makeup, not the gain computer's
    //     reduction (at amount 1 the makeup gives back 90 % of a reduction under 6 dB).
    {
        double worst = 0.0, worstComputer = 0.0;
        for (float amount : { 0.25f, 0.5f, 1.0f })
            for (double peakDb : { -9.0, -6.0, -3.0, 0.0 })
            {
                GlueCompressor c;
                c.prepare(sampleRate);
                c.setAmount(amount);
                const double a = std::pow(10.0, peakDb / 20.0);
                const int n = static_cast<int>(sampleRate * 1.5), from = static_cast<int>(sampleRate * 1.0);
                double eIn = 0.0, eOut = 0.0, applied = 0.0, computer = 0.0;
                for (int i = 0; i < n; ++i)
                {
                    float L = static_cast<float>(a * std::sin(2.0 * kPi * 1000.0 * i / sampleRate)), R = L;
                    const double x = L;
                    c.process(L, R);
                    if (i >= from)
                    {
                        eIn += x * x;
                        eOut += static_cast<double>(L) * L;
                        applied += c.getAppliedReductionDb();
                        computer += c.getGainReductionDb();
                    }
                }
                const double lost = -10.0 * std::log10(eOut / eIn);
                worst = std::max(worst, std::abs(applied / (n - from) - lost));
                worstComputer = std::max(worstComputer, std::abs(computer / (n - from) - lost));
            }
        std::printf("glue GR meter vs measured gain change: worst %.3f dB (gain computer alone: %.2f dB)\n", worst, worstComputer);
        ok &= check(worst <= 0.15, "glue GR meter reads the gain change after the makeup (within 0.15 dB)");
    }

    // 4. NaN / Inf hardening: corrupted input must never poison IIR/lookahead states
    {
        MasterDrive drv; GlueCompressor cmp; MasterLimiter lim;
        drv.prepare(sampleRate); cmp.prepare(sampleRate); lim.prepare(sampleRate);
        cmp.setAmount(0.75f);
        float L = std::numeric_limits<float>::quiet_NaN();
        float R = std::numeric_limits<float>::infinity();
        drv.process(L, R, 0.8f); cmp.process(L, R); lim.process(L, R);
        bool recovered = std::isfinite(L) && std::isfinite(R);
        for (int i = 0; i < 200; ++i)
        {
            L = 0.4f * static_cast<float>(std::sin(2.0 * kPi * 220.0 * i / sampleRate));
            R = L;
            drv.process(L, R, 0.8f); cmp.process(L, R); lim.process(L, R);
            recovered = recovered && std::isfinite(L) && std::isfinite(R);
        }
        ok &= check(recovered, "master chain recovers cleanly from NaN/Inf");
    }

    // 5. Chaosillator XY FX studio quality: center-cross click-free filter, bounded resonance, dub tail, continuous crush
    {
        Chaosillator xy;
        xy.prepare(sampleRate);
        xy.engaged.store(true);
        xy.mode.store(Chaosillator::ModeFilter);
        xy.padY.store(1.0f); // max resonance!

        constexpr int kN = 128;
        float bufL[kN], bufR[kN];
        float maxFiltPeak = 0.0f;
        float maxStepDiff = 0.0f;
        float prevS = 0.0f;
        bool allFinite = true;
        double ph = 0.0;

        // Sweep X across center 0.45 -> 0.55 at max resonance (must not pop or explode!)
        for (int b = 0; b < 40; ++b)
        {
            xy.padX.store(0.42f + static_cast<float>(b) * 0.004f);
            for (int i = 0; i < kN; ++i)
            {
                ph += 2.0 * kPi * 180.0 / sampleRate;
                bufL[i] = 0.45f * static_cast<float>(std::sin(ph));
                bufR[i] = bufL[i];
            }
            xy.processBlock(bufL, bufR, kN, 150.0f, 0.0);
            for (int i = 0; i < kN; ++i)
            {
                allFinite = allFinite && std::isfinite(bufL[i]) && std::isfinite(bufR[i]);
                maxFiltPeak = std::max(maxFiltPeak, std::abs(bufL[i]));
                if (b > 2) maxStepDiff = std::max(maxStepDiff, std::abs(bufL[i] - prevS));
                prevS = bufL[i];
            }
        }
        std::printf("chaosillator filter sweep: peak=%.3f maxStep=%.4f\n", maxFiltPeak, maxStepDiff);
        ok &= check(allFinite && maxFiltPeak < 1.5f && maxStepDiff < 0.08f, "chaosillator filter sweep click-free & bounded");

        // Dub mode: release finger and verify natural tail continues decaying
        xy.mode.store(Chaosillator::ModeDub);
        xy.padX.store(0.35f);
        xy.padY.store(0.75f);
        xy.engaged.store(true);
        for (int b = 0; b < 60; ++b)
        {
            for (int i = 0; i < kN; ++i)
            {
                ph += 2.0 * kPi * 620.0 / sampleRate;
                bufL[i] = (b < 20) ? (0.5f * static_cast<float>(std::sin(ph))) : 0.0f;
                bufR[i] = bufL[i];
            }
            if (b == 22) xy.engaged.store(false);
            xy.processBlock(bufL, bufR, kN, 150.0f, 0.0);
        }
        float tailPeak = 0.0f;
        for (int i = 0; i < kN; ++i) tailPeak = std::max(tailPeak, std::abs(bufL[i]));
        std::printf("chaosillator dub tail after release=%.4f\n", tailPeak);
        ok &= check(tailPeak > 0.005f, "chaosillator dub preserves natural tail on release");
    }

    // 6. Draconian Master C1 continuity checks:
    //    (a) MasterLimiter soft-knee must have ZERO step jump crossing threshold (0.88 -> 0.92)
    //    (b) MasterDrive engage from 0.000 -> 0.002 must be smooth (no 0% -> 20% wet jump)
    {
        float prevPeak = 0.0f;
        float maxLimJump = 0.0f;
        for (int step = 0; step <= 40; ++step)
        {
            const float amp = 0.72f + static_cast<float>(step) * 0.01f; // 0.72 .. 1.12 across threshold 0.90
            MasterLimiter lim;
            lim.prepare(sampleRate);
            lim.setThreshold(0.90f);
            lim.setCeiling(0.966f);
            lim.setHeadroomDb(0.0f);
            float steadyPeak = 0.0f;
            for (int i = 0; i < 6000; ++i)
            {
                float sL = amp * static_cast<float>(std::sin(2.0 * kPi * 100.0 * static_cast<double>(i) / sampleRate));
                float sR = sL;
                lim.process(sL, sR);
                if (i >= 4500) steadyPeak = std::max(steadyPeak, std::abs(sL));
            }
            if (step > 0)
                maxLimJump = std::max(maxLimJump, std::abs(steadyPeak - prevPeak));
            prevPeak = steadyPeak;
        }
        std::printf("limiter threshold sweep maxStep=%.4f (limit < 0.015)\n", maxLimJump);
        ok &= check(maxLimJump < 0.015f, "limiter soft-knee is C1-continuous across threshold");

        MasterDrive drv0, drvSmall;
        drv0.prepare(sampleRate);
        drvSmall.prepare(sampleRate);
        float maxEngDiff = 0.0f;
        for (int i = 0; i < 512; ++i)
        {
            const float x = 0.5f * static_cast<float>(std::sin(2.0 * kPi * 220.0 * static_cast<double>(i) / sampleRate));
            float aL = x, aR = x, bL = x, bR = x;
            drv0.process(aL, aR, 0.0f);
            drvSmall.process(bL, bR, 0.002f);
            if (i >= 64)
                maxEngDiff = std::max(maxEngDiff, std::abs(bL - aL));
        }
        std::printf("master drive engage (0.000->0.002) maxDiff=%.4f (limit < 0.025)\n", maxEngDiff);
        ok &= check(maxEngDiff < 0.025f, "master drive engages smoothly from zero");

        // (c) Dattorro Modulated PlateReverb: bounded at max size, decorrelated stereo, finite
        PlateReverb rev;
        rev.prepare(sampleRate);
        rev.setParams(1.0f, 0.35f);
        float revPeak = 0.0f, stereoDiff = 0.0f;
        bool revFinite = true;
        for (int i = 0; i < 16000; ++i)
        {
            const float in = (i < 64) ? (0.8f * static_cast<float>(std::sin(2.0 * kPi * 1000.0 * static_cast<double>(i) / sampleRate))) : 0.0f;
            float wL = 0.0f, wR = 0.0f;
            rev.process(in, in, wL, wR);
            revFinite = revFinite && std::isfinite(wL) && std::isfinite(wR);
            revPeak = std::max(revPeak, std::max(std::abs(wL), std::abs(wR)));
            stereoDiff = std::max(stereoDiff, std::abs(wL - wR));
        }
        std::printf("dattorro plate reverb: peak=%.4f stereoDiff=%.4f\n", revPeak, stereoDiff);
        ok &= check(revFinite && revPeak > 0.02f && revPeak < 1.5f && stereoDiff > 0.01f,
                    "dattorro plate reverb bounded, finite, and decorrelated stereo");
    }

    ok &= tpm::truePeakAndMeterChecks();
    ok &= duckchk::duckShelfChecks();

    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
