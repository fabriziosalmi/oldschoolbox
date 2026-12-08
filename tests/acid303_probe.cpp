#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "voices/BassVoice.h"

namespace
{
constexpr double sampleRate = 44100.0;

struct Metrics
{
    float peak = 0.0f;
    double rms = 0.0;
    double first80msRms = 0.0;
    int zeroCrossings = 0;
    double hfRatio = 0.0;   // resonant emphasis: HF energy / total energy
    bool finite = true;
};

Metrics analyse(const std::vector<float>& audio)
{
    Metrics m;
    double sum = 0.0;
    double early = 0.0;
    double hfSum = 0.0;
    const int earlyCount = std::min<int>(static_cast<int>(audio.size()), static_cast<int>(sampleRate * 0.08));
    float prev = 0.0f;

    // One-pole high-pass @ 800Hz — measures how much energy sits ABOVE the bass
    // fundamental. A working resonant filter pushes a peak up there as the
    // cutoff opens; a dead filter leaves the signal dominated by the fundamental.
    const float aHP = static_cast<float>(std::exp(-2.0 * M_PI * 800.0 / sampleRate));
    float hpPrev = 0.0f, hp = 0.0f;

    for (int i = 0; i < static_cast<int>(audio.size()); ++i)
    {
        const float s = audio[static_cast<size_t>(i)];
        m.finite = m.finite && std::isfinite(s);
        m.peak = std::max(m.peak, std::abs(s));
        sum += static_cast<double>(s) * static_cast<double>(s);
        if (i < earlyCount)
            early += static_cast<double>(s) * static_cast<double>(s);
        if ((s >= 0.0f && prev < 0.0f) || (s < 0.0f && prev >= 0.0f))
            ++m.zeroCrossings;
        prev = s;

        hp = aHP * (hp + s - hpPrev);
        hpPrev = s;
        hfSum += static_cast<double>(hp) * static_cast<double>(hp);
    }

    m.rms = std::sqrt(sum / std::max<size_t>(1, audio.size()));
    m.first80msRms = std::sqrt(early / std::max(1, earlyCount));
    m.hfRatio = std::sqrt(hfSum / std::max<size_t>(1, audio.size())) / std::max(1e-9, m.rms);
    return m;
}

std::vector<float> renderNote(const BassVoice::Params& params, bool accent, float waveMix = 0.0f)
{
    BassVoice voice;
    voice.prepare(sampleRate);
    voice.setWaveMix(waveMix);
    voice.setSubMix(0.0f);
    voice.setParams(params);
    voice.trigger303(48, 1.0f, false, accent);

    std::vector<float> audio(static_cast<size_t>(sampleRate * 0.45));
    for (auto& s : audio)
        s = voice.tick();
    return audio;
}

bool check(bool ok, const char* name)
{
    std::printf("%s: %s\n", name, ok ? "ok" : "FAIL");
    return ok;
}

// Mean frequency over [startSec, endSec) from the rising zero crossings (linear interpolation).
// The settings below keep one rising crossing per period: low cutoff, no resonance.
double pitchHz(const std::vector<float>& audio, double startSec, double endSec)
{
    const int start = static_cast<int>(startSec * sampleRate);
    const int end = std::min(static_cast<int>(endSec * sampleRate), static_cast<int>(audio.size()));
    double first = -1.0, last = -1.0;
    int crossings = 0;
    for (int i = std::max(1, start); i < end; ++i)
    {
        const float a = audio[static_cast<size_t>(i - 1)];
        const float b = audio[static_cast<size_t>(i)];
        if (a < 0.0f && b >= 0.0f)
        {
            const double t = (i - 1) + static_cast<double>(a) / static_cast<double>(a - b);
            if (first < 0.0) first = t;
            last = t;
            ++crossings;
        }
    }
    return crossings >= 2 ? (crossings - 1) * sampleRate / (last - first) : 0.0;
}

// Two notes one 16th apart at 130 BPM, as the sequencer plays them: the first is gated off at
// 50% (unless the second slides into it), the second starts at 115.4 ms.
constexpr double stepSec = 60.0 / 130.0 / 4.0;

std::vector<float> renderPair(const BassVoice::Params& params, int note1, int note2, bool slide)
{
    BassVoice voice;
    voice.prepare(sampleRate);
    voice.setWaveMix(0.0f);
    voice.setSubMix(0.0f);
    voice.setParams(params);
    voice.trigger303(note1, 1.0f, false, false);
    std::vector<float> audio(static_cast<size_t>(sampleRate * 0.40));
    const int gateOff = static_cast<int>(sampleRate * stepSec * 0.5);
    const int second = static_cast<int>(sampleRate * stepSec);
    for (int i = 0; i < static_cast<int>(audio.size()); ++i)
    {
        if (i == gateOff && !slide)
            voice.noteOff();
        if (i == second)
            voice.trigger303(note2, 1.0f, slide, false);
        audio[static_cast<size_t>(i)] = voice.tick();
    }
    return audio;
}

// Spectral brightness of [startSec, endSec): RMS of the first difference over RMS of the signal.
// Level-independent, so the legato amp bump (ampEnv >= 0.78) does not count as a brighter filter.
double brightness(const std::vector<float>& audio, double startSec, double endSec)
{
    const int start = std::max(1, static_cast<int>(startSec * sampleRate));
    const int end = std::min(static_cast<int>(endSec * sampleRate), static_cast<int>(audio.size()));
    double sig = 0.0, dif = 0.0;
    for (int i = start; i < end; ++i)
    {
        const double s = audio[static_cast<size_t>(i)];
        const double d = s - static_cast<double>(audio[static_cast<size_t>(i - 1)]);
        sig += s * s;
        dif += d * d;
    }
    return std::sqrt(dif / std::max(1e-30, sig));
}
}

int main()
{
    BassVoice::Params lowRes { 420.0f, 0.12f, 0.45f, 0.22f, 0.0f };
    BassVoice::Params highRes { 420.0f, 0.88f, 0.45f, 0.22f, 0.0f };
    BassVoice::Params accentParams { 420.0f, 0.62f, 0.55f, 0.20f, 0.85f };

    const auto normalAudio = renderNote(accentParams, false);
    const auto accentAudio = renderNote(accentParams, true);
    const auto lowResAudio = renderNote(lowRes, false);
    const auto highResAudio = renderNote(highRes, false);

    const auto normal = analyse(normalAudio);
    const auto accent = analyse(accentAudio);
    const auto low = analyse(lowResAudio);
    const auto high = analyse(highResAudio);

    BassVoice slide;
    slide.prepare(sampleRate);
    slide.setParams({ 360.0f, 0.70f, 0.55f, 0.28f, 0.75f });
    slide.trigger303(48, 1.0f, false, true);
    std::vector<float> slideAudio(static_cast<size_t>(sampleRate * 0.35));
    for (int i = 0; i < static_cast<int>(slideAudio.size()); ++i)
    {
        if (i == static_cast<int>(sampleRate * 0.10))
            slide.trigger303(60, 1.0f, true, false);
        slideAudio[static_cast<size_t>(i)] = slide.tick();
    }
    const auto slideMetrics = analyse(slideAudio);

    std::printf("normal early_rms=%.6f peak=%.6f zc=%d\n", normal.first80msRms, normal.peak, normal.zeroCrossings);
    std::printf("accent early_rms=%.6f peak=%.6f zc=%d\n", accent.first80msRms, accent.peak, accent.zeroCrossings);
    std::printf("low_res  rms=%.6f peak=%.6f zc=%d hf=%.4f\n", low.rms, low.peak, low.zeroCrossings, low.hfRatio);
    std::printf("high_res rms=%.6f peak=%.6f zc=%d hf=%.4f\n", high.rms, high.peak, high.zeroCrossings, high.hfRatio);
    std::printf("slide    rms=%.6f peak=%.6f zc=%d\n", slideMetrics.rms, slideMetrics.peak, slideMetrics.zeroCrossings);
    std::printf("reso emphasis ratio hf_high/hf_low = %.3f\n", high.hfRatio / std::max(1e-9, low.hfRatio));

    bool ok = true;
    ok &= check(normal.finite && accent.finite && low.finite && high.finite && slideMetrics.finite, "finite output");
    ok &= check(accent.first80msRms > normal.first80msRms * 1.18, "accent lift");
    // A real resonant filter must visibly reshape the spectrum when the reso
    // knob is opened — not just nudge the level by a few percent. Cranking reso
    // 0.12 → 0.88 should push substantially more energy into the resonant band.
    ok &= check(high.hfRatio > low.hfRatio * 1.6, "resonance reshapes spectrum");
    ok &= check(high.zeroCrossings > low.zeroCrossings * 1.25, "resonance adds HF motion");
    ok &= check(slideMetrics.peak > 0.04f && slideMetrics.peak < 0.98f, "slide bounded");

    // Only a slid note glides. C3 -> C4, measured 5-25 ms into the second note: a plain note is
    // at 261.6 Hz from its start; a slid one is still on its way up (45 ms RC).
    {
        const BassVoice::Params dry { 700.0f, 0.0f, 0.0f, 1.0f, 0.0f };
        const double target = 440.0 * std::pow(2.0, (60 - 69) / 12.0);
        const auto plain = renderPair(dry, 48, 60, false);
        const auto slid = renderPair(dry, 48, 60, true);
        const double plainHz = pitchHz(plain, stepSec + 0.005, stepSec + 0.025);
        const double slidHz = pitchHz(slid, stepSec + 0.005, stepSec + 0.025);
        const double settledHz = pitchHz(slid, 0.30, 0.40);
        std::printf("glide C3->C4 5-25 ms: plain %.1f Hz, slid %.1f Hz, slid settled %.1f Hz (target %.1f)\n",
                    plainHz, slidHz, settledHz, target);
        ok &= check(std::abs(plainHz / target - 1.0) < 0.02, "plain note starts at its own pitch");
        ok &= check(slidHz < 0.8 * target, "slid note glides");
        ok &= check(std::abs(settledHz / target - 1.0) < 0.02, "slid note reaches its pitch");
    }

    // A slid note keeps the running filter envelope: the filter goes on closing through the slide
    // instead of reopening. Same note slid into itself, brightness 5-25 ms after the slide against
    // the 20 ms before it.
    {
        const BassVoice::Params swept { 300.0f, 0.30f, 0.80f, 0.50f, 0.0f };
        const auto slid = renderPair(swept, 48, 48, true);
        const double before = brightness(slid, stepSec - 0.020, stepSec);
        const double after = brightness(slid, stepSec + 0.005, stepSec + 0.025);
        std::printf("slide filter env: brightness before %.4f, after %.4f, ratio %.3f\n",
                    before, after, after / before);
        ok &= check(after < before * 1.05, "slid note does not reopen the filter");
    }

    // The accent filter sweep time constant follows resonance: 15 ms * (1 + 2 * reso), at any rate.
    for (const double sr : { 44100.0, 96000.0 })
    {
        for (const float reso : { 0.30f, 0.75f })
        {
            BassVoice voice;
            voice.prepare(sr);
            voice.setParams({ 420.0f, reso, 0.5f, 0.3f, 0.8f });
            const double tau = voice.accentSweepTauSec();
            const double expected = 0.015 * (1.0 + 2.0 * reso);
            std::printf("accent sweep tau @ %.0f Hz reso %.2f: %.2f ms (expected %.2f ms)\n",
                        sr, reso, tau * 1000.0, expected * 1000.0);
            ok &= check(std::abs(tau - expected) < 0.0005, "accent sweep tau follows resonance");
        }
    }

    return ok ? EXIT_SUCCESS : EXIT_FAILURE;
}
