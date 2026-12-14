// Phase 1 P0 Audio Quality Regression & Break-Test Probe.
//
// Guards every P0 DSP, stereo, phase, anti-aliasing, tail, and export-parity fix:
//   1. fastSin(+sin) polarity & arbitrary-angle wrapping + BassVoice wavefolder symmetry
//   2. HalfBand2x stopband rejection + 6-voice drum decimator & Hats 2x XOR shimmer
//   3. ChannelInsertFx: KICK FX1 / TOM FX2 DC removal, SNARE FX1 / HATS FX2 mono compatibility,
//      HATS FX1 Auto-Pan click-free ramp & negative-PPQ safety, PERC1 FX1 flanger tail drain
//   4. ChaosSampleBus: C1 polyphony continuity across |padSum|=0.75, stereo pan isolation
//      (zero audio-rate flutter), stopPad de-click with chaosOn=false, anti-aliased WAV
//      resampling & SR-change pitch invariance
//   5. Chaosillator: ModeGate stopped-transport chopping + 2x ADAA aliasing + click-free mode switch
//   6. Master Chain: BandIsolator zero-notch ramp, Mono-Maker <120 Hz Mid/Side phase coherence,
//      GlueCompressor true compression ratio + 70 Hz SC HPF, PlateReverb parallel dry preservation,
//      MasterDelay & SpiralFx sparse Dub-Throw tail survival, DJ_FILTER center-detent reset
//   7. Export & Multi-Out Parity: DAW Aux latency alignment vs Main, exportMasterWav4Bars
//      Beat-1 alignment, exportMidi4Bars 303 octave parity (C3 = 48).

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "core/BandIsolator.h"
#include "core/ChannelInsertFx.h"
#include "core/ChaosSampleBus.h"
#include "core/Chaosillator.h"
#include "core/GlueCompressor.h"
#include "core/HalfBand2x.h"
#include "core/MidiRouter.h"
#include "core/LoopExporter.h"
#include "core/ParamText.h"
#include "core/SpiralFx.h"
#include "voices/BassVoice.h"
#include "voices/DspConstants.h"
#include "voices/HatsVoice.h"
#include "voices/Perc1Voice.h"
#include "SpectralProbe.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <memory>
#include <vector>

namespace
{
constexpr double kSr = 44100.0;

juce::File createCleanTempWav(const char* name)
{
    auto f = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile(name);
    f.deleteFile();
    return f;
}

bool report(bool ok, const char* name)
{
    std::printf("%s: %s\n", ok ? "PASS" : "FAIL", name);
    return ok;
}

void setParam(OldSchoolBoxProcessor& p, const char* id, float value)
{
    auto* param = p.apvts.getParameter(id);
    if (param == nullptr) { std::fprintf(stderr, "missing param %s\n", id); std::exit(2); }
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

bool checkFastSinAndBass()
{
    bool ok = true;
    float maxErr = 0.0f;
    for (int i = -4000; i <= 4000; ++i)
    {
        const float x = static_cast<float>(i) * 0.01f; // [-40, +40] rad
        const float err = std::abs(fastSin(x) - std::sin(x));
        maxErr = std::max(maxErr, err);
    }
    const float negPiVal = fastSin(-Dsp::PI_F);
    const float halfPiVal = fastSin(Dsp::HALF_PI_F);
    std::printf("  fastSin: maxErr=%.5f fastSin(-pi)=%.5f fastSin(pi/2)=%.5f\n", maxErr, negPiVal, halfPiVal);
    ok &= report(maxErr < 0.002f && std::abs(negPiVal) < 0.002f && halfPiVal > 0.998f,
                 "fastSin returns +sin(x) within 0.002 across [-40, +40] rad");

    // BassVoice negative peak symmetry (regression check against +20.6 wavefolder rectification)
    BassVoice bass;
    bass.prepare(kSr);
    bass.setParams({ 800.0f, 0.85f, 0.70f, 0.30f, 0.95f });
    bass.trigger303(36, 1.0f, false, true);
    float posPk = 0.0f, negPk = 0.0f;
    for (int i = 0; i < 8000; ++i)
    {
        const float s = bass.tick();
        if (s > posPk) posPk = s;
        if (s < negPk) negPk = s;
    }
    const float symRatio = std::abs(negPk) / std::max(1.0e-6f, posPk);
    std::printf("  BassVoice accented peaks: pos=+%.4f neg=%.4f |neg|/pos=%.3f\n", posPk, negPk, symRatio);
    ok &= report(symRatio > 0.60f && posPk < 1.1f && std::abs(negPk) < 1.1f,
                 "BassVoice wavefolder preserves negative polarity without rectification");
    return ok;
}

bool checkHalfBandAndDrums()
{
    bool ok = true;
    // HalfBand2x stopband rejection at 30 kHz (at 88.2 kHz 2x rate -> would fold to 14.1 kHz)
    HalfBand2x dn;
    dn.reset();
    double outSq = 0.0;
    const int n = 4096;
    for (int i = 0; i < n; ++i)
    {
        const double t0 = 2.0 * M_PI * 30000.0 * (2 * i) / (2.0 * kSr);
        const double t1 = 2.0 * M_PI * 30000.0 * (2 * i + 1) / (2.0 * kSr);
        const float y = dn.downsample(static_cast<float>(std::sin(t0)), static_cast<float>(std::sin(t1)));
        if (i >= 512) outSq += static_cast<double>(y) * y;
    }
    const double rejDb = 10.0 * std::log10(std::max(1.0e-18, 2.0 * outSq / (n - 512)));
    std::printf("  HalfBand2x 30 kHz stopband rejection: %.1f dB\n", rejDb);
    ok &= report(rejDb < -65.0, "HalfBand2x rejects 30 kHz alias by > 65 dB");

    // Perc1Voice aliasing vs 8x reference (previously -7..-19 dB with broken 1+1 decimator)
    auto renderPerc1 = [](double sr) {
        Perc1Voice v;
        v.prepare(sr);
        v.setParams({ 2000.0f, 0.25f, 1.0f, 1.0f });
        v.trigger(1.0f);
        std::vector<float> x(static_cast<size_t>(sr * 0.25));
        for (auto& s : x) s = v.tick();
        return x;
    };
    const auto p44 = renderPerc1(kSr);
    const auto p8x = renderPerc1(kSr * 8.0);
    const auto pRef = spec::decimateFir(p8x, 8, kSr * 8.0, 20000.0);
    const auto pa = spec::aliasVsReference(p44, pRef, 8192, 512);
    std::printf("  Perc1Voice hot drive alias vs 8x ref: peak=%.1f dB rms=%.1f dB\n", pa.peakExcessDb, pa.excessRmsDb);
    ok &= report(pa.peakExcessDb < -35.0, "Perc1Voice HalfBand2x decimator suppresses hot ring-mod aliasing");

    // HatsVoice: clamped declickTail on rapid 1/32 retriggers
    HatsVoice hat;
    hat.prepare(kSr);
    hat.setParams({ 0.35f, 1.0f, 0.8f });
    float maxHat = 0.0f;
    for (int i = 0; i < 8000; ++i)
    {
        if (i % 120 == 0) hat.trigger(1.0f);
        maxHat = std::max(maxHat, std::abs(hat.tick()));
    }
    std::printf("  HatsVoice rapid retrigger peak: %.4f\n", maxHat);
    ok &= report(maxHat <= 0.985f, "HatsVoice declickTail stays bounded <= 0.985");
    return ok;
}

bool checkChannelInserts()
{
    bool ok = true;
    // 1. KICK FX1 & TOM FX2 DC removal under full 200 Hz AC drive
    for (const auto& cfg : { std::pair<int, int>{ 0, 0 }, std::pair<int, int>{ 3, 1 } })
    {
        ChannelInsertFx fx;
        fx.prepare(kSr);
        fx.setEnabled(cfg.first, cfg.second, true);
        double sum = 0.0;
        const int n = static_cast<int>(kSr * 1.0);
        const int from = static_cast<int>(kSr * 0.25);
        for (int i = 0; i < n; ++i)
        {
            float L = 0.65f * static_cast<float>(std::sin(2.0 * M_PI * 200.0 * i / kSr));
            float R = L;
            fx.processSample(cfg.first, L, R, 130.0f, i * 130.0 / 60.0 / kSr);
            if (i >= from) sum += L;
        }
        const double dc = std::abs(sum / (n - from));
        std::printf("  Insert ch%d slot%d steady AC DC offset: %.6f\n", cfg.first, cfg.second, dc);
        ok &= report(dc < 5.0e-4, cfg.first == 0 ? "KICK FX1 DC offset < 5e-4" : "TOM FX2 DC offset < 5e-4");
    }

    // 2. HATS FX1 Auto-Pan toggle ramp: no 0.0 null dip + negative PPQ safety
    {
        ChannelInsertFx fx;
        fx.prepare(kSr);
        fx.setEnabled(2, 0, true);
        float minMidRamp = 10.0f;
        float maxNegPpq = 0.0f;
        bool finite = true;
        for (int i = 0; i < 600; ++i)
        {
            float L = 0.5f, R = 0.5f;
            const double ppq = (i < 300) ? 0.0 : -1.25 - i * 0.001; // steady pan=0.5 during ramp, then negative pre-roll
            fx.processSample(2, L, R, 130.0f, ppq);
            finite = finite && std::isfinite(L) && std::isfinite(R);
            if (i < 240) minMidRamp = std::min(minMidRamp, std::min(L, R));
            else maxNegPpq = std::max(maxNegPpq, std::max(std::abs(L), std::abs(R)));
        }
        std::printf("  HATS FX1 Auto-Pan ramp min=%.4f (input +0.5), neg-PPQ max=%.4f\n", minMidRamp, maxNegPpq);
        ok &= report(finite && minMidRamp > 0.45f && maxNegPpq < 1.5f,
                     "HATS FX1 Auto-Pan ramp has no zero-null dip and survives negative PPQ");
    }

    // 3. Mono compatibility of SNARE FX1 (Dub Room) and HATS FX2 (Phaser)
    {
        ChannelInsertFx fx;
        fx.prepare(kSr);
        fx.setEnabled(1, 0, true);
        // Pre-roll env to 1
        for (int i = 0; i < 400; ++i) { float L = 0, R = 0; fx.processSample(1, L, R, 130.0f, 0.0); }
        double stereoWetSq = 0.0, monoWetSq = 0.0;
        for (int i = 0; i < 20000; ++i)
        {
            const float dry = (i < 400) ? 0.5f * static_cast<float>(std::sin(2.0 * M_PI * 350.0 * i / kSr)) : 0.0f;
            float L = dry, R = dry;
            fx.processSample(1, L, R, 130.0f, 0.0);
            if (i >= 500)
            {
                const double wL = L - dry, wR = R - dry;
                const double wM = 0.5 * (wL + wR);
                stereoWetSq += 0.5 * (wL * wL + wR * wR);
                monoWetSq += wM * wM;
            }
        }
        const double monoRatio = std::sqrt(monoWetSq / std::max(1.0e-12, stereoWetSq));
        std::printf("  SNARE FX1 Room mono/stereo wet ratio @ 350 Hz: %.3f\n", monoRatio);
        ok &= report(monoRatio > 0.70, "SNARE FX1 Dub Room stays mono-compatible (ratio > 0.70)");
    }
    {
        ChannelInsertFx fx;
        fx.prepare(kSr);
        fx.setEnabled(2, 1, true);
        for (int i = 0; i < 400; ++i) { float L = 0, R = 0; fx.processSample(2, L, R, 130.0f, 0.0); }
        double stereoDiffSq = 0.0, monoDiffSq = 0.0;
        uint32_t seed = 42;
        for (int i = 0; i < 8000; ++i)
        {
            seed = seed * 1664525u + 1013904223u;
            const float dry = (static_cast<float>(seed >> 8) / 16777216.0f - 0.5f);
            float L = dry, R = dry;
            fx.processSample(2, L, R, 130.0f, 1.5);
            const double dL = L - 0.55 * dry, dR = R - 0.55 * dry;
            const double dM = 0.5 * (dL + dR);
            stereoDiffSq += 0.5 * (dL * dL + dR * dR);
            monoDiffSq += dM * dM;
        }
        const double monoRatio = std::sqrt(monoDiffSq / std::max(1.0e-12, stereoDiffSq));
        std::printf("  HATS FX2 Phaser mono/stereo wet ratio: %.3f\n", monoRatio);
        ok &= report(monoRatio > 0.45, "HATS FX2 Phaser does not cancel wet in mono (ratio > 0.45)");
    }

    // 4. PERC1 FX1 Flanger tail drain when FX2 is OFF
    {
        ChannelInsertFx fx;
        fx.prepare(kSr);
        fx.setEnabled(4, 0, true);
        for (int i = 0; i < 600; ++i)
        {
            float L = (i < 400) ? 0.6f : 0.0f, R = L;
            fx.processSample(4, L, R, 130.0f, i * 0.0001);
        }
        const bool alive = fx.hasAudibleTail(4);
        int drainedAt = -1;
        for (int i = 0; i < 40000; ++i)
        {
            float L = 0.0f, R = 0.0f;
            fx.processSample(4, L, R, 130.0f, (600 + i) * 0.0001);
            if (!fx.hasAudibleTail(4)) { drainedAt = i; break; }
        }
        std::printf("  PERC1 FX1 Flanger tail alive=%d drainedAt=%d smp\n", (int)alive, drainedAt);
        ok &= report(alive && drainedAt > 0, "PERC1 FX1 Flanger reports tail and drains cleanly");
    }
    return ok;
}

bool checkSamplerBusP0()
{
    bool ok = true;
    // 1. C1 continuity across |padSum| = 0.75 (no -0.77 dB cliff jump)
    {
        const auto tmpSine = createCleanTempWav("osb_p0_c1_sine.wav");
        {
            juce::AudioBuffer<float> buf(2, 4410);
            for (int i = 0; i < 4410; ++i)
            {
                const float env = std::min(1.0f, i / 400.0f);
                const float s = env * 0.95f * static_cast<float>(std::sin(2.0 * M_PI * 750.0 * i / kSr));
                buf.setSample(0, i, s);
                buf.setSample(1, i, s);
            }
            juce::WavAudioFormat wav;
            if (auto s = std::unique_ptr<juce::OutputStream>(tmpSine.createOutputStream()))
            {
                const auto opts = juce::AudioFormatWriterOptions{}.withSampleRate(kSr).withNumChannels(2).withBitsPerSample(24);
                if (auto w = wav.createWriterFor(s, opts)) w->writeFromAudioSampleBuffer(buf, 0, 4410);
            }
        }
        ChaosSampleBus bus;
        bus.prepare(kSr);
        bus.loadPadCustomFile(0, tmpSine);
        bus.loadPadCustomFile(1, tmpSine);
        tmpSine.deleteFile();
        bus.pads[0].gain.store(1.25f); // 2 pads summed -> padSum reaches ~1.68, crossing 0.75 every half-cycle
        bus.pads[0].pan.store(0.5f);
        bus.pads[1].gain.store(1.25f);
        bus.pads[1].pan.store(0.5f);
        bus.triggerPad(0);
        bus.triggerPad(1);
        bus.consumeManualTrigger(0);
        bus.consumeManualTrigger(1);
        float p2 = 0.0f, p1 = 0.0f, maxD2 = 0.0f, peak = 0.0f;
        for (int i = 0; i < 3600; ++i)
        {
            float L = 0.0f, R = 0.0f;
            bus.process(L, R, 0.0f, 1.0f, 1.0f, 0.35f, false);
            if (i > 600)
            {
                peak = std::max(peak, std::abs(L));
                maxD2 = std::max(maxD2, std::abs(L - 2.0f * p1 + p2));
            }
            p2 = p1; p1 = L;
        }
        std::printf("  ChaosSampleBus 750 Hz crossing 0.75: peak=%.3f max2ndDiff=%.5f (cliff jump would be > 0.04)\n",
                    peak, maxD2);
        ok &= report(peak > 0.38f && maxD2 < 0.015f, "ChaosSampleBus polyphony soft-clip is C1-continuous across 0.75");
    }

    // 2. Stereo pan isolation (zero audio-rate flutter when Pad 0 = L and Pad 1 = R)
    {
        ChaosSampleBus bus;
        bus.prepare(kSr);
        bus.pads[0].bankIdx.store(1);
        bus.pads[0].pan.store(0.0f); // hard LEFT
        bus.pads[0].gain.store(1.0f);
        bus.triggerPad(0);
        bus.consumeManualTrigger(0);
        double lSq = 0.0, rSq = 0.0;
        for (int i = 0; i < 6000; ++i)
        {
            float L = 0.0f, R = 0.0f;
            bus.process(L, R, 0.0f, 1.0f, 1.0f, 0.35f, false);
            lSq += static_cast<double>(L) * L;
            rSq += static_cast<double>(R) * R;
        }
        const double sepDb = 10.0 * std::log10(std::max(1.0e-18, lSq) / std::max(1.0e-18, rSq));
        std::printf("  ChaosSampleBus hard-left pad L/R isolation: %.1f dB\n", sepDb);
        ok &= report(sepDb > 40.0, "ChaosSampleBus per-pad stereo pan isolates L/R by > 40 dB");
    }

    // 3. stopPad() keeps isPlaying() true during de-click tail even when chaosOn=false
    {
        ChaosSampleBus bus;
        bus.prepare(kSr);
        bus.pads[0].bankIdx.store(1);
        bus.pads[0].gain.store(1.0f);
        bus.triggerPad(0);
        bus.consumeManualTrigger(0);
        float lastL = 0.0f;
        for (int i = 0; i < 1500; ++i)
        {
            float L = 0.0f, R = 0.0f;
            bus.process(L, R, 0.0f, 1.0f, 1.0f, 0.35f, false);
            lastL = L;
        }
        bus.stopPad(0);
        bus.consumeManualTrigger(0);
        const bool stillAlive = bus.isPlaying();
        float firstAfterL = 0.0f, firstAfterR = 0.0f;
        bus.process(firstAfterL, firstAfterR, 0.0f, 1.0f, 1.0f, 0.35f, false);
        const float stepJump = std::abs(firstAfterL - lastL);
        std::printf("  ChaosSampleBus stopPad alive=%d lastL=%.4f firstAfter=%.4f step=%.4f\n",
                    (int)stillAlive, lastL, firstAfterL, stepJump);
        ok &= report(stillAlive && stepJump < 0.08f, "ChaosSampleBus stopPad de-clicks smoothly with chaosOn=false");
    }

    // 4. Offline WAV anti-aliased sinc resampler (96 kHz -> 44.1 kHz rejects 32 kHz alias > 45 dB)
    {
        const auto tmpWav = createCleanTempWav("osb_p0_alias_96k.wav");
        {
            juce::AudioBuffer<float> buf(2, 9600);
            for (int i = 0; i < 9600; ++i)
            {
                // 32 kHz tone (above 44.1 kHz Nyquist!) on L, 1 kHz tone on R
                buf.setSample(0, i, 0.8f * static_cast<float>(std::sin(2.0 * M_PI * 32000.0 * i / 96000.0)));
                buf.setSample(1, i, 0.8f * static_cast<float>(std::sin(2.0 * M_PI * 1000.0 * i / 96000.0)));
            }
            juce::WavAudioFormat wav;
            if (auto s = std::unique_ptr<juce::OutputStream>(tmpWav.createOutputStream()))
            {
                const auto opts = juce::AudioFormatWriterOptions{}.withSampleRate(96000.0).withNumChannels(2).withBitsPerSample(24);
                if (auto w = wav.createWriterFor(s, opts)) w->writeFromAudioSampleBuffer(buf, 0, 9600);
            }
        }
        ChaosSampleBus bus;
        bus.prepare(44100.0);
        const bool loaded = bus.loadPadCustomFile(0, tmpWav);
        tmpWav.deleteFile();
        bus.pads[0].pan.store(0.5f);
        bus.triggerPad(0);
        bus.consumeManualTrigger(0);
        double lSq = 0.0, rSq = 0.0;
        for (int i = 0; i < 3500; ++i)
        {
            float L = 0.0f, R = 0.0f;
            bus.process(L, R, 0.0f, 1.0f, 1.0f, 0.35f, false);
            if (i >= 400) { lSq += static_cast<double>(L) * L; rSq += static_cast<double>(R) * R; }
        }
        const double aliasReDb = 10.0 * std::log10(std::max(1.0e-18, lSq) / std::max(1.0e-18, rSq));
        std::printf("  WAV 96k->44.1k resampler: loaded=%d 32kHz_alias_vs_1kHz=%.1f dB\n", (int)loaded, aliasReDb);
        ok &= report(loaded && aliasReDb < -45.0, "ChaosSampleBus WAV resampler preserves stereo and rejects >Nyquist alias by > 45 dB");
    }
    return ok;
}

bool checkChaosillatorP0()
{
    bool ok = true;
    Chaosillator xy;
    xy.prepare(kSr);
    xy.mode.store(Chaosillator::ModeGate);
    xy.padX.store(0.60f); // 1/16 gate
    xy.padY.store(0.85f); // hot drive
    xy.engaged.store(true);

    // 1. Stopped transport (startPpq == 0.0 every block): gate must still chop!
    float minBlockRms = 1e9f, maxBlockRms = 0.0f;
    for (int b = 0; b < 80; ++b)
    {
        float L[128], R[128];
        for (int i = 0; i < 128; ++i) { L[i] = R[i] = 0.5f * static_cast<float>(std::sin(2.0 * M_PI * 440.0 * (b * 128 + i) / kSr)); }
        xy.processBlock(L, R, 128, 140.0f, 0.0);
        if (b >= 10)
        {
            double sq = 0.0;
            for (int i = 0; i < 128; ++i) sq += static_cast<double>(L[i]) * L[i];
            const float r = static_cast<float>(std::sqrt(sq / 128.0));
            minBlockRms = std::min(minBlockRms, r);
            maxBlockRms = std::max(maxBlockRms, r);
        }
    }
    std::printf("  Chaosillator ModeGate stopped-transport: minRms=%.4f maxRms=%.4f\n", minBlockRms, maxBlockRms);
    ok &= report(maxBlockRms > 0.15f && minBlockRms < maxBlockRms * 0.25f,
                 "Chaosillator ModeGate chops cleanly even when transport is stopped");

    // 2. Click-free mode switch while engaged (ModeFilter -> ModeGate -> ModeCrush)
    xy.reset();
    xy.mode.store(Chaosillator::ModeFilter);
    xy.padX.store(0.30f);
    xy.padY.store(0.60f);
    xy.engaged.store(true);
    float prev = 0.0f, maxJump = 0.0f;
    for (int b = 0; b < 30; ++b)
    {
        if (b == 10) xy.mode.store(Chaosillator::ModeGate);
        if (b == 20) xy.mode.store(Chaosillator::ModeCrush);
        float L[128], R[128];
        for (int i = 0; i < 128; ++i) { L[i] = R[i] = 0.45f * static_cast<float>(std::sin(2.0 * M_PI * 220.0 * (b * 128 + i) / kSr)); }
        xy.processBlock(L, R, 128, 140.0f, b * 128.0 * 140.0 / 60.0 / kSr);
        for (int i = 0; i < 128; ++i)
        {
            if (b >= 2) maxJump = std::max(maxJump, std::abs(L[i] - prev));
            prev = L[i];
        }
    }
    std::printf("  Chaosillator live mode-switch maxJump=%.4f\n", maxJump);
    ok &= report(maxJump < 0.06f, "Chaosillator live mode switches are click-free (maxJump < 0.06)");
    return ok;
}

bool checkMasterChainP0()
{
    bool ok = true;
    // 1. BandIsolator: zero -inf dB phase-cancellation notch at 250 Hz during killHigh ramp
    {
        BandIsolator iso;
        iso.prepare(kSr);
        std::vector<float> bufL(4000), bufR(4000);
        for (int i = 0; i < 4000; ++i)
            bufL[static_cast<size_t>(i)] = bufR[static_cast<size_t>(i)] = static_cast<float>(std::sin(2.0 * Dsp::PI * 250.0 * i / kSr));
        iso.processBlock(bufL.data(), bufR.data(), 1500, false, false, false);
        iso.processBlock(bufL.data() + 1500, bufR.data() + 1500, 2500, false, false, true);
        double minRms = 1e9;
        for (int i = 1000; i + 176 <= 3500; i += 8)
        {
            double sq = 0.0;
            for (int k = 0; k < 176; ++k) sq += static_cast<double>(bufL[static_cast<size_t>(i + k)]) * bufL[static_cast<size_t>(i + k)];
            minRms = std::min(minRms, std::sqrt(sq / 176.0));
        }
        const double dipDb = 20.0 * std::log10(std::max(1.0e-12, minRms / 0.70710678));
        std::printf("  BandIsolator 250 Hz dip during killHigh ramp: %.2f dB\n", dipDb);
        ok &= report(dipDb > -0.5, "BandIsolator has zero phase-cancellation notch at 250 Hz during ramp");
    }

    // 2. GlueCompressor: true compression ratio (not 90% cancelled!) + 70 Hz SC HPF
    {
        GlueCompressor c;
        c.prepare(kSr);
        c.setAmount(1.0f);
        auto measureOutDb = [&](double ampDb) {
            c.prepare(kSr);
            c.setAmount(1.0f);
            const float a = static_cast<float>(std::pow(10.0, ampDb / 20.0));
            double sq = 0.0;
            const int n = 22050;
            for (int i = 0; i < n; ++i)
            {
                float L = a * static_cast<float>(std::sin(2.0 * Dsp::PI * 1000.0 * i / kSr)), R = L;
                c.process(L, R);
                if (i >= n / 2) sq += static_cast<double>(L) * L;
            }
            return 10.0 * std::log10(2.0 * sq / (n / 2));
        };
        const double outM12 = measureOutDb(-12.0);
        const double outM6  = measureOutDb(-6.0);
        const double deltaOut = outM6 - outM12; // 6 dB input step; at 4.6:1 should be ~1.3..2.5 dB
        auto measureScGr = [](double hz) {
            GlueCompressor g;
            g.prepare(kSr);
            g.setAmount(0.85f);
            for (int i = 0; i < 17640; ++i)
            {
                float L = 0.70f * static_cast<float>(std::sin(2.0 * Dsp::PI * hz * i / kSr)), R = L;
                g.process(L, R);
            }
            return g.getAppliedReductionDb();
        };
        const float gr45 = measureScGr(45.0);
        const float gr500 = measureScGr(500.0);
        std::printf("  GlueCompressor 6 dB step (-12->-6 dBFS): out delta=%.2f dB | 70 Hz SC HPF GR: 45Hz=%.2f dB, 500Hz=%.2f dB\n",
                    deltaOut, gr45, gr500);
        ok &= report(deltaOut < 3.0 && gr500 > gr45 + 1.5f,
                     "GlueCompressor delivers true bus compression and 70 Hz SC HPF rejects sub pumping");
    }

    // 3. PlateReverb parallel dry preservation + sparse MasterDelay Dub-Throw tail survival
    {
        auto renderKickPeak = [](float revMix) {
            auto owner = std::make_unique<OldSchoolBoxProcessor>();
            auto& p = *owner;
            p.prepareToPlay(kSr, 256);
            for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c) p.sequencer.setPattern(c, 0);
            p.sequencer.setPattern(0, 0x0001);
            setParam(p, ParamId::CHAOS_ENABLE, 0.0f);
            setParam(p, ParamId::CHAOS_B_ENABLE, 0.0f);
            setParam(p, ParamId::AUTO_ENABLE, 0.0f);
            setParam(p, ParamId::REVERB_MIX, revMix);
            p.currentBpm.store(130.0f);
            p.internalPlay.store(true);
            juce::AudioBuffer<float> buf(2, 256);
            juce::MidiBuffer midi;
            float pk = 0.0f;
            for (int b = 0; b < 16; ++b)
            {
                buf.clear(); midi.clear();
                p.processBlock(buf, midi);
                for (int i = 0; i < 256; ++i) pk = std::max(pk, std::abs(buf.getSample(0, i)));
            }
            return pk;
        };
        const float dryPk = renderKickPeak(0.0f);
        const float revPk = renderKickPeak(0.60f);
        std::printf("  PlateReverb parallel dry check: dryPk=%.4f rev0.6Pk=%.4f (ratio=%.3f)\n", dryPk, revPk, revPk / dryPk);
        ok &= report(revPk >= dryPk * 0.95f, "PlateReverb parallel send preserves 100% dry Kick punch");
    }
    {
        // Sparse MasterDelay Dub-Throw: hold for 40 ms on single snare hit (with DELAY_MIX=0, delay=300 ms)
        auto owner = std::make_unique<OldSchoolBoxProcessor>();
        auto& p = *owner;
        p.prepareToPlay(kSr, 128);
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
        {
            p.sequencer.setPattern(c, 0);
            p.sequencer.solo[static_cast<size_t>(c)].store(false);
        }
        p.sequencer.setPatternLength(1, 64);
        p.sequencer.setPattern(1, 0x0001);
        setParam(p, ParamId::CHAOS_ENABLE, 0.0f);
        setParam(p, ParamId::CHAOS_B_ENABLE, 0.0f);
        setParam(p, ParamId::AUTO_ENABLE, 0.0f);
        setParam(p, ParamId::DELAY_MIX, 0.0f);
        setParam(p, ParamId::DELAY_SYNC, 0.0f);
        setParam(p, ParamId::DELAY_TIME, 0.30f);
        p.currentBpm.store(130.0f);
        p.internalPlay.store(true);
        juce::AudioBuffer<float> buf(2, 128);
        juce::MidiBuffer midi;
        float echoPeak = 0.0f;
        for (int b = 0; b < 300; ++b)
        {
            p.dubThrowHeld.store(b < 15); // ~43 ms throw, released long before 300 ms echo!
            buf.clear(); midi.clear();
            p.processBlock(buf, midi);
            const double tSec = static_cast<double>(b * 128) / kSr;
            if (tSec >= 0.25 && tSec <= 0.50)
                for (int i = 0; i < 128; ++i) echoPeak = std::max(echoPeak, std::abs(buf.getSample(0, i)));
        }
        std::printf("  Sparse MasterDelay Dub-Throw echo peak (250-500 ms): %.4f\n", echoPeak);
        ok &= report(echoPeak > 0.03f, "MasterDelay sparse Dub-Throw preserves echo arriving after release");
    }
    {
        // SpiralFx sparse 2-beat throw tail survival
        SpiralFx sp;
        sp.prepare(kSr);
        sp.triggerThrow();
        float echoPeak = 0.0f;
        for (int b = 0; b < 400; ++b)
        {
            float inL[128] {}, inR[128] {}, outL[128] {}, outR[128] {}, duck[128];
            for (int i = 0; i < 128; ++i)
            {
                duck[i] = 1.0f;
                // Hit near end of 2-beat throw window (0.75 s @ 150 BPM -> 2 beats = 0.80 s)
                const int s = b * 128 + i;
                if (s >= 33000 && s < 33400)
                    inL[i] = inR[i] = 0.7f * static_cast<float>(std::sin(2.0 * M_PI * 900.0 * s / kSr));
            }
            sp.process(inL, inR, outL, outR, duck, 128, 150.0f, b * 128.0 * 150.0 / 60.0 / kSr, 0.5f);
            if (b * 128 >= 38000 && b * 128 <= 48000)
                for (int i = 0; i < 128; ++i) echoPeak = std::max(echoPeak, std::abs(outL[i]));
        }
        std::printf("  SpiralFx sparse late-throw echo peak: %.4f\n", echoPeak);
        ok &= report(echoPeak > 0.01f, "SpiralFx sparse throw survives silent gap until 3/16 echo");
    }
    return ok;
}

bool checkExportAndAuxParity()
{
    bool ok = true;
    // 1. DAW Aux Bus 1 latency alignment vs Main Out
    {
        auto owner = std::make_unique<OldSchoolBoxProcessor>();
        auto& p = *owner;
        p.enableAllBuses();
        p.prepareToPlay(kSr, 512);
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c) p.sequencer.setPattern(c, 0);
        p.sequencer.setPattern(0, 0x0001);
        setParam(p, ParamId::CHAOS_ENABLE, 0.0f);
        setParam(p, ParamId::CHAOS_B_ENABLE, 0.0f);
        setParam(p, ParamId::AUTO_ENABLE, 0.0f);
        p.currentBpm.store(130.0f);
        p.internalPlay.store(true);
        const int totCh = p.getTotalNumOutputChannels();
        juce::AudioBuffer<float> buf(totCh, 512);
        juce::MidiBuffer midi;
        buf.clear();
        p.processBlock(buf, midi);
        auto findOnset = [&](int ch) {
            for (int i = 0; i < 512; ++i)
                if (std::abs(buf.getSample(ch, i)) > 0.01f) return i;
            return -1;
        };
        const int mainOn = findOnset(0);
        const int auxOn  = (totCh >= 4) ? findOnset(2) : -1;
        std::printf("  DAW Multi-Out onset: Main=%d smp, Aux1(Kick)=%d smp (diff=%d)\n",
                    mainOn, auxOn, std::abs(mainOn - auxOn));
        ok &= report(mainOn > 0 && auxOn > 0 && std::abs(mainOn - auxOn) <= 4,
                     "DAW Aux Bus 1 is sample-aligned with Main Out (limiter latency compensated)");
    }

    // 2. exportMasterWav4Bars Beat-1 alignment (must not be shifted by 99-sample limiter latency)
    {
        auto owner = std::make_unique<OldSchoolBoxProcessor>();
        auto& p = *owner;
        p.prepareToPlay(kSr, 512);
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c) p.sequencer.setPattern(c, 0);
        p.sequencer.setPattern(0, 0x0001);
        setParam(p, ParamId::CHAOS_ENABLE, 0.0f);
        setParam(p, ParamId::CHAOS_B_ENABLE, 0.0f);
        setParam(p, ParamId::AUTO_ENABLE, 0.0f);
        p.currentBpm.store(130.0f);
        const auto wavFile = p.exportMasterWav4Bars(kSr);
        int wavOnset = -1;
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        if (auto r = std::unique_ptr<juce::AudioFormatReader>(fm.createReaderFor(wavFile)))
        {
            juce::AudioBuffer<float> b(2, 512);
            r->read(&b, 0, 512, 0, true, true);
            for (int i = 0; i < 512; ++i)
                if (std::abs(b.getSample(0, i)) > 0.02f) { wavOnset = i; break; }
        }
        wavFile.deleteFile();
        std::printf("  exportMasterWav4Bars Beat-1 Kick onset: sample %d (limit <= 25)\n", wavOnset);
        ok &= report(wavOnset >= 0 && wavOnset <= 25,
                     "exportMasterWav4Bars aligns Beat 1 to sample 0 (limiter latency compensated)");
    }

    // 3. exportMidi4Bars 303 octave parity (note offset 0 == MIDI 48 = C3)
    {
        Sequencer seq;
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
        {
            seq.setPattern(c, 0);
            seq.solo[static_cast<size_t>(c)].store(false);
        }
        seq.setStep(OsbBus::BASS1, 0, true);
        seq.setBassNoteOffset(0, 0, 0);
        seq.setBassOctUpPattern(0, 0);
        seq.setBassOctDownPattern(0, 0);
        const auto midFile = LoopExporter::exportMidi4Bars(seq, 130.0f, 0.0f);
        int foundNote = -1;
        if (auto stream = midFile.createInputStream())
        {
            juce::MidiFile mf;
            if (mf.readFrom(*stream) && mf.getNumTracks() > 0)
            {
                const auto* tr = mf.getTrack(0);
                for (int i = 0; i < tr->getNumEvents(); ++i)
                {
                    const auto& msg = tr->getEventPointer(i)->message;
                    if (msg.isNoteOn()) { foundNote = msg.getNoteNumber(); break; }
                }
            }
        }
        midFile.deleteFile();
        std::printf("  exportMidi4Bars BASS1 root MIDI note: %d (expected 48)\n", foundNote);
        ok &= report(foundNote == 48, "exportMidi4Bars exports 303 root at MIDI 48 (matches TransportSync)");
    }
    return ok;
}

bool checkPhase2MasterAndPumping()
{
    bool ok = true;

    // 1. SidechainDucker Hold (40 ms) + Curve shapes (Convex holds deeper than Exp/Lin at mid-release)
    {
        auto measureAtMs = [](int curve, float holdSec, double ms) {
            SidechainDucker sc;
            sc.prepare(kSr, 0.12f);
            sc.setHold(kSr, holdSec);
            sc.setCurve(curve);
            sc.trigger(0.85f);
            const int n = static_cast<int>(ms * 0.001 * kSr);
            float g = 1.0f;
            for (int i = 0; i < n; ++i) g = sc.tick();
            return g;
        };
        const float gHold30 = measureAtMs(0, 0.040f, 30.0);  // inside 40 ms hold -> must stay <= 0.17
        const float gExp120 = measureAtMs(0, 0.0f,  120.0);
        const float gCvx120 = measureAtMs(3, 0.0f,  120.0);  // convex stays more ducked than exp/lin at mid-release
        std::printf("  SidechainDucker: hold30ms=%.3f exp120ms=%.3f convex120ms=%.3f\n", gHold30, gExp120, gCvx120);
        ok &= report(gHold30 < 0.20f && gCvx120 < gExp120 - 0.10f,
                     "SidechainDucker 40 ms hold stays pinned and Convex curve pumps deeper than Exp");
    }

    // 2. SC_GHOST = false vs true when Kick is muted
    {
        auto measureMutedKickBassRms = [](bool ghostOn) {
            auto owner = std::make_unique<OldSchoolBoxProcessor>();
            auto& p = *owner;
            for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
            {
                p.sequencer.setPattern(c, 0);
                p.sequencer.solo[static_cast<size_t>(c)].store(false);
            }
            p.sequencer.setPattern(OsbBus::KICK,  0x0001);
            p.sequencer.setPattern(OsbBus::BASS1, 0x0001);
            p.sequencer.mute[OsbBus::KICK].store(true);
            setParam(p, ParamId::SC_BASS1, 0.95f);
            setParam(p, ParamId::SC_BASS1_LOWBAND, 0.0f); // full-band so duck is crystal clear
            setParam(p, ParamId::SC_HOLD, 0.030f);        // 30 ms hold
            setParam(p, ParamId::SC_GHOST, ghostOn ? 1.0f : 0.0f);
            setParam(p, ParamId::CHAOS_ENABLE, 0.0f);
            setParam(p, ParamId::CHAOS_B_ENABLE, 0.0f);
            p.prepareToPlay(kSr, 256);
            p.currentBpm.store(130.0f);
            p.internalPlay.store(true);
            juce::AudioBuffer<float> buf(2, 256);
            juce::MidiBuffer midi;
            double sq = 0.0;
            int cnt = 0;
            for (int b = 0; b < 8; ++b)
            {
                buf.clear(); midi.clear();
                p.processBlock(buf, midi);
                if (b >= 1 && b <= 5) // 6..35 ms: inside 30 ms hold window
                    for (int i = 0; i < 256; ++i) { const float v = buf.getSample(0, i); sq += v * v; ++cnt; }
            }
            return static_cast<float>(std::sqrt(sq / std::max(1, cnt)));
        };
        const float rmsGhostOn  = measureMutedKickBassRms(true);
        const float rmsGhostOff = measureMutedKickBassRms(false);
        std::printf("  SC_GHOST muted-kick BASS1 RMS (6-35ms): ghostOn=%.4f ghostOff=%.4f\n", rmsGhostOn, rmsGhostOff);
        ok &= report(rmsGhostOff > rmsGhostOn * 3.0f, "SC_GHOST=false stops ducking when Kick is muted");
    }

    // 3. MasterClipper bit-transparent at 0 + shaves peaks cleanly at 1.0
    {
        MasterClipper cl;
        cl.prepare(kSr);
        float L = 0.42f, R = -0.37f;
        cl.process(L, R, 0.0f);
        const bool bitTrans = (L == 0.42f && R == -0.37f);
        float peakOut = 0.0f;
        for (int i = 0; i < 4096; ++i)
        {
            float sL = 1.4f * static_cast<float>(std::sin(2.0 * M_PI * 100.0 * i / kSr));
            float sR = sL;
            cl.process(sL, sR, 1.0f);
            if (i > 128) peakOut = std::max(peakOut, std::abs(sL));
        }
        std::printf("  MasterClipper: bitTrans=%d peakOut(1.4 in)=%.4f act=%.3f\n", (int)bitTrans, peakOut, cl.getActivity());
        ok &= report(bitTrans && peakOut < 0.95f && peakOut > 0.75f && cl.getActivity() > 0.1f,
                     "MasterClipper is bit-transparent at 0 and shaves peaks smoothly at 1.0");
    }

    // 4. MasterLimiter latency-preserving bypass (onset delta <= 1 sample)
    {
        auto findImpulseDelay = [](bool bypass) {
            MasterLimiter lim;
            lim.prepare(kSr);
            lim.setBypass(bypass);
            // Settle bypass ramp
            for (int i = 0; i < 512; ++i) { float a = 0.0f, b = 0.0f; lim.process(a, b); }
            int peakIdx = -1;
            float best = 0.0f;
            for (int i = 0; i < 256; ++i)
            {
                float a = (i == 0) ? 0.5f : 0.0f;
                float b = a;
                lim.process(a, b);
                if (std::abs(a) > best) { best = std::abs(a); peakIdx = i; }
            }
            return peakIdx;
        };
        const int dOn  = findImpulseDelay(false);
        const int dOff = findImpulseDelay(true);
        std::printf("  MasterLimiter latency: ON=%d smp OFF=%d smp (diff=%d)\n", dOn, dOff, std::abs(dOn - dOff));
        ok &= report(dOn > 20 && std::abs(dOn - dOff) <= 1, "MasterLimiter bypass preserves exact lookahead latency");
    }

    // 5. Master Header Controls: MONO_CHECK, DIM (-18 dB), FX_BYPASS, PANIC
    {
        auto owner = std::make_unique<OldSchoolBoxProcessor>();
        auto& p = *owner;
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
        {
            p.sequencer.setPattern(c, 0);
            p.sequencer.solo[static_cast<size_t>(c)].store(false);
        }
        p.sequencer.setPattern(OsbBus::SNARE, 0x0001);
        p.sequencer.setPatternLength(OsbBus::SNARE, 64);
        setParam(p, ParamId::pan(OsbBus::SNARE), 0.0f); // hard LEFT
        setParam(p, ParamId::MASTER_MONO_CHECK, 1.0f);
        p.prepareToPlay(kSr, 256);
        p.currentBpm.store(130.0f);
        p.internalPlay.store(true);
        juce::AudioBuffer<float> buf(2, 256);
        juce::MidiBuffer midi;
        float maxDiff = 0.0f, monoPk = 0.0f;
        for (int b = 0; b < 10; ++b)
        {
            buf.clear(); midi.clear();
            p.processBlock(buf, midi);
            for (int i = 0; i < 256; ++i)
            {
                monoPk  = std::max(monoPk, std::abs(buf.getSample(0, i)));
                maxDiff = std::max(maxDiff, std::abs(buf.getSample(0, i) - buf.getSample(1, i)));
            }
        }
        std::printf("  MASTER_MONO_CHECK on hard-left Snare: peak=%.4f max|L-R|=%.6f\n", monoPk, maxDiff);
        ok &= report(monoPk > 0.05f && maxDiff < 1.0e-5f, "MASTER_MONO_CHECK collapses full stereo bus cleanly to mono");

        // DIM -18 dB check
        auto measureDimPeak = [](bool dimOn) {
            auto o = std::make_unique<OldSchoolBoxProcessor>();
            auto& pr = *o;
            for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c) pr.sequencer.setPattern(c, 0);
            pr.sequencer.setPattern(0, 0x0001);
            setParam(pr, ParamId::MASTER_DIM, dimOn ? 1.0f : 0.0f);
            pr.prepareToPlay(kSr, 256);
            pr.currentBpm.store(130.0f);
            pr.internalPlay.store(true);
            juce::AudioBuffer<float> bf(2, 256);
            juce::MidiBuffer md;
            float pk = 0.0f;
            for (int b = 0; b < 8; ++b)
            {
                bf.clear(); md.clear();
                pr.processBlock(bf, md);
                for (int i = 0; i < 256; ++i) pk = std::max(pk, std::abs(bf.getSample(0, i)));
            }
            return pk;
        };
        const float normPk = measureDimPeak(false);
        const float dimPk  = measureDimPeak(true);
        const double dimDb = 20.0 * std::log10(std::max(1.0e-6f, dimPk) / std::max(1.0e-6f, normPk));
        std::printf("  MASTER_DIM attenuation: %.2f dB (expected -18.0 dB)\n", dimDb);
        ok &= report(std::abs(dimDb + 18.0) < 0.4, "MASTER_DIM attenuates output by -18.0 dB");

        // PANIC kills active reverb/delay tail immediately (test on finished SNARE so only reverb rings)
        auto o2 = std::make_unique<OldSchoolBoxProcessor>();
        auto& pr2 = *o2;
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
        {
            pr2.sequencer.setPattern(c, 0);
            pr2.sequencer.solo[static_cast<size_t>(c)].store(false);
        }
        pr2.sequencer.setPattern(OsbBus::SNARE, 0x0001);
        pr2.sequencer.setPatternLength(OsbBus::SNARE, 64);
        setParam(pr2, ParamId::REVERB_MIX, 0.90f);
        setParam(pr2, ParamId::REVERB_SIZE, 0.95f);
        pr2.prepareToPlay(kSr, 256);
        pr2.currentBpm.store(130.0f);
        pr2.internalPlay.store(true);
        juce::AudioBuffer<float> bf2(2, 256);
        juce::MidiBuffer md2;
        for (int b = 0; b < 80; ++b) { bf2.clear(); md2.clear(); pr2.processBlock(bf2, md2); } // 0.46 s: snare finished, reverb ringing
        pr2.internalPlay.store(false);
        pr2.sequencer.setPattern(OsbBus::SNARE, 0);
        float prePanicPk = 0.0f;
        for (int b = 0; b < 4; ++b)
        {
            bf2.clear(); md2.clear(); pr2.processBlock(bf2, md2);
            for (int i = 0; i < 256; ++i) prePanicPk = std::max(prePanicPk, std::abs(bf2.getSample(0, i)));
        }
        pr2.requestPanic();
        for (int b = 0; b < 4; ++b) { bf2.clear(); md2.clear(); pr2.processBlock(bf2, md2); } // flush lookahead + 8 Hz DC blocker (~23 ms)
        float postPanicPk = 0.0f;
        for (int b = 0; b < 4; ++b)
        {
            bf2.clear(); md2.clear(); pr2.processBlock(bf2, md2);
            for (int i = 0; i < 256; ++i) postPanicPk = std::max(postPanicPk, std::abs(bf2.getSample(0, i)));
        }
        std::printf("  MASTER PANIC reverb tail: pre=%.4f post=%.6f\n", prePanicPk, postPanicPk);
        ok &= report(prePanicPk > 0.01f && postPanicPk < 0.001f, "MASTER PANIC kills active reverb/delay tails immediately");

        // MASTER_FX_BYPASS check: heavy Drive+Verb+Delay bypassed matches dry signal within 0.01 RMS and keeps latency
        auto renderMasterFxCase = [](bool fxOn, bool bypassOn) {
            auto o = std::make_unique<OldSchoolBoxProcessor>();
            auto& pr = *o;
            for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
            {
                pr.sequencer.setPattern(c, 0);
                pr.sequencer.solo[static_cast<size_t>(c)].store(false);
            }
            pr.sequencer.setPattern(OsbBus::SNARE, 0x0001);
            pr.sequencer.setPatternLength(OsbBus::SNARE, 64);
            setParam(pr, ParamId::MASTER_DRIVE, fxOn ? 1.0f : 0.0f);
            setParam(pr, ParamId::REVERB_MIX,   fxOn ? 0.85f : 0.0f);
            setParam(pr, ParamId::DELAY_MIX,    fxOn ? 0.65f : 0.0f);
            setParam(pr, ParamId::MASTER_CLIP,  fxOn ? 0.80f : 0.0f);
            setParam(pr, ParamId::MONO_SUB,     0.0f);
            setParam(pr, ParamId::MASTER_FX_BYPASS, bypassOn ? 1.0f : 0.0f);
            pr.prepareToPlay(kSr, 256);
            pr.currentBpm.store(130.0f);
            pr.internalPlay.store(true);
            juce::AudioBuffer<float> bf(2, 256);
            juce::MidiBuffer md;
            std::vector<float> out;
            out.reserve(256 * 24);
            for (int b = 0; b < 24; ++b)
            {
                bf.clear(); md.clear();
                pr.processBlock(bf, md);
                for (int i = 0; i < 256; ++i) out.push_back(bf.getSample(0, i));
            }
            return out;
        };
        const auto dryRef   = renderMasterFxCase(false, false);
        const auto fxWet    = renderMasterFxCase(true,  false);
        const auto fxBypass = renderMasterFxCase(true,  true);
        double dWetSq = 0.0, dBypSq = 0.0, refSq = 0.0;
        for (size_t i = 0; i < dryRef.size(); ++i)
        {
            const double dw = static_cast<double>(fxWet[i]) - dryRef[i];
            const double db = static_cast<double>(fxBypass[i]) - dryRef[i];
            dWetSq += dw * dw;
            dBypSq += db * db;
            refSq  += static_cast<double>(dryRef[i]) * dryRef[i];
        }
        const double wetRel = std::sqrt(dWetSq / std::max(1.0e-12, refSq));
        const double bypRel = std::sqrt(dBypSq / std::max(1.0e-12, refSq));
        std::printf("  MASTER_FX_BYPASS: wetRelDiff=%.3f bypassRelDiff=%.5f\n", wetRel, bypRel);
        ok &= report(wetRel > 0.25 && bypRel < 0.02,
                     "MASTER_FX_BYPASS cleanly bypasses Drive/Verb/Delay/Clipper with matched latency");
    }

    // 6. OutputAnalyzer: LUFS-M, LUFS-I, low-end <120 Hz phase correlation & kickScope
    {
        OutputAnalyzer an;
        an.prepare(kSr);
        an.notifyKickTrigger();
        // Feed 0.6 s of 80 Hz out-of-phase sub (L = +sin, R = -sin)
        for (int i = 0; i < static_cast<int>(0.6 * kSr); ++i)
        {
            const float s = 0.5f * static_cast<float>(std::sin(2.0 * M_PI * 80.0 * i / kSr));
            an.process(s, -s);
        }
        an.publish();
        const float lowCorrNeg = an.getLowPhaseCorr();
        const float lufsM = an.getMomentaryLufs();
        const float lufsI = an.getIntegratedLufs();
        const bool kScope = an.hasKickScope();
        std::printf("  OutputAnalyzer Phase 2: lowCorr(80Hz inv)=%.3f LUFS-M=%.1f LUFS-I=%.1f kickScope=%d\n",
                    lowCorrNeg, lufsM, lufsI, (int)kScope);
        ok &= report(lowCorrNeg < -0.85f && lufsM > -20.0f && lufsI > -20.0f && kScope,
                     "OutputAnalyzer tracks <120 Hz phase correlation, LUFS-M, LUFS-I and kick-synced scope");
    }

    return ok;
}

bool checkPhase3SamplersAndChaosillator()
{
    bool ok = true;

    // 1. ChaosSampleBus Clean Full-Range bypass preserves 120 Hz sub energy (> +15 dB vs carved)
    {
        const auto tmpSub = createCleanTempWav("osb_p3_sub120.wav");
        {
            juce::AudioBuffer<float> buf(2, 4410);
            for (int i = 0; i < 4410; ++i)
            {
                const float s = 0.7f * static_cast<float>(std::sin(2.0 * M_PI * 120.0 * i / kSr));
                buf.setSample(0, i, s);
                buf.setSample(1, i, s);
            }
            juce::WavAudioFormat wav;
            if (auto s = std::unique_ptr<juce::OutputStream>(tmpSub.createOutputStream()))
            {
                const auto opts = juce::AudioFormatWriterOptions{}.withSampleRate(kSr).withNumChannels(2).withBitsPerSample(24);
                if (auto w = wav.createWriterFor(s, opts)) w->writeFromAudioSampleBuffer(buf, 0, 4410);
            }
        }
        auto runSub = [&](bool clean) {
            ChaosSampleBus bus;
            bus.prepare(kSr);
            bus.loadPadCustomFile(0, tmpSub);
            bus.pads[0].gain.store(1.0f);
            bus.triggerPad(0);
            bus.consumeManualTrigger(0);
            double sq = 0.0;
            for (int i = 0; i < 3000; ++i)
            {
                float L = 0.0f, R = 0.0f;
                bus.process(L, R, 0.45f, 1.0f, 1.0f, 0.35f, false, clean);
                if (i >= 500) sq += static_cast<double>(L) * L;
            }
            return std::sqrt(sq / 2500.0);
        };
        const double rmsCarved = runSub(false);
        const double rmsClean  = runSub(true);
        tmpSub.deleteFile();
        const double gainDb = 20.0 * std::log10(std::max(1.0e-9, rmsClean) / std::max(1.0e-9, rmsCarved));
        std::printf("  Sampler Clean vs Carved @ 120 Hz: carved=%.4f clean=%.4f (+%.1f dB)\n", rmsCarved, rmsClean, gainDb);
        ok &= report(gainDb > 12.0 && rmsClean > 0.20, "Sampler Clean full-range mode bypasses 400 Hz HPF + megaphone BP");
    }

    // 2. Choke Group + End Trim
    {
        ChaosSampleBus bus;
        bus.prepare(kSr);
        bus.pads[0].bankIdx.store(1);
        bus.pads[1].bankIdx.store(2);
        bus.pads[0].chokeGroup.store(1);
        bus.pads[1].chokeGroup.store(1);
        bus.pads[0].loopEnabled.store(true);
        bus.triggerPad(0);
        bus.consumeManualTrigger(0);
        for (int i = 0; i < 400; ++i) { float L = 0.0f, R = 0.0f; bus.process(L, R, 0.0f, 1.0f, 1.0f, 0.35f, false); }
        const bool p0Before = bus.isPadPlaying(0);
        bus.triggerPad(1);
        bus.consumeManualTrigger(1);
        for (int i = 0; i < 32; ++i) { float L = 0.0f, R = 0.0f; bus.process(L, R, 0.0f, 1.0f, 1.0f, 0.35f, false); }
        const bool p0After = bus.isPadPlaying(0);
        const bool p1After = bus.isPadPlaying(1);
        std::printf("  Sampler Choke Group A: p0Before=%d p0After=%d p1After=%d\n", (int)p0Before, (int)p0After, (int)p1After);
        ok &= report(p0Before && !p0After && p1After, "Sampler Choke Group silences other pads in same group");

        // End trim: pad finishes far earlier when sliceEnd = 0.20
        ChaosSampleBus busTrim;
        busTrim.prepare(kSr);
        busTrim.pads[0].bankIdx.store(6); // TRAIN_HRN (0.55 s = ~24255 smp)
        busTrim.pads[0].sliceEnd.store(0.20f);
        busTrim.triggerPad(0);
        busTrim.consumeManualTrigger(0);
        int aliveSamples = 0;
        for (int i = 0; i < 20000; ++i)
        {
            float L = 0.0f, R = 0.0f;
            busTrim.process(L, R, 0.0f, 1.0f, 1.0f, 0.35f, false);
            if (busTrim.isPadPlaying(0)) aliveSamples = i;
        }
        std::printf("  Sampler End Trim (0.20 of 0.55s): finished at %d smp (expected ~4850)\n", aliveSamples);
        ok &= report(aliveSamples > 2500 && aliveSamples < 6500, "Sampler Pad sliceEnd trims playback duration accurately");
    }

    // 3. Sampler Aux Multi-Out Bus 9 (SamplerA) latency alignment + Sampler Solo isolation
    {
        auto owner = std::make_unique<OldSchoolBoxProcessor>();
        auto& p = *owner;
        p.enableAllBuses();
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
        {
            p.sequencer.setPattern(c, 0);
            p.sequencer.solo[static_cast<size_t>(c)].store(false);
        }
        p.sequencer.setPattern(0, 0x0001); // Kick active
        p.samplerSolo[0].store(true);      // Solo Sampler A -> must silence Kick!
        p.prepareToPlay(kSr, 512);
        p.chaosBus.pads[0].bankIdx.store(1);
        p.chaosBus.triggerPad(0);
        p.currentBpm.store(130.0f);
        p.internalPlay.store(true);
        const int totCh = p.getTotalNumOutputChannels(); // 2 (main) + 10*2 (aux 1..10) = 22
        juce::AudioBuffer<float> buf(totCh, 512);
        juce::MidiBuffer midi;
        buf.clear();
        p.processBlock(buf, midi);
        auto findOnset = [&](int ch) {
            for (int i = 0; i < 512; ++i)
                if (std::abs(buf.getSample(ch, i)) > 0.005f) return i;
            return -1;
        };
        const int mainOn = findOnset(0);
        const int kickAuxOn = (totCh >= 4) ? findOnset(2) : -1;
        const int smpAAuxOn = (totCh >= 20) ? findOnset(18) : -1; // bus 9 = ch 18,19
        std::printf("  SamplerA Aux9 & Solo: totCh=%d mainOn=%d kickAuxOn=%d smpAAuxOn=%d\n",
                    totCh, mainOn, kickAuxOn, smpAAuxOn);
        ok &= report(totCh >= 22 && mainOn > 50 && smpAAuxOn > 50 && std::abs(mainOn - smpAAuxOn) <= 12 && kickAuxOn < 0,
                     "SamplerA Aux Bus 9 aligns with Main Out and Sampler Solo silences drums");
    }

    // 4. Chaosillator APVTS automation + independent TargetSamplerA vs TargetSamplerB + XML round-trip
    {
        auto oA = std::make_unique<OldSchoolBoxProcessor>();
        auto& pA = *oA;
        pA.chaosBus.pads[0].sliceEnd.store(0.42f);
        pA.chaosBus.pads[0].chokeGroup.store(2);
        pA.chaosBus.loopMode.store(1);
        pA.samplerMute[1].store(true);
        juce::MemoryBlock state;
        pA.getStateInformation(state);

        auto oB = std::make_unique<OldSchoolBoxProcessor>();
        auto& pB = *oB;
        pB.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        const bool xmlOk = std::abs(pB.chaosBus.pads[0].sliceEnd.load() - 0.42f) < 0.01f
                        && pB.chaosBus.pads[0].chokeGroup.load() == 2
                        && pB.chaosBus.loopMode.load() == 1
                        && pB.samplerMute[1].load() == true;

        // Verify APVTS XY_TARGET = TargetSamplerA routes Sampler A only (not Sampler B)
        setParam(pB, ParamId::XY_TARGET, static_cast<float>(Chaosillator::TargetSamplerA));
        setParam(pB, ParamId::XY_HOLD, 1.0f);
        pB.prepareToPlay(kSr, 128);
        juce::AudioBuffer<float> bf(2, 128);
        juce::MidiBuffer md;
        bf.clear();
        pB.processBlock(bf, md);
        const bool xyOk = pB.chaosillator.matchesSamplerA() && !pB.chaosillator.matchesSamplerB()
                       && pB.chaosillator.hold.load();
        std::printf("  Phase 3 XML round-trip=%d, Chaosillator APVTS TargetSamplerA split=%d\n", (int)xmlOk, (int)xyOk);
        ok &= report(xmlOk && xyOk, "Phase 3 Sampler state XML persists trim/choke/mute and Chaosillator APVTS splits SMPL A/B");
    }

    return ok;
}

bool checkPhase4SlotOneShotFx()
{
    bool ok = true;

    // 1. Click-free 5 ms live hot-swap between FX algorithms on active audio
    {
        SlotOneShotFx sfx;
        sfx.prepare(kSr);
        sfx.config[0].type.store(SlotOneShotFx::AcidChorus);
        sfx.config[0].mode.store(SlotOneShotFx::Latch);
        float prev = 0.0f, maxJump = 0.0f;
        for (int i = 0; i < 6000; ++i)
        {
            if (i == 2000) sfx.config[0].type.store(SlotOneShotFx::FormantCarve);
            if (i == 4000) sfx.config[0].type.store(SlotOneShotFx::TransientPunch);
            float L = 0.45f * static_cast<float>(std::sin(2.0 * M_PI * 220.0 * i / kSr));
            float R = L;
            sfx.processSample(0, L, R, 140.0f, 0);
            if (i > 400) maxJump = std::max(maxJump, std::abs(L - prev));
            prev = L;
        }
        std::printf("  SlotOneShotFx live hot-swap maxJump=%.4f (limit < 0.08)\n", maxJump);
        ok &= report(maxJump < 0.08f, "SlotOneShotFx hot-swaps algorithms live without clicks");
    }

    // 2. Elektron-style Step-Lock DubThrow fires ONLY on locked steps & rings tail past voice end
    {
        auto renderSnareWithLock = [](bool locked) {
            auto owner = std::make_unique<OldSchoolBoxProcessor>();
            auto& p = *owner;
            for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
            {
                p.sequencer.setPattern(c, 0);
                p.sequencer.solo[static_cast<size_t>(c)].store(false);
            }
            p.sequencer.setPatternLength(OsbBus::SNARE, 64);
            p.sequencer.setPattern(OsbBus::SNARE, 0x0001);
            p.sequencer.setFxLock(OsbBus::SNARE, 0, locked);
            p.slotFx.config[OsbBus::SNARE].type.store(SlotOneShotFx::DubThrow);
            p.slotFx.config[OsbBus::SNARE].mode.store(SlotOneShotFx::StepLock);
            p.prepareToPlay(kSr, 128);
            p.currentBpm.store(130.0f); // 3/16 delay = 346 ms
            p.internalPlay.store(true);
            juce::AudioBuffer<float> buf(2, 128);
            juce::MidiBuffer midi;
            float echoPeak = 0.0f;
            for (int b = 0; b < 220; ++b)
            {
                buf.clear(); midi.clear();
                p.processBlock(buf, midi);
                const double tSec = static_cast<double>(b * 128) / kSr;
                if (tSec >= 0.32 && tSec <= 0.45) // 3/16 echo window after snare has ended (~170 ms)
                    for (int i = 0; i < 128; ++i) echoPeak = std::max(echoPeak, std::abs(buf.getSample(0, i)));
            }
            return echoPeak;
        };
        const float pkUnlocked = renderSnareWithLock(false);
        const float pkLocked   = renderSnareWithLock(true);
        std::printf("  Step-Lock DubThrow 3/16 echo: unlocked=%.5f locked=%.4f\n", pkUnlocked, pkLocked);
        ok &= report(pkLocked > 0.03f && pkUnlocked < 0.005f,
                     "Step-Lock DubThrow fires only on locked step and preserves echo tail");
    }

    // 3. Sampler A (slot 8) assignable DubThrow FX rings past pad end + XML round-trip for 10 slots
    {
        auto oA = std::make_unique<OldSchoolBoxProcessor>();
        auto& pA = *oA;
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
        {
            pA.sequencer.setPattern(c, 0);
            pA.sequencer.solo[static_cast<size_t>(c)].store(false);
        }
        pA.slotFx.config[8].type.store(SlotOneShotFx::DubThrow);
        pA.slotFx.config[8].mode.store(SlotOneShotFx::Latch);
        pA.sequencer.setFxLockPattern(OsbBus::SNARE, 0x00001001ULL);
        pA.prepareToPlay(kSr, 256);
        pA.chaosBus.pads[0].bankIdx.store(5); // LASER_8B (0.24 s)
        pA.chaosBus.pads[0].sliceEnd.store(0.35f); // ~85 ms short hit
        pA.chaosBus.triggerPad(0);
        pA.currentBpm.store(140.0f); // 3/16 = 321 ms
        juce::AudioBuffer<float> buf(2, 256);
        juce::MidiBuffer midi;
        float smpEchoPk = 0.0f;
        for (int b = 0; b < 90; ++b)
        {
            buf.clear(); midi.clear();
            pA.processBlock(buf, midi);
            const double tSec = static_cast<double>(b * 256) / kSr;
            if (tSec >= 0.30 && tSec <= 0.42)
                for (int i = 0; i < 256; ++i) smpEchoPk = std::max(smpEchoPk, std::abs(buf.getSample(0, i)));
        }
        // XML round-trip of 10-slot SlotOneShotFx + 64-bit fxLockMask
        juce::MemoryBlock state;
        pA.getStateInformation(state);
        auto oB = std::make_unique<OldSchoolBoxProcessor>();
        auto& pB = *oB;
        pB.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        const bool xmlOk = (pB.slotFx.config[8].type.load() == SlotOneShotFx::DubThrow)
                        && (pB.slotFx.config[8].mode.load() == SlotOneShotFx::Latch)
                        && (pB.sequencer.getFxLockPattern(OsbBus::SNARE) == 0x00001001ULL);
        std::printf("  Sampler A (slot 8) DubThrow echo=%.4f, XML round-trip=%d\n", smpEchoPk, (int)xmlOk);
        ok &= report(smpEchoPk > 0.015f && xmlOk,
                     "Sampler A slot-8 assignable FX rings echoes past pad end and persists in XML");
    }

    // 4. BeatRepeat + TapeStop + CombResonator finite & active transform
    {
        SlotOneShotFx sfx;
        sfx.prepare(kSr);
        sfx.config[1].type.store(SlotOneShotFx::BeatRepeat);
        sfx.config[1].mode.store(SlotOneShotFx::StepLock);
        sfx.triggerOneShot(1, 12000);
        sfx.config[2].type.store(SlotOneShotFx::TapeStop);
        sfx.config[2].mode.store(SlotOneShotFx::StepLock);
        sfx.triggerOneShot(2, 12000);
        sfx.config[3].type.store(SlotOneShotFx::CombResonator);
        sfx.config[3].mode.store(SlotOneShotFx::Latch);
        bool allFinite = true;
        float diffRep = 0.0f, tapeEndPk = 0.0f, combPk = 0.0f;
        for (int i = 0; i < 11500; ++i)
        {
            const float raw = 0.5f * static_cast<float>(std::sin(2.0 * M_PI * (300.0 + i * 0.05) * i / kSr));
            float l1 = raw, r1 = raw; sfx.processSample(1, l1, r1, 140.0f, 0);
            float l2 = raw, r2 = raw; sfx.processSample(2, l2, r2, 140.0f, 0);
            float l3 = (i < 500) ? raw : 0.0f, r3 = l3; sfx.processSample(3, l3, r3, 140.0f, 0);
            if (!std::isfinite(l1) || !std::isfinite(l2) || !std::isfinite(l3)) allFinite = false;
            if (i > 5000 && i < 8000) diffRep = std::max(diffRep, std::abs(l1 - raw));
            if (i > 9500) tapeEndPk = std::max(tapeEndPk, std::abs(l2));
            if (i > 1200 && i < 3000) combPk = std::max(combPk, std::abs(l3));
        }
        std::printf("  BeatRepeat diff=%.3f TapeStop endPk=%.4f CombResonator tailPk=%.4f finite=%d\n",
                    diffRep, tapeEndPk, combPk, (int)allFinite);
        ok &= report(allFinite && diffRep > 0.1f && tapeEndPk < 0.02f && combPk > 0.02f,
                     "BeatRepeat, TapeStop and CombResonator process cleanly with zero NaN/Inf");
    }

    return ok;
}

bool checkPhase5AuditClosure()
{
    std::printf("\n[Phase 5: Final Audit Closure — Pre-Fader, Pre-Delay, Antialias, Choke, Scenes & Blind Spots]\n");
    bool ok = true;

    // 1. BassVoice FirDecimator fc = 19.2 kHz passband & stopband attenuation at 4x 44.1 kHz
    {
        auto measureGainDb = [](double hz) {
            FirDecimator dec;
            const double osRate = kSr * 4.0;
            dec.prepare(osRate);
            double sq = 0.0;
            int cnt = 0;
            for (int n = 0; n < 1024; ++n)
            {
                for (int s = 0; s < 4; ++s)
                {
                    const double t = static_cast<double>(n * 4 + s) / osRate;
                    dec.push(static_cast<float>(std::sin(2.0 * M_PI * hz * t)));
                }
                const float y = dec.output();
                if (n >= 128) { sq += static_cast<double>(y) * y; ++cnt; }
            }
            const double rmsOut = std::sqrt(sq / std::max(1, cnt));
            const double rmsIn  = 1.0 / std::sqrt(2.0);
            return 20.0 * std::log10(std::max(1.0e-9, rmsOut) / rmsIn);
        };
        const double g10k   = measureGainDb(10000.0);
        const double g22p5k = measureGainDb(22500.0);
        const double g25k   = measureGainDb(25000.0);
        std::printf("  FirDecimator @44.1k(4x): 10kHz=%.2f dB, 22.5kHz=%.1f dB, 25kHz=%.1f dB\n", g10k, g22p5k, g25k);
        ok &= report(std::abs(g10k) < 0.15 && g22p5k < -25.0 && g25k < -65.0,
                     "FirDecimator fc=19.2 kHz keeps 10 kHz flat and crushes Nyquist foldback");
    }

    // 2. HatsVoice open/closed choke click-free decay
    {
        HatsVoice h;
        h.prepare(kSr);
        h.setParams({ 0.45f, 0.75f, 0.50f });
        h.trigger(1.0f);
        float prev = 0.0f;
        for (int i = 0; i < 882; ++i) prev = h.tick(); // 20 ms into open hat
        h.choke();
        float maxJump = 0.0f, tailAt20ms = 0.0f;
        for (int i = 0; i < 882; ++i)
        {
            const float cur = h.tick();
            maxJump = std::max(maxJump, std::abs(cur - prev));
            prev = cur;
            if (i > 750) tailAt20ms = std::max(tailAt20ms, std::abs(cur));
        }
        std::printf("  HatsVoice::choke(): maxJump=%.4f tail@20ms=%.6f active=%d\n", maxJump, tailAt20ms, (int)h.isActive());
        ok &= report(maxJump < 0.08f && tailAt20ms < 1.0e-4f && !h.isActive(),
                     "HatsVoice choke silences open ring cleanly without step click");
    }

    // 3. Pre-fader mono ChannelInsertFx: Kick FX1 Over-Clip harmonic shape is level-invariant across VOL fader
    {
        auto renderKickStrip = [](float volVal) {
            auto owner = std::make_unique<OldSchoolBoxProcessor>();
            auto& p = *owner;
            for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
            {
                p.sequencer.setPattern(c, 0);
                p.sequencer.solo[static_cast<size_t>(c)].store(false);
            }
            p.sequencer.setPattern(0, 0x0001);
            p.sequencer.setPatternLength(0, 64);
            setParam(p, ParamId::vol(0), volVal);
            setParam(p, ParamId::MASTER_LIM_ON, 0.0f); // disable limiter so we inspect raw linear scaling
            setParam(p, ParamId::MONO_SUB, 0.0f);
            p.channelFx.setEnabled(0, 0, true); // Kick FX1 Over-Clip
            p.prepareToPlay(kSr, 256);
            p.currentBpm.store(130.0f);
            p.internalPlay.store(true);
            juce::AudioBuffer<float> buf(2, 256);
            juce::MidiBuffer midi;
            std::vector<float> out;
            out.reserve(256 * 12);
            for (int b = 0; b < 12; ++b)
            {
                buf.clear(); midi.clear();
                p.processBlock(buf, midi);
                for (int i = 0; i < 256; ++i) out.push_back(buf.getSample(0, i));
            }
            return out;
        };
        const auto vHi = renderKickStrip(0.80f);
        const auto vLo = renderKickStrip(0.20f); // exactly 0.25x fader
        double diffSq = 0.0, refSq = 0.0;
        for (size_t i = 0; i < vHi.size(); ++i)
        {
            const double d = static_cast<double>(vHi[i]) - static_cast<double>(vLo[i]) * 4.0;
            diffSq += d * d;
            refSq  += static_cast<double>(vHi[i]) * vHi[i];
        }
        const double relErr = std::sqrt(diffSq / std::max(1.0e-12, refSq));
        std::printf("  Pre-fader Kick FX1 Over-Clip vol(0.80 vs 0.20*4) relErr=%.5f\n", relErr);
        ok &= report(refSq > 1.0 && relErr < 0.01,
                     "Pre-fader mono ChannelInsertFx drive is level-invariant across VOL fader");
    }

    // 4. PlateReverb 18 ms pre-delay
    {
        PlateReverb rev;
        rev.prepare(kSr);
        rev.setParams(0.65f, 0.30f);
        float earlyPk = 0.0f, latePk = 0.0f;
        const int n15ms = static_cast<int>(0.015 * kSr);
        const int n60ms = static_cast<int>(0.060 * kSr);
        for (int i = 0; i < n60ms; ++i)
        {
            const float imp = (i == 0) ? 1.0f : 0.0f;
            float wL = 0.0f, wR = 0.0f;
            rev.process(imp, imp, wL, wR);
            const float a = std::max(std::abs(wL), std::abs(wR));
            if (i < n15ms) earlyPk = std::max(earlyPk, a);
            else           latePk  = std::max(latePk, a);
        }
        std::printf("  PlateReverb 18ms pre-delay: early(0..15ms)=%.6f late(15..60ms)=%.4f\n", earlyPk, latePk);
        ok &= report(earlyPk < 1.0e-5f && latePk > 0.02f,
                     "PlateReverb enforces clean 18 ms pre-delay before wet onset");
    }

    // 5. DJ_FILTER (WASH) fast LP -> center -> HP sweep click-free (compare against dry sawtooth baseline!)
    {
        auto measureWashSweepJump = [](bool doSweep) {
            auto owner = std::make_unique<OldSchoolBoxProcessor>();
            auto& p = *owner;
            for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
            {
                p.sequencer.setPattern(c, 0);
                p.sequencer.solo[static_cast<size_t>(c)].store(false);
            }
            p.sequencer.setPattern(OsbBus::BASS1, 0xFFFF);
            p.sequencer.setBassSlidePattern(0, 0xFFFF);
            setParam(p, ParamId::BASS1_CUTOFF, 1400.0f);
            setParam(p, ParamId::DJ_FILTER, doSweep ? -0.80f : 0.0f);
            p.prepareToPlay(kSr, 128);
            p.currentBpm.store(130.0f);
            p.internalPlay.store(true);
            juce::AudioBuffer<float> buf(2, 128);
            juce::MidiBuffer midi;
            float maxJump = 0.0f, prev = 0.0f;
            for (int b = 0; b < 40; ++b)
            {
                if (doSweep && b == 10) setParam(p, ParamId::DJ_FILTER, 0.0f);
                if (doSweep && b == 20) setParam(p, ParamId::DJ_FILTER, 0.80f);
                buf.clear(); midi.clear();
                p.processBlock(buf, midi);
                for (int i = 0; i < 128; ++i)
                {
                    const float cur = buf.getSample(0, i);
                    if (b >= 10) maxJump = std::max(maxJump, std::abs(cur - prev));
                    prev = cur;
                }
            }
            return maxJump;
        };
        const float dryJump   = measureWashSweepJump(false);
        const float sweepJump = measureWashSweepJump(true);
        std::printf("  DJ_FILTER fast LP->0->HP sweep maxJump=%.4f (dry baseline=%.4f, limit < 0.08)\n",
                    sweepJump, dryJump);
        ok &= report(sweepJump < 0.08f && sweepJump <= dryJump + 0.03f,
                     "DJ_FILTER fast LP->center->HP sweep stays click-free");
    }

    // 6. REAL Mono-Maker <120 Hz through OldSchoolBoxProcessor: collapses stereo 80 Hz sub Side while keeping HF stereo & Mid intact
    {
        // Build a clean 80 Hz stereo-pannable WAV so it enters Master Mono-Maker via Sampler A (CLN=1, bypassing per-voice 300 Hz fold)
        const auto tmpSub80 = createCleanTempWav("osb_p5_sub80.wav");
        {
            juce::AudioBuffer<float> wb(1, 13230);
            for (int i = 0; i < 13230; ++i)
                wb.setSample(0, i, 0.65f * static_cast<float>(std::sin(2.0 * Dsp::PI * 80.0 * i / kSr)));
            juce::WavAudioFormat wf;
            if (auto st = std::unique_ptr<juce::OutputStream>(tmpSub80.createOutputStream()))
                if (auto w = wf.createWriterFor(st, juce::AudioFormatWriterOptions{}.withSampleRate(kSr).withNumChannels(1).withBitsPerSample(24)))
                    w->writeFromAudioSampleBuffer(wb, 0, wb.getNumSamples());
        }
        auto renderSubSampler = [&](bool monoSubOn) {
            auto owner = std::make_unique<OldSchoolBoxProcessor>();
            auto& p = *owner;
            for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
            {
                p.sequencer.setPattern(c, 0);
                p.sequencer.solo[static_cast<size_t>(c)].store(false);
            }
            setParam(p, ParamId::CHAOS_CLEAN, 1.0f);
            setParam(p, ParamId::CHAOS_DUCK,  0.0f);
            setParam(p, ParamId::CHAOS_VOL,   0.85f);
            setParam(p, ParamId::MONO_SUB, monoSubOn ? 1.0f : 0.0f);
            setParam(p, ParamId::MASTER_LIM_ON, 0.0f);
            p.prepareToPlay(kSr, 256);
            p.chaosBus.loadPadCustomFile(0, tmpSub80);
            p.chaosBus.pads[0].pan.store(0.0f); // hard LEFT 80 Hz sub!
            p.chaosBus.triggerPad(0);
            juce::AudioBuffer<float> buf(2, 256);
            juce::MidiBuffer midi;
            double midSq = 0.0, sideSq = 0.0;
            for (int b = 0; b < 32; ++b)
            {
                buf.clear(); midi.clear();
                p.processBlock(buf, midi);
                if (b >= 8)
                    for (int i = 0; i < 256; ++i)
                    {
                        const double m = 0.5 * (buf.getSample(0, i) + buf.getSample(1, i));
                        const double s = 0.5 * (buf.getSample(0, i) - buf.getSample(1, i));
                        midSq  += m * m;
                        sideSq += s * s;
                    }
            }
            return std::pair<double, double>{ std::sqrt(midSq), std::sqrt(sideSq) };
        };
        const auto [subMidOff, subSideOff] = renderSubSampler(false);
        const auto [subMidOn,  subSideOn]  = renderSubSampler(true);
        tmpSub80.deleteFile();
        const double sideRatioOff = subSideOff / std::max(1.0e-9, subMidOff);
        const double sideRatioOn  = subSideOn  / std::max(1.0e-9, subMidOn);
        const double midPreserve  = subMidOn   / std::max(1.0e-9, subMidOff);

        // Hard-left Hats (HF dominant): MONO_SUB=1 must keep stereo width intact!
        double hatMidSq = 0.0, hatSideSq = 0.0;
        {
            auto owner = std::make_unique<OldSchoolBoxProcessor>();
            auto& p = *owner;
            for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
            {
                p.sequencer.setPattern(c, 0);
                p.sequencer.solo[static_cast<size_t>(c)].store(false);
            }
            p.sequencer.setPattern(OsbBus::HAT, 0x0001);
            setParam(p, ParamId::pan(OsbBus::HAT), 0.0f);
            setParam(p, ParamId::MONO_SUB, 1.0f);
            setParam(p, ParamId::MASTER_LIM_ON, 0.0f);
            p.prepareToPlay(kSr, 256);
            p.currentBpm.store(130.0f);
            p.internalPlay.store(true);
            juce::AudioBuffer<float> buf(2, 256);
            juce::MidiBuffer midi;
            for (int b = 0; b < 16; ++b)
            {
                buf.clear(); midi.clear();
                p.processBlock(buf, midi);
                for (int i = 0; i < 256; ++i)
                {
                    const double m = 0.5 * (buf.getSample(0, i) + buf.getSample(1, i));
                    const double s = 0.5 * (buf.getSample(0, i) - buf.getSample(1, i));
                    hatMidSq += m * m; hatSideSq += s * s;
                }
            }
        }
        const double hatWidth = std::sqrt(hatSideSq) / std::max(1.0e-9, std::sqrt(hatMidSq));
        std::printf("  Real Mono-Maker <120 Hz: 80Hz Side/Mid off=%.3f on=%.3f midRatio=%.3f | hat Side/Mid=%.3f\n",
                    sideRatioOff, sideRatioOn, midPreserve, hatWidth);
        ok &= report(sideRatioOff > 0.90 && sideRatioOn < 0.25 && std::abs(midPreserve - 1.0) < 0.08 && hatWidth > 0.80,
                     "Real Mono-Maker <120 Hz folds sub Side in OldSchoolBoxProcessor while keeping HF stereo & Mid intact");
    }

    // 7. LoopExporter::exportStems4Bars parity: Kick FX1 applied + 4-pad Sampler A stem non-silent
    {
        auto owner = std::make_unique<OldSchoolBoxProcessor>();
        auto& p = *owner;
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
        {
            p.sequencer.setPattern(c, 0);
            p.sequencer.solo[static_cast<size_t>(c)].store(false);
        }
        p.sequencer.setPattern(0, 0x1111);
        p.chaosBus.pads[0].bankIdx.store(0);
        p.chaosBus.setPadPattern(0, 0x0001);
        p.prepareToPlay(kSr, 256);

        const auto dirDry = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("osb_p5_stems_dry");
        const auto dirFx  = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("osb_p5_stems_fx");
        dirDry.deleteRecursively(); dirFx.deleteRecursively();

        const int nDry = LoopExporter::exportStems4Bars(p.sequencer, p.apvts, 140.0f, kSr, dirDry,
                                                        &p.chaosBus, &p.chaosBusB, &p.beatLfo, &p.channelFx);
        p.channelFx.setEnabled(0, 0, true); // Kick FX1 Over-Clip
        const int nFx  = LoopExporter::exportStems4Bars(p.sequencer, p.apvts, 140.0f, kSr, dirFx,
                                                        &p.chaosBus, &p.chaosBusB, &p.beatLfo, &p.channelFx);
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        auto readWav = [&](const juce::File& f) {
            juce::AudioBuffer<float> b;
            if (std::unique_ptr<juce::AudioFormatReader> r(fm.createReaderFor(f)); r && r->lengthInSamples > 0)
            {
                b.setSize(static_cast<int>(r->numChannels), static_cast<int>(std::min<int64_t>(r->lengthInSamples, 44100)));
                r->read(&b, 0, b.getNumSamples(), 0, true, true);
            }
            return b;
        };
        const auto kDry = readWav(dirDry.getChildFile("01_KICK_140bpm.wav"));
        const auto kFx  = readWav(dirFx.getChildFile("01_KICK_140bpm.wav"));
        const auto smpA = readWav(dirFx.getChildFile("09_SAMPLER_A_140bpm.wav"));
        double diffSq = 0.0;
        const int nCmp = std::min(kDry.getNumSamples(), kFx.getNumSamples());
        for (int i = 0; i < nCmp; ++i)
        {
            const double d = static_cast<double>(kDry.getSample(0, i)) - static_cast<double>(kFx.getSample(0, i));
            diffSq += d * d;
        }
        const double kickFxDiff = std::sqrt(diffSq / std::max(1, nCmp));
        const float smpPeak = (smpA.getNumSamples() > 0) ? smpA.getMagnitude(0, smpA.getNumSamples()) : 0.0f;
        dirDry.deleteRecursively(); dirFx.deleteRecursively();
        std::printf("  exportStems4Bars: nDry=%d nFx=%d kickFxDiff=%.4f samplerAPeak=%.4f\n", nDry, nFx, kickFxDiff, smpPeak);
        ok &= report(nDry == 9 && nFx == 9 && kickFxDiff > 0.01 && smpPeak > 0.02f,
                     "exportStems4Bars applies ChannelInsertFx and renders active 4-pad Sampler stem");
    }

    // 8. SidechainDucker fast attack (<0.6 ms) + REAL SC_SYNC BPM scaling inside OldSchoolBoxProcessor
    {
        SidechainDucker sc;
        sc.prepare(kSr, 0.20f);
        sc.trigger(0.90f);
        float gAt06ms = 1.0f;
        const int n06 = static_cast<int>(0.0006 * kSr);
        for (int i = 0; i < n06; ++i) gAt06ms = sc.tick();

        // Real OldSchoolBoxProcessor SC_SYNC = 4 (1/4 beat): Bass1 recovers faster at 180 BPM than 100 BPM
        auto measureSyncedBassRecovery = [](float bpm) {
            auto owner = std::make_unique<OldSchoolBoxProcessor>();
            auto& p = *owner;
            for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
            {
                p.sequencer.setPattern(c, 0);
                p.sequencer.solo[static_cast<size_t>(c)].store(false);
            }
            p.sequencer.setPattern(OsbBus::KICK,  0x0001);
            p.sequencer.setPatternLength(OsbBus::KICK, 64);
            p.sequencer.mute[OsbBus::KICK].store(true); // Ghost kick ducks Bass1 cleanly without Kick bleed!
            p.sequencer.setPattern(OsbBus::BASS1, 0xFFFF);
            p.sequencer.setBassSlidePattern(0, 0xFFFF);
            setParam(p, ParamId::SC_GHOST, 1.0f);
            setParam(p, ParamId::SC_BASS1, 0.95f);
            setParam(p, ParamId::SC_BASS1_LOWBAND, 0.0f);
            setParam(p, ParamId::SC_SYNC, 4.0f); // 1/4 beat
            setParam(p, ParamId::BASS1_CUTOFF, 1800.0f);
            setParam(p, ParamId::MASTER_LIM_ON, 0.0f);
            p.prepareToPlay(kSr, 128);
            p.currentBpm.store(bpm);
            p.internalPlay.store(true);
            juce::AudioBuffer<float> buf(2, 128);
            juce::MidiBuffer midi;
            double sq = 0.0;
            int cnt = 0;
            // Measure Bass1 RMS in [110..150 ms] window after Beat 1
            for (int b = 0; b < 60; ++b)
            {
                buf.clear(); midi.clear();
                p.processBlock(buf, midi);
                const double tMs = (b * 128.0 / kSr) * 1000.0;
                if (tMs >= 110.0 && tMs <= 150.0)
                    for (int i = 0; i < 128; ++i) { const float v = buf.getSample(0, i); sq += v * v; ++cnt; }
            }
            return static_cast<float>(std::sqrt(sq / std::max(1, cnt)));
        };
        const float rms100 = measureSyncedBassRecovery(100.0f);
        const float rms180 = measureSyncedBassRecovery(180.0f);
        std::printf("  SidechainDucker g@0.6ms=%.3f | REAL SC_SYNC 1/4 Bass1 RMS @110-150ms: 100bpm=%.4f 180bpm=%.4f\n",
                    gAt06ms, rms100, rms180);
        ok &= report(gAt06ms < 0.30f && rms180 > rms100 * 1.15f,
                     "SidechainDucker attacks in <0.6 ms and REAL SC_SYNC scales recovery with processor BPM");
    }

    // 9. ChaosSampleBus: pitch-up antialias (+12 st on 15 kHz sine), 44.1->96 kHz pitch invariance, clearPadCustomFile & Scene recall
    {
        // Build a 0.2 s 15 kHz sine WAV @ 44.1 kHz
        const auto tmpWav = createCleanTempWav("osb_p5_15k.wav");
        {
            juce::AudioBuffer<float> wb(1, 8820);
            for (int i = 0; i < 8820; ++i)
                wb.setSample(0, i, 0.8f * static_cast<float>(std::sin(2.0 * Dsp::PI * 15000.0 * i / 44100.0)));
            juce::WavAudioFormat wf;
            if (auto st = std::unique_ptr<juce::OutputStream>(tmpWav.createOutputStream()))
                if (auto w = wf.createWriterFor(st, juce::AudioFormatWriterOptions{}.withSampleRate(44100.0).withNumChannels(1).withBitsPerSample(24)))
                    w->writeFromAudioSampleBuffer(wb, 0, wb.getNumSamples());
        }
        ChaosSampleBus bus;
        bus.prepare(44100.0);
        const bool loaded = bus.loadPadCustomFile(0, tmpWav);
        bus.pads[0].pitchSemis.store(12.0f); // +12 st => 30 kHz > Nyquist; must be suppressed by bandlimited sinc!
        bus.triggerPad(0);
        bus.consumeManualTrigger(0);
        double aliasSq = 0.0;
        int cnt = 0;
        for (int i = 0; i < 3000; ++i)
        {
            float L = 0.0f, R = 0.0f;
            bus.process(L, R, 0.0f, 1.0f, 1.0f, 0.35f, false, true); // clean full-range bypass!
            if (i >= 400 && i < 2400) { aliasSq += static_cast<double>(L) * L; ++cnt; }
        }
        const double aliasRms = std::sqrt(aliasSq / std::max(1, cnt));
        // Clear custom WAV
        bus.clearPadCustomFile(0, 2);
        const bool clearedOk = !bus.pads[0].hasCustom.load() && bus.pads[0].bankIdx.load() == 2;
        tmpWav.deleteFile();
        std::printf("  ChaosSampleBus +12st 15kHz alias RMS=%.4f (limit < 0.025), clearPadCustom=%d\n", aliasRms, (int)clearedOk);
        ok &= report(loaded && aliasRms < 0.025 && clearedOk,
                     "ChaosSampleBus suppresses +12 st pitch-up foldover (<0.025 RMS) and clears custom WAV cleanly");

        // 44.1 kHz -> 96 kHz sample-rate switch pitch invariance (1 kHz WAV must still play at ~1 kHz @ 96 kHz)
        const auto tmp1k = createCleanTempWav("osb_p5_1k_44k.wav");
        {
            juce::AudioBuffer<float> wb(1, 17640);
            for (int i = 0; i < 17640; ++i)
                wb.setSample(0, i, 0.75f * static_cast<float>(std::sin(2.0 * Dsp::PI * 1000.0 * i / 44100.0)));
            juce::WavAudioFormat wf;
            if (auto st = std::unique_ptr<juce::OutputStream>(tmp1k.createOutputStream()))
                if (auto w = wf.createWriterFor(st, juce::AudioFormatWriterOptions{}.withSampleRate(44100.0).withNumChannels(1).withBitsPerSample(24)))
                    w->writeFromAudioSampleBuffer(wb, 0, wb.getNumSamples());
        }
        ChaosSampleBus busSr;
        busSr.prepare(44100.0);
        const bool l1k = busSr.loadPadCustomFile(0, tmp1k);
        tmp1k.deleteFile();
        busSr.prepare(96000.0); // Host switches sample rate from 44.1 -> 96 kHz!
        busSr.triggerPad(0);
        busSr.consumeManualTrigger(0);
        std::vector<float> srOut(16384, 0.0f);
        for (int i = 0; i < 16384; ++i)
        {
            float L = 0.0f, R = 0.0f;
            busSr.process(L, R, 0.0f, 1.0f, 1.0f, 0.35f, false, true);
            srOut[static_cast<size_t>(i)] = L;
        }
        const double f0 = spec::detectF0(srOut, 96000.0, 8192, 200.0, 4000.0, 2048);
        std::printf("  ChaosSampleBus 44.1->96 kHz pitch invariance: 1000 Hz WAV -> %.1f Hz\n", f0);
        ok &= report(l1k && std::abs(f0 - 1000.0) < 40.0,
                     "ChaosSampleBus preserves exact WAV pitch across 44.1 kHz -> 96 kHz SR switch");

        // Scene capture/apply + XML round-trip for Sampler A/B state
        auto o1 = std::make_unique<OldSchoolBoxProcessor>();
        auto& p1 = *o1;
        p1.chaosBus.pads[1].bankIdx.store(5);
        p1.chaosBus.pads[1].sliceEnd.store(0.62f);
        p1.chaosBus.pads[1].chokeGroup.store(2);
        p1.chaosBusB.setPadPattern(3, 0x5555u);
        p1.samplerMute[1].store(true);
        Scenes::capture(p1.scenes[1], p1.sequencer);
        p1.captureSceneParams(1);

        // Mutate live state away from Scene 1
        p1.chaosBus.pads[1].bankIdx.store(0);
        p1.chaosBus.pads[1].sliceEnd.store(1.0f);
        p1.chaosBusB.setPadPattern(3, 0u);
        p1.samplerMute[1].store(false);

        juce::MemoryBlock blob;
        p1.getStateInformation(blob);
        auto o2 = std::make_unique<OldSchoolBoxProcessor>();
        auto& p2 = *o2;
        p2.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
        p2.applySceneParamsAudioThread(1);
        const bool sceneSmpOk = (p2.chaosBus.pads[1].bankIdx.load() == 5)
                             && (std::abs(p2.chaosBus.pads[1].sliceEnd.load() - 0.62f) < 1.0e-3f)
                             && (p2.chaosBus.pads[1].chokeGroup.load() == 2)
                             && (p2.chaosBusB.getPadPattern(3) == 0x5555u)
                             && (p2.samplerMute[1].load() == true);
        std::printf("  Scenes Sampler A/B XML + RT apply round-trip=%d\n", (int)sceneSmpOk);
        ok &= report(sceneSmpOk, "Scenes capture/apply & XML persist Sampler A/B deck and pad state");
    }

    // 10. MASTER_LIM_TRIM drives limiter harder (+4 dB vs 0 dB)
    {
        auto measureLimGr = [](float trimDb) {
            auto owner = std::make_unique<OldSchoolBoxProcessor>();
            auto& p = *owner;
            for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
            {
                p.sequencer.setPattern(c, 0);
                p.sequencer.solo[static_cast<size_t>(c)].store(false);
            }
            p.sequencer.setPattern(0, 0x0001);
            setParam(p, ParamId::vol(0), 1.0f);
            setParam(p, ParamId::MASTER_VOL, 1.25f);
            setParam(p, ParamId::MASTER_LIM_TRIM, trimDb);
            p.prepareToPlay(kSr, 256);
            p.currentBpm.store(130.0f);
            p.internalPlay.store(true);
            juce::AudioBuffer<float> buf(2, 256);
            juce::MidiBuffer midi;
            float maxGr = 0.0f;
            for (int b = 0; b < 8; ++b)
            {
                buf.clear(); midi.clear();
                p.processBlock(buf, midi);
                maxGr = std::max(maxGr, p.analyzer.getLimGrDb());
            }
            return maxGr;
        };
        const float gr0 = measureLimGr(0.0f);
        const float gr4 = measureLimGr(4.0f);
        std::printf("  MASTER_LIM_TRIM GR: 0dB=%.2f dB, +4dB=%.2f dB\n", gr0, gr4);
        ok &= report(gr4 > gr0 + 2.5f, "MASTER_LIM_TRIM adjusts true-peak limiter input drive accurately");
    }

    // 11. All 6 drum voices finite, bounded and non-silent at 44.1 kHz & 96 kHz
    {
        bool drumsOk = true;
        for (double sr : { 44100.0, 96000.0 })
        {
            KickVoice k; k.prepare(sr); k.trigger(1.0f);
            SnareVoice sn; sn.prepare(sr); sn.trigger(1.0f);
            HatsVoice ht; ht.prepare(sr); ht.trigger(1.0f);
            TomVoice tm; tm.prepare(sr); tm.trigger(1.0f);
            Perc1Voice p1; p1.prepare(sr); p1.trigger(1.0f);
            Perc2Voice p2; p2.prepare(sr); p2.trigger(1.0f);
            auto checkV = [&](auto& v) {
                float pk = 0.0f;
                for (int i = 0; i < 4096; ++i)
                {
                    const float s = v.tick();
                    if (!std::isfinite(s) || std::abs(s) > 1.25f) return false;
                    pk = std::max(pk, std::abs(s));
                }
                return pk > 0.05f;
            };
            drumsOk &= checkV(k) && checkV(sn) && checkV(ht) && checkV(tm) && checkV(p1) && checkV(p2);
        }
        ok &= report(drumsOk, "All 6 drum voices finite, bounded and active at 44.1 kHz & 96 kHz");
    }

    return ok;
}

bool checkAudit2Regressions()
{
    std::printf("\n[Audit 2 Regressions: DSP, Sidechain, Concurrency, State, Transport & Export]\n");
    bool ok = true;

    // 1. SlotOneShotFx: BeatRepeat 1/16 StepLock actually repeats + TapeStop click-free release + CombResonator DC < 0.005
    {
        SlotOneShotFx sfx;
        sfx.prepare(kSr);
        sfx.config[0].type.store(SlotOneShotFx::BeatRepeat);
        sfx.config[0].mode.store(SlotOneShotFx::StepLock);
        sfx.config[0].param.store(0.25f); // 1/16 slice
        sfx.config[0].mix.store(1.0f);
        // Trigger a 1-step (1/16) duration at 140 BPM (~4725 smp): must auto-extend to >= 2*sliceLen so repeat plays!
        { float zL = 0.0f, zR = 0.0f; sfx.processSample(0, zL, zR, 140.0f, 0); }
        sfx.triggerOneShot(0, 4725);
        float repOutPk = 0.0f, prev = 0.0f, maxRelJump = 0.0f;
        for (int i = 0; i < 12000; ++i)
        {
            const float env = (i < 4500) ? 1.0f : (i < 4725 ? static_cast<float>(4725 - i) / 225.0f : 0.0f);
            float L = env * 0.6f * static_cast<float>(std::sin(2.0 * Dsp::PI * 330.0 * i / kSr));
            float R = L;
            sfx.processSample(0, L, R, 140.0f, 0);
            if (i >= 5000 && i < 8800) repOutPk = std::max(repOutPk, std::abs(L));
            if (i >= 9000 && i < 10200) maxRelJump = std::max(maxRelJump, std::abs(L - prev));
            prev = L;
        }

        // TapeStop: release fade must be click-free (no 5 ms dry-snap jump)
        sfx.config[1].type.store(SlotOneShotFx::TapeStop);
        sfx.config[1].mode.store(SlotOneShotFx::StepLock);
        sfx.config[1].mix.store(1.0f);
        sfx.triggerOneShot(1, 5000);
        float prevT = 0.0f, maxTapeJump = 0.0f;
        for (int i = 0; i < 6500; ++i)
        {
            float L = 0.55f * static_cast<float>(std::sin(2.0 * Dsp::PI * 180.0 * i / kSr));
            float R = L;
            sfx.processSample(1, L, R, 140.0f, 0);
            if (i >= 4800 && i <= 5600) maxTapeJump = std::max(maxTapeJump, std::abs(L - prevT));
            prevT = L;
        }

        // CombResonator DC rejection with asymmetric rectified input
        sfx.config[2].type.store(SlotOneShotFx::CombResonator);
        sfx.config[2].mode.store(SlotOneShotFx::Latch);
        sfx.config[2].mix.store(1.0f);
        sfx.config[2].param.store(0.8f);
        double dcSum = 0.0;
        int dcCnt = 0;
        for (int i = 0; i < 20000; ++i)
        {
            const float raw = (i < 2000) ? (0.4f + 0.3f * static_cast<float>(std::sin(2.0 * Dsp::PI * 220.0 * i / kSr))) : 0.0f;
            float L = raw, R = raw;
            sfx.processSample(2, L, R, 140.0f, 0);
            if (i >= 4000) { dcSum += L; ++dcCnt; }
        }
        const double combDc = std::abs(dcSum / std::max(1, dcCnt));
        std::printf("  SlotOneShotFx Audit2: BeatRepeat 1/16 repPk=%.3f relJump=%.4f | TapeStop relJump=%.4f | Comb DC=%.5f\n",
                    repOutPk, maxRelJump, maxTapeJump, combDc);
        ok &= report(repOutPk > 0.20f && maxRelJump < 0.08f && maxTapeJump < 0.08f && combDc < 0.005,
                     "SlotOneShotFx BeatRepeat/TapeStop click-free release & CombResonator DC blocked");
    }

    // 2. ChannelInsertFx: DubDelay echo 2 survives inter-echo silence and hasAudibleTail() drains cleanly
    {
        ChannelInsertFx fx;
        fx.prepare(kSr);
        fx.setEnabled(OsbBus::TOM, 0, true); // TOM FX1 = 3/16 Dub Delay
        float echo2Pk = 0.0f;
        int drainedAt = -1;
        // 3/16 @ 150 BPM = 0.30 s = 13230 smp; echo 1 @ ~0.30 s, echo 2 @ ~0.60 s (26460 smp)
        for (int i = 0; i < 140000; ++i)
        {
            float L = (i < 300) ? (0.7f * static_cast<float>(std::sin(2.0 * Dsp::PI * 800.0 * i / kSr))) : 0.0f;
            float R = L;
            fx.processSample(OsbBus::TOM, L, R, 150.0f, 0.0);
            if (i >= 25000 && i <= 29000) echo2Pk = std::max(echo2Pk, std::abs(L));
            if (i > 40000 && !fx.hasAudibleTail(OsbBus::TOM) && drainedAt < 0) drainedAt = i;
        }
        std::printf("  ChannelInsertFx DubDelay echo2Pk=%.4f drainedAt=%d smp\n", echo2Pk, drainedAt);
        ok &= report(echo2Pk > 0.02f && drainedAt > 0,
                     "ChannelInsertFx DubDelay preserves echo 2 across silent gap and drains cleanly");
    }

    // 3. SidechainDucker: softer kick retrigger zero jump + idle curve switch zero ghost duck
    {
        SidechainDucker sc;
        sc.prepare(kSr, 0.25f);
        sc.trigger(0.95f); // strong hit -> gain drops near 0.05
        float gBefore = 1.0f;
        for (int i = 0; i < 600; ++i) gBefore = sc.tick();
        sc.trigger(0.40f); // softer ghost hit while deeply ducked -> must NOT jump upward!
        const float gAfter = sc.tick();
        const float retriggerJump = gAfter - gBefore;

        SidechainDucker idleSc;
        idleSc.prepare(kSr, 0.15f);
        idleSc.setCurve(0);
        for (int i = 0; i < 100; ++i) idleSc.tick();
        idleSc.setCurve(1); // switch to Linear while idle -> must stay 1.0!
        float minIdleGain = 1.0f;
        for (int i = 0; i < 100; ++i) minIdleGain = std::min(minIdleGain, idleSc.tick());
        std::printf("  SidechainDucker: soft-retrigger jump=%.5f | idle curve switch minGain=%.4f\n",
                    retriggerJump, minIdleGain);
        ok &= report(retriggerJump < 0.02f && minIdleGain > 0.999f,
                     "SidechainDucker softer retrigger has zero click jump and idle curve switch has zero ghost duck");
    }

    // 4. HatsVoice @ 32 kHz finite + BandIsolator recovers from NaN input
    {
        HatsVoice h32;
        h32.prepare(32000.0);
        h32.trigger(1.0f);
        bool hatFinite = true;
        float hatPk = 0.0f;
        for (int i = 0; i < 2048; ++i)
        {
            const float s = h32.tick();
            if (!std::isfinite(s)) hatFinite = false;
            hatPk = std::max(hatPk, std::abs(s));
        }

        BandIsolator iso;
        iso.prepare(kSr);
        float bL[64], bR[64];
        for (int i = 0; i < 64; ++i) { bL[i] = bR[i] = (i == 0) ? std::numeric_limits<float>::quiet_NaN() : 0.3f; }
        iso.processBlock(bL, bR, 64, false, false, false);
        bool isoFinite = true;
        for (int i = 0; i < 64; ++i) isoFinite = isoFinite && std::isfinite(bL[i]) && std::isfinite(bR[i]);
        std::printf("  HatsVoice@32kHz finite=%d pk=%.3f | BandIsolator NaN recovery=%d\n",
                    (int)hatFinite, hatPk, (int)isoFinite);
        ok &= report(hatFinite && hatPk > 0.05f && isoFinite,
                     "HatsVoice @32 kHz stays finite and BandIsolator recovers cleanly from NaN");
    }

    // 5. Processor regressions: Glue GR meter @ 0% NY mix, setStateInformation -> RT Scene param recall,
    //    loopMode 3/4 persistence, and XY_TARGET mid-stream switch
    {
        auto o1 = std::make_unique<OldSchoolBoxProcessor>();
        auto& p1 = *o1;
        setParam(p1, ParamId::COMP_AMOUNT, 1.0f);
        setParam(p1, ParamId::MASTER_COMP_MIX, 0.0f); // 0% wet -> applied GR must read ~0 dB!
        p1.prepareToPlay(kSr, 256);
        p1.currentBpm.store(130.0f);
        p1.internalPlay.store(true);
        juce::AudioBuffer<float> buf(2, 256);
        juce::MidiBuffer midi;
        float maxGrZeroMix = 0.0f;
        for (int b = 0; b < 12; ++b)
        {
            buf.clear(); midi.clear();
            p1.processBlock(buf, midi);
            maxGrZeroMix = std::max(maxGrZeroMix, p1.analyzer.getCompGrDb());
        }

        // Save Scene 2 with distinctive MASTER_DRIVE=0.92 + loopMode=4, reload into p2, recall Scene 2 on RT path
        setParam(p1, ParamId::MASTER_DRIVE, 0.92f);
        p1.captureSceneParams(2);
        setParam(p1, ParamId::MASTER_DRIVE, 0.05f);
        p1.chaosBus.loopMode.store(4);
        juce::MemoryBlock state;
        p1.getStateInformation(state);

        auto o2 = std::make_unique<OldSchoolBoxProcessor>();
        auto& p2 = *o2;
        p2.setStateInformation(state.getData(), static_cast<int>(state.getSize()));
        const int recalledLoopMode = p2.chaosBus.loopMode.load();
        p2.applySceneParamsAudioThread(2);
        const float recalledDrive = p2.apvts.getRawParameterValue(ParamId::MASTER_DRIVE)->load();

        // XY_TARGET switch mid-stream produces finite, non-silent audio
        p2.prepareToPlay(kSr, 128);
        p2.internalPlay.store(true);
        setParam(p2, ParamId::XY_HOLD, 1.0f);
        bool xySwitchFinite = true;
        for (int b = 0; b < 16; ++b)
        {
            setParam(p2, ParamId::XY_TARGET, static_cast<float>(b % Chaosillator::TargetCount));
            juce::AudioBuffer<float> xb(2, 128);
            xb.clear(); midi.clear();
            p2.processBlock(xb, midi);
            for (int i = 0; i < 128; ++i)
                if (!std::isfinite(xb.getSample(0, i)) || !std::isfinite(xb.getSample(1, i)))
                    xySwitchFinite = false;
        }
        std::printf("  Processor Audit2: GlueGR@0%%mix=%.3f dB | Scene2 drive=%.2f | loopMode=%d | xySwitchFinite=%d\n",
                    maxGrZeroMix, recalledDrive, recalledLoopMode, (int)xySwitchFinite);
        ok &= report(maxGrZeroMix < 0.05f && std::abs(recalledDrive - 0.92f) < 0.02f
                     && recalledLoopMode == 4 && xySwitchFinite,
                     "Glue GR respects NY mix, RT Scene recall restores loaded params, loopMode 4 persists, XY switch safe");
    }

    // 6. LoopExporter: MIDI PERC1/PERC2 notes (48/50) + prob==0 skipped + exportStems4Bars SlotOneShotFx parity
    {
        Sequencer seq;
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
        {
            seq.setPattern(c, 0);
            seq.solo[static_cast<size_t>(c)].store(false);
        }
        seq.setStep(OsbBus::PERC1, 0, true);
        seq.setStep(OsbBus::PERC2, 1, true);
        seq.setStep(OsbBus::KICK,  2, true);
        seq.setProbability(OsbBus::KICK, 2, 0); // prob==0 must NOT be exported!
        const auto midF = LoopExporter::exportMidi4Bars(seq, 130.0f, 0.0f);
        bool saw48 = false, saw50 = false, sawKick36 = false;
        if (auto st = midF.createInputStream())
        {
            juce::MidiFile mf;
            if (mf.readFrom(*st) && mf.getNumTracks() > 0)
            {
                const auto* tr = mf.getTrack(0);
                for (int i = 0; i < tr->getNumEvents(); ++i)
                {
                    const auto& m = tr->getEventPointer(i)->message;
                    if (m.isNoteOn())
                    {
                        if (m.getNoteNumber() == 48) saw48 = true;
                        if (m.getNoteNumber() == 50) saw50 = true;
                        if (m.getNoteNumber() == 36) sawKick36 = true;
                    }
                }
            }
        }
        midF.deleteFile();
        std::printf("  LoopExporter MIDI Audit2: PERC1(48)=%d PERC2(50)=%d prob0Kick(36)=%d\n",
                    (int)saw48, (int)saw50, (int)sawKick36);
        ok &= report(saw48 && saw50 && !sawKick36,
                     "exportMidi4Bars exports PERC1=48, PERC2=50 and skips probability=0 steps");

        // exportStems4Bars with SlotOneShotFx DubThrow on Snare
        auto oStem = std::make_unique<OldSchoolBoxProcessor>();
        auto& pSt = *oStem;
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
        {
            pSt.sequencer.setPattern(c, 0);
            pSt.sequencer.solo[static_cast<size_t>(c)].store(false);
        }
        pSt.sequencer.setPattern(OsbBus::SNARE, 0x0001);
        pSt.sequencer.setPatternLength(OsbBus::SNARE, 64);
        pSt.sequencer.setFxLock(OsbBus::SNARE, 0, true);
        pSt.slotFx.config[OsbBus::SNARE].type.store(SlotOneShotFx::DubThrow);
        pSt.slotFx.config[OsbBus::SNARE].mode.store(SlotOneShotFx::StepLock);
        const auto dirSfx = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("osb_audit2_stems_sfx");
        dirSfx.deleteRecursively();
        const int nSfx = LoopExporter::exportStems4Bars(
            pSt.sequencer, pSt.apvts, 130.0f, kSr, dirSfx,
            &pSt.chaosBus, &pSt.chaosBusB, &pSt.beatLfo, &pSt.channelFx,
            &pSt.slotFx, &pSt.samplerMute, &pSt.samplerSolo);
        float stemEchoPk = 0.0f;
        juce::AudioFormatManager fm; fm.registerBasicFormats();
        if (auto r = std::unique_ptr<juce::AudioFormatReader>(fm.createReaderFor(dirSfx.getChildFile("02_SNARE_130bpm.wav"))))
        {
            const int nRead = static_cast<int>(std::min<int64_t>(r->lengthInSamples, 26000));
            juce::AudioBuffer<float> sb(static_cast<int>(r->numChannels), nRead);
            r->read(&sb, 0, nRead, 0, true, true);
            for (int i = 14000; i < std::min(nRead, 20000); ++i) // 317..453 ms: 3/16 dub echo window
                stemEchoPk = std::max(stemEchoPk, std::abs(sb.getSample(0, i)));
        }
        dirSfx.deleteRecursively();
        std::printf("  exportStems4Bars SlotOneShotFx Snare DubThrow echo=%.4f (stems=%d)\n", stemEchoPk, nSfx);
        ok &= report(nSfx >= 8 && stemEchoPk > 0.02f,
                     "exportStems4Bars renders SlotOneShotFx Step-Lock DubThrow echo into Snare stem");
    }

    return ok;
}

bool checkAudit3Regressions()
{
    std::printf("\n[Audit 3 Regressions: MasterDrive fs/4, Clipper, AuxDrain, Gate/Dub, TPT SVF, 1/32 Roll & Parity]\n");
    bool ok = true;

    // 1. MasterDrive parked at 0.025 must NOT carve a static fs/4 (11.025 kHz) comb notch
    {
        MasterDrive drv;
        drv.prepare(kSr);
        const double fNyq4 = kSr * 0.25; // 11025 Hz
        double inSq = 0.0, outSq = 0.0;
        for (int i = 0; i < 4096; ++i)
        {
            float L = 0.35f * static_cast<float>(std::sin(2.0 * Dsp::PI * fNyq4 * i / kSr));
            float R = L;
            const float dry = L;
            drv.process(L, R, 0.025f);
            if (i >= 1024) // after 5 ms bypass engage ramp settles
            {
                inSq  += static_cast<double>(dry) * dry;
                outSq += static_cast<double>(L) * L;
            }
        }
        const float ratio = static_cast<float>(std::sqrt(outSq / std::max(1.0e-12, inSq)));
        std::printf("  MasterDrive @0.025 fs/4 (11.025 kHz) ratio=%.4f (comb notch would be < 0.20)\n", ratio);
        ok &= report(ratio > 0.85f && ratio < 1.15f,
                     "MasterDrive parked at 0.025 preserves fs/4 with zero static comb notch");
    }

    // 2. MasterClipper activity decays cleanly to 0 when MASTER_CLIP -> 0 or BYP=1
    {
        auto owner = std::make_unique<OldSchoolBoxProcessor>();
        auto& p = *owner;
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
        {
            p.sequencer.setPattern(c, 0);
            p.sequencer.solo[static_cast<size_t>(c)].store(false);
        }
        p.sequencer.setPattern(OsbBus::KICK, 0xFFFF);
        setParam(p, ParamId::MASTER_CLIP, 1.0f);
        setParam(p, ParamId::MASTER_VOL, 1.25f);
        p.prepareToPlay(kSr, 256);
        p.currentBpm.store(150.0f);
        p.internalPlay.store(true);
        juce::AudioBuffer<float> buf(2, 256);
        juce::MidiBuffer midi;
        float hotAct = 0.0f;
        for (int b = 0; b < 16; ++b)
        {
            buf.clear(); midi.clear();
            p.processBlock(buf, midi);
            hotAct = std::max(hotAct, p.analyzer.getClipActivity());
        }
        setParam(p, ParamId::MASTER_CLIP, 0.0f);
        for (int b = 0; b < 80; ++b) // ~464 ms (> 5x 80 ms decay)
        {
            buf.clear(); midi.clear();
            p.processBlock(buf, midi);
        }
        const float offAct = p.analyzer.getClipActivity();
        std::printf("  MasterClipper activity: hot=%.4f afterOff=%.6f\n", hotAct, offAct);
        ok &= report(hotAct > 0.05f && offAct < 0.01f,
                     "MasterClipper activity decays cleanly to zero when bypassed/off");
    }

    // 3. Chaosillator ModeGate chops cleanly when paused past Beat 0 (startPpq = 16.0)
    //    AND ModeDub preserves Echo #2 across silent gap via dubContentHold
    {
        Chaosillator xy;
        xy.prepare(kSr);
        xy.mode.store(Chaosillator::ModeGate);
        xy.padX.store(0.80f);
        xy.padY.store(0.20f);
        xy.engaged.store(true);
        float minRms = 1e9f, maxRms = 0.0f;
        for (int b = 0; b < 160; ++b)
        {
            float L[128], R[128];
            for (int i = 0; i < 128; ++i)
                L[i] = R[i] = 0.45f * static_cast<float>(std::sin(2.0 * Dsp::PI * 330.0 * (b * 128 + i) / kSr));
            xy.processBlock(L, R, 128, 140.0f, 16.0); // paused at Bar 4!
            if (b >= 10)
            {
                double sq = 0.0;
                for (int i = 0; i < 128; ++i) sq += static_cast<double>(L[i]) * L[i];
                const float r = static_cast<float>(std::sqrt(sq / 128.0));
                minRms = std::min(minRms, r);
                maxRms = std::max(maxRms, r);
            }
        }
        // ModeDub sparse Echo #2 check after release
        xy.reset();
        xy.mode.store(Chaosillator::ModeDub);
        xy.padX.store(0.95f); // ~1/2 beat (~250 ms @ 120 BPM)
        xy.padY.store(0.85f); // high feedback
        xy.engaged.store(true);
        float echo2Pk = 0.0f;
        for (int b = 0; b < 180; ++b)
        {
            float L[256] = {}, R[256] = {};
            if (b == 0)
                for (int i = 0; i < 128; ++i) L[i] = R[i] = 0.8f * static_cast<float>(std::sin(2.0 * Dsp::PI * 900.0 * i / kSr));
            if (b == 2) xy.engaged.store(false);
            xy.processBlock(L, R, 256, 120.0f, b * 256.0 * 120.0 / 60.0 / kSr);
            // Echo #2 arrives around ~480..540 ms -> blocks 80..95
            if (b >= 78 && b <= 98)
                for (int i = 0; i < 256; ++i) echo2Pk = std::max(echo2Pk, std::abs(L[i]));
        }
        std::printf("  Chaosillator Audit3: Gate@bar4 min=%.4f max=%.4f | ModeDub echo2Pk=%.4f\n", minRms, maxRms, echo2Pk);
        ok &= report(maxRms > 0.15f && minRms < maxRms * 0.25f && echo2Pk > 0.04f,
                     "Chaosillator ModeGate chops when paused at Bar 4 and ModeDub keeps Echo #2");
    }

    // 4. OutputAnalyzer Cytomic TPT SVF stays finite & bounded at 32 kHz and 22.05 kHz
    {
        bool fin32 = true, fin22 = true;
        float maxBand32 = 0.0f, maxBand22 = 0.0f;
        auto runLowSr = [](double sr, bool& finOut, float& maxB) {
            OutputAnalyzer an;
            an.prepare(sr);
            for (int i = 0; i < 4096; ++i)
            {
                const float x = 0.5f * static_cast<float>(std::sin(2.0 * Dsp::PI * 8000.0 * i / sr));
                an.process(x, x);
            }
            an.publish();
            for (int b = 0; b < OutputAnalyzer::NUM_BANDS; ++b)
            {
                const float v = an.getBand(b);
                if (!std::isfinite(v)) finOut = false;
                maxB = std::max(maxB, v);
            }
        };
        runLowSr(32000.0, fin32, maxBand32);
        runLowSr(22050.0, fin22, maxBand22);
        std::printf("  OutputAnalyzer TPT SVF: 32kHz fin=%d max=%.3f | 22.05kHz fin=%d max=%.3f\n",
                    (int)fin32, maxBand32, (int)fin22, maxBand22);
        ok &= report(fin32 && fin22 && maxBand32 < 2.0f && maxBand22 < 2.0f,
                     "OutputAnalyzer TPT SVF stays finite and bounded at 32 kHz and 22.05 kHz");
    }

    // 5. Cross-block 1/32 Stutter Roll fires at standard 256-sample buffer size
    {
        auto owner = std::make_unique<OldSchoolBoxProcessor>();
        auto& p = *owner;
        p.prepareToPlay(kSr, 256);
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
        {
            p.sequencer.setPattern(c, 0);
            p.sequencer.solo[static_cast<size_t>(c)].store(false);
            p.sequencer.mute[static_cast<size_t>(c)].store(false);
        }
        p.sequencer.fillRollMode.store(3); // 1/32 Stutter Roll
        p.sequencer.fillHeld.store(true);
        std::array<int, Sequencer::NUM_CHANNELS> lastSt {}; lastSt.fill(-1);
        std::array<int, Sequencer::NUM_CHANNELS> pendM {};  pendM.fill(-1);
        int64_t prevB = -1;
        uint32_t rng = 1234u;
        double ppq = 0.0;
        int snareHits = 0;
        // 1 beat @ 140 BPM = 18900 samples (~74 blocks of 256) -> expect 8 hits (4x 1/16 + 4x 1/32)
        for (int b = 0; b < 74; ++b)
        {
            TransportSync::EventQueue evQ;
            TransportSync::process(nullptr, p.sequencer, p.voiceBank, lastSt, prevB, 0.0f,
                                   p.scenes.data(), p.preFillSnapshot, rng, nullptr, pendM,
                                   p.visualState, nullptr, 0.0f, 0.0f,
                                   true, ppq, 140.0f, kSr, 256, &evQ);
            for (int e = 0; e < evQ.count; ++e)
                if (evQ.events[static_cast<size_t>(e)].type == TransportSync::ScheduledEvent::Type::DrumTrigger
                    && evQ.events[static_cast<size_t>(e)].ch == OsbBus::SNARE)
                    ++snareHits;
        }
        std::printf("  1/32 Stutter Roll @256-smp buffer (1 beat): snareHits=%d (expected 8)\n", snareHits);
        ok &= report(snareHits >= 7 && snareHits <= 9,
                     "1/32 Stutter Roll fires half-step hits across standard 256-sample buffers");
    }

    // 6. SidechainDucker mid-release S-CURVE -> CONVEX switch has zero jump + Sequencer fxLockMask rotate/expand + ParamText SC_HOLD ms
    {
        SidechainDucker sc;
        sc.prepare(kSr, 0.15f);
        sc.setHold(kSr, 0.0f);
        sc.setCurve(2); // S-CURVE
        sc.trigger(0.95f);
        float gBefore = 1.0f;
        for (int i = 0; i < 6000; ++i) gBefore = sc.tick();
        sc.setCurve(3); // CONVEX mid-release
        const float gAfter = sc.tick();
        const float curveJump = std::abs(gAfter - gBefore);

        Sequencer seq;
        seq.setPatternLength(0, 16);
        seq.setPattern(0, 0x0001ULL);
        seq.setFxLockPattern(0, 0x0001ULL);
        seq.rotateChannel(0, 3);
        const bool rotOk = (seq.getFxLockPattern(0) == (1ULL << 3));
        seq.expandPatternLength(0, 32);
        const bool expOk = (seq.getFxLockPattern(0) == ((1ULL << 3) | (1ULL << 19)));

        const float holdParsed = ParamText::fromText(ParamText::specFor(ParamId::SC_HOLD), "5", 0.0f);
        const bool holdOk = (std::abs(holdParsed - 0.005f) < 1.0e-5f);

        std::printf("  Sidechain/Seq/ParamText Audit3: curveJump=%.5f rotFxLock=%d expFxLock=%d hold5=%.4fs\n",
                    curveJump, (int)rotOk, (int)expOk, holdParsed);
        ok &= report(curveJump < 0.01f && rotOk && expOk && holdOk,
                     "SidechainDucker curve switch smooth, fxLockMask rotates/expands, SC_HOLD parses bare ms");
    }

    return ok;
}

bool checkAudit4Regressions()
{
    std::printf("\n[Audit 4 Regressions: Sampler Units, MIDI/WAV Import-Export, Audio Bus Perf & Quality]\n");
    bool ok = true;

    // 1. Sampler P0-1: Looping pad survives sliceStart > playPos (forward) and sliceEnd < playPos (reverse) without buzz/freeze
    {
        ChaosSampleBus bus;
        bus.prepare(kSr);
        bus.pads[0].bankIdx.store(0);
        bus.pads[0].loopEnabled.store(true);
        bus.pads[0].reverse.store(false);
        bus.pads[0].sliceStart.store(0.0f);
        bus.pads[0].sliceEnd.store(0.90f);
        bus.triggerPad(0);
        bus.consumeManualTrigger(0);
        float L = 0.0f, R = 0.0f;
        for (int i = 0; i < 400; ++i) bus.process(L, R, 0.0f, 1.0f, 1.0f, 0.35f, false, true);
        // Drag sliceStart past current playPos
        bus.pads[0].sliceStart.store(0.50f);
        float peakFwd = 0.0f;
        bool finFwd = true;
        for (int i = 0; i < 2000; ++i)
        {
            bus.process(L, R, 0.0f, 1.0f, 1.0f, 0.35f, false, true);
            if (!std::isfinite(L) || !std::isfinite(R)) finFwd = false;
            if (i > 400) peakFwd = std::max(peakFwd, std::abs(L));
        }
        const float phFwd = bus.pads[0].playheadNorm.load();

        // Reverse mode: drag sliceEnd below current playPos
        bus.pads[0].reverse.store(true);
        bus.pads[0].sliceStart.store(0.10f);
        bus.pads[0].sliceEnd.store(0.95f);
        bus.triggerPad(0);
        bus.consumeManualTrigger(0);
        for (int i = 0; i < 400; ++i) bus.process(L, R, 0.0f, 1.0f, 1.0f, 0.35f, false, true);
        bus.pads[0].sliceEnd.store(0.50f);
        float peakRev = 0.0f;
        bool finRev = true;
        for (int i = 0; i < 2000; ++i)
        {
            bus.process(L, R, 0.0f, 1.0f, 1.0f, 0.35f, false, true);
            if (!std::isfinite(L) || !std::isfinite(R)) finRev = false;
            if (i > 400) peakRev = std::max(peakRev, std::abs(L));
        }
        const float phRev = bus.pads[0].playheadNorm.load();
        std::printf("  Sampler P0-1 loop slice-drag: fwdPk=%.3f ph=%.2f | revPk=%.3f ph=%.2f\n",
                    peakFwd, phFwd, peakRev, phRev);
        ok &= report(finFwd && finRev && peakFwd > 0.03f && peakRev > 0.03f
                     && phFwd >= 0.48f && phFwd <= 0.92f && phRev >= 0.08f && phRev <= 0.52f,
                     "Looping pad recovers cleanly when sliceStart/sliceEnd drags past playPos");
    }

    // 2. Sampler P0-2 / MIDI P0-4: Corrupt WAV rejected + sameSr NaN sanitized + tiny (<64 smp) WAV zero-padded
    {
        const auto tmpDir = juce::File::getSpecialLocation(juce::File::tempDirectory);
        const auto corruptFile = tmpDir.getChildFile("osb_audit4_corrupt.wav");
        corruptFile.replaceWithData("RIFF\x24\x00\x00\x00WAVEfmt ", 16);
        ChaosSampleBus bus;
        bus.prepare(kSr);
        const bool rejectedCorrupt = !bus.loadCustomFile(corruptFile);
        corruptFile.deleteFile();

        // Write a tiny 16-sample 32-bit float WAV @ 44.1 kHz containing 1 NaN + valid impulse at sample 0..15
        const auto nanWav = tmpDir.getChildFile("osb_audit4_nan_tiny.wav");
        nanWav.deleteFile();
        {
            juce::AudioBuffer<float> tiny(1, 16);
            for (int i = 0; i < 16; ++i) tiny.setSample(0, i, 0.5f);
            tiny.setSample(0, 4, std::numeric_limits<float>::quiet_NaN());
            juce::WavAudioFormat wav;
            if (auto stream = std::unique_ptr<juce::OutputStream>(nanWav.createOutputStream()))
            {
                const auto opts = juce::AudioFormatWriterOptions{}
                                      .withSampleRate(kSr).withNumChannels(1).withBitsPerSample(32)
                                      .withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
                if (auto writer = wav.createWriterFor(stream, opts))
                    writer->writeFromAudioSampleBuffer(tiny, 0, 16);
            }
        }
        const bool loadedTiny = bus.loadCustomFile(nanWav);
        nanWav.deleteFile();
        bool allFinite = true;
        float tailAbs = 0.0f;
        if (loadedTiny)
        {
            bus.requestManualTrigger();
            bus.consumeManualTrigger(ChaosSampleBus::CUSTOM_BANK_IDX);
            float L = 0.0f, R = 0.0f;
            for (int i = 0; i < 128; ++i)
            {
                bus.process(L, R, 0.0f, 1.0f, 1.0f, 0.35f, false, true);
                if (!std::isfinite(L) || !std::isfinite(R)) allFinite = false;
                if (i >= 40 && i < 60) tailAbs = std::max(tailAbs, std::abs(L));
            }
        }
        std::printf("  Sampler P0-2 WAV safety: corruptRejected=%d loadedTiny=%d allFinite=%d tailAbs=%.4f\n",
                    (int)rejectedCorrupt, (int)loadedTiny, (int)allFinite, tailAbs);
        ok &= report(rejectedCorrupt && loadedTiny && allFinite && tailAbs < 0.05f,
                     "decodeFileOffThread rejects corrupt WAV, sanitizes sameSr NaNs, and zero-pads tiny WAVs");
    }

    // 3. Sampler P0-3 + P1 Solo: stopPad clears queuedTrigger, QntBoundary has exact offset, unified 10-ch Solo
    {
        auto owner = std::make_unique<OldSchoolBoxProcessor>();
        auto& p = *owner;
        p.prepareToPlay(kSr, 1024);
        p.chaosBus.queueOrTogglePad(0, true, 1);
        const bool wasQueued = p.chaosBus.pads[0].queuedTrigger.load();
        p.chaosBus.stopPad(0);
        const bool clearedByStop = !p.chaosBus.pads[0].queuedTrigger.load();

        // Unified 10-channel Solo
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
        {
            p.sequencer.solo[static_cast<size_t>(c)].store(false);
            p.sequencer.mute[static_cast<size_t>(c)].store(false);
        }
        p.samplerSolo[0].store(false); p.samplerSolo[1].store(false);
        p.sequencer.solo[0].store(true);
        const bool chSoloMutesSmp = !p.isSamplerAudible(0);
        p.samplerSolo[0].store(true);
        const bool bothSoloAudible = p.sequencer.isChannelAudible(0, p.anySamplerSolo()) && p.isSamplerAudible(0)
                                  && !p.sequencer.isChannelAudible(1, p.anySamplerSolo()) && !p.isSamplerAudible(1);

        // Mid-buffer QntBoundary sampleOffset check (120 BPM = 22050 smp/beat; start at PPQ 0.99 -> boundary @ ~220 smp)
        p.sequencer.quantizeMode.store(1); // 1/4 beat
        std::array<int, Sequencer::NUM_CHANNELS> lastSt {}; lastSt.fill(0);
        std::array<int, Sequencer::NUM_CHANNELS> pendM {};  pendM.fill(-1);
        int64_t prevB = 0;
        uint32_t rng = 77u;
        double ppq = 0.99; // 0.01 beat before Beat 1 -> ~220.5 samples into a 1024-sample block at 120 BPM
        TransportSync::EventQueue evQ;
        TransportSync::process(nullptr, p.sequencer, p.voiceBank, lastSt, prevB, 0.0f,
                               p.scenes.data(), p.preFillSnapshot, rng, nullptr, pendM,
                               p.visualState, nullptr, 0.0f, 0.0f,
                               true, ppq, 120.0f, kSr, 1024, &evQ);
        int qntOff = -1;
        for (int e = 0; e < evQ.count; ++e)
            if (evQ.events[static_cast<size_t>(e)].type == TransportSync::ScheduledEvent::Type::QntBoundary)
                qntOff = evQ.events[static_cast<size_t>(e)].sampleOffset;

        std::printf("  Sampler P0-3/Solo: wasQ=%d cleared=%d chSoloMutesSmp=%d bothSolo=%d qntOff=%d (exp ~221)\n",
                    (int)wasQueued, (int)clearedByStop, (int)chSoloMutesSmp, (int)bothSoloAudible, qntOff);
        ok &= report(wasQueued && clearedByStop && chSoloMutesSmp && bothSoloAudible && qntOff >= 215 && qntOff <= 226,
                     "stopPad clears queuedTrigger, QntBoundary has sample-accurate offset, and 10-ch Solo is unified");
    }

    // 4. MIDI P0-1, P0-2, P1: Live MIDI Out respects Mute/Solo, 303 Slide legato overlap, Drum NoteOff, CC 123 safety, MIDI_OUT=OFF blocks Thru
    {
        auto owner = std::make_unique<OldSchoolBoxProcessor>();
        auto& p = *owner;
        p.prepareToPlay(kSr, 512);
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
        {
            p.sequencer.setPattern(c, 0);
            p.sequencer.solo[static_cast<size_t>(c)].store(false);
            p.sequencer.mute[static_cast<size_t>(c)].store(false);
        }
        p.sequencer.setPattern(OsbBus::KICK, 0x0001ULL);  // Kick on step 0, off on step 1
        p.sequencer.setPattern(OsbBus::SNARE, 0x0001ULL); // Snare muted!
        p.sequencer.mute[OsbBus::SNARE].store(true);
        p.sequencer.setPattern(OsbBus::BASS1, 0x0003ULL); // Bass1 on steps 0 & 1 with Slide on step 0 -> different pitch on step 1
        p.sequencer.setBassSlidePattern(0, 1ULL);
        p.sequencer.setBassNoteOffset(0, 0, 0);  // note 48
        p.sequencer.setBassNoteOffset(0, 1, 7);  // note 55

        std::array<int, Sequencer::NUM_CHANNELS> lastSt {}; lastSt.fill(-1);
        std::array<int, Sequencer::NUM_CHANNELS> pendM {};  pendM.fill(-1);
        int64_t prevB = -1;
        uint32_t rng = 42u;
        double ppq = 0.0;
        bool sawMutedSnare = false, sawKickOff = false, sawSlideLegato = false;
        // Run 2 steps (~11025 samples @ 120 BPM)
        for (int b = 0; b < 30; ++b)
        {
            juce::MidiBuffer outM;
            TransportSync::process(nullptr, p.sequencer, p.voiceBank, lastSt, prevB, 0.0f,
                                   p.scenes.data(), p.preFillSnapshot, rng, &outM, pendM,
                                   p.visualState, nullptr, 0.0f, 0.0f,
                                   true, ppq, 120.0f, kSr, 512, nullptr);
            bool sawNoteOn55 = false;
            for (const auto m : outM)
            {
                const auto msg = m.getMessage();
                if (msg.isNoteOn() && msg.getChannel() == 10 && msg.getNoteNumber() == MidiMap::SNARE)
                    sawMutedSnare = true;
                if (msg.isNoteOff() && msg.getChannel() == 10 && msg.getNoteNumber() == MidiMap::KICK)
                    sawKickOff = true;
                if (msg.getChannel() == MidiMap::BASS1_CH && msg.isNoteOn() && msg.getNoteNumber() == 55)
                    sawNoteOn55 = true;
                if (msg.getChannel() == MidiMap::BASS1_CH && msg.isNoteOff() && msg.getNoteNumber() == 48 && sawNoteOn55)
                    sawSlideLegato = true;
            }
        }

        // MidiLearn ignores CC 123 (All Notes Off) while armed
        p.midiLearn.toggleLearn(ParamId::MASTER_DRIVE);
        juce::MidiBuffer cc123Buf;
        cc123Buf.addEvent(juce::MidiMessage::allNotesOff(1), 0);
        p.midiLearn.processIncomingMidi(cc123Buf);
        const bool cc123Ignored = p.midiLearn.isLearning(ParamId::MASTER_DRIVE);
        p.midiLearn.toggleLearn(ParamId::MASTER_DRIVE);

        // MidiRouter releases held bass note on CC 123
        juce::MidiBuffer bassIn;
        bassIn.addEvent(juce::MidiMessage::noteOn(MidiMap::BASS1_CH, 48, (juce::uint8)100), 0);
        std::array<int, 2> held { -1, -1 }, prevHeld { -1, -1 };
        MidiRouter::process(bassIn, p.voiceBank, nullptr, 512, nullptr, nullptr, nullptr, nullptr, &held, &prevHeld);
        const bool heldBefore = (held[0] == 48);
        MidiRouter::process(cc123Buf, p.voiceBank, nullptr, 512, nullptr, nullptr, nullptr, nullptr, &held, &prevHeld);
        const bool releasedByCc123 = (held[0] == -1);

        // MIDI_OUT=OFF blocks incoming MIDI Thru
        setParam(p, ParamId::MIDI_OUT, 0.0f);
        juce::AudioBuffer<float> aBuf(2, 256);
        juce::MidiBuffer thruMidi;
        thruMidi.addEvent(juce::MidiMessage::noteOn(10, 36, (juce::uint8)100), 0);
        p.processBlock(aBuf, thruMidi);
        const bool thruBlocked = thruMidi.isEmpty();

        std::printf("  MIDI P0/P1: mutedSnare=%d kickOff=%d slideLegato=%d cc123Ign=%d cc123Rel=%d/%d thruBlk=%d\n",
                    (int)sawMutedSnare, (int)sawKickOff, (int)sawSlideLegato,
                    (int)cc123Ignored, (int)heldBefore, (int)releasedByCc123, (int)thruBlocked);
        ok &= report(!sawMutedSnare && sawKickOff && sawSlideLegato && cc123Ignored && heldBefore && releasedByCc123 && thruBlocked,
                     "Live MIDI Out respects Mute/Solo, 303 Slide legato, Drum NoteOff, CC 123 safety, and blocks Thru when OFF");
    }

    // 5. Export P0-3 & MIDI Export P1: exact 4-bar MIDI bounds (<=15360 + EOT) and zero fractional-BPM G=64 double-hit in WAV export
    {
        Sequencer seq;
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
        {
            seq.setPattern(c, 0);
            seq.solo[static_cast<size_t>(c)].store(false);
        }
        seq.setPattern(OsbBus::KICK, 1ULL << 15);
        seq.setMicroTiming(OsbBus::KICK, 15, 50); // +50% on last step with max swing
        const auto midFile = LoopExporter::exportMidi4Bars(seq, 127.0f, 1.0f);
        bool midiBoundsOk = false, hasEotAt4Bar = false;
        if (midFile.existsAsFile())
        {
            juce::FileInputStream fis(midFile);
            juce::MidiFile mf;
            if (mf.readFrom(fis) && mf.getNumTracks() > 0)
            {
                const auto* tr = mf.getTrack(0);
                double maxTick = 0.0;
                for (int i = 0; i < tr->getNumEvents(); ++i)
                {
                    const auto* ev = tr->getEventPointer(i);
                    maxTick = std::max(maxTick, ev->message.getTimeStamp());
                    if (ev->message.isEndOfTrackMetaEvent() && std::abs(ev->message.getTimeStamp() - 15360.0) < 0.5)
                        hasEotAt4Bar = true;
                }
                midiBoundsOk = (maxTick <= 15360.0);
            }
            midFile.deleteFile();
        }

        // Fractional-sample BPM 127 @ 44.1k with -40% step-0 micro-timing: verify Pass 1 tail has NO Beat-1 double hit!
        auto owner = std::make_unique<OldSchoolBoxProcessor>();
        auto& p = *owner;
        p.prepareToPlay(kSr, 512);
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
        {
            p.sequencer.setPattern(c, 0);
            p.sequencer.solo[static_cast<size_t>(c)].store(false);
            p.sequencer.mute[static_cast<size_t>(c)].store(false);
        }
        p.sequencer.setPatternLength(OsbBus::KICK, 64);
        p.sequencer.setPattern(OsbBus::KICK, 1ULL); // ONLY Beat 1 of Bar 0 (step 0 of 64)
        p.sequencer.setMicroTiming(OsbBus::KICK, 0, -40);
        setParam(p, ParamId::DELAY_MIX, 0.0f);
        setParam(p, ParamId::REVERB_MIX, 0.0f);
        setParam(p, ParamId::MASTER_DRIVE, 0.0f);
        p.currentBpm.store(127.0f);
        const auto wavFile = p.exportMasterWav4Bars(kSr);
        float tailPeak = 99.0f;
        if (wavFile.existsAsFile())
        {
            juce::AudioFormatManager fm;
            fm.registerBasicFormats();
            if (auto r = std::unique_ptr<juce::AudioFormatReader>(fm.createReaderFor(wavFile)))
            {
                const int nTail = std::min<int>(2500, static_cast<int>(r->lengthInSamples));
                juce::AudioBuffer<float> tail(2, nTail);
                r->read(&tail, 0, nTail, r->lengthInSamples - nTail, true, true);
                tailPeak = tail.getMagnitude(0, nTail);
            }
            wavFile.deleteFile();
        }
        std::printf("  Export P0-3/P1: midiBoundsOk=%d hasEot15360=%d wavTailPeak@127bpm=%.5f\n",
                    (int)midiBoundsOk, (int)hasEotAt4Bar, tailPeak);
        ok &= report(midiBoundsOk && hasEotAt4Bar && tailPeak < 0.01f,
                     "MIDI export stays <= 15360 ticks with EOT, and 127 BPM -40% mt WAV export has zero G=64 tail hit");
    }

    // 6. Audio Bus P1-1, P1-2, P1-3, P2-13: SlotOneShotFx tail deadlock fixed, Drive/Clipper HF disengage click-free, AP2x2 bit-match, BassVoice wavefolder DC=0
    {
        // SlotOneShotFx: TransientPunch StepLock releases cleanly and Latch on silence reports hasAudibleTail() == false
        SlotOneShotFx sfx;
        sfx.prepare(kSr);
        sfx.config[0].type.store(SlotOneShotFx::TransientPunch);
        sfx.config[0].mode.store(SlotOneShotFx::StepLock);
        sfx.config[0].mix.store(1.0f);
        sfx.config[0].param.store(0.8f);
        sfx.triggerOneShot(0, 128);
        for (int i = 0; i < 600; ++i)
        {
            float L = (i < 128) ? 0.8f : 0.0f, R = L;
            sfx.processSample(0, L, R, 140.0f, 0);
        }
        const bool stepLockIdle = !sfx.hasAudibleTail(0);
        sfx.config[1].type.store(SlotOneShotFx::FormantCarve);
        sfx.config[1].mode.store(SlotOneShotFx::Latch);
        sfx.config[1].mix.store(1.0f);
        sfx.config[1].param.store(0.6f);
        for (int i = 0; i < 600; ++i)
        {
            float L = 0.0f, R = 0.0f;
            sfx.processSample(1, L, R, 140.0f, 0);
        }
        const bool latchSilentIdle = !sfx.hasAudibleTail(1);

        // MasterDrive & MasterClipper HF disengage click check on 10 kHz sine:
        // Park at 0.0015 (unity through HalfBand2x), then drop to 0.0. Without a disengage ramp,
        // the ~180 deg phase step jumps by > 2x pure-sine slope (~0.80+); with the ramp, max slope stays <= 1.20x sine slope.
        MasterDrive md; md.prepare(kSr);
        MasterClipper mc; mc.prepare(kSr);
        const float maxSineSlope = 0.35f * static_cast<float>(2.0 * Dsp::PI * 10000.0 / kSr);
        float maxMdStep = 0.0f, maxMcStep = 0.0f, prevMd = 0.0f, prevMc = 0.0f;
        for (int i = 0; i < 900; ++i)
        {
            const float x = 0.35f * static_cast<float>(std::sin(2.0 * Dsp::PI * 10000.0 * i / kSr));
            float dL = x, dR = x, cL = x, cR = x;
            const float amt = (i < 400) ? 0.0015f : 0.0f;
            md.process(dL, dR, amt);
            mc.process(cL, cR, amt);
            if (i >= 400 && i < 650)
            {
                maxMdStep = std::max(maxMdStep, std::abs(dL - prevMd));
                maxMcStep = std::max(maxMcStep, std::abs(cL - prevMc));
            }
            prevMd = dL; prevMc = cL;
        }

        // BandIsolator AP2(250)*AP2(2500) exact match vs full 18-biquad unkilled LR4
        BandIsolator isoFull, isoRef;
        isoFull.prepare(kSr); isoRef.prepare(kSr);
        BandIsolator::State st1[2] {}, st2[2] {};
        float aL[512], aR[512], bL[512], bR[512];
        for (int i = 0; i < 512; ++i)
        {
            const float x = 0.4f * static_cast<float>(std::sin(2.0 * Dsp::PI * 300.0 * i / kSr))
                          + 0.3f * static_cast<float>(std::sin(2.0 * Dsp::PI * 2500.0 * i / kSr));
            aL[i] = bL[i] = x; aR[i] = bR[i] = -x;
        }
        isoFull.processBlock(aL, aR, 512, false, false, false);
        isoRef.processAllpassMatchBlock(bL, bR, 512, st1, st2);
        float maxIsoDiff = 0.0f;
        for (int i = 0; i < 512; ++i)
            maxIsoDiff = std::max(maxIsoDiff, std::max(std::abs(aL[i] - bL[i]), std::abs(aR[i] - bR[i])));

        std::printf("  AudioBus P1/P2: sfxIdle=%d/%d mdRatio=%.2fx mcRatio=%.2fx isoApDiff=%.2e\n",
                    (int)stepLockIdle, (int)latchSilentIdle,
                    maxMdStep / maxSineSlope, maxMcStep / maxSineSlope, maxIsoDiff);
        ok &= report(stepLockIdle && latchSilentIdle
                     && maxMdStep <= maxSineSlope * 1.20f && maxMcStep <= maxSineSlope * 1.20f
                     && maxIsoDiff < 1.0e-4f,
                     "SlotOneShotFx clears tail cleanly, Drive/Clipper HF disengage click-free, AP2x2 matches LR4");
    }

    return ok;
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    bool ok = true;
    ok &= checkFastSinAndBass();
    ok &= checkHalfBandAndDrums();
    ok &= checkChannelInserts();
    ok &= checkSamplerBusP0();
    ok &= checkChaosillatorP0();
    ok &= checkMasterChainP0();
    ok &= checkExportAndAuxParity();
    ok &= checkPhase2MasterAndPumping();
    ok &= checkPhase3SamplersAndChaosillator();
    ok &= checkPhase4SlotOneShotFx();
    ok &= checkPhase5AuditClosure();
    ok &= checkAudit2Regressions();
    ok &= checkAudit3Regressions();
    ok &= checkAudit4Regressions();
    std::printf("\n%s: p0_quality_probe\n", ok ? "PASS" : "FAIL");
    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
