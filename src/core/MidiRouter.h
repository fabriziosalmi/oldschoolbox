#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include "VoiceBank.h"
#include "BusLayout.h"
#include "TransportSync.h"
#include "Scenes.h"
#include "../Sequencer.h"
#include <atomic>

// Routes incoming MIDI messages to VoiceBank (sample-accurate via EventQueue when provided).
// Channel 16 acts as a lock-free Performance Control channel (Mute/Solo/Scene/Fill/Play).
struct MidiRouter
{
    static constexpr int CONTROL_CH = 16;

    static void process(const juce::MidiBuffer& midi, VoiceBank& voices,
                        TransportSync::EventQueue* outQueue = nullptr, int numSamples = 0,
                        Sequencer* seq = nullptr, std::atomic<bool>* internalPlay = nullptr,
                        Scenes::Snapshot* preFillSnapshot = nullptr,
                        juce::SpinLock* sceneLock = nullptr,
                        std::array<int, 2>* heldBassNotes = nullptr)
    {
        const int maxOffset = std::max(0, numSamples - 1);
        for (const auto meta : midi)
        {
            const auto msg = meta.getMessage();
            const int  ch  = msg.getChannel();
            const int  pos = std::clamp(meta.samplePosition, 0, maxOffset);

            // Channel 16: Performance pad/control surface (does not trigger audio voices)
            if (ch == CONTROL_CH)
            {
                if (msg.isNoteOn(false) && seq != nullptr)
                {
                    const int n = msg.getNoteNumber();
                    if (n >= 36 && n <= 43)
                    {
                        const int c = n - 36;
                        if (seq->isPlaying.load(std::memory_order_relaxed)
                            && seq->quantizeMode.load(std::memory_order_relaxed) > 0)
                            seq->queuedMuteMask.fetch_xor(static_cast<uint8_t>(1u << c), std::memory_order_acq_rel);
                        else
                        {
                            const auto ci = static_cast<size_t>(c);
                            seq->mute[ci].store(!seq->mute[ci].load(std::memory_order_relaxed), std::memory_order_release);
                        }
                    }
                    else if (n >= 44 && n <= 51)
                    {
                        const auto c = static_cast<size_t>(n - 44);
                        seq->solo[c].store(!seq->solo[c].load(std::memory_order_relaxed), std::memory_order_release);
                    }
                    else if (n >= 52 && n <= 55)
                    {
                        seq->queuedScene.store(n - 52, std::memory_order_release);
                    }
                    else if (n == 56)
                    {
                        const int64_t cur = seq->fillStartBar.load(std::memory_order_relaxed);
                        const int64_t cb  = seq->currentBar.load(std::memory_order_acquire);
                        if (cur >= 0)
                        {
                            // Cancelling an active fill mid-bar restores preFillSnapshot patterns immediately
                            if (cur == cb && preFillSnapshot != nullptr)
                            {
                                const bool locked = (sceneLock == nullptr) || sceneLock->tryEnter();
                                if (locked)
                                {
                                    for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
                                        if (!seq->autoVar[static_cast<size_t>(c)].load(std::memory_order_relaxed))
                                            seq->setPattern(c, preFillSnapshot->patterns[c]);
                                    if (sceneLock != nullptr) sceneLock->exit();
                                    seq->fillRestorePending.store(false, std::memory_order_release);
                                    seq->fillStartBar.store(-1, std::memory_order_release);
                                }
                                else
                                {
                                    // Lock contended (e.g. DAW state save): defer restore to next audio block
                                    seq->fillRestorePending.store(true, std::memory_order_release);
                                }
                            }
                            else
                            {
                                seq->fillStartBar.store(-1, std::memory_order_release);
                            }
                        }
                        else
                        {
                            if (preFillSnapshot != nullptr)
                            {
                                const bool locked = (sceneLock == nullptr) || sceneLock->tryEnter();
                                if (locked)
                                {
                                    Scenes::capture(*preFillSnapshot, *seq);
                                    if (sceneLock != nullptr) sceneLock->exit();
                                    seq->fillRestorePending.store(false, std::memory_order_release);
                                    seq->fillStartBar.store(std::max<int64_t>(0, cb + 1), std::memory_order_release);
                                }
                            }
                            else
                            {
                                seq->fillStartBar.store(std::max<int64_t>(0, cb + 1), std::memory_order_release);
                            }
                        }
                    }
                    else if (n == 57 && internalPlay != nullptr)
                    {
                        internalPlay->store(!internalPlay->load(std::memory_order_relaxed), std::memory_order_release);
                    }
                }
                else if (msg.isController() && seq != nullptr)
                {
                    const int cc  = msg.getControllerNumber();
                    const int val = msg.getControllerValue();
                    // Gridlock quantized 8-channel absolute mute mask:
                    // CC 110 = low nibble (ch 0..3), CC 111 = high nibble (ch 4..7), bit=1 means muted.
                    if (cc == 110 || cc == 111)
                    {
                        uint8_t mask = 0;
                        if (seq->hasQueuedMuteState.load(std::memory_order_acquire))
                        {
                            mask = seq->queuedMuteStateMask.load(std::memory_order_acquire);
                        }
                        else
                        {
                            for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
                                if (seq->mute[static_cast<size_t>(c)].load(std::memory_order_relaxed))
                                    mask |= static_cast<uint8_t>(1u << c);
                        }
                        const uint8_t nib = static_cast<uint8_t>(val & 0x0F);
                        if (cc == 110)
                            mask = static_cast<uint8_t>((mask & 0xF0u) | nib);
                        else
                            mask = static_cast<uint8_t>((mask & 0x0Fu) | (static_cast<unsigned>(nib) << 4));
                        seq->queueMuteGroup(mask);
                    }
                    // CC 112 = Gridlock quantization division (0=OFF, 1=1/4B, 2=1B, 3=1/2B)
                    else if (cc == 112 && val >= 0 && val <= 3)
                    {
                        seq->quantizeMode.store(val, std::memory_order_release);
                    }
                }
                continue;
            }

            if (msg.isNoteOn(false))
            {
                const int   note = msg.getNoteNumber();
                const float vel  = msg.getFloatVelocity();

                // Drum notes: any channel except dedicated bass channels
                if (ch != MidiMap::BASS1_CH && ch != MidiMap::BASS2_CH)
                {
                    int bus = -1;
                    switch (note)
                    {
                        case MidiMap::KICK:  bus = OsbBus::KICK;  break;
                        case MidiMap::SNARE: bus = OsbBus::SNARE; break;
                        case MidiMap::HAT:   bus = OsbBus::HAT;   break;
                        case MidiMap::TOM:   bus = OsbBus::TOM;   break;
                        case MidiMap::PERC1: bus = OsbBus::PERC1; break;
                        case MidiMap::PERC2: bus = OsbBus::PERC2; break;
                        default: break;
                    }
                    if (bus >= 0)
                    {
                        if (outQueue != nullptr)
                            outQueue->push({ pos, bus, TransportSync::ScheduledEvent::Type::DrumTrigger, vel, note, false, false });
                        else
                            voices.trigger(bus, vel);
                    }
                }

                if (ch == MidiMap::BASS1_CH || ch == MidiMap::BASS2_CH)
                {
                    const int bi = (ch == MidiMap::BASS1_CH) ? 0 : 1;
                    if (heldBassNotes != nullptr)
                        (*heldBassNotes)[static_cast<size_t>(bi)] = note;
                    if (outQueue != nullptr)
                        outQueue->push({ pos, OsbBus::BASS1 + bi, TransportSync::ScheduledEvent::Type::MidiBassNoteOn, vel, note, false, false });
                    else
                        voices.triggerBass(bi, note, vel);
                }
            }

            if (msg.isNoteOff())
            {
                if (ch == MidiMap::BASS1_CH || ch == MidiMap::BASS2_CH)
                {
                    const int bi = (ch == MidiMap::BASS1_CH) ? 0 : 1;
                    const int note = msg.getNoteNumber();
                    // Legato safety: ignore stale note-off from an earlier note when a newer note is held
                    if (heldBassNotes != nullptr)
                    {
                        const int curHeld = (*heldBassNotes)[static_cast<size_t>(bi)];
                        if (curHeld >= 0 && curHeld != note)
                            continue;
                        (*heldBassNotes)[static_cast<size_t>(bi)] = -1;
                    }
                    if (outQueue != nullptr)
                        outQueue->push({ pos, OsbBus::BASS1 + bi, TransportSync::ScheduledEvent::Type::BassNoteOff, 0.0f, 0, false, false });
                    else
                        voices.noteOffBass(bi);
                }
            }
        }
    }
};
