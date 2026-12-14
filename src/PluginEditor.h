#pragma once
#include <JuceHeader.h>
#include <cstddef>
#include "PluginProcessor.h"
#include "ui/StepGrid.h"
#include "ui/ProHudOverlay.h"
#include "ui/SpaceLookAndFeel.h"
#include "ui/DjKnob.h"

class DragExportButton : public juce::TextButton
{
public:
    std::function<juce::File()> onGenerateFile;

    void mouseDown(const juce::MouseEvent& e) override
    {
        dragStarted = false;
        didExternalDrag = false;
        juce::TextButton::mouseDown(e);
    }
    void mouseDrag(const juce::MouseEvent& e) override
    {
        if (!dragStarted && e.mods.isLeftButtonDown() && !e.mods.isRightButtonDown()
            && e.getDistanceFromDragStart() > 4 && onGenerateFile)
        {
            dragStarted = true;
            didExternalDrag = true;
            const auto f = onGenerateFile();
            if (f.existsAsFile())
                juce::DragAndDropContainer::performExternalDragDropOfFiles({ f.getFullPathName() }, false, this);
        }
    }
    void mouseUp(const juce::MouseEvent& e) override
    {
        const bool suppressClick = didExternalDrag;
        dragStarted = false;
        didExternalDrag = false;
        if (suppressClick)
        {
            setState(juce::Button::buttonNormal);
            return;
        }
        juce::TextButton::mouseUp(e);
    }
private:
    bool dragStarted = false;
    bool didExternalDrag = false;
};

class OldSchoolBoxView : public juce::Component,
                         public juce::Timer,
                         public juce::FileDragAndDropTarget
{
public:
    explicit OldSchoolBoxView(OldSchoolBoxProcessor&);
    ~OldSchoolBoxView() override;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    void timerCallback() override;
    bool keyPressed(const juce::KeyPress& key) override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    bool isInterestedInFileDrag(const juce::StringArray& files) override;
    void filesDropped(const juce::StringArray& files, int x, int y) override;

    static int baseWidth()  { return StepGrid::preferredWidth(); }
    static int baseHeight() { return TITLE_H + StepGrid::preferredHeight() + MASTER_H; }
    void skipBootAnimation() { bootDone = true; }
    const SpaceColours::InstanceContext& getInstanceContext() const noexcept { return uiCtx; }
    void syncInstanceThemeFromProcessor(bool force = false);

private:
    static std::size_t idx(int i) { return static_cast<std::size_t>(i); }

    static constexpr int TITLE_H    = 26;
    static constexpr int MASTER_H   = 154; // 142px inner card height = exact match with Ch 1-8 strips
    static constexpr int MK_SZ      = 48;  // Big uniform Master FX knobs
    static constexpr int CK_SZ      = 46;  // Big Chaos Sampler knobs inside Center Screen

    OldSchoolBoxProcessor& processorRef;
    SpaceColours::InstanceContext uiCtx;
    uint32_t lastSyncedThemeGen = 0;
    SpaceLookAndFeel spaceLnf;
    StepGrid stepGrid;
    ProHudOverlay proHudOverlay;
    juce::String activeTopHint;
    juce::Image spaceLogo;
    juce::Image noiseTile;
    std::unique_ptr<juce::FileChooser> wavChooser;
    std::unique_ptr<juce::FileChooser> themeChooser;

    // Master FX knobs (0=DRIVE, 1=SIZE, 2=VERB, 3=COMP, 4=TIME, 5=FDBK, 6=MIX, 7=WASH)
    struct MasterKnob {
        std::unique_ptr<DjKnob> knob;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> att;
        juce::String label;
    };
    std::array<MasterKnob, 8> masterKnobs;
    std::unique_ptr<juce::Slider> masterVolFader;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> masterVolAttachment;

    // Chaos Sample Bus A & B controls (symmetric bottom-left & bottom-right 424px bays)
    juce::TextButton chaosEnableButton, chaosBEnableButton;
    juce::TextButton chaosOpenButton, chaosBOpenButton;
    juce::TextButton samplerMuteBtn[2];
    juce::TextButton samplerSoloBtn[2];
    juce::TextButton samplerFxBtn[2];
    std::array<int, 2> lastSamplerFxType { SlotOneShotFx::DubThrow, SlotOneShotFx::DubThrow };
    void showSamplerFxMenu(int deckIdx);
    void showExportMenu();
    juce::TextButton samplerStopBtn[2];
    juce::TextButton samplerWavBtn[2];
    juce::TextButton samplerDuckBtn[2];
    juce::TextButton samplerCleanBtn[2];
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> samplerDuckAtt[2];
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> samplerCleanAtt[2];
    juce::TextButton chaosTrigButton;
    juce::TextButton chaosLoopButton;
    juce::TextButton chaosRevButton;
    juce::TextButton chaosStutButton;
    juce::TextButton chaosSpiralButton;
    juce::TextButton chaosBankButton;
    juce::TextButton chaosWavButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> chaosEnableAttachment, chaosBEnableAttachment;
    std::array<MasterKnob, 4> chaosKnobs;  // Sampler A: DENS, GATE, GRIT, PTCH
    std::array<MasterKnob, 4> chaosBKnobs; // Sampler B: DENS, GATE, GRIT, PTCH
    std::unique_ptr<juce::Slider> chaosVolFader, chaosBVolFader;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> chaosVolAttachment, chaosBVolAttachment;

    bool masterFlipped = false;
    juce::TextButton masterFlipButton;
    juce::TextButton masterFxBypassButton;
    juce::TextButton masterLimButton;
    juce::TextButton masterMonoCheckButton;
    juce::TextButton masterDimButton;
    juce::TextButton masterPanicButton;
    juce::TextButton masterDrivePostButton;
    juce::TextButton masterClipButton;
    juce::TextButton masterCompMixButton;
    juce::TextButton masterScButton;
    void showSidechainMenu(juce::Component* target);
    void showLimiterMenu();
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> masterFxBypassAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> masterLimAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> masterMonoCheckAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> masterDimAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> masterDrivePostAtt;

    // Master FX extra controls + Top-bar THEME switch
    juce::TextButton dubThrowButton;
    juce::TextButton spiralButton;
    std::unique_ptr<DjKnob> spiralDriveKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> spiralDriveAttachment;
    juce::TextButton monoSubButton;
    juce::TextButton killSubButton;
    juce::TextButton isoLowButton, isoMidButton, isoHighButton;
    juce::TextButton themeButton;
    juce::TextButton vizButton;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> monoSubAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> isoLowAtt, isoMidAtt, isoHighAtt;

    // Live performance controls
    std::array<juce::TextButton, Scenes::COUNT> sceneButtons;
    juce::TextButton revertButton;
    juce::TextButton qntButton;
    DragExportButton dragWavButton;
    DragExportButton dragMidiButton;
    juce::TextButton undoButton;
    juce::TextButton redoButton;
    juce::TextButton helpButton;
    juce::TextButton settingsButton;
    juce::TextButton updateButton;
    juce::String     updateDownloadUrl;
    juce::TextButton fillButton;
    juce::TextButton syncButton;
    juce::TextButton initButton;
    juce::TextButton midiOutButton;
    juce::TextButton tightButton;
    juce::TextButton autoButton;
    std::unique_ptr<DjKnob> autoMutKnob, autoDriftKnob;
    std::unique_ptr<juce::FileChooser> ioChooser;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> midiOutAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> tightAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> autoMutAttachment;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> autoDriftAttachment;

    int lastDrawnActive = -1;
    int lastDrawnQueued = -2;
    bool lastDrawnRevertQueued = false;
    int64_t lastDrawnFillBar = -2;
    int lastDrawnSyncDiv = -1;
    int lastDrawnChaosBank = -1;
    int lastDrawnChaosBBank = -1;
    bool lastAutoExpanded = false;
    int activeSamplerDeck = 0; // 0 = SAMPLER A, 1 = SAMPLER B
    ChaosSampleBus& activeSamplerBus() { return activeSamplerDeck == 1 ? processorRef.chaosBusB : processorRef.chaosBus; }
    const char* activeSamplerBankId() const { return activeSamplerDeck == 1 ? ParamId::CHAOS_B_BANK : ParamId::CHAOS_BANK; }
    const char* activeSamplerEnableId() const { return activeSamplerDeck == 1 ? ParamId::CHAOS_B_ENABLE : ParamId::CHAOS_ENABLE; }
    void setActiveSamplerDeck(int idx);
    float masterMeterL = 0.0f, masterMeterR = 0.0f;
    float masterPeakHoldL = 0.0f, masterPeakHoldR = 0.0f;
    int   masterPeakTicksL = 0, masterPeakTicksR = 0;
    int   masterLoudnessMode = 0; // 0=LUFS-S, 1=LUFS-M, 2=LUFS-I, 3=dBTP max
    bool  masterClipLatched  = false;
    double bootStartMs = 0.0;
    bool   bootDone    = false;
    SpaceColours::NegativeInvertEffect negativeFx;
    bool   negativeEffectAttached = false;
    uint32_t lastMidiInCount = 0;
    int      midiInFlashTicks = 0;
    int      lastDisplayedQntMode = -1;
    bool     autoConnectMidiIn = true;
    int      midiPollTick = 0;
    juce::Array<juce::MidiDeviceInfo> knownMidiInputs;

    juce::Rectangle<int> patLenBoxRect() const;
    void layoutChaosControls();
    void updateSyncLabel();
    void updateChaosBankLabel();
    void updateMasterFaceVisibility();
    void refreshSceneVisuals();
    void syncAllGhosts();
    void toggleProHud(bool open);
    bool lastViewActive = true;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OldSchoolBoxView)
};

class OldSchoolBoxEditor : public juce::AudioProcessorEditor
{
public:
    explicit OldSchoolBoxEditor(OldSchoolBoxProcessor&);
    ~OldSchoolBoxEditor() override = default;

    void resized() override;
    bool keyPressed(const juce::KeyPress& key) override;
    void skipBootAnimation() { view.skipBootAnimation(); }

private:
    OldSchoolBoxView view;
    bool   prefsReady    = false;
    double lastSavedZoom = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(OldSchoolBoxEditor)
};
