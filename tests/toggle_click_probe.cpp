#include <memory>
// Click probe for on/off toggles (channel mute/unmute, TIGHT, MONO <120, KILL SUB).
//
// Method: render two identical processors; flip the toggle in one of them at a
// block boundary where the kick is loud. The residual (toggled - reference) is
// exactly what the toggle added or removed. A hard switch makes the residual
// jump from 0 to the full signal in one sample, so its first difference is as
// large as the residual itself (ratio ~1). A click-free ramp spreads the change
// over milliseconds, so the ratio stays near the signal's own slope (<< 1).

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <vector>
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "core/ParamIds.h"

namespace
{
constexpr double kSr = 44100.0;
constexpr int kBlock = 64;
constexpr int kTotalBlocks = 1500; // ~2.2 s, covers the scanned beat plus the 30 ms window
constexpr float kMaxRatio = 1.0f;
// A hard switch puts its whole jump on the first samples after the toggle.
constexpr float kMaxOnsetRatio = 0.10f;

void setParam(OldSchoolBoxProcessor& p, const char* id, float value)
{
    auto* param = p.apvts.getParameter(id);
    if (param == nullptr) { std::fprintf(stderr, "missing param %s\n", id); std::abort(); }
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

void setupKickOnly(OldSchoolBoxProcessor& p, float kickPan)
{
    p.prepareToPlay(kSr, kBlock);
    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
    {
        p.sequencer.setPattern(ch, 0);
        p.sequencer.mute[static_cast<size_t>(ch)].store(false);
        p.sequencer.solo[static_cast<size_t>(ch)].store(false);
        p.sequencer.humanize[static_cast<size_t>(ch)].store(false);
        p.sequencer.autoVar[static_cast<size_t>(ch)].store(false);
        p.sequencer.setPatternLength(ch, 16);
    }
    for (int s = 0; s < 16; s += 4) p.sequencer.setStep(OsbBus::KICK, s, true);
    setParam(p, ParamId::pan(OsbBus::KICK), kickPan);
    setParam(p, ParamId::CHAOS_ENABLE, 0.0f);
    setParam(p, ParamId::AUTO_ENABLE, 0.0f);
    setParam(p, ParamId::DELAY_MIX, 0.0f);
    setParam(p, ParamId::REVERB_MIX, 0.0f);
    setParam(p, ParamId::TIGHT, 0.0f);
    setParam(p, ParamId::MONO_SUB, 0.0f);
    setParam(p, ParamId::ISO_KILL_LOW, 0.0f);
    setParam(p, ParamId::ISO_KILL_MID, 0.0f);
    setParam(p, ParamId::ISO_KILL_HIGH, 0.0f);
    p.currentBpm.store(128.0f);
    p.internalPlay.store(true);
}

using Action = std::function<void(OldSchoolBoxProcessor&)>;

std::vector<float> render(OldSchoolBoxProcessor& p, int toggleBlock, const Action& act, std::vector<float>* right)
{
    std::vector<float> out;
    out.reserve(static_cast<size_t>(kTotalBlocks * kBlock));
    juce::AudioBuffer<float> buf(2, kBlock);
    juce::MidiBuffer midi;
    for (int b = 0; b < kTotalBlocks; ++b)
    {
        if (b == toggleBlock && act) act(p);
        buf.clear();
        midi.clear();
        p.processBlock(buf, midi);
        for (int i = 0; i < kBlock; ++i)
        {
            out.push_back(buf.getSample(0, i));
            if (right) right->push_back(buf.getSample(1, i));
        }
    }
    return out;
}

struct Case
{
    const char* name;
    float kickPan;
    Action pre;   // applied to both processors at block 0
    Action flip;  // applied to the toggled processor only
    Action after; // optional: applied to the toggled one 12 ms later (momentary release)
};

bool runCase(const Case& c)
{
    // Pass 1: find a block boundary where the kick is loud (second beat).
    auto probeOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack
    auto& probe = *probeOwner;
    setupKickOnly(probe, c.kickPan);
    std::vector<float> scanR;
    const auto scan = render(probe, 0, nullptr, &scanR); // scan without pre so a muted kick is still located
    const int beatSamples = static_cast<int>(kSr * 60.0 / 128.0);
    int bestBlock = 0; float bestAmp = 0.0f;
    const int scanEnd = std::min((beatSamples * 3) / kBlock, kTotalBlocks - 1 - static_cast<int>(0.050 * kSr) / kBlock);
    for (int b = (beatSamples * 2) / kBlock; b < scanEnd; ++b)
    {
        const auto i = static_cast<size_t>(b * kBlock);
        const float a = std::abs(scan[i]) + std::abs(scanR[i]);
        if (a > bestAmp) { bestAmp = a; bestBlock = b; }
    }

    auto refOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack

    auto& ref = *refOwner;

    auto togOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack

    auto& tog = *togOwner;
    setupKickOnly(ref, c.kickPan);
    setupKickOnly(tog, c.kickPan);
    std::vector<float> refR, togR;
    const auto refL = render(ref, 0, c.pre, &refR);

    const int afterBlock = bestBlock + static_cast<int>(0.012 * kSr) / kBlock;
    std::vector<float> outL;
    {
        juce::AudioBuffer<float> buf(2, kBlock);
        juce::MidiBuffer midi;
        if (c.pre) c.pre(tog);
        for (int b = 0; b < kTotalBlocks; ++b)
        {
            if (b == bestBlock) c.flip(tog);
            if (c.after && b == afterBlock) c.after(tog);
            buf.clear(); midi.clear();
            tog.processBlock(buf, midi);
            for (int i = 0; i < kBlock; ++i) { outL.push_back(buf.getSample(0, i)); togR.push_back(buf.getSample(1, i)); }
        }
    }

    const size_t t0 = static_cast<size_t>(bestBlock * kBlock);
    double preResidual = 0.0;
    for (size_t i = 0; i < t0; ++i)
        preResidual = std::max({ preResidual, (double) std::abs(outL[i] - refL[i]), (double) std::abs(togR[i] - refR[i]) });

    const size_t win = static_cast<size_t>(0.030 * kSr);
    double maxRes = 0.0, maxStep = 0.0, maxRef = 0.0, maxRefStep = 0.0, onsetStep = 0.0;
    for (size_t i = t0; i < std::min(outL.size(), t0 + win); ++i)
    {
        for (int chn = 0; chn < 2; ++chn)
        {
            const auto& a = chn == 0 ? outL : togR;
            const auto& r = chn == 0 ? refL : refR;
            const double res  = a[i] - r[i];
            const double prev = a[i - 1] - r[i - 1];
            maxRes  = std::max(maxRes, std::abs(res));
            maxStep = std::max(maxStep, std::abs(res - prev));
            if (i < t0 + 4) onsetStep = std::max(onsetStep, std::abs(res - prev));
            maxRef  = std::max(maxRef, (double) std::abs(r[i]));
            maxRefStep = std::max(maxRefStep, (double) std::abs(r[i] - r[i - 1]));
            // The untouched kick-only render is the natural slope reference when the
            // reference itself is silent (unmute).
            const auto& n = chn == 0 ? scan : scanR;
            maxRefStep = std::max(maxRefStep, (double) std::abs(n[i] - n[i - 1]));
        }
    }
    // A click is an edge sharper than anything the music itself has in the window.
    const double ratio = maxRefStep > 1.0e-6 ? maxStep / maxRefStep : 1.0e9;
    const double onset = maxRefStep > 1.0e-6 ? onsetStep / maxRefStep : 1.0e9;
    const bool ok = preResidual < 1.0e-6 && maxRes > 1.0e-3 && ratio < kMaxRatio && onset < kMaxOnsetRatio;
    std::printf("%s %-22s toggle@%5zu  ref=%.3f  residual=%.4f  maxStep=%.5f  refStep=%.5f  ratio=%.3f  onset=%.3f  (pre=%.1e, limits %.2f/%.2f)\n",
                ok ? "PASS" : "FAIL", c.name, t0, maxRef, maxRes, maxStep, maxRefStep, ratio, onset, preResidual, kMaxRatio, kMaxOnsetRatio);
    return ok;
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    auto mute   = [](bool m) { return [m](OldSchoolBoxProcessor& p) { p.sequencer.mute[OsbBus::KICK].store(m); }; };
    auto param  = [](const char* id, float v) { return [id, v](OldSchoolBoxProcessor& p) { setParam(p, id, v); }; };
    auto kill   = [](bool k) { return [k](OldSchoolBoxProcessor& p) { p.killSubHeld.store(k); }; };
    auto xy     = [](bool e) { return [e](OldSchoolBoxProcessor& p) { p.chaosillator.padX.store(0.25f); p.chaosillator.padY.store(0.6f); p.chaosillator.engaged.store(e); }; };

    const Case cases[] = {
        { "kick mute",        0.5f, nullptr,         mute(true),                    nullptr },
        { "kick unmute",      0.5f, mute(true),      mute(false),                   nullptr },
        { "kick solo other",  0.5f, nullptr,         [](OldSchoolBoxProcessor& p) { p.sequencer.solo[OsbBus::SNARE].store(true); }, nullptr },
        { "TIGHT on",         0.5f, nullptr,         param(ParamId::TIGHT, 1.0f),   nullptr },
        { "TIGHT off",        0.5f, param(ParamId::TIGHT, 1.0f), param(ParamId::TIGHT, 0.0f), nullptr },
        { "MONO<120 on",      0.0f, nullptr,         param(ParamId::MONO_SUB, 1.0f), nullptr },
        { "MONO<120 off",     0.0f, param(ParamId::MONO_SUB, 1.0f), param(ParamId::MONO_SUB, 0.0f), nullptr },
        { "KILL SUB press",   0.5f, nullptr,         kill(true),                    nullptr },
        { "KILL SUB release", 0.5f, nullptr,         kill(true),                    kill(false) },
        { "ISO LOW kill",     0.5f, nullptr,         param(ParamId::ISO_KILL_LOW,  1.0f), nullptr },
        { "ISO LOW unkill",   0.5f, param(ParamId::ISO_KILL_LOW,  1.0f), param(ParamId::ISO_KILL_LOW,  0.0f), nullptr },
        { "ISO MID kill",     0.5f, nullptr,         param(ParamId::ISO_KILL_MID,  1.0f), nullptr },
        { "ISO MID unkill",   0.5f, param(ParamId::ISO_KILL_MID,  1.0f), param(ParamId::ISO_KILL_MID,  0.0f), nullptr },
        { "ISO HIGH kill",    0.5f, nullptr,         param(ParamId::ISO_KILL_HIGH, 1.0f), nullptr },
        { "ISO HIGH unkill",  0.5f, param(ParamId::ISO_KILL_HIGH, 1.0f), param(ParamId::ISO_KILL_HIGH, 0.0f), nullptr },
        { "XY pad engage",    0.5f, nullptr,         xy(true),                      nullptr },
        { "XY pad release",   0.5f, nullptr,         xy(true),                      xy(false) },
    };

    int failures = 0;
    for (const auto& c : cases)
        if (!runCase(c)) ++failures;
    if (failures) { std::fprintf(stderr, "%d toggle(s) click\n", failures); return 1; }
    std::printf("PASS: all toggles click-free\n");
    return 0;
}
