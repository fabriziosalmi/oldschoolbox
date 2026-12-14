#include "ProHudOverlay.h"
#include "SpaceArt.h"
#include "../core/ParamIds.h"
#include <algorithm>
#include <cmath>

namespace
{
const char* kChNames[Sequencer::NUM_CHANNELS] = {
    "KICK", "SNARE", "HATS", "TOM", "PERC1", "PERC2", "BASS", "ACID"
};
} // namespace

ProHudOverlay::ProHudOverlay(Sequencer& seq, SequencerUndo& undo,
                             ChaosSampleBus& chaos, ChaosSampleBus& chaosB, Chaosillator& xy,
                             juce::AudioProcessorValueTreeState& apvts)
    : sequencer(seq), undoRef(undo), chaosBus(chaos), chaosBusB(chaosB), chaosillator(xy), apvtsRef(apvts)
{
    setOpaque(true);
    setWantsKeyboardFocus(false);

    tabSeqProBtn.setButtonText("SEQ PRO");
    tabSeqProBtn.setComponentID("proTab");
    tabSeqProBtn.setWantsKeyboardFocus(false);
    tabSeqProBtn.onClick = [this] { setActiveTab(Tab::Seq); };
    addAndMakeVisible(tabSeqProBtn);

    tabSamplerProBtn.setButtonText("SAMPLER PRO");
    tabSamplerProBtn.setComponentID("proTab");
    tabSamplerProBtn.setWantsKeyboardFocus(false);
    tabSamplerProBtn.onClick = [this] { setActiveTab(Tab::Sampler); };
    addAndMakeVisible(tabSamplerProBtn);

    tabChaosXyBtn.setButtonText("CHAOS X-Y");
    tabChaosXyBtn.setComponentID("proTab");
    tabChaosXyBtn.setWantsKeyboardFocus(false);
    tabChaosXyBtn.onClick = [this] { setActiveTab(Tab::ChaosXy); };
    addAndMakeVisible(tabChaosXyBtn);

    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
    {
        auto& btn = chButtons[static_cast<size_t>(ch)];
        btn.setButtonText(kChNames[ch]);
        btn.setComponentID("proCh");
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
        sequencer.expandPatternLength(selectedChannel, next);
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
        sequencer.clearChannel(selectedChannel);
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

    // CHAOS PRO controls
    samplerDeckBtn.setButtonText("SMPL A");
    samplerDeckBtn.setWantsKeyboardFocus(false);
    samplerDeckBtn.setTooltip("Switch SAMPLER PRO deck between SAMPLER A and SAMPLER B");
    samplerDeckBtn.onClick = [this] {
        setActiveSampler(activeSamplerIdx == 0 ? 1 : 0);
        if (onActiveSamplerChanged) onActiveSamplerChanged(activeSamplerIdx);
    };
    addAndMakeVisible(samplerDeckBtn);

    chaosBankBtn.setWantsKeyboardFocus(false);
    chaosBankBtn.setTooltip("Cycle sample for the selected Pad (8 Tekno DNA sounds + Custom WAV)");
    chaosBankBtn.onClick = [this] {
        auto& bus = activeBus();
        const int selPad = std::clamp(bus.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1);
        const auto& pad = bus.pads[static_cast<size_t>(selPad)];
        const int maxB = pad.hasCustom.load(std::memory_order_acquire) ? ChaosSampleBus::CUSTOM_BANK_IDX : (ChaosSampleBus::NUM_FACTORY_BANKS - 1);
        const int next = (pad.bankIdx.load(std::memory_order_relaxed) + 1) % (maxB + 1);
        bus.setPadBank(selPad, next);
        refreshHeaderControls();
        repaint();
    };
    addAndMakeVisible(chaosBankBtn);

    chaosTrigBtn.setButtonText("TRIG");
    chaosTrigBtn.setWantsKeyboardFocus(false);
    chaosTrigBtn.setTooltip("Audition / trigger the currently selected Pad (P1-P4)");
    chaosTrigBtn.onClick = [this] {
        auto& bus = activeBus();
        const int selPad = std::clamp(bus.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1);
        bus.triggerPad(selPad);
    };
    addAndMakeVisible(chaosTrigBtn);

    chaosLoopBtn.setWantsKeyboardFocus(false);
    chaosLoopBtn.setTooltip("Cycle loop mode (OFF / 1/4 / 1/2 / 1B / 2B)");
    chaosLoopBtn.onClick = [this] {
        auto& bus = activeBus();
        const int next = (bus.loopMode.load(std::memory_order_relaxed) + 1) % 5;
        bus.loopMode.store(next, std::memory_order_relaxed);
        refreshHeaderControls();
        repaint();
    };
    addAndMakeVisible(chaosLoopBtn);

    chaosRevBtn.setButtonText("REV");
    chaosRevBtn.setWantsKeyboardFocus(false);
    chaosRevBtn.setTooltip("Toggle reverse playback");
    chaosRevBtn.onClick = [this] {
        auto& bus = activeBus();
        const bool next = !bus.userReverse.load(std::memory_order_relaxed);
        bus.userReverse.store(next, std::memory_order_relaxed);
        refreshHeaderControls();
        repaint();
    };
    addAndMakeVisible(chaosRevBtn);

    chaosStutBtn.setButtonText("STUT");
    chaosStutBtn.setWantsKeyboardFocus(false);
    chaosStutBtn.setTooltip("Hold for 1/16 beat-repeat stutter roll");
    chaosStutBtn.onStateChange = [this] {
        activeBus().stutterHeld.store(chaosStutBtn.isDown(), std::memory_order_relaxed);
    };
    addAndMakeVisible(chaosStutBtn);

    chaosWavBtn.setButtonText("LOAD WAV");
    chaosWavBtn.setWantsKeyboardFocus(false);
    chaosWavBtn.setTooltip("Load custom WAV/AIFF (max 8s)");
    chaosWavBtn.onClick = [this] {
        if (onRequestChaosLoadWav) onRequestChaosLoadWav();
    };
    addAndMakeVisible(chaosWavBtn);

    xyTargetBtn.setWantsKeyboardFocus(false);
    xyTargetBtn.setTooltip("Chaosillator routing target (Click: Next | Shift+Click: Pick)");
    xyTargetBtn.onClick = [this] {
        juce::Component::SafePointer<ProHudOverlay> safeThis(this);
        auto applyTarget = [safeThis](int tgt) {
            if (safeThis == nullptr) return;
            safeThis->chaosillator.target.store(tgt, std::memory_order_relaxed);
            if (auto* param = safeThis->apvtsRef.getParameter(ParamId::XY_TARGET))
                param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(tgt)));
            safeThis->refreshHeaderControls();
            safeThis->repaint();
        };
        if (juce::ModifierKeys::getCurrentModifiers().isShiftDown())
        {
            juce::PopupMenu m;
            for (int t = 0; t < Chaosillator::TargetCount; ++t)
                m.addItem(t + 1, Chaosillator::targetName(t), true,
                          chaosillator.target.load(std::memory_order_relaxed) == t);
            m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&xyTargetBtn),
                [applyTarget](int r) {
                    if (r > 0) applyTarget(r - 1);
                });
            return;
        }
        const int next = (chaosillator.target.load(std::memory_order_relaxed) + 1) % Chaosillator::TargetCount;
        applyTarget(next);
    };
    addAndMakeVisible(xyTargetBtn);

    xyModeBtn.setWantsKeyboardFocus(false);
    xyModeBtn.setTooltip("Chaosillator X-Y FX Mode (FILT / DUB / CRUSH / GATE)");
    xyModeBtn.onClick = [this] {
        const int next = (chaosillator.mode.load(std::memory_order_relaxed) + 1) % Chaosillator::ModeCount;
        chaosillator.mode.store(next, std::memory_order_relaxed);
        if (auto* param = apvtsRef.getParameter(ParamId::XY_MODE))
            param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(next)));
        refreshHeaderControls();
        repaint();
    };
    addAndMakeVisible(xyModeBtn);

    xyHoldBtn.setButtonText("HOLD");
    xyHoldBtn.setWantsKeyboardFocus(false);
    xyHoldBtn.setTooltip("Latch Chaosillator X-Y pad position on release");
    xyHoldBtn.onClick = [this] {
        const bool next = !chaosillator.hold.load(std::memory_order_relaxed);
        chaosillator.hold.store(next, std::memory_order_relaxed);
        if (auto* param = apvtsRef.getParameter(ParamId::XY_HOLD))
            param->setValueNotifyingHost(next ? 1.0f : 0.0f);
        refreshHeaderControls();
        repaint();
    };
    addAndMakeVisible(xyHoldBtn);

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

void ProHudOverlay::setActiveSampler(int idx)
{
    const int clamped = std::clamp(idx, 0, 1);
    if (clamped == activeSamplerIdx) return;
    activeSamplerIdx = clamped;
    refreshHeaderControls();
    repaint();
}

void ProHudOverlay::setActiveTab(Tab t)
{
    if (t == activeTab) return;
    activeTab = t;
    refreshHeaderControls();
    resized();
    repaint();
}

void ProHudOverlay::visibilityChanged()
{
    if (isVisible())
    {
        refreshHeaderControls();
        resized();
        repaint();
    }
}

void ProHudOverlay::refreshFromExternalChange()
{
    if (!isVisible()) return;
    refreshHeaderControls();
    repaint();
}

void ProHudOverlay::refreshHeaderControls()
{
    const bool isSeq     = (activeTab == Tab::Seq);
    const bool isSampler = (activeTab == Tab::Sampler);
    const bool isXy      = (activeTab == Tab::ChaosXy);

    tabSeqProBtn.setToggleState(isSeq, juce::dontSendNotification);
    tabSeqProBtn.setColour(juce::TextButton::buttonColourId, SpaceColours::bg.brighter(0.08f));
    tabSeqProBtn.setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonCyan.withAlpha(0.32f));
    tabSeqProBtn.setColour(juce::TextButton::textColourOffId, SpaceColours::txtMid());
    tabSeqProBtn.setColour(juce::TextButton::textColourOnId, SpaceColours::neonCyan);

    tabSamplerProBtn.setToggleState(isSampler, juce::dontSendNotification);
    tabSamplerProBtn.setColour(juce::TextButton::buttonColourId, SpaceColours::bg.brighter(0.08f));
    tabSamplerProBtn.setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonMagenta.withAlpha(0.32f));
    tabSamplerProBtn.setColour(juce::TextButton::textColourOffId, SpaceColours::txtMid());
    tabSamplerProBtn.setColour(juce::TextButton::textColourOnId, SpaceColours::neonMagenta);

    tabChaosXyBtn.setToggleState(isXy, juce::dontSendNotification);
    tabChaosXyBtn.setColour(juce::TextButton::buttonColourId, SpaceColours::bg.brighter(0.08f));
    tabChaosXyBtn.setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonPurple.withAlpha(0.35f));
    tabChaosXyBtn.setColour(juce::TextButton::textColourOffId, SpaceColours::txtMid());
    tabChaosXyBtn.setColour(juce::TextButton::textColourOnId, SpaceColours::neonPurple.brighter(0.35f));

    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
    {
        auto& btn = chButtons[static_cast<size_t>(ch)];
        btn.setVisible(isSeq);
        const bool sel = (ch == selectedChannel);
        const auto col = SpaceColours::channelColor(ch);
        btn.setToggleState(sel, juce::dontSendNotification);
        btn.setColour(juce::TextButton::buttonOnColourId, col);
        btn.setColour(juce::TextButton::buttonColourId,
                      sel ? col.withAlpha(0.88f) : SpaceColours::bg.brighter(0.08f));
        btn.setColour(juce::TextButton::textColourOffId,
                      sel ? juce::Colours::black : SpaceColours::txtMid());
    }

    lenBtn.setVisible(isSeq);
    rndBtn.setVisible(isSeq);
    clrBtn.setVisible(isSeq);
    lenBtn.setButtonText("LEN: " + juce::String(sequencer.getPatternLength(selectedChannel)) + "S");
    acidScaleBtn.setButtonText(Sequencer::acidScaleName(sequencer.acidScale.load(std::memory_order_relaxed)));
    const bool isBass = isSeq && (selectedChannel >= 6);
    acidRndBtn.setVisible(isBass);
    acidScaleBtn.setVisible(isBass);

    // Sampler Pro controls
    samplerDeckBtn.setVisible(isSampler);
    chaosBankBtn.setVisible(isSampler);
    chaosTrigBtn.setVisible(isSampler);
    chaosLoopBtn.setVisible(isSampler);
    chaosRevBtn.setVisible(isSampler);
    chaosStutBtn.setVisible(isSampler);
    chaosWavBtn.setVisible(isSampler);
    if (isSampler)
    {
        auto& bus = activeBus();
        samplerDeckBtn.setButtonText(activeSamplerIdx == 1 ? "SMPL B" : "SMPL A");
        const int selPad = std::clamp(bus.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1);
        chaosBankBtn.setButtonText("P" + juce::String(selPad + 1) + " " + bus.getPadDisplayName(selPad));
        const int lm = bus.loopMode.load(std::memory_order_relaxed);
        chaosLoopBtn.setButtonText(ChaosSampleBus::loopModeName(lm));
        chaosLoopBtn.setColour(juce::TextButton::buttonColourId,
            lm > 0 ? SpaceColours::neonMagenta.withAlpha(0.75f) : SpaceColours::bg.brighter(0.08f));
        const bool rev = bus.userReverse.load(std::memory_order_relaxed);
        chaosRevBtn.setToggleState(rev, juce::dontSendNotification);
        chaosRevBtn.setColour(juce::TextButton::buttonColourId,
            rev ? SpaceColours::neonCyan.withAlpha(0.75f) : SpaceColours::bg.brighter(0.08f));
    }

    // Chaosillator X-Y controls
    xyTargetBtn.setVisible(isXy);
    xyModeBtn.setVisible(isXy);
    xyHoldBtn.setVisible(isXy);
    if (isXy)
    {
        const int tgt = chaosillator.target.load(std::memory_order_relaxed);
        xyTargetBtn.setButtonText("TARGET: " + juce::String(Chaosillator::targetName(tgt)));
        xyModeBtn.setButtonText("FX: " + juce::String(Chaosillator::modeName(chaosillator.mode.load(std::memory_order_relaxed))));
        const bool hld = chaosillator.hold.load(std::memory_order_relaxed);
        xyHoldBtn.setToggleState(hld, juce::dontSendNotification);
        xyHoldBtn.setColour(juce::TextButton::buttonColourId,
            hld ? SpaceColours::neonYellow.withAlpha(0.85f) : SpaceColours::bg.brighter(0.08f));
        xyHoldBtn.setColour(juce::TextButton::textColourOffId,
            hld ? juce::Colours::black : SpaceColours::txtMid());
    }
}

void ProHudOverlay::resized()
{
    const auto bounds = getLocalBounds();
    const int pad = 12;

    const int hdrY = 10;
    const int hdrH = 26;
    int x = pad;

    tabSeqProBtn.setBounds(x, hdrY, 68, hdrH); x += 72;
    tabSamplerProBtn.setBounds(x, hdrY, 94, hdrH); x += 98;
    tabChaosXyBtn.setBounds(x, hdrY, 82, hdrH); x += 92;
    closeBtn.setBounds(bounds.getRight() - pad - 116, hdrY, 116, hdrH);

    if (activeTab == Tab::Seq)
    {
        const int chW = 54;
        for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
        {
            chButtons[static_cast<size_t>(ch)].setBounds(x, hdrY, chW, hdrH);
            x += chW + 3;
        }
        x += 6;
        lenBtn.setBounds(x, hdrY, 66, hdrH); x += 70;
        rndBtn.setBounds(x, hdrY, 40, hdrH); x += 44;
        clrBtn.setBounds(x, hdrY, 40, hdrH); x += 46;
        acidRndBtn.setBounds(x, hdrY, 44, hdrH); x += 48;
        acidScaleBtn.setBounds(x, hdrY, 56, hdrH);

        gridArea = bounds.reduced(pad, 0).withTop(hdrY + hdrH + 14).withBottom(bounds.getBottom() - 12);
        const bool isBass = (selectedChannel >= 6);
        const int totalH = gridArea.getHeight();
        int curY = gridArea.getY() + 18;
        const int availH = std::max(160, totalH - 18);
        if (isBass)
        {
            const int stepH = static_cast<int>(static_cast<float>(availH) * 0.19f);
            const int velH  = static_cast<int>(static_cast<float>(availH) * 0.19f);
            const int probH = static_cast<int>(static_cast<float>(availH) * 0.15f);
            const int micH  = static_cast<int>(static_cast<float>(availH) * 0.16f);
            const int noteH = static_cast<int>(static_cast<float>(availH) * 0.10f);
            const int flagH = std::max(14, (availH - stepH - velH - probH - micH - noteH - 35) / 4);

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
            const int stepH = static_cast<int>(static_cast<float>(availH) * 0.25f);
            const int velH  = static_cast<int>(static_cast<float>(availH) * 0.25f);
            const int probH = static_cast<int>(static_cast<float>(availH) * 0.23f);
            const int micH  = std::max(40, availH - stepH - velH - probH - 24);

            stepRowRect  = { gridArea.getX(), curY, gridArea.getWidth(), stepH }; curY += stepH + 8;
            velRowRect   = { gridArea.getX(), curY, gridArea.getWidth(), velH  }; curY += velH  + 8;
            probRowRect  = { gridArea.getX(), curY, gridArea.getWidth(), probH }; curY += probH + 8;
            microRowRect = { gridArea.getX(), curY, gridArea.getWidth(), micH  };
            bassNoteRect = bassSlideRect = bassAccentRect = bassOctUpRect = bassOctDownRect = {};
        }
        chaosWaveRect = chaosXyRect = chaosGateRect = {};
    }
    else if (activeTab == Tab::Sampler)
    {
        samplerDeckBtn.setBounds(x, hdrY, 64, hdrH); x += 70;
        chaosBankBtn.setBounds(x, hdrY, 148, hdrH); x += 154;
        chaosTrigBtn.setBounds(x, hdrY, 60,  hdrH); x += 66;
        chaosLoopBtn.setBounds(x, hdrY, 92,  hdrH); x += 98;
        chaosRevBtn.setBounds (x, hdrY, 56,  hdrH); x += 62;
        chaosStutBtn.setBounds(x, hdrY, 64,  hdrH); x += 70;
        chaosWavBtn.setBounds (x, hdrY, 104, hdrH);

        gridArea = bounds.reduced(pad, 0).withTop(hdrY + hdrH + 16).withBottom(bounds.getBottom() - 14);
        const int waveH = static_cast<int>(static_cast<float>(gridArea.getHeight()) * 0.72f);
        chaosWaveRect = { gridArea.getX(), gridArea.getY(), gridArea.getWidth(), waveH };
        chaosXyRect   = {};
        chaosGateRect = { gridArea.getX(), chaosWaveRect.getBottom() + 18, gridArea.getWidth(),
                          std::max(44, gridArea.getBottom() - (chaosWaveRect.getBottom() + 18)) };
    }
    else // Tab::ChaosXy
    {
        xyTargetBtn.setBounds(x, hdrY, 156, hdrH); x += 162;
        xyModeBtn.setBounds  (x, hdrY, 110, hdrH); x += 116;
        xyHoldBtn.setBounds  (x, hdrY, 76,  hdrH);

        gridArea = bounds.reduced(pad, 0).withTop(hdrY + hdrH + 14).withBottom(bounds.getBottom() - 14);
        chaosXyRect = gridArea;
        chaosWaveRect = chaosGateRect = {};
    }
}

juce::Rectangle<int> ProHudOverlay::stepColRect(int step, const juce::Rectangle<int>& row) const
{
    const int x0 = row.getX() + kLabelW;
    const int w  = std::max(64, row.getWidth() - kLabelW);
    const int barIdx = step / 16;
    const int usableW = w - 3 * kGroupGap;
    const float colW = static_cast<float>(usableW) / 64.0f;
    const int sx = x0 + static_cast<int>(std::floor(static_cast<float>(step) * colW)) + barIdx * kGroupGap;
    const int nx = x0 + static_cast<int>(std::floor(static_cast<float>(step + 1) * colW)) + barIdx * kGroupGap;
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
    SpaceColours::ScopedContext ctxGuard(uiCtx);
    const auto& th = SpaceColours::theme();
    g.fillAll(th.bg.darker(0.18f));
    if (activeTab == Tab::Seq)
        paintSeqPro(g);
    else if (activeTab == Tab::Sampler)
        paintSamplerPro(g);
    else
        paintChaosXy(g);
}

void ProHudOverlay::paintSeqPro(juce::Graphics& g)
{
    const auto& th = SpaceColours::theme();
    const auto chCol = SpaceColours::channelColor(selectedChannel);
    const int patLen = sequencer.getPatternLength(selectedChannel);
    const int curStep = sequencer.currentSteps[static_cast<size_t>(selectedChannel)].load(std::memory_order_relaxed);
    const bool playing = sequencer.isPlaying.load(std::memory_order_relaxed);

    g.setColour(chCol.withAlpha(0.35f));
    g.drawRoundedRectangle(gridArea.toFloat().expanded(4.0f, 4.0f), 6.0f, 1.2f);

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

        {
            const auto r = stepColRect(s, velRowRect);
            g.setColour(th.panelBg.withAlpha(0.65f));
            g.fillRect(r);
            const float norm = static_cast<float>(sequencer.getVelocity(selectedChannel, s)) / 127.0f;
            const int h = std::max(1, static_cast<int>(std::round(norm * static_cast<float>(r.getHeight()))));
            g.setColour(SpaceColours::neonCyan.withAlpha((on ? 0.85f : 0.25f) * dimAlpha));
            g.fillRect(r.withTop(r.getBottom() - h));
        }

        {
            const auto r = stepColRect(s, probRowRect);
            g.setColour(th.panelBg.withAlpha(0.65f));
            g.fillRect(r);
            const float norm = static_cast<float>(sequencer.getProbability(selectedChannel, s)) / 100.0f;
            const int h = std::max(1, static_cast<int>(std::round(norm * static_cast<float>(r.getHeight()))));
            g.setColour(SpaceColours::neonYellow.withAlpha((on ? 0.82f : 0.22f) * dimAlpha));
            g.fillRect(r.withTop(r.getBottom() - h));
        }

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
                const int h = std::max(2, static_cast<int>(std::round(std::abs(norm) * static_cast<float>(halfH))));
                const auto bar = (mt > 0)
                    ? juce::Rectangle<int>(r.getX(), cy - h, r.getWidth(), h)
                    : juce::Rectangle<int>(r.getX(), cy, r.getWidth(), h);
                g.setColour(SpaceColours::neonCyan.withAlpha((on ? 0.90f : 0.35f) * dimAlpha));
                g.fillRect(bar);
            }
            else if (s < patLen)
            {
                const auto dotCol = on ? SpaceColours::neonCyan.withAlpha(0.75f * dimAlpha)
                                       : SpaceColours::txtDim().withAlpha(0.28f * dimAlpha);
                g.setColour(dotCol);
                g.fillEllipse(static_cast<float>(r.getCentreX()) - 2.2f, static_cast<float>(cy) - 2.2f, 4.4f, 4.4f);
            }
        }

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

void ProHudOverlay::paintSamplerPro(juce::Graphics& g)
{
    const auto& th = SpaceColours::theme();
    const auto magCol = SpaceColours::themed(SpaceColours::neonMagenta);

    const auto wr = chaosWaveRect.toFloat();
    g.setColour(th.panelBg.darker(0.25f));
    g.fillRoundedRectangle(wr, 6.0f);
    g.setColour(magCol.withAlpha(0.45f));
    g.drawRoundedRectangle(wr, 6.0f, 1.2f);

    const float cy = wr.getCentreY();
    const float halfH = wr.getHeight() * 0.43f;
    g.setColour(SpaceColours::txtDim().withAlpha(0.25f));
    g.drawHorizontalLine(static_cast<int>(cy), wr.getX() + 8.0f, wr.getRight() - 8.0f);

    const int nPts = ChaosSampleBus::PREVIEW_POINTS;
    const float innerW = wr.getWidth() - 16.0f;
    const float x0 = wr.getX() + 8.0f;
    const float colW = innerW / static_cast<float>(nPts);

    auto& bus = activeBus();
    for (int i = 0; i < nPts; ++i)
    {
        const float amp = std::abs(bus.getPreviewSample(i));
        const float bh  = std::max(2.0f, amp * halfH * 2.0f);
        const float bx  = x0 + static_cast<float>(i) * colW;
        g.setColour(magCol.withAlpha(0.32f + amp * 0.55f));
        g.fillRect(bx, cy - bh * 0.5f, std::max(2.0f, colW - 1.5f), bh);
    }

    const int selPadWave = std::clamp(bus.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1);
    const auto& selPadRef = bus.pads[static_cast<size_t>(selPadWave)];
    const float startNorm = std::clamp(selPadRef.sliceStart.load(std::memory_order_relaxed), 0.0f, 0.94f);
    const float endNorm   = std::clamp(selPadRef.sliceEnd.load(std::memory_order_relaxed), startNorm + 0.04f, 1.0f);
    const float sx = x0 + startNorm * innerW;
    const float exMark = x0 + endNorm * innerW;
    if (startNorm > 0.005f)
    {
        g.setColour(SpaceColours::oledBg().withAlpha(0.50f));
        g.fillRect(x0, wr.getY() + 6.0f, sx - x0, wr.getHeight() - 12.0f);
    }
    if (endNorm < 0.995f)
    {
        g.setColour(SpaceColours::oledBg().withAlpha(0.50f));
        g.fillRect(exMark, wr.getY() + 6.0f, (x0 + innerW) - exMark, wr.getHeight() - 12.0f);
    }
    g.setColour(SpaceColours::neonYellow);
    g.drawVerticalLine(static_cast<int>(sx), wr.getY() + 6.0f, wr.getBottom() - 6.0f);
    g.setFont(SpaceArt::monoFont(9.5f, true));
    const bool flipStartLbl = (sx + 94.0f > wr.getRight());
    g.drawText("START " + juce::String(static_cast<int>(std::round(startNorm * 100.0f))) + "%",
               flipStartLbl ? (static_cast<int>(sx) - 94) : (static_cast<int>(sx) + 4),
               chaosWaveRect.getY() + 6, 90, 16,
               flipStartLbl ? juce::Justification::centredRight : juce::Justification::centredLeft);

    const auto endCol = SpaceColours::themed(SpaceColours::neonOrange);
    g.setColour(endCol);
    g.drawVerticalLine(static_cast<int>(exMark), wr.getY() + 6.0f, wr.getBottom() - 6.0f);
    const bool flipEndLbl = (exMark + 76.0f > wr.getRight());
    g.drawText("END " + juce::String(static_cast<int>(std::round(endNorm * 100.0f))) + "%",
               flipEndLbl ? (static_cast<int>(exMark) - 76) : (static_cast<int>(exMark) + 4),
               chaosWaveRect.getY() + 24, 72, 16,
               flipEndLbl ? juce::Justification::centredRight : juce::Justification::centredLeft);

    const float padPh = selPadRef.playheadNorm.load(std::memory_order_relaxed);
    const float ph = (padPh >= 0.0f) ? padPh : bus.getPlayheadNorm();
    if (ph >= 0.0f && ph <= 1.0f)
    {
        const float px = x0 + ph * innerW;
        g.setColour(SpaceColours::neonCyan);
        g.drawVerticalLine(static_cast<int>(px), wr.getY() + 4.0f, wr.getBottom() - 4.0f);
    }

    g.setFont(SpaceArt::silkFont(8.5f, true));
    g.setColour(SpaceColours::txtDim());
    g.drawText("CLICK/DRAG: START  |  SHIFT+CLICK/DRAG: END  & AUDITION",
               chaosWaveRect.getX(), chaosWaveRect.getBottom() - 20, chaosWaveRect.getWidth() - 12, 16,
               juce::Justification::centredRight);

    g.setFont(SpaceArt::silkFont(8.5f, true));
    g.setColour(magCol);
    g.drawText("4-PAD MINI-SAMPLER BANK  (CLICK: PLAY/QNT  |  SHIFT+CLICK: INSTANT  |  FOOTER: STOP / LOOP / REV)",
               chaosGateRect.getX(), chaosGateRect.getY() - 16, 620, 14, juce::Justification::centredLeft);

    const int selPad = std::clamp(bus.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1);
    const float padGap = 10.0f;
    const float padW = (static_cast<float>(chaosGateRect.getWidth()) - padGap * 3.0f) / 4.0f;
    const auto greenCol  = SpaceColours::themed(SpaceColours::neonGreen);
    const auto yellowCol = SpaceColours::themed(SpaceColours::neonYellow);
    const auto cyanCol   = SpaceColours::themed(SpaceColours::neonCyan);

    for (int p = 0; p < ChaosSampleBus::NUM_PADS; ++p)
    {
        const auto& pad = bus.pads[static_cast<size_t>(p)];
        const bool isSel    = (p == selPad);
        const bool isPlay   = pad.playing.load(std::memory_order_relaxed);
        const bool isQueued = pad.queuedTrigger.load(std::memory_order_relaxed);
        const bool isLoop   = pad.loopEnabled.load(std::memory_order_relaxed);
        const bool isRev    = pad.reverse.load(std::memory_order_relaxed);
        const float pPh     = pad.playheadNorm.load(std::memory_order_relaxed);
        const float pPk     = std::clamp(pad.peakOut.load(std::memory_order_relaxed) * 1.4f, 0.0f, 1.0f);
        const int pVolPct   = static_cast<int>(std::round(pad.gain.load(std::memory_order_relaxed) * 100.0f));
        const int pSemis    = static_cast<int>(std::round(pad.pitchSemis.load(std::memory_order_relaxed)));

        const auto pr = juce::Rectangle<float>(static_cast<float>(chaosGateRect.getX()) + static_cast<float>(p) * (padW + padGap),
                                               static_cast<float>(chaosGateRect.getY()),
                                               padW, static_cast<float>(chaosGateRect.getHeight()));
        g.setColour(isPlay ? magCol.withAlpha(0.18f) : th.panelBg.darker(0.25f));
        g.fillRoundedRectangle(pr, 5.0f);
        g.setColour(isQueued ? yellowCol : (isPlay ? greenCol : (isSel ? magCol : th.sectionLine.withAlpha(0.65f))));
        g.drawRoundedRectangle(pr, 5.0f, (isSel || isPlay || isQueued) ? 1.6f : 1.0f);

        const auto hdrR = pr.withHeight(22.0f);
        g.setColour(isSel ? magCol.withAlpha(0.22f) : juce::Colours::white.withAlpha(0.04f));
        g.fillRoundedRectangle(hdrR, 4.0f);
        g.setFont(SpaceArt::monoFont(9.5f, true));
        g.setColour(isSel ? juce::Colours::white : magCol);
        g.drawText("PAD " + juce::String(p + 1) + "  //  " + bus.getPadDisplayName(p),
                   static_cast<int>(hdrR.getX() + 8), static_cast<int>(hdrR.getY()),
                   static_cast<int>(hdrR.getWidth() - 26), 22, juce::Justification::centredLeft);
        g.setColour(isQueued ? yellowCol : (isPlay ? greenCol : SpaceColours::txtDim().withAlpha(0.35f)));
        g.fillEllipse(hdrR.getRight() - 14.0f, hdrR.getCentreY() - 4.0f, 8.0f, 8.0f);

        const auto bodyR = juce::Rectangle<float>(pr.getX() + 6.0f, hdrR.getBottom() + 4.0f,
                                                  pr.getWidth() - 12.0f, pr.getHeight() - 56.0f);
        g.setColour(isPlay ? greenCol.withAlpha(0.14f) : juce::Colours::white.withAlpha(0.03f));
        g.fillRoundedRectangle(bodyR, 4.0f);
        g.setFont(SpaceArt::monoFont(10.5f, true));
        g.setColour(isQueued ? yellowCol : (isPlay ? greenCol : (isLoop ? yellowCol : SpaceColours::txtBright())));
        g.drawText(isQueued ? "QUEUED" : (isPlay ? (isLoop ? "LOOPING" : "PLAYING") : (isLoop ? "LOOP READY" : "TRIG")),
                   bodyR.withHeight(bodyR.getHeight() * 0.55f).toNearestInt(), juce::Justification::centred);
        g.setFont(SpaceArt::monoFont(8.5f, true));
        g.setColour(SpaceColours::txtMid());
        g.drawText("VOL " + juce::String(pVolPct) + "%   |   PITCH " + (pSemis >= 0 ? "+" : "") + juce::String(pSemis) + " st",
                   bodyR.withTrimmedTop(bodyR.getHeight() * 0.48f).toNearestInt(), juce::Justification::centred);

        const float fill = (isPlay && pPh >= 0.0f) ? std::clamp(pPh, 0.0f, 1.0f) : pPk;
        if (fill > 0.02f)
        {
            g.setColour((pPk > 0.85f ? yellowCol : greenCol).withAlpha(0.88f));
            g.fillRoundedRectangle(bodyR.getX() + 4.0f, bodyR.getBottom() - 4.5f,
                                   (bodyR.getWidth() - 8.0f) * fill, 3.0f, 1.5f);
        }

        const auto footR = juce::Rectangle<float>(pr.getX() + 6.0f, pr.getBottom() - 26.0f, pr.getWidth() - 12.0f, 20.0f);
        const float bw = (footR.getWidth() - 8.0f) / 3.0f;
        auto drawBtn = [&](int idxB, const char* lbl, bool lit, juce::Colour col) {
            const auto br = juce::Rectangle<float>(footR.getX() + static_cast<float>(idxB) * (bw + 4.0f),
                                                   footR.getY(), bw, footR.getHeight());
            g.setColour(lit ? col.withAlpha(0.32f) : SpaceColours::keyOffBg());
            g.fillRoundedRectangle(br, 3.0f);
            g.setColour(lit ? col : col.withAlpha(0.38f));
            g.drawRoundedRectangle(br, 3.0f, 0.8f);
            g.setFont(SpaceArt::monoFont(8.2f, true));
            g.setColour(lit ? juce::Colours::white : SpaceColours::txtMid());
            g.drawText(lbl, br.toNearestInt(), juce::Justification::centred);
        };
        drawBtn(0, "STOP", isPlay, SpaceColours::neonRed);
        drawBtn(1, "LOOP", isLoop, yellowCol);
        drawBtn(2, "REV",  isRev,  cyanCol);
    }
}

void ProHudOverlay::paintChaosXy(juce::Graphics& g)
{
    const auto& th = SpaceColours::theme();
    const auto xr = chaosXyRect.toFloat();
    const bool liveOn = chaosillator.isLiveActive();
    const auto xyCol = liveOn ? SpaceColours::neonCyan : SpaceColours::neonPurple;
    g.setColour(th.panelBg.darker(0.32f));
    g.fillRoundedRectangle(xr, 6.0f);
    g.setColour(xyCol.withAlpha(liveOn ? 0.85f : 0.45f));
    g.drawRoundedRectangle(xr, 6.0f, liveOn ? 1.8f : 1.2f);

    // 8x8 CRT crosshair grid
    g.setColour(xyCol.withAlpha(0.12f));
    for (int gIdx = 1; gIdx < 8; ++gIdx)
    {
        const float gx = xr.getX() + xr.getWidth()  * (static_cast<float>(gIdx) * 0.125f);
        const float gy = xr.getY() + xr.getHeight() * (static_cast<float>(gIdx) * 0.125f);
        g.drawVerticalLine(static_cast<int>(gx), xr.getY() + 8.0f, xr.getBottom() - 8.0f);
        g.drawHorizontalLine(static_cast<int>(gy), xr.getX() + 8.0f, xr.getRight() - 8.0f);
    }

    const float pxNorm = chaosillator.padX.load(std::memory_order_relaxed);
    const float pyNorm = chaosillator.padY.load(std::memory_order_relaxed);
    const float cx = xr.getX() + 12.0f + pxNorm * (xr.getWidth() - 24.0f);
    const float cy = xr.getBottom() - 12.0f - pyNorm * (xr.getHeight() - 24.0f);

    if (liveOn)
    {
        g.setColour(xyCol.withAlpha(0.22f));
        g.fillEllipse(cx - 28.0f, cy - 28.0f, 56.0f, 56.0f);
    }
    g.setColour(xyCol.withAlpha(0.45f));
    g.drawHorizontalLine(static_cast<int>(cy), xr.getX() + 8.0f, xr.getRight() - 8.0f);
    g.drawVerticalLine(static_cast<int>(cx), xr.getY() + 8.0f, xr.getBottom() - 8.0f);
    g.setColour(liveOn ? juce::Colours::white : xyCol);
    g.fillEllipse(cx - 7.0f, cy - 7.0f, 14.0f, 14.0f);

    const int tgt = chaosillator.target.load(std::memory_order_relaxed);
    const int md  = chaosillator.mode.load(std::memory_order_relaxed);
    g.setFont(SpaceArt::monoFont(11.0f, true));
    g.setColour(xyCol);
    g.drawText("CHAOSILLATOR X-Y  //  " + juce::String(Chaosillator::modeName(md))
               + "  ->  " + juce::String(Chaosillator::targetName(tgt)),
               chaosXyRect.getX() + 14, chaosXyRect.getY() + 10, chaosXyRect.getWidth() - 28, 18,
               juce::Justification::centredLeft);

    g.setFont(SpaceArt::monoFont(9.5f, true));
    g.setColour(xyCol.withAlpha(0.75f));
    g.drawText(juce::String("Y: ") + Chaosillator::axisYName(md),
               chaosXyRect.getX() + 14, chaosXyRect.getY() + 30, 140, 16, juce::Justification::centredLeft);
    g.drawText(juce::String("X: ") + Chaosillator::axisXName(md),
               chaosXyRect.getX() + 14, chaosXyRect.getBottom() - 24, 140, 18, juce::Justification::centredLeft);

    g.setFont(SpaceArt::monoFont(9.5f, false));
    g.setColour(SpaceColours::txtDim());
    g.drawText("X:" + juce::String(static_cast<int>(std::round(pxNorm * 100.0f)))
               + "%   Y:" + juce::String(static_cast<int>(std::round(pyNorm * 100.0f))) + "%"
               + (liveOn ? "   [LIVE]" : "   [TOUCH & DRAG PAD]"),
               chaosXyRect.getX() + 14, chaosXyRect.getBottom() - 24, chaosXyRect.getWidth() - 28, 18,
               juce::Justification::centredRight);
}

void ProHudOverlay::applyDragAt(const juce::MouseEvent& e, bool isDown)
{
    if (dragZone == DragZone::ChaosXy)
    {
        const float x0 = static_cast<float>(chaosXyRect.getX() + 10);
        const float y0 = static_cast<float>(chaosXyRect.getY() + 10);
        const float w  = std::max(1.0f, static_cast<float>(chaosXyRect.getWidth() - 20));
        const float h  = std::max(1.0f, static_cast<float>(chaosXyRect.getHeight() - 20));
        const float nx = std::clamp((static_cast<float>(e.x) - x0) / w, 0.0f, 1.0f);
        const float ny = std::clamp(1.0f - (static_cast<float>(e.y) - y0) / h, 0.0f, 1.0f);
        chaosillator.padX.store(nx, std::memory_order_relaxed);
        chaosillator.padY.store(ny, std::memory_order_relaxed);
        chaosillator.engaged.store(true, std::memory_order_relaxed);
        if (auto* px = apvtsRef.getParameter(ParamId::XY_X)) px->setValueNotifyingHost(nx);
        if (auto* py = apvtsRef.getParameter(ParamId::XY_Y)) py->setValueNotifyingHost(ny);
        repaint();
        return;
    }

    if (dragZone == DragZone::ChaosWave)
    {
        const float x0 = static_cast<float>(chaosWaveRect.getX() + 8);
        const float innerW = std::max(1.0f, static_cast<float>(chaosWaveRect.getWidth() - 16));
        const float norm = std::clamp((static_cast<float>(e.x) - x0) / innerW, 0.0f, 1.0f);
        auto& bus = activeBus();
        const int selPad = std::clamp(bus.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1);
        auto& pad = bus.pads[static_cast<size_t>(selPad)];
        if (e.mods.isShiftDown())
        {
            const float curStart = pad.sliceStart.load(std::memory_order_relaxed);
            pad.sliceEnd.store(std::clamp(norm, curStart + 0.04f, 1.0f), std::memory_order_release);
        }
        else
        {
            const float clampedStart = std::min(norm, 0.94f);
            pad.sliceStart.store(clampedStart, std::memory_order_release);
            if (pad.sliceEnd.load(std::memory_order_relaxed) < clampedStart + 0.04f)
                pad.sliceEnd.store(std::min(1.0f, clampedStart + 0.04f), std::memory_order_release);
            bus.sliceStartNorm.store(clampedStart, std::memory_order_relaxed);
        }
        if (isDown)
            bus.triggerPad(selPad);
        repaint();
        return;
    }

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

    if (activeTab == Tab::Sampler)
    {
        if (chaosWaveRect.contains(e.getPosition()))
        {
            dragZone = DragZone::ChaosWave;
            applyDragAt(e, true);
            return;
        }
        if (chaosGateRect.contains(e.getPosition()))
        {
            auto& bus = activeBus();
            const float padGap = 10.0f;
            const float padW = (static_cast<float>(chaosGateRect.getWidth()) - padGap * 3.0f) / 4.0f;
            const float ex = static_cast<float>(e.x), ey = static_cast<float>(e.y);
            for (int p = 0; p < ChaosSampleBus::NUM_PADS; ++p)
            {
                const auto pr = juce::Rectangle<float>(static_cast<float>(chaosGateRect.getX()) + static_cast<float>(p) * (padW + padGap),
                                                       static_cast<float>(chaosGateRect.getY()),
                                                       padW, static_cast<float>(chaosGateRect.getHeight()));
                if (!pr.contains(ex, ey)) continue;
                bus.selectedPad.store(p, std::memory_order_release);
                bus.syncPreviewFromPad(p);
                if (e.mods.isRightButtonDown())
                {
                    const auto& pad = bus.pads[static_cast<size_t>(p)];
                    juce::PopupMenu menu;
                    menu.addSectionHeader("SAMPLER " + juce::String(activeSamplerIdx == 1 ? "B" : "A") + " // PAD " + juce::String(p + 1));
                    menu.addItem(100, "Load WAV / AIFF...");
                    menu.addItem(101, "Clear Custom WAV", pad.hasCustom.load(std::memory_order_acquire));
                    menu.addItem(104, "Toggle Loop",    true, pad.loopEnabled.load(std::memory_order_relaxed));
                    menu.addItem(105, "Toggle Reverse", true, pad.reverse.load(std::memory_order_relaxed));
                    menu.addItem(106, "Mute Pad",       true, pad.muted.load(std::memory_order_relaxed));
                    {
                        const int cg = pad.chokeGroup.load(std::memory_order_relaxed);
                        juce::PopupMenu chokeSub;
                        chokeSub.addItem(120, "OFF (Polyphonic)", true, cg == 0);
                        chokeSub.addItem(121, "Group A (Choke)",  true, cg == 1);
                        chokeSub.addItem(122, "Group B (Choke)",  true, cg == 2);
                        menu.addSubMenu("Choke Group", chokeSub);
                    }
                    menu.addItem(125, "Reset Trim & Pan");
                    menu.addSeparator();
                    juce::PopupMenu bankSub;
                    const int curB = pad.bankIdx.load(std::memory_order_relaxed);
                    for (int b = 0; b < ChaosSampleBus::NUM_FACTORY_BANKS; ++b)
                        bankSub.addItem(200 + b, ChaosSampleBus::bankName(b), true, curB == b);
                    menu.addSubMenu("Factory Sample", bankSub);
                    juce::Component::SafePointer<ProHudOverlay> safeThis(this);
                    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(pr.toNearestInt())),
                        [safeThis, p](int r) {
                            if (safeThis == nullptr || r == 0) return;
                            auto& bRef = safeThis->activeBus();
                            if (r == 100 && safeThis->onRequestChaosLoadWav) safeThis->onRequestChaosLoadWav();
                            else if (r == 101) bRef.clearPadCustomFile(p, p % ChaosSampleBus::NUM_FACTORY_BANKS);
                            else if (r == 104) bRef.togglePadLoop(p);
                            else if (r == 105) bRef.togglePadReverse(p);
                            else if (r == 106) bRef.togglePadMute(p);
                            else if (r >= 120 && r <= 122)
                                bRef.pads[static_cast<size_t>(p)].chokeGroup.store(r - 120, std::memory_order_release);
                            else if (r == 125)
                            {
                                auto& pd = bRef.pads[static_cast<size_t>(p)];
                                pd.sliceStart.store(0.0f, std::memory_order_release);
                                pd.sliceEnd.store(1.0f, std::memory_order_release);
                                pd.pan.store(0.5f, std::memory_order_release);
                            }
                            else if (r >= 200 && r < 200 + ChaosSampleBus::NUM_FACTORY_BANKS)
                                bRef.setPadBank(p, r - 200);
                            safeThis->refreshHeaderControls();
                            safeThis->repaint();
                        });
                    refreshHeaderControls();
                    repaint();
                    return;
                }
                const auto footR = juce::Rectangle<float>(pr.getX() + 6.0f, pr.getBottom() - 26.0f, pr.getWidth() - 12.0f, 20.0f);
                if (footR.contains(ex, ey))
                {
                    const int sub = std::clamp(static_cast<int>((ex - footR.getX()) * 3.0f / std::max(1.0f, footR.getWidth())), 0, 2);
                    if (sub == 0)      bus.stopPad(p);
                    else if (sub == 1) bus.togglePadLoop(p);
                    else               bus.togglePadReverse(p);
                }
                else if (e.mods.isShiftDown())
                    bus.togglePadPlay(p);
                else
                    bus.queueOrTogglePad(p, sequencer.isPlaying.load(std::memory_order_relaxed),
                                         sequencer.quantizeMode.load(std::memory_order_relaxed));
                refreshHeaderControls();
                repaint();
                return;
            }
        }
        return;
    }
    if (activeTab == Tab::ChaosXy)
    {
        if (chaosXyRect.contains(e.getPosition()))
        {
            dragZone = DragZone::ChaosXy;
            applyDragAt(e, true);
        }
        return;
    }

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
        if (e.getNumberOfClicks() <= 1)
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
    if (dragZone == DragZone::ChaosXy)
    {
        chaosillator.engaged.store(false, std::memory_order_relaxed);
        repaint();
    }
    dragZone = DragZone::None;
    lastPaintedStep = -1;
    noteDragStep = -1;
}

void ProHudOverlay::mouseDoubleClick(const juce::MouseEvent& e)
{
    if (activeTab == Tab::ChaosXy && chaosXyRect.contains(e.getPosition()))
    {
        chaosillator.padX.store(0.5f, std::memory_order_relaxed);
        chaosillator.padY.store(0.5f, std::memory_order_relaxed);
        if (auto* px = apvtsRef.getParameter(ParamId::XY_X)) px->setValueNotifyingHost(0.5f);
        if (auto* py = apvtsRef.getParameter(ParamId::XY_Y)) py->setValueNotifyingHost(0.5f);
        repaint();
        return;
    }
    if (activeTab != Tab::Seq) return;
    const int s = stepAtX(e.x);
    if (s < 0) return;
    if (microRowRect.contains(e.getPosition()))
    {
        sequencer.setMicroTiming(selectedChannel, s, 0);
        repaint();
    }
    else if (velRowRect.contains(e.getPosition()))
    {
        sequencer.setVelocity(selectedChannel, s, 100);
        repaint();
    }
    else if (probRowRect.contains(e.getPosition()))
    {
        sequencer.setProbability(selectedChannel, s, 100);
        repaint();
    }
    else if (bassNoteRect.contains(e.getPosition()) && selectedChannel >= 6)
    {
        sequencer.setBassNoteOffset(selectedChannel - 6, s, 0);
        repaint();
    }
}

void ProHudOverlay::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const int delta = (wheel.deltaY > 0.0f) ? 1 : (wheel.deltaY < 0.0f ? -1 : 0);
    if (delta == 0) return;

    if (activeTab == Tab::Sampler && chaosGateRect.contains(e.getPosition()))
    {
        auto& bus = activeBus();
        const float padGap = 10.0f;
        const float padW = (static_cast<float>(chaosGateRect.getWidth()) - padGap * 3.0f) / 4.0f;
        const float ex = static_cast<float>(e.x);
        for (int p = 0; p < ChaosSampleBus::NUM_PADS; ++p)
        {
            const float px0 = static_cast<float>(chaosGateRect.getX()) + static_cast<float>(p) * (padW + padGap);
            if (ex >= px0 && ex <= px0 + padW)
            {
                if (e.mods.isShiftDown())
                    bus.adjustPadPitch(p, static_cast<float>(delta));
                else
                    bus.adjustPadGain(p, static_cast<float>(delta) * 0.05f);
                repaint();
                return;
            }
        }
        return;
    }

    if (activeTab != Tab::Seq) return;

    if (lenBtn.getBounds().contains(e.getPosition()))
    {
        const int cur = sequencer.getPatternLength(selectedChannel);
        sequencer.expandPatternLength(selectedChannel, std::clamp(cur + delta, 1, 64));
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
    if (activeTab == Tab::Seq)
    {
        const int cur = sequencer.currentSteps[static_cast<size_t>(selectedChannel)].load(std::memory_order_relaxed);
        const bool isPlay = sequencer.isPlaying.load(std::memory_order_relaxed);
        if (cur != lastDrawnPlayStep || isPlay != lastDrawnPlaying)
        {
            lastDrawnPlayStep = cur;
            lastDrawnPlaying  = isPlay;
            repaint();
        }
    }
    else if (activeTab == Tab::Sampler)
    {
        auto& bus = activeBus();
        bool dirty = false;
        const int selP = std::clamp(bus.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1);
        const int selB = bus.pads[static_cast<size_t>(selP)].bankIdx.load(std::memory_order_relaxed);
        if (selP != lastDrawnSelectedPad || selB != lastDrawnPadBank)
        {
            lastDrawnSelectedPad = selP;
            lastDrawnPadBank = selB;
            refreshHeaderControls();
            dirty = true;
        }
        const float ph = bus.getPlayheadNorm();
        if (std::abs(ph - lastChaosPlayhead) > 0.002f)
        {
            lastChaosPlayhead = ph;
            dirty = true;
        }
        for (int p = 0; p < ChaosSampleBus::NUM_PADS; ++p)
        {
            const auto& pad = bus.pads[static_cast<size_t>(p)];
            const float pPh = pad.playheadNorm.load(std::memory_order_relaxed);
            const float pPk = pad.peakOut.load(std::memory_order_relaxed);
            const bool  pPl = pad.playing.load(std::memory_order_relaxed);
            const bool  pQ  = pad.queuedTrigger.load(std::memory_order_relaxed);
            const auto pi = static_cast<size_t>(p);
            if (std::abs(pPh - lastPadPlayheads[pi]) > 0.002f
                || std::abs(pPk - lastPadPeaks[pi]) > 0.008f
                || pPl != lastPadPlaying[pi]
                || pQ  != lastPadQueued[pi])
            {
                lastPadPlayheads[pi] = pPh;
                lastPadPeaks[pi] = pPk;
                lastPadPlaying[pi] = pPl;
                lastPadQueued[pi] = pQ;
                dirty = true;
            }
        }
        if (dirty) repaint();
    }
    else // Tab::ChaosXy
    {
        const float px = chaosillator.padX.load(std::memory_order_relaxed);
        const float py = chaosillator.padY.load(std::memory_order_relaxed);
        const bool live = chaosillator.isLiveActive();
        const int md = chaosillator.mode.load(std::memory_order_relaxed);
        const int tg = chaosillator.target.load(std::memory_order_relaxed);
        if (std::abs(px - lastDrawnXyX) > 0.001f || std::abs(py - lastDrawnXyY) > 0.001f
            || live != lastDrawnXyLive || md != lastDrawnXyMode || tg != lastDrawnXyTarget)
        {
            lastDrawnXyX = px;
            lastDrawnXyY = py;
            lastDrawnXyLive = live;
            lastDrawnXyMode = md;
            lastDrawnXyTarget = tg;
            refreshHeaderControls();
            repaint();
        }
    }
}
