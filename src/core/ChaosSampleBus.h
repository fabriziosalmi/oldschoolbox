#pragma once
#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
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
        std::vector<float> samples; // mono normalized @ engine sample rate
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
        std::atomic<uint16_t> seqPattern { 0u };   // 16-step per-pad sequencer bitmask
        std::atomic<bool>  triggerReq   { false }; // UI -> Audio immediate fire
        std::atomic<bool>  stopReq      { false }; // UI -> Audio immediate stop (declicked)
        std::atomic<bool>  queuedTrigger { false }; // UI -> Audio quantized QNT play/stop

        std::atomic<bool>  playing      { false }; // Audio -> UI LED
        std::atomic<float> playheadNorm { -1.0f }; // Audio -> UI playhead
        std::atomic<float> peakOut      { 0.0f };  // Audio -> UI per-pad live meter

        std::array<std::shared_ptr<SampleData>, NUM_PAD_CUSTOM_SLOTS> customSlots;
        std::atomic<int>  customReadSlot   { 0 };
        std::atomic<int>  audioReadingSlot { -1 };
        std::atomic<bool> hasCustom        { false };
        juce::String      customFilePath;
        juce::String      customName;

        // Audio-thread playback state
        bool   active           = false;
        bool   revPlay          = false;
        double playPos          = 0.0;
        float  cachedPitchSemis = 0.0f;
        double cachedPlayRate   = 1.0;
        float  peakLocal        = 0.0f;
        float  attackEnv        = 1.0f;
        float  declickTail      = 0.0f;
        float  lastRaw          = 0.0f;
        const std::vector<float>* activeBuf = nullptr;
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
        if (alive) alive->store(false, std::memory_order_release);
    }

    const juce::String& getCustomFilePath() const { return customFilePath; }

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
        // S950 GRIT hold rate is defined in Hz at the 44.1 kHz voicing rate (1.0 at 44.1 kHz exactly)
        gritRateRatio = sampleRate == 44100.0 ? 1.0f : static_cast<float>(44100.0 / sampleRate);
        // One-shot end fade: 15 ms raised cosine at any rate (was 64 samples: 1.45 ms at 44.1 kHz,
        // 0.33 ms at 192 kHz), so a sample that ends above silence releases instead of clicking.
        endFadeSamples = std::max(64.0, 0.015 * sampleRate);
        hpAlpha  = static_cast<float>(std::exp(-Dsp::TWO_PI * 400.0 / sampleRate));
        outLpAlpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 13500.0 / sampleRate));
        dcAlpha  = static_cast<float>(std::exp(-Dsp::TWO_PI * 20.0  / sampleRate));
        gateAlpha = 1.0f - static_cast<float>(std::exp(-1.0 / (0.004 * sampleRate)));
        attackInc = 1.0f / static_cast<float>(std::max(1.0, 0.0015 * sampleRate)); // 1.5 ms anti-click fade-in
        declickCoeff = static_cast<float>(std::exp(-1.0 / (0.0018 * sampleRate)));
        declickTail = lastRawSample = 0.0f;
        mainAttackEnv = 1.0f;
        hp1State = hp1Prev = hp2State = hp2Prev = 0.0f;
        bpLp = bpBp = 0.0f;
        outLpState = 0.0f;
        dcPrev = dcOut = 0.0f;
        srHold = 0.0f;
        srPhase = 0.0f;
        active = false;
        playPos = 0.0;
        playRate = 1.0;
        gateEnv = 1.0f;
        gateTarget = 1.0f;
        panPos = 0.5f;
        eucMask = 0xFFFFULL;

        for (auto& pad : pads)
        {
            pad.active = false;
            pad.playPos = 0.0;
            pad.peakLocal = 0.0f;
            pad.declickTail = pad.lastRaw = 0.0f;
            pad.activeBuf = nullptr;
            pad.playing.store(false, std::memory_order_relaxed);
            pad.playheadNorm.store(-1.0f, std::memory_order_relaxed);
            pad.peakOut.store(0.0f, std::memory_order_relaxed);
            pad.queuedTrigger.store(false, std::memory_order_relaxed);
        }

        buildFactoryBank();
        updatePreviewFromActive();
    }

    // Background-thread WAV/AIFF decode & resample (zero UI/audio glitch when dropping 8s files at 170 BPM!)
    void loadCustomFileAsync(const juce::File& file, std::function<void(bool)> onCompleteOnMessageThread)
    {
        const double sr = sampleRate;
        auto aliveFlag = alive;
        juce::Thread::launch([this, aliveFlag, file, sr, onDone = std::move(onCompleteOnMessageThread)]() mutable {
            auto loaded = decodeFileOffThread(file, sr);
            juce::MessageManager::callAsync([this, aliveFlag, sample = std::move(loaded), finish = std::move(onDone)]() mutable {
                if (!aliveFlag->load(std::memory_order_acquire))
                    return;
                bool ok = false;
                if (sample && !sample->samples.empty())
                {
                    commitCustomSampleOnUiThread(std::move(sample));
                    ok = true;
                }
                if (finish) finish(ok);
            });
        });
    }

    // Synchronous helper (tests / CLI): decodes and commits immediately
    bool loadCustomFile(const juce::File& file)
    {
        auto decoded = decodeFileOffThread(file, sampleRate);
        if (!decoded || decoded->samples.empty())
            return false;
        commitCustomSampleOnUiThread(std::move(decoded));
        return true;
    }

    // Background-thread WAV/AIFF decode & resample into a specific pad (0..3)
    void loadPadCustomFileAsync(int padIdx, const juce::File& file, std::function<void(bool)> onCompleteOnMessageThread)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) { if (onCompleteOnMessageThread) onCompleteOnMessageThread(false); return; }
        const double sr = sampleRate;
        auto aliveFlag = alive;
        juce::Thread::launch([this, aliveFlag, padIdx, file, sr, onDone = std::move(onCompleteOnMessageThread)]() mutable {
            auto loaded = decodeFileOffThread(file, sr);
            juce::MessageManager::callAsync([this, aliveFlag, padIdx, sample = std::move(loaded), finish = std::move(onDone)]() mutable {
                if (!aliveFlag->load(std::memory_order_acquire))
                    return;
                bool ok = false;
                if (sample && !sample->samples.empty())
                {
                    commitPadCustomSampleOnUiThread(padIdx, std::move(sample));
                    ok = true;
                }
                if (finish) finish(ok);
            });
        });
    }

    bool loadPadCustomFile(int padIdx, const juce::File& file)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return false;
        auto decoded = decodeFileOffThread(file, sampleRate);
        if (!decoded || decoded->samples.empty())
            return false;
        commitPadCustomSampleOnUiThread(padIdx, std::move(decoded));
        return true;
    }

    void clearPadCustomFile(int padIdx, int fallbackBank = 0)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return;
        auto& pad = pads[static_cast<size_t>(padIdx)];
        pad.hasCustom.store(false, std::memory_order_release);
        pad.customFilePath.clear();
        pad.customName.clear();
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
        pads[static_cast<size_t>(padIdx)].stopReq.store(true, std::memory_order_release);
    }

    void stopAllPads()
    {
        for (int p = 0; p < NUM_PADS; ++p)
            pads[static_cast<size_t>(p)].stopReq.store(true, std::memory_order_release);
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
                    pad.declickTail = pad.lastRaw;
                    pad.active = false;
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
        uint16_t cur = atom.load(std::memory_order_relaxed);
        const uint16_t next = on ? static_cast<uint16_t>(cur | bit) : static_cast<uint16_t>(cur & ~bit);
        atom.store(next, std::memory_order_release);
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
    void onPadSeqStep(int stepInBar, int64_t currentBar = 0, float gateAmt = 0.0f, uint32_t* rngPtr = nullptr) noexcept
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

        // Momentary 1/16 STUT works directly on the selected pad even when AUTO is OFF!
        if (stutterHeld.load(std::memory_order_relaxed))
        {
            const int sel = std::clamp(selectedPad.load(std::memory_order_relaxed), 0, NUM_PADS - 1);
            triggerPadAudio(pads[static_cast<size_t>(sel)]);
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
        if (b == CUSTOM_BANK_IDX && pad.hasCustom.load(std::memory_order_acquire) && pad.customName.isNotEmpty())
            return pad.customName;
        return bankName(b);
    }

    void syncPreviewFromPad(int padIdx)
    {
        if (padIdx < 0 || padIdx >= NUM_PADS) return;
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

    bool anyPadPlaying() const
    {
        for (const auto& pad : pads)
            if (pad.active || pad.playing.load(std::memory_order_relaxed)
                || pad.triggerReq.load(std::memory_order_relaxed)
                || pad.queuedTrigger.load(std::memory_order_relaxed))
                return true;
        return false;
    }

    // UI-thread timer garbage collector: safely releases retired sample buffers only after
    // the audio thread is guaranteed not to reference them (zero delete on audio thread!).
    void collectGarbage()
    {
        if (retiredSamples.empty()) return;
        const int inUse = audioReadingSlot.load(std::memory_order_acquire);
        const int cur   = customReadSlot.load(std::memory_order_acquire);
        retiredSamples.erase(
            std::remove_if(retiredSamples.begin(), retiredSamples.end(),
                [this, inUse, cur](const RetiredEntry& e) {
                    if (e.padIdx < 0)
                        return e.slot != inUse && e.slot != cur;
                    const auto& pad = pads[static_cast<size_t>(e.padIdx)];
                    return e.slot != pad.audioReadingSlot.load(std::memory_order_acquire)
                        && e.slot != pad.customReadSlot.load(std::memory_order_acquire);
                }),
            retiredSamples.end());
    }

private:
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
        juce::AudioBuffer<float> tmp(static_cast<int>(reader->numChannels), srcLen);
        reader->read(&tmp, 0, srcLen, 0, true, true);

        const double ratio = targetSr / reader->sampleRate;
        const int dstLen = std::max(64, std::min(static_cast<int>(targetSr * 8.0),
                                                 static_cast<int>(std::round(srcLen * ratio))));
        auto data = std::make_shared<SampleData>();
        data->name = file.getFileNameWithoutExtension().substring(0, 12).toUpperCase();
        data->filePath = file.getFullPathName();
        data->samples.resize(static_cast<size_t>(dstLen));

        float peak = 0.0f;
        for (int i = 0; i < dstLen; ++i)
        {
            const double srcIdx = static_cast<double>(i) / ratio;
            const int i0 = std::clamp(static_cast<int>(srcIdx), 0, srcLen - 1);
            const int i1 = std::min(i0 + 1, srcLen - 1);
            const float frac = static_cast<float>(srcIdx - i0);
            float mono = 0.0f;
            for (int ch = 0; ch < tmp.getNumChannels(); ++ch)
            {
                const float* p = tmp.getReadPointer(ch);
                mono += p[i0] * (1.0f - frac) + p[i1] * frac;
            }
            mono /= static_cast<float>(std::max(1, tmp.getNumChannels()));
            if (!std::isfinite(mono)) mono = 0.0f;
            data->samples[static_cast<size_t>(i)] = mono;
            peak = std::max(peak, std::abs(mono));
        }
        if (peak > 1.0e-4f)
        {
            const float norm = 0.90f / peak;
            for (auto& s : data->samples) s *= norm;
        }
        return data;
    }

    void commitCustomSampleOnUiThread(std::shared_ptr<SampleData> data)
    {
        const int cur = customReadSlot.load(std::memory_order_acquire);
        const int inUse = audioReadingSlot.load(std::memory_order_acquire);
        int nextSlot = (cur + 1) % NUM_CUSTOM_SLOTS;
        if (nextSlot == inUse) nextSlot = (nextSlot + 1) % NUM_CUSTOM_SLOTS;

        if (customSlots[static_cast<size_t>(nextSlot)])
            retiredSamples.push_back({ -1, nextSlot, std::move(customSlots[static_cast<size_t>(nextSlot)]) });

        customFilePath = data ? data->filePath : juce::String{};
        customSlots[static_cast<size_t>(nextSlot)] = std::move(data);
        customReadSlot.store(nextSlot, std::memory_order_release);
        hasCustom.store(true, std::memory_order_release);
        updatePreviewFromBuffer(customSlots[static_cast<size_t>(nextSlot)]->samples);
    }

    void commitPadCustomSampleOnUiThread(int padIdx, std::shared_ptr<SampleData> data)
    {
        auto& pad = pads[static_cast<size_t>(padIdx)];
        const int cur = pad.customReadSlot.load(std::memory_order_acquire);
        const int inUse = pad.audioReadingSlot.load(std::memory_order_acquire);
        int nextSlot = (cur + 1) % PadSlot::NUM_PAD_CUSTOM_SLOTS;
        if (nextSlot == inUse) nextSlot = (nextSlot + 1) % PadSlot::NUM_PAD_CUSTOM_SLOTS;

        if (pad.customSlots[static_cast<size_t>(nextSlot)])
            retiredSamples.push_back({ padIdx, nextSlot, std::move(pad.customSlots[static_cast<size_t>(nextSlot)]) });

        pad.customFilePath = data ? data->filePath : juce::String{};
        pad.customName     = data ? data->name     : juce::String{};
        pad.customSlots[static_cast<size_t>(nextSlot)] = std::move(data);
        pad.customReadSlot.store(nextSlot, std::memory_order_release);
        pad.hasCustom.store(true, std::memory_order_release);
        pad.bankIdx.store(CUSTOM_BANK_IDX, std::memory_order_release);
        if (selectedPad.load(std::memory_order_relaxed) == padIdx)
            updatePreviewFromBuffer(pad.customSlots[static_cast<size_t>(nextSlot)]->samples);
    }

public:

    bool hasCustomSample() const { return hasCustom.load(std::memory_order_acquire); }
    bool isPlaying() const { return active || anyPadPlaying(); }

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
            if (pad.stopReq.exchange(false, std::memory_order_acq_rel))
            {
                if (pad.active)
                    pad.declickTail = pad.lastRaw;
                pad.active = false;
                pad.playing.store(false, std::memory_order_relaxed);
                pad.playheadNorm.store(-1.0f, std::memory_order_relaxed);
            }
            if (pad.triggerReq.exchange(false, std::memory_order_acq_rel))
                triggerPadAudio(pad);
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

    // Audio thread: render one stereo sample (pre-ducking; caller passes kick duck gain + live deck pitch)
    void process(float& outL, float& outR, float grit, float vol, float kickDuckGain,
                 float deckPitchNorm = 0.35f, bool autoChaosOn = false)
    {
        outL = outR = 0.0f;
        // When AUTO is OFF, the PTCH knob acts as real-time deck pitch transpose (0.35 default = 0 st)
        const double deckPitchMul = autoChaosOn
            ? 1.0
            : std::pow(2.0, static_cast<double>(std::clamp(deckPitchNorm, 0.0f, 1.0f) - 0.35f) * 18.0 / 12.0);

        float mainRaw = 0.0f;
        bool mainOn = false;
        if (active && activeBuf != nullptr && !activeBuf->empty())
        {
            const int len = static_cast<int>(activeBuf->size());
            const int idx0 = static_cast<int>(playPos);
            if (idx0 < 0 || idx0 >= len)
            {
                if (loopMode.load(std::memory_order_relaxed) > 0)
                {
                    const double sStart = static_cast<double>(sliceStartNorm.load(std::memory_order_relaxed)) * static_cast<double>(len - 1);
                    playPos = reversePlay ? static_cast<double>(len - 1) : sStart;
                }
                else
                {
                    active = false;
                    playheadNorm.store(-1.0f, std::memory_order_relaxed);
                }
            }
            else
            {
                float s = readHermiteSample(*activeBuf, playPos);
                if (mainAttackEnv < 1.0f)
                {
                    mainAttackEnv = std::min(1.0f, mainAttackEnv + attackInc);
                    s *= mainAttackEnv;
                }
                if (loopMode.load(std::memory_order_relaxed) == 0)
                {
                    const double distToEnd = reversePlay ? playPos : (static_cast<double>(len - 1) - playPos);
                    if (distToEnd < endFadeSamples)
                        s *= endFadeGain(distToEnd);
                }
                if (std::abs(declickTail) > 1.0e-5f) { s += declickTail; declickTail *= declickCoeff; }
                else declickTail = 0.0f;
                lastRawSample = s;
                playPos += reversePlay ? -playRate : playRate;
                playheadNorm.store(std::clamp(static_cast<float>(playPos) / static_cast<float>(len), 0.0f, 1.0f),
                                   std::memory_order_relaxed);
                mainRaw = s;
                mainOn = true;
            }
        }
        else
        {
            playheadNorm.store(-1.0f, std::memory_order_relaxed);
        }

        // Polyphonic 4-Pad Mini-Sampler voices (4-pt Hermite + 1.5 ms anti-click + per-pad stereo pan)
        float padSum = 0.0f;
        float padPanWeighted = 0.0f;
        float padEnergy = 0.0f;
        bool anyPadOn = false;
        for (int p = 0; p < NUM_PADS; ++p)
        {
            auto& pad = pads[static_cast<size_t>(p)];
            float ps = 0.0f;
            if (pad.active && pad.activeBuf != nullptr && !pad.activeBuf->empty())
            {
                const int len = static_cast<int>(pad.activeBuf->size());
                const int idx0 = static_cast<int>(pad.playPos);
                if (idx0 < 0 || idx0 >= len)
                {
                    if (pad.loopEnabled.load(std::memory_order_relaxed))
                    {
                        const double sStart = static_cast<double>(pad.sliceStart.load(std::memory_order_relaxed)) * static_cast<double>(len - 1);
                        pad.playPos = pad.revPlay ? static_cast<double>(len - 1) : sStart;
                        pad.declickTail = pad.lastRaw;
                        pad.attackEnv = 0.0f;
                    }
                    else
                    {
                        pad.active = false;
                        pad.playing.store(false, std::memory_order_relaxed);
                        pad.playheadNorm.store(-1.0f, std::memory_order_relaxed);
                    }
                }
                else
                {
                    ps = readHermiteSample(*pad.activeBuf, pad.playPos);
                    if (pad.attackEnv < 1.0f)
                    {
                        pad.attackEnv = std::min(1.0f, pad.attackEnv + attackInc);
                        ps *= pad.attackEnv;
                    }
                    if (!pad.loopEnabled.load(std::memory_order_relaxed))
                    {
                        const double distToEnd = pad.revPlay ? pad.playPos : (static_cast<double>(len - 1) - pad.playPos);
                        if (distToEnd < endFadeSamples)
                            ps *= endFadeGain(distToEnd);
                    }
                    const float pSemis = pad.pitchSemis.load(std::memory_order_relaxed);
                    if (std::abs(pSemis - pad.cachedPitchSemis) > 1.0e-4f)
                    {
                        pad.cachedPitchSemis = pSemis;
                        pad.cachedPlayRate   = std::pow(2.0, static_cast<double>(pSemis) / 12.0);
                    }
                    const double effRate = pad.cachedPlayRate * deckPitchMul;
                    pad.playPos += pad.revPlay ? -effRate : effRate;
                    pad.playheadNorm.store(std::clamp(static_cast<float>(pad.playPos) / static_cast<float>(len), 0.0f, 1.0f),
                                           std::memory_order_relaxed);
                    if (!pad.muted.load(std::memory_order_relaxed))
                        ps *= pad.gain.load(std::memory_order_relaxed);
                    else
                        ps = 0.0f;
                    anyPadOn = true;
                }
            }
            if (std::abs(pad.declickTail) > 1.0e-5f)
            {
                ps += pad.declickTail;
                pad.declickTail *= declickCoeff;
                anyPadOn = true;
            }
            else pad.declickTail = 0.0f;
            pad.lastRaw = ps;
            const float aPs = std::abs(ps);
            pad.peakLocal = (aPs > pad.peakLocal) ? aPs : (pad.peakLocal * 0.9992f);
            pad.peakOut.store(pad.peakLocal, std::memory_order_relaxed);
            padSum += ps;
            const float pPan = std::clamp(pad.pan.load(std::memory_order_relaxed), 0.0f, 1.0f);
            padPanWeighted += aPs * pPan;
            padEnergy += aPs;
        }

        if (!mainOn && !anyPadOn)
            return;

        // Soft polyphony headroom so 4 simultaneous looped pads stay punchy without harsh clipping
        if (anyPadOn && std::abs(padSum) > 0.75f)
            padSum = fastTanh(padSum * 0.72f) * 1.38f;
        float s = mainRaw + padSum;
        if (!std::isfinite(s)) s = 0.0f;

        // 1. Continuous fractional Akai S950 Sample-Rate Reducer + 12-bit grit (zero integer step jumps)
        // Hold rate 44.1 kHz -> 5.3 kHz (0.12 x 44.1 kHz) at every host rate
        const float srStep = std::min(1.0f, std::pow(0.12f, std::clamp(grit, 0.0f, 1.0f)) * gritRateRatio);
        srPhase += srStep;
        if (srPhase >= 1.0f)
        {
            srPhase -= std::floor(srPhase);
            srHold = s;
        }
        s = s * (1.0f - grit * 0.65f) + srHold * (grit * 0.65f);

        // 2. Mid-Range Auto-Carver: 24 dB/oct HPF @ 400 Hz (#12)
        hp1State = hpAlpha * (hp1State + s - hp1Prev); hp1Prev = s;
        hp2State = hpAlpha * (hp2State + hp1State - hp2Prev); hp2Prev = hp1State;
        float mid = hp2State;

        // 3. Resonant Megaphone / Radio Bandpass (~1.6 kHz..2.8 kHz) — memoized when grit is unchanged
        if (std::abs(grit - cachedGrit) > 1.0e-7f)
        {
            cachedGrit = grit;
            const float bpFreq = 1600.0f + grit * 1400.0f;
            cachedBpG    = std::min(0.85f, 2.0f * std::sin(Dsp::PI_F * bpFreq / static_cast<float>(sampleRate)));
            cachedBpDamp = 0.45f - grit * 0.18f;
        }
        const float hp = mid - bpLp - cachedBpDamp * bpBp;
        bpBp += cachedBpG * hp;
        bpLp += cachedBpG * bpBp;
        s = mid * (1.0f - grit * 0.55f) + bpBp * (0.45f + grit * 0.65f);

        // 4. Console overdrive + analog 13.5 kHz LP + DC blocker
        const float drv = 1.0f + grit * 4.5f;
        s = fastTanh(s * drv) / (1.0f + grit * 0.55f);
        outLpState += outLpAlpha * (s - outLpState);
        s = outLpState;
        dcOut = (s - dcPrev) + dcAlpha * dcOut;
        dcPrev = s;
        s = dcOut;

        // 5. Euclidean gate + reverse Kick ducking (~70% depth, #14/#15)
        gateEnv += gateAlpha * (gateTarget - gateEnv);
        const float duck = 0.30f + 0.70f * kickDuckGain;
        s *= gateEnv * duck * vol * 0.72f;

        // 6. Auto-panning + per-pad stereo pan blending (#20)
        const float effPan = (padEnergy > 1.0e-5f && !mainOn)
            ? std::clamp(padPanWeighted / padEnergy, 0.0f, 1.0f)
            : (padEnergy > 1.0e-5f ? std::clamp(0.5f * panPos + 0.5f * (padPanWeighted / padEnergy), 0.0f, 1.0f) : panPos);
        const float panR = fastSin(effPan * Dsp::HALF_PI_F);
        const float panL = fastSin((1.0f - effPan) * Dsp::HALF_PI_F);
        outL = s * panL;
        outR = s * panR;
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
        if (b == CUSTOM_BANK_IDX && pad.hasCustom.load(std::memory_order_acquire))
        {
            const int slot = pad.customReadSlot.load(std::memory_order_acquire);
            pad.audioReadingSlot.store(slot, std::memory_order_release);
            const auto& ptr = pad.customSlots[static_cast<size_t>(slot)];
            if (ptr && !ptr->samples.empty())
                nextBuf = &ptr->samples;
        }
        if (nextBuf == nullptr)
        {
            pad.audioReadingSlot.store(-1, std::memory_order_release);
            const int fb = std::clamp(b, 0, NUM_FACTORY_BANKS - 1);
            nextBuf = &factoryBanks[static_cast<size_t>(fb)];
        }
        if (nextBuf == nullptr || nextBuf->empty()) return;

        if (pad.active)
            pad.declickTail = pad.lastRaw;
        pad.activeBuf = nextBuf;
        pad.revPlay   = pad.reverse.load(std::memory_order_relaxed);
        const double len = static_cast<double>(nextBuf->size());
        const double sOff = static_cast<double>(std::clamp(pad.sliceStart.load(std::memory_order_relaxed), 0.0f, 0.95f)) * (len - 1.0);
        pad.playPos = pad.revPlay ? (len - 1.0) : sOff;
        pad.attackEnv = 0.0f;
        pad.active  = true;
        pad.playing.store(true, std::memory_order_relaxed);
    }

    void triggerSlice(int bankIdx, double rate, bool rev, float pan, double startNorm)
    {
        if (bankIdx == CUSTOM_BANK_IDX && hasCustom.load(std::memory_order_acquire))
        {
            const int slot = customReadSlot.load(std::memory_order_acquire);
            audioReadingSlot.store(slot, std::memory_order_release);
            const auto& ptr = customSlots[static_cast<size_t>(slot)];
            activeBuf = ptr ? &ptr->samples : &factoryBanks[0];
        }
        else
        {
            audioReadingSlot.store(-1, std::memory_order_release);
            activeBuf = &factoryBanks[static_cast<size_t>(std::clamp(bankIdx, 0, NUM_FACTORY_BANKS - 1))];
        }
        if (!activeBuf || activeBuf->empty()) return;

        if (active)
            declickTail = std::clamp(declickTail + lastRawSample, -1.0f, 1.0f);
        playRate = std::clamp(rate, 0.25, 3.0);
        reversePlay = rev;
        panPos = pan;
        const int len = static_cast<int>(activeBuf->size());
        playPos = rev ? static_cast<double>(len - 2) : (startNorm * static_cast<double>(len));
        mainAttackEnv = 0.0f;
        active = true;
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
        uint32_t rng = 0x2398F00Du;
        auto noise = [&]() {
            rng = nextRng(rng);
            return static_cast<float>(static_cast<int32_t>(rng)) / 2147483648.0f;
        };

        auto makeBank = [&](int idx, double sec, auto&& fn) {
            const int n = std::max(64, static_cast<int>(sr * sec));
            auto& v = factoryBanks[static_cast<size_t>(idx)];
            v.resize(static_cast<size_t>(n));
            double ph1 = 0.0, ph2 = 0.0;
            for (int i = 0; i < n; ++i)
            {
                const double t = static_cast<double>(i) / sr;
                const double norm = static_cast<double>(i) / static_cast<double>(n);
                v[static_cast<size_t>(i)] = fn(t, norm, ph1, ph2);
            }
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

        // 2: RADIO_VOX (Formant-modulated pirate VHF vocal burst)
        makeBank(2, 0.45, [&](double t, double norm, double& p1, double& p2) {
            const double env = (norm < 0.05 ? norm / 0.05 : std::exp(-(norm - 0.05) * 3.5));
            const double f0 = 165.0 + 35.0 * std::sin(Dsp::TWO_PI * 5.0 * t);
            p1 += f0 / sr; if (p1 >= 1.0) p1 -= 1.0;
            const double formant = 900.0 + 700.0 * std::sin(Dsp::TWO_PI * 9.0 * t);
            p2 += Dsp::TWO_PI * formant / sr;
            const double saw = 2.0 * p1 - 1.0;
            return static_cast<float>(fastTanh(static_cast<float>((saw * std::sin(p2) * 1.8 + noise() * 0.25) * 2.0)) * env * 0.85);
        });

        // 3: ACID_GLITCH (Stuttered FM digital glitch burst)
        makeBank(3, 0.28, [&](double t, double norm, double& p1, double& p2) {
            const double gate = (static_cast<int>(t * 42.0) & 1) ? 1.0 : 0.15;
            const double mod = std::sin(Dsp::TWO_PI * (340.0 + 900.0 * norm) * t);
            p1 += Dsp::TWO_PI * (520.0 + 800.0 * mod) / sr;
            p2 = gate * std::exp(-norm * 3.0);
            return static_cast<float>(std::sin(p1) * p2 * 0.9);
        });

        // 4: IND_CLANG (Inharmonic metallic pipe strike)
        makeBank(4, 0.50, [&](double, double norm, double& p1, double& p2) {
            const double env = std::exp(-norm * 5.5);
            p1 += Dsp::TWO_PI * 487.0 / sr;
            p2 += Dsp::TWO_PI * 1319.0 / sr;
            return static_cast<float>(fastTanh(static_cast<float>((std::sin(p1) * std::sin(p2) * 2.5 + noise() * 0.2))) * env);
        });

        // 5: LASER_8B (Arcade Space Invaders downward zap)
        makeBank(5, 0.24, [&](double, double norm, double& p1, double&) {
            const double f = 2400.0 * std::exp(-norm * 3.2) + 180.0;
            p1 += f / sr; if (p1 >= 1.0) p1 -= 1.0;
            const double sq = (p1 < 0.35) ? 1.0 : -1.0;
            return static_cast<float>(sq * std::exp(-norm * 2.0) * 0.80);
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

    double sampleRate = 44100.0;
    std::array<std::vector<float>, NUM_FACTORY_BANKS> factoryBanks;
    std::array<std::shared_ptr<SampleData>, NUM_CUSTOM_SLOTS> customSlots;
    std::vector<RetiredEntry> retiredSamples; // UI-thread GC only — never touched by audio thread!
    std::atomic<int>  customReadSlot   { 0 };
    std::atomic<int>  audioReadingSlot { -1 };
    std::atomic<bool> hasCustom        { false };
    std::atomic<bool> manualTriggerReq { false };

    const std::vector<float>* activeBuf = nullptr;
    bool   active = false;
    bool   reversePlay = false;
    double playPos = 0.0;
    double playRate = 1.0;
    float  panPos = 0.5f;

    uint64_t eucMask = 0xFFFFULL;
    float gateEnv = 1.0f, gateTarget = 1.0f, gateAlpha = 0.01f;

    float hpAlpha = 0.94f, hp1State = 0.0f, hp1Prev = 0.0f, hp2State = 0.0f, hp2Prev = 0.0f;
    float bpLp = 0.0f, bpBp = 0.0f;
    float outLpAlpha = 0.7f, outLpState = 0.0f;
    float dcAlpha = 0.997f, dcPrev = 0.0f, dcOut = 0.0f;
    float srHold = 0.0f;
    float srPhase = 0.0f;
    float gritRateRatio = 1.0f;
    double endFadeSamples = 661.5;

    float endFadeGain(double distToEnd) const noexcept
    {
        const double x = std::max(0.0, distToEnd) / endFadeSamples;   // 0 at the end, 1 at fade start
        return static_cast<float>(0.5 - 0.5 * std::cos(Dsp::PI * x));
    }
    float attackInc = 1.0f / 66.0f;
    float mainAttackEnv = 1.0f;
    float declickCoeff = 0.985f, declickTail = 0.0f, lastRawSample = 0.0f;
    float cachedGrit = -1.0f, cachedBpG = 0.0f, cachedBpDamp = 0.45f;

    std::array<std::atomic<float>, PREVIEW_POINTS> previewWave {};
    std::atomic<float> playheadNorm { -1.0f };
    std::atomic<bool>  lastGateOpen { true };
    std::atomic<int>   lastStepIdx  { 0 };
    juce::String       customFilePath;
    std::shared_ptr<std::atomic<bool>> alive = std::make_shared<std::atomic<bool>>(true);
};
