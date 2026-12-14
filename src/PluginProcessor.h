#pragma once
#include <JuceHeader.h>
#include <array>
#include <cstddef>
#include "core/BusLayout.h"
#include "core/VoiceBank.h"
#include "core/ParamLayout.h"
#include "core/Scenes.h"
#include "core/PlateReverb.h"
#include "core/GlueCompressor.h"
#include "core/MasterDrive.h"
#include "core/MasterClipper.h"
#include "core/MasterLimiter.h"
#include "core/OutputAnalyzer.h"
#include "core/VisualState.h"
#include "core/AutoMode.h"
#include "core/SequencerUndo.h"
#include "core/ChaosSampleBus.h"
#include "core/SpiralFx.h"
#include "core/BeatLfo.h"
#include "core/BandIsolator.h"
#include "core/Chaosillator.h"
#include "core/ChannelInsertFx.h"
#include "core/SlotOneShotFx.h"
#include "core/MidiLearn.h"
#include "core/ChannelPatternPresets.h"
#include "Sequencer.h"

class OldSchoolBoxProcessor : public juce::AudioProcessor
{
public:
    OldSchoolBoxProcessor();
    ~OldSchoolBoxProcessor() override = default;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout&) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }   // optional output for sequencing external gear
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return {}; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock&) override;
    void setStateInformation(const void*, int) override;

    juce::AudioProcessorValueTreeState apvts;
    Sequencer   sequencer;
    VoiceBank   voiceBank;
    std::atomic<float> currentBpm { 160.0f };  // host BPM or internal clock BPM
    std::atomic<bool>  internalPlay { false }; // free-run clock when DAW transport is stopped
    std::atomic<bool>  hostPlaying { false };  // true when DAW transport is driving playback

    // Scene snapshots (4 slots) + companion APVTS parameter snapshots (for Snap-Back / REVERT)
    mutable juce::SpinLock                      sceneDataLock;
    std::array<Scenes::Snapshot, Scenes::COUNT> scenes;
    std::array<juce::ValueTree, Scenes::COUNT>  sceneParams;
    Scenes::Snapshot                            preFillSnapshot;
    SequencerUndo                               sequencerUndo;

    // Per-channel 4-slot quick jam pattern presets (lives in processor so editor close/reopen & DAW state preserve them)
    using QuickSlotBank = std::array<std::array<ChannelPatternPresets::Slot, ChannelPatternPresets::SLOTS_PER_CH>, Sequencer::NUM_CHANNELS>;
    QuickSlotBank                               quickSlots {};
    std::array<int, Sequencer::NUM_CHANNELS>    activeQuickSlot {};

    // 1-click MIDI CC Learn manager + lock-free incoming MIDI activity counter
    MidiLearnManager midiLearn;
    std::atomic<uint32_t> midiInCount { 0 };

    // Per-channel 8x2 toggleable insert FX (header icon buttons before LFO)
    ChannelInsertFx  channelFx;
    // 10-channel Assignable & One-Shot Per-Slot FX (Ch 0..7 + Sampler A/B, Step-Lock / Momentary / Latch)
    SlotOneShotFx    slotFx;

    // Live Standalone DJ BPM pitch-bend nudge (-6.0% .. +6.0%, momentary spring-back to 0)
    std::atomic<float> bpmNudgePercent { 0.0f };

    // Lock-free audio-thread parameter snapshot for sample-accurate quantized scene switching
    static constexpr size_t MAX_SCENE_PARAMS = 256;
    struct SceneParamEntry
    {
        juce::RangedAudioParameter* param = nullptr;
        std::atomic<float>*         raw   = nullptr;
    };
    struct SceneParamSnapshot
    {
        std::atomic<bool> valid { false };
        std::array<std::atomic<float>, MAX_SCENE_PARAMS> normValues {};
        std::array<std::atomic<float>, MAX_SCENE_PARAMS> rawValues {};
    };
    std::vector<SceneParamEntry> sceneParamEntries;
    std::array<SceneParamSnapshot, Scenes::COUNT> sceneParamSnapshots {};

    void initSceneParamPtrs()
    {
        sceneParamEntries.clear();
        for (auto* p : getParameters())
        {
            if (auto* rp = dynamic_cast<juce::RangedAudioParameter*>(p))
            {
                if (sceneParamEntries.size() < MAX_SCENE_PARAMS)
                    sceneParamEntries.push_back({ rp, apvts.getRawParameterValue(rp->getParameterID()) });
            }
        }
    }

    static void stripSeqChildren(juce::ValueTree& vt)
    {
        for (auto oldSeq = vt.getChildWithName("SEQ"); oldSeq.isValid(); oldSeq = vt.getChildWithName("SEQ"))
            vt.removeChild(oldSeq, nullptr);
    }

    void captureSamplerToScene(int slot) noexcept
    {
        if (slot < 0 || slot >= Scenes::COUNT) return;
        auto& sc = scenes[idx(slot)];
        auto capDeck = [&](int d, const ChaosSampleBus& bus) {
            auto& dst = sc.samplers[d];
            dst.loopMode       = static_cast<uint8_t>(std::clamp(bus.loopMode.load(std::memory_order_relaxed), 0, 4));
            dst.userReverse    = bus.userReverse.load(std::memory_order_relaxed) ? 1 : 0;
            dst.deckMute       = samplerMute[static_cast<size_t>(d)].load(std::memory_order_relaxed) ? 1 : 0;
            dst.deckSolo       = samplerSolo[static_cast<size_t>(d)].load(std::memory_order_relaxed) ? 1 : 0;
            dst.sliceStartNorm = bus.sliceStartNorm.load(std::memory_order_relaxed);
            for (int p = 0; p < ChaosSampleBus::NUM_PADS; ++p)
            {
                const auto& sp = bus.pads[static_cast<size_t>(p)];
                auto& dp = dst.pads[p];
                dp.bankIdx     = static_cast<uint8_t>(std::clamp(sp.bankIdx.load(std::memory_order_relaxed), 0, ChaosSampleBus::CUSTOM_BANK_IDX));
                dp.loopEnabled = sp.loopEnabled.load(std::memory_order_relaxed) ? 1 : 0;
                dp.reverse     = sp.reverse.load(std::memory_order_relaxed) ? 1 : 0;
                dp.muted       = sp.muted.load(std::memory_order_relaxed) ? 1 : 0;
                dp.chokeGroup  = static_cast<uint8_t>(std::clamp(sp.chokeGroup.load(std::memory_order_relaxed), 0, 2));
                dp.gain        = sp.gain.load(std::memory_order_relaxed);
                dp.pitchSemis  = sp.pitchSemis.load(std::memory_order_relaxed);
                dp.pan         = sp.pan.load(std::memory_order_relaxed);
                dp.sliceStart  = sp.sliceStart.load(std::memory_order_relaxed);
                dp.sliceEnd    = sp.sliceEnd.load(std::memory_order_relaxed);
                dp.attackMs    = sp.attackMs.load(std::memory_order_relaxed);
                dp.decayNorm   = sp.decayNorm.load(std::memory_order_relaxed);
                dp.seqPattern  = sp.seqPattern.load(std::memory_order_relaxed);
            }
        };
        capDeck(0, chaosBus);
        capDeck(1, chaosBusB);
        sc.hasSamplerState = true;
    }

    void applySamplerFromScene(int slot) noexcept
    {
        if (slot < 0 || slot >= Scenes::COUNT) return;
        const auto& sc = scenes[idx(slot)];
        if (!sc.hasSamplerState) return;
        auto appDeck = [&](int d, ChaosSampleBus& bus) {
            const auto& src = sc.samplers[d];
            bus.loopMode.store(std::clamp<int>(src.loopMode, 0, 4), std::memory_order_relaxed);
            bus.userReverse.store(src.userReverse != 0, std::memory_order_relaxed);
            samplerMute[static_cast<size_t>(d)].store(src.deckMute != 0, std::memory_order_relaxed);
            samplerSolo[static_cast<size_t>(d)].store(src.deckSolo != 0, std::memory_order_relaxed);
            bus.sliceStartNorm.store(std::clamp(src.sliceStartNorm, 0.0f, 0.95f), std::memory_order_relaxed);
            for (int p = 0; p < ChaosSampleBus::NUM_PADS; ++p)
            {
                const auto& sp = src.pads[p];
                auto& dp = bus.pads[static_cast<size_t>(p)];
                dp.bankIdx.store(std::clamp<int>(sp.bankIdx, 0, ChaosSampleBus::CUSTOM_BANK_IDX), std::memory_order_release);
                dp.loopEnabled.store(sp.loopEnabled != 0, std::memory_order_release);
                dp.reverse.store(sp.reverse != 0, std::memory_order_release);
                dp.muted.store(sp.muted != 0, std::memory_order_release);
                dp.chokeGroup.store(std::clamp<int>(sp.chokeGroup, 0, 2), std::memory_order_release);
                dp.gain.store(std::clamp(sp.gain, 0.0f, 1.2f), std::memory_order_release);
                dp.pitchSemis.store(std::clamp(sp.pitchSemis, -12.0f, 12.0f), std::memory_order_release);
                dp.pan.store(std::clamp(sp.pan, 0.0f, 1.0f), std::memory_order_release);
                dp.sliceStart.store(std::clamp(sp.sliceStart, 0.0f, 0.94f), std::memory_order_release);
                dp.sliceEnd.store(std::clamp(sp.sliceEnd, 0.05f, 1.0f), std::memory_order_release);
                dp.attackMs.store(std::clamp(sp.attackMs, 1.5f, 250.0f), std::memory_order_release);
                dp.decayNorm.store(std::clamp(sp.decayNorm, 0.02f, 1.0f), std::memory_order_release);
                dp.seqPattern.store(sp.seqPattern, std::memory_order_release);
            }
        };
        appDeck(0, chaosBus);
        appDeck(1, chaosBusB);
    }

    void captureSceneParams(int slot)
    {
        if (slot < 0 || slot >= Scenes::COUNT) return;
        auto cleanState = apvts.copyState();
        stripSeqChildren(cleanState);
        const size_t n = sceneParamEntries.size();
        std::array<float, 256> normBuf {}, rawBuf {};
        for (size_t i = 0; i < n; ++i)
        {
            normBuf[i] = sceneParamEntries[i].param->getValue();
            rawBuf[i]  = (sceneParamEntries[i].raw != nullptr)
                ? sceneParamEntries[i].raw->load(std::memory_order_relaxed)
                : sceneParamEntries[i].param->convertFrom0to1(normBuf[i]);
        }
        const juce::SpinLock::ScopedLockType sl(sceneDataLock);
        captureSamplerToScene(slot);
        sceneParams[idx(slot)] = std::move(cleanState);
        auto& snap = sceneParamSnapshots[idx(slot)];
        snap.valid.store(false, std::memory_order_release);
        for (size_t i = 0; i < n; ++i)
        {
            snap.normValues[i].store(normBuf[i], std::memory_order_relaxed);
            snap.rawValues[i].store(rawBuf[i], std::memory_order_relaxed);
        }
        snap.valid.store(true, std::memory_order_release);
    }

    // Rebuilds audio-thread SceneParamSnapshot from the stored sceneParams[slot] ValueTree
    // (must run after setStateInformation so quantized Scene switch / REVERT recalls loaded params).
    void rebuildSceneParamSnapshotFromTree(int slot)
    {
        if (slot < 0 || slot >= Scenes::COUNT) return;
        juce::ValueTree vt;
        {
            const juce::SpinLock::ScopedLockType sl(sceneDataLock);
            if (sceneParams[idx(slot)].isValid())
                vt = sceneParams[idx(slot)].createCopy();
        }
        const size_t n = sceneParamEntries.size();
        std::array<float, 256> normBuf {}, rawBuf {};
        for (size_t i = 0; i < n; ++i)
        {
            auto* rp = sceneParamEntries[i].param;
            float normVal = rp->getValue();
            float rawVal  = (sceneParamEntries[i].raw != nullptr)
                ? sceneParamEntries[i].raw->load(std::memory_order_relaxed)
                : rp->convertFrom0to1(normVal);
            if (vt.isValid())
            {
                const auto pid = rp->getParameterID();
                for (int c = 0; c < vt.getNumChildren(); ++c)
                {
                    const auto child = vt.getChild(c);
                    if (child.getProperty("id").toString() == pid && child.hasProperty("value"))
                    {
                        rawVal  = static_cast<float>(static_cast<double>(child.getProperty("value")));
                        normVal = std::clamp(rp->convertTo0to1(rawVal), 0.0f, 1.0f);
                        break;
                    }
                }
            }
            normBuf[i] = normVal;
            rawBuf[i]  = rawVal;
        }
        const juce::SpinLock::ScopedLockType sl(sceneDataLock);
        auto& snap = sceneParamSnapshots[idx(slot)];
        snap.valid.store(false, std::memory_order_release);
        for (size_t i = 0; i < n; ++i)
        {
            snap.normValues[i].store(normBuf[i], std::memory_order_relaxed);
            snap.rawValues[i].store(rawBuf[i], std::memory_order_relaxed);
        }
        snap.valid.store(true, std::memory_order_release);
    }

    // Audio-thread RT-safe (zero allocs, zero locks) scene parameter apply on bar boundary
    void applySceneParamsAudioThread(int slot) noexcept
    {
        if (slot < 0 || slot >= Scenes::COUNT) return;
        applySamplerFromScene(slot);
        const auto& snap = sceneParamSnapshots[idx(slot)];
        if (!snap.valid.load(std::memory_order_acquire)) return;
        const size_t n = sceneParamEntries.size();
        for (size_t i = 0; i < n; ++i)
        {
            sceneParamEntries[i].param->setValue(snap.normValues[i].load(std::memory_order_relaxed));
            if (sceneParamEntries[i].raw != nullptr)
                sceneParamEntries[i].raw->store(snap.rawValues[i].load(std::memory_order_relaxed), std::memory_order_relaxed);
        }
    }

    // Message-thread full sync (notifies DAW host & UI listeners after audio-thread switch or manual load)
    void applySceneParams(int slot)
    {
        if (slot < 0 || slot >= Scenes::COUNT) return;
        juce::ValueTree cleanState;
        {
            const juce::SpinLock::ScopedLockType sl(sceneDataLock);
            applySamplerFromScene(slot);
            if (sceneParams[idx(slot)].isValid())
                cleanState = sceneParams[idx(slot)].createCopy();
        }
        if (cleanState.isValid())
        {
            stripSeqChildren(cleanState);
            apvts.replaceState(cleanState);
            const size_t n = sceneParamEntries.size();
            std::array<float, 256> normBuf {}, rawBuf {};
            for (size_t i = 0; i < n; ++i)
            {
                normBuf[i] = sceneParamEntries[i].param->getValue();
                rawBuf[i]  = (sceneParamEntries[i].raw != nullptr)
                    ? sceneParamEntries[i].raw->load(std::memory_order_relaxed)
                    : sceneParamEntries[i].param->convertFrom0to1(normBuf[i]);
            }
            const juce::SpinLock::ScopedLockType sl(sceneDataLock);
            auto& snap = sceneParamSnapshots[idx(slot)];
            snap.valid.store(false, std::memory_order_release);
            for (size_t i = 0; i < n; ++i)
            {
                snap.normValues[i].store(normBuf[i], std::memory_order_relaxed);
                snap.rawValues[i].store(rawBuf[i], std::memory_order_relaxed);
            }
            snap.valid.store(true, std::memory_order_release);
        }
    }

    std::atomic<bool> uiSceneSyncPending { false };

    // Per-instance UI theme & knob style state (#31 & #32 — independent per DAW instance, persisted in XML/.osb)
    std::atomic<int>      instanceThemeIdx  { 0 };   // 0..17 built-in, or -1 for custom .osbtheme JSON
    std::atomic<int>      instanceKnobStyle { 0 };   // 0=Classic, 1=Metallic Dot, 2=Vintage Moog
    std::atomic<uint32_t> instanceThemeGen  { 1 };
    mutable juce::SpinLock themeStateLock;
    juce::String customThemeName;
    juce::String customThemeJson;

    void setBuiltinTheme(int idx)
    {
        {
            const juce::SpinLock::ScopedLockType sl(themeStateLock);
            customThemeName.clear();
            customThemeJson.clear();
        }
        instanceThemeIdx.store(std::clamp(idx, 0, 17), std::memory_order_release);
        instanceThemeGen.fetch_add(1, std::memory_order_release);
    }

    void setCustomTheme(const juce::String& name, const juce::String& json)
    {
        {
            const juce::SpinLock::ScopedLockType sl(themeStateLock);
            customThemeName = name;
            customThemeJson = json;
        }
        instanceThemeIdx.store(-1, std::memory_order_release);
        instanceThemeGen.fetch_add(1, std::memory_order_release);
    }

    void setKnobStyle(int style)
    {
        instanceKnobStyle.store(std::clamp(style, 0, 2), std::memory_order_release);
        instanceThemeGen.fetch_add(1, std::memory_order_release);
    }

    void getCustomTheme(juce::String& nameOut, juce::String& jsonOut) const
    {
        const juce::SpinLock::ScopedLockType sl(themeStateLock);
        nameOut = customThemeName;
        jsonOut = customThemeJson;
    }

    double getSampleRateSafe() const { return currentSampleRate > 1000.0 ? currentSampleRate : 44100.0; }

    // 1:1 offline 4-bar 24-bit WAV mixdown through the full Master FX + Sampler A/B + SpiralFx + BeatLFO chain
    juce::File exportMasterWav4Bars(double sampleRate = 0.0);

    // Master FX + analyzer (audio thread only, except analyzer which exposes atomic state)
    PlateReverb     plateReverb;
    MasterDrive     masterDrive;
    MasterClipper   masterClipper;
    GlueCompressor  glueComp;
    MasterLimiter   masterLimiter;
    OutputAnalyzer  analyzer;
    VisualState     visualState;
    AutoMode        autoMode;
    ChaosSampleBus  chaosBus;
    ChaosSampleBus  chaosBusB;
    SpiralFx        spiralFx;
    BeatLfoBank     beatLfo;
    BandIsolator    bandIsolator;
    Chaosillator    chaosillator;
    bool            autoPrevEnabled = false;
    std::atomic<bool> dubThrowHeld { false };
    std::atomic<bool> killSubHeld  { false };
    std::atomic<bool> masterClipping { false };
    std::atomic<bool> panicRequest { false };
    void requestPanic() { panicRequest.store(true, std::memory_order_release); }

    static constexpr int TOTAL_AUX_BUSES = OsbBus::COUNT + 2; // 8 voices + Sampler A (bus 9) + Sampler B (bus 10)

    // Per-deck Sampler A / B Mute & Solo (anti-click 5 ms ramp in audio thread)
    std::array<std::atomic<bool>, 2> samplerMute { { false, false } };
    std::array<std::atomic<bool>, 2> samplerSolo { { false, false } };
    bool anySamplerSolo() const noexcept
    {
        return samplerSolo[0].load(std::memory_order_relaxed)
            || samplerSolo[1].load(std::memory_order_relaxed);
    }
    bool isSamplerAudible(int deck) const noexcept
    {
        if (deck < 0 || deck > 1) return false;
        const bool muted = samplerMute[static_cast<size_t>(deck)].load(std::memory_order_relaxed);
        const bool anyGlobalSolo = anySamplerSolo() || sequencer.anyChannelSolo();
        if (anyGlobalSolo)
            return samplerSolo[static_cast<size_t>(deck)].load(std::memory_order_relaxed) && !muted;
        return !muted;
    }

private:
    static std::size_t idx(int i) { return static_cast<std::size_t>(i); }

    std::array<int, Sequencer::NUM_CHANNELS> lastSteps;
    int64_t prevBar = -1;
    double currentSampleRate = 44100.0;
    double internalPpq = 0.0;
    float  lastHostBpm = -1.0f;
    uint32_t audioRng = 0xC0FFEE42u;  // audio-thread RNG for probability/humanise
    std::array<int, Sequencer::NUM_CHANNELS> pendingMidiNotes;  // currently-on out-MIDI notes per channel
    std::array<int, 2> midiHeldBassNotes { -1, -1 };            // currently-held incoming MIDI bass notes (legato-safe)
    std::array<int, 2> midiPrevHeldBassNotes { -1, -1 };        // 2-key legato fallback note per bass channel
    int64_t exportMaxGlobalStep = -1;                           // >= 0 during offline 4-bar export to prevent G=64 wrap
    juce::MidiBuffer outMidiBuffer;                             // pre-allocated in prepareToPlay, zero RT allocs

    // Mono crossover: single-state side LP filter per bus (below 300/150 Hz -> mono; zero-cost fast-skip when centered)
    struct CrossoverState {
        float lpSide = 0.0f;
    };
    std::array<CrossoverState, OsbBus::COUNT> crossover {};
    float crossoverAlpha     = 0.04f;   // normal — 300 Hz
    float tightCrossoverAlpha = 0.02f;  // tight — 150 Hz

    // Master low-cut HP for TIGHT mode (one-pole HP @ 40 Hz)
    float tightHpL = 0.0f, tightHpR = 0.0f;
    float tightHpPrevL = 0.0f, tightHpPrevR = 0.0f;
    float tightHpAlpha = 0.99f;

    // Master 8 Hz DC Blocker (pre-Glue/Limiter/Phase meter — preserves headroom & prevents DC bias)
    float masterDcAlpha = 0.9988f;
    float masterDcPrevL = 0.0f, masterDcOutL = 0.0f;
    float masterDcPrevR = 0.0f, masterDcOutR = 0.0f;

    // Master Linkwitz-Riley LR4 (24 dB/oct) Elliptical M/S Mono-Maker @ 120 Hz.
    // Phase-coherent: AP2(120 Hz) runs on Mid and dry Side so Mid & Side stay 0-deg phase-locked
    // across 80-300 Hz and zero cancellation notches occur during the 5 ms toggle ramp.
    struct BiquadState { float z1 = 0.0f, z2 = 0.0f; };
    float lr4B0 = 1.0f, lr4B1 = 0.0f, lr4B2 = 0.0f, lr4A1 = 0.0f, lr4A2 = 0.0f;
    BiquadState sideLr4A {}, sideLr4B {};
    BiquadState midLr4A {}, midLr4B {};
    BiquadState midAp2 {}, sideAp2 {};
    // Phase- and DC-aligned reference path for click-free, zero-notch MASTER_FX_BYPASS A/B
    // Uses 4-biquad AP2(250)+AP2(2500) instead of 18-biquad full BandIsolator (-78% bypass ref CPU).
    float bypDcPrevL = 0.0f, bypDcOutL = 0.0f;
    float bypDcPrevR = 0.0f, bypDcOutR = 0.0f;
    BiquadState bypAp2L {}, bypAp2R {};
    BandIsolator::State bypIsoAp1[2] {}, bypIsoAp2[2] {};

    // Master Reverb wet HPF @ 250 Hz + Master Delay smooth 12 dB/oct HPF @ 300 Hz & 6 kHz damping
    float delHp1L = 0.0f, delHp1PrevL = 0.0f, delHp2L = 0.0f, delHp2PrevL = 0.0f;
    float delHp1R = 0.0f, delHp1PrevR = 0.0f, delHp2R = 0.0f, delHp2PrevR = 0.0f;
    float delLpL  = 0.0f, delLpR      = 0.0f;
    float delHpAlpha = 0.95f, delLpAlpha = 0.45f;
    float revWetHpL = 0.0f, revWetHpR = 0.0f, revWetPrevL = 0.0f, revWetPrevR = 0.0f;
    float fxWetHpAlpha = 0.96f;
    int   reverbContentHold = 0;

    // Per-sample parameter smoothing (~10 ms, eliminates zipper noise on live automation, #28)
    float paramSmoothAlpha = 0.002f;
    float smDrive = 0.0f, smDelayMix = 0.0f, smReverbMix = 0.0f, smCompAmt = 0.0f;
    float smClipAmt = 0.0f;
    float smDjFilter = 0.0f;
    float smMasterVol = 1.0f;
    std::array<float, OsbBus::COUNT> smVol {};
    std::array<float, OsbBus::COUNT> smPan {};
    std::array<float, OsbBus::COUNT> cachedPanIn {};
    std::array<float, OsbBus::COUNT> cachedPanL {};
    std::array<float, OsbBus::COUNT> cachedPanR {};
    std::array<std::atomic<float>*, OsbBus::COUNT> volParams {};
    std::array<std::atomic<float>*, OsbBus::COUNT> panParams {};
    // Cached hot-path APVTS raw pointers (zero string-hash lookups in processBlock)
    struct CachedProcParams
    {
        std::atomic<float>* swing = nullptr, *midiOut = nullptr, *autoEnable = nullptr, *autoMut = nullptr, *autoDrift = nullptr;
        std::atomic<float>* chaosEnable = nullptr, *chaosBank = nullptr, *chaosDens = nullptr, *chaosGate = nullptr;
        std::atomic<float>* chaosGrit = nullptr, *chaosPitch = nullptr, *chaosVol = nullptr, *chaosClean = nullptr, *chaosDuck = nullptr;
        std::atomic<float>* chaosBEnable = nullptr, *chaosBBank = nullptr, *chaosBDens = nullptr, *chaosBGate = nullptr;
        std::atomic<float>* chaosBGrit = nullptr, *chaosBPitch = nullptr, *chaosBVol = nullptr, *chaosBClean = nullptr, *chaosBDuck = nullptr;
        std::atomic<float>* monoSub = nullptr, *dubThrow = nullptr, *tight = nullptr;
        std::atomic<float>* masterDrive = nullptr, *delayFb = nullptr, *delayMix = nullptr, *delaySync = nullptr, *delayTime = nullptr;
        std::atomic<float>* reverbSize = nullptr, *reverbMix = nullptr, *compAmt = nullptr, *spiralDrive = nullptr;
        std::atomic<float>* compMix = nullptr, *drivePost = nullptr, *fxBypass = nullptr, *masterClip = nullptr;
        std::atomic<float>* limOn = nullptr, *limCeil = nullptr, *limTrim = nullptr, *monoCheck = nullptr, *dim = nullptr;
        std::atomic<float>* xyX = nullptr, *xyY = nullptr, *xyMix = nullptr, *xyMode = nullptr, *xyTarget = nullptr, *xyHold = nullptr;
        std::atomic<float>* isoKillLow = nullptr, *isoKillMid = nullptr, *isoKillHigh = nullptr;
        std::atomic<float>* djFilter = nullptr, *masterVol = nullptr;
    } procParams;
    static float loadParam(const std::atomic<float>* p) noexcept { return p ? p->load(std::memory_order_relaxed) : 0.0f; }
    // Click-free on/off: linear ~5 ms gain ramps for channel mute/solo and the
    // TIGHT / MONO<120 master switches (filters always run so their state is warm).
    std::array<float, OsbBus::COUNT> smAudible {};
    std::array<float, 2> smSamplerAudible { 1.0f, 1.0f };
    std::array<float, 2> smChaosVol { 0.85f, 0.85f };
    float smTight = 0.0f, smMonoSub = 0.0f;
    float smMasterFxBypass = 0.0f, smMonoCheck = 0.0f, smDim = 0.0f;
    float toggleRampStep = 1.0f / 220.0f;
    // Last-seen APVTS values for bidirectional DAW-automation <-> XY pad sync (atomic, 0 RT allocs)
    std::atomic<float> lastApvtsXyX { 0.5f }, lastApvtsXyY { 0.5f }, lastApvtsXyMix { 1.0f };
    std::atomic<int>   lastApvtsXyMode { 0 }, lastApvtsXyTarget { 0 }, lastActiveXyTarget { 0 };
    std::atomic<bool>  lastApvtsXyHold { false };
    float delaySmoothCoeff = 0.0004f, delayThrowAlpha = 0.0045f;

    // Master Bipolar DJ Isolator ("WASH") — 2-pole SVF per channel (LP < 0, bypass 0, HP > 0)
    struct DjSvf { float ic1 = 0.0f, ic2 = 0.0f; };
    DjSvf djSvfL {}, djSvfR {};
    float cachedDjVal = 0.0f, cachedDjA1 = 0.0f, cachedDjA2 = 0.0f, cachedDjA3 = 0.0f;
    float cachedDjK = 1.0f, cachedDjMix = 0.0f;
    bool  cachedDjIsHp = false, cachedDjValid = false;
    // Momentary KILL SUB (phase-coherent LR4 24 dB/oct HPF @ 120 Hz inside AP2(120) stage, 12 ms clickless fade)
    float smKillSub = 0.0f, killFadeAlpha = 0.002f;

    // Sample-accurate latency alignment for DAW Multi-Out Aux Buses 1..10 (matches MasterLimiter lookahead)
    struct AuxDelayLine
    {
        std::vector<float> bufL, bufR;
        int pos = 0;
        int delaySamples = 0;
        int drainRem = 0;
        void prepare(int d)
        {
            delaySamples = std::max(0, d);
            const int sz = std::max(1, delaySamples);
            bufL.assign(static_cast<size_t>(sz), 0.0f);
            bufR.assign(static_cast<size_t>(sz), 0.0f);
            pos = 0;
            drainRem = 0;
        }
        void reset() noexcept
        {
            std::fill(bufL.begin(), bufL.end(), 0.0f);
            std::fill(bufR.begin(), bufR.end(), 0.0f);
            pos = 0;
            drainRem = 0;
        }
        bool needsDrain() const noexcept { return delaySamples > 0 && drainRem > 0; }
        inline void process(float& L, float& R) noexcept
        {
            if (delaySamples <= 0) return;
            const float inL = L, inR = R;
            if (std::abs(inL) > 1.0e-6f || std::abs(inR) > 1.0e-6f)
                drainRem = delaySamples;
            else if (drainRem > 0)
                --drainRem;
            const float outL = bufL[static_cast<size_t>(pos)];
            const float outR = bufR[static_cast<size_t>(pos)];
            bufL[static_cast<size_t>(pos)] = inL;
            bufR[static_cast<size_t>(pos)] = inR;
            if (++pos >= delaySamples) pos = 0;
            L = outL;
            R = outR;
        }
    };
    std::array<AuxDelayLine, TOTAL_AUX_BUSES> auxLatency {};

    // Master stereo delay line, allocated in prepareToPlay for 2 seconds at
    // the host sample rate (4-point Hermite cubic interpolation + authentic Dub Throw send gate).
    struct DelayState {
        std::vector<float> bufL, bufR;
        int writePos = 0;
        int size = 1;
        float smoothedDelay = -1.0f;   // 55 ms tape-style smoothed delay time (<0 snaps on first use)
        float throwSendEnv  = 0.0f;    // 5 ms clickless Dub Throw input send gate
        float tailEnergy    = 0.0f;    // tracks current delay line peak to keep tails audible
        int   contentHold   = 0;       // samples remaining while written echoes travel through delay line
        bool  throwTailActive = false; // true only while a DUB THROW tail is still decaying
    };
    DelayState delay {};

    // Headless-safe 60 Hz flush of incoming MIDI CC values & quantized Scene APVTS sync (works with editor closed)
    struct MidiFlushTimer : juce::Timer
    {
        OldSchoolBoxProcessor& proc;
        explicit MidiFlushTimer(OldSchoolBoxProcessor& p) : proc(p) {}
        ~MidiFlushTimer() override { stopTimer(); }
        void timerCallback() override
        {
            proc.midiLearn.flushToParameters();
            const int pendingScene = proc.sequencer.pendingParamSceneApply.exchange(-1, std::memory_order_acq_rel);
            if (pendingScene >= 0 && pendingScene < Scenes::COUNT)
            {
                proc.applySceneParams(pendingScene);
                proc.uiSceneSyncPending.store(true, std::memory_order_release);
            }
        }
    } midiFlushTimer { *this };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OldSchoolBoxProcessor)
};
