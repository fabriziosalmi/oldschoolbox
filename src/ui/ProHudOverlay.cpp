#include "ProHudOverlay.h"
#include "SpaceArt.h"
#include <algorithm>
#include <cmath>

namespace
{
const char* kChNames[Sequencer::NUM_CHANNELS] = {
    "KICK", "SNARE", "HATS", "TOM", "PERC1", "PERC2", "BASS1", "BASS2"
};
} // namespace

ProHudOverlay::ProHudOverlay(Sequencer& seq, SequencerUndo& undo)
    : sequencer(seq), undoRef(undo)
{
    setOpaque(true);
    setWantsKeyboardFocus(false);

    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
    {
        auto& btn = chButtons[static_cast<size_t>(ch)];
        btn.setButtonText(kChNames[ch]);
        btn.setWantsKeyboardFocus(false);
        btn.onClick = [this, ch] { setSelectedChannel(ch); };
        addAndMakeVisible(btn);
    }

    lenBtn.setWantsKeyboardFocus(false);
    lenBtn.setTooltip("Pattern Length (1..64 steps) — Click: +1 | Shift+Click: -1 | Wheel: adjust");
    lenBtn.onClick = [this] {
        const auto mods = juce::ModifierKeys::getCurrentModifiers();
        const int cur = sequencer.getPatternLength(selectedChannel);
        const int next = mods.isShiftDown()
            ? (cur <= 1 ? 64 : cur - 1)
            : (cur >= 64 ? 1 : cur + 1);
        undoRef.push(sequencer);
        sequencer.setPatternLength(selectedChannel, next);
        refreshHeaderControls();
        if (onPatternChanged) onPatternChanged();
        repaint();
    };
    addAndMakeVisible(lenBtn);

    rndBtn.setButtonText("RND");
    rndBtn.setWantsKeyboardFocus(false);
    rndBtn.setTooltip("Smart randomize pattern for selected channel");
    rndBtn.onClick = [this] {
        undoRef.push(sequencer);
        sequencer.smartRandomize(selectedChannel);
        if (onPatternChanged) onPatternChanged();
        repaint();
    };
    addAndMakeVisible(rndBtn);

    clrBtn.setButtonText("CLR");
    clrBtn.setWantsKeyboardFocus(false);
    clrBtn.setTooltip("Clear pattern for selected channel");
    clrBtn.onClick = [this] {
        undoRef.push(sequencer);
        sequencer.setPattern(selectedChannel, 0);
        if (onPatternChanged) onPatternChanged();
        repaint();
    };
    addAndMakeVisible(clrBtn);

    acidRndBtn.setButtonText("ACID");
    acidRndBtn.setWantsKeyboardFocus(false);
    acidRndBtn.setTooltip("Randomize 303 melody, slide, accent & octaves (locked to active scale)");
    acidRndBtn.onClick = [this] {
        if (selectedChannel >= 6)
        {
            undoRef.push(sequencer);
            sequencer.randomizeBassAcid(selectedChannel - 6);
            if (onPatternChanged) onPatternChanged();
            repaint();
        }
    };
    addAndMakeVisible(acidRndBtn);

    acidScaleBtn.setWantsKeyboardFocus(false);
    acidScaleBtn.setTooltip("Cycle 303 Acid Scale Lock (PHR23 / DMIN / HYP2 / DIM)");
    acidScaleBtn.onClick = [this] {
        const int next = (sequencer.acidScale.load(std::memory_order_relaxed) + 1)
                       % static_cast<int>(Sequencer::AcidScale::Count);
        sequencer.acidScale.store(next, std::memory_order_relaxed);
        refreshHeaderControls();
        repaint();
    };
    addAndMakeVisible(acidScaleBtn);

    closeBtn.setButtonText("EXIT PRO [ESC]");
    closeBtn.setWantsKeyboardFocus(false);
    closeBtn.setTooltip("Return to standard cockpit (Tab or Esc)");
    closeBtn.onClick = [this] {
        if (onRequestClose) onRequestClose();
    };
    addAndMakeVisible(closeBtn);

    refreshHeaderControls();
    startTimerHz(30);
}

ProHudOverlay::~ProHudOverlay()
{
    stopTimer();
}

void ProHudOverlay::setSelectedChannel(int ch)
{
    const int clamped = std::clamp(ch, 0, Sequencer::NUM_CHANNELS - 1);
    if (clamped == selectedChannel) return;
    selectedChannel = clamped;
    refreshHeaderControls();
    resized();
    if (onSelectedChannelChanged) onSelectedChannelChanged(selectedChannel);
    repaint();
}

void ProHudOverlay::refreshHeaderControls()
{
    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
    {
        auto& btn = chButtons[static_cast<size_t>(ch)];
        const bool sel = (ch == selectedChannel);
        const auto col = SpaceColours::channelColor(ch);
        btn.setColour(juce::TextButton::buttonColourId,
                      sel ? col.withAlpha(0.88f) : SpaceColours::bg.brighter(0.08f));
        btn.setColour(juce::TextButton::textColourOffId,
                      sel ? juce::Colours::black : SpaceColours::txtMid());
    }

    lenBtn.setButtonText("LEN: " + juce::String(sequencer.getPatternLength(selectedChannel)) + "S");
    acidScaleBtn.setButtonText(Sequencer::acidScaleName(sequencer.acidScale.load(std::memory_order_relaxed)));
    const bool isBass = (selectedChannel >= 6);
    acidRndBtn.setVisible(isBass);
    acidScaleBtn.setVisible(isBass);
}

void ProHudOverlay::resized()
{
    const auto bounds = getLocalBounds();
    const int pad = 12;

    // Top control bar
    const int hdrY = 10;
    const int hdrH = 26;
    int x = pad;
    const int chW = 62;
    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
    {
        chButtons[static_cast<size_t>(ch)].setBounds(x, hdrY, chW, hdrH);
        x += chW + 4;
    }

    x += 12;
    lenBtn.setBounds(x, hdrY, 72, hdrH); x += 78;
    rndBtn.setBounds(x, hdrY, 46, hdrH); x += 50;
    clrBtn.setBounds(x, hdrY, 46, hdrH); x += 56;
    acidRndBtn.setBounds(x, hdrY, 52, hdrH); x += 56;
    acidScaleBtn.setBounds(x, hdrY, 64, hdrH);

    closeBtn.setBounds(bounds.getRight() - pad - 116, hdrY, 116, hdrH);

    // Main 64-step + lane stack
    gridArea = bounds.reduced(pad, 0).withTop(hdrY + hdrH + 14).withBottom(bounds.getBottom() - 12);
    const bool isBass = (selectedChannel >= 6);
    const int totalH = gridArea.getHeight();
    int curY = gridArea.getY() + 18; // leave 18px for step numbers 1..64

    const int availH = std::max(160, totalH - 18);
    if (isBass)
    {
        const int stepH  = static_cast<int>(availH * 0.19f);
        const int velH   = static_cast<int>(availH * 0.19f);
        const int probH  = static_cast<int>(availH * 0.15f);
        const int micH   = static_cast<int>(availH * 0.16f);
        const int noteH  = static_cast<int>(availH * 0.10f);
        const int flagH  = std::max(14, (availH - stepH - velH - probH - micH - noteH - 28) / 4);

        stepRowRect    = { gridArea.getX(), curY, gridArea.getWidth(), stepH }; curY += stepH + 6;
        velRowRect     = { gridArea.getX(), curY, gridArea.getWidth(), velH  }; curY += velH  + 6;
        probRowRect    = { gridArea.getX(), curY, gridArea.getWidth(), probH }; curY += probH + 6;
        microRowRect   = { gridArea.getX(), curY, gridArea.getWidth(), micH  }; curY += micH  + 8;
        bassNoteRect   = { gridArea.getX(), curY, gridArea.getWidth(), noteH }; curY += noteH + 3;
        bassSlideRect  = { gridArea.getX(), curY, gridArea.getWidth(), flagH }; curY += flagH + 2;
        bassAccentRect = { gridArea.getX(), curY, gridArea.getWidth(), flagH }; curY += flagH + 2;
        bassOctUpRect  = { gridArea.getX(), curY, gridArea.getWidth(), flagH }; curY += flagH + 2;
        bassOctDownRect= { gridArea.getX(), curY, gridArea.getWidth(), flagH };
    }
    else
    {
        const int stepH = static_cast<int>(availH * 0.25f);
        const int velH  = static_cast<int>(availH * 0.25f);
        const int probH = static_cast<int>(availH * 0.23f);
        const int micH  = std::max(40, availH - stepH - velH - probH - 24);

        stepRowRect  = { gridArea.getX(), curY, gridArea.getWidth(), stepH }; curY += stepH + 8;
        velRowRect   = { gridArea.getX(), curY, gridArea.getWidth(), velH  }; curY += velH  + 8;
        probRowRect  = { gridArea.getX(), curY, gridArea.getWidth(), probH }; curY += probH + 8;
        microRowRect = { gridArea.getX(), curY, gridArea.getWidth(), micH  };
        bassNoteRect = bassSlideRect = bassAccentRect = bassOctUpRect = bassOctDownRect = {};
    }
}

juce::Rectangle<int> ProHudOverlay::stepColRect(int step, const juce::Rectangle<int>& row) const
{
    const int x0 = row.getX() + kLabelW;
    const int w  = std::max(64, row.getWidth() - kLabelW);
    const int barIdx = step / 16;
    const int usableW = w - 3 * kGroupGap;
    const float colW = static_cast<float>(usableW) / 64.0f;
    const int sx = x0 + static_cast<int>(std::floor(step * colW)) + barIdx * kGroupGap;
    const int nx = x0 + static_cast<int>(std::floor((step + 1) * colW)) + barIdx * kGroupGap;
    return { sx, row.getY(), std::max(2, nx - sx - 1), row.getHeight() };
}

int ProHudOverlay::stepAtX(int x) const
{
    for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
    {
        const auto r = stepColRect(s, stepRowRect);
        if (x >= r.getX() && x <= r.getRight() + kGroupGap)
            return s;
    }
    return -1;
}

juce::String ProHudOverlay::noteNameFromOffset(int semis)
{
    static const char* kNotes[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    const int midi = std::clamp(48 + semis, 0, 127);
    const int oct = (midi / 12) - 1;
    return juce::String(kNotes[midi % 12]) + juce::String(oct);
}

void ProHudOverlay::paint(juce::Graphics& g)
{
    const auto& th = SpaceColours::theme();
    g.fillAll(th.bg.darker(0.18f));

    const auto chCol = SpaceColours::channelColor(selectedChannel);
    const int patLen = sequencer.getPatternLength(selectedChannel);
    const int curStep = sequencer.currentSteps[static_cast<size_t>(selectedChannel)].load(std::memory_order_relaxed);
    const bool playing = sequencer.isPlaying.load(std::memory_order_relaxed);

    // Subtle CRT frame around the workspace
    g.setColour(chCol.withAlpha(0.35f));
    g.drawRoundedRectangle(gridArea.toFloat().expanded(4.0f, 4.0f), 6.0f, 1.2f);

    // Step header labels (1, 5, 9, ... + Bar 1..4)
    g.setFont(SpaceArt::monoFont(9.0f, true));
    for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
    {
        if ((s % 4) == 0)
        {
            const auto c = stepColRect(s, stepRowRect);
            const bool activeStep = (playing && s == curStep);
            g.setColour(activeStep ? SpaceColours::neonGreen : (s < patLen ? SpaceColours::txtMid() : SpaceColours::txtDim().withAlpha(0.4f)));
            g.drawText(juce::String(s + 1), c.getX(), gridArea.getY(), 24, 16, juce::Justification::centredLeft);
        }
    }

    auto drawRowLabel = [&](const juce::Rectangle<int>& row, const juce::String& label, juce::Colour col) {
        if (row.isEmpty()) return;
        g.setFont(SpaceArt::silkFont(8.5f, true));
        g.setColour(col);
        g.drawText(label, row.getX(), row.getY(), kLabelW - 6, row.getHeight(), juce::Justification::centredRight);
    };

    drawRowLabel(stepRowRect,  "64 STEPS", chCol);
    drawRowLabel(velRowRect,   "VEL",      SpaceColours::neonCyan);
    drawRowLabel(probRowRect,  "PROB %",   SpaceColours::neonYellow);
    drawRowLabel(microRowRect, "uTIM",     SpaceColours::neonPurple);

    // Micro-timing center zero line
    if (!microRowRect.isEmpty())
    {
        const int cy = microRowRect.getCentreY();
        g.setColour(SpaceColours::txtDim().withAlpha(0.35f));
        g.drawHorizontalLine(cy, static_cast<float>(microRowRect.getX() + kLabelW),
                                 static_cast<float>(microRowRect.getRight()));
    }

    const bool isBass = (selectedChannel >= 6);
    const int bi = selectedChannel - 6;
    if (isBass)
    {
        drawRowLabel(bassNoteRect,   "NOTE", chCol);
        drawRowLabel(bassSlideRect,  "SLD",  SpaceColours::neonCyan);
        drawRowLabel(bassAccentRect, "ACC",  SpaceColours::neonOrange);
        drawRowLabel(bassOctUpRect,  "O+",   SpaceColours::neonGreen);
        drawRowLabel(bassOctDownRect,"O-",   SpaceColours::neonPurple);
    }

    for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
    {
        const bool inLoop = (s < patLen);
        const bool isPlay = (playing && s == curStep);
        const bool on = sequencer.getStep(selectedChannel, s);
        const float dimAlpha = inLoop ? 1.0f : 0.28f;

        // 1. 64-Step pads
        {
            const auto r = stepColRect(s, stepRowRect).toFloat();
            const bool beat = ((s & 3) == 0);
            juce::Colour bg = on ? chCol.withAlpha(0.86f * dimAlpha)
                                 : (beat ? th.panelBg.brighter(0.14f) : th.panelBg.brighter(0.05f)).withAlpha(dimAlpha);
            g.setColour(bg);
            g.fillRoundedRectangle(r, 2.0f);
            if (isPlay)
            {
                g.setColour(juce::Colours::white);
                g.drawRoundedRectangle(r, 2.0f, 1.5f);
            }
        }

        // 2. Velocity lane (0..127)
        {
            const auto r = stepColRect(s, velRowRect);
            g.setColour(th.panelBg.withAlpha(0.65f));
            g.fillRect(r);
            const float norm = static_cast<float>(sequencer.getVelocity(selectedChannel, s)) / 127.0f;
            const int h = std::max(1, static_cast<int>(std::round(norm * r.getHeight())));
            const auto bar = r.withTop(r.getBottom() - h);
            g.setColour(SpaceColours::neonCyan.withAlpha((on ? 0.85f : 0.25f) * dimAlpha));
            g.fillRect(bar);
        }

        // 3. Probability lane (0..100%)
        {
            const auto r = stepColRect(s, probRowRect);
            g.setColour(th.panelBg.withAlpha(0.65f));
            g.fillRect(r);
            const float norm = static_cast<float>(sequencer.getProbability(selectedChannel, s)) / 100.0f;
            const int h = std::max(1, static_cast<int>(std::round(norm * r.getHeight())));
            const auto bar = r.withTop(r.getBottom() - h);
            g.setColour(SpaceColours::neonYellow.withAlpha((on ? 0.82f : 0.22f) * dimAlpha));
            g.fillRect(bar);
        }

        // 4. Bipolar Micro-timing lane (-50..+50)
        {
            const auto r = stepColRect(s, microRowRect);
            g.setColour(th.panelBg.withAlpha(0.55f));
            g.fillRect(r);
            const int mt = sequencer.getMicroTiming(selectedChannel, s);
            const int cy = r.getCentreY();
            if (mt != 0)
            {
                const float norm = static_cast<float>(mt) / 50.0f;
                const int halfH = r.getHeight() / 2;
                const int h = std::max(2, static_cast<int>(std::round(std::abs(norm) * halfH)));
                const auto bar = (mt > 0)
                    ? juce::Rectangle<int>(r.getX(), cy - h, r.getWidth(), h)
                    : juce::Rectangle<int>(r.getX(), cy, r.getWidth(), h);
                g.setColour(SpaceColours::neonPurple.withAlpha((on ? 0.88f : 0.30f) * dimAlpha));
                g.fillRect(bar);
            }
        }

        // 5. Bass Acid lanes
        if (isBass)
        {
            const auto nr = stepColRect(s, bassNoteRect);
            g.setColour(th.panelBg.withAlpha(0.75f * dimAlpha));
            g.fillRect(nr);
            g.setFont(SpaceArt::monoFont(7.0f, false));
            g.setColour((on ? SpaceColours::txtBright() : SpaceColours::txtDim()).withAlpha(dimAlpha));
            g.drawText(noteNameFromOffset(sequencer.getBassNoteOffset(bi, s)),
                       nr, juce::Justification::centred, false);

            auto drawFlag = [&](const juce::Rectangle<int>& row, bool flag, juce::Colour col) {
                const auto fr = stepColRect(s, row).toFloat();
                g.setColour((flag ? col.withAlpha(0.85f) : th.panelBg.brighter(0.05f)).withAlpha(dimAlpha));
                g.fillRoundedRectangle(fr, 1.5f);
            };
            drawFlag(bassSlideRect,   sequencer.getBassSlide(bi, s),   SpaceColours::neonCyan);
            drawFlag(bassAccentRect,  sequencer.getBassAccent(bi, s),  SpaceColours::neonOrange);
            drawFlag(bassOctUpRect,   sequencer.getBassOctUp(bi, s),   SpaceColours::neonGreen);
            drawFlag(bassOctDownRect, sequencer.getBassOctDown(bi, s), SpaceColours::neonPurple);
        }
    }
}

void ProHudOverlay::applyDragAt(const juce::MouseEvent& e, bool isDown)
{
    const int s = stepAtX(e.x);
    if (s < 0 || s >= Sequencer::MAX_STEPS) return;

    if (dragZone == DragZone::Steps)
    {
        if (isDown)
            paintTargetState = e.mods.isRightButtonDown() ? false : !sequencer.getStep(selectedChannel, s);
        if (s != lastPaintedStep)
        {
            sequencer.setStep(selectedChannel, s, paintTargetState);
            lastPaintedStep = s;
            if (onPatternChanged) onPatternChanged();
            repaint();
        }
    }
    else if (dragZone == DragZone::Velocity)
    {
        const float norm = 1.0f - std::clamp(static_cast<float>(e.y - velRowRect.getY()) / static_cast<float>(std::max(1, velRowRect.getHeight())), 0.0f, 1.0f);
        sequencer.setVelocity(selectedChannel, s, static_cast<uint8_t>(std::clamp(static_cast<int>(std::round(norm * 127.0f)), 1, 127)));
        repaint();
    }
    else if (dragZone == DragZone::Probability)
    {
        const float norm = 1.0f - std::clamp(static_cast<float>(e.y - probRowRect.getY()) / static_cast<float>(std::max(1, probRowRect.getHeight())), 0.0f, 1.0f);
        sequencer.setProbability(selectedChannel, s, static_cast<uint8_t>(std::clamp(static_cast<int>(std::round(norm * 100.0f)), 0, 100)));
        repaint();
    }
    else if (dragZone == DragZone::MicroTiming)
    {
        const float norm = 1.0f - 2.0f * std::clamp(static_cast<float>(e.y - microRowRect.getY()) / static_cast<float>(std::max(1, microRowRect.getHeight())), 0.0f, 1.0f);
        sequencer.setMicroTiming(selectedChannel, s, static_cast<int8_t>(std::clamp(static_cast<int>(std::round(norm * 50.0f)), -50, 50)));
        repaint();
    }
    else if (dragZone == DragZone::BassNote && selectedChannel >= 6 && noteDragStep >= 0)
    {
        const int deltaSemis = (noteDragStartY - e.y) / 6;
        sequencer.setBassNoteOffset(selectedChannel - 6, noteDragStep,
            static_cast<int8_t>(std::clamp(noteDragStartVal + deltaSemis, -24, 24)));
        repaint();
    }
    else if (selectedChannel >= 6 && s != lastPaintedStep)
    {
        const int bi = selectedChannel - 6;
        if (dragZone == DragZone::BassSlide)
        {
            if (isDown) bassToggleTarget = !sequencer.getBassSlide(bi, s);
            if (sequencer.getBassSlide(bi, s) != bassToggleTarget) sequencer.toggleBassSlide(bi, s);
        }
        else if (dragZone == DragZone::BassAccent)
        {
            if (isDown) bassToggleTarget = !sequencer.getBassAccent(bi, s);
            if (sequencer.getBassAccent(bi, s) != bassToggleTarget) sequencer.toggleBassAccent(bi, s);
        }
        else if (dragZone == DragZone::BassOctUp)
        {
            if (isDown) bassToggleTarget = !sequencer.getBassOctUp(bi, s);
            if (sequencer.getBassOctUp(bi, s) != bassToggleTarget) sequencer.toggleBassOctUp(bi, s);
        }
        else if (dragZone == DragZone::BassOctDown)
        {
            if (isDown) bassToggleTarget = !sequencer.getBassOctDown(bi, s);
            if (sequencer.getBassOctDown(bi, s) != bassToggleTarget) sequencer.toggleBassOctDown(bi, s);
        }
        lastPaintedStep = s;
        repaint();
    }
}

void ProHudOverlay::mouseDown(const juce::MouseEvent& e)
{
    lastPaintedStep = -1;
    noteDragStep = -1;
    dragZone = DragZone::None;

    if (stepRowRect.contains(e.getPosition()))            dragZone = DragZone::Steps;
    else if (velRowRect.contains(e.getPosition()))        dragZone = DragZone::Velocity;
    else if (probRowRect.contains(e.getPosition()))       dragZone = DragZone::Probability;
    else if (microRowRect.contains(e.getPosition()))      dragZone = DragZone::MicroTiming;
    else if (bassNoteRect.contains(e.getPosition()))      dragZone = DragZone::BassNote;
    else if (bassSlideRect.contains(e.getPosition()))     dragZone = DragZone::BassSlide;
    else if (bassAccentRect.contains(e.getPosition()))    dragZone = DragZone::BassAccent;
    else if (bassOctUpRect.contains(e.getPosition()))     dragZone = DragZone::BassOctUp;
    else if (bassOctDownRect.contains(e.getPosition()))   dragZone = DragZone::BassOctDown;

    if (dragZone != DragZone::None)
    {
        undoRef.push(sequencer);
        if (dragZone == DragZone::BassNote && selectedChannel >= 6)
        {
            noteDragStep = stepAtX(e.x);
            if (noteDragStep >= 0)
            {
                noteDragStartY = e.y;
                noteDragStartVal = sequencer.getBassNoteOffset(selectedChannel - 6, noteDragStep);
            }
        }
        applyDragAt(e, true);
    }
}

void ProHudOverlay::mouseDrag(const juce::MouseEvent& e)
{
    if (dragZone != DragZone::None)
        applyDragAt(e, false);
}

void ProHudOverlay::mouseUp(const juce::MouseEvent&)
{
    dragZone = DragZone::None;
    lastPaintedStep = -1;
    noteDragStep = -1;
}

void ProHudOverlay::mouseDoubleClick(const juce::MouseEvent& e)
{
    const int s = stepAtX(e.x);
    if (s < 0) return;
    if (microRowRect.contains(e.getPosition()))
    {
        undoRef.push(sequencer);
        sequencer.setMicroTiming(selectedChannel, s, 0);
        repaint();
    }
    else if (velRowRect.contains(e.getPosition()))
    {
        undoRef.push(sequencer);
        sequencer.setVelocity(selectedChannel, s, 100);
        repaint();
    }
    else if (probRowRect.contains(e.getPosition()))
    {
        undoRef.push(sequencer);
        sequencer.setProbability(selectedChannel, s, 100);
        repaint();
    }
}

void ProHudOverlay::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const int delta = (wheel.deltaY > 0.0f) ? 1 : (wheel.deltaY < 0.0f ? -1 : 0);
    if (delta == 0) return;

    if (lenBtn.getBounds().contains(e.getPosition()))
    {
        const int cur = sequencer.getPatternLength(selectedChannel);
        sequencer.setPatternLength(selectedChannel, std::clamp(cur + delta, 1, 64));
        refreshHeaderControls();
        if (onPatternChanged) onPatternChanged();
        repaint();
        return;
    }

    const int s = stepAtX(e.x);
    if (s < 0) return;

    if (bassNoteRect.contains(e.getPosition()) && selectedChannel >= 6)
    {
        const int bi = selectedChannel - 6;
        sequencer.setBassNoteOffset(bi, s,
            static_cast<int8_t>(std::clamp(sequencer.getBassNoteOffset(bi, s) + delta, -24, 24)));
        repaint();
    }
    else if (velRowRect.contains(e.getPosition()))
    {
        const int cur = sequencer.getVelocity(selectedChannel, s);
        sequencer.setVelocity(selectedChannel, s, static_cast<uint8_t>(std::clamp(cur + delta * 5, 1, 127)));
        repaint();
    }
    else if (probRowRect.contains(e.getPosition()))
    {
        const int cur = sequencer.getProbability(selectedChannel, s);
        sequencer.setProbability(selectedChannel, s, static_cast<uint8_t>(std::clamp(cur + delta * 5, 0, 100)));
        repaint();
    }
    else if (microRowRect.contains(e.getPosition()))
    {
        const int cur = sequencer.getMicroTiming(selectedChannel, s);
        sequencer.setMicroTiming(selectedChannel, s, static_cast<int8_t>(std::clamp(cur + delta * 2, -50, 50)));
        repaint();
    }
}

void ProHudOverlay::timerCallback()
{
    if (!isVisible()) return;
    const int cur = sequencer.currentSteps[static_cast<size_t>(selectedChannel)].load(std::memory_order_relaxed);
    if (cur != lastDrawnPlayStep)
    {
        lastDrawnPlayStep = cur;
        repaint();
    }
}
