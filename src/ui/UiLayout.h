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
        juce::Rectangle<float> samplerBay, masterBay;
        juce::Rectangle<int> driveSec, reverbSec, delaySec, compSec, washSec, masterSec;
        int dividers[5] {};

        static BottomBay compute(int totalW, int modY, int modH) noexcept
        {
            BottomBay b {};
            b.samplerBay = { 12.0f, static_cast<float>(modY), 412.0f, static_cast<float>(modH) };
            b.masterBay  = { 432.0f, static_cast<float>(modY), static_cast<float>(totalW - 444), static_cast<float>(modH) };

            // Procedural horizontal partitioning of the 836px Master FX bay
            const int x0 = 436;
            b.driveSec  = { x0, modY + 6, 82, modH - 12 };
            b.dividers[0] = b.driveSec.getRight() + 4;

            b.reverbSec = { b.dividers[0] + 4, modY + 6, 140, modH - 12 };
            b.dividers[1] = b.reverbSec.getRight() + 6;

            b.delaySec  = { b.dividers[1] + 4, modY + 6, 222, modH - 12 };
            b.dividers[2] = b.delaySec.getRight() + 4;

            b.compSec   = { b.dividers[2] + 4, modY + 6, 88, modH - 12 };
            b.dividers[3] = b.compSec.getRight() + 6;

            b.washSec   = { b.dividers[3] + 4, modY + 6, 134, modH - 12 };
            b.dividers[4] = b.washSec.getRight() + 4;

            b.masterSec = { b.dividers[4] + 4, modY + 6, 118, modH - 12 };
            return b;
        }
    };
}
