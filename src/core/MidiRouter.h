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
                        Scenes::Snapshot* preFillSnapshot = nullptr)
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
                        const auto c = static_cast<size_t>(n - 36);
                        seq->mute[c].store(!seq->mute[c].load(std::memory_order_relaxed), std::memory_order_release);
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
                        if (cur >= 0)
                        {
                            seq->fillStartBar.store(-1, std::memory_order_release);
                        }
                        else
                        {
                            if (preFillSnapshot != nullptr)
                                Scenes::capture(*preFillSnapshot, *seq);
                            const int64_t cb = seq->currentBar.load(std::memory_order_acquire);
                            seq->fillStartBar.store(std::max<int64_t>(0, cb + 1), std::memory_order_release);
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
                    if (outQueue != nullptr)
                        outQueue->push({ pos, OsbBus::BASS1 + bi, TransportSync::ScheduledEvent::Type::BassNoteOff, 0.0f, 0, false, false });
                    else
                        voices.noteOffBass(bi);
                }
            }
        }
    }
};
