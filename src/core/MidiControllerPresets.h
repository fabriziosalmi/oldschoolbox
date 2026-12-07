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
        CompactLive303 = 4,
        KorgNanoKontrol2 = 5,
        AkaiApc40Mk2 = 6,
        BehringerBcr2000 = 7,
        AllenHeathXoneK2 = 8,
        ArturiaBeatStep = 9,
        FaderfoxEc4 = 10,
        MidiCamDj = 11
    };

    static constexpr int NUM_PRESETS = 11;

    static const char* presetName(int id) noexcept
    {
        static const char* kNames[NUM_PRESETS] = {
            "Standard / Generic 16-Knob",
            "Novation LaunchControl XL",
            "Akai MidiMix",
            "Live 303 + Master (Compact 16)",
            "Korg nanoKONTROL2",
            "Akai APC40 MKII",
            "Behringer BCR2000 (32-Rot Tekno)",
            "Allen & Heath Xone:K2",
            "Arturia BeatStep (16 Encoders)",
            "Faderfox EC4 / PC12",
            "MidiCam DJ (Webcam Air Controller)"
        };
        if (id < 1 || id > NUM_PRESETS) return kNames[0];
        return kNames[id - 1];
    }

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
            case PresetId::KorgNanoKontrol2:
            {
                static constexpr Entry kEntries[] = {
                    // 8 Faders (CC 0..7)
                    { 0, "vol_0" }, { 1, "vol_1" }, { 2, "vol_2" }, { 3, "vol_3" },
                    { 4, "vol_4" }, { 5, "vol_5" }, { 6, "vol_6" }, { 7, "vol_7" },
                    // 8 Knobs (CC 16..23): Kick Drive/Rumble, Bass1/2 Cutoff & Reso, Master Drive, DJ Wash
                    { 16, ParamId::KICK_DRIVE },   { 17, ParamId::KICK_RUMBLE },
                    { 18, ParamId::BASS1_CUTOFF }, { 19, ParamId::BASS1_RESO },
                    { 20, ParamId::BASS2_CUTOFF }, { 21, ParamId::BASS2_RESO },
                    { 22, ParamId::MASTER_DRIVE }, { 23, ParamId::DJ_FILTER }
                };
                addEntries(kEntries, std::size(kEntries));
                break;
            }
            case PresetId::AkaiApc40Mk2:
            {
                static constexpr Entry kEntries[] = {
                    // Device Knobs (CC 16..23): Dual 303 live control
                    { 16, ParamId::BASS1_CUTOFF }, { 17, ParamId::BASS1_RESO },
                    { 18, ParamId::BASS1_ENVMOD }, { 19, ParamId::BASS1_DECAY },
                    { 20, ParamId::BASS2_CUTOFF }, { 21, ParamId::BASS2_RESO },
                    { 22, ParamId::BASS2_ENVMOD }, { 23, ParamId::BASS2_DECAY },
                    // Track Control Knobs (CC 48..55): Kick + Master FX
                    { 48, ParamId::KICK_TUNE },    { 49, ParamId::KICK_DRIVE },
                    { 50, ParamId::KICK_RUMBLE },  { 51, ParamId::MASTER_DRIVE },
                    { 52, ParamId::COMP_AMOUNT },  { 53, ParamId::DJ_FILTER },
                    { 54, ParamId::DELAY_MIX },    { 55, ParamId::REVERB_MIX },
                    // Crossfader / Master (CC 14..15)
                    { 14, ParamId::MASTER_VOL },   { 15, ParamId::DELAY_FB }
                };
                addEntries(kEntries, std::size(kEntries));
                break;
            }
            case PresetId::BehringerBcr2000:
            {
                static constexpr Entry kEntries[] = {
                    // Row 1 Top Push-Encoders (CC 81..88): Volumes ch 1..8
                    { 81, "vol_0" }, { 82, "vol_1" }, { 83, "vol_2" }, { 84, "vol_3" },
                    { 85, "vol_4" }, { 86, "vol_5" }, { 87, "vol_6" }, { 88, "vol_7" },
                    // Row 2 (CC 89..96): Kick & Drums
                    { 89, ParamId::KICK_TUNE },    { 90, ParamId::KICK_DECAY },
                    { 91, ParamId::KICK_PUNCH },   { 92, ParamId::KICK_DRIVE },
                    { 93, ParamId::KICK_RUMBLE },  { 94, ParamId::SNARE_SNAP },
                    { 95, ParamId::HATS_DECAY },   { 96, ParamId::PERC1_DRIVE },
                    // Row 3 (CC 97..104): Dual 303 Acid
                    { 97,  ParamId::BASS1_CUTOFF }, { 98,  ParamId::BASS1_RESO },
                    { 99,  ParamId::BASS1_ENVMOD }, { 100, ParamId::BASS1_DECAY },
                    { 101, ParamId::BASS2_CUTOFF }, { 102, ParamId::BASS2_RESO },
                    { 103, ParamId::BASS2_ENVMOD }, { 104, ParamId::BASS2_DECAY },
                    // Row 4 (CC 105..112): Master & Samplers
                    { 105, ParamId::MASTER_DRIVE }, { 106, ParamId::COMP_AMOUNT },
                    { 107, ParamId::DJ_FILTER },    { 108, ParamId::DELAY_MIX },
                    { 109, ParamId::DELAY_FB },     { 110, ParamId::REVERB_MIX },
                    { 111, ParamId::CHAOS_VOL },    { 112, ParamId::MASTER_VOL }
                };
                addEntries(kEntries, std::size(kEntries));
                break;
            }
            case PresetId::AllenHeathXoneK2:
            {
                static constexpr Entry kEntries[] = {
                    // 4 Faders (CC 16..19): Kick, Snare/Drums, Bass1, Bass2
                    { 16, "vol_0" }, { 17, "vol_1" }, { 18, "vol_6" }, { 19, "vol_7" },
                    // Top 4 Pots (CC 4..7): Kick Drive/Rumble, Master Drive, Wash
                    { 4, ParamId::KICK_DRIVE },    { 5, ParamId::KICK_RUMBLE },
                    { 6, ParamId::MASTER_DRIVE },  { 7, ParamId::DJ_FILTER },
                    // Mid 4 Pots (CC 8..11): Bass 1 & 2 Cutoff/Reso
                    { 8,  ParamId::BASS1_CUTOFF }, { 9,  ParamId::BASS1_RESO },
                    { 10, ParamId::BASS2_CUTOFF }, { 11, ParamId::BASS2_RESO },
                    // Bottom 4 Pots (CC 12..15): Delay, Reverb, Comp, Master Vol
                    { 12, ParamId::DELAY_MIX },    { 13, ParamId::DELAY_FB },
                    { 14, ParamId::REVERB_MIX },   { 15, ParamId::MASTER_VOL }
                };
                addEntries(kEntries, std::size(kEntries));
                break;
            }
            case PresetId::ArturiaBeatStep:
            {
                static constexpr Entry kEntries[] = {
                    // Factory default BeatStep 16 encoder CCs
                    { 10, ParamId::KICK_TUNE },    { 74, ParamId::KICK_DRIVE },
                    { 71, ParamId::KICK_RUMBLE },  { 76, ParamId::SNARE_SNAP },
                    { 77, ParamId::HATS_DECAY },   { 93, ParamId::PERC1_DRIVE },
                    { 73, ParamId::BASS1_CUTOFF }, { 75, ParamId::BASS1_RESO },
                    { 114, ParamId::BASS1_ENVMOD },{ 18, ParamId::BASS2_CUTOFF },
                    { 19, ParamId::BASS2_RESO },   { 16, ParamId::BASS2_ENVMOD },
                    { 17, ParamId::MASTER_DRIVE }, { 91, ParamId::DJ_FILTER },
                    { 79, ParamId::DELAY_MIX },    { 72, ParamId::REVERB_MIX }
                };
                addEntries(kEntries, std::size(kEntries));
                break;
            }
            case PresetId::FaderfoxEc4:
            {
                static constexpr Entry kEntries[] = {
                    // Group 1 (CC 0..15): Drums + Dual 303 + Master
                    { 0,  ParamId::KICK_TUNE },    { 1,  ParamId::KICK_DECAY },
                    { 2,  ParamId::KICK_DRIVE },   { 3,  ParamId::KICK_RUMBLE },
                    { 4,  ParamId::BASS1_CUTOFF }, { 5,  ParamId::BASS1_RESO },
                    { 6,  ParamId::BASS1_ENVMOD }, { 7,  ParamId::BASS1_DECAY },
                    { 8,  ParamId::BASS2_CUTOFF }, { 9,  ParamId::BASS2_RESO },
                    { 10, ParamId::BASS2_ENVMOD }, { 11, ParamId::BASS2_DECAY },
                    { 12, ParamId::MASTER_DRIVE }, { 13, ParamId::DJ_FILTER },
                    { 14, ParamId::DELAY_MIX },    { 15, ParamId::REVERB_MIX }
                };
                addEntries(kEntries, std::size(kEntries));
                break;
            }
            case PresetId::MidiCamDj:
            {
                static constexpr Entry kEntries[] = {
                    // Volumes ch 1..8 (CC 102..109)
                    { 102, "vol_0" }, { 103, "vol_1" }, { 104, "vol_2" }, { 105, "vol_3" },
                    { 106, "vol_4" }, { 107, "vol_5" }, { 108, "vol_6" }, { 109, "vol_7" },
                    // Kick sculpture (CC 14..19)
                    { 14, ParamId::KICK_TUNE },     { 15, ParamId::KICK_DECAY },
                    { 16, ParamId::KICK_PUNCH },    { 17, ParamId::KICK_DRIVE },
                    { 18, ParamId::KICK_PITCHENV }, { 19, ParamId::KICK_RUMBLE },
                    // Dual 303 (CC 22..31)
                    { 22, ParamId::BASS1_CUTOFF },  { 23, ParamId::BASS1_RESO },
                    { 24, ParamId::BASS1_ENVMOD },  { 25, ParamId::BASS1_DECAY },
                    { 26, ParamId::BASS1_ACCENT },  { 27, ParamId::BASS2_CUTOFF },
                    { 28, ParamId::BASS2_RESO },    { 29, ParamId::BASS2_ENVMOD },
                    { 30, ParamId::BASS2_DECAY },   { 31, ParamId::BASS2_ACCENT },
                    // Master Sound System & DJ Isolator / Dub Throw (CC 40..51)
                    { 40, ParamId::MASTER_DRIVE },  { 41, ParamId::COMP_AMOUNT },
                    { 42, ParamId::DJ_FILTER },     { 43, ParamId::DELAY_MIX },
                    { 44, ParamId::DELAY_FB },      { 45, ParamId::REVERB_MIX },
                    { 46, ParamId::REVERB_SIZE },   { 47, ParamId::MASTER_VOL },
                    { 48, ParamId::DUB_THROW },     { 49, ParamId::ISO_KILL_LOW },
                    { 50, ParamId::ISO_KILL_MID },  { 51, ParamId::ISO_KILL_HIGH },
                    // Dual Sampler A/B live bus (CC 56..58)
                    { 56, ParamId::CHAOS_VOL },     { 57, ParamId::CHAOS_GRIT },
                    { 58, ParamId::CHAOS_B_VOL }
                };
                addEntries(kEntries, std::size(kEntries));
                break;
            }
        }

        mgr.deserializeMappings(serialized);
    }
};
