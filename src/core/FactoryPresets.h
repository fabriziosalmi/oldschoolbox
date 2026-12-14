#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <utility>
#include <vector>
#include <JuceHeader.h>
#include "Scenes.h"
#include "ParamIds.h"

// Factory presets — full Snapshot + synth/FX parameter overrides applied via INIT menu.
// Channel order: KICK, SNARE, HATS, TOM, PERC1, PERC2, BASS1, BASS2.
namespace FactoryPresets
{
    struct ParamOverride
    {
        const char* id;
        float       value;
    };

    // Factory presets are levelled to the same integrated loudness, so switching presets live
    // never jumps by several dB. Measured by quality_audit_probe (full mix, 8 bars at the
    // preset's nominal tempo, AUTO off); loudnessTrimDb is the correction from that measurement.
    constexpr double kLoudnessTargetLufs = -14.0;

    struct Preset
    {
        const char*                name;
        Scenes::Snapshot           snapshot;
        std::vector<ParamOverride> params;
        float                      loudnessTrimDb = 0.0f;
    };

    // A cut lowers the master fader (which sits before the limiter, so loud presets also get
    // less limiting). A boost raises the master fader to the top of its range, then every
    // channel and sampler level by one common factor, so the mix balance never changes; any
    // boost beyond the common headroom is left out rather than altering the sound design.
    inline void applyLoudnessTrim(float trimDb, juce::AudioProcessorValueTreeState& apvts)
    {
        if (std::abs(trimDb) < 0.05f) return;
        auto ranged = [&apvts](const char* id) { return dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(id)); };
        auto value  = [](juce::RangedAudioParameter* p) { return p->convertFrom0to1(p->getValue()); };
        auto set    = [](juce::RangedAudioParameter* p, float v) { p->setValueNotifyingHost(p->convertTo0to1(v)); };

        auto* master = ranged(ParamId::MASTER_VOL);
        if (master == nullptr) return;
        float gain = std::pow(10.0f, trimDb / 20.0f);
        const float masterNow = value(master);
        const float masterMax = master->getNormalisableRange().end;
        if (gain <= 1.0f || masterNow <= 0.0f)
        {
            set(master, masterNow * gain);
            return;
        }
        const float masterGain = std::min(gain, masterMax / masterNow);
        set(master, masterNow * masterGain);
        gain /= masterGain;
        if (gain <= 1.0001f) return;

        // Route remaining positive trim through pre-limiter MASTER_LIM_TRIM (-6..+6 dB) instead of
        // slamming all channel faders to 1.00 — keeps full upward mixing headroom on every strip
        // and covers +4.7..+7.4 dB presets cleanly without saturating the +3.88 dB fader ceiling.
        if (auto* limTrim = ranged(ParamId::MASTER_LIM_TRIM))
        {
            const float remDb = 20.0f * std::log10(gain);
            const float curTrim = value(limTrim);
            const float maxTrim = limTrim->getNormalisableRange().end;
            const float newTrim = std::min(maxTrim, curTrim + remDb);
            const float appliedDb = newTrim - curTrim;
            if (appliedDb > 0.01f)
            {
                set(limTrim, newTrim);
                gain /= std::pow(10.0f, appliedDb / 20.0f);
                if (gain <= 1.0001f) return;
            }
        }

        std::array<juce::RangedAudioParameter*, Sequencer::NUM_CHANNELS + 2> levels {};
        for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
            levels[static_cast<size_t>(ch)] = ranged(ParamId::vol(ch));
        levels[Sequencer::NUM_CHANNELS]     = ranged(ParamId::CHAOS_VOL);
        levels[Sequencer::NUM_CHANNELS + 1] = ranged(ParamId::CHAOS_B_VOL);
        float common = gain;
        for (auto* p : levels)
            if (p != nullptr && value(p) > 0.0f)
                common = std::min(common, p->getNormalisableRange().end / value(p));
        if (common <= 1.0001f) return;
        for (auto* p : levels)
            if (p != nullptr) set(p, value(p) * common);
    }

    inline void applyParams(const Preset& preset, juce::AudioProcessorValueTreeState& apvts)
    {
        // Reset all parameters to defaults first so presets are deterministic
        for (auto* p : apvts.processor.getParameters())
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(p))
                ranged->setValueNotifyingHost(ranged->getDefaultValue());

        for (const auto& ov : preset.params)
        {
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(ov.id)))
                ranged->setValueNotifyingHost(ranged->convertTo0to1(ov.value));
        }
        applyLoudnessTrim(preset.loudnessTrimDb, apvts);
    }

    inline Scenes::Snapshot makeSnapshot(
        const uint64_t patterns[8],
        const uint64_t bassSlide[2],
        const uint64_t bassAccent[2],
        const uint64_t bassOctUp[2],
        const uint64_t bassOctDown[2])
    {
        Scenes::Snapshot s{};
        for (int ch = 0; ch < 8; ++ch)
        {
            s.patterns[ch]       = patterns[ch];
            s.patternLengths[ch] = 16;
            s.humanize[ch]       = 0;
            for (int st = 0; st < Sequencer::MAX_STEPS; ++st)
            {
                s.velocities[ch][st]    = 100;
                s.probabilities[ch][st] = 100;
                s.microTiming[ch][st]   = 0;
            }
        }
        for (int bi = 0; bi < 2; ++bi)
        {
            static constexpr int8_t lines[2][16] = {
                { 0, 0, 7, 0, 10, 7, 0, 12, 3, 0, 7, 10, 0, 5, 7, 0 },
                { 0, 7, 0, 10, 3, 12, 7, 0, 10, 0, 5, 7, 12, 3, 7, 0 }
            };
            s.bassSlide[bi]   = bassSlide[bi];
            s.bassAccent[bi]  = bassAccent[bi];
            s.bassOctUp[bi]   = bassOctUp[bi];
            s.bassOctDown[bi] = bassOctDown[bi];
            for (int st = 0; st < Sequencer::MAX_STEPS; ++st)
                s.bassNoteOffsets[bi][st] = lines[bi][st % 16];
        }
        return s;
    }

    // ── Detroit Techno: 4/4 kick, snare on 2&4, 16th hats, acid bass with slides ──
    inline Scenes::Snapshot detroitTechno()
    {
        const uint64_t pat[8] = {
            0x1111,  // KICK   four-on-the-floor
            0x1010,  // SNARE  2 & 4
            0xFFFF,  // HATS   16ths
            0x0080,  // TOM    fill on step 7
            0x4444,  // PERC1  offbeat
            0x2020,  // PERC2  step 5 / 13
            0x2222,  // BASS1  offbeat sine
            0x9249,  // BASS2  acid 1/8 dotted
        };
        const uint64_t sld[2] = { 0x0000, 0x0240 };  // slides on bass2
        const uint64_t acc[2] = { 0x0000, 0x1001 };
        const uint64_t oUp[2] = { 0x0000, 0x0008 };
        const uint64_t oDn[2] = { 0x0000, 0x0000 };
        return makeSnapshot(pat, sld, acc, oUp, oDn);
    }

    // ── Acid House: 4/4 kick, claps on 2&4, busy 303 with slides & octaves ──
    inline Scenes::Snapshot acidHouse()
    {
        const uint64_t pat[8] = {
            0x1111,  // KICK
            0x1010,  // SNARE/clap
            0xAAAA,  // HATS   offbeat 8ths
            0x0000,
            0x0444,  // PERC1
            0x0000,
            0x0000,  // BASS1 off
            0xDB6D,  // BASS2  intense 303 line
        };
        const uint64_t sld[2] = { 0, 0x4924 };
        const uint64_t acc[2] = { 0, 0x1041 };
        const uint64_t oUp[2] = { 0, 0x0220 };
        const uint64_t oDn[2] = { 0, 0x0004 };
        return makeSnapshot(pat, sld, acc, oUp, oDn);
    }

    // ── UK Garage: broken kick, shuffled, syncopated bass ──
    inline Scenes::Snapshot ukGarage()
    {
        const uint64_t pat[8] = {
            0x0521,  // KICK   1, &2, 3-and
            0x1080,  // SNARE  syncopated
            0xAAAA,  // HATS   offbeat 8ths
            0x0040,
            0x0440,
            0x2020,
            0x4844,  // BASS1  syncopated round
            0x0000,
        };
        const uint64_t sld[2] = { 0x0840, 0 };
        const uint64_t acc[2] = { 0x0004, 0 };
        const uint64_t oUp[2] = { 0, 0 };
        const uint64_t oDn[2] = { 0x0800, 0 };
        return makeSnapshot(pat, sld, acc, oUp, oDn);
    }

    // ── Industrial: pounding kick, aggressive snare + claps, heavy bass2 ──
    inline Scenes::Snapshot industrial()
    {
        const uint64_t pat[8] = {
            0x5555,  // KICK   8th note pounding
            0x1010,
            0xFFFF,  // HATS   16ths
            0x0808,  // TOM    pickup
            0x4444,
            0x2222,
            0x0000,
            0xAAAA,  // BASS2  offbeat 8ths aggressive
        };
        const uint64_t sld[2] = { 0, 0x0000 };
        const uint64_t acc[2] = { 0, 0x5555 };  // accent every offbeat
        const uint64_t oUp[2] = { 0, 0x0202 };
        const uint64_t oDn[2] = { 0, 0x0000 };
        return makeSnapshot(pat, sld, acc, oUp, oDn);
    }

    // ── Minimal: sparse, hypnotic ──
    inline Scenes::Snapshot minimal()
    {
        const uint64_t pat[8] = {
            0x1111,  // KICK
            0x1000,  // SNARE  only beat 4
            0x5555,  // HATS   8ths
            0x0000,
            0x0080,  // PERC1  single accent
            0x0400,
            0x0202,  // BASS1  sparse
            0x0021,
        };
        const uint64_t sld[2] = { 0x0002, 0 };
        const uint64_t acc[2] = { 0, 0x0021 };
        const uint64_t oUp[2] = { 0, 0 };
        const uint64_t oDn[2] = { 0, 0 };
        return makeSnapshot(pat, sld, acc, oUp, oDn);
    }

    // ── Free Tekno / Teknival Culture Presets (NO club / NO commercial EDM) ──
    inline Scenes::Snapshot makeTeknoSnapshot(
        const uint64_t patterns[8],
        const uint64_t bassSlide[2],
        const uint64_t bassAccent[2],
        const uint64_t bassOctUp[2],
        const uint64_t bassOctDown[2],
        const int8_t   bass1Notes[16],
        const int8_t   bass2Notes[16])
    {
        auto s = makeSnapshot(patterns, bassSlide, bassAccent, bassOctUp, bassOctDown);
        for (int st = 0; st < Sequencer::MAX_STEPS; ++st)
        {
            s.bassNoteOffsets[0][st] = bass1Notes[st % 16];
            s.bassNoteOffsets[1][st] = bass2Notes[st % 16];
        }
        return s;
    }

    inline Scenes::Snapshot sp23Tribe()
    {
        const uint64_t pat[8] = { 0x1111, 0x0000, 0xAAAA, 0x2492, 0x4248, 0x0804, 0x4444, 0x9529 };
        const uint64_t sld[2] = { 0x0000, 0x0420 };
        const uint64_t acc[2] = { 0x0000, 0x1001 };
        const uint64_t oUp[2] = { 0x0000, 0x0108 };
        const uint64_t oDn[2] = { 0x0000, 0x0000 };
        static constexpr int8_t b1[16] = { 0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,3,0 };
        static constexpr int8_t b2[16] = { 0,0,3,0, 7,0,0,10, 0,3,0,7, 0,10,3,0 };
        return makeTeknoSnapshot(pat, sld, acc, oUp, oDn, b1, b2);
    }

    inline Scenes::Snapshot mentalTekno()
    {
        const uint64_t pat[8] = { 0x1111, 0x1010, 0xEEEE, 0x0408, 0x9249, 0x2084, 0x2222, 0xB56A };
        const uint64_t sld[2] = { 0x0000, 0x2492 };
        const uint64_t acc[2] = { 0x0000, 0x8042 };
        const uint64_t oUp[2] = { 0x0000, 0x0410 };
        const uint64_t oDn[2] = { 0x0000, 0x0002 };
        static constexpr int8_t b1[16] = { 0,0,0,0, 0,0,1,0, 0,0,0,0, 0,0,3,0 };
        static constexpr int8_t b2[16] = { 0,1,0,3, 6,0,1,12, 0,3,6,0, 1,0,10,6 };
        return makeTeknoSnapshot(pat, sld, acc, oUp, oDn, b1, b2);
    }

    inline Scenes::Snapshot acidcoreWall()
    {
        const uint64_t pat[8] = { 0x1111, 0x1010, 0xAAAA, 0x0000, 0x4444, 0x0800, 0x6B5A, 0xDB6D };
        const uint64_t sld[2] = { 0x2208, 0x4924 };
        const uint64_t acc[2] = { 0x4010, 0x9041 };
        const uint64_t oUp[2] = { 0x0040, 0x0820 };
        const uint64_t oDn[2] = { 0x0002, 0x0004 };
        static constexpr int8_t b1[16] = { 0,0,12,0, 3,0,7,0, 0,10,0,3, 7,0,1,0 };
        static constexpr int8_t b2[16] = { 0,12,7,3, 0,10,12,0, 3,7,0,12, 10,3,1,0 };
        return makeTeknoSnapshot(pat, sld, acc, oUp, oDn, b1, b2);
    }

    inline Scenes::Snapshot hardtekPumping()
    {
        const uint64_t pat[8] = { 0x1111, 0x1010, 0xAAAA, 0x0080, 0x2828, 0x4444, 0x4444, 0x1494 };
        const uint64_t sld[2] = { 0x0000, 0x0404 };
        const uint64_t acc[2] = { 0x4444, 0x1010 };
        const uint64_t oUp[2] = { 0x0000, 0x0080 };
        const uint64_t oDn[2] = { 0x0000, 0x0000 };
        static constexpr int8_t b1[16] = { 0,0,0,0, 0,0,3,0, 0,0,5,0, 0,0,3,0 };
        static constexpr int8_t b2[16] = { 0,0,7,0, 10,0,7,0, 0,0,12,0, 10,0,7,0 };
        return makeTeknoSnapshot(pat, sld, acc, oUp, oDn, b1, b2);
    }

    inline Scenes::Snapshot tribecoreWall()
    {
        const uint64_t pat[8] = { 0x1111, 0x1010, 0xFFFF, 0x8040, 0x5555, 0x0A0A, 0x4444, 0xA5A5 };
        const uint64_t sld[2] = { 0x0000, 0x2020 };
        const uint64_t acc[2] = { 0x4444, 0x8484 };
        const uint64_t oUp[2] = { 0x0000, 0x0101 };
        const uint64_t oDn[2] = { 0x0000, 0x0000 };
        static constexpr int8_t b1[16] = { 0,0,0,0, 0,0,1,0, 0,0,0,0, 0,0,1,0 };
        static constexpr int8_t b2[16] = { 0,1,0,6, 0,1,7,0, 0,1,0,6, 0,12,7,1 };
        return makeTeknoSnapshot(pat, sld, acc, oUp, oDn, b1, b2);
    }

    inline Scenes::Snapshot jungletekBreak()
    {
        const uint64_t pat[8] = { 0x1511, 0x5090, 0xEFEF, 0x0020, 0x2042, 0x0410, 0x1149, 0x0404 };
        const uint64_t sld[2] = { 0x0040, 0x0000 };
        const uint64_t acc[2] = { 0x0001, 0x0404 };
        const uint64_t oUp[2] = { 0x0000, 0x0400 };
        const uint64_t oDn[2] = { 0x0001, 0x0000 };
        static constexpr int8_t b1[16] = { 0,0,0,0, 3,0,0,0, 5,0,3,0, 0,0,0,0 };
        static constexpr int8_t b2[16] = { 0,0,7,0, 0,0,7,0, 0,0,10,0, 0,0,7,0 };
        return makeTeknoSnapshot(pat, sld, acc, oUp, oDn, b1, b2);
    }

    inline Scenes::Snapshot teknivalDubWall()
    {
        const uint64_t pat[8] = { 0x1111, 0x0010, 0x8888, 0x0200, 0x0820, 0x4002, 0x0101, 0x2408 };
        const uint64_t sld[2] = { 0x0000, 0x0408 };
        const uint64_t acc[2] = { 0x0000, 0x2000 };
        const uint64_t oUp[2] = { 0x0000, 0x0008 };
        const uint64_t oDn[2] = { 0x0000, 0x0000 };
        static constexpr int8_t b1[16] = { 0,0,0,0, 0,0,0,0, 0,0,0,0, 0,0,0,0 };
        static constexpr int8_t b2[16] = { 0,0,0,7, 0,3,0,0, 0,0,10,0, 0,7,0,0 };
        return makeTeknoSnapshot(pat, sld, acc, oUp, oDn, b1, b2);
    }

    inline const std::array<Preset, 12>& all()
    {
        static const std::array<Preset, 12> presets = {
            Preset{
                "SP23 Tribe 170",
                sp23Tribe(),
                {
                    { ParamId::KICK_TUNE,     54.0f }, { ParamId::KICK_DECAY,    0.42f },
                    { ParamId::KICK_PUNCH,    0.68f }, { ParamId::KICK_DRIVE,    0.62f },
                    { ParamId::KICK_SUB,      0.65f }, { ParamId::KICK_RUMBLE,   0.36f },
                    { ParamId::HATS_DECAY,    0.07f }, { ParamId::TOM_TUNE,      86.0f },
                    { ParamId::PERC1_DRIVE,   0.55f }, { ParamId::BASS1_CUTOFF,  260.0f },
                    { ParamId::BASS1_RESO,    0.32f }, { ParamId::BASS2_CUTOFF,  480.0f },
                    { ParamId::BASS2_RESO,    0.78f }, { ParamId::BASS2_ENVMOD,  0.66f },
                    { ParamId::BASS2_ACCENT,  0.72f }, { ParamId::MASTER_DRIVE,  0.42f },
                    { ParamId::COMP_AMOUNT,   0.46f }, { ParamId::DELAY_SYNC,    3.0f  },
                    { ParamId::DELAY_FB,      0.54f }, { ParamId::DELAY_MIX,     0.24f },
                    { ParamId::TIGHT,         1.0f  },
                },
                -3.0f  // loudness trim (dB) to kLoudnessTargetLufs
            },
            Preset{
                "Mental Tekno 175",
                mentalTekno(),
                {
                    { ParamId::KICK_TUNE,     50.0f }, { ParamId::KICK_DECAY,    0.50f },
                    { ParamId::KICK_PUNCH,    0.72f }, { ParamId::KICK_DRIVE,    0.68f },
                    { ParamId::KICK_SUB,      0.72f }, { ParamId::KICK_RUMBLE,   0.58f },
                    { ParamId::SNARE_SNAP,    0.68f }, { ParamId::PERC1_TUNE,    740.0f },
                    { ParamId::PERC1_DRIVE,   0.70f }, { ParamId::BASS1_CUTOFF,  220.0f },
                    { ParamId::BASS1_RESO,    0.40f }, { ParamId::BASS2_CUTOFF,  390.0f },
                    { ParamId::BASS2_RESO,    0.88f }, { ParamId::BASS2_ENVMOD,  0.76f },
                    { ParamId::BASS2_ACCENT,  0.84f }, { ParamId::MASTER_DRIVE,  0.48f },
                    { ParamId::COMP_AMOUNT,   0.52f }, { ParamId::REVERB_SIZE,   0.74f },
                    { ParamId::REVERB_MIX,    0.22f }, { ParamId::DELAY_SYNC,    3.0f  },
                    { ParamId::DELAY_FB,      0.58f }, { ParamId::DELAY_MIX,     0.22f },
                    { ParamId::TIGHT,         1.0f  },
                },
                -2.5f  // loudness trim (dB) to kLoudnessTargetLufs
            },
            Preset{
                "Acidcore 180",
                acidcoreWall(),
                {
                    { ParamId::KICK_TUNE,     52.0f }, { ParamId::KICK_DECAY,    0.46f },
                    { ParamId::KICK_PUNCH,    0.80f }, { ParamId::KICK_DRIVE,    0.82f },
                    { ParamId::KICK_SUB,      0.66f }, { ParamId::KICK_RUMBLE,   0.32f },
                    { ParamId::SNARE_SNAP,    0.78f }, { ParamId::BASS1_DECAY,   0.24f },
                    { ParamId::BASS1_CUTOFF,  440.0f }, { ParamId::BASS1_RESO,   0.84f },
                    { ParamId::BASS1_ENVMOD,  0.72f }, { ParamId::BASS1_ACCENT,  0.85f },
                    { ParamId::BASS2_CUTOFF,  560.0f }, { ParamId::BASS2_RESO,   0.92f },
                    { ParamId::BASS2_ENVMOD,  0.84f }, { ParamId::BASS2_ACCENT,  0.92f },
                    { ParamId::MASTER_DRIVE,  0.58f }, { ParamId::COMP_AMOUNT,   0.56f },
                    { ParamId::DELAY_SYNC,    4.0f  }, { ParamId::DELAY_FB,      0.46f },
                    { ParamId::DELAY_MIX,     0.18f }, { ParamId::TIGHT,         1.0f  },
                },
                -2.4f  // loudness trim (dB) to kLoudnessTargetLufs
            },
            Preset{
                "Hardtek 185",
                hardtekPumping(),
                {
                    { ParamId::KICK_TUNE,     58.0f }, { ParamId::KICK_DECAY,    0.34f },
                    { ParamId::KICK_PUNCH,    0.86f }, { ParamId::KICK_PITCHENV, 0.92f },
                    { ParamId::KICK_DRIVE,    0.78f }, { ParamId::KICK_SUB,      0.58f },
                    { ParamId::KICK_RUMBLE,   0.18f }, { ParamId::SNARE_TUNE,    220.0f },
                    { ParamId::SNARE_SNAP,    0.82f }, { ParamId::PERC2_TUNE,    560.0f },
                    { ParamId::BASS1_CUTOFF,  320.0f }, { ParamId::BASS1_RESO,   0.42f },
                    { ParamId::BASS1_DECAY,   0.22f }, { ParamId::BASS2_CUTOFF,  720.0f },
                    { ParamId::BASS2_RESO,    0.74f }, { ParamId::MASTER_DRIVE,  0.52f },
                    { ParamId::COMP_AMOUNT,   0.58f }, { ParamId::TIGHT,         1.0f  },
                },
                -1.6f  // loudness trim (dB) to kLoudnessTargetLufs
            },
            Preset{
                "Tribecore 190",
                tribecoreWall(),
                {
                    { ParamId::KICK_TUNE,     50.0f }, { ParamId::KICK_DECAY,    0.44f },
                    { ParamId::KICK_PUNCH,    0.88f }, { ParamId::KICK_DRIVE,    0.92f },
                    { ParamId::KICK_SUB,      0.70f }, { ParamId::KICK_RUMBLE,   0.42f },
                    { ParamId::SNARE_NOISE,   0.85f }, { ParamId::HATS_DECAY,    0.055f },
                    { ParamId::PERC1_DRIVE,   0.85f }, { ParamId::BASS1_CUTOFF,  340.0f },
                    { ParamId::BASS1_RESO,    0.55f }, { ParamId::BASS2_CUTOFF,  680.0f },
                    { ParamId::BASS2_RESO,    0.86f }, { ParamId::BASS2_ACCENT,  0.90f },
                    { ParamId::MASTER_DRIVE,  0.65f }, { ParamId::COMP_AMOUNT,   0.62f },
                    { ParamId::TIGHT,         1.0f  },
                },
                -2.0f  // loudness trim (dB) to kLoudnessTargetLufs
            },
            Preset{
                "Jungletek / Raggatek",
                jungletekBreak(),
                {
                    { ParamId::KICK_TUNE,     56.0f }, { ParamId::KICK_DECAY,    0.32f },
                    { ParamId::KICK_PUNCH,    0.78f }, { ParamId::KICK_DRIVE,    0.52f },
                    { ParamId::SNARE_TUNE,    235.0f }, { ParamId::SNARE_SNAP,   0.85f },
                    { ParamId::SNARE_NOISE,   0.78f }, { ParamId::HATS_DECAY,    0.05f },
                    { ParamId::BASS1_CUTOFF,  220.0f }, { ParamId::BASS1_RESO,   0.25f },
                    { ParamId::BASS1_DECAY,   0.45f }, { ParamId::BASS2_CUTOFF,  920.0f },
                    { ParamId::BASS2_RESO,    0.52f }, { ParamId::SWING,         0.22f },
                    { ParamId::MASTER_DRIVE,  0.34f }, { ParamId::DELAY_SYNC,    3.0f  },
                    { ParamId::DELAY_FB,      0.56f }, { ParamId::DELAY_MIX,     0.24f },
                    { ParamId::COMP_AMOUNT,   0.45f }, { ParamId::TIGHT,         1.0f  },
                },
                -0.3f  // loudness trim (dB) to kLoudnessTargetLufs
            },
            Preset{
                "Teknival Dub Wall",
                teknivalDubWall(),
                {
                    { ParamId::KICK_TUNE,     46.0f }, { ParamId::KICK_DECAY,    0.62f },
                    { ParamId::KICK_PUNCH,    0.55f }, { ParamId::KICK_DRIVE,    0.48f },
                    { ParamId::KICK_SUB,      0.82f }, { ParamId::KICK_RUMBLE,   0.68f },
                    { ParamId::HATS_DECAY,    0.11f }, { ParamId::BASS1_CUTOFF,  190.0f },
                    { ParamId::BASS1_DECAY,   0.52f }, { ParamId::BASS2_CUTOFF,  340.0f },
                    { ParamId::BASS2_RESO,    0.80f }, { ParamId::BASS2_ENVMOD,  0.62f },
                    { ParamId::MASTER_DRIVE,  0.36f }, { ParamId::COMP_AMOUNT,   0.42f },
                    { ParamId::DELAY_SYNC,    3.0f  }, { ParamId::DELAY_FB,      0.68f },
                    { ParamId::DELAY_MIX,     0.34f }, { ParamId::REVERB_SIZE,   0.78f },
                    { ParamId::REVERB_MIX,    0.28f }, { ParamId::TIGHT,         1.0f  },
                },
                0.2f  // loudness trim (dB) to kLoudnessTargetLufs
            },
            Preset{
                "Detroit Techno",
                detroitTechno(),
                {
                    { ParamId::KICK_TUNE,     54.0f },
                    { ParamId::KICK_DECAY,    0.42f },
                    { ParamId::KICK_PUNCH,    0.55f },
                    { ParamId::KICK_DRIVE,    0.35f },
                    { ParamId::HATS_DECAY,    0.06f },
                    { ParamId::HATS_TONE,     0.65f },
                    { ParamId::BASS1_CUTOFF,  320.0f },
                    { ParamId::BASS1_RESO,    0.45f },
                    { ParamId::BASS2_CUTOFF,  520.0f },
                    { ParamId::BASS2_RESO,    0.72f },
                    { ParamId::BASS2_ENVMOD,  0.62f },
                    { ParamId::BASS2_ACCENT,  0.55f },
                    { ParamId::SWING,         0.12f },
                    { ParamId::COMP_AMOUNT,   0.30f },
                    { ParamId::REVERB_MIX,    0.14f },
                    { ParamId::DELAY_SYNC,    3.0f  }, // 1/8d
                    { ParamId::DELAY_MIX,     0.18f },
                    { ParamId::TIGHT,         1.0f  },
                },
                4.7f  // loudness trim (dB) to kLoudnessTargetLufs
            },
            Preset{
                "Acid House",
                acidHouse(),
                {
                    { ParamId::KICK_TUNE,     58.0f },
                    { ParamId::KICK_DECAY,    0.38f },
                    { ParamId::KICK_PUNCH,    0.48f },
                    { ParamId::SNARE_TUNE,    210.0f },
                    { ParamId::SNARE_SNAP,    0.72f },
                    { ParamId::HATS_DECAY,    0.09f },
                    { ParamId::BASS2_CUTOFF,  380.0f },
                    { ParamId::BASS2_RESO,    0.86f },
                    { ParamId::BASS2_ENVMOD,  0.78f },
                    { ParamId::BASS2_DECAY,   0.18f },
                    { ParamId::BASS2_ACCENT,  0.80f },
                    { ParamId::SWING,         0.20f },
                    { ParamId::MASTER_DRIVE,  0.22f },
                    { ParamId::DELAY_SYNC,    3.0f  }, // 1/8d
                    { ParamId::DELAY_FB,      0.48f },
                    { ParamId::DELAY_MIX,     0.24f },
                    { ParamId::COMP_AMOUNT,   0.25f },
                },
                0.6f  // loudness trim (dB) to kLoudnessTargetLufs
            },
            Preset{
                "UK Garage",
                ukGarage(),
                {
                    { ParamId::KICK_TUNE,     62.0f },
                    { ParamId::KICK_DECAY,    0.26f },
                    { ParamId::KICK_PUNCH,    0.65f },
                    { ParamId::SNARE_TUNE,    240.0f },
                    { ParamId::SNARE_DECAY,   0.14f },
                    { ParamId::HATS_DECAY,    0.05f },
                    { ParamId::HATS_TONE,     0.72f },
                    { ParamId::BASS1_CUTOFF,  280.0f },
                    { ParamId::BASS1_RESO,    0.38f },
                    { ParamId::BASS1_ENVMOD,  0.50f },
                    { ParamId::BASS1_DECAY,   0.28f },
                    { ParamId::SWING,         0.55f },
                    { ParamId::REVERB_SIZE,   0.45f },
                    { ParamId::REVERB_MIX,    0.16f },
                    { ParamId::COMP_AMOUNT,   0.35f },
                    { ParamId::TIGHT,         1.0f  },
                },
                5.5f  // loudness trim (dB) to kLoudnessTargetLufs
            },
            Preset{
                "Industrial",
                industrial(),
                {
                    { ParamId::KICK_TUNE,     48.0f },
                    { ParamId::KICK_DECAY,    0.58f },
                    { ParamId::KICK_PUNCH,    0.75f },
                    { ParamId::KICK_DRIVE,    0.85f },
                    { ParamId::KICK_SUB,      0.70f },
                    { ParamId::SNARE_NOISE,   0.85f },
                    { ParamId::PERC1_DRIVE,   0.80f },
                    { ParamId::BASS2_CUTOFF,  650.0f },
                    { ParamId::BASS2_RESO,    0.78f },
                    { ParamId::BASS2_ACCENT,  0.85f },
                    { ParamId::MASTER_DRIVE,  0.48f },
                    { ParamId::COMP_AMOUNT,   0.58f },
                    { ParamId::REVERB_SIZE,   0.82f },
                    { ParamId::REVERB_MIX,    0.26f },
                    { ParamId::TIGHT,         1.0f  },
                },
                -1.9f  // loudness trim (dB) to kLoudnessTargetLufs
            },
            Preset{
                "Minimal",
                minimal(),
                {
                    { ParamId::KICK_TUNE,     52.0f },
                    { ParamId::KICK_DECAY,    0.30f },
                    { ParamId::KICK_PUNCH,    0.35f },
                    { ParamId::KICK_DRIVE,    0.15f },
                    { ParamId::HATS_DECAY,    0.035f },
                    { ParamId::HATS_TONE,     0.78f },
                    { ParamId::BASS1_CUTOFF,  260.0f },
                    { ParamId::BASS1_RESO,    0.35f },
                    { ParamId::BASS2_CUTOFF,  420.0f },
                    { ParamId::BASS2_RESO,    0.55f },
                    { ParamId::SWING,         0.18f },
                    { ParamId::DELAY_SYNC,    4.0f  }, // 1/16
                    { ParamId::DELAY_MIX,     0.15f },
                    { ParamId::REVERB_MIX,    0.10f },
                    { ParamId::TIGHT,         1.0f  },
                },
                7.4f  // loudness trim (dB) to kLoudnessTargetLufs
            },
        };
        return presets;
    }
}
