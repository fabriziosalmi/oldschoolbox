#pragma once
#include "MidiLearn.h"
#include "ParamIds.h"
#include <array>
#include <vector>

// Built-in hardware controller CC presets for 1-click mapping into MidiLearnManager.
struct MidiControllerPresets
{
    struct Entry
    {
        int cc;
        const char* paramId;
    };

    enum class PresetId
    {
        Generic16 = 1,
        LaunchControlXL = 2,
        AkaiMidiMix = 3,
        CompactLive303 = 4
    };

    static void apply(MidiLearnManager& mgr, PresetId preset)
    {
        juce::String serialized;
        auto addEntries = [&](const Entry* list, size_t count)
        {
            for (size_t i = 0; i < count; ++i)
            {
                if (serialized.isNotEmpty()) serialized << ",";
                serialized << list[i].cc << ":" << list[i].paramId;
            }
        };

        switch (preset)
        {
            case PresetId::Generic16:
            {
                static constexpr Entry kEntries[] = {
                    // Volumes ch 1..8 (CC 102..109)
                    { 102, "vol_0" }, { 103, "vol_1" }, { 104, "vol_2" }, { 105, "vol_3" },
                    { 106, "vol_4" }, { 107, "vol_5" }, { 108, "vol_6" }, { 109, "vol_7" },
                    // Drums & 303s (CC 14..37)
                    { 14, ParamId::KICK_TUNE },     { 15, ParamId::KICK_DECAY },
                    { 16, ParamId::KICK_PUNCH },    { 17, ParamId::KICK_DRIVE },
                    { 18, ParamId::KICK_PITCHENV }, { 19, ParamId::KICK_SUB },
                    { 20, ParamId::SNARE_TUNE },    { 21, ParamId::SNARE_SNAP },
                    { 22, ParamId::BASS1_CUTOFF },  { 23, ParamId::BASS1_RESO },
                    { 24, ParamId::BASS1_ENVMOD },  { 25, ParamId::BASS1_DECAY },
                    { 26, ParamId::BASS1_ACCENT },  { 27, ParamId::BASS2_CUTOFF },
                    { 28, ParamId::BASS2_RESO },    { 29, ParamId::BASS2_ENVMOD },
                    { 30, ParamId::BASS2_DECAY },   { 31, ParamId::BASS2_ACCENT },
                    // Master & FX (CC 40..47)
                    { 40, ParamId::MASTER_DRIVE },  { 41, ParamId::COMP_AMOUNT },
                    { 42, ParamId::DJ_FILTER },     { 43, ParamId::DELAY_MIX },
                    { 44, ParamId::DELAY_FB },      { 45, ParamId::REVERB_MIX },
                    { 46, ParamId::REVERB_SIZE },   { 47, ParamId::MASTER_VOL }
                };
                addEntries(kEntries, std::size(kEntries));
                break;
            }
            case PresetId::LaunchControlXL:
            {
                static constexpr Entry kEntries[] = {
                    // Faders 1..8 (Factory Template 1: CC 77..84)
                    { 77, "vol_0" }, { 78, "vol_1" }, { 79, "vol_2" }, { 80, "vol_3" },
                    { 81, "vol_4" }, { 82, "vol_5" }, { 83, "vol_6" }, { 84, "vol_7" },
                    // Row 1 Send A (CC 13..20): Kick + Snare + Hats
                    { 13, ParamId::KICK_TUNE },  { 14, ParamId::KICK_DECAY },
                    { 15, ParamId::KICK_PUNCH }, { 16, ParamId::KICK_DRIVE },
                    { 17, ParamId::SNARE_TUNE }, { 18, ParamId::SNARE_SNAP },
                    { 19, ParamId::HATS_DECAY }, { 20, ParamId::HATS_TONE },
                    // Row 2 Send B (CC 29..36): Bass 1 & Bass 2 303
                    { 29, ParamId::BASS1_CUTOFF }, { 30, ParamId::BASS1_RESO },
                    { 31, ParamId::BASS1_ENVMOD }, { 32, ParamId::BASS1_DECAY },
                    { 33, ParamId::BASS2_CUTOFF }, { 34, ParamId::BASS2_RESO },
                    { 35, ParamId::BASS2_ENVMOD }, { 36, ParamId::BASS2_DECAY },
                    // Row 3 Pan/Device (CC 49..56): Master & FX
                    { 49, ParamId::MASTER_DRIVE }, { 50, ParamId::COMP_AMOUNT },
                    { 51, ParamId::DJ_FILTER },    { 52, ParamId::DELAY_MIX },
                    { 53, ParamId::DELAY_FB },     { 54, ParamId::REVERB_MIX },
                    { 55, ParamId::CHAOS_GRIT },   { 56, ParamId::MASTER_VOL }
                };
                addEntries(kEntries, std::size(kEntries));
                break;
            }
            case PresetId::AkaiMidiMix:
            {
                static constexpr Entry kEntries[] = {
                    // 8 Channel Faders + Master Fader
                    { 19, "vol_0" }, { 23, "vol_1" }, { 27, "vol_2" }, { 31, "vol_3" },
                    { 49, "vol_4" }, { 53, "vol_5" }, { 57, "vol_6" }, { 61, "vol_7" },
                    { 62, ParamId::MASTER_VOL },
                    // Row 1 Top Knobs
                    { 16, ParamId::KICK_TUNE },    { 20, ParamId::KICK_DECAY },
                    { 24, ParamId::KICK_DRIVE },   { 28, ParamId::SNARE_SNAP },
                    { 46, ParamId::BASS1_CUTOFF }, { 50, ParamId::BASS1_RESO },
                    { 54, ParamId::BASS2_CUTOFF }, { 58, ParamId::BASS2_RESO },
                    // Row 2 Mid Knobs
                    { 17, ParamId::KICK_PUNCH },   { 21, ParamId::KICK_SUB },
                    { 25, ParamId::HATS_DECAY },   { 29, ParamId::HATS_TONE },
                    { 47, ParamId::BASS1_ENVMOD }, { 51, ParamId::BASS1_DECAY },
                    { 55, ParamId::BASS2_ENVMOD }, { 59, ParamId::BASS2_DECAY },
                    // Row 3 Bottom Knobs
                    { 18, ParamId::MASTER_DRIVE }, { 22, ParamId::COMP_AMOUNT },
                    { 26, ParamId::DJ_FILTER },    { 30, ParamId::DELAY_MIX },
                    { 48, ParamId::DELAY_FB },     { 52, ParamId::REVERB_MIX },
                    { 56, ParamId::CHAOS_VOL },    { 60, ParamId::CHAOS_B_VOL }
                };
                addEntries(kEntries, std::size(kEntries));
                break;
            }
            case PresetId::CompactLive303:
            {
                static constexpr Entry kEntries[] = {
                    // 16-Knob compact live performance (CC 70..85)
                    { 70, ParamId::BASS1_CUTOFF }, { 71, ParamId::BASS1_RESO },
                    { 72, ParamId::BASS1_ENVMOD }, { 73, ParamId::BASS1_DECAY },
                    { 74, ParamId::BASS2_CUTOFF }, { 75, ParamId::BASS2_RESO },
                    { 76, ParamId::BASS2_ENVMOD }, { 77, ParamId::BASS2_DECAY },
                    { 78, ParamId::KICK_TUNE },    { 79, ParamId::KICK_DRIVE },
                    { 80, ParamId::MASTER_DRIVE }, { 81, ParamId::COMP_AMOUNT },
                    { 82, ParamId::DJ_FILTER },    { 83, ParamId::DELAY_MIX },
                    { 84, ParamId::REVERB_MIX },   { 85, ParamId::MASTER_VOL }
                };
                addEntries(kEntries, std::size(kEntries));
                break;
            }
        }

        mgr.deserializeMappings(serialized);
    }
};
