#pragma once
#include <JuceHeader.h>
#include <cmath>
#include "../core/ParamIds.h"
#include "../core/ParamText.h"

// Editor-side value text. Parameters the host also sees go through ParamText, so the
// knob label, the HUD and the DAW show the same number; ids that are not host parameters
// (UI-only knobs) fall back to percent for 0..1 values.
namespace MusicalUnits
{
    inline juce::String hzToNoteName(double hz) { return ParamText::hzToNoteName(hz); }

    inline bool isPlainAmount(const ParamText::Spec& s, double val)
    {
        return s.kind == ParamText::Kind::Percent && (val < 0.0 || val > 1.0);
    }

    inline juce::String format(const juce::String& paramId, double val)
    {
        const ParamText::Spec s = ParamText::specFor(paramId);
        if (isPlainAmount(s, val)) return juce::String(val, 2);
        juce::String t = ParamText::toText(s, static_cast<float>(val));
        if (paramId == ParamId::MASTER_DRIVE && s.driveSlope * val > 1.0) // more than +6 dB into the shaper
            t << " [MACKIE SAT]";
        return t;
    }

    // Compact value+unit formatter for in-place knob labels (rounded, no long decimals)
    inline juce::String formatCompact(const juce::String& paramId, double val)
    {
        const ParamText::Spec s = ParamText::specFor(paramId);
        if (isPlainAmount(s, val)) return juce::String(static_cast<int>(std::round(val)));
        return ParamText::toCompactText(s, static_cast<float>(val));
    }

    // Shared HUD notification hook (UI thread only) so hovering/dragging any DjKnob
    // displays its live engineering readout & morphing DSP curve inside the top CRT.
    struct HudState
    {
        juce::String text;
        juce::String activeParamId;
        double       lastUpdateMs = 0.0;
    };

    inline HudState& hud()
    {
        static HudState s;
        return s;
    }

    inline void publishHud(const juce::String& label, const juce::String& paramId, double val)
    {
        hud().text = label.toUpperCase() + " // " + format(paramId, val);
        hud().activeParamId = paramId;
        hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
    }
} // namespace MusicalUnits
