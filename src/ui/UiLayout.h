#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

// Procedural 4px/8px grid layout engine for OldSchoolBox MKII (1280x740 base canvas).
// All section bays, dividers, and top/bottom utility controls derive from base units
// rather than scattered pixel magic numbers.
namespace UiLayout
{
    static constexpr int UNIT    = 4;
    static constexpr int PAD     = 8;
    static constexpr int GAP     = 8;
    static constexpr int TITLE_H = 28;
    static constexpr int MASTER_H = 154;

    inline constexpr int px(int gridUnits) noexcept { return gridUnits * UNIT; }

    struct TopBar
    {
        static constexpr int pillY = 4;
        static constexpr int pillH = 20;

        juce::Rectangle<int> update, init, undo, redo;
        juce::Rectangle<int> wav, autoBtn, autoMut, autoDrift;
        juce::Rectangle<int> settings, help;
        juce::Rectangle<float> editGroupPill, autoGroupPill;

        static TopBar compute(int /*coreX*/, int /*coreW*/, bool autoExpanded = false) noexcept
        {
            TopBar t {};
            // Left Pillar (0..428): Brand + version | PRESET | Undo/Redo
            t.update = { 108, pillY, 50, pillH };
            t.init   = { 168, pillY, 72, pillH };
            t.undo   = { 250, pillY, 24, pillH };
            t.redo   = { t.undo.getRight() + 4, pillY, 24, pillH };
            t.editGroupPill = { 248.0f, 3.0f, 56.0f, static_cast<float>(pillH) };

            // Right Pillar (852..1280): EXPORT | AUTO (expands MUT/DRF only when ON) | SYS | ? | Invader
            t.wav       = { 860, pillY, 76, pillH };
            t.autoBtn   = { 948, pillY, 46, pillH };
            t.autoMut   = { 1024, pillY, 20, pillH };
            t.autoDrift = { 1078, pillY, 20, pillH };
            t.autoGroupPill = autoExpanded
                ? juce::Rectangle<float>(946.0f, 3.0f, 160.0f, static_cast<float>(pillH))
                : juce::Rectangle<float>(946.0f, 3.0f,  50.0f, static_cast<float>(pillH));

            t.settings = { 1184, pillY, 28, pillH };
            t.help     = { 1218, pillY, 26, pillH };
            return t;
        }
    };

    struct BottomBay
    {
        juce::Rectangle<float> samplerABay, masterBay, samplerBBay;
        juce::Rectangle<int> driveSec, compSec, washSec, masterOutSec;
        juce::Rectangle<int> reverbSec, delaySec;
        int divA[3] {}; // Face A dividers inside masterBay
        int divB[2] {}; // Face B dividers inside masterBay

        static BottomBay compute(int /*totalW*/, int modY, int modH) noexcept
        {
            BottomBay b {};
            // Exact 1:1 X and Width parity with StepGrid::stripRect (4..428 | 432..848 | 852..1276)
            b.samplerABay = { 4.0f,   static_cast<float>(modY), 424.0f, static_cast<float>(modH) };
            b.masterBay   = { 432.0f, static_cast<float>(modY), 416.0f, static_cast<float>(modH) };
            b.samplerBBay = { 852.0f, static_cast<float>(modY), 424.0f, static_cast<float>(modH) };

            // Center MASTER bay: Face A [DRIVE | COMP | WASH] + always-visible [MASTER OUT]
            b.driveSec     = { 436, modY + 6, 80, modH - 12 };
            b.divA[0]      = b.driveSec.getRight() + 2;
            b.compSec      = { b.divA[0] + 2, modY + 6, 88, modH - 12 };
            b.divA[1]      = b.compSec.getRight() + 2;
            b.washSec      = { b.divA[1] + 2, modY + 6, 136, modH - 12 };
            b.divA[2]      = b.washSec.getRight() + 4;
            b.masterOutSec = { b.divA[2] + 2, modY + 6, 92, modH - 12 };

            // Center MASTER bay: Face B [REVERB | DELAY] + always-visible [MASTER OUT]
            b.reverbSec    = { 436, modY + 6, 124, modH - 12 };
            b.divB[0]      = b.reverbSec.getRight() + 2;
            b.delaySec     = { b.divB[0] + 2, modY + 6, 184, modH - 12 };
            b.divB[1]      = b.divA[2];
            return b;
        }
    };
}
