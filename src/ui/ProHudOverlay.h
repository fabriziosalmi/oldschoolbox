#pragma once
#include <JuceHeader.h>
#include <array>
#include <functional>
#include "../Sequencer.h"
#include "../core/SequencerUndo.h"
#include "../core/ChaosSampleBus.h"
#include "../core/Chaosillator.h"
#include "../core/ParamIds.h"
#include "SpaceLookAndFeel.h"

// Full-cockpit resizable PRO HUD overlay (opened via Tab or [PRO] button, closed via Esc/Tab).
// Supports 3 dedicated views:
//  - SEQ PRO: all 64 steps simultaneously + Velocity, Probability, Micro-Timing, and 303 Acid lanes.
//  - SAMPLER PRO: full-width CRT waveform with draggable START slice marker, live playhead, and Euclidean gate.
//  - CHAOS X-Y: full-size Kaoss-style X-Y FX pad with exclusive target routing (channel, group, or MASTER).
class ProHudOverlay : public juce::Component,
                      public juce::Timer
{
public:
    enum class Tab { Seq = 0, Sampler = 1, ChaosXy = 2 };

    ProHudOverlay(Sequencer& seq, SequencerUndo& undo,
                  ChaosSampleBus& chaos, ChaosSampleBus& chaosB, Chaosillator& xy,
                  juce::AudioProcessorValueTreeState& apvts);
    ~ProHudOverlay() override;

    void setSelectedChannel(int ch);
    int  getSelectedChannel() const { return selectedChannel; }
    void setActiveSampler(int idx);
    int  getActiveSampler() const { return activeSamplerIdx; }
    void setActiveTab(Tab t);
    Tab  getActiveTab() const { return activeTab; }
    void setInstanceContext(const SpaceColours::InstanceContext* ctx) noexcept { uiCtx = ctx; }
    void refreshFromExternalChange();
    void visibilityChanged() override;

    std::function<void(int)> onSelectedChannelChanged;
    std::function<void(int)> onActiveSamplerChanged;
    std::function<void()>    onRequestClose;
    std::function<void()>    onPatternChanged;
    std::function<void()>    onRequestChaosLoadWav;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    void timerCallback() override;

private:
    enum class DragZone { None, Steps, Velocity, Probability, MicroTiming, BassNote, BassSlide, BassAccent, BassOctUp, BassOctDown, ChaosWave, ChaosXy };

    Sequencer&                          sequencer;
    SequencerUndo&                      undoRef;
    ChaosSampleBus&                     chaosBus;
    ChaosSampleBus&                     chaosBusB;
    Chaosillator&                       chaosillator;
    juce::AudioProcessorValueTreeState& apvtsRef;

    int selectedChannel = 0;
    int activeSamplerIdx = 0;
    ChaosSampleBus& activeBus() { return activeSamplerIdx == 1 ? chaosBusB : chaosBus; }
    const char* activeBankId() const { return activeSamplerIdx == 1 ? ParamId::CHAOS_B_BANK : ParamId::CHAOS_BANK; }
    Tab activeTab = Tab::Seq;
    const SpaceColours::InstanceContext* uiCtx = nullptr;

    juce::TextButton tabSeqProBtn, tabSamplerProBtn, tabChaosXyBtn;
    juce::TextButton closeBtn;

    // SEQ PRO controls
    std::array<juce::TextButton, Sequencer::NUM_CHANNELS> chButtons;
    juce::TextButton lenBtn, rndBtn, clrBtn, acidRndBtn, acidScaleBtn;

    // CHAOS PRO controls
    juce::TextButton samplerDeckBtn, chaosBankBtn, chaosTrigBtn, chaosLoopBtn, chaosRevBtn, chaosStutBtn, chaosWavBtn;
    juce::TextButton xyTargetBtn, xyModeBtn, xyHoldBtn;

    // Dynamically computed layout rects from getLocalBounds()
    juce::Rectangle<int> gridArea;
    juce::Rectangle<int> stepRowRect, velRowRect, probRowRect, microRowRect;
    juce::Rectangle<int> bassNoteRect, bassSlideRect, bassAccentRect, bassOctUpRect, bassOctDownRect;
    juce::Rectangle<int> chaosWaveRect, chaosXyRect, chaosGateRect;

    static constexpr int kLabelW = 54;
    static constexpr int kGroupGap = 4;

    DragZone dragZone = DragZone::None;
    bool     paintTargetState = true;
    bool     bassToggleTarget = true;
    int      lastPaintedStep = -1;
    int      noteDragStartY = 0;
    int      noteDragStartVal = 0;
    int      noteDragStep = -1;
    int      lastDrawnPlayStep = -2;
    bool     lastDrawnPlaying = false;
    int      lastDrawnSelectedPad = -1;
    int      lastDrawnPadBank = -1;
    float    lastChaosPlayhead = -2.0f;
    std::array<float, ChaosSampleBus::NUM_PADS> lastPadPlayheads { -2.0f, -2.0f, -2.0f, -2.0f };
    std::array<float, ChaosSampleBus::NUM_PADS> lastPadPeaks     { -1.0f, -1.0f, -1.0f, -1.0f };
    std::array<bool,  ChaosSampleBus::NUM_PADS> lastPadPlaying   { false, false, false, false };
    std::array<bool,  ChaosSampleBus::NUM_PADS> lastPadQueued    { false, false, false, false };
    float    lastDrawnXyX = -1.0f, lastDrawnXyY = -1.0f;
    bool     lastDrawnXyLive = false;
    int      lastDrawnXyMode = -1, lastDrawnXyTarget = -1;

    int  stepAtX(int x) const;
    juce::Rectangle<int> stepColRect(int step, const juce::Rectangle<int>& row) const;
    void applyDragAt(const juce::MouseEvent& e, bool isDown);
    void refreshHeaderControls();
    void paintSeqPro(juce::Graphics& g);
    void paintSamplerPro(juce::Graphics& g);
    void paintChaosXy(juce::Graphics& g);
    static juce::String noteNameFromOffset(int semis);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ProHudOverlay)
};
