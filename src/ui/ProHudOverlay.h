#pragma once
#include <JuceHeader.h>
#include <array>
#include <functional>
#include "../Sequencer.h"
#include "../core/SequencerUndo.h"
#include "SpaceLookAndFeel.h"

// Full-cockpit resizable PRO HUD overlay (opened via Tab or [PRO] button, closed via Esc/Tab).
// Renders all 64 steps simultaneously with aligned Velocity, Probability, Micro-Timing,
// and (for BASS1/BASS2) 303 Acid Note/Slide/Accent/Octave lanes.
class ProHudOverlay : public juce::Component,
                      public juce::Timer
{
public:
    ProHudOverlay(Sequencer& seq, SequencerUndo& undo);
    ~ProHudOverlay() override;

    void setSelectedChannel(int ch);
    int  getSelectedChannel() const { return selectedChannel; }

    std::function<void(int)> onSelectedChannelChanged;
    std::function<void()>    onRequestClose;
    std::function<void()>    onPatternChanged;

    void paint(juce::Graphics& g) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent& e) override;
    void mouseDrag(const juce::MouseEvent& e) override;
    void mouseUp(const juce::MouseEvent& e) override;
    void mouseDoubleClick(const juce::MouseEvent& e) override;
    void mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    void timerCallback() override;

private:
    enum class DragZone { None, Steps, Velocity, Probability, MicroTiming, BassNote, BassSlide, BassAccent, BassOctUp, BassOctDown };

    Sequencer&     sequencer;
    SequencerUndo& undoRef;
    int selectedChannel = 0;

    juce::TextButton closeBtn;
    std::array<juce::TextButton, Sequencer::NUM_CHANNELS> chButtons;
    juce::TextButton lenBtn;
    juce::TextButton rndBtn;
    juce::TextButton clrBtn;
    juce::TextButton acidRndBtn;
    juce::TextButton acidScaleBtn;

    // Dynamically computed layout rects from getLocalBounds()
    juce::Rectangle<int> gridArea;
    juce::Rectangle<int> stepRowRect;
    juce::Rectangle<int> velRowRect;
    juce::Rectangle<int> probRowRect;
    juce::Rectangle<int> microRowRect;
    juce::Rectangle<int> bassNoteRect;
    juce::Rectangle<int> bassSlideRect;
    juce::Rectangle<int> bassAccentRect;
    juce::Rectangle<int> bassOctUpRect;
    juce::Rectangle<int> bassOctDownRect;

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

    int  stepAtX(int x) const;
    juce::Rectangle<int> stepColRect(int step, const juce::Rectangle<int>& row) const;
    void applyDragAt(const juce::MouseEvent& e, bool isDown);
    void refreshHeaderControls();
    static juce::String noteNameFromOffset(int semis);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ProHudOverlay)
};
