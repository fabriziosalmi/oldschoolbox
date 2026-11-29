// Live-playing timing probe: verifies sample-accurate incoming MIDI and Chaos
// slice scheduling regardless of host audio buffer size.
//
// Pre-fix bug: MidiRouter dispatched all notes at sample 0 of the buffer, and
// ChaosSampleBus::onStep ran once per buffer at sample 0, creating up to 1 buffer
// of timing jitter (e.g. 11.6 ms at 512 samples / 44.1 kHz).

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <vector>
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "core/BusLayout.h"
#include "core/ParamIds.h"

namespace
{
constexpr double kSr = 44100.0;

void setParam(OldSchoolBoxProcessor& p, const char* id, float value)
{
    auto* param = p.apvts.getParameter(id);
    if (param == nullptr) { std::fprintf(stderr, "missing param %s\n", id); std::abort(); }
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

bool testMidiInputSampleAccurate(int channel, int note, int samplePos, const char* label)
{
    auto owner = std::make_unique<OldSchoolBoxProcessor>();
    auto& p = *owner;
    p.prepareToPlay(kSr, 512);
    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
    {
        p.sequencer.setPattern(ch, 0);
        p.sequencer.solo[static_cast<size_t>(ch)].store(false, std::memory_order_relaxed);
    }
    setParam(p, ParamId::CHAOS_ENABLE, 0.0f);
    setParam(p, ParamId::DELAY_MIX, 0.0f);
    setParam(p, ParamId::REVERB_MIX, 0.0f);
    p.internalPlay.store(false);

    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(channel, note, 1.0f), samplePos);
    buf.clear();
    p.processBlock(buf, midi);

    float prePeak = 0.0f;
    int firstNonZero = -1;
    for (int i = 0; i < samplePos; ++i)
    {
        const float a = std::max(std::abs(buf.getSample(0, i)), std::abs(buf.getSample(1, i)));
        prePeak = std::max(prePeak, a);
        if (firstNonZero < 0 && a > 1.0e-5f) firstNonZero = i;
    }
    float postPeak = 0.0f;
    for (int i = samplePos; i < 512; ++i)
        postPeak = std::max(postPeak, std::max(std::abs(buf.getSample(0, i)), std::abs(buf.getSample(1, i))));

    const bool ok = (prePeak < 1.0e-5f) && (postPeak > 0.01f);
    std::printf("%s %-22s req@%d  firstNonZero=%d  prePeak=%.2e  postPeak=%.3f\n",
                ok ? "PASS" : "FAIL", label, samplePos, firstNonZero, prePeak, postPeak);
    return ok;
}

std::vector<float> renderChaosOnly(int blockSize, int totalSamples)
{
    auto owner = std::make_unique<OldSchoolBoxProcessor>();
    auto& p = *owner;
    p.prepareToPlay(kSr, blockSize);
    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
    {
        p.sequencer.setPattern(ch, 0);
        p.sequencer.setPatternLength(ch, 16);
    }
    setParam(p, ParamId::CHAOS_ENABLE, 1.0f);
    setParam(p, ParamId::CHAOS_DENSITY, 1.0f);
    setParam(p, ParamId::CHAOS_VOL, 1.0f);
    setParam(p, ParamId::DELAY_MIX, 0.0f);
    setParam(p, ParamId::REVERB_MIX, 0.0f);
    setParam(p, ParamId::COMP_AMOUNT, 0.0f);
    setParam(p, ParamId::MASTER_DRIVE, 0.0f);
    p.currentBpm.store(128.0f);
    p.internalPlay.store(true);

    std::vector<float> out;
    out.reserve(static_cast<size_t>(totalSamples));
    juce::AudioBuffer<float> buf(2, blockSize);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < totalSamples; pos += blockSize)
    {
        buf.clear();
        midi.clear();
        p.processBlock(buf, midi);
        for (int i = 0; i < blockSize && pos + i < totalSamples; ++i)
            out.push_back(std::max(std::abs(buf.getSample(0, i)), std::abs(buf.getSample(1, i))));
    }
    return out;
}

bool testChaosSampleAccurate()
{
    constexpr int total = 44100; // 1.0 s (~8.5 sixteenth notes at 128 BPM)
    const auto ref64  = renderChaosOnly(64, total);
    const auto test1k = renderChaosOnly(1024, total);

    // Find the first onset after sample 2000 (step >= 1, since step 0 is at sample 0)
    auto findOnset = [](const std::vector<float>& v, int start) {
        for (int i = start; i < static_cast<int>(v.size()); ++i)
            if (v[static_cast<size_t>(i)] > 0.005f) return i;
        return -1;
    };

    // Skip step 0's tail: find the 2nd step boundary onset around sample ~5168 (128 BPM 16th)
    const int oRef  = findOnset(ref64,  4500);
    const int oTest = findOnset(test1k, 4500);
    const int jitter = (oRef >= 0 && oTest >= 0) ? std::abs(oRef - oTest) : 99999;
    const bool ok = (oRef >= 4500 && oTest >= 4500 && jitter <= 2);
    std::printf("%s %-22s onset@64=%d  onset@1024=%d  jitter=%d samples (limit 2)\n",
                ok ? "PASS" : "FAIL", "Chaos slice timing", oRef, oTest, jitter);
    return ok;
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    int fails = 0;
    if (!testMidiInputSampleAccurate(10, MidiMap::KICK, 300, "MIDI in kick")) ++fails;
    if (!testMidiInputSampleAccurate(MidiMap::BASS1_CH, 48, 350, "MIDI in bass1")) ++fails;
    if (!testChaosSampleAccurate()) ++fails;
    if (fails) { std::fprintf(stderr, "%d timing check(s) failed\n", fails); return 1; }
    std::printf("PASS: live MIDI and Chaos timing sample-accurate\n");
    return 0;
}
