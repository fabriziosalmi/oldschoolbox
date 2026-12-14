#include <algorithm>
#include <cstring>
#include <vector>
#include <memory>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstdint>
#include <cmath>
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "core/FactoryPresets.h"
#include "core/LoopExporter.h"
#include "core/MidiControllerPresets.h"
#include "core/ParamIds.h"
#include "core/UpdateChecker.h"
#include "core/UserPrefs.h"

#define CHECK(cond) do { \
    if (!(cond)) { \
        std::fprintf(stderr, "FAIL (%s:%d): %s\n", __FILE__, __LINE__, #cond); \
        std::abort(); \
    } \
} while (0)

static void testBassNoteOffsetsAndPersistence()
{
    auto procAOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack
    auto& procA = *procAOwner;

    // Verify clamp boundaries (-24..+24)
    procA.sequencer.setBassNoteOffset(0, 0, -50);
    CHECK(procA.sequencer.getBassNoteOffset(0, 0) == -24);
    procA.sequencer.setBassNoteOffset(0, 1, 50);
    CHECK(procA.sequencer.getBassNoteOffset(0, 1) == 24);

    // Write custom melody on both bass channels across 64 steps
    for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
    {
        procA.sequencer.setBassNoteOffset(0, s, static_cast<int8_t>((s % 25) - 12));
        procA.sequencer.setBassNoteOffset(1, s, static_cast<int8_t>(12 - (s % 25)));
    }

    // Serialize state
    juce::MemoryBlock stateBlob;
    procA.getStateInformation(stateBlob);
    CHECK(stateBlob.getSize() > 0);

    // Restore into a fresh processor instance
    auto procBOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack
    auto& procB = *procBOwner;
    procB.setStateInformation(stateBlob.getData(), static_cast<int>(stateBlob.getSize()));

    for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
    {
        const int8_t exp0 = static_cast<int8_t>((s % 25) - 12);
        const int8_t exp1 = static_cast<int8_t>(12 - (s % 25));
        CHECK(procB.sequencer.getBassNoteOffset(0, s) == exp0);
        CHECK(procB.sequencer.getBassNoteOffset(1, s) == exp1);
    }

    std::printf("PASS: bassNoteOffsets clamp + state round-trip (64 steps x 2 bass)\n");
}

static void testAuditionAndInternalClock()
{
    auto procOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack
    auto& proc = *procOwner;
    proc.prepareToPlay(44100.0, 256);

    juce::AudioBuffer<float> buf(2, 256);
    juce::MidiBuffer midi;

    // 1. Audition trigger while transport is stopped must produce audio
    proc.voiceBank.requestTrigger(OsbBus::KICK);
    buf.clear();
    proc.processBlock(buf, midi);
    float peakAudition = buf.getMagnitude(0, 256);
    CHECK(peakAudition > 0.01f);

    // 2. Internal clock without DAW AudioPlayHead must advance steps and produce audio
    proc.currentBpm.store(120.0f, std::memory_order_relaxed);
    proc.internalPlay.store(true, std::memory_order_release);

    float maxPeak = 0.0f;
    int maxStepSeen = -1;
    // Run ~0.6s (about 5 sixteenth-notes at 120 BPM)
    for (int b = 0; b < 100; ++b)
    {
        buf.clear();
        midi.clear();
        proc.processBlock(buf, midi);
        maxPeak = std::max(maxPeak, buf.getMagnitude(0, 256));
        maxStepSeen = std::max(maxStepSeen, proc.sequencer.currentSteps[0].load(std::memory_order_acquire));
    }
    CHECK(proc.sequencer.isPlaying.load(std::memory_order_acquire) == true);
    CHECK(maxStepSeen >= 3);
    CHECK(maxPeak > 0.05f);

    // 3. Stopping internal clock must reset sequencer playhead
    proc.internalPlay.store(false, std::memory_order_release);
    buf.clear();
    proc.processBlock(buf, midi);
    CHECK(proc.sequencer.isPlaying.load(std::memory_order_acquire) == false);
    CHECK(proc.sequencer.currentSteps[0].load(std::memory_order_acquire) == -1);

    std::printf("PASS: audition (peak=%.3f) + internal clock (maxStep=%d, peak=%.3f)\n",
                peakAudition, maxStepSeen, maxPeak);
}

static void testSequencerUndoRedo()
{
    auto procOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack
    auto& proc = *procOwner;
    const uint64_t origKick = proc.sequencer.getPattern(OsbBus::KICK);
    const int8_t   origNote = proc.sequencer.getBassNoteOffset(1, 2);

    CHECK(!proc.sequencerUndo.canUndo());
    CHECK(!proc.sequencerUndo.canRedo());

    // Edit 1: clear kick + change bass2 step 2 note
    proc.sequencerUndo.push(proc.sequencer);
    proc.sequencer.clearChannel(OsbBus::KICK);
    proc.sequencer.setBassNoteOffset(1, 2, 11);
    CHECK(proc.sequencer.getPattern(OsbBus::KICK) == 0);
    CHECK(proc.sequencer.getBassNoteOffset(1, 2) == 11);
    CHECK(proc.sequencerUndo.canUndo());

    // Undo restores both
    CHECK(proc.sequencerUndo.undo(proc.sequencer));
    CHECK(proc.sequencer.getPattern(OsbBus::KICK) == origKick);
    CHECK(proc.sequencer.getBassNoteOffset(1, 2) == origNote);
    CHECK(proc.sequencerUndo.canRedo());

    // Redo reapplies both
    CHECK(proc.sequencerUndo.redo(proc.sequencer));
    CHECK(proc.sequencer.getPattern(OsbBus::KICK) == 0);
    CHECK(proc.sequencer.getBassNoteOffset(1, 2) == 11);

    // New edit clears redo stack
    proc.sequencerUndo.push(proc.sequencer);
    proc.sequencer.setPattern(OsbBus::KICK, 0xAAAA);
    CHECK(!proc.sequencerUndo.canRedo());

    std::printf("PASS: sequencer undo/redo (pattern + bass note)\n");
}

static void testResizableEditor()
{
    auto procOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack
    auto& proc = *procOwner;
    std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
    CHECK(ed != nullptr);
    CHECK(ed->isResizable());
    const int initW = ed->getWidth();
    const int initH = ed->getHeight();
    CHECK(initW > 0 && initH > 0);
    ed->setSize(860, 560);
    CHECK(ed->getWidth() == 860 && ed->getHeight() == 560);
    std::printf("PASS: resizable editor (init=%dx%d, resized=860x560)\n", initW, initH);
}

static void testUiStateSyncOnReload()
{
    auto procAOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack
    auto& procA = *procAOwner;
    procA.sequencer.mute[0].store(true, std::memory_order_release);
    procA.sequencer.solo[0].store(false, std::memory_order_release);
    procA.sequencer.solo[2].store(true, std::memory_order_release);
    procA.sequencer.autoVar[1].store(true, std::memory_order_release);
    procA.sequencer.humanize[3].store(true, std::memory_order_release);
    procA.sequencer.setPatternLength(4, 64);

    juce::MemoryBlock blob;
    procA.getStateInformation(blob);

    auto procBOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack

    auto& procB = *procBOwner;
    procB.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));

    // Verify processor state restored
    CHECK(procB.sequencer.mute[0].load(std::memory_order_acquire) == true);
    CHECK(procB.sequencer.solo[2].load(std::memory_order_acquire) == true);
    CHECK(procB.sequencer.autoVar[1].load(std::memory_order_acquire) == true);
    CHECK(procB.sequencer.humanize[3].load(std::memory_order_acquire) == true);
    CHECK(procB.sequencer.getPatternLength(4) == 64);

    // Construct editor and verify toggle buttons match restored state immediately
    std::unique_ptr<juce::AudioProcessorEditor> ed(procB.createEditor());
    CHECK(ed != nullptr);
    int toggledM = 0, toggledS = 0, toggledV = 0, toggledH = 0, found4B = 0;
    std::function<void(juce::Component*)> walk = [&](juce::Component* c) {
        if (auto* b = dynamic_cast<juce::TextButton*>(c))
        {
            if (b->getButtonText() == "M"   && b->getToggleState()) ++toggledM;
            if (b->getButtonText() == "S"   && b->getToggleState()) ++toggledS;
            if (b->getButtonText() == "VAR" && b->getToggleState()) ++toggledV;
            if (b->getButtonText() == "H"   && b->getToggleState()) ++toggledH;
            if (b->getButtonText() == "4B") ++found4B;
        }
        for (int i = 0; i < c->getNumChildComponents(); ++i)
            walk(c->getChildComponent(i));
    };
    walk(ed.get());
    CHECK(toggledM == 1);
    CHECK(toggledS == 1);
    CHECK(toggledV == 1);
    CHECK(toggledH == 1);
    CHECK(found4B == 1);

    std::printf("PASS: UI toggle sync on reload (M=%d S=%d VAR=%d H=%d 4B=%d)\n",
                toggledM, toggledS, toggledV, toggledH, found4B);
}

static void testFactoryPresetsAndVersionedScenes()
{
    auto procAOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack
    auto& procA = *procAOwner;
    const auto& presets = FactoryPresets::all();
    CHECK(presets.size() == 12);

    // Apply SP23 Tribe 170 (index 0) and verify Free Tekno rumble + drive
    FactoryPresets::applyParams(presets[0], procA.apvts);
    CHECK(std::abs(procA.apvts.getRawParameterValue(ParamId::KICK_RUMBLE)->load() - 0.36f) < 0.02f);

    // Apply Acid House preset (index 8) and verify both pattern AND synth params change
    FactoryPresets::applyParams(presets[8], procA.apvts);
    Scenes::apply(presets[8].snapshot, procA.sequencer);
    const float acidReso = procA.apvts.getRawParameterValue(ParamId::BASS2_RESO)->load();
    const float acidSwing = procA.apvts.getRawParameterValue(ParamId::SWING)->load();
    CHECK(std::abs(acidReso - 0.86f) < 0.02f);
    CHECK(std::abs(acidSwing - 0.20f) < 0.02f);

    // Apply UK Garage preset (index 9) and verify swing + drive reset cleanly
    FactoryPresets::applyParams(presets[9], procA.apvts);
    const float ukgSwing = procA.apvts.getRawParameterValue(ParamId::SWING)->load();
    const float ukgDrive = procA.apvts.getRawParameterValue(ParamId::MASTER_DRIVE)->load();
    CHECK(std::abs(ukgSwing - 0.55f) < 0.02f);
    CHECK(ukgDrive < 0.01f); // reset from Acid House's 0.22

    // Save distinct scene data in slot 2 and verify versioned ValueTree round-trip
    procA.sequencer.setPattern(OsbBus::KICK, 0xCAFEBABE12345678ULL);
    procA.sequencer.setBassNoteOffset(1, 7, -9);
    Scenes::capture(procA.scenes[2], procA.sequencer);

    juce::MemoryBlock blob;
    procA.getStateInformation(blob);

    // Verify serialized XML uses structured SCENE nodes (no raw scene0 memcpy blob)
    auto xml = juce::AudioProcessor::getXmlFromBinary(blob.getData(), static_cast<int>(blob.getSize()));
    CHECK(xml != nullptr);
    auto* seqXml = xml->getChildByName("SEQ");
    CHECK(seqXml != nullptr);
    CHECK(!seqXml->hasAttribute("scene0"));
    CHECK(seqXml->getChildByName("SCENE") != nullptr);

    auto procBOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack

    auto& procB = *procBOwner;
    procB.setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
    CHECK(procB.scenes[2].patterns[OsbBus::KICK] == 0xCAFEBABE12345678ULL);
    CHECK(procB.scenes[2].bassNoteOffsets[1][7] == -9);

    std::printf("PASS: factory presets (sound+pattern) + versioned XML scenes\n");
}

static void testMultiOutAndSampleAccurateMidi()
{
    // 1. Multi-out buses: Main + 8 voice aux + 2 sampler aux stereo buses (11 stereo buses total)
    auto procOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack
    auto& proc = *procOwner;
    CHECK(proc.getBusCount(false) == 1 + OldSchoolBoxProcessor::TOTAL_AUX_BUSES);
    CHECK(proc.enableAllBuses());
    proc.prepareToPlay(44100.0, 256);

    const int totalCh = proc.getTotalNumOutputChannels();
    CHECK(totalCh == (1 + OldSchoolBoxProcessor::TOTAL_AUX_BUSES) * 2);

    juce::AudioBuffer<float> buf(totalCh, 256);
    juce::MidiBuffer midi;

    proc.voiceBank.requestTrigger(OsbBus::KICK);
    proc.processBlock(buf, midi);

    const float mainPeak  = proc.getBusBuffer(buf, false, 0).getMagnitude(0, 256);
    const float kickPeak  = proc.getBusBuffer(buf, false, 1 + OsbBus::KICK).getMagnitude(0, 256);
    const float snarePeak = proc.getBusBuffer(buf, false, 1 + OsbBus::SNARE).getMagnitude(0, 256);
    CHECK(mainPeak > 0.05f);
    CHECK(kickPeak > 0.05f);
    CHECK(snarePeak < 1.0e-6f);

    // 2. Sample-accurate MIDI Out: 120 BPM @ 44100 Hz => 16th note = 5512.5 samples;
    //    4/4 kick (every 4 steps) = 22050.0 samples. With blockSize=2048, kick #2 must
    //    land at sample 22050 % 2048 = 1570 (non-zero offset!), NOT 0.
    auto procMidiOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack
    auto& procMidi = *procMidiOwner;
    procMidi.prepareToPlay(44100.0, 2048);
    if (auto* p = procMidi.apvts.getParameter(ParamId::MIDI_OUT))
        p->setValueNotifyingHost(1.0f);
    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
        procMidi.sequencer.clearChannel(ch);
    procMidi.sequencer.setPattern(OsbBus::KICK, 0x1111); // steps 0, 4, 8, 12
    procMidi.currentBpm.store(120.0f, std::memory_order_relaxed);
    procMidi.internalPlay.store(true, std::memory_order_release);

    juce::AudioBuffer<float> mbuf(2, 2048);
    std::vector<int64_t> kickNoteOnAbsSamples;
    bool sawNonZeroOffset = false;

    for (int b = 0; b < 30; ++b)
    {
        mbuf.clear();
        midi.clear();
        procMidi.processBlock(mbuf, midi);
        for (const auto meta : midi)
        {
            const auto msg = meta.getMessage();
            if (msg.isNoteOn() && msg.getNoteNumber() == MidiMap::KICK)
            {
                if (meta.samplePosition > 0) sawNonZeroOffset = true;
                kickNoteOnAbsSamples.push_back(static_cast<int64_t>(b) * 2048 + meta.samplePosition);
            }
        }
    }

    CHECK(kickNoteOnAbsSamples.size() >= 3);
    CHECK(sawNonZeroOffset);
    const int64_t delta01 = kickNoteOnAbsSamples[1] - kickNoteOnAbsSamples[0];
    const int64_t delta12 = kickNoteOnAbsSamples[2] - kickNoteOnAbsSamples[1];
    CHECK(std::abs(delta01 - 22050) <= 2);
    CHECK(std::abs(delta12 - 22050) <= 2);

    std::printf("PASS: multi-out (main=%.3f kick=%.3f snare=%.3f) + sample-accurate MIDI (deltas=%lld,%lld)\n",
                mainPeak, kickPeak, snarePeak, (long long)delta01, (long long)delta12);
}

static void testSprint1And3Dsp()
{
    // 1. Anti-click 1 ms SidechainDucker attack
    SidechainDucker sc;
    sc.prepare(44100.0, 0.15f);
    sc.trigger(0.80f);
    const float g0 = sc.tick();
    CHECK(g0 > 0.90f && g0 < 1.0f); // smooth attack, does NOT jump instantly to 0.20
    float minGain = g0;
    for (int i = 0; i < 120; ++i) minGain = std::min(minGain, sc.tick());
    CHECK(minGain < 0.30f);         // reaches deep duck within ~2ms

    // 2. True-Peak Limiter -0.3 dBTP ceiling (0.966)
    MasterLimiter lim;
    lim.prepare(44100.0);
    lim.setThreshold(0.90f);
    lim.setCeiling(0.966f);
    float maxLim = 0.0f;
    for (int i = 0; i < 2000; ++i)
    {
        float L = 3.0f * std::sin(0.05f * static_cast<float>(i));
        float R = -3.0f * std::sin(0.05f * static_cast<float>(i));
        lim.process(L, R);
        maxLim = std::max(maxLim, std::max(std::abs(L), std::abs(R)));
    }
    CHECK(maxLim <= 0.967f);

    // 3. AutoMode 64-bar micro-arrangement: bar 15 drops kick steps 12..15
    auto procOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack
    auto& proc = *procOwner;
    proc.sequencer.setPattern(0, 0xFFFFULL);
    Scenes::Snapshot snap;
    Scenes::capture(snap, proc.sequencer);
    proc.autoMode.setAnchor(snap);
    uint32_t rng = 0x12345678u;
    proc.autoMode.evolve(proc.sequencer, 0.0f, 1.0f, 0.0f, rng, 15);
    CHECK((proc.sequencer.getPattern(0) & 0xF000ULL) == 0ULL);

    std::printf("PASS: Sprint 1+3 DSP (sc_g0=%.3f sc_min=%.3f lim_max=%.4f auto_bar15_drop=ok)\n",
                g0, minGain, maxLim);
}

static void testChaosSampleBus()
{
    ChaosSampleBus cb;
    cb.prepare(44100.0);

    uint32_t rng = 0xCAFE1234u;
    bool dubThrow = false;
    // Trigger via FILL stutter (guaranteed trigger) on bank 0 (WHISTLE_98)
    cb.onStep(12, 3, true, 0, 1.0f, 0.0f, 0.5f, rng, dubThrow);
    CHECK(dubThrow == true);

    float peak = 0.0f;
    for (int i = 0; i < 1024; ++i)
    {
        float L = 0.0f, R = 0.0f;
        cb.process(L, R, 0.5f, 0.8f, 1.0f);
        peak = std::max(peak, std::max(std::abs(L), std::abs(R)));
    }
    CHECK(peak > 0.02f);
    CHECK(cb.getPlayheadNorm() >= 0.0f);

    std::printf("PASS: ChaosSampleBus (Tekno DNA bank peak=%.3f dubThrow=%d)\n", peak, (int)dubThrow);
}

static void testDjLivePerformance()
{
    auto procOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack
    auto& proc = *procOwner;
    proc.prepareToPlay(44100.0, 256);

    // 1. True Polyrhythm: odd step lengths 13 and 11
    proc.sequencer.setPatternLength(4, 13);
    proc.sequencer.setPatternLength(7, 11);
    CHECK(proc.sequencer.getPatternLength(4) == 13);
    CHECK(proc.sequencer.getPatternLength(7) == 11);

    // 2. Acid Scale Lock: HYP2 only emits {0, 1, 12}
    proc.sequencer.acidScale.store(static_cast<int>(Sequencer::AcidScale::Hypno2Note), std::memory_order_release);
    proc.sequencer.randomizeBassAcid(1);
    for (int s = 0; s < 11; ++s)
    {
        const int n = static_cast<int>(proc.sequencer.getBassNoteOffset(1, s));
        CHECK(n == 0 || n == 1 || n == 12);
    }

    // 3. 1-Click MIDI Learn: arm bass2_cutoff, send CC 74 = 100, flush, verify value moved
    proc.midiLearn.toggleLearn(ParamId::BASS2_CUTOFF);
    CHECK(proc.midiLearn.isLearning(ParamId::BASS2_CUTOFF));
    juce::MidiBuffer ccBuf;
    ccBuf.addEvent(juce::MidiMessage::controllerEvent(1, 74, 100), 0);
    proc.midiLearn.processIncomingMidi(ccBuf);
    CHECK(!proc.midiLearn.isLearning(ParamId::BASS2_CUTOFF));
    CHECK(proc.midiLearn.getMappedCc(ParamId::BASS2_CUTOFF) == 74);
    proc.midiLearn.flushToParameters();
    CHECK(std::abs(proc.apvts.getParameter(ParamId::BASS2_CUTOFF)->getValue() - (100.0f / 127.0f)) < 0.02f);

    // 4. Quantized Mute + Snap-Back REVERT + DJ Filter / KILL SUB audio safety
    proc.sequencer.quantizeMode.store(1, std::memory_order_release); // 1/4 beat
    proc.sequencer.queuedMuteMask.store(1u << 0, std::memory_order_release);
    proc.internalPlay.store(true, std::memory_order_release);
    proc.currentBpm.store(155.0f, std::memory_order_relaxed);
    proc.apvts.getParameter(ParamId::DJ_FILTER)->setValueNotifyingHost(0.75f); // HP wash
    proc.killSubHeld.store(true, std::memory_order_release);
    juce::AudioBuffer<float> buf(2, 256);
    juce::MidiBuffer midi;
    for (int b = 0; b < 40; ++b)
    {
        buf.clear(); midi.clear();
        proc.processBlock(buf, midi);
    }
    CHECK(proc.sequencer.mute[0].load(std::memory_order_acquire) == true); // quantized mute snapped!
    CHECK(std::isfinite(buf.getMagnitude(0, 256)));

    // 5. Direct 4-bar WAV & MIDI export for DAW Drag & Drop
    proc.sequencer.mute[0].store(false, std::memory_order_release);
    const auto midFile = LoopExporter::exportMidi4Bars(proc.sequencer, 155.0f);
    const auto wavFile = LoopExporter::exportWav4Bars(proc.sequencer, proc.apvts, 155.0f, 44100.0);
    CHECK(midFile.existsAsFile() && midFile.getSize() > 64);
    CHECK(wavFile.existsAsFile() && wavFile.getSize() > 10000);
    // 6. Real Musical Units formatting (Hz + note, kHz, ms, +dB [MACKIE SAT])
    CHECK(MusicalUnits::format(ParamId::KICK_TUNE, 55.0).contains("55.0 Hz (A1)"));
    CHECK(MusicalUnits::format(ParamId::MASTER_DRIVE, 0.5).contains("[MACKIE SAT]"));
    CHECK(MusicalUnits::format(ParamId::DJ_FILTER, 0.0) == "BYPASS");

    std::printf("PASS: DJ Live + Craft UX (poly=13/11, HYP2, CC74, QNT, WAV=%lldB, MID=%lldB, Units=%s)\n",
                static_cast<long long>(wavFile.getSize()), static_cast<long long>(midFile.getSize()),
                MusicalUnits::format(ParamId::KICK_TUNE, 55.0).toRawUTF8());
    midFile.deleteFile();
    wavFile.deleteFile();
}

static void testMultiSampleRateOddBlocksCorruptXmlAndCpuBudget()
{
    // 1. Sample-rate invariance (44.1 / 48 / 96 / 192 kHz) + variable odd block sizes (1, 7, 13, 257)
    static constexpr double kRates[4] = { 44100.0, 48000.0, 96000.0, 192000.0 };
    static constexpr int    kBlocks[4] = { 1, 7, 13, 257 };
    for (double sr : kRates)
    {
        auto procOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack
        auto& proc = *procOwner;
        proc.prepareToPlay(sr, 512);
        proc.currentBpm.store(160.0f, std::memory_order_relaxed);
        proc.internalPlay.store(true, std::memory_order_release);
        if (auto* p = proc.apvts.getParameter(ParamId::REVERB_MIX)) p->setValueNotifyingHost(0.35f);
        if (auto* p = proc.apvts.getParameter(ParamId::DELAY_MIX))  p->setValueNotifyingHost(0.25f);
        juce::MidiBuffer midi;
        for (int b = 0; b < 32; ++b)
        {
            const int n = kBlocks[b & 3];
            juce::AudioBuffer<float> buf(2, n);
            buf.clear();
            midi.clear();
            proc.processBlock(buf, midi);
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < n; ++i)
                {
                    const float s = buf.getSample(ch, i);
                    CHECK(std::isfinite(s) && std::abs(s) <= 1.001f);
                }
        }
    }

    // 2. Adversarial corrupted XML state (out-of-range activeScene must clamp to [0, 3])
    {
        auto procOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack
        auto& proc = *procOwner;
        juce::MemoryBlock blob;
        proc.getStateInformation(blob);
        auto xml = juce::AudioProcessor::getXmlFromBinary(blob.getData(), static_cast<int>(blob.getSize()));
        CHECK(xml != nullptr);
        if (auto* seq = xml->getChildByName("SEQ"))
            seq->setAttribute("activeScene", 99);
        juce::MemoryBlock corruptHigh;
        juce::AudioProcessor::copyXmlToBinary(*xml, corruptHigh);
        proc.setStateInformation(corruptHigh.getData(), static_cast<int>(corruptHigh.getSize()));
        const int hi = proc.sequencer.activeScene.load(std::memory_order_acquire);
        CHECK(hi >= 0 && hi < Scenes::COUNT);

        if (auto* seq = xml->getChildByName("SEQ"))
            seq->setAttribute("activeScene", -5);
        juce::MemoryBlock corruptLow;
        juce::AudioProcessor::copyXmlToBinary(*xml, corruptLow);
        proc.setStateInformation(corruptLow.getData(), static_cast<int>(corruptLow.getSize()));
        const int lo = proc.sequencer.activeScene.load(std::memory_order_acquire);
        CHECK(lo >= 0 && lo < Scenes::COUNT);
    }

    // 3. Real-time CPU headroom check: 1.0s of 8+1 audio at 44.1 kHz must render well under real-time
    {
        auto procOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack
        auto& proc = *procOwner;
        proc.prepareToPlay(44100.0, 256);
        proc.currentBpm.store(170.0f, std::memory_order_relaxed);
        proc.internalPlay.store(true, std::memory_order_release);
        juce::AudioBuffer<float> buf(2, 256);
        juce::MidiBuffer midi;
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < 173; ++b) // ~1.004 seconds of audio
        {
            buf.clear();
            midi.clear();
            proc.processBlock(buf, midi);
        }
        const auto elapsedMs = std::chrono::duration_cast<std::chrono::milliseconds>(
            std::chrono::steady_clock::now() - t0).count();
        CHECK(elapsedMs < 500);
        std::printf("PASS: Multi-SR (44.1/48/96/192kHz), odd blocks (1/7/13/257), corrupt XML clamp, RT CPU=%lldms/1000ms\n",
                    static_cast<long long>(elapsedMs));
    }
}

// Two instances at different heap addresses must render bit-identical bass.
// Guards the component-tolerance seed: it used to come from the object address,
// so every load (and every export) of the same session sounded slightly different.
static void testBassRenderIsReproducibleAcrossInstances()
{
    auto render = [](std::vector<float>& out) {
        std::vector<std::unique_ptr<char[]>> spacers; // shift the heap address between instances
        spacers.emplace_back(new char[out.empty() ? 4096 : 77777]);
        auto proc = std::make_unique<OldSchoolBoxProcessor>();
        proc->prepareToPlay(44100.0, 256);
        for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
        {
            proc->sequencer.setPattern(ch, 0);
            proc->sequencer.solo[static_cast<size_t>(ch)].store(false, std::memory_order_relaxed);
        }
        proc->sequencer.setPattern(OsbBus::BASS1, 0xAAAA);
        proc->sequencer.setPattern(OsbBus::BASS2, 0xB6DB);
        proc->currentBpm.store(140.0f);
        proc->internalPlay.store(true);
        juce::AudioBuffer<float> buf(2, 256);
        juce::MidiBuffer midi;
        std::vector<float> r;
        for (int b = 0; b < 345; ++b) // ~2 s
        {
            buf.clear(); midi.clear();
            proc->processBlock(buf, midi);
            for (int c = 0; c < 2; ++c) r.insert(r.end(), buf.getReadPointer(c), buf.getReadPointer(c) + 256);
        }
        out.swap(r);
    };
    std::vector<float> a, b;
    render(a);
    b.push_back(0.0f); // different spacer size for the second instance
    render(b);
    CHECK(a.size() == b.size());
    float peak = 0.0f, maxDiff = 0.0f;
    for (size_t i = 0; i < a.size(); ++i) { peak = std::max(peak, std::abs(a[i])); maxDiff = std::max(maxDiff, std::abs(a[i] - b[i])); }
    CHECK(peak > 0.01f);
    CHECK(std::memcmp(a.data(), b.data(), a.size() * sizeof(float)) == 0);
    std::printf("PASS: bass render bit-identical across instances (peak=%.3f maxDiff=%g)\n", peak, maxDiff);
}

static void testUpdateCheckerParsing()
{
    CHECK(UpdateChecker::isNewerVersion("v0.7.5", "0.7.4"));
    CHECK(UpdateChecker::isNewerVersion("v0.10.0", "0.7.4"));
    CHECK(UpdateChecker::isNewerVersion("1.0.0", "0.9.9"));
    CHECK(!UpdateChecker::isNewerVersion("v0.7.4", "0.7.4"));
    CHECK(!UpdateChecker::isNewerVersion("v0.7.3", "0.7.4"));
    CHECK(!UpdateChecker::isNewerVersion("invalid", "0.7.4"));
    CHECK(UpdateChecker::expectedAssetSubstring().isNotEmpty());

    const juce::String mockJson = R"({
        "tag_name": "v0.7.5",
        "html_url": "https://github.com/fabriziosalmi/oldschoolbox/releases/tag/v0.7.5",
        "assets": [
            { "name": "OldSchoolBox-v0.7.5-macOS-universal.zip", "browser_download_url": "https://dl/mac.zip" },
            { "name": "OldSchoolBox-v0.7.5-Windows-x64.zip", "browser_download_url": "https://dl/win64.zip" },
            { "name": "OldSchoolBox-v0.7.5-Windows-ARM64.zip", "browser_download_url": "https://dl/winarm.zip" },
            { "name": "OldSchoolBox-v0.7.5-Linux-x86_64.tar.gz", "browser_download_url": "https://dl/lin64.tar.gz" },
            { "name": "OldSchoolBox-v0.7.5-Linux-arm64.tar.gz", "browser_download_url": "https://dl/linarm.tar.gz" }
        ]
    })";

    const auto rWin = UpdateChecker::parseReleaseJson(mockJson, "0.7.4", "Windows-ARM64");
    CHECK(rWin.valid && rWin.updateAvailable && rWin.latestTag == "v0.7.5" && rWin.downloadUrl == "https://dl/winarm.zip");

    const auto rMac = UpdateChecker::parseReleaseJson(mockJson, "0.7.5", "macOS-universal");
    CHECK(rMac.valid && !rMac.updateAvailable && rMac.downloadUrl == "https://dl/mac.zip");

    const auto rFallback = UpdateChecker::parseReleaseJson(mockJson, "0.7.4", "NonExistentArch");
    CHECK(rFallback.valid && rFallback.updateAvailable
          && rFallback.downloadUrl == "https://github.com/fabriziosalmi/oldschoolbox/releases/tag/v0.7.5");

    std::printf("PASS: UpdateChecker semver + per-arch asset matching\n");
}

// Host text: every float parameter shows a value with its unit, and typing back what the host
// shows lands on the same value (VST3/AU getText -> getValueForText -> getText is stable).
static void testParamTextRoundTrip()
{
    auto proc = std::make_unique<OldSchoolBoxProcessor>();
    // The text overrides are private in AudioParameterFloat; hosts call them through the base.
    auto base = [](juce::AudioParameterFloat* f) -> juce::AudioProcessorParameter& { return *f; };
    auto param = [&](const juce::String& id) {
        auto* p = dynamic_cast<juce::AudioParameterFloat*>(proc->apvts.getParameter(id));
        CHECK(p != nullptr);
        return p;
    };
    auto textAt = [&](const juce::String& id, float plain) {
        auto* p = param(id);
        return base(p).getText(p->convertTo0to1(plain), 1024);
    };
    auto typed = [&](const juce::String& id, const char* text) {
        auto* p = param(id);
        return p->convertFrom0to1(base(p).getValueForText(text));
    };
    auto expectText = [&](const juce::String& id, float plain, const char* want) {
        const juce::String got = textAt(id, plain);
        if (got != want)
        {
            std::fprintf(stderr, "FAIL param text %s @ %g: got '%s' want '%s'\n",
                         id.toRawUTF8(), static_cast<double>(plain), got.toRawUTF8(), want);
            std::abort();
        }
    };
    auto expectTyped = [&](const juce::String& id, const char* text, float want, float tol) {
        const float got = typed(id, text);
        if (std::abs(got - want) > tol)
        {
            std::fprintf(stderr, "FAIL typed %s '%s': got %g want %g\n",
                         id.toRawUTF8(), text, static_cast<double>(got), static_cast<double>(want));
            std::abort();
        }
    };

    int floats = 0, points = 0;
    for (auto* bp : proc->getParameters())
    {
        auto* p = dynamic_cast<juce::AudioParameterFloat*>(bp);
        if (p == nullptr) continue;
        ++floats;
        const auto& r = p->getNormalisableRange();
        for (int k = 0; k <= 400; ++k)
        {
            const float norm = r.convertTo0to1(r.snapToLegalValue(r.convertFrom0to1(static_cast<float>(k) / 400.0f)));
            const juce::String t = base(p).getText(norm, 1024);
            const float back = base(p).getValueForText(t);
            const juce::String t2 = base(p).getText(back, 1024);
            const bool hasUnit = t.containsAnyOf("%CLRHOBdhmsz");
            // Value error allowed: one 0.01 step of a 0..1 range (the drive dB curve is flatter
            // than 0.1 dB per step near the top, so two adjacent steps can print the same text).
            if (!hasUnit || t2 != t || std::abs(back - norm) > 0.0101f)
            {
                std::fprintf(stderr, "FAIL round trip %s @ norm %.4f: '%s' -> norm %.4f -> '%s'%s\n",
                             p->getParameterID().toRawUTF8(), static_cast<double>(norm), t.toRawUTF8(),
                             static_cast<double>(back), t2.toRawUTF8(), hasUnit ? "" : " (no unit)");
                std::abort();
            }
            for (int len : { 4, 6, 8, 16 })
                CHECK(base(p).getText(norm, len).length() <= len);
            ++points;
        }
    }
    CHECK(floats >= 70);

    // Values read from the DSP formulas, written before the first run.
    expectText(ParamId::KICK_DECAY,   0.45f,  "450 ms");
    expectText(ParamId::DELAY_TIME,   2.0f,   "2.00 s");
    expectText("vol_0",               0.8f,   "-1.9 dB");
    expectText("vol_0",               0.0f,   "-inf dB");
    expectText(ParamId::MASTER_VOL,   1.0f,   "0.0 dB");
    expectText(ParamId::MASTER_VOL,   0.995f, "0.0 dB");
    expectText(ParamId::MASTER_VOL,   1.25f,  "+1.9 dB");
    expectText(ParamId::MASTER_DRIVE, 1.0f,   "+18.6 dB");
    expectText(ParamId::MASTER_DRIVE, 0.0f,   "Off");
    expectText(ParamId::PERC1_DRIVE,  1.0f,   "+15.6 dB");
    expectText(ParamId::KICK_DRIVE,   0.3f,   "+12.7 dB");
    expectText(ParamId::BASS1_CUTOFF, 20.0f,  "20.0 Hz");
    expectText(ParamId::BASS1_CUTOFF, 450.0f, "450 Hz");
    expectText(ParamId::KICK_TUNE,    60.0f,  "60.0 Hz (B1)");
    expectText(ParamId::DJ_FILTER,    0.0f,   "BYPASS");
    expectText(ParamId::DJ_FILTER,    0.5f,   "HP 513 Hz");
    expectText(ParamId::DJ_FILTER,   -1.0f,   "LP 160 Hz");
    expectText("pan_0",               0.5f,   "C");
    expectText("pan_0",               0.2f,   "L 60%");
    expectText(ParamId::SNARE_SNAP,   0.5f,   "50%");

    // Shorthands a user types into a host field.
    expectTyped(ParamId::KICK_DECAY,   "0.3 s",   0.3f,   1e-4f);
    expectTyped(ParamId::KICK_DECAY,   "300",     0.3f,   1e-4f);
    expectTyped(ParamId::KICK_DECAY,   "0,3",     0.3f,   1e-4f);
    expectTyped(ParamId::KICK_DECAY,   "300 ms",  0.3f,   1e-4f);
    expectTyped(ParamId::KICK_TUNE,    "A1",      55.0f,  0.051f);
    expectTyped(ParamId::BASS1_CUTOFF, "1.2k",    1200.f, 0.5f);
    expectTyped("vol_0",               "-6",      0.5012f, 1e-3f);
    expectTyped("vol_0",               "-inf",    0.0f,   0.0f);
    expectTyped("vol_0",               "loud",    0.8f,   1e-6f); // unparsable: default, never silence
    expectTyped("pan_0",               "L 30",    0.35f,  1e-4f);
    expectTyped("pan_0",               "30R",     0.65f,  1e-4f);
    expectTyped(ParamId::DJ_FILTER,    "HP 513 Hz", 0.5f, 0.0026f);
    expectTyped(ParamId::DJ_FILTER,    "bypass",  0.0f,   1e-6f);
    expectTyped(ParamId::SNARE_SNAP,   "45%",     0.45f,  1e-4f);

    std::printf("PASS: host parameter text: %d float params x 401 points round-trip with units, short text fits, typed shorthands parse\n",
                floats);
    (void) points;
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    if (argc >= 3 && std::string(argv[1]) == "--render")
    {
        auto procOwner = std::make_unique<OldSchoolBoxProcessor>(); // 600+ KB: heap, not the 1 MB Windows main stack
        auto& proc = *procOwner;
        proc.prepareToPlay(44100.0, 256);
        const auto& presets = FactoryPresets::all();
        Scenes::apply(presets[1].snapshot, proc.sequencer); // Acid House
        FactoryPresets::applyParams(presets[1], proc.apvts);
        if (auto* p = proc.apvts.getParameter(ParamId::CHAOS_ENABLE))
            p->setValueNotifyingHost(1.0f);
        proc.sequencer.setPatternLength(4, 13); // showcase true 13-step polyrhythm on PERC1!
        proc.sequencer.isPlaying.store(true, std::memory_order_release);
        proc.sequencer.currentBar.store(22, std::memory_order_release);
        proc.currentBpm.store(155.0f, std::memory_order_relaxed);
        proc.internalPlay.store(true, std::memory_order_release);
        // Run real audio blocks so CRT scope and 8-band Invader spectrum show live 303 + kick audio
        juce::AudioBuffer<float> rbuf(2, 256);
        juce::MidiBuffer rmidi;
        for (int b = 0; b < 24; ++b)
        {
            rbuf.clear();
            rmidi.clear();
            proc.processBlock(rbuf, rmidi);
        }
        for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
            proc.sequencer.currentSteps[static_cast<size_t>(ch)].store(4, std::memory_order_release);
        proc.visualState.sustainedIntensity.store(0.85f, std::memory_order_relaxed);
        proc.visualState.kickPulse.store(0.70f, std::memory_order_relaxed);
        proc.visualState.totalEnergy.store(0.80f, std::memory_order_relaxed);
        proc.visualState.noteFire(0, 1.0f);
        proc.visualState.noteFire(7, 0.95f);

        if (argc >= 4)
            SpaceColours::activeTheme() = std::clamp(std::atoi(argv[3]), 0, SpaceColours::NUM_THEMES - 1);

        std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
        if (auto* osbEd = dynamic_cast<OldSchoolBoxEditor*>(ed.get()))
            osbEd->skipBootAnimation();
        ed->setSize(OldSchoolBoxView::baseWidth(), OldSchoolBoxView::baseHeight());
        auto img = ed->createComponentSnapshot(ed->getLocalBounds());
        juce::File outFile(argv[2]);
        outFile.deleteFile();
        juce::FileOutputStream fos(outFile);
        juce::PNGImageFormat png;
        png.writeImageToStream(img, fos);
        std::printf("RENDERED: %s (%dx%d)\n", argv[2], img.getWidth(), img.getHeight());
        return 0;
    }

    testBassNoteOffsetsAndPersistence();
    testBassRenderIsReproducibleAcrossInstances();
    testAuditionAndInternalClock();
    testSequencerUndoRedo();
    testResizableEditor();
    testUiStateSyncOnReload();
    testFactoryPresetsAndVersionedScenes();
    testMultiOutAndSampleAccurateMidi();
    testSprint1And3Dsp();
    testChaosSampleBus();
    testDjLivePerformance();
    testMultiSampleRateOddBlocksCorruptXmlAndCpuBudget();
    testUpdateCheckerParsing();
    testParamTextRoundTrip();

    // Verify MIDI Controller presets + state persistence + headless CC flush
    {
        auto pA = std::make_unique<OldSchoolBoxProcessor>();
        pA->prepareToPlay(44100.0, 256);
        MidiControllerPresets::apply(pA->midiLearn, MidiControllerPresets::PresetId::LaunchControlXL);
        CHECK(pA->midiLearn.getMappedCc("vol_0") == 77);
        CHECK(pA->midiLearn.getMappedCc(ParamId::BASS1_CUTOFF) == 29);
        CHECK(pA->midiLearn.getMappedCc(ParamId::MASTER_VOL) == 56);

        juce::MemoryBlock stateBlob;
        pA->getStateInformation(stateBlob);

        auto pB = std::make_unique<OldSchoolBoxProcessor>();
        pB->prepareToPlay(44100.0, 256);
        pB->setStateInformation(stateBlob.getData(), static_cast<int>(stateBlob.getSize()));
        CHECK(pB->midiLearn.getMappedCc("vol_0") == 77);
        CHECK(pB->midiLearn.getMappedCc(ParamId::BASS1_CUTOFF) == 29);
        CHECK(pB->midiLearn.getMappedCc(ParamId::MASTER_VOL) == 56);

        // Headless CC application (no editor created)
        juce::AudioBuffer<float> buf(pB->getTotalNumOutputChannels(), 256);
        buf.clear();
        juce::MidiBuffer midi;
        midi.addEvent(juce::MidiMessage::controllerEvent(1, 77, 127), 0);
        pB->processBlock(buf, midi);
        pB->midiLearn.flushToParameters();
        CHECK(std::abs(pB->apvts.getRawParameterValue("vol_0")->load() - 1.0f) < 0.02f);
        std::printf("PASS: MIDI controller presets + XML state round-trip + headless CC flush\n");

        // MIDI Channel 16 Performance Control + 8-Stem WAV Export
        {
            juce::MidiBuffer perfMidi;
            perfMidi.addEvent(juce::MidiMessage::noteOn(16, 36, 1.0f), 0); // Mute Ch 1
            perfMidi.addEvent(juce::MidiMessage::noteOn(16, 44, 1.0f), 1); // Solo Ch 1
            perfMidi.addEvent(juce::MidiMessage::noteOn(16, 54, 1.0f), 2); // Queue Scene C (2)
            perfMidi.addEvent(juce::MidiMessage::noteOn(16, 56, 1.0f), 3); // Toggle Fill
            pB->processBlock(buf, perfMidi);
            CHECK(pB->sequencer.mute[0].load(std::memory_order_relaxed) == true);
            CHECK(pB->sequencer.solo[0].load(std::memory_order_relaxed) == false); // was true by default
            CHECK(pB->sequencer.queuedScene.load(std::memory_order_relaxed) == 2);
            CHECK(pB->sequencer.fillStartBar.load(std::memory_order_relaxed) >= 0);

            const auto stemsDir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                      .getChildFile("osb_stems_probe");
            stemsDir.deleteRecursively();
            const int nStems = LoopExporter::exportStems4Bars(
                pB->sequencer, pB->apvts, 160.0f, 44100.0, stemsDir);
            CHECK(nStems == OsbBus::COUNT);
            CHECK(stemsDir.findChildFiles(juce::File::findFiles, false, "*.wav").size() == OsbBus::COUNT);
            stemsDir.deleteRecursively();
            std::printf("PASS: MIDI Ch16 Performance Control + 8-Bus WAV Stems export\n");
        }

        // Regression: full state round-trip (LFO, sceneParams, polyrhythm < 16, quickSlots,
        // acidScale, quantizeMode, BPM, Chaosillator, custom WAV path), MIDI Ch16 Fill @ bar > 0,
        // and MIDI export swing/micro-timing.
        {
            auto pSrc = std::make_unique<OldSchoolBoxProcessor>();
            pSrc->prepareToPlay(44100.0, 256);

            // 1. BeatLfo
            pSrc->beatLfo.channels[6].enabled.store(true, std::memory_order_relaxed);
            pSrc->beatLfo.channels[6].rateIdx.store(3, std::memory_order_relaxed);
            pSrc->beatLfo.channels[6].waveIdx.store(2, std::memory_order_relaxed);
            pSrc->beatLfo.channels[6].targetIdx.store(1, std::memory_order_relaxed);
            pSrc->beatLfo.channels[6].depth.store(0.42f, std::memory_order_relaxed);

            // 2. Scene polyrhythm (< 16) + Scene APVTS params
            pSrc->sequencer.setPatternLength(2, 11);
            pSrc->sequencer.setPatternLength(4, 13);
            Scenes::capture(pSrc->scenes[1], pSrc->sequencer);
            if (auto* drv = pSrc->apvts.getParameter(ParamId::MASTER_DRIVE))
                drv->setValueNotifyingHost(0.75f);
            pSrc->captureSceneParams(1);
            if (auto* drv = pSrc->apvts.getParameter(ParamId::MASTER_DRIVE))
                drv->setValueNotifyingHost(0.10f);

            // 3. QuickSlots custom groove
            pSrc->sequencer.setPattern(0, 0xA5A5ULL);
            pSrc->quickSlots[0][2] = ChannelPatternPresets::capture(pSrc->sequencer, 0);
            CHECK(pSrc->quickSlots[0][2].isCustom);

            // 4. Global performance metadata + Chaosillator
            pSrc->sequencer.acidScale.store(2, std::memory_order_relaxed);
            pSrc->sequencer.quantizeMode.store(1, std::memory_order_relaxed);
            pSrc->currentBpm.store(172.5f, std::memory_order_relaxed);
            pSrc->chaosillator.target.store(Chaosillator::TargetBass, std::memory_order_relaxed);
            pSrc->chaosillator.mode.store(Chaosillator::ModeDub, std::memory_order_relaxed);
            pSrc->chaosillator.hold.store(true, std::memory_order_relaxed);
            pSrc->chaosillator.padX.store(0.73f, std::memory_order_relaxed);
            pSrc->chaosillator.padY.store(0.28f, std::memory_order_relaxed);

            // 5. Custom WAV path persistence on Sampler A
            const auto wavFile = LoopExporter::exportWav4Bars(pSrc->sequencer, pSrc->apvts, 160.0f, 44100.0);
            CHECK(wavFile.existsAsFile());
            CHECK(pSrc->chaosBus.loadCustomFile(wavFile));
            CHECK(pSrc->chaosBus.hasCustomSample());

            juce::MemoryBlock fullBlob;
            pSrc->getStateInformation(fullBlob);

            auto pDst = std::make_unique<OldSchoolBoxProcessor>();
            pDst->prepareToPlay(44100.0, 256);
            pDst->setStateInformation(fullBlob.getData(), static_cast<int>(fullBlob.getSize()));

            CHECK(pDst->beatLfo.channels[6].enabled.load(std::memory_order_relaxed) == true);
            CHECK(pDst->beatLfo.channels[6].rateIdx.load(std::memory_order_relaxed) == 3);
            CHECK(pDst->beatLfo.channels[6].waveIdx.load(std::memory_order_relaxed) == 2);
            CHECK(pDst->beatLfo.channels[6].targetIdx.load(std::memory_order_relaxed) == 1);
            CHECK(std::abs(pDst->beatLfo.channels[6].depth.load(std::memory_order_relaxed) - 0.42f) < 1e-4f);

            CHECK(pDst->scenes[1].patternLengths[2] == 11);
            CHECK(pDst->scenes[1].patternLengths[4] == 13);
            pDst->applySceneParams(1);
            CHECK(std::abs(pDst->apvts.getRawParameterValue(ParamId::MASTER_DRIVE)->load() - 0.75f) < 0.02f);

            CHECK(pDst->quickSlots[0][2].isCustom == true);
            CHECK(pDst->quickSlots[0][2].pattern == 0xA5A5ULL);

            CHECK(pDst->sequencer.acidScale.load(std::memory_order_relaxed) == 2);
            CHECK(pDst->sequencer.quantizeMode.load(std::memory_order_relaxed) == 1);
            CHECK(std::abs(pDst->currentBpm.load(std::memory_order_relaxed) - 172.5f) < 1e-3f);
            CHECK(pDst->chaosillator.target.load(std::memory_order_relaxed) == Chaosillator::TargetBass);
            CHECK(pDst->chaosillator.mode.load(std::memory_order_relaxed) == Chaosillator::ModeDub);
            CHECK(pDst->chaosillator.hold.load(std::memory_order_relaxed) == true);
            CHECK(std::abs(pDst->chaosillator.padX.load(std::memory_order_relaxed) - 0.73f) < 1e-4f);
            CHECK(std::abs(pDst->chaosillator.padY.load(std::memory_order_relaxed) - 0.28f) < 1e-4f);
            CHECK(pDst->chaosBus.hasCustomSample() == true);
            CHECK(pDst->chaosBus.getCustomFilePath() == wavFile.getFullPathName());

            // 6. MIDI Ch16 Fill at bar > 0 must schedule currentBar + 1 and capture preFillSnapshot
            pDst->sequencer.setPattern(0, 0x1357ULL);
            pDst->sequencer.currentBar.store(5, std::memory_order_release);
            pDst->sequencer.fillStartBar.store(-1, std::memory_order_release);
            juce::AudioBuffer<float> fBuf(pDst->getTotalNumOutputChannels(), 256);
            fBuf.clear();
            juce::MidiBuffer fillMidi;
            fillMidi.addEvent(juce::MidiMessage::noteOn(16, 56, 1.0f), 0);
            pDst->processBlock(fBuf, fillMidi);
            CHECK(pDst->sequencer.fillStartBar.load(std::memory_order_acquire) == 6);
            CHECK(pDst->preFillSnapshot.patterns[0] == 0x1357ULL);

            // 7. MIDI export respects swing & micro-timing
            pDst->sequencer.mute[0].store(false, std::memory_order_relaxed);
            pDst->sequencer.solo[0].store(true, std::memory_order_relaxed);
            pDst->sequencer.setPattern(0, 0x0003ULL); // steps 0 & 1
            pDst->sequencer.setMicroTiming(0, 1, 25);
            const auto midStraight = LoopExporter::exportMidi4Bars(pDst->sequencer, 160.0f, 0.0f);
            CHECK(midStraight.existsAsFile());
            juce::MemoryBlock b0, b1;
            CHECK(midStraight.loadFileAsData(b0));
            const auto midSwung    = LoopExporter::exportMidi4Bars(pDst->sequencer, 160.0f, 0.6f);
            CHECK(midSwung.existsAsFile());
            CHECK(midSwung.loadFileAsData(b1));
            CHECK(b0 != b1);
            wavFile.deleteFile();
            midSwung.deleteFile();
            std::printf("PASS: full state round-trip (LFO/sceneParams/polyrhythm/quickSlots/WAV) + MIDI Fill@bar>0 + MIDI swing\n");

            // 8. 1:1 Master WAV export + 10-stem (8 buses + Sampler A & B) export + UserPrefs round-trip
            if (auto* p = pDst->apvts.getParameter(ParamId::MASTER_DRIVE))   p->setValueNotifyingHost(0.75f);
            if (auto* p = pDst->apvts.getParameter(ParamId::CHAOS_ENABLE))   p->setValueNotifyingHost(1.0f);
            if (auto* p = pDst->apvts.getParameter(ParamId::CHAOS_B_ENABLE)) p->setValueNotifyingHost(1.0f);
            if (auto* p = pDst->apvts.getParameter(ParamId::CHAOS_VOL))      p->setValueNotifyingHost(0.8f);
            if (auto* p = pDst->apvts.getParameter(ParamId::CHAOS_B_VOL))    p->setValueNotifyingHost(0.8f);
            pDst->currentBpm.store(160.0f, std::memory_order_relaxed);

            const auto masterWav = pDst->exportMasterWav4Bars(44100.0);
            CHECK(masterWav.existsAsFile() && masterWav.getSize() > 100000);
            masterWav.deleteFile();

            const auto stems10Dir = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                        .getChildFile("osb_stems10_probe");
            stems10Dir.deleteRecursively();
            // Clear default solo[0] so all 10 stems (Ch 1-8 + Sampler A & B) are unsoloed & audible
            for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
                pDst->sequencer.solo[static_cast<size_t>(ch)].store(false, std::memory_order_relaxed);
            const int nStems10 = LoopExporter::exportStems4Bars(
                pDst->sequencer, pDst->apvts, 160.0f, 44100.0, stems10Dir,
                &pDst->chaosBus, &pDst->chaosBusB, &pDst->beatLfo);
            CHECK(nStems10 == OsbBus::COUNT + 2);
            CHECK(stems10Dir.getChildFile("09_SAMPLER_A_160bpm.wav").existsAsFile());
            CHECK(stems10Dir.getChildFile("10_SAMPLER_B_160bpm.wav").existsAsFile());
            stems10Dir.deleteRecursively();

            const auto tmpPrefs = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                      .getChildFile("osb_prefs_probe.settings");
            tmpPrefs.deleteFile();
            // Photosensitivity gate: unaccepted disclaimer forces vizMode=0 (OFF)
            UserPrefs::save({ 5, 2, 1.25, 1, false }, tmpPrefs, 18);
            const auto gatedPrefs = UserPrefs::load(tmpPrefs, 18);
            CHECK(!gatedPrefs.vizDisclaimerAccepted);
            CHECK(gatedPrefs.vizMode == 0);
            // Accepted disclaimer allows non-OFF vizMode persistence
            UserPrefs::save({ 5, 2, 1.25, 1, true }, tmpPrefs, 18);
            const auto loadedPrefs = UserPrefs::load(tmpPrefs, 18);
            CHECK(loadedPrefs.themeIdx == 5);
            CHECK(loadedPrefs.vizMode  == 2);
            CHECK(loadedPrefs.knobStyle == 1);
            CHECK(loadedPrefs.vizDisclaimerAccepted);
            CHECK(std::abs(loadedPrefs.zoom - 1.25) < 1e-4);
            tmpPrefs.deleteFile();
            std::printf("PASS: 1:1 Master WAV export + 10-stem Sampler A/B export + UserPrefs round-trip\n");

            // 9. Pattern Rotate + Duplicate-on-Expand (16->32) + Short-Term LUFS metering
            pDst->sequencer.setPatternLength(6, 16);
            pDst->sequencer.setPattern(6, 0x0005ULL); // steps 0 & 2
            pDst->sequencer.setVelocity(6, 0, 111);
            pDst->sequencer.setBassNoteOffset(0, 2, 7);
            pDst->sequencer.rotateChannel(6, 1); // shift right: 0->1, 2->3
            CHECK(pDst->sequencer.getPattern(6) == 0x000AULL);
            CHECK(pDst->sequencer.getVelocity(6, 1) == 111);
            CHECK(pDst->sequencer.getBassNoteOffset(0, 3) == 7);
            pDst->sequencer.rotateChannel(6, -1); // back to 0 & 2
            CHECK(pDst->sequencer.getPattern(6) == 0x0005ULL);

            pDst->sequencer.expandPatternLength(6, 32);
            CHECK(pDst->sequencer.getPatternLength(6) == 32);
            CHECK(pDst->sequencer.getPattern(6) == 0x00050005ULL); // tiled into steps 16 & 18
            CHECK(pDst->sequencer.getVelocity(6, 16) == 111);
            CHECK(pDst->sequencer.getBassNoteOffset(0, 18) == 7);

            OutputAnalyzer lufsCheck;
            lufsCheck.prepare(44100.0);
            lufsCheck.publish();
            CHECK(lufsCheck.getShortTermLufs() <= -59.5f);
            for (int i = 0; i < 44100; ++i)
            {
                const float s = 0.5f * std::sin(2.0f * 3.14159265f * 1000.0f * static_cast<float>(i) / 44100.0f);
                lufsCheck.process(s, s);
            }
            lufsCheck.publish();
            const float lufsVal = lufsCheck.getShortTermLufs();
            CHECK(std::isfinite(lufsVal) && lufsVal > -18.0f && lufsVal < 0.0f);
            std::printf("PASS: Pattern Rotate + Duplicate-on-Expand (16->32) + Short-Term LUFS (%.1f LU)\n", lufsVal);

            // 10. UI StepGrid FLIP & CoreScreen regression test (prevents ParamKnobGroup OOB crash on Kick Face B)
            {
                StepGrid grid(pDst->sequencer, pDst->voiceBank, pDst->apvts,
                              pDst->currentBpm, pDst->internalPlay, pDst->hostPlaying,
                              pDst->visualState, pDst->analyzer, pDst->sequencerUndo,
                              pDst->chaosBus, pDst->chaosBusB, pDst->chaosillator,
                              pDst->beatLfo, pDst->quickSlots, pDst->activeQuickSlot,
                              &pDst->midiLearn);
                grid.setSize(StepGrid::TOTAL_W, StepGrid::TOTAL_H);
                CHECK(grid.getChannelParamCount(0) == 7); // TUNE, DECAY, PUNCH, DRIVE, P-ENV, SUB, RMBL
                for (int ch = 0; ch < StepGrid::NUM_CH; ++ch)
                    grid.setChannelFlipped(ch, true);
                for (int s = 0; s <= static_cast<int>(StepGrid::CoreScreen::Scope); ++s)
                    grid.setCoreScreen(static_cast<StepGrid::CoreScreen>(s));
                juce::Image offscreen(juce::Image::ARGB, StepGrid::TOTAL_W, StepGrid::TOTAL_H, true);
                juce::Graphics g(offscreen);
                grid.paint(g);
                for (int ch = 0; ch < StepGrid::NUM_CH; ++ch)
                    grid.setChannelFlipped(ch, false);
                std::printf("PASS: StepGrid UI FLIP (all 8 channels, Kick=7 params) + 7 CoreScreens + offscreen paint\n");

                // 20. 4-Pad Polyphonic Mini-Sampler (A+B: trigger, loop, stop, reverse, XML round-trip)
                {
                    auto pSmp = std::make_unique<OldSchoolBoxProcessor>();
                    pSmp->prepareToPlay(44100.0, 256);
                    pSmp->sequencer.solo[0].store(false, std::memory_order_relaxed);
                    pSmp->internalPlay.store(false);
                    pSmp->apvts.getParameter(ParamId::CHAOS_ENABLE)->setValueNotifyingHost(0.0f);
                    pSmp->apvts.getParameter(ParamId::CHAOS_VOL)->setValueNotifyingHost(0.95f);

                    // Trigger Pad 0 (one-shot) and Pad 2 (loop + reverse) with Chaos auto-gen OFF
                    pSmp->chaosBus.setPadBank(2, 5);
                    pSmp->chaosBus.togglePadReverse(2);
                    pSmp->chaosBus.togglePadLoop(2); // auto-triggers Pad 2 in loop
                    pSmp->chaosBus.triggerPad(0);

                    juce::AudioBuffer<float> buf(2, 256);
                    juce::MidiBuffer midi;
                    float padPeak = 0.0f;
                    for (int b = 0; b < 120; ++b) // ~0.7 s (> single sample length, verifies loop keeps playing!)
                    {
                        buf.clear(); midi.clear();
                        pSmp->processBlock(buf, midi);
                        for (int i = 0; i < 256; ++i)
                            padPeak = std::max(padPeak, std::abs(buf.getSample(0, i)));
                    }
                    CHECK(padPeak > 0.02f);
                    CHECK(pSmp->chaosBus.isPadPlaying(2)); // still looping after 0.7 s!

                    pSmp->chaosBus.stopPad(2);
                    buf.clear(); midi.clear();
                    pSmp->processBlock(buf, midi);
                    CHECK(!pSmp->chaosBus.isPadPlaying(2));

                    // State XML round-trip for 4-pad banks A & B (including pitch & pan)
                    pSmp->chaosBus.adjustPadPitch(2, 7.0f);
                    pSmp->chaosBus.pads[2].pan.store(0.25f);
                    pSmp->chaosBusB.setPadBank(3, 1);
                    pSmp->chaosBusB.togglePadLoop(3);
                    juce::MemoryBlock stateMem;
                    pSmp->getStateInformation(stateMem);

                    auto pSmp2 = std::make_unique<OldSchoolBoxProcessor>();
                    pSmp2->prepareToPlay(44100.0, 256);
                    pSmp2->setStateInformation(stateMem.getData(), static_cast<int>(stateMem.getSize()));
                    CHECK(pSmp2->chaosBus.pads[2].bankIdx.load() == 5);
                    CHECK(pSmp2->chaosBus.pads[2].loopEnabled.load());
                    CHECK(pSmp2->chaosBus.pads[2].reverse.load());
                    CHECK(std::abs(pSmp2->chaosBus.pads[2].pitchSemis.load() - 7.0f) < 0.01f);
                    CHECK(std::abs(pSmp2->chaosBus.pads[2].pan.load() - 0.25f) < 0.01f);
                    CHECK(pSmp2->chaosBusB.pads[3].bankIdx.load() == 1);
                    CHECK(pSmp2->chaosBusB.pads[3].loopEnabled.load());
                    std::printf("PASS: 4-Pad Mini-Sampler A+B (peak=%.3f, loop, stop, rev, pitch, pan, XML round-trip)\n", padPeak);

                    // 23. State XML bloat regression test: 10 cycles of save -> load -> scene capture/apply
                    //     must keep blob size constant (< 64 KB) and never leave nested <SEQ> inside APVTS!
                    {
                        auto pBloat = std::make_unique<OldSchoolBoxProcessor>();
                        pBloat->prepareToPlay(44100.0, 256);
                        for (int s = 0; s < Scenes::COUNT; ++s)
                            pBloat->captureSceneParams(s);
                        size_t firstSize = 0, lastSize = 0;
                        for (int cycle = 0; cycle < 10; ++cycle)
                        {
                            juce::MemoryBlock blob;
                            pBloat->getStateInformation(blob);
                            if (cycle == 0) firstSize = blob.getSize();
                            lastSize = blob.getSize();
                            pBloat->setStateInformation(blob.getData(), static_cast<int>(blob.getSize()));
                            CHECK(!pBloat->apvts.state.getChildWithName("SEQ").isValid());
                            pBloat->captureSceneParams(cycle % Scenes::COUNT);
                            pBloat->applySceneParams((cycle + 1) % Scenes::COUNT);
                        }
                        CHECK(firstSize > 1000 && lastSize < 65536);
                        CHECK(lastSize <= firstSize + 512);
                        std::printf("PASS: State XML zero-bloat (10 cycles: %zu B -> %zu B, no nested SEQ)\n",
                                    firstSize, lastSize);
                    }

                    // 24. 8x2 ChannelInsertFx + 4x16 Pad Sequencer (audio + XML persistence)
                    {
                        auto pFx = std::make_unique<OldSchoolBoxProcessor>();
                        pFx->prepareToPlay(44100.0, 256);
                        pFx->channelFx.setEnabled(0, 0, true); // Kick Over-Clip
                        pFx->channelFx.setEnabled(4, 0, true); // Perc1 Flanger
                        pFx->channelFx.setEnabled(4, 1, true); // Perc1 2/3 Delay
                        pFx->channelFx.setEnabled(6, 0, true); // Bass1 RAT Drive
                        pFx->channelFx.setEnabled(6, 1, true); // Bass1 HPF 135 Hz
                        pFx->chaosBus.applyEuclideanToPad(0, 4, 0);
                        pFx->chaosBusB.setPadStep(2, 8, true);

                        // Process audio with all selected insert FX + pad sequencer active (AUTO OFF!)
                        pFx->internalPlay.store(true);
                        juce::AudioBuffer<float> buf(2, 256);
                        juce::MidiBuffer midi;
                        float fxPeak = 0.0f;
                        bool allFin = true;
                        for (int b = 0; b < 40; ++b)
                        {
                            buf.clear(); midi.clear();
                            pFx->processBlock(buf, midi);
                            for (int i = 0; i < 256; ++i)
                            {
                                const float l = buf.getSample(0, i);
                                const float r = buf.getSample(1, i);
                                allFin = allFin && std::isfinite(l) && std::isfinite(r);
                                fxPeak = std::max(fxPeak, std::max(std::abs(l), std::abs(r)));
                            }
                        }
                        CHECK(allFin && fxPeak > 0.05f);

                        // XML round-trip for chFx1/chFx2 + pad seqPatterns
                        juce::MemoryBlock fxBlob;
                        pFx->getStateInformation(fxBlob);
                        auto pFx2 = std::make_unique<OldSchoolBoxProcessor>();
                        pFx2->prepareToPlay(44100.0, 256);
                        pFx2->setStateInformation(fxBlob.getData(), static_cast<int>(fxBlob.getSize()));
                        CHECK(pFx2->channelFx.isEnabled(0, 0));
                        CHECK(pFx2->channelFx.isEnabled(4, 0));
                        CHECK(pFx2->channelFx.isEnabled(4, 1));
                        CHECK(pFx2->channelFx.isEnabled(6, 0));
                        CHECK(pFx2->channelFx.isEnabled(6, 1));
                        CHECK(!pFx2->channelFx.isEnabled(1, 0));
                        CHECK(pFx2->chaosBus.getPadPattern(0) == pFx->chaosBus.getPadPattern(0));
                        CHECK(pFx2->chaosBusB.getPadStep(2, 8));
                        std::printf("PASS: 8x2 ChannelInsertFx + 4x16 Pad Sequencer (peak=%.3f, XML round-trip)\n", fxPeak);

                        // 25. Theme System (#30 Semantic Tokens, #31 Per-Instance + XML, #32 .osbtheme JSON) & 3 Knob Styles
                        {
                            // #30: Semantic tokens work purely via ScopedContext (zero index branches)
                            SpaceColours::InstanceContext ctxCrt;
                            ctxCrt.palette = SpaceColours::builtinTheme(3); // CRT-98
                            ctxCrt.themeIdx = 3;
                            CHECK(ctxCrt.palette.phosphorFilter);
                            {
                                SpaceColours::ScopedContext g(&ctxCrt);
                                const auto c = SpaceColours::themed(SpaceColours::neonRed);
                                CHECK(c.getGreen() > c.getRed()); // monochrome green phosphor harmony
                            }

                            // #32: .osbtheme JSON round-trip + safe fallback for partial JSON
                            const auto jsonExport = SpaceColours::paletteToJson(SpaceColours::builtinTheme(13)); // TEKNIVAL 23
                            SpaceColours::ThemePalette parsed;
                            CHECK(SpaceColours::paletteFromJson(jsonExport, parsed));
                            CHECK(parsed.name == "TEKNIVAL 23");
                            CHECK(parsed.masterAccent == SpaceColours::builtinTheme(13).masterAccent);
                            CHECK(parsed.ch[0] == SpaceColours::builtinTheme(13).ch[0]);

                            SpaceColours::ThemePalette partial;
                            CHECK(SpaceColours::paletteFromJson("{\"name\":\"BUNKER LAB\",\"bg\":\"#112233\",\"isLight\":true}", partial));
                            CHECK(partial.name == "BUNKER LAB");
                            CHECK(partial.bg == juce::Colour(0xff112233));
                            CHECK(partial.isLight);
                            CHECK(partial.masterAccent == SpaceColours::builtinTheme(0).masterAccent); // fallback preserved

                            // #31: Two simultaneous processor instances keep independent themes & knob styles + XML round-trip
                            auto pA = std::make_unique<OldSchoolBoxProcessor>();
                            auto pB = std::make_unique<OldSchoolBoxProcessor>();
                            pA->setBuiltinTheme(13); // TEKNIVAL 23
                            pA->setKnobStyle(SpaceColours::KNOB_MOOG);
                            pB->setCustomTheme("BUNKER LAB", "{\"name\":\"BUNKER LAB\",\"bg\":\"#112233\",\"masterAccent\":\"#ff00aa\"}");
                            pB->setKnobStyle(SpaceColours::KNOB_METALLIC);

                            CHECK(pA->instanceThemeIdx.load() == 13);
                            CHECK(pA->instanceKnobStyle.load() == SpaceColours::KNOB_MOOG);
                            CHECK(pB->instanceThemeIdx.load() == -1);
                            CHECK(pB->instanceKnobStyle.load() == SpaceColours::KNOB_METALLIC);

                            juce::MemoryBlock stateA, stateB;
                            pA->getStateInformation(stateA);
                            pB->getStateInformation(stateB);

                            auto pA2 = std::make_unique<OldSchoolBoxProcessor>();
                            auto pB2 = std::make_unique<OldSchoolBoxProcessor>();
                            pA2->setStateInformation(stateA.getData(), static_cast<int>(stateA.getSize()));
                            pB2->setStateInformation(stateB.getData(), static_cast<int>(stateB.getSize()));
                            CHECK(pA2->instanceThemeIdx.load() == 13);
                            CHECK(pA2->instanceKnobStyle.load() == SpaceColours::KNOB_MOOG);
                            CHECK(pB2->instanceThemeIdx.load() == -1);
                            CHECK(pB2->instanceKnobStyle.load() == SpaceColours::KNOB_METALLIC);
                            juce::String ctName, ctJson;
                            pB2->getCustomTheme(ctName, ctJson);
                            CHECK(ctName == "BUNKER LAB");
                            CHECK(ctJson.contains("#ff00aa"));

                            // Offscreen paint check for all 3 Knob Styles (Classic, Metallic Dot, Vintage Moog)
                            SpaceLookAndFeel lnf;
                            juce::Slider testKnob(juce::Slider::RotaryHorizontalVerticalDrag, juce::Slider::NoTextBox);
                            testKnob.setRange(0.0, 1.0, 0.01);
                            testKnob.setValue(0.65);
                            for (int ks = 0; ks < SpaceColours::NUM_KNOB_STYLES; ++ks)
                            {
                                SpaceColours::InstanceContext kCtx;
                                kCtx.palette = SpaceColours::builtinTheme(ks == 1 ? 6 : 13); // Porcelain & Teknival
                                kCtx.knobStyle = ks;
                                lnf.setInstanceContext(&kCtx);
                                juce::Image img(juce::Image::ARGB, 64, 64, true);
                                juce::Graphics g(img);
                                lnf.drawRotarySlider(g, 4, 4, 56, 56, 0.65f, -2.35f, 2.35f, testKnob);
                            }
                            // Verify 5-Level Visual FX & NegativeInvertEffect pixel inversion
                            CHECK(SpaceColours::NUM_VIZ_MODES == 5);
                            {
                                juce::Image srcImg(juce::Image::ARGB, 16, 16, true);
                                {
                                    juce::Graphics sg(srcImg);
                                    sg.fillAll(juce::Colour(0xff204080));
                                }
                                juce::Image dstImg(juce::Image::ARGB, 16, 16, true);
                                {
                                    juce::Graphics dg(dstImg);
                                    SpaceColours::NegativeInvertEffect negFx;
                                    negFx.strength = 1.0f;
                                    negFx.applyEffect(srcImg, dg, 1.0f, 1.0f);
                                }
                                const auto invPx = dstImg.getPixelAt(8, 8);
                                CHECK(invPx.getRed() > 200);
                                CHECK(invPx.getBlue() < 150);
                            }
                            std::printf("PASS: Theme System (#30/#31/#32) + 3 Knob Styles + 5 Visual FX (per-instance XML + .osbtheme JSON + Negative FX + Safety Gate)\n");
                        }

                        // 26. MidiCam DJ preset, Ch16 Gridlock CC 110..112, MidiLearn Ch16 isolation, 1/2B QNT & autoConnectMidiIn persistence
                        {
                            auto pM = std::make_unique<OldSchoolBoxProcessor>();
                            pM->prepareToPlay(44100.0, 256);

                            // Preset 11 (MidiCamDj) loads all 39 CC mappings cleanly
                            MidiControllerPresets::apply(pM->midiLearn, MidiControllerPresets::PresetId::MidiCamDj);
                            const auto ser = pM->midiLearn.serializeMappings();
                            const int mappedCount = juce::StringArray::fromTokens(ser, ",", "").size();
                            CHECK(mappedCount == 39);
                            CHECK(pM->midiLearn.getMappedCc(ParamId::KICK_RUMBLE) == 19);
                            CHECK(pM->midiLearn.getMappedCc(ParamId::DUB_THROW) == 48);
                            CHECK(pM->midiLearn.getMappedCc(ParamId::ISO_KILL_LOW) == 49);
                            CHECK(pM->midiLearn.getMappedCc(ParamId::CHAOS_B_VOL) == 58);

                            // MidiLearn must ignore Ch 16 CC 110..112 (Gridlock control) while still learning Ch 1 CC 110
                            pM->midiLearn.clearMapping(ParamId::KICK_TUNE);
                            pM->midiLearn.toggleLearn(ParamId::KICK_TUNE);
                            CHECK(pM->midiLearn.isLearning(ParamId::KICK_TUNE));
                            {
                                juce::MidiBuffer ch16Buf;
                                ch16Buf.addEvent(juce::MidiMessage::controllerEvent(16, 110, 0x05), 0);
                                ch16Buf.addEvent(juce::MidiMessage::controllerEvent(16, 111, 0x0A), 0);
                                ch16Buf.addEvent(juce::MidiMessage::controllerEvent(16, 112, 3), 0);
                                juce::AudioBuffer<float> audio(2, 256);
                                audio.clear();
                                pM->processBlock(audio, ch16Buf);
                            }
                            CHECK(pM->midiLearn.isLearning(ParamId::KICK_TUNE)); // still armed, not hijacked by Ch 16
                            CHECK(pM->sequencer.quantizeMode.load() == 3);       // CC 112 = 3 (1/2B)
                            // Stopped transport applies CC 110 (0x05) + CC 111 (0x0A -> 0xA0) immediately = 0xA5
                            CHECK(pM->sequencer.mute[0].load());
                            CHECK(!pM->sequencer.mute[1].load());
                            CHECK(pM->sequencer.mute[2].load());
                            CHECK(!pM->sequencer.mute[3].load());
                            CHECK(!pM->sequencer.mute[4].load());
                            CHECK(pM->sequencer.mute[5].load());
                            CHECK(!pM->sequencer.mute[6].load());
                            CHECK(pM->sequencer.mute[7].load());
                            CHECK(pM->midiInCount.load() >= 1u);

                            // XML round-trip must preserve quantizeMode == 3 (1/2B)
                            juce::MemoryBlock qBlob;
                            pM->getStateInformation(qBlob);
                            auto pM2 = std::make_unique<OldSchoolBoxProcessor>();
                            pM2->prepareToPlay(44100.0, 256);
                            pM2->setStateInformation(qBlob.getData(), static_cast<int>(qBlob.getSize()));
                            CHECK(pM2->sequencer.quantizeMode.load() == 3);

                            // UserPrefs autoConnectMidiIn round-trip
                            const auto tmpPrefs2 = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                                       .getChildFile("osb_autoconnect_prefs.settings");
                            tmpPrefs2.deleteFile();
                            UserPrefs::save({ 0, 0, 1.0, 0, false, false }, tmpPrefs2, 18);
                            CHECK(!UserPrefs::load(tmpPrefs2, 18).autoConnectMidiIn);
                            UserPrefs::save({ 0, 0, 1.0, 0, false, true }, tmpPrefs2, 18);
                            CHECK(UserPrefs::load(tmpPrefs2, 18).autoConnectMidiIn);
                            tmpPrefs2.deleteFile();

                            std::printf("PASS: MidiCam DJ (39 CC), Ch16 Gridlock CC 110..112, MidiLearn isolation, 1/2B QNT & UserPrefs round-trip\n");
                        }
                    }
                }
            }
        }
    }
    return 0;
}
