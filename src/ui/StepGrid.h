#pragma once
#include <JuceHeader.h>
#include <cstddef>
#include <functional>
#include "../Sequencer.h"
#include "../core/VoiceBank.h"
#include "../core/VisualState.h"
#include "../core/OutputAnalyzer.h"
#include "../core/SequencerUndo.h"
#include "../core/MidiLearn.h"
#include "../core/ChaosSampleBus.h"
#include "../core/Chaosillator.h"
#include "SpaceLookAndFeel.h"
#include "../core/BeatLfo.h"
#include "../core/ChannelInsertFx.h"
#include "../core/SlotOneShotFx.h"
#include "../core/ChannelPatternPresets.h"
#include "ParamPanel.h"
#include "DjKnob.h"

class StepGrid : public juce::Component,
                 public juce::SettableTooltipClient,
                 public juce::Timer
{
public:
    enum class CoreScreen { Seq = 0, Matrix = 1, Mix = 2, Lfo = 3, Sampler = 4, ChaosXy = 5, Scope = 6 };

    using QuickSlotBank = std::array<std::array<ChannelPatternPresets::Slot, ChannelPatternPresets::SLOTS_PER_CH>, Sequencer::NUM_CHANNELS>;

    StepGrid(Sequencer& seq, VoiceBank& voices, juce::AudioProcessorValueTreeState& apvts,
             std::atomic<float>& bpm, std::atomic<bool>& internalPlay,
             std::atomic<bool>& hostPlaying, VisualState& visState,
             OutputAnalyzer& analyzer, SequencerUndo& undo,
             ChaosSampleBus& chaosBus,
             ChaosSampleBus& chaosBusB,
             Chaosillator& xy,
             BeatLfoBank& lfoBank,
             QuickSlotBank& quickSlotsRef,
             std::array<int, Sequencer::NUM_CHANNELS>& activeQuickSlotRef,
             MidiLearnManager* midiLearn = nullptr,
             ChannelInsertFx* channelFx = nullptr,
             SlotOneShotFx* slotFx = nullptr);
    ~StepGrid() override;

    void triggerMuteToggle(int ch);
    void setBpmNudgePtr(std::atomic<float>* p) { bpmNudgePtr = p; }
    void setSceneLock(juce::SpinLock* lock) noexcept { sceneLockPtr = lock; }
    void recordTapTempo();
    void syncGhosts(juce::AudioProcessorValueTreeState& apvts, const juce::ValueTree& savedState);

    int  getSelectedChannel() const { return selectedChannel; }
    void setSelectedChannel(int ch);
    void setActiveSampler(int idx);
    int  getActiveSampler() const { return activeSamplerIdx; }
    void setCoreScreen(CoreScreen s);
    CoreScreen getCoreScreen() const { return coreScreen; }
    void setChannelFlipped(int ch, bool flipped);
    int  getChannelParamCount(int ch) const;

    std::function<void(int)> onSelectedChannelChanged;
    std::function<void(int)> onActiveSamplerChanged;
    std::function<void(CoreScreen)> onCoreScreenChanged;
    std::function<void()> onOpenProHud;
    std::function<void(int)> onRequestPadLoadWav;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseMove(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    bool hitTest(int x, int y) override
    {
        const bool showPatLen = (coreScreen == CoreScreen::Seq || coreScreen == CoreScreen::Matrix
                                 || coreScreen == CoreScreen::Mix || coreScreen == CoreScreen::Lfo);
        if (showPatLen && x >= CORE_X + CORE_W - 162 && x < CORE_X + CORE_W && y >= 148 && y < 178)
            return false;
        return true;
    }
    void timerCallback() override;

    static constexpr int NUM_CH        = Sequencer::NUM_CHANNELS;
    static constexpr int VISIBLE_STEPS = 16;

    // ── MKII Mirror-Symmetric Cockpit Dimensions (1280 x 584) ──
    static constexpr int TOTAL_W       = 1280;
    static constexpr int TOTAL_H       = 584;  // 4 strips x 146 px
    static constexpr int STRIP_W       = 424;  // Expanded! Meter + Fader + M/S + 4x 54px Knobs!
    static constexpr int STRIP_H       = 146;
    static constexpr int CORE_X        = 432;
    static constexpr int CORE_W        = 416;
    static constexpr int KNOB_SZ       = 52;   // Uniform 52px knobs below taller 30px header!

    static int preferredWidth()  { return TOTAL_W; }
    static int preferredHeight() { return TOTAL_H; }

    // Exposed so OldSchoolBoxView can overlay Chaos controls inside the CHAOS screen cleanly
    juce::Rectangle<int> mainScreenRect() const { return { CORE_X + 10, 260, CORE_W - 20, 314 }; }
    void setInstanceContext(const SpaceColours::InstanceContext* ctx) noexcept { uiCtx = ctx; }
    void setOccludedByOverlay(bool occluded) noexcept { occludedByOverlay = occluded; }
    void refreshThemeColors();

private:
    static std::size_t idx(int i) { return static_cast<std::size_t>(i); }

    Sequencer& sequencer;
    VoiceBank& voiceBank;
    juce::AudioProcessorValueTreeState& apvtsRef;
    std::atomic<float>& bpmRef;
    std::atomic<bool>&  internalPlayRef;
    std::atomic<bool>&  hostPlayingRef;
    VisualState& visualState;
    OutputAnalyzer& analyzerRef;
    SequencerUndo& undoRef;
    ChaosSampleBus& chaosBusRef;
    ChaosSampleBus& chaosBusBRef;
    Chaosillator& chaosillatorRef;
    int activeSamplerIdx = 0;
    ChaosSampleBus& activeChaosBus() const { return activeSamplerIdx == 1 ? chaosBusBRef : chaosBusRef; }
    BeatLfoBank& lfoBankRef;
    MidiLearnManager* midiLearnRef = nullptr;

    // Cockpit state
    int        selectedChannel = 0;
    CoreScreen coreScreen      = CoreScreen::Seq;

    // Core Screen Tabs (SEQ | MATRX | MIX | LFO | SMPL | CHAOS | SCOPE) + PRO + Page + Copy/Paste + Acid
    juce::TextButton tabSeqBtn, tabMatrixBtn, tabMixBtn, tabLfoBtn, tabChaosBtn, tabChaosXyBtn, tabScopeBtn;
    juce::TextButton proHudBtn;
    juce::TextButton xyTargetBtn, xyModeBtn, xyHoldBtn, xyMixBtn, xyResetBtn;
    juce::TextButton smplDeckBtn;
    bool xyDragging = false;
    juce::TextButton hubVarBtn, hubRotLBtn, hubRotRBtn, hubEucBtn, hubRndBtn, hubClrBtn;
    juce::TextButton corePrevPageBtn, coreNextPageBtn;
    juce::TextButton coreCopyBtn, corePasteBtn;
    juce::TextButton acidRndBtn, acidScaleBtn;

    // Transport Play/Stop & Swing
    juce::TextButton playButton;
    std::unique_ptr<DjKnob> swingKnob;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> swingAttachment;

    // Per-channel strip controls: Vertical VOL Fader + M/S + FX1/FX2/LFO/VAR/H/LEN/RND/C + 4x 54px Knobs!
    std::array<juce::TextButton, NUM_CH> stripRndButtons;
    std::array<juce::TextButton, NUM_CH> stripClrButtons;
    std::array<juce::TextButton, NUM_CH> muteButtons;
    std::array<juce::TextButton, NUM_CH> soloButtons;
    std::array<juce::TextButton, NUM_CH> varButtons;
    std::array<juce::TextButton, NUM_CH> humButtons;
    std::array<juce::TextButton, NUM_CH> lenButtons;
    std::array<juce::TextButton, NUM_CH> lfoButtons;
    std::array<juce::TextButton, NUM_CH> flipButtons;
    std::array<bool, NUM_CH>             isFlipped {};
    std::array<std::unique_ptr<juce::Slider>, NUM_CH>                                         volFaders;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, NUM_CH> volAttachments;
    std::array<std::unique_ptr<DjKnob>, NUM_CH>                                               panKnobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, NUM_CH> panAttachments;
    // Dedicated mirror knobs for the MIX screen (stay 1:1 with Strip Face B via APVTS without stealing strip knobs)
    std::array<std::unique_ptr<DjKnob>, NUM_CH>                                               mixPanKnobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, NUM_CH> mixPanAttachments;
    std::array<std::unique_ptr<DjKnob>, 7>                                                    mixSecKnobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 7>      mixSecAttachments;
    std::array<ParamKnobGroup, NUM_CH>                                                        channelParams;

    // Per-channel view page & 4-slot quick jam pattern presets (owned by processor)
    std::array<int, NUM_CH> viewPage {};
    QuickSlotBank&          quickSlots;
    std::array<int, NUM_CH>& activeQuickSlot;

    // Layout rects
    juce::Rectangle<int> stripQuickSlotRect(int ch) const;

    // CRT Scope phosphor persistence
    static constexpr int SCOPE_HIST = 4;
    std::array<std::array<float, OutputAnalyzer::SCOPE_SIZE>, SCOPE_HIST> scopeHistory {};
    int scopeHistWrite = 0;
    bool lastScopeWasKick = false;

    // Per-channel optical trigger meter + 500ms Peak-Hold (#16)
    std::array<std::array<float, VISIBLE_STEPS>, NUM_CH> stepLedGlow {};
    std::array<float, NUM_CH> channelTriggerGlow {};
    std::array<float, NUM_CH> voicePeakHold {};
    std::array<int,   NUM_CH> voicePeakTicks {};

    // Cached weathered metal tile & static chassis backdrop
    juce::Image noiseTile;
    juce::Image staticBackdrop;
    uint32_t lastBackdropGen = 0;
    const SpaceColours::InstanceContext* uiCtx = nullptr;
    void rebuildStaticBackdrop();

    // Drag interaction state
    enum class DragMode { None, PaintOn, PaintOff, Velocity, Probability, MicroTiming, BassNote, BpmDrag, SmplPaintOn, SmplPaintOff };
    DragMode dragMode     = DragMode::None;
    int      dragCh       = -1;
    int      dragStep     = -1;
    int      dragStartX   = 0;
    int      dragStartY   = 0;
    int      dragStartVal = 0;
    bool     dragStepInitiallyOn = false;
    float    dragStartBpm = 155.0f;
    juce::SpinLock*  sceneLockPtr = nullptr;
    ChannelInsertFx* channelFxPtr = nullptr;
    SlotOneShotFx*   slotFxPtr    = nullptr;
    std::array<int, NUM_CH> lastSlotFxType;
    std::array<juce::TextButton, NUM_CH> fx1Buttons;
    std::array<juce::TextButton, NUM_CH> fx2Buttons;
    std::array<juce::TextButton, NUM_CH> oneShotButtons;
    void showSlotFxMenu(int ch);

    // Standalone Tap Tempo + momentary BPM Nudge (±1.5%)
    std::atomic<float>* bpmNudgePtr = nullptr;
    bool bpmNudgeActive = false;
    std::array<double, 4> tapTimesMs {};
    int tapCount = 0;

    // Layout rects
    juce::Rectangle<int> stripRect(int ch) const;
    juce::Rectangle<int> statusCrtRect() const;
    juce::Rectangle<int> bpmBoxRect() const;
    juce::Rectangle<float> stripFlipLfoRect(int ch) const;

    // Hit testing
    std::pair<int,int> hitMatrixCell(int x, int y) const;

    // Painting helpers
    void paintChannelStrips(juce::Graphics& g);
    void paintCoreFrameAndStatus(juce::Graphics& g);
    void paintMainScreen(juce::Graphics& g);
    void paintSeqScreen(juce::Graphics& g, juce::Rectangle<float> oled);
    void paintMatrixScreen(juce::Graphics& g, juce::Rectangle<float> oled);
    void paintMixScreen(juce::Graphics& g, juce::Rectangle<float> oled);
    void paintLfoScreen(juce::Graphics& g, juce::Rectangle<float> oled);
    void paintChaosScreen(juce::Graphics& g, juce::Rectangle<float> oled);
    void paintChaosXyScreen(juce::Graphics& g, juce::Rectangle<float> oled);
    void paintScopeScreen(juce::Graphics& g, juce::Rectangle<float> oled);

    void updateLenButton(int ch);
    void updateCoreButtons();
    void syncFromSequencer();

    // Helper: returns the 4 visible 54px knobs + labels for each channel strip
    struct StripKnobSlot {
        DjKnob* knob = nullptr;
        juce::String label;
    };
    std::array<StripKnobSlot, 4> getStripKnobSlots(int ch) const;

    // Active Euclidean CallOutBox dismissed safely on destruction (prevents UAF if plugin unloads)
    juce::Component::SafePointer<juce::CallOutBox> activeCallOut;
    bool occludedByOverlay = false;
    bool lastTimerPlaying = false;
    bool lastAnySamplerPlaying = false;
    double lastHudRepaintMs = 0.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(StepGrid)
};
