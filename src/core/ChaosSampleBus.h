#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <mutex>
#include <vector>
#include "Euclidean.h"
#include "../voices/DspConstants.h"

// Underground Sample Bus / Chaos Generator ("TEKNO DNA")
//
// 100% RT-safe:
// - 8 built-in procedurally synthesized Free Tekno one-shots ready at second 0
//   (WHISTLE_98, SIREN_23, RADIO_VOX, ACID_GLITCH, IND_CLANG, LASER_8BIT, TRAIN_HORN, METAL_SCRP)
// - Optional custom WAV/AIFF loader (max 8s) parsed on UI thread and swapped lock-free
// - Mid-Range Auto-Carver (24 dB/oct HPF @ 400 Hz + megaphone resonant bandpass)
// - Akai S950 sample-rate reducer + console grit + DC blocker
// - Bar-aware trigger engine (turnarounds on bar 4/8/16 + rising-pitch stutter on FILL)
// - Euclidean 1/16 auto-gate + pitch/reverse randomization + auto-panning + Dub-Throw flag
class ChaosSampleBus
{
public:
    static constexpr int NUM_FACTORY_BANKS = 8;
    static constexpr int CUSTOM_BANK_IDX   = 8;
    static constexpr int PREVIEW_POINTS    = 64;
    static constexpr int NUM_PADS          = 4;

    struct SampleData
    {
        std::vector<float> samples;  // L (or mono) normalized @ decodedSr
        std::vector<float> samplesR; // R for stereo custom WAVs (empty = mono)
        double             decodedSr = 44100.0;
        juce::String       name;
        juce::String       filePath;
    };

    struct PadSlot
    {
        static constexpr int NUM_PAD_CUSTOM_SLOTS = 4;
        std::atomic<int>   bankIdx      { 0 };     // 0..7 factory, 8 = custom WAV
        std::atomic<bool>  loopEnabled  { false }; // continuous loop on/off
        std::atomic<bool>  reverse      { false }; // reverse playback on/off
        std::atomic<bool>  muted        { false }; // mute pad
        std::atomic<float> gain         { 0.92f }; // 0..1.2
        std::atomic<float> pitchSemis   { 0.0f };  // -12..+12 semitones
        std::atomic<float> pan          { 0.5f };  // 0=L, 0.5=C, 1=R
        std::atomic<float> sliceStart   { 0.0f };  // 0..0.95
        std::atomic<float> sliceEnd     { 1.0f };  // 0.05..1.0
        std::atomic<float> attackMs     { 1.5f };  // 1.5..250 ms AD attack
        std::atomic<float> decayNorm    { 1.0f };  // 1.0 = full sample, <1 = AD decay
        std::atomic<int>   chokeGroup   { 0 };     // 0=OFF, 1=GRP A, 2=GRP B
        std::atomic<uint16_t> seqPattern { 0u };   // 16-step per-pad sequencer bitmask
        std::atomic<bool>  triggerReq   { false }; // UI -> Audio immediate fire
        std::atomic<bool>  stopReq      { false }; // UI -> Audio immediate stop (declicked)
        std::atomic<bool>  queuedTrigger { false }; // UI -> Audio quantized QNT play/stop

        std::atomic<bool>  playing      { false }; // Audio -> UI LED
        std::atomic<float> playheadNorm { -1.0f }; // Audio -> UI playhead
        std::atomic<float> peakOut      { 0.0f };  // Audio -> UI per-pad live meter

        std::array<std::shared_ptr<SampleData>, NUM_PAD_CUSTOM_SLOTS> customSlots;
        std::array<std::atomic<const SampleData*>, NUM_PAD_CUSTOM_SLOTS> customPtrs {};
        std::atomic<int>  customReadSlot   { 0 };
        std::atomic<int>  audioReadingSlot { -1 };
        std::atomic<bool> hasCustom        { false };
        std::atomic<uint32_t> loadGen      { 0 };
        juce::String      customFilePath;
        juce::String      customName;

        // Audio-thread playback state
        bool   active           = false;
        bool   revPlay          = false;
        double playPos          = 0.0;
        float  cachedPitchSemis = 0.0f;
        double cachedPlayRate   = 1.0;
        float  cachedPan        = -1.0f;
        float  cachedPanL       = 0.70710678f;
        float  cachedPanR       = 0.70710678f;
        float  muteEnv          = 1.0f;
        float  peakLocal        = 0.0f;
        float  playheadLocal    = -1.0f;
        float  attackEnv        = 1.0f;
        float  decayEnv         = 1.0f;
        float  padAttackInc     = 0.015f;
        float  padDecayCoef     = 1.0f;
        float  declickTailL     = 0.0f;
        float  declickTailR     = 0.0f;
        float  lastRawL         = 0.0f;
        float  lastRawR         = 0.0f;
        double activeBufSr      = 44100.0;
        const std::vector<float>* activeBuf  = nullptr;
        const std::vector<float>* activeBufR = nullptr;

        // Per-block audio snapshot (avoids per-sample atomic loads in hot loop)
        float  blkSliceStart    = 0.0f;
        float  blkSliceEnd      = 1.0f;
        bool   blkLoop          = false;
        bool   blkMuted         = false;
        float  blkGain          = 0.92f;
    };

    std::array<PadSlot, NUM_PADS> pads {};
    std::atomic<int> selectedPad { 0 };

    void initDefaultPadBanks(int bankOffset)
    {
        for (int p = 0; p < NUM_PADS; ++p)
        {
            if (!pads[static_cast<size_t>(p)].hasCustom.load(std::memory_order_acquire))
                pads[static_cast<size_t>(p)].bankIdx.store((bankOffset + p) % NUM_FACTORY_BANKS, std::memory_order_release);
        }
    }

    ~ChaosSampleBus()
    {
        if (lifetime)
        {
            std::lock_guard<std::mutex> lg(lifetime->mtx);
            lifetime->alive = false;
        }
    }

    juce::String getCustomFilePath() const
    {
        const juce::ScopedLock sl(sampleMetaLock);
        return customFilePath;
    }

    juce::String getPadCustomFilePath(int padIdx) const
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return {};
        const juce::ScopedLock sl(sampleMetaLock);
        return pads[static_cast<size_t>(padIdx)].customFilePath;
    }

    static const char* bankName(int idx)
    {
        static const char* kNames[NUM_FACTORY_BANKS + 1] = {
            "WHISTLE_98", "SIREN_23", "RADIO_VOX", "ACID_GLITCH",
            "IND_CLANG",  "LASER_8B", "TRAIN_HRN", "METAL_SCRP", "CUSTOM_WAV"
        };
        return kNames[std::clamp(idx, 0, NUM_FACTORY_BANKS)];
    }

    void prepare(double sr)
    {
        sampleRate = std::max(8000.0, sr);
        atomicSampleRate.store(sampleRate, std::memory_order_release);
        // S950 GRIT hold rate is defined in Hz at the 44.1 kHz voicing rate (1.0 at 44.1 kHz exactly)
        gritRateRatio = std::abs(sampleRate - 44100.0) < 1.0e-6 ? 1.0f : static_cast<float>(44100.0 / sampleRate);
        // One-shot end fade: 15 ms raised cosine at any rate (was 64 samples: 1.45 ms at 44.1 kHz,
        // 0.33 ms at 192 kHz), so a sample that ends above silence releases instead of clicking.
        endFadeSamples = std::max(64.0, 0.015 * sampleRate);
        cleanRampStep  = static_cast<float>(1.0 / std::max(1.0, 0.005 * sampleRate));
        smClean        = 0.0f;
        hpAlpha  = static_cast<float>(std::exp(-Dsp::TWO_PI * 400.0 / sampleRate));
        outLpAlpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 13500.0 / sampleRate));
        dcAlpha  = static_cast<float>(std::exp(-Dsp::TWO_PI * 20.0  / sampleRate));
        gateAlpha = 1.0f - static_cast<float>(std::exp(-1.0 / (0.004 * sampleRate)));
        attackInc = 1.0f / static_cast<float>(std::max(1.0, 0.0015 * sampleRate)); // 1.5 ms anti-click fade-in
        declickCoeff = static_cast<float>(std::exp(-1.0 / (0.0018 * sampleRate)));
        padPeakDecay = static_cast<float>(std::exp(-1.0 / (0.028 * sampleRate)));
        declickTailL = declickTailR = lastRawL = lastRawR = 0.0f;
        mainAttackEnv = 1.0f;
        busFxL = {};
        busFxR = {};
        srPhase = 0.0f;
        cachedGrit = -1.0f;
        cachedSrStep = 1.0f;
        cachedDeckPitchNorm = -1.0f;
        cachedDeckAutoOn = false;
        cachedDeckPitchMul = 1.0;
        active = false;
        playPos = 0.0;
        playRate = 1.0;
        activeBufSr = sampleRate;
        activeBuf = nullptr;
        activeBufR = nullptr;
        audioReadingSlot.store(-1, std::memory_order_seq_cst);
        mainPlayheadLocal = -1.0f;
        playheadNorm.store(-1.0f, std::memory_order_relaxed);
        audioActiveUi.store(false, std::memory_order_relaxed);
        gateEnv = 1.0f;
        gateTarget = 1.0f;
        panPos = 0.5f;
        eucMask = 0xFFFFULL;

        for (auto& pad : pads)
        {
            pad.active = false;
            pad.playPos = 0.0;
            pad.cachedPan = -1.0f;
            pad.muteEnv = pad.muted.load(std::memory_order_relaxed) ? 0.0f : 1.0f;
            pad.peakLocal = 0.0f;
            pad.playheadLocal = -1.0f;
            pad.declickTailL = pad.declickTailR = pad.lastRawL = pad.lastRawR = 0.0f;
            pad.activeBuf = nullptr;
            pad.activeBufR = nullptr;
            pad.activeBufSr = sampleRate;
            pad.audioReadingSlot.store(-1, std::memory_order_seq_cst);
            pad.playing.store(false, std::memory_order_relaxed);
            pad.playheadNorm.store(-1.0f, std::memory_order_relaxed);
            pad.peakOut.store(0.0f, std::memory_order_relaxed);
            pad.queuedTrigger.store(false, std::memory_order_relaxed);
        }

        if (std::abs(sampleRate - builtFactorySr) > 1.0)
        {
            const juce::ScopedLock sl(sampleMetaLock);
            buildFactoryBank();
            builtFactorySr = sampleRate;
            updatePreviewFromActive();
        }
    }

    // Background-thread WAV/AIFF decode & resample (zero UI/audio glitch when dropping 8s files at 170 BPM!)
    void loadCustomFileAsync(const juce::File& file, std::function<void(bool)> onCompleteOnMessageThread)
    {
        const double sr = atomicSampleRate.load(std::memory_order_acquire);
        const uint32_t gen = deckLoadGen.fetch_add(1, std::memory_order_acq_rel) + 1;
        auto guard = lifetime;
        juce::Thread::launch([this, guard, gen, file, sr, onDone = std::move(onCompleteOnMessageThread)]() mutable {
            auto loaded = decodeFileOffThread(file, sr);
            juce::MessageManager::callAsync([this, guard, gen, sample = std::move(loaded), finish = std::move(onDone)]() mutable {
                std::unique_lock<std::mutex> ul(guard->mtx);
                if (!guard->alive)
                    return;
                bool ok = false;
                if (deckLoadGen.load(std::memory_order_acquire) == gen
                    && sample && !sample->samples.empty())
                {
                    commitCustomSampleOnUiThread(std::move(sample));
                    ok = true;
                }
                ul.unlock();
                if (finish) finish(ok);
            });
        });
    }

    // Synchronous helper (tests / CLI / setStateInformation): decodes and commits immediately
    bool loadCustomFile(const juce::File& file)
    {
        const double sr = atomicSampleRate.load(std::memory_order_acquire);
        deckLoadGen.fetch_add(1, std::memory_order_acq_rel);
        auto decoded = decodeFileOffThread(file, sr);
        if (!decoded || decoded->samples.empty())
            return false;
        commitCustomSampleOnUiThread(std::move(decoded));
        return true;
    }

    void clearCustomFile()
    {
        deckLoadGen.fetch_add(1, std::memory_order_acq_rel);
        const juce::ScopedLock sl(sampleMetaLock);
        hasCustom.store(false, std::memory_order_seq_cst);
        customFilePath.clear();
        for (int s = 0; s < NUM_CUSTOM_SLOTS; ++s)
        {
            customPtrs[static_cast<size_t>(s)].store(nullptr, std::memory_order_seq_cst);
            if (customSlots[static_cast<size_t>(s)])
                retiredSamples.push_back({ -1, s, std::move(customSlots[static_cast<size_t>(s)]) });
        }
        collectGarbageLocked();
    }

    // Background-thread WAV/AIFF decode & resample into a specific pad (0..3)
    void loadPadCustomFileAsync(int padIdx, const juce::File& file, std::function<void(bool)> onCompleteOnMessageThread, bool selectCustomBank = true)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) { if (onCompleteOnMessageThread) onCompleteOnMessageThread(false); return; }
        const double sr = atomicSampleRate.load(std::memory_order_acquire);
        const uint32_t gen = pads[static_cast<size_t>(padIdx)].loadGen.fetch_add(1, std::memory_order_acq_rel) + 1;
        auto guard = lifetime;
        juce::Thread::launch([this, guard, gen, padIdx, file, sr, selectCustomBank, onDone = std::move(onCompleteOnMessageThread)]() mutable {
            auto loaded = decodeFileOffThread(file, sr);
            juce::MessageManager::callAsync([this, guard, gen, padIdx, selectCustomBank, sample = std::move(loaded), finish = std::move(onDone)]() mutable {
                std::unique_lock<std::mutex> ul(guard->mtx);
                if (!guard->alive)
                    return;
                bool ok = false;
                if (pads[static_cast<size_t>(padIdx)].loadGen.load(std::memory_order_acquire) == gen
                    && sample && !sample->samples.empty())
                {
                    commitPadCustomSampleOnUiThread(padIdx, std::move(sample), selectCustomBank);
                    ok = true;
                }
                ul.unlock();
                if (finish) finish(ok);
            });
        });
    }

    // Single off-thread decode committed into both deck custom slot and a pad (avoids 2x CPU/RAM)
    void loadCustomAndPadAsync(int padIdx, const juce::File& file,
                               std::function<void(bool)> onCompleteOnMessageThread,
                               bool selectCustomBank = true)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) { if (onCompleteOnMessageThread) onCompleteOnMessageThread(false); return; }
        const double sr = atomicSampleRate.load(std::memory_order_acquire);
        const uint32_t deckGen = deckLoadGen.fetch_add(1, std::memory_order_acq_rel) + 1;
        const uint32_t padGen  = pads[static_cast<size_t>(padIdx)].loadGen.fetch_add(1, std::memory_order_acq_rel) + 1;
        auto guard = lifetime;
        juce::Thread::launch([this, guard, deckGen, padGen, padIdx, file, sr, selectCustomBank, onDone = std::move(onCompleteOnMessageThread)]() mutable {
            auto loaded = decodeFileOffThread(file, sr);
            juce::MessageManager::callAsync([this, guard, deckGen, padGen, padIdx, selectCustomBank, sample = std::move(loaded), finish = std::move(onDone)]() mutable {
                std::unique_lock<std::mutex> ul(guard->mtx);
                if (!guard->alive)
                    return;
                bool ok = false;
                if (sample && !sample->samples.empty())
                {
                    if (deckLoadGen.load(std::memory_order_acquire) == deckGen)
                    {
                        commitCustomSampleOnUiThread(sample);
                        ok = true;
                    }
                    if (pads[static_cast<size_t>(padIdx)].loadGen.load(std::memory_order_acquire) == padGen)
                    {
                        commitPadCustomSampleOnUiThread(padIdx, sample, selectCustomBank);
                        ok = true;
                    }
                }
                ul.unlock();
                if (finish) finish(ok);
            });
        });
    }

    bool loadPadCustomFile(int padIdx, const juce::File& file, bool selectCustomBank = true)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return false;
        const double sr = atomicSampleRate.load(std::memory_order_acquire);
        pads[static_cast<size_t>(padIdx)].loadGen.fetch_add(1, std::memory_order_acq_rel);
        auto decoded = decodeFileOffThread(file, sr);
        if (!decoded || decoded->samples.empty())
            return false;
        commitPadCustomSampleOnUiThread(padIdx, std::move(decoded), selectCustomBank);
        return true;
    }

    void clearPadCustomFile(int padIdx, int fallbackBank = 0)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return;
        auto& pad = pads[static_cast<size_t>(padIdx)];
        pad.loadGen.fetch_add(1, std::memory_order_acq_rel);
        pad.triggerReq.store(false, std::memory_order_release);
        pad.queuedTrigger.store(false, std::memory_order_release);
        stopPad(padIdx);
        {
            const juce::ScopedLock sl(sampleMetaLock);
            pad.hasCustom.store(false, std::memory_order_seq_cst);
            pad.customFilePath.clear();
            pad.customName.clear();
            for (int s = 0; s < PadSlot::NUM_PAD_CUSTOM_SLOTS; ++s)
            {
                pad.customPtrs[static_cast<size_t>(s)].store(nullptr, std::memory_order_seq_cst);
                if (pad.customSlots[static_cast<size_t>(s)])
                    retiredSamples.push_back({ padIdx, s, std::move(pad.customSlots[static_cast<size_t>(s)]) });
            }
            collectGarbageLocked();
        }
        pad.bankIdx.store(std::clamp(fallbackBank, 0, NUM_FACTORY_BANKS - 1), std::memory_order_release);
        if (selectedPad.load(std::memory_order_relaxed) == padIdx)
            syncPreviewFromPad(padIdx);
    }

    void triggerPad(int padIdx)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return;
        pads[static_cast<size_t>(padIdx)].muted.store(false, std::memory_order_release);
        pads[static_cast<size_t>(padIdx)].triggerReq.store(true, std::memory_order_release);
    }

    void stopPad(int padIdx)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return;
        auto& pad = pads[static_cast<size_t>(padIdx)];
        pad.queuedTrigger.store(false, std::memory_order_release);
        pad.stopReq.store(true, std::memory_order_release);
    }

    void stopAllPads()
    {
        for (int p = 0; p < NUM_PADS; ++p)
        {
            pads[static_cast<size_t>(p)].queuedTrigger.store(false, std::memory_order_release);
            pads[static_cast<size_t>(p)].stopReq.store(true, std::memory_order_release);
        }
    }

    // Audio thread (PANIC): immediately de-click & silence main voice + all 4 pads
    void stopAllAudioThread() noexcept
    {
        if (active)
        {
            declickTailL = std::clamp(lastRawL, -1.0f, 1.0f);
            declickTailR = std::clamp(lastRawR, -1.0f, 1.0f);
        }
        active = false;
        activeBuf = nullptr;
        activeBufR = nullptr;
        audioReadingSlot.store(-1, std::memory_order_seq_cst);
        manualTriggerReq.store(false, std::memory_order_release);
        mainPlayheadLocal = -1.0f;
        playheadNorm.store(-1.0f, std::memory_order_relaxed);
        for (auto& pad : pads)
        {
            if (pad.active)
            {
                pad.declickTailL = pad.lastRawL;
                pad.declickTailR = pad.lastRawR;
            }
            pad.active = false;
            pad.activeBuf = nullptr;
            pad.activeBufR = nullptr;
            pad.audioReadingSlot.store(-1, std::memory_order_seq_cst);
            pad.peakLocal = 0.0f;
            pad.playheadLocal = -1.0f;
            pad.triggerReq.store(false, std::memory_order_release);
            pad.stopReq.store(false, std::memory_order_release);
            pad.queuedTrigger.store(false, std::memory_order_release);
            pad.playing.store(false, std::memory_order_relaxed);
            pad.playheadNorm.store(-1.0f, std::memory_order_relaxed);
            pad.peakOut.store(0.0f, std::memory_order_relaxed);
        }
        audioActiveUi.store(false, std::memory_order_relaxed);
    }

    void togglePadPlay(int padIdx)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return;
        auto& pad = pads[static_cast<size_t>(padIdx)];
        pad.queuedTrigger.store(false, std::memory_order_release);
        if (pad.playing.load(std::memory_order_relaxed) && pad.loopEnabled.load(std::memory_order_relaxed))
            pad.stopReq.store(true, std::memory_order_release);
        else
            triggerPad(padIdx);
    }

    // DJ quantized pad launch/stop: queues onto next QNT boundary when transport is playing
    void queueOrTogglePad(int padIdx, bool transportPlaying, int qntMode)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return;
        if (transportPlaying && qntMode > 0)
            pads[static_cast<size_t>(padIdx)].queuedTrigger.store(true, std::memory_order_release);
        else
            togglePadPlay(padIdx);
    }

    // Audio thread: fire all QNT-queued pads on bar / 1/4 beat boundary
    void consumeQuantizedPads()
    {
        for (int p = 0; p < NUM_PADS; ++p)
        {
            auto& pad = pads[static_cast<size_t>(p)];
            if (pad.queuedTrigger.exchange(false, std::memory_order_acq_rel))
            {
                if (pad.active && pad.loopEnabled.load(std::memory_order_relaxed))
                {
                    pad.declickTailL = pad.lastRawL;
                    pad.declickTailR = pad.lastRawR;
                    pad.active = false;
                    pad.activeBuf = nullptr;
                    pad.activeBufR = nullptr;
                    pad.audioReadingSlot.store(-1, std::memory_order_seq_cst);
                    pad.playheadLocal = -1.0f;
                    pad.playing.store(false, std::memory_order_relaxed);
                    pad.playheadNorm.store(-1.0f, std::memory_order_relaxed);
                }
                else
                {
                    pad.muted.store(false, std::memory_order_release);
                    triggerPadAudio(pad);
                }
            }
        }
    }

    // 16-Step Pad Sequencer API (UI + Audio + XML)
    uint16_t getPadPattern(int padIdx) const noexcept
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return 0u;
        return pads[static_cast<size_t>(padIdx)].seqPattern.load(std::memory_order_relaxed);
    }

    void setPadPattern(int padIdx, uint16_t mask) noexcept
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return;
        pads[static_cast<size_t>(padIdx)].seqPattern.store(mask, std::memory_order_release);
    }

    bool getPadStep(int padIdx, int step) const noexcept
    {
        return ((getPadPattern(padIdx) >> (step & 15)) & 1u) != 0u;
    }

    void setPadStep(int padIdx, int step, bool on) noexcept
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return;
        const uint16_t bit = static_cast<uint16_t>(1u << (step & 15));
        auto& atom = pads[static_cast<size_t>(padIdx)].seqPattern;
        if (on) atom.fetch_or(bit, std::memory_order_acq_rel);
        else    atom.fetch_and(static_cast<uint16_t>(~bit), std::memory_order_acq_rel);
    }

    void togglePadStep(int padIdx, int step) noexcept
    {
        setPadStep(padIdx, step, !getPadStep(padIdx, step));
    }

    void clearPadPattern(int padIdx) noexcept
    {
        setPadPattern(padIdx, 0u);
    }

    void applyEuclideanToPad(int padIdx, int hits, int rot = 0) noexcept
    {
        const uint64_t m = Euclidean::generate(std::clamp(hits, 0, 16), 16, rot);
        setPadPattern(padIdx, static_cast<uint16_t>(m & 0xFFFFu));
    }

    // Audio thread: sample-accurate 16th-note trigger for the 4-pad sequencer + live GATE & STUT (runs even when AUTO is OFF!)
    void onPadSeqStep(int stepInBar, int64_t currentBar = 0, float gateAmt = 0.0f,
                      uint32_t* rngPtr = nullptr, bool autoChaosOn = false) noexcept
    {
        const int s = stepInBar & 15;
        lastStepIdx.store(s, std::memory_order_relaxed);

        // Keep Euclidean rhythmic gate alive for pads even when AUTO is OFF
        if (s == 0 && (currentBar % 4 == 0) && rngPtr != nullptr)
        {
            *rngPtr = nextRng(*rngPtr);
            const int hits = 5 + static_cast<int>((*rngPtr) % 9u);
            const int rot  = static_cast<int>(((*rngPtr) >> 8) % 16u);
            eucMask = Euclidean::generate(hits, 16, rot);
        }
        const bool gateOpen = (gateAmt < 0.05f) || (((eucMask >> s) & 1ULL) != 0);
        gateTarget = gateOpen ? 1.0f : (1.0f - gateAmt * 0.92f);
        lastGateOpen.store(gateOpen, std::memory_order_relaxed);

        // Momentary 1/16 STUT: when AUTO is OFF, trigger the selected pad; when AUTO is ON,
        // onStep() owns the deck stutter so holding STUT never double-triggers pad + deck.
        if (stutterHeld.load(std::memory_order_relaxed))
        {
            if (!autoChaosOn)
            {
                const int sel = std::clamp(selectedPad.load(std::memory_order_relaxed), 0, NUM_PADS - 1);
                triggerPadAudio(pads[static_cast<size_t>(sel)]);
            }
            return;
        }

        for (int p = 0; p < NUM_PADS; ++p)
        {
            auto& pad = pads[static_cast<size_t>(p)];
            if (pad.muted.load(std::memory_order_relaxed)) continue;
            const uint16_t pat = pad.seqPattern.load(std::memory_order_relaxed);
            if (((pat >> s) & 1u) != 0u)
                triggerPadAudio(pad);
        }
    }

    void togglePadMute(int padIdx)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return;
        auto& pad = pads[static_cast<size_t>(padIdx)];
        pad.muted.store(!pad.muted.load(std::memory_order_relaxed), std::memory_order_release);
    }

    void adjustPadGain(int padIdx, float delta)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return;
        auto& pad = pads[static_cast<size_t>(padIdx)];
        pad.gain.store(std::clamp(pad.gain.load(std::memory_order_relaxed) + delta, 0.0f, 1.20f),
                       std::memory_order_release);
    }

    void adjustPadPitch(int padIdx, float deltaSemis)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return;
        auto& pad = pads[static_cast<size_t>(padIdx)];
        pad.pitchSemis.store(std::clamp(std::round(pad.pitchSemis.load(std::memory_order_relaxed) + deltaSemis), -12.0f, 12.0f),
                             std::memory_order_release);
    }

    void togglePadLoop(int padIdx)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return;
        auto& pad = pads[static_cast<size_t>(padIdx)];
        const bool next = !pad.loopEnabled.load(std::memory_order_relaxed);
        pad.loopEnabled.store(next, std::memory_order_release);
        if (next && !pad.playing.load(std::memory_order_relaxed))
            triggerPad(padIdx);
    }

    void togglePadReverse(int padIdx)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return;
        auto& pad = pads[static_cast<size_t>(padIdx)];
        pad.reverse.store(!pad.reverse.load(std::memory_order_relaxed), std::memory_order_release);
    }

    void setPadBank(int padIdx, int bankIdx)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return;
        auto& pad = pads[static_cast<size_t>(padIdx)];
        pad.bankIdx.store(std::clamp(bankIdx, 0, CUSTOM_BANK_IDX), std::memory_order_release);
        if (selectedPad.load(std::memory_order_relaxed) == padIdx)
            syncPreviewFromPad(padIdx);
    }

    juce::String getPadDisplayName(int padIdx) const
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return {};
        const auto& pad = pads[static_cast<size_t>(padIdx)];
        const int b = pad.bankIdx.load(std::memory_order_relaxed);
        if (b == CUSTOM_BANK_IDX && pad.hasCustom.load(std::memory_order_acquire))
        {
            const juce::ScopedLock sl(sampleMetaLock);
            if (pad.customName.isNotEmpty())
                return pad.customName;
        }
        return bankName(b);
    }

    void syncPreviewFromPad(int padIdx)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return;
        const juce::ScopedLock sl(sampleMetaLock);
        const auto& pad = pads[static_cast<size_t>(padIdx)];
        const int b = pad.bankIdx.load(std::memory_order_relaxed);
        if (b == CUSTOM_BANK_IDX && pad.hasCustom.load(std::memory_order_acquire))
        {
            const auto& ptr = pad.customSlots[static_cast<size_t>(pad.customReadSlot.load(std::memory_order_acquire))];
            if (ptr) { updatePreviewFromBuffer(ptr->samples); return; }
        }
        const int fb = std::clamp(b, 0, NUM_FACTORY_BANKS - 1);
        updatePreviewFromBuffer(factoryBanks[static_cast<size_t>(fb)]);
    }

    bool isPadPlaying(int padIdx) const
    {
        return (padIdx >= 0 && padIdx < NUM_PADS)
            && pads[static_cast<size_t>(padIdx)].playing.load(std::memory_order_relaxed);
    }

    bool anyPadPlayingUi() const noexcept
    {
        for (const auto& pad : pads)
            if (pad.playing.load(std::memory_order_relaxed)
                || pad.triggerReq.load(std::memory_order_relaxed)
                || pad.queuedTrigger.load(std::memory_order_relaxed))
                return true;
        return false;
    }

    bool isPlayingUi() const noexcept
    {
        return audioActiveUi.load(std::memory_order_relaxed) || anyPadPlayingUi();
    }

    bool anyPadPlaying() const
    {
        for (const auto& pad : pads)
            if (pad.active || pad.playing.load(std::memory_order_relaxed)
                || pad.triggerReq.load(std::memory_order_relaxed)
                || pad.queuedTrigger.load(std::memory_order_relaxed)
                || std::abs(pad.declickTailL) > 1.0e-5f
                || std::abs(pad.declickTailR) > 1.0e-5f)
                return true;
        return false;
    }

    // UI-thread timer garbage collector: safely releases retired sample buffers only after
    // the audio thread is guaranteed not to reference them (zero delete on audio thread!).
    void collectGarbage()
    {
        const juce::ScopedLock sl(sampleMetaLock);
        collectGarbageLocked();
    }

private:
    void collectGarbageLocked()
    {
        if (retiredSamples.empty()) return;
        const int inUse = audioReadingSlot.load(std::memory_order_seq_cst);
        const int cur   = customReadSlot.load(std::memory_order_seq_cst);
        retiredSamples.erase(
            std::remove_if(retiredSamples.begin(), retiredSamples.end(),
                [this, inUse, cur](const RetiredEntry& e) {
                    if (e.padIdx < 0)
                        return e.slot != inUse && e.slot != cur;
                    const auto& pad = pads[static_cast<size_t>(e.padIdx)];
                    return e.slot != pad.audioReadingSlot.load(std::memory_order_seq_cst)
                        && e.slot != pad.customReadSlot.load(std::memory_order_seq_cst);
                }),
            retiredSamples.end());
    }
    static std::shared_ptr<SampleData> decodeFileOffThread(const juce::File& file, double targetSr)
    {
        juce::AudioFormatManager fm;
        fm.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader(fm.createReaderFor(file));
        if (!reader || reader->sampleRate < 8000.0 || reader->sampleRate > 384000.0
            || reader->lengthInSamples <= 0
            || reader->numChannels == 0 || reader->numChannels > 8)
            return nullptr;

        const int64_t maxSrcSamples = static_cast<int64_t>(reader->sampleRate * 8.0);
        const int srcLen = static_cast<int>(std::min<int64_t>(reader->lengthInSamples, maxSrcSamples));
        const int readCh = std::min<int>(2, static_cast<int>(reader->numChannels));
        juce::AudioBuffer<float> tmp(readCh, srcLen);
        tmp.clear();
        if (!reader->read(&tmp, 0, srcLen, 0, true, readCh >= 2))
            return nullptr;

        const double ratio = targetSr / reader->sampleRate;
        const int dstLen = std::max(64, std::min(static_cast<int>(targetSr * 8.0),
                                                 static_cast<int>(std::round(srcLen * ratio))));
        const bool isStereo = readCh >= 2;
        auto data = std::make_shared<SampleData>();
        data->name = file.getFileNameWithoutExtension().substring(0, 12).toUpperCase();
        data->filePath = file.getFullPathName();
        data->decodedSr = targetSr;
        data->samples.resize(static_cast<size_t>(dstLen));
        if (isStereo) data->samplesR.resize(static_cast<size_t>(dstLen));

        // Adaptive anti-aliased Blackman-windowed sinc resampler (12..64 taps/wing; direct sanitized copy when equal).
        const bool sameSr = std::abs(ratio - 1.0) < 1.0e-6;
        const double minRatio = std::min(1.0, ratio);
        const double cutoff = minRatio * 0.92;
        const int kHalfTaps = std::clamp(static_cast<int>(std::ceil(12.0 / std::max(0.05, minRatio))), 12, 64);
        const float* pL = tmp.getReadPointer(0);
        const float* pR = isStereo ? tmp.getReadPointer(1) : nullptr;

        auto sincSample = [&](const float* p, double srcIdx) -> float {
            if (srcIdx < 0.0 || srcIdx >= static_cast<double>(srcLen))
                return 0.0f;
            if (sameSr)
            {
                const int idx = static_cast<int>(std::round(srcIdx));
                if (idx < 0 || idx >= srcLen) return 0.0f;
                const float v = p[idx];
                return std::isfinite(v) ? v : 0.0f;
            }
            const int center = static_cast<int>(std::floor(srcIdx));
            double acc = 0.0, wSum = 0.0;
            for (int k = -kHalfTaps; k <= kHalfTaps; ++k)
            {
                const int idx = center + k;
                if (idx < 0 || idx >= srcLen) continue;
                const float raw = p[idx];
                const double sv = std::isfinite(raw) ? static_cast<double>(raw) : 0.0;
                const double dx = srcIdx - static_cast<double>(idx);
                const double u = (dx / static_cast<double>(kHalfTaps + 1));
                if (std::abs(u) >= 1.0) continue;
                const double win = 0.42 + 0.50 * std::cos(Dsp::PI * u) + 0.08 * std::cos(2.0 * Dsp::PI * u);
                const double x = Dsp::PI * cutoff * dx;
                const double s = (std::abs(x) < 1.0e-9) ? 1.0 : (std::sin(x) / x);
                const double w = s * win;
                acc += sv * w;
                wSum += w;
            }
            const float out = (wSum > 1.0e-9) ? static_cast<float>(acc / wSum) : 0.0f;
            return std::isfinite(out) ? out : 0.0f;
        };

        float peak = 0.0f;
        for (int i = 0; i < dstLen; ++i)
        {
            const double srcIdx = static_cast<double>(i) / ratio;
            const float sL = sincSample(pL, srcIdx);
            data->samples[static_cast<size_t>(i)] = sL;
            peak = std::max(peak, std::abs(sL));
            if (isStereo)
            {
                const float sR = sincSample(pR, srcIdx);
                data->samplesR[static_cast<size_t>(i)] = sR;
                peak = std::max(peak, std::abs(sR));
            }
        }
        if (peak > 1.0e-4f)
        {
            const float norm = 0.90f / peak;
            for (auto& s : data->samples) s *= norm;
            for (auto& s : data->samplesR) s *= norm;
        }
        return data;
    }

    void commitCustomSampleOnUiThread(std::shared_ptr<SampleData> data)
    {
        const juce::ScopedLock sl(sampleMetaLock);
        collectGarbageLocked();
        const int cur = customReadSlot.load(std::memory_order_seq_cst);
        const int inUse = audioReadingSlot.load(std::memory_order_seq_cst);
        int nextSlot = (cur + 1) % NUM_CUSTOM_SLOTS;
        if (nextSlot == inUse) nextSlot = (nextSlot + 1) % NUM_CUSTOM_SLOTS;

        customPtrs[static_cast<size_t>(nextSlot)].store(nullptr, std::memory_order_seq_cst);
        if (customSlots[static_cast<size_t>(nextSlot)])
            retiredSamples.push_back({ -1, nextSlot, std::move(customSlots[static_cast<size_t>(nextSlot)]) });

        customFilePath = data ? data->filePath : juce::String{};
        const SampleData* rawPtr = data.get();
        customSlots[static_cast<size_t>(nextSlot)] = std::move(data);
        customPtrs[static_cast<size_t>(nextSlot)].store(rawPtr, std::memory_order_seq_cst);
        customReadSlot.store(nextSlot, std::memory_order_seq_cst);
        hasCustom.store(rawPtr != nullptr, std::memory_order_seq_cst);
        if (rawPtr) updatePreviewFromBuffer(rawPtr->samples);
    }

    void commitPadCustomSampleOnUiThread(int padIdx, std::shared_ptr<SampleData> data, bool selectCustomBank = true)
    {
        const juce::ScopedLock sl(sampleMetaLock);
        collectGarbageLocked();
        auto& pad = pads[static_cast<size_t>(padIdx)];
        const int cur = pad.customReadSlot.load(std::memory_order_seq_cst);
        const int inUse = pad.audioReadingSlot.load(std::memory_order_seq_cst);
        int nextSlot = (cur + 1) % PadSlot::NUM_PAD_CUSTOM_SLOTS;
        if (nextSlot == inUse) nextSlot = (nextSlot + 1) % PadSlot::NUM_PAD_CUSTOM_SLOTS;

        pad.customPtrs[static_cast<size_t>(nextSlot)].store(nullptr, std::memory_order_seq_cst);
        if (pad.customSlots[static_cast<size_t>(nextSlot)])
            retiredSamples.push_back({ padIdx, nextSlot, std::move(pad.customSlots[static_cast<size_t>(nextSlot)]) });

        pad.customFilePath = data ? data->filePath : juce::String{};
        pad.customName     = data ? data->name     : juce::String{};
        const SampleData* rawPtr = data.get();
        pad.customSlots[static_cast<size_t>(nextSlot)] = std::move(data);
        pad.customPtrs[static_cast<size_t>(nextSlot)].store(rawPtr, std::memory_order_seq_cst);
        pad.customReadSlot.store(nextSlot, std::memory_order_seq_cst);
        pad.hasCustom.store(rawPtr != nullptr, std::memory_order_seq_cst);
        if (selectCustomBank)
            pad.bankIdx.store(CUSTOM_BANK_IDX, std::memory_order_release);
        if (rawPtr && selectedPad.load(std::memory_order_relaxed) == padIdx
            && pad.bankIdx.load(std::memory_order_relaxed) == CUSTOM_BANK_IDX)
            updatePreviewFromBuffer(rawPtr->samples);
    }

public:

    bool hasCustomSample() const { return hasCustom.load(std::memory_order_acquire); }
    bool busFxHasTail() const noexcept
    {
        return std::abs(busFxL.dcOut)      > 5.0e-5f || std::abs(busFxR.dcOut)      > 5.0e-5f
            || std::abs(busFxL.bpBp)       > 5.0e-5f || std::abs(busFxR.bpBp)       > 5.0e-5f
            || std::abs(busFxL.bpLp)       > 5.0e-5f || std::abs(busFxR.bpLp)       > 5.0e-5f
            || std::abs(busFxL.hp2State)   > 5.0e-5f || std::abs(busFxR.hp2State)   > 5.0e-5f
            || std::abs(busFxL.outLpState) > 5.0e-5f || std::abs(busFxR.outLpState) > 5.0e-5f
            || std::abs(busFxL.srHold)     > 5.0e-5f || std::abs(busFxR.srHold)     > 5.0e-5f;
    }

    bool isPlaying() const
    {
        return active || anyPadPlaying() || busFxHasTail()
            || std::abs(declickTailL) > 1.0e-5f || std::abs(declickTailR) > 1.0e-5f;
    }

    // Audio thread: decay idle pad peak meters cleanly when deck bypasses per-sample render
    void decayIdleMeters(int numSamples) noexcept
    {
        const float factor = (numSamples > 0) ? std::pow(padPeakDecay, static_cast<float>(numSamples)) : 1.0f;
        for (auto& pad : pads)
        {
            if (pad.peakLocal > 1.0e-5f)
            {
                pad.peakLocal *= factor;
                if (pad.peakLocal <= 1.0e-5f) pad.peakLocal = 0.0f;
                pad.peakOut.store(pad.peakLocal, std::memory_order_relaxed);
            }
            if (!pad.active && pad.playheadLocal >= 0.0f)
            {
                pad.playheadLocal = -1.0f;
                pad.playheadNorm.store(-1.0f, std::memory_order_relaxed);
            }
        }
        if (!active && mainPlayheadLocal >= 0.0f)
        {
            mainPlayheadLocal = -1.0f;
            playheadNorm.store(-1.0f, std::memory_order_relaxed);
        }
        audioActiveUi.store(isPlaying(), std::memory_order_relaxed);
    }

    // Audio thread: snapshot per-block pad/deck atomics once before inner sample loop
    void beginAudioBlock() noexcept
    {
        blkMainLoopMode   = loopMode.load(std::memory_order_relaxed);
        blkMainSliceStart = static_cast<double>(sliceStartNorm.load(std::memory_order_relaxed));
        for (auto& pad : pads)
        {
            pad.blkSliceStart = std::clamp(pad.sliceStart.load(std::memory_order_relaxed), 0.0f, 0.94f);
            pad.blkSliceEnd   = std::clamp(pad.sliceEnd.load(std::memory_order_relaxed), 0.05f, 1.0f);
            pad.blkLoop       = pad.loopEnabled.load(std::memory_order_relaxed);
            pad.blkMuted      = pad.muted.load(std::memory_order_relaxed);
            pad.blkGain       = pad.gain.load(std::memory_order_relaxed);
            const float pSemis = pad.pitchSemis.load(std::memory_order_relaxed);
            if (std::abs(pSemis - pad.cachedPitchSemis) > 1.0e-4f)
            {
                pad.cachedPitchSemis = pSemis;
                pad.cachedPlayRate   = std::pow(2.0, static_cast<double>(pSemis) / 12.0);
            }
            const float pPan = std::clamp(pad.pan.load(std::memory_order_relaxed), 0.0f, 1.0f);
            if (std::abs(pPan - pad.cachedPan) > 1.0e-5f)
            {
                pad.cachedPan  = pPan;
                pad.cachedPanL = fastSin((1.0f - pPan) * Dsp::HALF_PI_F);
                pad.cachedPanR = fastSin(pPan * Dsp::HALF_PI_F);
            }
        }
        inAudioBlock = true;
    }

    // Audio thread: publish UI playhead / meter / active atomics once per block
    void endAudioBlock() noexcept
    {
        inAudioBlock = false;
        playheadNorm.store(mainPlayheadLocal, std::memory_order_relaxed);
        for (auto& pad : pads)
        {
            pad.playheadNorm.store(pad.playheadLocal, std::memory_order_relaxed);
            pad.peakOut.store(pad.peakLocal, std::memory_order_relaxed);
        }
        audioActiveUi.store(isPlaying(), std::memory_order_relaxed);
    }

    static const char* loopModeName(int m)
    {
        static const char* kNames[5] = { "LOOP", "LOOP 1/4", "LOOP 1/2", "LOOP 1B", "LOOP 2B" };
        return kNames[std::clamp(m, 0, 4)];
    }

    // DJ Vibe controls (RT-safe atomics)
    std::atomic<int>   loopMode       { 0 };     // 0=OFF, 1=1/4 (4 steps), 2=1/2 (8 steps), 3=1B (16 steps), 4=2B (32 steps)
    std::atomic<bool>  userReverse    { false }; // 1-click reverse
    std::atomic<bool>  stutterHeld    { false }; // momentary 1/16 beat-repeat roll
    std::atomic<float> sliceStartNorm { 0.0f };  // 0..1 click-to-slice start point

    // UI thread: request an immediate manual one-shot audition trigger
    void requestManualTrigger() { manualTriggerReq.store(true, std::memory_order_release); }

    // UI thread: click-to-slice on waveform (sets start offset & fires immediately)
    void triggerFromSlice(float norm01)
    {
        sliceStartNorm.store(std::clamp(norm01, 0.0f, 0.95f), std::memory_order_relaxed);
        manualTriggerReq.store(true, std::memory_order_release);
    }

    // Audio thread: consume manual trigger request + 4-pad trigger/stop requests
    void consumeManualTrigger(int bankIdx)
    {
        if (manualTriggerReq.exchange(false, std::memory_order_acq_rel))
            triggerSlice(bankIdx, 1.0, userReverse.load(std::memory_order_relaxed), 0.5f,
                         static_cast<double>(sliceStartNorm.load(std::memory_order_relaxed)));

        for (int p = 0; p < NUM_PADS; ++p)
        {
            auto& pad = pads[static_cast<size_t>(p)];
            const bool wantTrig = pad.triggerReq.exchange(false, std::memory_order_acq_rel);
            const bool wantStop = pad.stopReq.exchange(false, std::memory_order_acq_rel);
            if (wantStop)
            {
                if (pad.active)
                {
                    pad.declickTailL = pad.lastRawL;
                    pad.declickTailR = pad.lastRawR;
                }
                pad.active = false;
                pad.activeBuf = nullptr;
                pad.activeBufR = nullptr;
                pad.audioReadingSlot.store(-1, std::memory_order_seq_cst);
                pad.queuedTrigger.store(false, std::memory_order_release);
                pad.playheadLocal = -1.0f;
                pad.playing.store(false, std::memory_order_relaxed);
                pad.playheadNorm.store(-1.0f, std::memory_order_relaxed);
            }
            else if (wantTrig)
            {
                triggerPadAudio(pad);
            }
        }
    }

    // Called from audio thread on each 16th-note step boundary
    void onStep(int stepInBar,
                int64_t currentBar,
                bool inFill,
                int bankIdx,
                float density,
                float gateAmt,
                float pitchChaos,
                uint32_t& rng,
                bool& triggerDubThrowOut)
    {
        triggerDubThrowOut = false;

        // Regenerate Euclidean auto-gate mask every 4 bars
        if (stepInBar == 0 && (currentBar % 4 == 0))
        {
            rng = nextRng(rng);
            const int hits = 5 + static_cast<int>(rng % 9u); // 5..13 hits in 16 steps
            const int rot  = static_cast<int>((rng >> 8) % 16u);
            eucMask = Euclidean::generate(hits, 16, rot);
        }

        // Euclidean rhythmic gate target (when gateAmt > 0.05)
        const bool gateOpen = (gateAmt < 0.05f) || (((eucMask >> (stepInBar & 15)) & 1ULL) != 0);
        gateTarget = gateOpen ? 1.0f : (1.0f - gateAmt * 0.92f);
        lastGateOpen.store(gateOpen, std::memory_order_relaxed);
        lastStepIdx.store(stepInBar & 15, std::memory_order_relaxed);

        // Bar-aware trigger probability (#13)
        const int barIn4  = static_cast<int>(currentBar >= 0 ? (currentBar % 4)  : 0);
        const int barIn16 = static_cast<int>(currentBar >= 0 ? (currentBar % 16) : 0);
        float prob = density * 0.22f;
        if (barIn4 == 3)  prob *= 1.65f; // turnaround boost
        if (barIn16 >= 14) prob *= 1.50f;
        if ((stepInBar & 3) == 2) prob *= 1.35f; // favor offbeats

        // Momentary 1/16 STUT (Beat-Repeat Roll): locks onto current slice every 16th step!
        const bool stut = stutterHeld.load(std::memory_order_relaxed);
        const bool uRev = userReverse.load(std::memory_order_relaxed);
        const double sliceOff = static_cast<double>(sliceStartNorm.load(std::memory_order_relaxed));
        if (stut)
        {
            triggerSlice(bankIdx, 1.0, uRev, 0.5f, sliceOff);
            return;
        }

        // Beat-Synced Auto-Loop Mode (1/4 = 4 steps, 1/2 = 8 steps, 1B = 16 steps, 2B = 32 steps)
        const int lMode = std::clamp(loopMode.load(std::memory_order_relaxed), 0, 4);
        if (lMode > 0)
        {
            static constexpr int kLoopSteps[5] = { 0, 4, 8, 16, 32 };
            const int period = kLoopSteps[lMode];
            const int64_t totalStep = std::max<int64_t>(0, currentBar) * 16 + (stepInBar & 15);
            if ((totalStep % period) == 0)
                triggerSlice(bankIdx, 1.0, uRev, 0.5f, sliceOff);
            return;
        }

        // FILL stutter mode (#16): ratchet rising-pitch slice every 16th
        if (inFill)
        {
            triggerSlice(bankIdx, 1.0 + static_cast<double>(stepInBar & 7) * 0.08, uRev, 0.5f, sliceOff);
            if (stepInBar == 12) triggerDubThrowOut = true;
            return;
        }

        rng = nextRng(rng);
        const float r = static_cast<float>(rng & 0xFFFFu) / 65535.0f;
        if (r < std::min(0.85f, prob))
        {
            // Pitch & reverse randomization (#17)
            static constexpr double kSemis[6] = { 0.0, 0.0, -12.0, 7.0, 12.0, -5.0 };
            rng = nextRng(rng);
            const double semis = (pitchChaos > 0.05f) ? kSemis[rng % 6u] * static_cast<double>(pitchChaos) : 0.0;
            const double rate = std::pow(2.0, semis / 12.0);
            rng = nextRng(rng);
            const bool rev = uRev || ((pitchChaos > 0.25f) && ((rng % 100u) < 20u));
            rng = nextRng(rng);
            const float pan = 0.15f + (static_cast<float>(rng & 0xFFu) / 255.0f) * 0.70f;

            // Occasional Dub-Throw on bar turnaround (#18)
            if (barIn4 == 3 && (stepInBar == 8 || stepInBar == 12))
                triggerDubThrowOut = true;

            triggerSlice(bankIdx, rate, rev, pan, sliceOff);
        }
    }

    // Audio thread: render one stereo sample (pre-ducking; caller passes kick duck gain + live deck pitch + clean full-range bypass)
    void process(float& outL, float& outR, float grit, float vol, float kickDuckGain,
                 float deckPitchNorm = 0.35f, bool autoChaosOn = false, bool cleanBypass = false)
    {
        outL = outR = 0.0f;
        // When AUTO is OFF, the PTCH knob acts as real-time deck pitch transpose (0.35 default = 0 st)
        const float clampedDeckPitch = std::clamp(deckPitchNorm, 0.0f, 1.0f);
        if (autoChaosOn != cachedDeckAutoOn || std::abs(clampedDeckPitch - cachedDeckPitchNorm) > 1.0e-5f)
        {
            cachedDeckAutoOn = autoChaosOn;
            cachedDeckPitchNorm = clampedDeckPitch;
            cachedDeckPitchMul = autoChaosOn
                ? 1.0
                : std::pow(2.0, static_cast<double>(clampedDeckPitch - 0.35f) * 18.0 / 12.0);
        }
        const double deckPitchMul = cachedDeckPitchMul;

        float mainL = 0.0f, mainR = 0.0f;
        bool mainOn = false;
        const int mainLoopMode = inAudioBlock ? blkMainLoopMode : loopMode.load(std::memory_order_relaxed);
        const double mainSliceStartNorm = inAudioBlock ? blkMainSliceStart : static_cast<double>(sliceStartNorm.load(std::memory_order_relaxed));
        if (active && activeBuf != nullptr && !activeBuf->empty())
        {
            const int len = static_cast<int>(activeBuf->size());
            const double sStart = mainSliceStartNorm * static_cast<double>(len - 1);
            const double maxMainPos = static_cast<double>(len - 1);
            const bool mainOutLow  = reversePlay ? (playPos < 0.0) : (playPos < sStart && mainLoopMode > 0) || (playPos < 0.0);
            const bool mainOutHigh = (playPos >= static_cast<double>(len));
            if (mainOutLow || mainOutHigh)
            {
                if (mainLoopMode > 0)
                {
                    const double span = std::max(1.0, maxMainPos - sStart);
                    if (reversePlay)
                    {
                        if (playPos >= static_cast<double>(len))
                            playPos = maxMainPos;
                        else
                            playPos = std::clamp(maxMainPos - std::fmod(std::max(0.0, -playPos), span), sStart, maxMainPos);
                    }
                    else
                    {
                        if (playPos < sStart)
                            playPos = sStart;
                        else
                            playPos = std::clamp(sStart + std::fmod(std::max(0.0, playPos - static_cast<double>(len)), span), sStart, maxMainPos);
                    }
                    declickTailL = lastRawL;
                    declickTailR = lastRawR;
                    mainAttackEnv = 0.0f;
                }
                else
                {
                    active = false;
                    activeBuf = nullptr;
                    activeBufR = nullptr;
                    audioReadingSlot.store(-1, std::memory_order_seq_cst);
                    mainPlayheadLocal = -1.0f;
                    if (!inAudioBlock) playheadNorm.store(-1.0f, std::memory_order_relaxed);
                }
            }
            if (active)
            {
                const double srComp = activeBufSr / sampleRate;
                const double effMainRate = playRate * deckPitchMul * srComp;
                const auto* bufR = (activeBufR && activeBufR->size() == activeBuf->size()) ? activeBufR : nullptr;
                float sL = 0.0f, sR = 0.0f;
                readBandlimitedStereo(*activeBuf, bufR, playPos, effMainRate, sL, sR);
                if (mainAttackEnv < 1.0f)
                {
                    mainAttackEnv = std::min(1.0f, mainAttackEnv + attackInc);
                    sL *= mainAttackEnv;
                    sR *= mainAttackEnv;
                }
                if (mainLoopMode == 0)
                {
                    const double distToEnd = reversePlay ? playPos : (maxMainPos - playPos);
                    const double span = std::max(1.0, maxMainPos - sStart);
                    const double fadeLen = std::min(std::max(16.0, endFadeSamples * effMainRate), 0.25 * span);
                    if (distToEnd < fadeLen && fadeLen > 1.0)
                    {
                        const double t = std::clamp(distToEnd / fadeLen, 0.0, 1.0);
                        const float fg = static_cast<float>(0.5 - 0.5 * std::cos(Dsp::PI * t));
                        sL *= fg; sR *= fg;
                    }
                }
                playPos += reversePlay ? -effMainRate : effMainRate;
                mainPlayheadLocal = std::clamp(static_cast<float>(playPos) / static_cast<float>(len), 0.0f, 1.0f);
                if (!inAudioBlock) playheadNorm.store(mainPlayheadLocal, std::memory_order_relaxed);
                // Equal-power pan applied per-voice BEFORE summing (positive fastSin, zero flutter)
                mainL = sL * cachedMainPanL;
                mainR = sR * cachedMainPanR;
                mainOn = true;
            }
        }
        else
        {
            mainPlayheadLocal = -1.0f;
            if (!inAudioBlock) playheadNorm.store(-1.0f, std::memory_order_relaxed);
        }
        if (std::abs(declickTailL) > 1.0e-5f || std::abs(declickTailR) > 1.0e-5f)
        {
            mainL += declickTailL;
            mainR += declickTailR;
            declickTailL *= declickCoeff;
            declickTailR *= declickCoeff;
            mainOn = true;
        }
        else { declickTailL = declickTailR = 0.0f; }
        lastRawL = mainL;
        lastRawR = mainR;

        // Polyphonic 4-Pad Mini-Sampler voices: true stereo equal-power pan BEFORE summing (zero pan flutter!)
        float padSumL = 0.0f, padSumR = 0.0f;
        bool anyPadOn = false;
        for (int p = 0; p < NUM_PADS; ++p)
        {
            auto& pad = pads[static_cast<size_t>(p)];
            float psL = 0.0f, psR = 0.0f;
            if (pad.active && pad.activeBuf != nullptr && !pad.activeBuf->empty())
            {
                const int len = static_cast<int>(pad.activeBuf->size());
                const double sStartF = static_cast<double>(inAudioBlock ? pad.blkSliceStart : std::clamp(pad.sliceStart.load(std::memory_order_relaxed), 0.0f, 0.94f));
                const double sEndF   = std::max(sStartF + 0.02, static_cast<double>(inAudioBlock ? pad.blkSliceEnd : std::clamp(pad.sliceEnd.load(std::memory_order_relaxed), 0.05f, 1.0f)));
                const bool padLoop   = inAudioBlock ? pad.blkLoop : pad.loopEnabled.load(std::memory_order_relaxed);
                const double minPos  = sStartF * static_cast<double>(len - 1);
                const double maxPos  = sEndF   * static_cast<double>(len - 1);
                const double padSpan = std::max(1.0, maxPos - minPos);
                if (pad.playPos < minPos || pad.playPos > maxPos)
                {
                    if (padLoop)
                    {
                        if (pad.revPlay)
                        {
                            if (pad.playPos > maxPos)
                                pad.playPos = maxPos;
                            else
                                pad.playPos = std::clamp(maxPos - std::fmod(std::max(0.0, minPos - pad.playPos), padSpan), minPos, maxPos);
                        }
                        else
                        {
                            if (pad.playPos < minPos)
                                pad.playPos = minPos;
                            else
                                pad.playPos = std::clamp(minPos + std::fmod(std::max(0.0, pad.playPos - maxPos), padSpan), minPos, maxPos);
                        }
                        pad.declickTailL = pad.lastRawL;
                        pad.declickTailR = pad.lastRawR;
                        pad.attackEnv = 0.0f;
                        pad.decayEnv  = 1.0f;
                    }
                    else
                    {
                        pad.active = false;
                        pad.activeBuf = nullptr;
                        pad.activeBufR = nullptr;
                        pad.audioReadingSlot.store(-1, std::memory_order_seq_cst);
                        pad.playheadLocal = -1.0f;
                        pad.playing.store(false, std::memory_order_relaxed);
                        if (!inAudioBlock) pad.playheadNorm.store(-1.0f, std::memory_order_relaxed);
                    }
                }
                if (pad.active)
                {
                    if (!inAudioBlock)
                    {
                        const float pSemis = pad.pitchSemis.load(std::memory_order_relaxed);
                        if (std::abs(pSemis - pad.cachedPitchSemis) > 1.0e-4f)
                        {
                            pad.cachedPitchSemis = pSemis;
                            pad.cachedPlayRate   = std::pow(2.0, static_cast<double>(pSemis) / 12.0);
                        }
                        const float pPan = std::clamp(pad.pan.load(std::memory_order_relaxed), 0.0f, 1.0f);
                        if (std::abs(pPan - pad.cachedPan) > 1.0e-5f)
                        {
                            pad.cachedPan  = pPan;
                            pad.cachedPanL = fastSin((1.0f - pPan) * Dsp::HALF_PI_F);
                            pad.cachedPanR = fastSin(pPan * Dsp::HALF_PI_F);
                        }
                    }
                    const double effRate = pad.cachedPlayRate * deckPitchMul * (pad.activeBufSr / sampleRate);
                    const auto* padBufR = (pad.activeBufR && pad.activeBufR->size() == pad.activeBuf->size()) ? pad.activeBufR : nullptr;
                    readBandlimitedStereo(*pad.activeBuf, padBufR, pad.playPos, effRate, psL, psR);
                    if (pad.attackEnv < 1.0f)
                    {
                        pad.attackEnv = std::min(1.0f, pad.attackEnv + pad.padAttackInc);
                        psL *= pad.attackEnv;
                        psR *= pad.attackEnv;
                    }
                    if (pad.padDecayCoef < 0.999999f)
                    {
                        psL *= pad.decayEnv;
                        psR *= pad.decayEnv;
                        pad.decayEnv *= pad.padDecayCoef;
                        if (pad.decayEnv < 1.0e-4f && !padLoop)
                        {
                            pad.active = false;
                            pad.activeBuf = nullptr;
                            pad.activeBufR = nullptr;
                            pad.audioReadingSlot.store(-1, std::memory_order_seq_cst);
                            pad.playheadLocal = -1.0f;
                            pad.playing.store(false, std::memory_order_relaxed);
                            if (!inAudioBlock) pad.playheadNorm.store(-1.0f, std::memory_order_relaxed);
                        }
                    }
                    if (!padLoop)
                    {
                        const double distToEnd = pad.revPlay ? (pad.playPos - minPos) : (maxPos - pad.playPos);
                        const double fadeLen = std::min(std::max(16.0, endFadeSamples * effRate), 0.25 * padSpan);
                        if (distToEnd < fadeLen && fadeLen > 1.0)
                        {
                            const double t = std::clamp(distToEnd / fadeLen, 0.0, 1.0);
                            const float fg = static_cast<float>(0.5 - 0.5 * std::cos(Dsp::PI * t));
                            psL *= fg; psR *= fg;
                        }
                    }
                    pad.playPos += pad.revPlay ? -effRate : effRate;
                    pad.playheadLocal = std::clamp(static_cast<float>(pad.playPos) / static_cast<float>(len), 0.0f, 1.0f);
                    if (!inAudioBlock) pad.playheadNorm.store(pad.playheadLocal, std::memory_order_relaxed);
                    const bool isMuted = inAudioBlock ? pad.blkMuted : pad.muted.load(std::memory_order_relaxed);
                    const float muteTarget = isMuted ? 0.0f : 1.0f;
                    pad.muteEnv = (muteTarget > pad.muteEnv)
                                      ? std::min(muteTarget, pad.muteEnv + cleanRampStep)
                                      : std::max(muteTarget, pad.muteEnv - cleanRampStep);
                    const float g = (inAudioBlock ? pad.blkGain : pad.gain.load(std::memory_order_relaxed)) * pad.muteEnv;
                    psL *= g * pad.cachedPanL;
                    psR *= g * pad.cachedPanR;
                    anyPadOn = true;
                }
            }
            if (std::abs(pad.declickTailL) > 1.0e-5f || std::abs(pad.declickTailR) > 1.0e-5f)
            {
                psL += pad.declickTailL;
                psR += pad.declickTailR;
                pad.declickTailL *= declickCoeff;
                pad.declickTailR *= declickCoeff;
                anyPadOn = true;
            }
            else { pad.declickTailL = pad.declickTailR = 0.0f; }
            pad.lastRawL = psL;
            pad.lastRawR = psR;
            const float aPs = std::max(std::abs(psL), std::abs(psR));
            pad.peakLocal = (aPs > pad.peakLocal) ? aPs : (pad.peakLocal * padPeakDecay);
            if (!inAudioBlock) pad.peakOut.store(pad.peakLocal, std::memory_order_relaxed);
            padSumL += psL;
            padSumR += psR;
        }

        if (!mainOn && !anyPadOn && !busFxHasTail())
        {
            smClean = cleanBypass ? 1.0f : 0.0f;
            if (!inAudioBlock) audioActiveUi.store(false, std::memory_order_relaxed);
            return;
        }
        if (!inAudioBlock) audioActiveUi.store(true, std::memory_order_relaxed);

        // C1-continuous polyphony soft-clip (zero step discontinuity; replaces old |x|>0.75 jump!)
        if (anyPadOn)
        {
            padSumL = fastTanh(padSumL * 0.85f) / 0.85f;
            padSumR = fastTanh(padSumR * 0.85f) / 0.85f;
        }
        float sL = mainL + padSumL;
        float sR = mainR + padSumR;
        if (!std::isfinite(sL)) sL = 0.0f;
        if (!std::isfinite(sR)) sR = 0.0f;

        // Memoized megaphone SVF & S950 SR-step coefficients when grit changes
        const float clampedGrit = std::clamp(grit, 0.0f, 1.0f);
        if (std::abs(clampedGrit - cachedGrit) > 1.0e-7f)
        {
            cachedGrit = clampedGrit;
            cachedSrStep = std::min(1.0f, std::pow(0.12f, clampedGrit) * gritRateRatio);
            const float bpFreq = 1600.0f + clampedGrit * 1400.0f;
            cachedBpG    = std::min(0.85f, 2.0f * std::sin(Dsp::PI_F * bpFreq / static_cast<float>(sampleRate)));
            cachedBpDamp = 0.45f - clampedGrit * 0.18f;
        }

        // 1. Continuous fractional Akai S950 Sample-Rate Reducer (shared clock for stereo phase coherence)
        srPhase += cachedSrStep;
        if (srPhase >= 1.0f)
        {
            srPhase -= std::floor(srPhase);
            busFxL.srHold = sL;
            busFxR.srHold = sR;
        }

        const float gritMix = grit * 0.65f;
        const float drv = 1.0f + grit * 4.5f;
        const float drvComp = 1.0f / (1.0f + grit * 0.55f);

        const float cleanTarget = cleanBypass ? 1.0f : 0.0f;
        smClean = (cleanTarget > smClean) ? std::min(cleanTarget, smClean + cleanRampStep)
                                          : std::max(cleanTarget, smClean - cleanRampStep);

        auto processBusChan = [&](float s, BusFxCh& fx) -> float {
            const float dryIn = s;
            s = s * (1.0f - gritMix) + fx.srHold * gritMix;

            // 2. Mid-Range Auto-Carver: 12 dB/oct (2x 1-pole) HPF @ 400 Hz
            fx.hp1State = hpAlpha * (fx.hp1State + s - fx.hp1Prev); fx.hp1Prev = s;
            fx.hp2State = hpAlpha * (fx.hp2State + fx.hp1State - fx.hp2Prev); fx.hp2Prev = fx.hp1State;
            const float mid = fx.hp2State;

            // 3. Resonant Megaphone / Radio Bandpass (~1.6..3.0 kHz)
            const float hp = mid - fx.bpLp - cachedBpDamp * fx.bpBp;
            fx.bpBp += cachedBpG * hp;
            fx.bpLp += cachedBpG * fx.bpBp;
            s = mid * (1.0f - grit * 0.55f) + fx.bpBp * (0.45f + grit * 0.65f);

            // 4. Console overdrive with 1st-order ADAA + 13.5 kHz LP
            s = fastTanhAdaa(static_cast<double>(s) * static_cast<double>(drv), fx.adaaU1, fx.adaaF1) * drvComp;
            fx.outLpState += outLpAlpha * (s - fx.outLpState);
            s = fx.outLpState;

            // Clean / Full-Range bypass crossfade (5 ms click-free; keeps 20 Hz DC blocker active)
            s = s + smClean * (dryIn - s);

            fx.dcOut = (s - fx.dcPrev) + dcAlpha * fx.dcOut;
            fx.dcPrev = s;
            return fx.dcOut;
        };

        sL = processBusChan(sL, busFxL);
        sR = processBusChan(sR, busFxR);

        // 5. Euclidean gate + reverse Kick ducking (depth controlled by SC_SAMPLER_DEPTH, 1.0 = no duck)
        gateEnv += gateAlpha * (gateTarget - gateEnv);
        const float duck = std::clamp(kickDuckGain, 0.0f, 1.0f);
        const float busGain = gateEnv * duck * vol * 0.72f;
        outL = sL * busGain;
        outR = sR * busGain;
    }

    // UI thread getters for the magenta Chaos CRT display
    float getPreviewSample(int i) const
    {
        return previewWave[static_cast<size_t>(std::clamp(i, 0, PREVIEW_POINTS - 1))].load(std::memory_order_relaxed);
    }
    float getPlayheadNorm() const { return playheadNorm.load(std::memory_order_relaxed); }
    bool  isGateOpen() const      { return lastGateOpen.load(std::memory_order_relaxed); }
    int   getLastStep() const     { return lastStepIdx.load(std::memory_order_relaxed); }

    void syncPreviewBank(int bankIdx)
    {
        const juce::ScopedLock sl(sampleMetaLock);
        if (bankIdx == CUSTOM_BANK_IDX && hasCustom.load(std::memory_order_acquire))
        {
            const auto& ptr = customSlots[static_cast<size_t>(customReadSlot.load(std::memory_order_acquire))];
            if (ptr) updatePreviewFromBuffer(ptr->samples);
        }
        else
        {
            const int b = std::clamp(bankIdx, 0, NUM_FACTORY_BANKS - 1);
            updatePreviewFromBuffer(factoryBanks[static_cast<size_t>(b)]);
        }
    }

private:
    // Shared-kernel stereo Blackman-sinc resampler using angle-addition trig recurrence:
    // computes 4 trig evaluations total per stereo sample (vs ~198 libm sin/cos calls), >20x faster
    // and bit-accurate to <1e-13 relative to direct sin/cos evaluation.
    static void readBandlimitedStereo(const std::vector<float>& bufL, const std::vector<float>* bufR,
                                      double pos, double effRate, float& outL, float& outR) noexcept
    {
        if (effRate <= 1.02)
        {
            outL = readHermiteSample(bufL, pos);
            outR = bufR ? readHermiteSample(*bufR, pos) : outL;
            return;
        }
        const int len = static_cast<int>(bufL.size());
        const int center = static_cast<int>(std::floor(pos));
        const int kHalf = std::clamp(static_cast<int>(std::ceil(effRate * 3.0)), 6, 16);
        const int kStart = std::max(-kHalf, -center);
        const int kEnd   = std::min(kHalf, len - 1 - center);
        if (kStart > kEnd)
        {
            outL = readHermiteSample(bufL, pos);
            outR = bufR ? readHermiteSample(*bufR, pos) : outL;
            return;
        }
        const double cutoff  = 0.88 / effRate;
        const double invHalf = 1.0 / static_cast<double>(kHalf + 1);
        const double dx0     = pos - static_cast<double>(center + kStart);
        const double a0      = Dsp::PI * dx0 * invHalf;
        const double dA      = -Dsp::PI * invHalf;
        const double b0      = Dsp::PI * cutoff * dx0;
        const double dB      = -Dsp::PI * cutoff;

        double cosA = std::cos(a0), sinA = std::sin(a0);
        const double cosDA = std::cos(dA), sinDA = std::sin(dA);
        double cosB = std::cos(b0), sinB = std::sin(b0);
        const double cosDB = std::cos(dB), sinDB = std::sin(dB);

        double accL = 0.0, accR = 0.0, wSum = 0.0;
        double dx = dx0;
        for (int k = kStart; k <= kEnd; ++k)
        {
            const double u = dx * invHalf;
            if (std::abs(u) < 1.0)
            {
                const double cos2A = 2.0 * cosA * cosA - 1.0;
                const double win   = 0.42 + 0.50 * cosA + 0.08 * cos2A;
                const double x     = Dsp::PI * cutoff * dx;
                const double sinc  = (std::abs(x) < 1.0e-7) ? 1.0 : (sinB / x);
                const double w     = sinc * win;
                const size_t idx   = static_cast<size_t>(center + k);
                accL += static_cast<double>(bufL[idx]) * w;
                if (bufR)
                    accR += static_cast<double>((*bufR)[idx]) * w;
                wSum += w;
            }
            const double nextCosA = cosA * cosDA - sinA * sinDA;
            const double nextSinA = sinA * cosDA + cosA * sinDA;
            cosA = nextCosA; sinA = nextSinA;
            const double nextCosB = cosB * cosDB - sinB * sinDB;
            const double nextSinB = sinB * cosDB + cosB * sinDB;
            cosB = nextCosB; sinB = nextSinB;
            dx -= 1.0;
        }
        const float sincL = (wSum > 1.0e-7) ? static_cast<float>(accL / wSum) : readHermiteSample(bufL, pos);
        const float sincR = bufR ? ((wSum > 1.0e-7) ? static_cast<float>(accR / wSum) : readHermiteSample(*bufR, pos)) : sincL;
        if (effRate < 1.10)
        {
            const float blend = static_cast<float>((effRate - 1.02) / 0.08);
            const float hermL = readHermiteSample(bufL, pos);
            const float hermR = bufR ? readHermiteSample(*bufR, pos) : hermL;
            outL = hermL + blend * (sincL - hermL);
            outR = hermR + blend * (sincR - hermR);
            return;
        }
        outL = sincL;
        outR = sincR;
    }

    static float readBandlimitedSample(const std::vector<float>& buf, double pos, double effRate) noexcept
    {
        float L = 0.0f, R = 0.0f;
        readBandlimitedStereo(buf, nullptr, pos, effRate, L, R);
        return L;
    }

    static float readHermiteSample(const std::vector<float>& buf, double pos) noexcept
    {
        const int len = static_cast<int>(buf.size());
        const int i1 = std::clamp(static_cast<int>(pos), 0, len - 1);
        const float f = static_cast<float>(pos - static_cast<double>(i1));
        const int i0 = std::max(0, i1 - 1);
        const int i2 = std::min(len - 1, i1 + 1);
        const int i3 = std::min(len - 1, i1 + 2);
        const float y0 = buf[static_cast<size_t>(i0)];
        const float y1 = buf[static_cast<size_t>(i1)];
        const float y2 = buf[static_cast<size_t>(i2)];
        const float y3 = buf[static_cast<size_t>(i3)];
        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + c0;
    }

    static uint32_t nextRng(uint32_t r)
    {
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        return r;
    }

    void triggerPadAudio(PadSlot& pad)
    {
        const int b = pad.bankIdx.load(std::memory_order_relaxed);
        const std::vector<float>* nextBuf = nullptr;
        const std::vector<float>* nextBufR = nullptr;
        double nextSr = sampleRate;
        if (b == CUSTOM_BANK_IDX && pad.hasCustom.load(std::memory_order_seq_cst))
        {
            for (int attempt = 0; attempt < 2; ++attempt)
            {
                const int slot = pad.customReadSlot.load(std::memory_order_seq_cst);
                pad.audioReadingSlot.store(slot, std::memory_order_seq_cst);
                if (pad.customReadSlot.load(std::memory_order_seq_cst) != slot)
                    continue;
                const SampleData* ptr = pad.customPtrs[static_cast<size_t>(slot)].load(std::memory_order_seq_cst);
                if (ptr && !ptr->samples.empty())
                {
                    nextBuf  = &ptr->samples;
                    nextBufR = ptr->samplesR.empty() ? nullptr : &ptr->samplesR;
                    nextSr   = ptr->decodedSr;
                }
                break;
            }
        }
        if (nextBuf == nullptr)
        {
            pad.audioReadingSlot.store(-1, std::memory_order_seq_cst);
            const int fb = std::clamp(b, 0, NUM_FACTORY_BANKS - 1);
            nextBuf = &factoryBanks[static_cast<size_t>(fb)];
            nextBufR = nullptr;
            nextSr = sampleRate;
        }
        if (nextBuf == nullptr || nextBuf->empty()) return;

        if (pad.active)
        {
            pad.declickTailL = pad.lastRawL;
            pad.declickTailR = pad.lastRawR;
        }
        // Choke Group: silence any other active pad in the same non-zero choke group (click-free)
        const int cg = pad.chokeGroup.load(std::memory_order_relaxed);
        if (cg > 0)
        {
            for (auto& other : pads)
            {
                if (&other != &pad && other.active && other.chokeGroup.load(std::memory_order_relaxed) == cg)
                {
                    other.declickTailL = other.lastRawL;
                    other.declickTailR = other.lastRawR;
                    other.active = false;
                    other.activeBuf = nullptr;
                    other.activeBufR = nullptr;
                    other.audioReadingSlot.store(-1, std::memory_order_seq_cst);
                    other.playheadLocal = -1.0f;
                    other.playing.store(false, std::memory_order_relaxed);
                    other.playheadNorm.store(-1.0f, std::memory_order_relaxed);
                }
            }
        }
        pad.activeBuf   = nextBuf;
        pad.activeBufR  = nextBufR;
        pad.activeBufSr = nextSr;
        pad.revPlay     = pad.reverse.load(std::memory_order_relaxed);
        const double len = static_cast<double>(nextBuf->size());
        const double sStartF = static_cast<double>(std::clamp(pad.sliceStart.load(std::memory_order_relaxed), 0.0f, 0.94f));
        const double sEndF   = std::max(sStartF + 0.02, static_cast<double>(std::clamp(pad.sliceEnd.load(std::memory_order_relaxed), 0.05f, 1.0f)));
        pad.playPos = pad.revPlay ? (sEndF * (len - 1.0)) : (sStartF * (len - 1.0));
        const double atkSec = std::clamp(static_cast<double>(pad.attackMs.load(std::memory_order_relaxed)) * 0.001, 0.0015, 0.250);
        pad.padAttackInc = static_cast<float>(1.0 / std::max(1.0, atkSec * sampleRate));
        const float decN = std::clamp(pad.decayNorm.load(std::memory_order_relaxed), 0.02f, 1.0f);
        if (decN >= 0.995f)
            pad.padDecayCoef = 1.0f;
        else
        {
            // Exponential AD decay: 0.02 -> ~25 ms, 0.99 -> ~1.5 s
            const double decSec = 0.025 * std::pow(60.0, static_cast<double>(decN));
            pad.padDecayCoef = static_cast<float>(std::exp(-6.9 / std::max(1.0, decSec * sampleRate)));
        }
        pad.attackEnv = 0.0f;
        pad.decayEnv  = 1.0f;
        pad.muteEnv   = pad.muted.load(std::memory_order_relaxed) ? 0.0f : 1.0f;
        pad.active  = true;
        pad.playing.store(true, std::memory_order_relaxed);
        audioActiveUi.store(true, std::memory_order_relaxed);
    }

    void triggerSlice(int bankIdx, double rate, bool rev, float pan, double startNorm)
    {
        const std::vector<float>* nextBuf = nullptr;
        const std::vector<float>* nextBufR = nullptr;
        double nextSr = sampleRate;
        if (bankIdx == CUSTOM_BANK_IDX && hasCustom.load(std::memory_order_seq_cst))
        {
            for (int attempt = 0; attempt < 2; ++attempt)
            {
                const int slot = customReadSlot.load(std::memory_order_seq_cst);
                audioReadingSlot.store(slot, std::memory_order_seq_cst);
                if (customReadSlot.load(std::memory_order_seq_cst) != slot)
                    continue;
                const SampleData* ptr = customPtrs[static_cast<size_t>(slot)].load(std::memory_order_seq_cst);
                if (ptr && !ptr->samples.empty())
                {
                    nextBuf  = &ptr->samples;
                    nextBufR = ptr->samplesR.empty() ? nullptr : &ptr->samplesR;
                    nextSr   = ptr->decodedSr;
                }
                break;
            }
        }
        if (nextBuf == nullptr)
        {
            audioReadingSlot.store(-1, std::memory_order_seq_cst);
            nextBuf = &factoryBanks[static_cast<size_t>(std::clamp(bankIdx, 0, NUM_FACTORY_BANKS - 1))];
            nextBufR = nullptr;
            nextSr = sampleRate;
        }
        if (!nextBuf || nextBuf->empty()) return;

        if (active)
        {
            declickTailL = std::clamp(lastRawL, -1.0f, 1.0f);
            declickTailR = std::clamp(lastRawR, -1.0f, 1.0f);
        }
        activeBuf   = nextBuf;
        activeBufR  = nextBufR;
        activeBufSr = nextSr;
        playRate = std::clamp(rate, 0.25, 3.0);
        reversePlay = rev;
        panPos = std::clamp(pan, 0.0f, 1.0f);
        cachedMainPanL = fastSin((1.0f - panPos) * Dsp::HALF_PI_F);
        cachedMainPanR = fastSin(panPos * Dsp::HALF_PI_F);
        const int len = static_cast<int>(activeBuf->size());
        const double sOff = startNorm * static_cast<double>(len - 1);
        playPos = rev ? std::max(0.0, static_cast<double>(len - 2) - sOff) : sOff;
        mainAttackEnv = 0.0f;
        active = true;
        audioActiveUi.store(true, std::memory_order_relaxed);
    }

    void updatePreviewFromActive()
    {
        updatePreviewFromBuffer(factoryBanks[0]);
    }

    void updatePreviewFromBuffer(const std::vector<float>& buf)
    {
        if (buf.empty()) return;
        const size_t n = buf.size();
        for (int i = 0; i < PREVIEW_POINTS; ++i)
        {
            const size_t start = (static_cast<size_t>(i) * n) / PREVIEW_POINTS;
            const size_t end   = std::max(start + 1, ((static_cast<size_t>(i + 1)) * n) / PREVIEW_POINTS);
            float peak = 0.0f;
            for (size_t k = start; k < end && k < n; ++k)
                if (std::abs(buf[k]) > std::abs(peak)) peak = buf[k];
            previewWave[static_cast<size_t>(i)].store(std::clamp(peak, -1.0f, 1.0f), std::memory_order_relaxed);
        }
    }

    // Procedurally synthesize the 8 iconic Free Tekno "Tekno DNA" one-shots (#22)
    void buildFactoryBank()
    {
        const double sr = sampleRate;
        const float nGain = noiseDensityGain(sr);
        const float nLpA = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 17000.0 / sr));
        uint32_t rng = 0x2398F00Du;
        float nLp = 0.0f;
        // SR-invariant noise density (matches 44.1 kHz in-band PSD at 48/96/192 kHz, band-limited
        // below 17 kHz so ultrasonic noise never over-drives fastTanh in Banks 2 & 4).
        auto noise = [&]() {
            rng = nextRng(rng);
            const float raw = static_cast<float>(static_cast<int32_t>(rng)) / 2147483648.0f * nGain;
            if (std::abs(sr - VOICING_SR) < 1.0e-6) return raw;
            nLp += nLpA * (raw - nLp);
            return nLp;
        };

        auto makeBank = [&](int idx, double sec, auto&& fn) {
            const int n = std::max(64, static_cast<int>(sr * sec));
            auto& v = factoryBanks[static_cast<size_t>(idx)];
            v.resize(static_cast<size_t>(n));
            nLp = 0.0f;
            double ph1 = 0.0, ph2 = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const double t = static_cast<double>(i) / sr;
                const double norm = static_cast<double>(i) / static_cast<double>(n);
                v[static_cast<size_t>(i)] = fn(t, norm, ph1, ph2);
            }
            // Remove any residual DC offset (e.g. 35% duty pulse in Bank 5)
            double mean = 0.0;
            for (float s : v) mean += s;
            mean /= static_cast<double>(n);
            if (std::abs(mean) > 1.0e-4)
                for (float& s : v) s -= static_cast<float>(mean);
        };

        // 0: WHISTLE_98 (Rave pea-whistle trilled @ 2.8 kHz)
        makeBank(0, 0.35, [&](double t, double norm, double& p1, double& p2) {
            const double env = std::sin(std::min(1.0, norm * 8.0) * (Dsp::PI * 0.5)) * std::exp(-norm * 3.2);
            const double f = 2750.0 + 180.0 * std::sin(Dsp::TWO_PI * 28.0 * t);
            p1 += Dsp::TWO_PI * f / sr;
            p2 += Dsp::TWO_PI * (f * 1.007) / sr;
            return static_cast<float>((std::sin(p1) * 0.7 + std::sin(p2) * 0.3 + noise() * 0.12) * env);
        });

        // 1: SIREN_23 (Classic Dub/Tekno LFO siren)
        makeBank(1, 0.65, [&](double t, double norm, double& p1, double&) {
            const double env = std::exp(-norm * 2.2);
            const double f = 680.0 + 420.0 * std::sin(Dsp::TWO_PI * 6.5 * t);
            p1 += Dsp::TWO_PI * f / sr;
            return static_cast<float>(fastTanh(static_cast<float>(std::sin(p1) * 2.2)) * env * 0.85);
        });

        // 2: RADIO_VOX (Formant-modulated pirate VHF vocal burst — band-limited saw)
        makeBank(2, 0.45, [&](double t, double norm, double& p1, double& p2) {
            const double env = (norm < 0.05 ? norm / 0.05 : std::exp(-(norm - 0.05) * 3.5));
            const double f0 = 165.0 + 35.0 * std::sin(Dsp::TWO_PI * 5.0 * t);
            const double dt = f0 / sr;
            p1 += dt; if (p1 >= 1.0) p1 -= 1.0;
            const double formant = 900.0 + 700.0 * std::sin(Dsp::TWO_PI * 9.0 * t);
            p2 += Dsp::TWO_PI * formant / sr;
            const double saw = 2.0 * p1 - 1.0 - static_cast<double>(polyBlep(static_cast<float>(p1), static_cast<float>(dt)));
            return static_cast<float>(fastTanh(static_cast<float>((saw * std::sin(p2) * 1.8 + noise() * 0.25) * 2.0)) * env * 0.85);
        });

        // 3: ACID_GLITCH (Stuttered FM digital glitch burst — smooth 2 ms gate edges)
        makeBank(3, 0.28, [&](double t, double norm, double& p1, double& p2) {
            const double gPhase = std::fmod(t * 42.0, 2.0);
            const double rawGate = (gPhase >= 1.0) ? 1.0 : 0.15;
            p2 += (rawGate - p2) * (1.0 - std::exp(-1.0 / (0.0015 * sr)));
            const double mod = std::sin(Dsp::TWO_PI * (340.0 + 900.0 * norm) * t);
            p1 += Dsp::TWO_PI * (520.0 + 800.0 * mod) / sr;
            return static_cast<float>(std::sin(p1) * p2 * std::exp(-norm * 3.0) * 0.9);
        });

        // 4: IND_CLANG (Inharmonic metallic pipe strike)
        makeBank(4, 0.50, [&](double, double norm, double& p1, double& p2) {
            const double env = std::exp(-norm * 5.5);
            p1 += Dsp::TWO_PI * 487.0 / sr;
            p2 += Dsp::TWO_PI * 1319.0 / sr;
            return static_cast<float>(fastTanh(static_cast<float>((std::sin(p1) * std::sin(p2) * 2.5 + noise() * 0.2))) * env);
        });

        // 5: LASER_8B (Arcade Space Invaders downward zap — polyBLEP band-limited 35% pulse)
        makeBank(5, 0.24, [&](double, double norm, double& p1, double&) {
            const double f = 2400.0 * std::exp(-norm * 3.2) + 180.0;
            const double dt = f / sr;
            p1 += dt; if (p1 >= 1.0) p1 -= 1.0;
            const float tf = static_cast<float>(p1);
            const float dtf = static_cast<float>(dt);
            float sq = (tf < 0.35f) ? 1.0f : -1.0f;
            sq += polyBlep(tf, dtf);
            float t2 = tf - 0.35f; if (t2 < 0.0f) t2 += 1.0f;
            sq -= polyBlep(t2, dtf);
            return static_cast<float>(static_cast<double>(sq) * std::exp(-norm * 2.0) * 0.80);
        });

        // 6: TRAIN_HRN (Dissonant industrial chord horn)
        makeBank(6, 0.55, [&](double, double norm, double& p1, double& p2) {
            const double env = std::min(1.0, norm * 12.0) * std::exp(-norm * 2.4);
            p1 += Dsp::TWO_PI * 311.0 / sr;
            p2 += Dsp::TWO_PI * 392.0 / sr;
            return static_cast<float>(fastTanh(static_cast<float>((std::sin(p1) + std::sin(p2) + std::sin(p1 * 1.498)) * 1.4)) * env * 0.85);
        });

        // 7: METAL_SCRP (Filtered metallic noise sweep)
        makeBank(7, 0.38, [&](double t, double norm, double& p1, double&) {
            const double env = std::exp(-norm * 4.0);
            p1 += Dsp::TWO_PI * (1800.0 - 900.0 * norm) / sr;
            return static_cast<float>((noise() * 0.6 + std::sin(p1) * 0.5) * env * (0.7 + 0.3 * std::sin(Dsp::TWO_PI * 18.0 * t)));
        });
    }

    static constexpr int NUM_CUSTOM_SLOTS = 8;
    struct RetiredEntry { int padIdx = -1; int slot = -1; std::shared_ptr<SampleData> data; };

    struct BusFxCh
    {
        float srHold = 0.0f;
        float hp1State = 0.0f, hp1Prev = 0.0f, hp2State = 0.0f, hp2Prev = 0.0f;
        float bpLp = 0.0f, bpBp = 0.0f;
        double adaaU1 = 0.0, adaaF1 = fastTanhIntegral(0.0);
        float outLpState = 0.0f;
        float dcPrev = 0.0f, dcOut = 0.0f;
    };

    double sampleRate = 44100.0;
    double builtFactorySr = -1.0;
    std::atomic<double> atomicSampleRate { 44100.0 };
    std::atomic<uint32_t> deckLoadGen { 0 };
    mutable juce::CriticalSection sampleMetaLock;
    std::array<std::vector<float>, NUM_FACTORY_BANKS> factoryBanks;
    std::array<std::shared_ptr<SampleData>, NUM_CUSTOM_SLOTS> customSlots;
    std::array<std::atomic<const SampleData*>, NUM_CUSTOM_SLOTS> customPtrs {};
    std::vector<RetiredEntry> retiredSamples; // UI-thread GC only — never touched by audio thread!
    std::atomic<int>  customReadSlot   { 0 };
    std::atomic<int>  audioReadingSlot { -1 };
    std::atomic<bool> hasCustom        { false };
    std::atomic<bool> manualTriggerReq { false };

    const std::vector<float>* activeBuf  = nullptr;
    const std::vector<float>* activeBufR = nullptr;
    double activeBufSr = 44100.0;
    bool   active = false;
    bool   reversePlay = false;
    double playPos = 0.0;
    double playRate = 1.0;
    float  panPos = 0.5f;
    float  cachedMainPanL = 0.70710678f;
    float  cachedMainPanR = 0.70710678f;
    float  mainPlayheadLocal = -1.0f;
    bool   inAudioBlock = false;
    int    blkMainLoopMode = 0;
    double blkMainSliceStart = 0.0;
    std::atomic<bool> audioActiveUi { false };

    uint64_t eucMask = 0xFFFFULL;
    float gateEnv = 1.0f, gateTarget = 1.0f, gateAlpha = 0.01f;

    float hpAlpha = 0.94f;
    float outLpAlpha = 0.7f;
    float dcAlpha = 0.997f;
    float cleanRampStep = 1.0f / 220.0f, smClean = 0.0f;
    BusFxCh busFxL {}, busFxR {};
    float srPhase = 0.0f;
    float gritRateRatio = 1.0f;
    float padPeakDecay = 0.9992f;
    double endFadeSamples = 661.5;

    float endFadeGain(double distToEnd) const noexcept
    {
        const double x = std::clamp(distToEnd / endFadeSamples, 0.0, 1.0); // 0 at end, 1 at fade start
        return static_cast<float>(0.5 - 0.5 * std::cos(Dsp::PI * x));
    }
    float attackInc = 1.0f / 66.0f;
    float mainAttackEnv = 1.0f;
    float declickCoeff = 0.985f, declickTailL = 0.0f, declickTailR = 0.0f, lastRawL = 0.0f, lastRawR = 0.0f;
    float cachedGrit = -1.0f, cachedSrStep = 1.0f, cachedBpG = 0.0f, cachedBpDamp = 0.45f;
    float cachedDeckPitchNorm = -1.0f;
    bool  cachedDeckAutoOn = false;
    double cachedDeckPitchMul = 1.0;

    std::array<std::atomic<float>, PREVIEW_POINTS> previewWave {};
    std::atomic<float> playheadNorm { -1.0f };
    std::atomic<bool>  lastGateOpen { true };
    std::atomic<int>   lastStepIdx  { 0 };
    juce::String       customFilePath;
    struct LifetimeGuard { std::mutex mtx; bool alive = true; };
    std::shared_ptr<LifetimeGuard> lifetime = std::make_shared<LifetimeGuard>();
};
