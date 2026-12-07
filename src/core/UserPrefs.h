#pragma once
#include <JuceHeader.h>
#include <algorithm>

// Global per-user UI preferences (Theme, VIZ mode, Window Zoom) persisted across
// plugin instances and DAW sessions in OldSchoolBox/OldSchoolBox.settings, plus the
// standard user presets folder (~/Documents/OldSchoolBox/Presets).
namespace UserPrefs
{
    struct Data
    {
        int    themeIdx              = 0;
        int    vizMode               = 0;     // VIZ_OFF by default (photosensitivity-safe)
        double zoom                  = 0.0;   // 0.0 = auto-fit primary display
        int    knobStyle             = 0;     // 0=Classic, 1=Metallic Dot, 2=Vintage Fluted
        bool   vizDisclaimerAccepted = false;
        bool   autoConnectMidiIn     = true;
    };

    inline juce::PropertiesFile::Options makeOptions()
    {
        juce::PropertiesFile::Options opts;
        opts.applicationName     = "OldSchoolBox";
        opts.filenameSuffix      = ".settings";
        opts.folderName          = "OldSchoolBox";
        opts.osxLibrarySubFolder = "Application Support";
        opts.commonToAllUsers    = false;
        opts.storageFormat       = juce::PropertiesFile::storeAsXML;
        return opts;
    }

    inline juce::File defaultSettingsFile()
    {
        return makeOptions().getDefaultFile();
    }

    inline juce::File userPresetsDir()
    {
        return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                   .getChildFile("OldSchoolBox")
                   .getChildFile("Presets");
    }

    inline juce::File userThemesDir()
    {
        return juce::File::getSpecialLocation(juce::File::userDocumentsDirectory)
                   .getChildFile("OldSchoolBox")
                   .getChildFile("Themes");
    }

    inline Data load(const juce::File& file = defaultSettingsFile(), int maxThemes = 18)
    {
        Data d;
        if (!file.existsAsFile())
            return d;
        juce::PropertiesFile props(file, makeOptions());
        d.themeIdx              = std::clamp(props.getIntValue("themeIdx",  d.themeIdx),  0, std::max(0, maxThemes - 1));
        d.vizMode               = std::clamp(props.getIntValue("vizMode",   d.vizMode),   0, 4);
        d.knobStyle             = std::clamp(props.getIntValue("knobStyle", d.knobStyle), 0, 2);
        d.vizDisclaimerAccepted = props.getBoolValue("vizDisclaimerAccepted", false);
        d.autoConnectMidiIn     = props.getBoolValue("autoConnectMidiIn", true);
        if (!d.vizDisclaimerAccepted)
            d.vizMode = 0;
        const double z = props.getDoubleValue("zoom", 0.0);
        d.zoom = (z >= 0.65 && z <= 2.00) ? z : 0.0;
        return d;
    }

    inline void save(const Data& d, const juce::File& file = defaultSettingsFile(), int maxThemes = 18)
    {
        juce::PropertiesFile props(file, makeOptions());
        props.setValue("themeIdx",              std::clamp(d.themeIdx,  0, std::max(0, maxThemes - 1)));
        props.setValue("vizMode",               std::clamp(d.vizMode,   0, 4));
        props.setValue("knobStyle",             std::clamp(d.knobStyle, 0, 2));
        props.setValue("vizDisclaimerAccepted", d.vizDisclaimerAccepted);
        props.setValue("autoConnectMidiIn",     d.autoConnectMidiIn);
        if (d.zoom >= 0.65 && d.zoom <= 2.00)
            props.setValue("zoom", d.zoom);
        props.saveIfNeeded();
    }

    inline void saveTheme(int themeIdx, int maxThemes = 18)
    {
        auto d = load(defaultSettingsFile(), maxThemes);
        d.themeIdx = std::clamp(themeIdx, 0, std::max(0, maxThemes - 1));
        save(d, defaultSettingsFile(), maxThemes);
    }

    inline void saveKnobStyle(int knobStyle)
    {
        auto d = load();
        d.knobStyle = std::clamp(knobStyle, 0, 2);
        save(d);
    }

    inline void saveVizMode(int vizMode)
    {
        auto d = load();
        d.vizMode = std::clamp(vizMode, 0, 4);
        save(d);
    }

    inline void saveVizDisclaimerAccepted(bool accepted)
    {
        auto d = load();
        d.vizDisclaimerAccepted = accepted;
        if (!accepted) d.vizMode = 0;
        save(d);
    }

    inline void saveZoom(double zoom)
    {
        if (zoom < 0.65 || zoom > 2.00) return;
        auto d = load();
        d.zoom = zoom;
        save(d);
    }

    inline void saveAutoConnectMidiIn(bool enabled)
    {
        auto d = load();
        d.autoConnectMidiIn = enabled;
        save(d);
    }
} // namespace UserPrefs
