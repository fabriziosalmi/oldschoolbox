#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include "VoiceBank.h"
#include "BusLayout.h"
#include "TransportSync.h"

// Routes incoming MIDI messages to VoiceBank (sample-accurate via EventQueue when provided).
struct MidiRouter
{
    static void process(const juce::MidiBuffer& midi, VoiceBank& voices,
                        TransportSync::EventQueue* outQueue = nullptr, int numSamples = 0)
    {
        const int maxOffset = std::max(0, numSamples - 1);
        for (const auto meta : midi)
        {
            const auto msg = meta.getMessage();
            const int  ch  = msg.getChannel();
            const int  pos = std::clamp(meta.samplePosition, 0, maxOffset);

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
