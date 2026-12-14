#pragma once
#include <JuceHeader.h>
#include <array>
#include <cmath>
#include <algorithm>
#include <cstddef>
#include "VoiceBank.h"
#include "PatternPresets.h"
#include "ChannelPatternPresets.h"
#include "Scenes.h"
#include "VisualState.h"
#include "AutoMode.h"
#include "../Sequencer.h"

// Reads AudioPlayHead, advances each channel's sequencer step independently.
//
// Step-firing model: per-channel lookahead. Each block, we compute the scheduled
// PPQ for every step that hasn't yet fired and trigger any whose time has come.
// This supports per-step micro-timing offsets (the step's scheduled time is
// shifted away from its nominal grid position).
//
// Additional handling at bar boundaries: scene switching, FILL trigger, and
// auto-variation. RNG is used for probability gating and humanise.
struct TransportSync
{
    // Sample-accurate scheduled voice event for zero-allocation sub-block splitting
    struct ScheduledEvent
    {
        enum class Type : uint8_t { DrumTrigger, BassTrigger, MidiBassNoteOn, BassNoteOff, ChaosStep, FxOneShot, QntBoundary };
        int   sampleOffset = 0;
        int   ch           = 0;
        Type  type         = Type::DrumTrigger;
        float vel          = 1.0f;
        int   note         = 48;
        bool  slide        = false;
        bool  accent       = false;
    };

    struct EventQueue
    {
        static constexpr int MAX_EVENTS = 256;
        std::array<ScheduledEvent, MAX_EVENTS> events {};
        int count = 0;

        void push(const ScheduledEvent& ev)
        {
            if (count < MAX_EVENTS)
                events[static_cast<std::size_t>(count++)] = ev;
        }

        void sortByOffset()
        {
            // Insertion sort: stable, zero temporary-buffer allocations, fast for small queues.
            for (int i = 1; i < count; ++i)
            {
                const ScheduledEvent key = events[static_cast<std::size_t>(i)];
                int j = i - 1;
                while (j >= 0 && events[static_cast<std::size_t>(j)].sampleOffset > key.sampleOffset)
                {
                    events[static_cast<std::size_t>(j + 1)] = events[static_cast<std::size_t>(j)];
                    --j;
                }
                events[static_cast<std::size_t>(j + 1)] = key;
            }
        }
    };

    static void dispatchEvent(VoiceBank& voices, const ScheduledEvent& ev)
    {
        switch (ev.type)
        {
            case ScheduledEvent::Type::DrumTrigger:
                voices.trigger(ev.ch, ev.vel);
                break;
            case ScheduledEvent::Type::BassTrigger:
                voices.triggerBass303(ev.ch - OsbBus::BASS1, ev.note, ev.vel, ev.slide, ev.accent);
                break;
            case ScheduledEvent::Type::MidiBassNoteOn:
                voices.triggerBass(ev.ch - OsbBus::BASS1, ev.note, ev.vel);
                break;
            case ScheduledEvent::Type::BassNoteOff:
                voices.noteOffBass(ev.ch - OsbBus::BASS1);
                break;
            case ScheduledEvent::Type::ChaosStep:
            case ScheduledEvent::Type::FxOneShot:
            case ScheduledEvent::Type::QntBoundary:
                break; // Handled in PluginProcessor sub-block loop where ChaosSampleBus & SlotOneShotFx live
        }
    }

    static void process(juce::AudioPlayHead* playHead,
                        Sequencer&           seq,
                        VoiceBank&           voices,
                        std::array<int, Sequencer::NUM_CHANNELS>& lastSteps,
                        int64_t&             prevBar,
                        float                swing,
                        Scenes::Snapshot*    scenesArr,
                        const Scenes::Snapshot& preFillSnapshot,
                        uint32_t&            audioRng,
                        juce::MidiBuffer*    outMidi,
                        std::array<int, Sequencer::NUM_CHANNELS>& pendingMidiNotes,
                        VisualState&         visualState,
                        AutoMode*            autoModePtr,   // nullable
                        float                autoMutation,
                        float                autoDrift,
                        bool                 internalPlay = false,
                        double&              internalPpq = dummyInternalPpq(),
                        float                internalBpm = 120.0f,
                        double               sampleRate = 44100.0,
                        int                  numSamples = 0,
                        EventQueue*          deferredEvents = nullptr,
                        const std::array<std::array<ChannelPatternPresets::Slot, ChannelPatternPresets::SLOTS_PER_CH>, Sequencer::NUM_CHANNELS>* quickSlotsPtr = nullptr,
                        void (*onSceneApplied)(void*, int) = nullptr,
                        void*                onSceneCtx = nullptr,
                        juce::SpinLock*      sceneLock = nullptr,
                        int64_t              maxGlobalStepExclusive = -1,
                        bool                 anySamplerSolo = false)
    {
        bool hostPlaying = false;
        double ppq = 0.0;
        bool hasPpq = false;
        bool hostPreRoll = false;

        if (playHead)
        {
            if (const auto pos = playHead->getPosition())
            {
                hostPlaying = pos->getIsPlaying();
                if (hostPlaying)
                {
                    if (const auto ppqOpt = pos->getPpqPosition())
                    {
                        ppq = *ppqOpt;
                        hasPpq = true;
                        hostPreRoll = (ppq < 0.0);
                        internalPpq = ppq < 0.0 ? 0.0 : ppq;
                    }
                }
            }
        }

        const bool usingInternal = !hostPlaying && internalPlay;
        const bool playing = (hostPlaying && hasPpq) || usingInternal;
        seq.isPlaying.store(playing, std::memory_order_release);

        if (!playing)
        {
            for (auto& s : seq.currentSteps)
                s.store(-1, std::memory_order_release);
            lastSteps.fill(-1);
            prevBar = -1;
            internalPpq = 0.0;
            // Allow immediate MIDI/UI scene recall while stopped when quantize is OFF
            if (scenesArr != nullptr && seq.quantizeMode.load(std::memory_order_relaxed) == 0)
            {
                const int qs = seq.queuedScene.load(std::memory_order_acquire);
                if (qs >= 0 && qs < Sequencer::NUM_SCENES)
                {
                    const bool locked = (sceneLock == nullptr) || sceneLock->tryEnter();
                    if (locked)
                    {
                        Scenes::apply(scenesArr[qs], seq);
                        seq.activeScene.store(qs, std::memory_order_release);
                        seq.queuedScene.store(-1, std::memory_order_release);
                        seq.fillStartBar.store(-1, std::memory_order_release);
                        if (autoModePtr != nullptr)
                            autoModePtr->setAnchor(scenesArr[qs]);
                        if (onSceneApplied != nullptr)
                            onSceneApplied(onSceneCtx, qs);
                        seq.pendingParamSceneApply.store(qs, std::memory_order_release);
                        if (sceneLock != nullptr) sceneLock->exit();
                    }
                }
            }
            // Flush any pending MIDI note-offs
            if (outMidi)
                for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
                    if (pendingMidiNotes[idx(ch)] >= 0)
                    {
                        outMidi->addEvent(juce::MidiMessage::noteOff(midiChForChannel(ch),
                                          pendingMidiNotes[idx(ch)]), 0);
                        pendingMidiNotes[idx(ch)] = -1;
                    }
            return;
        }

        const double ppqPerSample = (sampleRate > 0.0)
            ? (static_cast<double>(std::max(20.0f, internalBpm)) / 60.0) / sampleRate
            : 0.0;
        const double blockPpqLen = ppqPerSample * static_cast<double>(std::max(0, numSamples));

        if (usingInternal)
        {
            ppq = internalPpq;
            internalPpq += blockPpqLen;
        }

        // Negative DAW pre-roll count-in: wait until playback actually reaches PPQ >= 0.0
        if (hostPreRoll && (ppq + blockPpqLen) <= 0.0)
            return;

        const double ppqStart = ppq;
        const double ppqEnd   = ppqStart + (blockPpqLen > 0.0 ? blockPpqLen : 1.0e-9);

        const double swingFactor = 0.5 + static_cast<double>(swing) * 0.25;
        constexpr double ppqPerPair = 0.5;
        constexpr double ppqPerStep = 0.25;

        const double clampedPpqStart = std::max(0.0, ppqStart);
        const int64_t exactGlobalStep = static_cast<int64_t>(std::floor(clampedPpqStart / ppqPerStep));
        const int64_t nowPairIdx = static_cast<int64_t>(std::floor(clampedPpqStart / ppqPerPair));
        const int64_t nowGlobalStep = nowPairIdx * 2;  // approx — used only for safety lookahead cap

        // Detect bar crossing across the half-open block [ppqStart, ppqEnd) so mid-buffer bar lines
        // apply queued scenes, mutes, FILL and AutoMode BEFORE Beat 1 fires in this same buffer.
        const int64_t endBar = static_cast<int64_t>(std::floor(std::max(0.0, ppqEnd - 1.0e-9) / 4.0));
        const int64_t currentBar = endBar;
        seq.currentBar.store(currentBar, std::memory_order_release);

        // Quantized DJ performance boundary check (0=OFF immediate, 1=1/4 beat, 2=1B bar, 3=1/2B half-bar).
        // Half-open interval [ppqStart, ppqEnd) matches per-step scheduling (scheduledPpq < ppqEnd),
        // so queued mutes/scenes apply right before the boundary step fires without ever missing a beat.
        const int qntMode = seq.quantizeMode.load(std::memory_order_relaxed);
        const auto crossesDivision = [clampedPpqStart, ppqEnd](double divPpq) noexcept {
            return std::ceil(clampedPpqStart / divPpq) < (ppqEnd / divPpq);
        };
        const bool isBarBoundary     = (currentBar != prevBar);
        const bool isHalfBarBoundary = (qntMode == 3) && crossesDivision(2.0);
        const bool isBeatBoundary    = (qntMode == 1) && crossesDivision(1.0);
        const bool qntTrigger = (qntMode == 0)
                                || (qntMode == 1 && (isBarBoundary || isBeatBoundary))
                                || (qntMode == 2 && isBarBoundary)
                                || (qntMode == 3 && (isBarBoundary || isHalfBarBoundary));

        bool sceneSwitchedThisBlock = false;
        if (qntTrigger)
        {
            if (deferredEvents != nullptr)
            {
                int qntOff = 0;
                if (qntMode > 0 && ppqPerSample > 0.0 && numSamples > 1)
                {
                    const double divPpq = (qntMode == 1) ? 1.0 : ((qntMode == 3) ? 2.0 : 4.0);
                    const double boundPpq = std::ceil(clampedPpqStart / divPpq) * divPpq;
                    if (boundPpq >= ppqStart && boundPpq < ppqEnd)
                        qntOff = std::clamp(static_cast<int>(std::llround((boundPpq - ppqStart) / ppqPerSample)), 0, numSamples - 1);
                }
                deferredEvents->push({ qntOff, 0, ScheduledEvent::Type::QntBoundary, 0.0f, 0, false, false });
            }
            else
            {
                seq.qntBoundaryPulse.store(true, std::memory_order_release);
            }
            // Quantized MUTE toggles (zero mid-kick cuts!)
            const uint8_t mMask = seq.queuedMuteMask.exchange(0, std::memory_order_acq_rel);
            if (mMask != 0)
            {
                for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
                {
                    if ((mMask & (1u << ch)) != 0)
                    {
                        const bool cur = seq.mute[idx(ch)].load(std::memory_order_relaxed);
                        seq.mute[idx(ch)].store(!cur, std::memory_order_release);
                    }
                }
            }

            // Quantized absolute Mute Group (e.g. NO KICK, DRUMS ONLY, ACID ONLY, ALL ON)
            if (seq.hasQueuedMuteState.exchange(false, std::memory_order_acq_rel))
            {
                const uint8_t absMask = seq.queuedMuteStateMask.load(std::memory_order_acquire);
                for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
                    seq.mute[idx(ch)].store((absMask & (1u << ch)) != 0, std::memory_order_release);
            }

            // Quantized Quick-Jam Slot switches & Scene switches (try-locked so audio thread never blocks)
            const bool haveSceneLock = (sceneLock == nullptr) || sceneLock->tryEnter();
            if (haveSceneLock)
            {
                if (quickSlotsPtr != nullptr)
                {
                    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
                    {
                        const int8_t slotIdx = seq.queuedQuickSlot[idx(ch)].exchange(-1, std::memory_order_acq_rel);
                        if (slotIdx >= 0 && slotIdx < ChannelPatternPresets::SLOTS_PER_CH)
                        {
                            ChannelPatternPresets::apply((*quickSlotsPtr)[idx(ch)][static_cast<size_t>(slotIdx)], seq, ch);
                            seq.appliedQuickSlot[idx(ch)].store(slotIdx, std::memory_order_release);
                        }
                    }
                }

                // Quantized Scene switch OR Snap-Back / Panic Reload (REVERT)
                const bool doRevert = seq.revertQueued.exchange(false, std::memory_order_acq_rel);
                int qs = seq.queuedScene.load(std::memory_order_acquire);
                if (doRevert && qs < 0)
                    qs = seq.activeScene.load(std::memory_order_acquire);

                if (qs >= 0 && qs < Sequencer::NUM_SCENES && scenesArr != nullptr)
                {
                    Scenes::apply(scenesArr[qs], seq);
                    seq.activeScene.store(qs, std::memory_order_release);
                    seq.queuedScene.store(-1, std::memory_order_release);
                    // Cancel any active/pending FILL so postFillBar never overwrites the newly applied scene
                    seq.fillStartBar.store(-1, std::memory_order_release);
                    if (autoModePtr != nullptr)
                        autoModePtr->setAnchor(scenesArr[qs]);
                    if (onSceneApplied != nullptr)
                        onSceneApplied(onSceneCtx, qs);
                    seq.pendingParamSceneApply.store(qs, std::memory_order_release);
                    sceneSwitchedThisBlock = true;
                }
                if (sceneLock != nullptr) sceneLock->exit();
            }
        }

        // ── Bar boundary work ──
        if (isBarBoundary)
        {
            prevBar = currentBar;
            visualState.onBar();

            const int64_t fb = seq.fillStartBar.load(std::memory_order_acquire);
            const bool inFillBar   = !sceneSwitchedThisBlock && (fb >= 0 && currentBar == fb);
            const bool postFillBar = !sceneSwitchedThisBlock && (fb >= 0 && currentBar == fb + 1);
            const bool fillStale   = (fb >= 0 && currentBar > fb + 1);

            if (inFillBar)
            {
                // Dynamic 4-variant 1-bar fill that respects muted channels
                static constexpr uint64_t kFillSnare[4] = { 0xFF55u, 0xF5F0u, 0xFFFFu, 0xD5AAu };
                static constexpr uint64_t kFillKick[4]  = { 0x0011u, 0x1011u, 0x0001u, 0x0111u };
                static constexpr uint64_t kFillPerc[4]  = { 0xAAA0u, 0xF0F0u, 0x5555u, 0xCC0Cu };
                const int variant = static_cast<int>(currentBar & 3);
                for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
                {
                    if (seq.mute[idx(ch)].load(std::memory_order_relaxed))
                        continue;
                    if (ch == OsbBus::KICK)       seq.setPattern(ch, kFillKick[variant]);
                    else if (ch == OsbBus::SNARE) seq.setPattern(ch, kFillSnare[variant]);
                    else if (ch == OsbBus::PERC1) seq.setPattern(ch, kFillPerc[variant]);
                    else                          seq.setPattern(ch, PatternPresets::PATTERNS[3][ch]);
                }
            }
            else if (postFillBar)
            {
                const bool haveLock = (sceneLock == nullptr) || sceneLock->tryEnter();
                if (haveLock)
                {
                    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
                        if (!seq.autoVar[idx(ch)].load(std::memory_order_relaxed))
                            seq.setPattern(ch, preFillSnapshot.patterns[ch]);
                    if (sceneLock != nullptr) sceneLock->exit();
                    seq.fillRestorePending.store(false, std::memory_order_release);
                    seq.fillStartBar.store(-1, std::memory_order_release);
                }
                else
                {
                    // Spinlock contended: keep restore pending for next audio block
                    seq.fillRestorePending.store(true, std::memory_order_release);
                }
                applyAutoVariations(seq, currentBar);
            }
            else
            {
                if (fillStale)
                    seq.fillStartBar.store(-1, std::memory_order_release);
                applyAutoVariations(seq, currentBar);
            }

            // AUTO mode mutation — runs after auto-variation, mutates the
            // current state stochastically around the captured anchor.
            // Skip on fill bar or scene switch bar so the new scene/fill plays cleanly.
            if (autoModePtr && !inFillBar && !sceneSwitchedThisBlock)
            {
                const float energy = visualState.sustainedIntensity.load(std::memory_order_relaxed);
                autoModePtr->evolve(seq, autoMutation, autoDrift, energy, audioRng, currentBar);
            }
        }

        // Retry deferred preFillSnapshot restore if spinlock was previously contended
        if (seq.fillRestorePending.load(std::memory_order_acquire))
        {
            const bool haveLock = (sceneLock == nullptr) || sceneLock->tryEnter();
            if (haveLock)
            {
                for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
                    if (!seq.autoVar[idx(ch)].load(std::memory_order_relaxed))
                        seq.setPattern(ch, preFillSnapshot.patterns[ch]);
                if (sceneLock != nullptr) sceneLock->exit();
                seq.fillRestorePending.store(false, std::memory_order_release);
                seq.fillStartBar.store(-1, std::memory_order_release);
            }
        }

        // ── Sampler A/B master clock (half-open nominal PPQ partition, decoupled from Kick micro-timing) ──
        if (deferredEvents != nullptr && ppqEnd > ppqStart)
        {
            const int64_t gStart = std::max<int64_t>(0, static_cast<int64_t>(std::floor(ppqStart / ppqPerStep)) - 1);
            int chaosFires = 0;
            for (int64_t gC = gStart; chaosFires < 8; ++gC)
            {
                if (maxGlobalStepExclusive >= 0 && gC >= maxGlobalStepExclusive) break;
                const int64_t pIdxC = gC >> 1;
                const bool    isOddC = (gC & 1) != 0;
                const double nomPpqC = static_cast<double>(pIdxC) * ppqPerPair
                                     + (isOddC ? swingFactor * ppqPerPair : 0.0);
                if (nomPpqC >= ppqEnd) break;
                if (nomPpqC >= ppqStart)
                {
                    const int chaosOffset = (ppqPerSample > 0.0 && numSamples > 1)
                        ? std::clamp(static_cast<int>(std::llround((nomPpqC - ppqStart) / ppqPerSample)),
                                     0, numSamples - 1)
                        : 0;
                    deferredEvents->push({ chaosOffset, 0, ScheduledEvent::Type::ChaosStep,
                                           0.0f, static_cast<int>(gC & 15), false, false });
                    ++chaosFires;
                }
            }
        }

        // ── Per-channel step lookahead & fire ──
        for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
        {
            const int len = seq.getPatternLength(ch);

            const bool chAudible = seq.isChannelAudible(ch, anySamplerSolo);

            // Safety: catch even short 2..8 step DAW loop jumps backwards while permitting -50% micro-timing
            if (lastSteps[idx(ch)] > exactGlobalStep + 1 || lastSteps[idx(ch)] < exactGlobalStep - 64)
            {
                if (lastSteps[idx(ch)] >= 0)
                {
                    // Loop jump / seek: flush active MIDI note and release bass gate cleanly
                    if (outMidi && pendingMidiNotes[idx(ch)] >= 0)
                    {
                        outMidi->addEvent(juce::MidiMessage::noteOff(midiChForChannel(ch),
                                          pendingMidiNotes[idx(ch)]), 0);
                        pendingMidiNotes[idx(ch)] = -1;
                    }
                    if (ch >= OsbBus::BASS1)
                    {
                        if (deferredEvents != nullptr)
                            deferredEvents->push({ 0, ch, ScheduledEvent::Type::BassNoteOff, 0.0f, 0, false, false });
                        else if (voices.isActive(ch))
                            voices.noteOffBass(ch - OsbBus::BASS1);
                    }
                }
                lastSteps[idx(ch)] = static_cast<int>(exactGlobalStep) - 1;
            }

            // If channel became muted/unsoloed mid-note, close any hanging outgoing MIDI note immediately
            if (!chAudible && outMidi && pendingMidiNotes[idx(ch)] >= 0)
            {
                outMidi->addEvent(juce::MidiMessage::noteOff(midiChForChannel(ch),
                                  pendingMidiNotes[idx(ch)]), 0);
                pendingMidiNotes[idx(ch)] = -1;
            }

            const int64_t prevStepBeforeBlock = static_cast<int64_t>(lastSteps[idx(ch)]);

            // Fire any due steps
            int firesThisBlock = 0;
            while (firesThisBlock < 8)  // safety: at most 8 steps per block per channel
            {
                const int64_t G = static_cast<int64_t>(lastSteps[idx(ch)]) + 1;
                if (maxGlobalStepExclusive >= 0 && G >= maxGlobalStepExclusive) break;
                const int64_t pIdx = G >> 1;
                const bool    isOdd = (G & 1) != 0;
                const double nominalPpq = static_cast<double>(pIdx) * ppqPerPair
                                        + (isOdd ? swingFactor * ppqPerPair : 0.0);

                const int localStep = static_cast<int>(((G % len) + len) % len);
                const int8_t mt = seq.getMicroTiming(ch, localStep);
                // mt is -50..+50 % of step width → ±0.125 PPQ
                const double scheduledPpq = nominalPpq + (static_cast<double>(mt) / 100.0) * ppqPerStep;

                // Stop if step not yet due within this audio block, OR if we'd be firing too far ahead
                if (scheduledPpq >= ppqEnd) break;
                if (G > nowGlobalStep + 4) break;

                // Compute exact sample offset within the current buffer for sample-accurate MIDI out
                const int sampleOffset = (ppqPerSample > 0.0 && numSamples > 1)
                    ? std::clamp(static_cast<int>(std::llround((scheduledPpq - ppqStart) / ppqPerSample)),
                                 0, numSamples - 1)
                    : 0;

                // Fire step G
                lastSteps[idx(ch)] = static_cast<int>(G);
                seq.currentSteps[idx(ch)].store(localStep, std::memory_order_release);
                ++firesThisBlock;

                // Sample-accurate Elektron-style One-Shot FX Step-Lock trigger
                if (deferredEvents != nullptr && seq.getFxLock(ch, localStep))
                    deferredEvents->push({ sampleOffset, ch, ScheduledEvent::Type::FxOneShot,
                                           1.0f, localStep, false, false });

                const bool fillHoldActive = seq.fillHeld.load(std::memory_order_relaxed);
                const int  rollMode       = seq.fillRollMode.load(std::memory_order_relaxed);
                const bool isRollCh       = (ch == OsbBus::SNARE || ch == OsbBus::PERC1)
                                            && !seq.mute[idx(ch)].load(std::memory_order_relaxed);
                const bool rollOverride   = fillHoldActive && isRollCh
                                            && ((rollMode == 1) ? ((localStep & 1) == 0) : true);
                const bool on = rollOverride || seq.getStep(ch, localStep);
                if (on)
                {
                    // ── Probability gate ──
                    const uint8_t prob = rollOverride ? 100 : seq.getProbability(ch, localStep);
                    bool fire = (prob >= 100);
                    if (!fire)
                    {
                        audioRng = nextRng(audioRng);
                        fire = (audioRng % 100u) < prob;
                    }

                    if (fire)
                    {
                        float vel = rollOverride
                            ? (0.45f + 0.52f * (static_cast<float>(localStep & 15) / 15.0f))
                            : (seq.getVelocity(ch, localStep) / 127.0f);

                        // ── Humanise: ±15% velocity ──
                        if (seq.humanize[idx(ch)].load(std::memory_order_relaxed))
                        {
                            audioRng = nextRng(audioRng);
                            const int delta = static_cast<int>(audioRng % 31u) - 15;
                            vel *= 1.0f + static_cast<float>(delta) * 0.01f;
                            vel = std::clamp(vel, 0.05f, 1.0f);
                        }

                        int midiNote = -1;
                        if (ch >= OsbBus::BASS1)
                        {
                            const int bi = ch - OsbBus::BASS1;
                            const bool slide = seq.getBassSlide(bi, localStep);
                            const bool accent = seq.getBassAccent(bi, localStep);
                            int note = 48 + seq.getBassNoteOffset(bi, localStep);
                            if (seq.getBassOctUp(bi, localStep))    note += 12;
                            if (seq.getBassOctDown(bi, localStep))  note -= 12;
                            if (accent)
                                vel = std::min(1.0f, vel + 0.35f);
                            if (deferredEvents != nullptr)
                                deferredEvents->push({ sampleOffset, ch, ScheduledEvent::Type::BassTrigger, vel, note, slide, accent });
                            else
                                voices.triggerBass303(bi, note, vel, slide, accent);
                            midiNote = note;
                        }
                        else
                        {
                            if (deferredEvents != nullptr)
                                deferredEvents->push({ sampleOffset, ch, ScheduledEvent::Type::DrumTrigger, vel, 0, false, false });
                            else
                                voices.trigger(ch, vel);
                            midiNote = midiNoteForDrum(ch);
                        }

                        // Visual feedback
                        visualState.noteFire(ch, vel);

                        // ── MIDI out (sample-accurate offset within block, respects Mute/Solo & 303 Slide legato) ──
                        if (outMidi && midiNote >= 0 && chAudible)
                        {
                            const int midiCh = midiChForChannel(ch);
                            const int prevNote = pendingMidiNotes[idx(ch)];
                            const uint8_t vMidi = static_cast<uint8_t>(
                                std::clamp(static_cast<int>(vel * 127.0f), 1, 127));
                            bool legatoOverlap = false;
                            if (ch >= OsbBus::BASS1 && prevNote >= 0 && prevNote != midiNote)
                            {
                                const int bi = ch - OsbBus::BASS1;
                                const int prevLocal = (localStep == 0) ? (len - 1) : (localStep - 1);
                                legatoOverlap = seq.getBassSlide(bi, prevLocal);
                            }
                            if (legatoOverlap)
                            {
                                // 303 Slide legato: overlap new NoteOn BEFORE closing previous pitch
                                outMidi->addEvent(juce::MidiMessage::noteOn(midiCh, midiNote, vMidi), sampleOffset);
                                outMidi->addEvent(juce::MidiMessage::noteOff(midiCh, prevNote), sampleOffset);
                            }
                            else
                            {
                                if (prevNote >= 0)
                                    outMidi->addEvent(juce::MidiMessage::noteOff(midiCh, prevNote), sampleOffset);
                                outMidi->addEvent(juce::MidiMessage::noteOn(midiCh, midiNote, vMidi), sampleOffset);
                            }
                            pendingMidiNotes[idx(ch)] = midiNote;
                        }
                    }
                    else if (ch < OsbBus::BASS1 && outMidi && pendingMidiNotes[idx(ch)] >= 0)
                    {
                        outMidi->addEvent(juce::MidiMessage::noteOff(midiChForChannel(ch),
                                          pendingMidiNotes[idx(ch)]), sampleOffset);
                        pendingMidiNotes[idx(ch)] = -1;
                    }
                }
                else if (ch >= OsbBus::BASS1)
                {
                    const int bi = ch - OsbBus::BASS1;
                    const int prevLocal = (localStep == 0) ? (len - 1) : (localStep - 1);
                    if (!seq.getBassSlide(bi, prevLocal))
                    {
                        if (deferredEvents != nullptr)
                            deferredEvents->push({ sampleOffset, ch, ScheduledEvent::Type::BassNoteOff, 0.0f, 0, false, false });
                        else if (voices.isActive(ch))
                            voices.noteOffBass(bi);

                        // Anti-Stuck-Notes: emit sample-accurate MIDI NoteOff on non-slid bass off-steps
                        if (outMidi && pendingMidiNotes[idx(ch)] >= 0)
                        {
                            outMidi->addEvent(juce::MidiMessage::noteOff(midiChForChannel(ch),
                                              pendingMidiNotes[idx(ch)]), sampleOffset);
                            pendingMidiNotes[idx(ch)] = -1;
                        }
                    }
                }
                else if (outMidi && pendingMidiNotes[idx(ch)] >= 0)
                {
                    // Close drum note cleanly on off-step so external samplers/DAWs never see hanging notes
                    outMidi->addEvent(juce::MidiMessage::noteOff(midiChForChannel(ch),
                                      pendingMidiNotes[idx(ch)]), sampleOffset);
                    pendingMidiNotes[idx(ch)] = -1;
                }
            }
            // Cross-block 1/32 Stutter Roll (rollMode == 3): fires half-step (+0.125 PPQ) hits
            // at exact sample offset across ANY DAW buffer size (32..16384 samples).
            if (deferredEvents != nullptr && ppqPerSample > 0.0 && ppqEnd > ppqStart
                && seq.fillHeld.load(std::memory_order_relaxed)
                && seq.fillRollMode.load(std::memory_order_relaxed) == 3
                && (ch == OsbBus::SNARE || ch == OsbBus::PERC1)
                && !seq.mute[idx(ch)].load(std::memory_order_relaxed))
            {
                const int64_t gMin = std::max<int64_t>(0, prevStepBeforeBlock);
                const int64_t gMax = static_cast<int64_t>(lastSteps[idx(ch)]);
                for (int64_t gSub = gMin; gSub <= gMax; ++gSub)
                {
                    if (maxGlobalStepExclusive >= 0 && gSub >= maxGlobalStepExclusive) break;
                    const int64_t pIdxS = gSub >> 1;
                    const bool    isOddS = (gSub & 1) != 0;
                    const double nomPpqS = static_cast<double>(pIdxS) * ppqPerPair
                                         + (isOddS ? swingFactor * ppqPerPair : 0.0);
                    const double halfPpq = nomPpqS + 0.125;
                    if (halfPpq >= ppqStart && halfPpq < ppqEnd)
                    {
                        const int subOff = (numSamples > 1)
                            ? std::clamp(static_cast<int>(std::llround((halfPpq - ppqStart) / ppqPerSample)), 0, numSamples - 1)
                            : 0;
                        const int locS = static_cast<int>(((gSub % len) + len) % len);
                        const float subVel = std::min(1.0f, (0.45f + 0.52f * (static_cast<float>(locS & 15) / 15.0f)) * 0.92f);
                        deferredEvents->push({ subOff, ch, ScheduledEvent::Type::DrumTrigger, subVel, 0, false, false });
                        if (outMidi && chAudible)
                        {
                            const int midiCh = midiChForChannel(ch);
                            const int dNote = midiNoteForDrum(ch);
                            if (dNote >= 0)
                            {
                                if (pendingMidiNotes[idx(ch)] >= 0)
                                    outMidi->addEvent(juce::MidiMessage::noteOff(midiCh, pendingMidiNotes[idx(ch)]), subOff);
                                const uint8_t vMidi = static_cast<uint8_t>(std::clamp(static_cast<int>(subVel * 127.0f), 1, 127));
                                outMidi->addEvent(juce::MidiMessage::noteOn(midiCh, dNote, vMidi), subOff);
                                pendingMidiNotes[idx(ch)] = dNote;
                            }
                        }
                    }
                }
            }
        }
        if (deferredEvents != nullptr)
            deferredEvents->sortByOffset();
    }

private:
    static double& dummyInternalPpq() { static double d = 0.0; return d; }
    static std::size_t idx(int i) { return static_cast<std::size_t>(i); }

    static uint32_t nextRng(uint32_t r)
    {
        r ^= r << 13; r ^= r >> 17; r ^= r << 5;
        return r;
    }

    // MIDI mapping: drum channels use channel 10 (GM standard drums) with
    // their canonical notes; bass channels use channels 1 and 2 with their pitch.
    static int midiChForChannel(int ch)
    {
        return (ch >= OsbBus::BASS1) ? (MidiMap::BASS1_CH + (ch - OsbBus::BASS1)) : 10;
    }

    static int midiNoteForDrum(int ch)
    {
        switch (ch)
        {
            case OsbBus::KICK:  return MidiMap::KICK;
            case OsbBus::SNARE: return MidiMap::SNARE;
            case OsbBus::HAT:   return MidiMap::HAT;
            case OsbBus::TOM:   return MidiMap::TOM;
            case OsbBus::PERC1: return MidiMap::PERC1;
            case OsbBus::PERC2: return MidiMap::PERC2;
            default:            return -1;
        }
    }

    static void applyAutoVariations(Sequencer& seq, int64_t bar)
    {
        const int barIn64 = static_cast<int>(bar % 64);
        const int barIn16 = static_cast<int>(bar % 16);
        const int barIn4  = static_cast<int>(bar % 4);
        const int variation = PatternPresets::variationForBar(barIn64);

        for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
        {
            if (!seq.autoVar[idx(ch)].load(std::memory_order_acquire))
                continue;

            switch (ch)
            {
                case OsbBus::KICK:
                    if (barIn16 == 15)
                        seq.setPattern(ch, PatternPresets::PATTERNS[3][ch]);
                    else if (barIn4 == 3 && barIn16 >= 12)
                        seq.setPattern(ch, PatternPresets::PATTERNS[1][ch]);
                    else
                        seq.setPattern(ch, PatternPresets::PATTERNS[variation][ch]);
                    break;
                case OsbBus::SNARE:
                    if (barIn16 == 15)
                        seq.setPattern(ch, PatternPresets::PATTERNS[3][ch]);
                    else if (barIn4 == 3)
                        seq.setPattern(ch, PatternPresets::PATTERNS[1][ch]);
                    else
                        seq.setPattern(ch, PatternPresets::PATTERNS[variation][ch]);
                    break;
                case OsbBus::HAT:
                    seq.setPattern(ch, barIn4 < 2 ? PatternPresets::PATTERNS[variation][ch]
                                                  : PatternPresets::PATTERNS[1][ch]);
                    break;
                case OsbBus::TOM:
                case OsbBus::PERC1:
                case OsbBus::PERC2:
                    seq.setPattern(ch, barIn16 >= 14 ? PatternPresets::PATTERNS[3][ch]
                                                    : PatternPresets::PATTERNS[variation][ch]);
                    break;
                case OsbBus::BASS1:
                    seq.setPattern(ch, barIn16 == 15 ? PatternPresets::PATTERNS[3][ch]
                                                    : PatternPresets::PATTERNS[variation][ch]);
                    break;
                case OsbBus::BASS2:
                    seq.setPattern(ch, barIn16 >= 14 ? PatternPresets::PATTERNS[3][ch]
                                                    : PatternPresets::PATTERNS[variation][ch]);
                    break;
                default:
                    seq.setPattern(ch, PatternPresets::PATTERNS[variation][ch]);
                    break;
            }
        }
    }
};
