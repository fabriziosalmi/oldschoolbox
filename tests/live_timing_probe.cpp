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
        p.sequencer.solo[static_cast<size_t>(ch)].store(false);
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

bool testSprint3LiveDjPerformance()
{
    auto owner = std::make_unique<OldSchoolBoxProcessor>();
    auto& p = *owner;
    p.prepareToPlay(kSr, 256);
    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
    {
        p.sequencer.mute[static_cast<size_t>(ch)].store(false);
        p.sequencer.solo[static_cast<size_t>(ch)].store(false);
    }
    p.sequencer.quantizeMode.store(2); // 1B bar boundary
    p.currentBpm.store(150.0f);        // 1 bar = 1.60 s = 70560 samples
    p.internalPlay.store(true);

    // Capture Scene B with MASTER_DRIVE = 0.85, then return to 0.05
    setParam(p, ParamId::MASTER_DRIVE, 0.85f);
    Scenes::capture(p.scenes[1], p.sequencer);
    p.captureSceneParams(1);
    setParam(p, ParamId::MASTER_DRIVE, 0.05f);

    juce::AudioBuffer<float> buf(2, 256);
    juce::MidiBuffer midi;

    // Advance 0.5 s into bar 0
    for (int i = 0; i < 86; ++i) { buf.clear(); midi.clear(); p.processBlock(buf, midi); }
    const uint64_t kickPatBefore = p.sequencer.getPattern(OsbBus::KICK);

    // Queue: Quick-Slot 2 on KICK, Mute Group ACID ONLY (0x3F), and Scene B (1)
    p.sequencer.queuedQuickSlot[OsbBus::KICK].store(2, std::memory_order_release);
    p.sequencer.queueMuteGroup(0x3Fu);
    p.sequencer.queuedScene.store(1, std::memory_order_release);

    // Mid-bar 0: none of the quantized actions should have fired yet!
    buf.clear(); midi.clear(); p.processBlock(buf, midi);
    const bool heldMidBar = (p.sequencer.getPattern(OsbBus::KICK) == kickPatBefore)
                         && !p.sequencer.mute[OsbBus::KICK].load()
                         && (p.apvts.getRawParameterValue(ParamId::MASTER_DRIVE)->load() < 0.20f);

    // Advance past bar 1 boundary (another ~1.3 s) WITHOUT any UI timer
    for (int i = 0; i < 230; ++i) { buf.clear(); midi.clear(); p.processBlock(buf, midi); }

    const bool qSlotFired  = (p.sequencer.appliedQuickSlot[OsbBus::KICK].load() == 2);
    const bool muteGrpOk   = p.sequencer.mute[OsbBus::KICK].load()
                          && p.sequencer.mute[OsbBus::SNARE].load()
                          && !p.sequencer.mute[OsbBus::BASS1].load()
                          && !p.sequencer.mute[OsbBus::BASS2].load();
    const float driveAfter = p.apvts.getRawParameterValue(ParamId::MASTER_DRIVE)->load();
    const bool sceneAudioOk = (std::abs(driveAfter - 0.85f) < 0.02f);

    // Dynamic Hold-to-Fill 1/32 Stutter Roll on empty Snare pattern
    p.sequencer.mute[OsbBus::SNARE].store(false);
    p.sequencer.setPattern(OsbBus::SNARE, 0);
    p.sequencer.solo[OsbBus::SNARE].store(true);
    p.sequencer.fillRollMode.store(3); // 1/32 stutter
    p.sequencer.fillHeld.store(true);
    p.bpmNudgePercent.store(2.0f);
    float rollPeak = 0.0f;
    for (int i = 0; i < 40; ++i)
    {
        buf.clear(); midi.clear();
        p.processBlock(buf, midi);
        for (int s = 0; s < 256; ++s)
            rollPeak = std::max(rollPeak, std::abs(buf.getSample(0, s)));
    }
    p.sequencer.fillHeld.store(false);
    p.bpmNudgePercent.store(0.0f);
    const bool fillRollOk = (rollPeak > 0.05f);

    const bool ok = heldMidBar && qSlotFired && muteGrpOk && sceneAudioOk && fillRollOk;
    std::printf("%s %-22s heldMid=%d qSlot=%d muteGrp=%d sceneAudio=%.2f fillRollPeak=%.3f\n",
                ok ? "PASS" : "FAIL", "Sprint3 DJ Live",
                heldMidBar, qSlotFired, muteGrpOk, driveAfter, rollPeak);
    return ok;
}

bool testQuantizeSubBarBoundaries()
{
    // Non-aligned block size (512 @ 44100 Hz, 160 BPM): beat & half-bar boundaries
    // fall mid-block, verifying half-open [ppqStart, ppqEnd) never misses 1/4 or 1/2B.
    auto owner = std::make_unique<OldSchoolBoxProcessor>();
    auto& p = *owner;
    constexpr double sr = 44100.0;
    constexpr int blk = 512;
    p.prepareToPlay(sr, blk);
    p.currentBpm.store(160.0f);
    p.internalPlay.store(true);

    juce::AudioBuffer<float> buf(2, blk);
    juce::MidiBuffer midi;

    // Advance 5 blocks into bar 0 (past beat 0, before beat 1 at 16537 samples ~ block 32)
    for (int i = 0; i < 5; ++i)
    {
        buf.clear(); midi.clear();
        p.processBlock(buf, midi);
    }

    // Test 1/4 beat (qntMode == 1): queue mute mask 0x01 via Ch 16 CC 110, must fire around beat 1 (< 40 blocks)
    p.sequencer.quantizeMode.store(1);
    {
        buf.clear(); midi.clear();
        midi.addEvent(juce::MidiMessage::controllerEvent(16, 110, 0x01), 0);
        p.processBlock(buf, midi);
    }
    int beatFireBlock = -1;
    for (int b = 1; b <= 50; ++b)
    {
        buf.clear(); midi.clear();
        p.processBlock(buf, midi);
        if (p.sequencer.mute[0].load()) { beatFireBlock = b; break; }
    }
    const bool beatOk = (beatFireBlock >= 20 && beatFireBlock <= 35);

    // Test 1/2B half-bar (qntMode == 3): queue mute mask 0x02 via Ch 16 CC 110, must fire at beat 2 (~32 blocks later)
    p.sequencer.quantizeMode.store(3);
    {
        buf.clear(); midi.clear();
        midi.addEvent(juce::MidiMessage::controllerEvent(16, 110, 0x02), 0);
        p.processBlock(buf, midi);
    }
    int halfBarFireBlock = -1;
    for (int b = 1; b <= 60; ++b)
    {
        buf.clear(); midi.clear();
        p.processBlock(buf, midi);
        if (p.sequencer.mute[1].load() && !p.sequencer.mute[0].load()) { halfBarFireBlock = b; break; }
    }
    const bool halfBarOk = (halfBarFireBlock >= 20 && halfBarFireBlock <= 40);

    const bool ok = beatOk && halfBarOk;
    std::printf("%s %-22s beatBlk=%d (exp 20..35) halfBarBlk=%d (exp 20..40)\n",
                ok ? "PASS" : "FAIL", "QNT 1/4 & 1/2B", beatFireBlock, halfBarFireBlock);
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
    if (!testSprint3LiveDjPerformance()) ++fails;
    if (!testQuantizeSubBarBoundaries()) ++fails;
    if (fails) { std::fprintf(stderr, "%d timing check(s) failed\n", fails); return 1; }
    std::printf("PASS: live MIDI, Chaos timing, and DJ Live performance verified\n");
    return 0;
}
