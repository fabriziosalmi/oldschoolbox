#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <cmath>
#include "ParamIds.h"

// Text for every float parameter, in the units the DSP actually uses.
// One source for the host (VST3/AU getText and typed-value entry) and for the editor HUD/knob
// labels, so Cubase, Live, Logic and the plug-in window always show the same number.
//
// Every mapping below is read from the DSP, not chosen for looks:
//   decays, SC release, delay time  seconds (voices use them as time constants)  -> ms / s
//   vol_N, sampler volumes, master  linear gain applied to the bus                 -> dB
//   master drive                    pre-shaper gain 1 + 7.5a   (MasterDrive.h)      -> dB
//   perc1 drive                     pre-shaper gain 1 + 5a     (Perc1Voice.h)       -> dB
//   kick drive                      valve-stage gain 1 + 11a   (KickVoice.h)        -> dB
//   DJ wash                         LP 18 kHz*(160/18000)^a, HP 35 Hz*215^a, bypass |a| <= 0.012
//                                   (PluginProcessor.cpp master isolator)
// Anything else on a 0..1 range is an amount and reads as percent.
namespace ParamText
{
    enum class Kind { Percent, Hz, Cutoff, Seconds, Gain, Pan, DjFilter, Drive, Db };

    struct Spec
    {
        Kind  kind       = Kind::Percent;
        float driveSlope = 0.0f;  // Drive only: pre-shaper gain = 1 + driveSlope * amount
        int   hzDecimals = 0;     // Hz only: matches the parameter step, so the text is the exact value
        bool  defaultMs  = false; // Seconds only: bare numbers default to milliseconds (e.g. SC_HOLD 0..80 ms)
    };

    inline Spec specFor(const juce::String& id)
    {
        using namespace ParamId;
        if (id == KICK_TUNE)
            return { Kind::Hz, 0.0f, 1 }; // 0.1 Hz step
        if (id == SNARE_TUNE || id == TOM_TUNE || id == PERC1_TUNE || id == PERC2_TUNE || id == SC_SHELF_HZ)
            return { Kind::Hz };          // 1 Hz step
        if (id == BASS1_CUTOFF || id == BASS2_CUTOFF)
            return { Kind::Cutoff };
        if (id == SC_HOLD)
            return { Kind::Seconds, 0.0f, 0, true };
        if (id == KICK_DECAY || id == SNARE_DECAY || id == HATS_DECAY || id == TOM_DECAY
            || id == PERC1_DECAY || id == PERC2_DECAY || id == BASS1_DECAY || id == BASS2_DECAY
            || id == SC_RELEASE || id == DELAY_TIME)
            return { Kind::Seconds };
        if (id == MASTER_LIM_CEIL || id == MASTER_LIM_TRIM)
            return { Kind::Db };
        if (id.startsWith("vol_") || id == CHAOS_VOL || id == CHAOS_B_VOL || id == MASTER_VOL)
            return { Kind::Gain };
        if (id.startsWith("pan_"))
            return { Kind::Pan };
        if (id == DJ_FILTER)
            return { Kind::DjFilter };
        if (id == MASTER_DRIVE) return { Kind::Drive, 7.5f };
        if (id == PERC1_DRIVE)  return { Kind::Drive, 5.0f };
        if (id == KICK_DRIVE)   return { Kind::Drive, 11.0f };
        return { Kind::Percent };
    }

    constexpr float kDjBypass   = 0.012f;  // same threshold the isolator uses to engage
    constexpr float kSilentGain = 1.0e-4f; // -80 dB and below reads as -inf
    constexpr float kDriveOff   = 0.005f;

    inline double djCutoffHz(double v)
    {
        const double a = std::abs(v);
        return v < 0.0 ? 18000.0 * std::pow(160.0 / 18000.0, a) : 35.0 * std::pow(215.0, a);
    }

    inline juce::String hzToNoteName(double hz)
    {
        if (hz <= 8.0) return {};
        static const char* names[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
        const int midi = std::clamp(static_cast<int>(std::llround(69.0 + 12.0 * std::log2(hz / 440.0))), 0, 127);
        return juce::String(names[midi % 12]) + juce::String((midi / 12) - 1);
    }

    inline juce::String hzText(double hz)
    {
        if (hz >= 1000.0) return juce::String(hz / 1000.0, 2) + " kHz";
        if (hz < 100.0)   return juce::String(hz, 1) + " Hz";
        return juce::String(static_cast<int>(std::lround(hz))) + " Hz";
    }

    inline juce::String dbText(double db, int decimals)
    {
        const double scale = std::pow(10.0, decimals);
        double r = std::round(db * scale) / scale;
        if (r == 0.0) r = 0.0; // "-0.0 dB" would parse back to a different step
        const juce::String n = decimals > 0 ? juce::String(r, decimals) : juce::String(static_cast<int>(r));
        return (r > 0.0 ? "+" : "") + n + " dB";
    }

    // Full text: what the host shows and what typed entry must give back.
    inline juce::String toText(const Spec& s, float value)
    {
        const double v = value;
        switch (s.kind)
        {
            case Kind::Hz:
            {
                // The note is named from the printed number, so typing the text back names the same note.
                const double scale = std::pow(10.0, s.hzDecimals);
                const double shown = std::round(v * scale) / scale;
                const juce::String note = hzToNoteName(shown);
                const juce::String hz = s.hzDecimals > 0 ? juce::String(shown, s.hzDecimals)
                                                         : juce::String(static_cast<int>(shown));
                return hz + " Hz" + (note.isEmpty() ? juce::String() : " (" + note + ")");
            }
            case Kind::Cutoff:  return hzText(v);
            case Kind::Seconds:
            {
                const double ms = v * 1000.0;
                if (std::lround(ms) >= 1000) return juce::String(v, 2) + " s";
                return juce::String(static_cast<int>(std::lround(ms))) + " ms";
            }
            case Kind::Gain:
                return v <= kSilentGain ? juce::String("-inf dB") : dbText(20.0 * std::log10(v), 1);
            case Kind::Pan:
            {
                const int p = static_cast<int>(std::lround((v - 0.5) * 200.0));
                if (p == 0) return "C";
                return (p < 0 ? "L " : "R ") + juce::String(std::abs(p)) + "%";
            }
            case Kind::DjFilter:
                if (std::abs(v) <= kDjBypass) return "BYPASS";
                return (v < 0.0 ? "LP " : "HP ") + hzText(djCutoffHz(v));
            case Kind::Drive:
                if (v < kDriveOff) return "Off";
                return dbText(20.0 * std::log10(1.0 + s.driveSlope * v), 1);
            case Kind::Db:
                return dbText(v, 1);
            case Kind::Percent:
            default:
                return juce::String(static_cast<int>(std::lround(v * 100.0))) + "%";
        }
    }

    // Short text for knob labels and hosts that ask for few characters.
    inline juce::String toCompactText(const Spec& s, float value)
    {
        const double v = value;
        switch (s.kind)
        {
            case Kind::Hz:      return juce::String(static_cast<int>(std::lround(v))) + " Hz";
            case Kind::Cutoff:
                if (v >= 10000.0) return juce::String(static_cast<int>(std::lround(v / 1000.0))) + " kHz";
                if (v >= 1000.0)  return juce::String(v / 1000.0, 1) + " kHz";
                return juce::String(static_cast<int>(std::lround(v))) + " Hz";
            case Kind::Gain:
                return v <= kSilentGain ? juce::String("-inf") : dbText(20.0 * std::log10(v), 0);
            case Kind::DjFilter:
            {
                if (std::abs(v) <= kDjBypass) return "BYP";
                const double fc = djCutoffHz(v);
                if (fc >= 10000.0) return juce::String(static_cast<int>(std::lround(fc / 1000.0))) + "k";
                if (fc >= 1000.0)  return juce::String(fc / 1000.0, 1) + "k";
                return juce::String(static_cast<int>(std::lround(fc))) + " Hz";
            }
            case Kind::Drive:
                if (v < kDriveOff) return "Off";
                return dbText(20.0 * std::log10(1.0 + s.driveSlope * v), 0);
            case Kind::Db:
                return dbText(v, 1);
            case Kind::Seconds:
            case Kind::Pan:
            case Kind::Percent:
            default:
                return toText(s, value);
        }
    }

    // Host entry point: full text when it fits, else the compact form, else truncated.
    inline juce::String hostText(const Spec& s, float value, int maxLen)
    {
        juce::String t = toText(s, value);
        if (maxLen > 0 && t.length() > maxLen)
        {
            t = toCompactText(s, value);
            if (t.length() > maxLen) t = t.substring(0, maxLen);
        }
        return t;
    }

    // ── Typed-value parsing ──────────────────────────────────────────────
    // Accepts what toText prints plus the usual shorthands: "450", "450 ms", "0.45 s", "1,5 s",
    // "1.2k", "A1" / "C#2" (tunes), "-6", "-inf", "L 30", "R30", "C", "LP 800", "HP 2k", "off".
    struct Parsed
    {
        bool         ok = false;
        double       number = 0.0;
        juce::String prefix; // lower-case text before the number
        juce::String suffix; // lower-case text after the number
    };

    inline Parsed parse(const juce::String& text)
    {
        Parsed r;
        const juce::String s = text.trim().replaceCharacter(',', '.');
        const int n = s.length();
        auto isDigit = [&](int i) { return i < n && s[i] >= '0' && s[i] <= '9'; };
        int i = 0;
        for (; i < n; ++i)
        {
            if (isDigit(i)) break;
            if ((s[i] == '-' || s[i] == '+' || s[i] == '.') && (isDigit(i + 1) || (s[i + 1] == '.' && isDigit(i + 2))))
                break;
        }
        if (i >= n) { r.prefix = s.toLowerCase(); return r; }
        int j = i;
        if (s[j] == '-' || s[j] == '+') ++j;
        while (isDigit(j)) ++j;
        if (j < n && s[j] == '.') { ++j; while (isDigit(j)) ++j; }
        r.number = s.substring(i, j).getDoubleValue();
        r.prefix = s.substring(0, i).trim().toLowerCase();
        r.suffix = s.substring(j).trim().toLowerCase();
        r.ok = std::isfinite(r.number);
        return r;
    }

    inline bool noteToHz(const juce::String& prefixLower, double octave, double& hz)
    {
        if (prefixLower.isEmpty() || prefixLower.length() > 2) return false;
        static const int semis[7] = { 9, 11, 0, 2, 4, 5, 7 }; // a b c d e f g
        const juce::juce_wchar c = prefixLower[0];
        if (c < 'a' || c > 'g') return false;
        int pc = semis[c - 'a'];
        if (prefixLower.length() == 2)
        {
            if (prefixLower[1] == '#')      ++pc;
            else if (prefixLower[1] == 'b') --pc;
            else return false;
        }
        if (octave != std::floor(octave)) return false;
        const double midi = (octave + 1.0) * 12.0 + pc;
        hz = 440.0 * std::pow(2.0, (midi - 69.0) / 12.0);
        return true;
    }

    inline double hzFrom(const Parsed& p)
    {
        return (p.suffix.startsWith("k")) ? p.number * 1000.0 : p.number;
    }

    // Returns the plain (denormalised) value; JUCE clamps and snaps it to the parameter range.
    inline float fromText(const Spec& s, const juce::String& text, float fallback)
    {
        const Parsed p = parse(text);
        const juce::String all = text.trim().toLowerCase();
        switch (s.kind)
        {
            case Kind::Hz:
            {
                double hz = 0.0;
                if (p.ok && noteToHz(p.prefix, p.number, hz)) return static_cast<float>(hz);
                if (p.ok && p.prefix.isEmpty()) return static_cast<float>(hzFrom(p));
                return fallback;
            }
            case Kind::Cutoff:
                return (p.ok && p.prefix.isEmpty()) ? static_cast<float>(hzFrom(p)) : fallback;
            case Kind::Seconds:
            {
                if (!p.ok || p.prefix.isNotEmpty()) return fallback;
                if (p.suffix.startsWith("ms")) return static_cast<float>(p.number / 1000.0);
                if (p.suffix.startsWith("s"))  return static_cast<float>(p.number);
                // Bare number: sub-second params (SC_HOLD) default to ms; others treat < 10 as seconds.
                if (s.defaultMs)
                    return static_cast<float>(p.number / 1000.0);
                return static_cast<float>(p.number < 10.0 ? p.number : p.number / 1000.0);
            }
            case Kind::Gain:
                if (all.contains("inf")) return 0.0f;
                if (!p.ok || p.prefix.isNotEmpty()) return fallback;
                return static_cast<float>(std::pow(10.0, p.number / 20.0));
            case Kind::Pan:
            {
                if (all == "c" || all.startsWith("cent")) return 0.5f;
                if (!p.ok) return fallback;
                const juce::String side = p.prefix.isNotEmpty() ? p.prefix : p.suffix;
                double pct = std::abs(p.number);
                if (side.startsWith("l"))      pct = -pct;
                else if (side.startsWith("r")) pct = +pct;
                else                           pct = p.number; // signed: -100 = left, +100 = right
                return static_cast<float>(0.5 + pct / 200.0);
            }
            case Kind::DjFilter:
            {
                if (all.startsWith("byp") || all == "off") return 0.0f;
                if (!p.ok) return fallback;
                const bool lp = p.prefix.startsWith("lp") || p.prefix.startsWith("low");
                const bool hp = p.prefix.startsWith("hp") || p.prefix.startsWith("high");
                if (!lp && !hp)
                    return (p.prefix.isEmpty() && p.suffix.isEmpty() && std::abs(p.number) <= 1.0)
                               ? static_cast<float>(p.number) : fallback; // raw -1..1 position
                const double fc = std::max(1.0, hzFrom(p));
                const double a = lp ? std::log(fc / 18000.0) / std::log(160.0 / 18000.0)
                                    : std::log(fc / 35.0) / std::log(215.0);
                return static_cast<float>((lp ? -1.0 : 1.0) * std::clamp(a, 0.0, 1.0));
            }
            case Kind::Drive:
                if (all == "off") return 0.0f;
                if (!p.ok || p.prefix.isNotEmpty()) return fallback;
                return static_cast<float>(std::max(0.0, (std::pow(10.0, p.number / 20.0) - 1.0) / s.driveSlope));
            case Kind::Db:
                return (p.ok && p.prefix.isEmpty()) ? static_cast<float>(p.number) : fallback;
            case Kind::Percent:
            default:
                return (p.ok && p.prefix.isEmpty()) ? static_cast<float>(p.number / 100.0) : fallback;
        }
    }

    inline juce::AudioParameterFloatAttributes attributes(const juce::String& id, float defaultValue)
    {
        const Spec s = specFor(id);
        return juce::AudioParameterFloatAttributes()
            .withStringFromValueFunction([s](float v, int maxLen) { return hostText(s, v, maxLen); })
            .withValueFromStringFunction([s, defaultValue](const juce::String& t) { return fromText(s, t, defaultValue); });
    }
} // namespace ParamText
