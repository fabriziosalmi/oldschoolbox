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
    static constexpr int MASTER_H = 124;

    inline constexpr int px(int gridUnits) noexcept { return gridUnits * UNIT; }

    struct TopBar
    {
        static constexpr int pillY = 4;
        static constexpr int pillH = 20;

        juce::Rectangle<int> undo, redo, help;
        juce::Rectangle<int> wav, mid, init, update;
        juce::Rectangle<int> midi, theme, viz, autoBtn;
        juce::Rectangle<int> autoMut, autoDrift;
        juce::Rectangle<float> editGroupPill, exportGroupPill, autoGroupPill;

        static TopBar compute(int coreX, int coreW) noexcept
        {
            TopBar t {};
            t.undo    = { 148, pillY, 24, pillH };
            t.redo    = { t.undo.getRight() + 4, pillY, 24, pillH };
            t.help    = { t.redo.getRight() + 4, pillY, 24, pillH };
            t.editGroupPill = { 146.0f, 3.0f, 80.0f, static_cast<float>(pillH) };

            t.wav     = { 236, pillY, 60, pillH };
            t.mid     = { t.wav.getRight() + 4, pillY, 60, pillH };
            t.exportGroupPill = { 234.0f, 3.0f, 128.0f, static_cast<float>(pillH) };

            t.init    = { 368, pillY, 56, pillH };
            t.update  = { coreX + coreW - 60, pillY, 60, pillH };

            t.midi    = { 856, pillY, 62, pillH };
            t.theme   = { t.midi.getRight() + 6, pillY, 84, pillH };
            t.viz     = { t.theme.getRight() + 6, pillY, 60, pillH };

            t.autoBtn   = { 1084, pillY, 42, pillH };
            t.autoMut   = { 1152, pillY, 20, pillH };
            t.autoDrift = { 1206, pillY, 20, pillH };
            t.autoGroupPill = { 1082.0f, 3.0f, 158.0f, static_cast<float>(pillH) };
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

        static BottomBay compute(int totalW, int modY, int modH) noexcept
        {
            BottomBay b {};
            // 3 symmetric columns aligned 1:1 with Ch 1-4 | Center HUD | Ch 5-8
            b.samplerABay = { 12.0f,  static_cast<float>(modY), 412.0f, static_cast<float>(modH) };
            b.masterBay   = { 432.0f, static_cast<float>(modY), 416.0f, static_cast<float>(modH) };
            b.samplerBBay = { 856.0f, static_cast<float>(modY), static_cast<float>(totalW - 868), static_cast<float>(modH) };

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
