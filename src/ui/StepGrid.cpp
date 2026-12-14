#include "StepGrid.h"
#include "../core/ParamIds.h"
#include "SpaceLookAndFeel.h"
#include "SpaceArt.h"
#include "EuclideanPopup.h"
#include <cmath>

namespace
{
static const char* kChannelTitles[8] = {
    "KICK", "SNARE", "HATS", "TOM",
    "PERC 1", "PERC 2", "BASS", "ACID"
};
static const char* kChannelShort[8] = {
    "KICK", "SNARE", "HATS", "TOM", "PERC1", "PERC2", "BASS", "ACID"
};
static const char* kChannelBadge[8] = {
    "[909 kick]", "[909 snare]", "[909 hat]", "[909 tom]",
    "[fm perc]", "[noise perc]", "[303 acid]", "[303 acid]"
};

static juce::String noteNameFromOffset(int8_t off)
{
    static const char* names[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
    const int midi = 48 + static_cast<int>(off);
    const int pc   = ((midi % 12) + 12) % 12;
    const int oct  = (midi / 12) - 1;
    return juce::String(names[pc]) + juce::String(oct);
}

// Clean mixi-inspired spaced vertical pill LED meter with calibrated 500ms Peak-Hold (#16)
static void drawChannelPillMeter(juce::Graphics& g, juce::Rectangle<float> area, float value, int numSegs, juce::Colour baseCol, bool isSampler = false, float peakHold = 0.0f)
{
    value = std::clamp(value, 0.0f, 1.0f);
    const int lit = static_cast<int>(std::round(value * static_cast<float>(numSegs)));
    const int pkIdx = (peakHold > 0.06f) ? std::clamp(static_cast<int>(std::round(peakHold * static_cast<float>(numSegs))) - 1, 0, numSegs - 1) : -1;
    const float gap = 2.0f;
    const float segH = (area.getHeight() - gap * static_cast<float>(numSegs - 1)) / static_cast<float>(numSegs);

    g.setColour(SpaceColours::oledBg());
    g.fillRoundedRectangle(area.expanded(1.5f), 2.5f);

    for (int i = 0; i < numSegs; ++i)
    {
        const float frac = static_cast<float>(i) / static_cast<float>(std::max(1, numSegs - 1));
        juce::Colour c = isSampler
            ? (frac > 0.78f ? SpaceColours::neonCyan : SpaceColours::themed(SpaceColours::neonMagenta))
            : (frac > 0.82f ? SpaceColours::neonRed : (frac > 0.60f ? SpaceColours::neonYellow : baseCol));

        const float sy = area.getBottom() - static_cast<float>(i + 1) * segH - static_cast<float>(i) * gap;
        const auto seg = juce::Rectangle<float>(area.getX(), sy, area.getWidth(), std::max(2.0f, segH));
        if (i < lit)
        {
            g.setColour(c.withAlpha(0.24f));
            g.fillRoundedRectangle(seg.expanded(0.8f), 1.5f);
            g.setColour(c);
            g.fillRoundedRectangle(seg, 1.2f);
        }
        else if (i == pkIdx)
        {
            // Suspended 500ms Peak-Hold micro-bar
            g.setColour(juce::Colours::white.withAlpha(0.88f));
            g.fillRoundedRectangle(seg.withHeight(std::max(1.8f, segH * 0.55f)), 1.0f);
        }
        else
        {
            g.setColour(c.withAlpha(0.09f));
            g.fillRoundedRectangle(seg, 1.2f);
        }
    }
}
} // namespace

StepGrid::StepGrid(Sequencer& seq, VoiceBank& voices, juce::AudioProcessorValueTreeState& apvts,
                   std::atomic<float>& bpm, std::atomic<bool>& internalPlay,
                   std::atomic<bool>& hostPlaying, VisualState& visState,
                   OutputAnalyzer& analyzer, SequencerUndo& undo,
                   ChaosSampleBus& chaosBus,
                   ChaosSampleBus& chaosBusB,
                   Chaosillator& xy,
                   BeatLfoBank& lfoBank,
                   QuickSlotBank& quickSlotsRef,
                   std::array<int, Sequencer::NUM_CHANNELS>& activeQuickSlotRef,
                   MidiLearnManager* midiLearn,
                   ChannelInsertFx* channelFx,
                   SlotOneShotFx* slotFx)
    : sequencer(seq), voiceBank(voices), apvtsRef(apvts), bpmRef(bpm),
      internalPlayRef(internalPlay), hostPlayingRef(hostPlaying),
      visualState(visState), analyzerRef(analyzer), undoRef(undo),
      chaosBusRef(chaosBus), chaosBusBRef(chaosBusB), chaosillatorRef(xy), lfoBankRef(lfoBank), midiLearnRef(midiLearn),
      quickSlots(quickSlotsRef), activeQuickSlot(activeQuickSlotRef),
      channelFxPtr(channelFx), slotFxPtr(slotFx)
{
    noiseTile = SpaceArt::makeNoiseTile(128);
    lastSlotFxType.fill(SlotOneShotFx::DubThrow);

    // ── Per-channel strip widgets (8 mirror-symmetric strips: Meter + VOL Fader + M/S + 4x 54px Knobs) ──
    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        const auto chCol = SpaceColours::channelColor(ch);

        stripRndButtons[idx(ch)].setComponentID("compactPill");
        stripRndButtons[idx(ch)].setButtonText("RND");
        stripRndButtons[idx(ch)].setTooltip("Smart Randomize " + juce::String(kChannelTitles[ch]) + " (Click header bar to select channel)");
        stripRndButtons[idx(ch)].onClick = [this, ch] {
            setSelectedChannel(ch);
            undoRef.push(sequencer);
            sequencer.smartRandomize(ch);
            repaint();
        };
        addAndMakeVisible(stripRndButtons[idx(ch)]);

        stripClrButtons[idx(ch)].setComponentID("chClear");
        stripClrButtons[idx(ch)].setButtonText("C");
        stripClrButtons[idx(ch)].setTooltip("Clear " + juce::String(kChannelTitles[ch]) + " pattern, slides, accents & timing");
        stripClrButtons[idx(ch)].onClick = [this, ch] {
            setSelectedChannel(ch);
            undoRef.push(sequencer);
            sequencer.clearChannel(ch);
            repaint();
        };
        addAndMakeVisible(stripClrButtons[idx(ch)]);

        muteButtons[idx(ch)].setButtonText("M");
        muteButtons[idx(ch)].setTooltip("Mute " + juce::String(kChannelTitles[ch]) + " (Shift+Click: instant)");
        muteButtons[idx(ch)].setClickingTogglesState(false);
        muteButtons[idx(ch)].onClick = [this, ch] {
            if (juce::ModifierKeys::currentModifiers.isShiftDown())
            {
                const bool cur = sequencer.mute[idx(ch)].load(std::memory_order_acquire);
                sequencer.mute[idx(ch)].store(!cur, std::memory_order_release);
                sequencer.queuedMuteMask.fetch_and(static_cast<uint8_t>(~(1u << ch)), std::memory_order_acq_rel);
                syncFromSequencer();
            }
            else
            {
                triggerMuteToggle(ch);
            }
        };
        addAndMakeVisible(muteButtons[idx(ch)]);

        soloButtons[idx(ch)].setButtonText("S");
        soloButtons[idx(ch)].setTooltip("Solo " + juce::String(kChannelTitles[ch]));
        soloButtons[idx(ch)].setClickingTogglesState(true);
        soloButtons[idx(ch)].onClick = [this, ch] {
            sequencer.solo[idx(ch)].store(soloButtons[idx(ch)].getToggleState(), std::memory_order_release);
        };
        addAndMakeVisible(soloButtons[idx(ch)]);

        varButtons[idx(ch)].setButtonText("VAR");
        varButtons[idx(ch)].setTooltip("Auto-Variation — cycles fills & variations over 64-bar phrase");
        varButtons[idx(ch)].setClickingTogglesState(true);
        varButtons[idx(ch)].onClick = [this, ch] {
            sequencer.autoVar[idx(ch)].store(varButtons[idx(ch)].getToggleState(), std::memory_order_release);
            updateCoreButtons();
        };
        addAndMakeVisible(varButtons[idx(ch)]);

        humButtons[idx(ch)].setButtonText("H");
        humButtons[idx(ch)].setTooltip("Humanize — randomises velocity +/-15% on each trigger");
        humButtons[idx(ch)].setClickingTogglesState(true);
        humButtons[idx(ch)].onClick = [this, ch] {
            sequencer.humanize[idx(ch)].store(humButtons[idx(ch)].getToggleState(), std::memory_order_release);
        };
        addAndMakeVisible(humButtons[idx(ch)]);

        lenButtons[idx(ch)].onClick = [this, ch] {
            undoRef.push(sequencer);
            const auto mods = juce::ModifierKeys::currentModifiers;
            const int cur = sequencer.getPatternLength(ch);
            int next = cur;
            if (mods.isShiftDown())      next = std::max(1, cur - 1);
            else if (mods.isAltDown())   next = std::min(Sequencer::MAX_STEPS, cur + 1);
            else                         next = (cur >= 64) ? 16 : ((cur / 16) + 1) * 16;
            sequencer.expandPatternLength(ch, next);
            const int maxPage = std::max(0, (next - 1) / VISIBLE_STEPS);
            viewPage[idx(ch)] = std::min(viewPage[idx(ch)], maxPage);
            updateLenButton(ch);
            updateCoreButtons();
            if (onSelectedChannelChanged) onSelectedChannelChanged(selectedChannel);
            repaint();
        };
        lenButtons[idx(ch)].addMouseListener(this, false);
        addAndMakeVisible(lenButtons[idx(ch)]);
        updateLenButton(ch);

        // 2x Per-Channel Insert FX icon square toggles before LFO (icon-only, zero text)
        auto wireChFx = [&](juce::TextButton& btn, int slot) {
            btn.setButtonText("");
            btn.setComponentID("chFx_" + juce::String(ch) + "_" + juce::String(slot));
            btn.setTooltip(ChannelInsertFx::fxTooltip(ch, slot));
            btn.setClickingTogglesState(true);
            btn.onClick = [this, ch, slot, &btn] {
                if (channelFxPtr != nullptr)
                    channelFxPtr->setEnabled(ch, slot, btn.getToggleState());
                repaint();
            };
            addAndMakeVisible(btn);
        };
        wireChFx(fx1Buttons[idx(ch)], 0);
        wireChFx(fx2Buttons[idx(ch)], 1);

        // Per-slot Assignable & One-Shot FX button [1S] (Left-Click: trigger/toggle | Right-Click: pick FX & mode)
        oneShotButtons[idx(ch)].setComponentID("slot1S");
        oneShotButtons[idx(ch)].setColour(juce::TextButton::buttonOnColourId, chCol);
        oneShotButtons[idx(ch)].setButtonText("1S");
        oneShotButtons[idx(ch)].setTooltip("One-Shot / Assignable FX for " + juce::String(kChannelTitles[ch])
                                           + " (Click: fire/toggle | Right-Click: assign 8 FX & Step-Lock)");
        oneShotButtons[idx(ch)].onStateChange = [this, ch] {
            if (slotFxPtr == nullptr) return;
            auto& cfg = slotFxPtr->config[static_cast<size_t>(ch)];
            if (cfg.mode.load(std::memory_order_relaxed) != SlotOneShotFx::Momentary)
                return;
            const bool isDown = oneShotButtons[idx(ch)].isDown();
            if (isDown && cfg.type.load(std::memory_order_relaxed) == SlotOneShotFx::Off)
            {
                const int fallbackType = (lastSlotFxType[idx(ch)] > SlotOneShotFx::Off && lastSlotFxType[idx(ch)] < SlotOneShotFx::TypeCount)
                    ? lastSlotFxType[idx(ch)] : static_cast<int>(SlotOneShotFx::DubThrow);
                cfg.type.store(fallbackType, std::memory_order_release);
            }
            cfg.held.store(isDown, std::memory_order_release);
            repaint();
        };
        oneShotButtons[idx(ch)].onClick = [this, ch] {
            if (slotFxPtr == nullptr) return;
            auto& cfg = slotFxPtr->config[static_cast<size_t>(ch)];
            const int curType = cfg.type.load(std::memory_order_relaxed);
            const int curMode = cfg.mode.load(std::memory_order_relaxed);
            if (curMode == SlotOneShotFx::Momentary)
                return; // Momentary HOLD is driven directly by onStateChange while pressed
            const int fallbackType = (lastSlotFxType[idx(ch)] > SlotOneShotFx::Off && lastSlotFxType[idx(ch)] < SlotOneShotFx::TypeCount)
                ? lastSlotFxType[idx(ch)] : static_cast<int>(SlotOneShotFx::DubThrow);
            if (curMode == SlotOneShotFx::Latch)
            {
                if (curType != SlotOneShotFx::Off)
                {
                    lastSlotFxType[idx(ch)] = curType;
                    cfg.type.store(SlotOneShotFx::Off, std::memory_order_release);
                }
                else
                {
                    cfg.type.store(fallbackType, std::memory_order_release);
                }
            }
            else
            {
                if (curType == SlotOneShotFx::Off)
                    cfg.type.store(fallbackType, std::memory_order_release);
                else
                    lastSlotFxType[idx(ch)] = curType;
                slotFxPtr->requestManualOneShot(ch, 2);
            }
            const int t = cfg.type.load(std::memory_order_relaxed);
            MusicalUnits::hud().text = juce::String(kChannelTitles[ch]) + "  1S FX: " + SlotOneShotFx::typeName(t);
            MusicalUnits::hud().activeParamId.clear();
            MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
            repaint();
        };
        oneShotButtons[idx(ch)].addMouseListener(this, false);
        addAndMakeVisible(oneShotButtons[idx(ch)]);

        // Quick 1-click LFO toggle in taller 30px channel header
        lfoButtons[idx(ch)].setButtonText("LFO");
        lfoButtons[idx(ch)].setComponentID("chLfo");
        lfoButtons[idx(ch)].setTooltip("Toggle Beat-Synced LFO on " + juce::String(kChannelTitles[ch]));
        lfoButtons[idx(ch)].setClickingTogglesState(true);
        lfoButtons[idx(ch)].onClick = [this, ch] {
            lfoBankRef.channels[idx(ch)].enabled.store(lfoButtons[idx(ch)].getToggleState(), std::memory_order_relaxed);
            repaint();
        };
        addAndMakeVisible(lfoButtons[idx(ch)]);

        // Independent Channel FLIP button (Face A = Live Knobs | Face B = Setup + Local LFO)
        flipButtons[idx(ch)].setButtonText("FLIP");
        flipButtons[idx(ch)].setTooltip("Flip " + juce::String(kChannelTitles[ch]) + " between Live (A) and Setup/LFO (B)");
        flipButtons[idx(ch)].setClickingTogglesState(true);
        flipButtons[idx(ch)].onClick = [this, ch] {
            isFlipped[idx(ch)] = flipButtons[idx(ch)].getToggleState();
            resized();
            repaint();
        };
        addAndMakeVisible(flipButtons[idx(ch)]);

        // Vertical Hardware Volume Fader (mixi-style recessed slot + 3D metallic cap!)
        const juce::String volId = "vol_" + juce::String(ch);
        auto fader = std::make_unique<juce::Slider>(juce::Slider::LinearVertical, juce::Slider::NoTextBox);
        fader->setTooltip(juce::String(kChannelTitles[ch]) + " Volume Fader (Double-click: reset | Right-click: MIDI Learn)");
        fader->setColour(juce::Slider::trackColourId, chCol);
        fader->setPopupDisplayEnabled(false, false, nullptr);
        if (auto* p = apvts.getParameter(volId))
            fader->setDoubleClickReturnValue(true, static_cast<double>(p->convertFrom0to1(p->getDefaultValue())));
        fader->onValueChange = [ch, volId, fPtr = fader.get()] {
            if (fPtr->isMouseOverOrDragging())
                MusicalUnits::publishHud(juce::String(kChannelShort[ch]) + " VOL", volId, fPtr->getValue());
        };
        fader->addMouseListener(this, false);
        volAttachments[idx(ch)] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, volId, *fader);
        addAndMakeVisible(*fader);
        volFaders[idx(ch)] = std::move(fader);

        // Pan knob (bipolar 12-o'clock arc + magnetic center detent!)
        const juce::String panId = ParamId::pan(ch);
        auto pKnob = std::make_unique<DjKnob>(panId, &apvts, midiLearnRef, juce::String(kChannelShort[ch]) + " PAN");
        pKnob->setBipolar(true);
        pKnob->setTooltip(juce::String(kChannelTitles[ch]) + " Pan (double-click: centre)");
        pKnob->setColour(juce::Slider::rotarySliderFillColourId, chCol.withMultipliedSaturation(0.75f));
        panAttachments[idx(ch)] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, panId, *pKnob);
        addAndMakeVisible(*pKnob);
        panKnobs[idx(ch)] = std::move(pKnob);
    }

    // Dedicated mirror PAN & secondary knobs for the MIX console (stay 1:1 via APVTS without stealing Face B strip knobs)
    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        const juce::String pId = ParamId::pan(ch);
        auto mk = std::make_unique<DjKnob>(pId, &apvts, midiLearnRef, juce::String(kChannelShort[ch]) + " PAN");
        mk->setBipolar(true);
        mk->setTooltip(juce::String(kChannelTitles[ch]) + " Pan (synced 1:1 | double-click: centre)");
        mk->setColour(juce::Slider::rotarySliderFillColourId, SpaceColours::channelColor(ch).withMultipliedSaturation(0.75f));
        mixPanAttachments[idx(ch)] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, pId, *mk);
        addAndMakeVisible(*mk);
        mixPanKnobs[idx(ch)] = std::move(mk);
    }
    {
        static const char* kSecIds[7] = {
            ParamId::KICK_PITCHENV, ParamId::KICK_SUB, ParamId::KICK_RUMBLE,
            ParamId::BASS1_ACCENT,  ParamId::SC_BASS1,
            ParamId::BASS2_ACCENT,  ParamId::SC_BASS2
        };
        static const char* kSecNames[7] = {
            "KICK P-ENV", "KICK SUB", "KICK RMBL", "BASS ACCENT", "BASS SC", "ACID ACCENT", "ACID SC"
        };
        static const int kSecCh[7] = { 0, 0, 0, 6, 6, 7, 7 };
        for (int i = 0; i < 7; ++i)
        {
            auto sk = std::make_unique<DjKnob>(kSecIds[i], &apvts, midiLearnRef, kSecNames[i]);
            sk->setColour(juce::Slider::rotarySliderFillColourId, SpaceColours::channelColor(kSecCh[i]));
            mixSecAttachments[static_cast<size_t>(i)] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, kSecIds[i], *sk);
            addAndMakeVisible(*sk);
            mixSecKnobs[static_cast<size_t>(i)] = std::move(sk);
        }
    }

    // Per-channel synth parameters (4 primary on strip; secondary in MIX screen)
    channelParams[0].add(apvts, ParamId::KICK_TUNE,     "TUNE",  *this, SpaceColours::channelColor(0), midiLearnRef, "KICK");
    channelParams[0].add(apvts, ParamId::KICK_DECAY,    "DECAY", *this, SpaceColours::channelColor(0), midiLearnRef, "KICK");
    channelParams[0].add(apvts, ParamId::KICK_PUNCH,    "PUNCH", *this, SpaceColours::channelColor(0), midiLearnRef, "KICK");
    channelParams[0].add(apvts, ParamId::KICK_DRIVE,    "DRIVE", *this, SpaceColours::channelColor(0), midiLearnRef, "KICK");
    channelParams[0].add(apvts, ParamId::KICK_PITCHENV, "P-ENV", *this, SpaceColours::channelColor(0), midiLearnRef, "KICK");
    channelParams[0].add(apvts, ParamId::KICK_SUB,      "SUB",   *this, SpaceColours::channelColor(0), midiLearnRef, "KICK");
    channelParams[0].add(apvts, ParamId::KICK_RUMBLE,   "RMBL",  *this, SpaceColours::channelColor(0), midiLearnRef, "KICK");

    channelParams[1].add(apvts, ParamId::SNARE_TUNE,  "TUNE",  *this, SpaceColours::channelColor(1), midiLearnRef, "SNARE");
    channelParams[1].add(apvts, ParamId::SNARE_DECAY, "DECAY", *this, SpaceColours::channelColor(1), midiLearnRef, "SNARE");
    channelParams[1].add(apvts, ParamId::SNARE_SNAP,  "SNAP",  *this, SpaceColours::channelColor(1), midiLearnRef, "SNARE");
    channelParams[1].add(apvts, ParamId::SNARE_NOISE, "NOISE", *this, SpaceColours::channelColor(1), midiLearnRef, "SNARE");

    channelParams[2].add(apvts, ParamId::HATS_DECAY, "DECAY", *this, SpaceColours::channelColor(2), midiLearnRef, "HATS");
    channelParams[2].add(apvts, ParamId::HATS_TONE,  "TONE",  *this, SpaceColours::channelColor(2), midiLearnRef, "HATS");
    channelParams[2].add(apvts, ParamId::HATS_BODY,  "BODY",  *this, SpaceColours::channelColor(2), midiLearnRef, "HATS");

    channelParams[3].add(apvts, ParamId::TOM_TUNE,     "TUNE",  *this, SpaceColours::channelColor(3), midiLearnRef, "TOM");
    channelParams[3].add(apvts, ParamId::TOM_DECAY,    "DECAY", *this, SpaceColours::channelColor(3), midiLearnRef, "TOM");
    channelParams[3].add(apvts, ParamId::TOM_PITCHENV, "P-ENV", *this, SpaceColours::channelColor(3), midiLearnRef, "TOM");
    channelParams[3].add(apvts, ParamId::TOM_ATTACK,   "ATTK",  *this, SpaceColours::channelColor(3), midiLearnRef, "TOM");

    channelParams[4].add(apvts, ParamId::PERC1_TUNE,   "TUNE",  *this, SpaceColours::channelColor(4), midiLearnRef, "PERC1");
    channelParams[4].add(apvts, ParamId::PERC1_DECAY,  "DECAY", *this, SpaceColours::channelColor(4), midiLearnRef, "PERC1");
    channelParams[4].add(apvts, ParamId::PERC1_DETUNE, "DETN",  *this, SpaceColours::channelColor(4), midiLearnRef, "PERC1");
    channelParams[4].add(apvts, ParamId::PERC1_DRIVE,  "DRIVE", *this, SpaceColours::channelColor(4), midiLearnRef, "PERC1");

    channelParams[5].add(apvts, ParamId::PERC2_TUNE,  "TUNE",  *this, SpaceColours::channelColor(5), midiLearnRef, "PERC2");
    channelParams[5].add(apvts, ParamId::PERC2_DECAY, "DECAY", *this, SpaceColours::channelColor(5), midiLearnRef, "PERC2");
    channelParams[5].add(apvts, ParamId::PERC2_NOISE, "NOISE", *this, SpaceColours::channelColor(5), midiLearnRef, "PERC2");
    channelParams[5].add(apvts, ParamId::PERC2_PITCH, "PITCH", *this, SpaceColours::channelColor(5), midiLearnRef, "PERC2");

    channelParams[6].add(apvts, ParamId::BASS1_CUTOFF, "CUTOFF", *this, SpaceColours::channelColor(6), midiLearnRef, "BASS");
    channelParams[6].add(apvts, ParamId::BASS1_RESO,   "RES",    *this, SpaceColours::channelColor(6), midiLearnRef, "BASS");
    channelParams[6].add(apvts, ParamId::BASS1_ENVMOD, "ENV",    *this, SpaceColours::channelColor(6), midiLearnRef, "BASS");
    channelParams[6].add(apvts, ParamId::BASS1_DECAY,  "DECAY",  *this, SpaceColours::channelColor(6), midiLearnRef, "BASS");
    channelParams[6].add(apvts, ParamId::BASS1_ACCENT, "ACCENT", *this, SpaceColours::channelColor(6), midiLearnRef, "BASS");
    channelParams[6].add(apvts, ParamId::SC_BASS1,     "SC",     *this, SpaceColours::channelColor(6), midiLearnRef, "BASS");

    channelParams[7].add(apvts, ParamId::BASS2_CUTOFF, "CUTOFF", *this, SpaceColours::channelColor(7), midiLearnRef, "ACID");
    channelParams[7].add(apvts, ParamId::BASS2_RESO,   "RES",    *this, SpaceColours::channelColor(7), midiLearnRef, "ACID");
    channelParams[7].add(apvts, ParamId::BASS2_ENVMOD, "ENV",    *this, SpaceColours::channelColor(7), midiLearnRef, "ACID");
    channelParams[7].add(apvts, ParamId::BASS2_DECAY,  "DECAY",  *this, SpaceColours::channelColor(7), midiLearnRef, "ACID");
    channelParams[7].add(apvts, ParamId::BASS2_ACCENT, "ACCENT", *this, SpaceColours::channelColor(7), midiLearnRef, "ACID");
    channelParams[7].add(apvts, ParamId::SC_BASS2,     "SC",     *this, SpaceColours::channelColor(7), midiLearnRef, "ACID");

    // Assign per-section physical knob hardware styles (909 Drums | Elektron Percs | Silver TB-303)
    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        const juce::String kStyle = (ch >= 6) ? "303" : (ch >= 4 ? "elektron" : "909");
        if (panKnobs[idx(ch)]) panKnobs[idx(ch)]->getProperties().set("knobStyle", kStyle);
        for (int k = 0; k < channelParams[idx(ch)].count; ++k)
            if (auto* kn = channelParams[idx(ch)].entries[static_cast<size_t>(k)].knob.get())
                kn->getProperties().set("knobStyle", kStyle);
    }
    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        const char* kStyle = (ch < 4) ? "909" : (ch < 6) ? "fm" : "303";
        if (mixPanKnobs[idx(ch)]) mixPanKnobs[idx(ch)]->getProperties().set("knobStyle", kStyle);
    }
    static const char* kSecStyle[7] = { "909", "909", "909", "303", "303", "303", "303" };
    for (int i = 0; i < 7; ++i)
        if (mixSecKnobs[static_cast<size_t>(i)]) mixSecKnobs[static_cast<size_t>(i)]->getProperties().set("knobStyle", kSecStyle[i]);

    // ── Transport PLAY/STOP & SWING ──
    playButton.setButtonText("PLAY");
    playButton.setTooltip("Internal Clock Play/Stop (Spacebar)");
    playButton.setClickingTogglesState(true);
    playButton.setToggleState(internalPlayRef.load(std::memory_order_acquire), juce::dontSendNotification);
    playButton.onClick = [this] {
        const bool on = playButton.getToggleState();
        internalPlayRef.store(on, std::memory_order_release);
    };
    addAndMakeVisible(playButton);

    swingKnob = std::make_unique<DjKnob>(ParamId::SWING, &apvts, midiLearnRef, "SWING");
    swingKnob->setTooltip("Swing (0 = straight, 1 = max shuffle)");
    swingKnob->setColour(juce::Slider::rotarySliderFillColourId, SpaceColours::neonGreen);
    swingKnob->setPopupDisplayEnabled(false, false, nullptr);
    swingAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, ParamId::SWING, *swingKnob);
    addAndMakeVisible(*swingKnob);

    // ── 5-Page Unified Screen Tabs: SEQ | MATRIX | MIX | CHAOS | SCOPE ──
    tabSeqBtn.setButtonText("SEQ");
    tabSeqBtn.setTooltip("16-Step OLED Sequencer");
    tabSeqBtn.onClick = [this] { setCoreScreen(CoreScreen::Seq); };
    addAndMakeVisible(tabSeqBtn);

    tabMatrixBtn.setButtonText("MATRIX");
    tabMatrixBtn.setTooltip("8x16 All-Tracks Matrix Overview");
    tabMatrixBtn.onClick = [this] { setCoreScreen(CoreScreen::Matrix); };
    addAndMakeVisible(tabMatrixBtn);

    tabMixBtn.setButtonText("MIX");
    tabMixBtn.setTooltip("Secondary Voice Params & Stereo Pan Console");
    tabMixBtn.onClick = [this] { setCoreScreen(CoreScreen::Mix); };
    addAndMakeVisible(tabMixBtn);

    tabLfoBtn.setButtonText("LFO");
    tabLfoBtn.setTooltip("Beat-Synced 32-Bar LFO Modulation Matrix (8 channels, max 50% range)");
    tabLfoBtn.onClick = [this] { setCoreScreen(CoreScreen::Lfo); };
    addAndMakeVisible(tabLfoBtn);

    tabChaosBtn.setButtonText("SMPL");
    tabChaosBtn.setComponentID("tabChaos");
    tabChaosBtn.setTooltip("Sampler Bus (Waveform, Sampler Meter, Controls, WAV Drop)");
    tabChaosBtn.onClick = [this] { setCoreScreen(CoreScreen::Sampler); };
    addAndMakeVisible(tabChaosBtn);

    tabChaosXyBtn.setButtonText("XY");
    tabChaosXyBtn.setComponentID("tabChaosXy");
    tabChaosXyBtn.setTooltip("Chaosillator X-Y Live FX Pad (per channel, group or MASTER)");
    tabChaosXyBtn.onClick = [this] { setCoreScreen(CoreScreen::ChaosXy); };
    addAndMakeVisible(tabChaosXyBtn);

    tabScopeBtn.setButtonText("SCOPE");
    tabScopeBtn.setTooltip("Full-Screen CRT Oscilloscope & 8-Band Space Invaders Spectrum");
    tabScopeBtn.onClick = [this] { setCoreScreen(CoreScreen::Scope); };
    addAndMakeVisible(tabScopeBtn);

    proHudBtn.setButtonText("PRO");
    proHudBtn.setTooltip("Expand 64-Step PRO Sequencer (Tab)");
    proHudBtn.setColour(juce::TextButton::textColourOffId, SpaceColours::themed(SpaceColours::neonCyan));
    proHudBtn.onClick = [this] {
        if (onOpenProHud) onOpenProHud();
    };
    addAndMakeVisible(proHudBtn);

    xyTargetBtn.setWantsKeyboardFocus(false);
    xyTargetBtn.setTooltip("Chaosillator routing target (Click: Next | Shift+Click: Pick)");
    xyTargetBtn.onClick = [this] {
        auto applyTarget = [this](int tgt) {
            chaosillatorRef.target.store(tgt, std::memory_order_relaxed);
            if (auto* param = apvtsRef.getParameter(ParamId::XY_TARGET))
                param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(tgt)));
            xyTargetBtn.setButtonText("TGT: " + juce::String(Chaosillator::targetName(tgt)));
            repaint();
        };
        if (juce::ModifierKeys::getCurrentModifiers().isShiftDown())
        {
            juce::PopupMenu m;
            for (int t = 0; t < Chaosillator::TargetCount; ++t)
                m.addItem(t + 1, Chaosillator::targetName(t), true,
                          chaosillatorRef.target.load(std::memory_order_relaxed) == t);
            juce::Component::SafePointer<StepGrid> safeThis(this);
            m.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&xyTargetBtn),
                [safeThis](int r) {
                    if (safeThis == nullptr || r <= 0) return;
                    const int tgt = r - 1;
                    safeThis->chaosillatorRef.target.store(tgt, std::memory_order_relaxed);
                    if (auto* param = safeThis->apvtsRef.getParameter(ParamId::XY_TARGET))
                        param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(tgt)));
                    safeThis->xyTargetBtn.setButtonText("TGT: " + juce::String(Chaosillator::targetName(tgt)));
                    safeThis->repaint();
                });
            return;
        }
        const int next = (chaosillatorRef.target.load(std::memory_order_relaxed) + 1) % Chaosillator::TargetCount;
        applyTarget(next);
    };
    addChildComponent(xyTargetBtn);

    xyModeBtn.setWantsKeyboardFocus(false);
    xyModeBtn.setTooltip("Chaosillator X-Y FX Mode (FILT / DUB / CRUSH / GATE)");
    xyModeBtn.onClick = [this] {
        const int next = (chaosillatorRef.mode.load(std::memory_order_relaxed) + 1) % Chaosillator::ModeCount;
        chaosillatorRef.mode.store(next, std::memory_order_relaxed);
        if (auto* param = apvtsRef.getParameter(ParamId::XY_MODE))
            param->setValueNotifyingHost(param->convertTo0to1(static_cast<float>(next)));
        xyModeBtn.setButtonText(Chaosillator::modeName(next));
        repaint();
    };
    addChildComponent(xyModeBtn);

    xyHoldBtn.setButtonText("HOLD");
    xyHoldBtn.setWantsKeyboardFocus(false);
    xyHoldBtn.setTooltip("Latch Chaosillator X-Y pad position on release");
    xyHoldBtn.onClick = [this] {
        const bool next = !chaosillatorRef.hold.load(std::memory_order_relaxed);
        chaosillatorRef.hold.store(next, std::memory_order_relaxed);
        if (auto* param = apvtsRef.getParameter(ParamId::XY_HOLD))
            param->setValueNotifyingHost(next ? 1.0f : 0.0f);
        xyHoldBtn.setToggleState(next, juce::dontSendNotification);
        repaint();
    };
    addChildComponent(xyHoldBtn);

    xyMixBtn.setButtonText("100%");
    xyMixBtn.setWantsKeyboardFocus(false);
    xyMixBtn.setTooltip("Chaosillator Wet Mix (Click: 100% / 75% / 50% / 25%)");
    xyMixBtn.onClick = [this] {
        const float cur = chaosillatorRef.wetScale.load(std::memory_order_relaxed);
        const float next = (cur > 0.85f) ? 0.75f : (cur > 0.60f) ? 0.50f : (cur > 0.35f) ? 0.25f : 1.0f;
        chaosillatorRef.wetScale.store(next, std::memory_order_relaxed);
        if (auto* param = apvtsRef.getParameter(ParamId::XY_MIX))
            param->setValueNotifyingHost(next);
        xyMixBtn.setButtonText(juce::String(static_cast<int>(std::lround(next * 100.0f))) + "%");
        MusicalUnits::publishHud("XY MIX", ParamId::XY_MIX, next);
        repaint();
    };
    addChildComponent(xyMixBtn);

    xyResetBtn.setButtonText("CTR");
    xyResetBtn.setWantsKeyboardFocus(false);
    xyResetBtn.setTooltip("Center Chaosillator X-Y pad (50%/50%) and release Hold");
    xyResetBtn.onClick = [this] {
        chaosillatorRef.padX.store(0.5f, std::memory_order_relaxed);
        chaosillatorRef.padY.store(0.5f, std::memory_order_relaxed);
        chaosillatorRef.hold.store(false, std::memory_order_relaxed);
        chaosillatorRef.engaged.store(false, std::memory_order_relaxed);
        if (auto* px = apvtsRef.getParameter(ParamId::XY_X)) px->setValueNotifyingHost(0.5f);
        if (auto* py = apvtsRef.getParameter(ParamId::XY_Y)) py->setValueNotifyingHost(0.5f);
        if (auto* ph = apvtsRef.getParameter(ParamId::XY_HOLD)) ph->setValueNotifyingHost(0.0f);
        xyHoldBtn.setToggleState(false, juce::dontSendNotification);
        repaint();
    };
    addChildComponent(xyResetBtn);

    smplDeckBtn.setButtonText("DECK A");
    smplDeckBtn.setWantsKeyboardFocus(false);
    smplDeckBtn.setTooltip("Switch Sampler HUD between SAMPLER A and SAMPLER B");
    smplDeckBtn.onClick = [this] {
        setActiveSampler(activeSamplerIdx == 0 ? 1 : 0);
        if (onActiveSamplerChanged) onActiveSamplerChanged(activeSamplerIdx);
    };
    addChildComponent(smplDeckBtn);

    // ── Core Page, Copy/Paste, Acid, and Quick VAR/RND/CLR ──
    corePrevPageBtn.setButtonText("<");
    corePrevPageBtn.setTooltip("Previous 16-step page");
    corePrevPageBtn.onClick = [this] {
        if (viewPage[idx(selectedChannel)] > 0)
        {
            --viewPage[idx(selectedChannel)];
            updateCoreButtons();
            repaint();
        }
    };
    addAndMakeVisible(corePrevPageBtn);

    coreNextPageBtn.setButtonText(">");
    coreNextPageBtn.setTooltip("Next 16-step page");
    coreNextPageBtn.onClick = [this] {
        const int maxPage = std::max(0, (sequencer.getPatternLength(selectedChannel) - 1) / VISIBLE_STEPS);
        if (viewPage[idx(selectedChannel)] < maxPage)
        {
            ++viewPage[idx(selectedChannel)];
            updateCoreButtons();
            repaint();
        }
    };
    addAndMakeVisible(coreNextPageBtn);

    coreCopyBtn.setButtonText("C");
    coreCopyBtn.setTooltip("Copy selected channel pattern (+303 notes)");
    coreCopyBtn.onClick = [this] {
        const int ch = selectedChannel;
        sequencer.clipboardCh = ch;
        sequencer.clipboardPattern = sequencer.getPattern(ch);
        if (ch >= 6)
        {
            const int bi = ch - 6;
            sequencer.clipboardBassSlide   = sequencer.getBassSlidePattern(bi);
            sequencer.clipboardBassAccent  = sequencer.getBassAccentPattern(bi);
            sequencer.clipboardBassOctUp   = sequencer.getBassOctUpPattern(bi);
            sequencer.clipboardBassOctDown = sequencer.getBassOctDownPattern(bi);
            for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
                sequencer.clipboardBassNotes[static_cast<size_t>(s)] = sequencer.getBassNoteOffset(bi, s);
        }
    };
    coreCopyBtn.setComponentID("copyBtn");
    addAndMakeVisible(coreCopyBtn);

    corePasteBtn.setButtonText("P");
    corePasteBtn.setComponentID("pasteBtn");
    corePasteBtn.setTooltip("Paste copied pattern into selected channel");
    corePasteBtn.onClick = [this] {
        const int ch = selectedChannel;
        if (sequencer.clipboardCh >= 0)
        {
            undoRef.push(sequencer);
            sequencer.setPattern(ch, sequencer.clipboardPattern);
            if (ch >= 6 && sequencer.clipboardCh >= 6)
            {
                const int bi = ch - 6;
                sequencer.setBassSlidePattern(bi, sequencer.clipboardBassSlide);
                sequencer.setBassAccentPattern(bi, sequencer.clipboardBassAccent);
                sequencer.setBassOctUpPattern(bi, sequencer.clipboardBassOctUp);
                sequencer.setBassOctDownPattern(bi, sequencer.clipboardBassOctDown);
                for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
                    sequencer.setBassNoteOffset(bi, s, sequencer.clipboardBassNotes[static_cast<size_t>(s)]);
            }
            repaint();
        }
    };
    addAndMakeVisible(corePasteBtn);

    acidRndBtn.setButtonText("ACID");
    acidRndBtn.setTooltip("Randomize 303 Notes, Slides, Accents & Octaves locked to Scale");
    acidRndBtn.onClick = [this] {
        if (selectedChannel >= 6)
        {
            undoRef.push(sequencer);
            sequencer.randomizeBassAcid(selectedChannel - 6);
            repaint();
        }
    };
    addAndMakeVisible(acidRndBtn);

    acidScaleBtn.setButtonText(Sequencer::acidScaleName(sequencer.acidScale.load(std::memory_order_relaxed)));
    acidScaleBtn.setTooltip("Acid Scale Lock: PHR23 / DMIN / HYP2 / DIM");
    acidScaleBtn.onClick = [this] {
        const int next = (sequencer.acidScale.load(std::memory_order_relaxed) + 1) % static_cast<int>(Sequencer::AcidScale::Count);
        sequencer.acidScale.store(next, std::memory_order_release);
        acidScaleBtn.setButtonText(Sequencer::acidScaleName(next));
        repaint();
    };
    addAndMakeVisible(acidScaleBtn);

    hubVarBtn.setButtonText("VAR");
    hubVarBtn.setTooltip("Toggle Auto-Variation on selected channel");
    hubVarBtn.setClickingTogglesState(false);
    hubVarBtn.onClick = [this] {
        const bool cur = sequencer.autoVar[idx(selectedChannel)].load(std::memory_order_acquire);
        sequencer.autoVar[idx(selectedChannel)].store(!cur, std::memory_order_release);
        syncFromSequencer();
        updateCoreButtons();
    };
    addAndMakeVisible(hubVarBtn);

    hubRotLBtn.setButtonText("<ROT");
    hubRotLBtn.setTooltip("Rotate selected channel pattern left by 1 step");
    hubRotLBtn.onClick = [this] {
        undoRef.push(sequencer);
        sequencer.rotateChannel(selectedChannel, -1);
        repaint();
    };
    addAndMakeVisible(hubRotLBtn);

    hubRotRBtn.setButtonText("ROT>");
    hubRotRBtn.setTooltip("Rotate selected channel pattern right by 1 step");
    hubRotRBtn.onClick = [this] {
        undoRef.push(sequencer);
        sequencer.rotateChannel(selectedChannel, 1);
        repaint();
    };
    addAndMakeVisible(hubRotRBtn);

    hubEucBtn.setButtonText("EUC");
    hubEucBtn.setTooltip("Open Euclidean rhythm generator for selected channel");
    hubEucBtn.onClick = [this] {
        juce::Component::SafePointer<StepGrid> safeThis(this);
        const int targetCh = selectedChannel;
        auto popup = std::make_unique<EuclideanPopup>(
            sequencer.getPatternLength(targetCh), sequencer.getPattern(targetCh),
            [safeThis, targetCh](uint64_t pat) {
                if (safeThis == nullptr) return;
                safeThis->undoRef.push(safeThis->sequencer);
                safeThis->sequencer.setPattern(targetCh, pat);
                safeThis->repaint();
            });
        activeCallOut = &juce::CallOutBox::launchAsynchronously(std::move(popup),
            localAreaToGlobal(hubEucBtn.getBounds()), nullptr);
    };
    addAndMakeVisible(hubEucBtn);

    hubRndBtn.setButtonText("RND");
    hubRndBtn.setTooltip("Smart-randomize selected channel pattern");
    hubRndBtn.onClick = [this] {
        undoRef.push(sequencer);
        sequencer.smartRandomize(selectedChannel);
        repaint();
    };
    addAndMakeVisible(hubRndBtn);

    hubClrBtn.setButtonText("CLR");
    hubClrBtn.setTooltip("Clear selected channel pattern");
    hubClrBtn.onClick = [this] {
        undoRef.push(sequencer);
        sequencer.clearChannel(selectedChannel);
        repaint();
    };
    addAndMakeVisible(hubClrBtn);

    setSelectedChannel(0);
    setCoreScreen(CoreScreen::Seq);

    for (auto* child : getChildren())
        if (auto* btn = dynamic_cast<juce::Button*>(child))
            btn->setWantsKeyboardFocus(false);

    syncFromSequencer();
    startTimerHz(60);
}

StepGrid::~StepGrid()
{
    stopTimer();
    if (activeCallOut != nullptr)
        activeCallOut->dismiss();
    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        lenButtons[idx(ch)].removeMouseListener(this);
        oneShotButtons[idx(ch)].removeMouseListener(this);
        if (volFaders[idx(ch)])
            volFaders[idx(ch)]->removeMouseListener(this);
    }
}

std::array<StepGrid::StripKnobSlot, 4> StepGrid::getStripKnobSlots(int ch) const
{
    std::array<StripKnobSlot, 4> slots {};
    if (ch == 2) // HATS: DECAY, TONE, BODY, PAN (VOL is on the vertical fader!)
    {
        for (int i = 0; i < 3; ++i)
            slots[static_cast<size_t>(i)] = { channelParams[2].entries[static_cast<size_t>(i)].knob.get(),
                                              channelParams[2].entries[static_cast<size_t>(i)].label };
        slots[3] = { panKnobs[2].get(), "PAN" };
    }
    else // All other 7 channels: 4 primary synth knobs (VOL is on the vertical fader!)
    {
        for (int i = 0; i < 4; ++i)
            slots[static_cast<size_t>(i)] = { channelParams[idx(ch)].entries[static_cast<size_t>(i)].knob.get(),
                                              channelParams[idx(ch)].entries[static_cast<size_t>(i)].label };
    }
    return slots;
}

void StepGrid::setSelectedChannel(int ch)
{
    selectedChannel = std::clamp(ch, 0, NUM_CH - 1);
    for (int i = 0; i < NUM_CH; ++i)
    {
        const bool dim = (i != selectedChannel);
        if (panKnobs[idx(i)])
            panKnobs[idx(i)]->getProperties().set("dimmed", dim);
        for (int k = 0; k < channelParams[idx(i)].count; ++k)
            if (auto* kn = channelParams[idx(i)].entries[static_cast<size_t>(k)].knob.get())
                kn->getProperties().set("dimmed", dim);
    }
    updateCoreButtons();
    if (onSelectedChannelChanged)
        onSelectedChannelChanged(selectedChannel);
    repaint();
}

void StepGrid::setActiveSampler(int idx)
{
    const int clamped = std::clamp(idx, 0, 1);
    if (clamped == activeSamplerIdx) return;
    activeSamplerIdx = clamped;
    smplDeckBtn.setButtonText(activeSamplerIdx == 1 ? "DECK B" : "DECK A");
    repaint();
}

void StepGrid::setCoreScreen(CoreScreen s)
{
    coreScreen = s;
    tabSeqBtn.setToggleState(s == CoreScreen::Seq, juce::dontSendNotification);
    tabMatrixBtn.setToggleState(s == CoreScreen::Matrix, juce::dontSendNotification);
    tabMixBtn.setToggleState(s == CoreScreen::Mix, juce::dontSendNotification);
    tabLfoBtn.setToggleState(s == CoreScreen::Lfo, juce::dontSendNotification);
    tabChaosBtn.setToggleState(s == CoreScreen::Sampler, juce::dontSendNotification);
    tabChaosXyBtn.setToggleState(s == CoreScreen::ChaosXy, juce::dontSendNotification);
    tabScopeBtn.setToggleState(s == CoreScreen::Scope, juce::dontSendNotification);
    resized();
    if (onCoreScreenChanged)
        onCoreScreenChanged(coreScreen);
    repaint();
}

void StepGrid::setChannelFlipped(int ch, bool flipped)
{
    if (ch < 0 || ch >= NUM_CH) return;
    isFlipped[idx(ch)] = flipped;
    flipButtons[idx(ch)].setToggleState(flipped, juce::dontSendNotification);
    resized();
    repaint();
}

int StepGrid::getChannelParamCount(int ch) const
{
    if (ch < 0 || ch >= NUM_CH) return 0;
    return channelParams[idx(ch)].count;
}

void StepGrid::syncGhosts(juce::AudioProcessorValueTreeState& apvts, const juce::ValueTree& savedState)
{
    auto syncOne = [&](DjKnob* k) {
        if (!k) return;
        const auto pid = k->getParamId();
        if (auto* p = apvts.getParameter(pid))
        {
            float norm = p->getDefaultValue();
            for (int c = 0; c < savedState.getNumChildren(); ++c)
            {
                const auto child = savedState.getChild(c);
                if (child.getProperty("id").toString() == pid)
                {
                    norm = p->convertTo0to1(static_cast<float>(child.getProperty("value")));
                    break;
                }
            }
            k->setGhostNormalized(norm);
        }
    };
    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        syncOne(panKnobs[idx(ch)].get());
        syncOne(mixPanKnobs[idx(ch)].get());
        channelParams[idx(ch)].syncGhosts(apvts, savedState);
    }
    for (int i = 0; i < 7; ++i)
        syncOne(mixSecKnobs[static_cast<size_t>(i)].get());
    syncOne(swingKnob.get());
}

void StepGrid::refreshThemeColors()
{
    SpaceColours::ScopedContext ctxGuard(uiCtx);
    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        const auto col = SpaceColours::channelColor(ch);
        stripRndButtons[idx(ch)].setColour(juce::TextButton::buttonOnColourId, col);
        oneShotButtons[idx(ch)].setColour(juce::TextButton::buttonOnColourId, col);
        if (volFaders[idx(ch)]) volFaders[idx(ch)]->setColour(juce::Slider::trackColourId, col);
        if (panKnobs[idx(ch)])  panKnobs[idx(ch)]->setColour(juce::Slider::rotarySliderFillColourId, col.withMultipliedSaturation(0.75f));
        for (int k = 0; k < channelParams[idx(ch)].count; ++k)
            if (auto* kn = channelParams[idx(ch)].entries[static_cast<size_t>(k)].knob.get())
                kn->setColour(juce::Slider::rotarySliderFillColourId, col);
    }
    for (int ch = 0; ch < NUM_CH; ++ch)
        if (mixPanKnobs[idx(ch)])
            mixPanKnobs[idx(ch)]->setColour(juce::Slider::rotarySliderFillColourId, SpaceColours::channelColor(ch).withMultipliedSaturation(0.75f));
    static const int kSecCh[7] = { 0, 0, 0, 6, 6, 7, 7 };
    for (int i = 0; i < 7; ++i)
        if (mixSecKnobs[static_cast<size_t>(i)])
            mixSecKnobs[static_cast<size_t>(i)]->setColour(juce::Slider::rotarySliderFillColourId, SpaceColours::channelColor(kSecCh[i]));
    if (swingKnob)
        swingKnob->setColour(juce::Slider::rotarySliderFillColourId, SpaceColours::theme().masterAccent);
    rebuildStaticBackdrop();
    repaint();
}

void StepGrid::triggerMuteToggle(int ch)
{
    if (ch < 0 || ch >= NUM_CH) return;
    const bool playing = sequencer.isPlaying.load(std::memory_order_acquire);
    const int  qnt     = sequencer.quantizeMode.load(std::memory_order_relaxed);
    if (playing && qnt > 0)
        sequencer.queuedMuteMask.fetch_xor(static_cast<uint8_t>(1u << ch), std::memory_order_acq_rel);
    else
        sequencer.mute[idx(ch)].store(!sequencer.mute[idx(ch)].load(std::memory_order_acquire), std::memory_order_release);
    syncFromSequencer();
}

void StepGrid::updateLenButton(int ch)
{
    const int len = sequencer.getPatternLength(ch);
    const juce::String lbl = (len % 16 == 0) ? (juce::String(len / 16) + "B")
                                             : (juce::String(len) + "S");
    lenButtons[idx(ch)].setButtonText(lbl);
    lenButtons[idx(ch)].setTooltip("Length: " + juce::String(len) + " steps (Click: 1B-4B | Shift/Alt or Wheel: +/-1)");
}

void StepGrid::updateCoreButtons()
{
    const int len = sequencer.getPatternLength(selectedChannel);
    const int maxPage = std::max(0, (len - 1) / VISIBLE_STEPS);
    viewPage[idx(selectedChannel)] = std::min(viewPage[idx(selectedChannel)], maxPage);
    corePrevPageBtn.setEnabled(viewPage[idx(selectedChannel)] > 0);
    coreNextPageBtn.setEnabled(viewPage[idx(selectedChannel)] < maxPage);

    const bool isBass = (selectedChannel >= 6) && (coreScreen == CoreScreen::Seq);
    acidRndBtn.setVisible(isBass);
    acidScaleBtn.setVisible(isBass);
    hubVarBtn.setToggleState(sequencer.autoVar[idx(selectedChannel)].load(std::memory_order_acquire),
                             juce::dontSendNotification);
}

void StepGrid::syncFromSequencer()
{
    bool changed = false;
    const bool intPlay = internalPlayRef.load(std::memory_order_acquire);
    if (playButton.getToggleState() != intPlay)
    {
        playButton.setToggleState(intPlay, juce::dontSendNotification);
        changed = true;
    }

    const juce::String scLbl = Sequencer::acidScaleName(sequencer.acidScale.load(std::memory_order_relaxed));
    if (acidScaleBtn.getButtonText() != scLbl)
    {
        acidScaleBtn.setButtonText(scLbl);
        changed = true;
    }

    const uint8_t qMask = sequencer.queuedMuteMask.load(std::memory_order_acquire);
    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        const bool m = sequencer.mute[idx(ch)].load(std::memory_order_acquire);
        if (muteButtons[idx(ch)].getToggleState() != m)
        {
            muteButtons[idx(ch)].setToggleState(m, juce::dontSendNotification);
            changed = true;
        }
        const bool qm = (qMask & (1u << ch)) != 0;
        if (static_cast<bool>(muteButtons[idx(ch)].getProperties()["queuedMute"]) != qm)
        {
            muteButtons[idx(ch)].getProperties().set("queuedMute", qm);
            muteButtons[idx(ch)].repaint();
            changed = true;
        }
        else if (qm)
        {
            muteButtons[idx(ch)].repaint();
        }

        const bool s = sequencer.solo[idx(ch)].load(std::memory_order_acquire);
        if (soloButtons[idx(ch)].getToggleState() != s)
        {
            soloButtons[idx(ch)].setToggleState(s, juce::dontSendNotification);
            changed = true;
        }

        const bool v = sequencer.autoVar[idx(ch)].load(std::memory_order_acquire);
        if (varButtons[idx(ch)].getToggleState() != v)
        {
            varButtons[idx(ch)].setToggleState(v, juce::dontSendNotification);
            changed = true;
        }

        const bool h = sequencer.humanize[idx(ch)].load(std::memory_order_acquire);
        if (humButtons[idx(ch)].getToggleState() != h)
        {
            humButtons[idx(ch)].setToggleState(h, juce::dontSendNotification);
            changed = true;
        }

        const bool lfoOn = lfoBankRef.channels[idx(ch)].enabled.load(std::memory_order_relaxed);
        if (lfoButtons[idx(ch)].getToggleState() != lfoOn)
        {
            lfoButtons[idx(ch)].setToggleState(lfoOn, juce::dontSendNotification);
            changed = true;
        }
        if (channelFxPtr != nullptr)
        {
            const bool f1 = channelFxPtr->isEnabled(ch, 0);
            const bool f2 = channelFxPtr->isEnabled(ch, 1);
            if (fx1Buttons[idx(ch)].getToggleState() != f1) { fx1Buttons[idx(ch)].setToggleState(f1, juce::dontSendNotification); changed = true; }
            if (fx2Buttons[idx(ch)].getToggleState() != f2) { fx2Buttons[idx(ch)].setToggleState(f2, juce::dontSendNotification); changed = true; }
        }

        const int len = sequencer.getPatternLength(ch);
        const juce::String expectedLen = (len % 16 == 0) ? (juce::String(len / 16) + "B")
                                                         : (juce::String(len) + "S");
        if (lenButtons[idx(ch)].getButtonText() != expectedLen)
        {
            updateLenButton(ch);
            if (ch == selectedChannel) updateCoreButtons();
            changed = true;
        }
        if (slotFxPtr != nullptr)
        {
            const bool cfgOn = slotFxPtr->isSlotConfigured(ch) || (sequencer.getFxLockPattern(ch) != 0ULL);
            if (oneShotButtons[idx(ch)].getToggleState() != cfgOn)
            {
                oneShotButtons[idx(ch)].setToggleState(cfgOn, juce::dontSendNotification);
                changed = true;
            }
        }
    }

    const bool selVar = sequencer.autoVar[idx(selectedChannel)].load(std::memory_order_acquire);
    if (hubVarBtn.getToggleState() != selVar)
        hubVarBtn.setToggleState(selVar, juce::dontSendNotification);

    if (changed) repaint();
}

void StepGrid::rebuildStaticBackdrop()
{
    SpaceColours::ScopedContext ctxGuard(uiCtx);
    const int w = getWidth(), h = getHeight();
    if (w <= 0 || h <= 0) return;
    lastBackdropGen = SpaceColours::currentThemeGeneration();
    staticBackdrop = juce::Image(juce::Image::RGB, w, h, true);
    juce::Graphics g(staticBackdrop);
    const auto& th = SpaceColours::theme();
    g.fillAll(th.bg);

    juce::ColourGradient grad(th.bg.brighter(0.05f), 0.0f, 0.0f,
                              th.bg.darker(0.14f), 0.0f, static_cast<float>(h), false);
    g.setGradientFill(grad);
    g.fillAll();

    if (noiseTile.isValid())
    {
        g.setTiledImageFill(noiseTile, 0, 0, 0.16f);
        g.fillAll();
    }
}

// ── Layout Geometry ──────────────────────────────────────────────────────────

juce::Rectangle<int> StepGrid::stripRect(int ch) const
{
    const bool rightCol = (ch >= 4);
    const int row = ch % 4;
    const int x = rightCol ? (CORE_X + CORE_W + 4) : 4;
    return { x, row * STRIP_H + 2, STRIP_W, STRIP_H - 4 };
}

juce::Rectangle<int> StepGrid::statusCrtRect() const
{
    return { CORE_X + 10, 36, CORE_W - 20, 100 };
}

juce::Rectangle<int> StepGrid::bpmBoxRect() const
{
    const auto crt = statusCrtRect();
    return { crt.getRight() - 114, crt.getY() + 9, 104, 62 };
}

juce::Rectangle<float> StepGrid::stripFlipLfoRect(int ch) const
{
    const auto sr = stripRect(ch);
    const int knobAreaX = sr.getX() + 86;
    const int knobAreaW = sr.getWidth() - 92;
    if (ch == 0 || ch == 6 || ch == 7) // 3 setup knobs (left) + compact LFO card (right, 12px gap)
        return { static_cast<float>(knobAreaX + knobAreaW - 116), static_cast<float>(sr.getY() + 36), 110.0f, 80.0f };
    if (ch == 2) // HATS: full-width spacious LFO card
        return { static_cast<float>(knobAreaX + 8), static_cast<float>(sr.getY() + 38), static_cast<float>(knobAreaW - 16), 76.0f };
    // SNARE / TOM / PERC1 / PERC2: 1 PAN knob (left) + spacious LFO card (right)
    return { static_cast<float>(knobAreaX + 74), static_cast<float>(sr.getY() + 38), static_cast<float>(knobAreaW - 82), 76.0f };
}

juce::Rectangle<int> StepGrid::stripQuickSlotRect(int ch) const
{
    const auto sr = stripRect(ch);
    // Uniform left-to-right flow across all 8 channels: Quick Slots sit right next to FLIP
    return { sr.getRight() - 112, sr.getBottom() - 20, 68, 15 };
}

void StepGrid::resized()
{
    rebuildStaticBackdrop();

    // Hide all secondary knobs before placing active ones
    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        panKnobs[idx(ch)]->setVisible(false);
        for (int k = 0; k < channelParams[idx(ch)].count; ++k)
            channelParams[idx(ch)].entries[static_cast<size_t>(k)].knob->setVisible(false);
    }
    for (int ch = 0; ch < NUM_CH; ++ch)
        if (mixPanKnobs[idx(ch)]) mixPanKnobs[idx(ch)]->setVisible(false);
    for (int i = 0; i < 7; ++i)
        if (mixSecKnobs[static_cast<size_t>(i)]) mixSecKnobs[static_cast<size_t>(i)]->setVisible(false);

    // ── 8 Uniform Left-to-Right Channel Strips: 30px Header + [Meter + Fader + M/S] -> [4 Knobs] ──
    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        const auto sr = stripRect(ch);
        const int hdrY = sr.getY() + 6;

        stripClrButtons[idx(ch)].setBounds(sr.getRight() - 24,  hdrY, 18, 18);
        stripRndButtons[idx(ch)].setBounds(sr.getRight() - 50,  hdrY, 24, 18);
        lenButtons[idx(ch)].setBounds     (sr.getRight() - 77,  hdrY, 25, 18);
        humButtons[idx(ch)].setBounds     (sr.getRight() - 96,  hdrY, 17, 18);
        varButtons[idx(ch)].setBounds     (sr.getRight() - 122, hdrY, 24, 18);
        lfoButtons[idx(ch)].setBounds     (sr.getRight() - 148, hdrY, 24, 18);
        fx2Buttons[idx(ch)].setBounds     (sr.getRight() - 168, hdrY, 18, 18);
        fx1Buttons[idx(ch)].setBounds     (sr.getRight() - 188, hdrY, 18, 18);
        oneShotButtons[idx(ch)].setBounds (sr.getRight() - 212, hdrY, 22, 18);

        // Uniform Meter + Vertical VOL Fader + M/S on left, Knobs + FLIP on right
        const int bodyY = sr.getY() + 34;
        const int bodyH = sr.getHeight() - 40;
        const int knobAreaX = sr.getX() + 86;
        const int knobAreaW = sr.getWidth() - 92;

        volFaders[idx(ch)]->setBounds(sr.getX() + 24, bodyY, 26, bodyH - 12);
        muteButtons[idx(ch)].setBounds(sr.getX() + 57, bodyY + 14, 20, 20);
        soloButtons[idx(ch)].setBounds(sr.getX() + 57, bodyY + 42, 20, 20);
        flipButtons[idx(ch)].setBounds(sr.getRight() - 38, sr.getBottom() - 20, 32, 15);

        if (!isFlipped[idx(ch)])
        {
            // FACE A (LIVE): 4 knobs; on 303 Bass channels (6, 7), CUTOFF & RES are slightly larger (58px)
            const auto slots = getStripKnobSlots(ch);
            const float pitch = static_cast<float>(knobAreaW) / 4.0f;
            const int knobY = sr.getY() + 45;
            for (int col = 0; col < 4; ++col)
            {
                if (auto* k = slots[static_cast<size_t>(col)].knob)
                {
                    const int ksz = ((ch == 6 || ch == 7) && col < 2) ? (KNOB_SZ + 6) : KNOB_SZ;
                    const int kx = knobAreaX + static_cast<int>(std::round((static_cast<float>(col) + 0.5f) * pitch)) - ksz / 2;
                    const int ky = knobY - (ksz - KNOB_SZ) / 2;
                    k->setBounds(kx, ky, ksz, ksz);
                    k->setVisible(true);
                }
            }
        }
        else
        {
            // FACE B (SETUP + LOCAL LFO): secondary voice knobs + PAN on left, LFO card on right
            const int ky = sr.getY() + 46;
            const int sz = 48;
            if (ch == 0) // KICK: PTCHE, SUB, RMBL, PAN
            {
                DjKnob* ks[4] = { channelParams[0].knobAt(4), channelParams[0].knobAt(5),
                                  channelParams[0].knobAt(6), panKnobs[0].get() };
                for (int i = 0; i < 4; ++i)
                    if (ks[i]) { ks[i]->setBounds(knobAreaX + 4 + i * 52, ky + 2, 44, 44); ks[i]->setVisible(true); }
            }
            else if (ch == 6 || ch == 7) // BASS 1/2: ACCENT, SC, PAN
            {
                DjKnob* ks[3] = { channelParams[idx(ch)].knobAt(4), channelParams[idx(ch)].knobAt(5), panKnobs[idx(ch)].get() };
                for (int i = 0; i < 3; ++i)
                    if (ks[i]) { ks[i]->setBounds(knobAreaX + 8 + i * 68, ky, sz, sz); ks[i]->setVisible(true); }
            }
            else if (ch != 2) // SNARE, TOM, PERC1, PERC2: PAN
            {
                if (panKnobs[idx(ch)]) { panKnobs[idx(ch)]->setBounds(knobAreaX + 12, ky, sz, sz); panKnobs[idx(ch)]->setVisible(true); }
            }
        }
    }

    // ── Center Core Transport: SWING knob + PLAY button (inside 3U Main HUD y=148..582) ──
    swingKnob->setBounds(CORE_X + 51, 200, 26, 26);
    playButton.setBounds(CORE_X + 88, 198, 46, 28);

    // ── 7-Page Screen Selector Tabs (SEQ | MATRIX | MIX | LFO | SMPL | XY | SCOPE) + PRO ──
    const int barY = 234;
    tabSeqBtn.setBounds     (CORE_X + 8,   barY, 30, 20);
    tabMatrixBtn.setBounds  (CORE_X + 40,  barY, 48, 20);
    tabMixBtn.setBounds     (CORE_X + 90,  barY, 28, 20);
    tabLfoBtn.setBounds     (CORE_X + 120, barY, 28, 20);
    tabChaosBtn.setBounds   (CORE_X + 150, barY, 38, 20);
    tabChaosXyBtn.setBounds (CORE_X + 190, barY, 28, 20);
    tabScopeBtn.setBounds   (CORE_X + 220, barY, 44, 20);
    proHudBtn.setBounds     (CORE_X + 266, barY, 30, 20);

    coreCopyBtn.setBounds    (CORE_X + 298, barY, 22, 20);
    corePasteBtn.setBounds   (CORE_X + 322, barY, 22, 20);
    corePrevPageBtn.setBounds(CORE_X + 350, barY, 20, 20);
    coreNextPageBtn.setBounds(CORE_X + 388, barY, 20, 20);

    const bool showXy = (coreScreen == CoreScreen::ChaosXy);
    xyTargetBtn.setVisible(showXy);
    xyModeBtn.setVisible(showXy);
    xyHoldBtn.setVisible(showXy);
    xyMixBtn.setVisible(showXy);
    xyResetBtn.setVisible(showXy);
    smplDeckBtn.setVisible(coreScreen == CoreScreen::Sampler);
    if (coreScreen == CoreScreen::Sampler)
    {
        const auto scrSmpl = mainScreenRect();
        smplDeckBtn.setButtonText(activeSamplerIdx == 1 ? "DECK B" : "DECK A");
        smplDeckBtn.setBounds(scrSmpl.getX() + 14, scrSmpl.getY() + 6, 54, 18);
    }
    if (showXy)
    {
        const auto scr = mainScreenRect();
        xyTargetBtn.setButtonText("TGT: " + juce::String(Chaosillator::targetName(chaosillatorRef.target.load(std::memory_order_relaxed))));
        xyModeBtn.setButtonText(Chaosillator::modeName(chaosillatorRef.mode.load(std::memory_order_relaxed)));
        xyHoldBtn.setToggleState(chaosillatorRef.hold.load(std::memory_order_relaxed), juce::dontSendNotification);
        const int mixPct = static_cast<int>(std::lround(chaosillatorRef.wetScale.load(std::memory_order_relaxed) * 100.0f));
        xyMixBtn.setButtonText(juce::String(mixPct) + "%");
        xyTargetBtn.setBounds(scr.getX() + 14,      scr.getY() + 28, 120, 22);
        xyModeBtn.setBounds  (scr.getX() + 138,     scr.getY() + 28, 66,  22);
        xyMixBtn.setBounds   (scr.getX() + 208,     scr.getY() + 28, 44,  22);
        xyResetBtn.setBounds (scr.getX() + 256,     scr.getY() + 28, 42,  22);
        xyHoldBtn.setBounds  (scr.getRight() - 78,  scr.getY() + 28, 64,  22);
    }

    // ── Screen-Specific Interactive Controls inside mainScreenRect ──
    const auto scr = mainScreenRect();
    const bool showSeqFooter = (coreScreen == CoreScreen::Seq);
    const bool isBassFooter  = showSeqFooter && (selectedChannel >= 6);
    hubVarBtn.setVisible(showSeqFooter);
    hubRotLBtn.setVisible(showSeqFooter);
    hubRotRBtn.setVisible(showSeqFooter);
    hubEucBtn.setVisible(showSeqFooter && !isBassFooter);
    hubRndBtn.setVisible(showSeqFooter);
    hubClrBtn.setVisible(showSeqFooter);
    acidRndBtn.setVisible(isBassFooter);
    acidScaleBtn.setVisible(isBassFooter);

    if (showSeqFooter)
    {
        const int fy = scr.getBottom() - 28;
        hubVarBtn.setBounds   (scr.getX() + 10,       fy, 40, 20);
        hubRotLBtn.setBounds  (scr.getX() + 54,       fy, 40, 20);
        hubRotRBtn.setBounds  (scr.getX() + 98,       fy, 40, 20);
        hubEucBtn.setBounds   (scr.getX() + 144,      fy, 38, 20);
        acidRndBtn.setBounds  (scr.getX() + 148,      fy, 42, 20);
        acidScaleBtn.setBounds(scr.getX() + 194,      fy, 48, 20);
        hubRndBtn.setBounds   (scr.getRight() - 102,  fy, 44, 20);
        hubClrBtn.setBounds   (scr.getRight() - 54,   fy, 44, 20);
    }

    // ── MIX Screen Knobs (dedicated mirror knobs — never steal Face B strip knobs) ──
    if (coreScreen == CoreScreen::Mix)
    {
        const int mx = scr.getX() + 10;
        const int mw = scr.getWidth() - 20;
        const float p1 = static_cast<float>(mw) / 7.0f;
        for (int i = 0; i < 7; ++i)
        {
            if (auto* sk = mixSecKnobs[static_cast<size_t>(i)].get())
            {
                const int kx = mx + static_cast<int>(std::round((static_cast<float>(i) + 0.5f) * p1)) - 20;
                sk->setBounds(kx, scr.getY() + 42, 40, 40);
                sk->setVisible(true);
            }
        }

        // Complete symmetric 4x2 Pan Console (all 8 channels)
        const float rowPitch = static_cast<float>(mw) / 4.0f;
        for (int ch = 0; ch < NUM_CH; ++ch)
        {
            const int row = ch / 4;
            const int col = ch % 4;
            const int kx = mx + static_cast<int>(std::round((static_cast<float>(col) + 0.5f) * rowPitch)) - 21;
            const int ky = scr.getY() + (row == 0 ? 126 : 196);
            if (auto* pk = mixPanKnobs[idx(ch)].get())
            {
                pk->setBounds(kx, ky, 42, 42);
                pk->setVisible(true);
            }
        }
    }
}

// ── Timer (60 FPS) ───────────────────────────────────────────────────────────

void StepGrid::timerCallback()
{
    syncFromSequencer();
    if (occludedByOverlay || !isShowing())
        return;

    bool anyVisualActivity = false;
    {
        const bool useKickScope = analyzerRef.hasKickScope();
        if (useKickScope != lastScopeWasKick)
        {
            for (auto& frame : scopeHistory) frame.fill(0.0f);
            lastScopeWasKick = useKickScope;
            anyVisualActivity = true;
        }
        const int head = analyzerRef.getScopeHead();
        auto& dst = scopeHistory[static_cast<size_t>(scopeHistWrite)];
        for (int i = 0; i < OutputAnalyzer::SCOPE_SIZE; ++i)
        {
            const float s = useKickScope ? analyzerRef.getKickScopeSample(i)
                                         : analyzerRef.getScopeSample(head + i);
            dst[static_cast<size_t>(i)] = s;
            if (std::abs(s) > 1.0e-4f)
                anyVisualActivity = true;
        }
        scopeHistWrite = (scopeHistWrite + 1) % SCOPE_HIST;
    }

    const bool playing = sequencer.isPlaying.load(std::memory_order_acquire);
    if (playing || playing != lastTimerPlaying)
        anyVisualActivity = true;
    lastTimerPlaying = playing;

    const int64_t nowSample = visualState.sampleCounter.load(std::memory_order_acquire);
    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        const int curStep = sequencer.currentSteps[idx(ch)].load(std::memory_order_acquire);
        const int pageOff = viewPage[idx(ch)] * VISIBLE_STEPS;
        const int64_t firedAt = visualState.lastFireSample[idx(ch)].load(std::memory_order_acquire);
        const float firedVel  = visualState.lastFireVel[idx(ch)].load(std::memory_order_acquire);
        float chFire = 0.0f;
        if (firedAt != INT64_MIN && nowSample >= firedAt)
        {
            const float ageSec = static_cast<float>(nowSample - firedAt) / 44100.0f;
            if (ageSec < 0.28f)
                chFire = firedVel * (1.0f - ageSec / 0.28f);
        }
        channelTriggerGlow[idx(ch)] = std::max(chFire, channelTriggerGlow[idx(ch)] * 0.85f);
        if (channelTriggerGlow[idx(ch)] > 0.005f)
            anyVisualActivity = true;

        // Calibrated 500ms Peak-Hold (30 ticks @ 60Hz) for per-channel real audio meters (#16)
        const float vPk = std::clamp(analyzerRef.getVoicePeak(ch) * 1.15f, 0.0f, 1.0f);
        if (vPk >= voicePeakHold[idx(ch)]) { voicePeakHold[idx(ch)] = vPk; voicePeakTicks[idx(ch)] = 30; }
        else if (voicePeakTicks[idx(ch)] > 0) { --voicePeakTicks[idx(ch)]; }
        else { voicePeakHold[idx(ch)] = std::max(vPk, voicePeakHold[idx(ch)] - 0.022f); }
        if (vPk > 0.002f || voicePeakHold[idx(ch)] > 0.002f)
            anyVisualActivity = true;

        for (int s = 0; s < VISIBLE_STEPS; ++s)
        {
            const int absStep = pageOff + s;
            const bool hit = playing && (curStep == absStep) && sequencer.getStep(ch, absStep);
            float& glow = stepLedGlow[idx(ch)][static_cast<size_t>(s)];
            glow = hit ? 1.0f : (glow * 0.82f);
            if (glow > 0.005f)
                anyVisualActivity = true;
        }
        channelParams[idx(ch)].refreshMidiLearnVisuals();
        if (volFaders[idx(ch)])
        {
            const bool armed = (midiLearnRef != nullptr) && midiLearnRef->isLearning(ParamId::vol(ch));
            if (static_cast<bool>(volFaders[idx(ch)]->getProperties()["midiLearnArmed"]) != armed)
            {
                volFaders[idx(ch)]->getProperties().set("midiLearnArmed", armed);
                volFaders[idx(ch)]->repaint();
            }
            else if (armed)
            {
                volFaders[idx(ch)]->repaint();
            }
        }
        if (panKnobs[idx(ch)])
            panKnobs[idx(ch)]->refreshLearnVisual();
        if (mixPanKnobs[idx(ch)])
            mixPanKnobs[idx(ch)]->refreshLearnVisual();

        // Drive Live Modulation Rings (#11) on BeatLfo target knobs!
        // Target mapping matches VoiceBank.cpp (ch -> slot0 param idx, slot1 param idx)
        static constexpr int kTargetEntry[8][2] = {
            { 0, 1 }, { 0, 2 }, { 0, 1 }, { 0, 1 },
            { 0, 3 }, { 0, 3 }, { 0, 1 }, { 0, 1 }
        };
        for (int k = 0; k < channelParams[idx(ch)].count; ++k)
        {
            float mOff = 0.0f;
            if (k == kTargetEntry[ch][0]) mOff = lfoBankRef.getOffsetFor(ch, 0);
            else if (k == kTargetEntry[ch][1]) mOff = lfoBankRef.getOffsetFor(ch, 1);
            if (auto* kn = channelParams[idx(ch)].entries[static_cast<size_t>(k)].knob.get())
                kn->setModOffset(mOff);
        }
    }
    for (int i = 0; i < 7; ++i)
        if (mixSecKnobs[static_cast<size_t>(i)])
            mixSecKnobs[static_cast<size_t>(i)]->refreshLearnVisual();
    if (swingKnob) swingKnob->refreshLearnVisual();

    if (coreScreen == CoreScreen::ChaosXy)
    {
        const auto tgtText = "TGT: " + juce::String(Chaosillator::targetName(chaosillatorRef.target.load(std::memory_order_relaxed)));
        if (xyTargetBtn.getButtonText() != tgtText)
            xyTargetBtn.setButtonText(tgtText);
        const auto modeText = juce::String(Chaosillator::modeName(chaosillatorRef.mode.load(std::memory_order_relaxed)));
        if (xyModeBtn.getButtonText() != modeText)
            xyModeBtn.setButtonText(modeText);
        const bool hOn = chaosillatorRef.hold.load(std::memory_order_relaxed);
        if (xyHoldBtn.getToggleState() != hOn)
            xyHoldBtn.setToggleState(hOn, juce::dontSendNotification);
        const auto mixText = juce::String(static_cast<int>(std::lround(chaosillatorRef.wetScale.load(std::memory_order_relaxed) * 100.0f))) + "%";
        if (xyMixBtn.getButtonText() != mixText)
            xyMixBtn.setButtonText(mixText);
        if (chaosillatorRef.isLiveActive())
            anyVisualActivity = true;
    }

    const double hudMs = MusicalUnits::hud().lastUpdateMs;
    if (std::abs(hudMs - lastHudRepaintMs) > 0.01)
    {
        lastHudRepaintMs = hudMs;
        anyVisualActivity = true;
    }
    const bool anySmpPlaying = chaosBusRef.isPlayingUi() || chaosBusBRef.isPlayingUi();
    if (anySmpPlaying || lastAnySamplerPlaying)
        anyVisualActivity = true;
    lastAnySamplerPlaying = anySmpPlaying;

    if (anyVisualActivity)
        repaint();
}

// ── Painting ─────────────────────────────────────────────────────────────────

void StepGrid::paint(juce::Graphics& g)
{
    SpaceColours::ScopedContext ctxGuard(uiCtx);
    if (lastBackdropGen != SpaceColours::currentThemeGeneration()
        || staticBackdrop.getWidth() != getWidth()
        || staticBackdrop.getHeight() != getHeight())
        rebuildStaticBackdrop();

    if (staticBackdrop.isValid())
        g.drawImageAt(staticBackdrop, 0, 0);
    else
        g.fillAll(SpaceColours::theme().bg);

    paintChannelStrips(g);
    paintCoreFrameAndStatus(g);
    paintMainScreen(g);
}

void StepGrid::paintChannelStrips(juce::Graphics& g)
{
    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        const auto sr = stripRect(ch).toFloat();
        const bool selected = (ch == selectedChannel);
        const auto rawChCol = SpaceColours::channelColor(ch);
        const auto chCol = selected ? rawChCol : rawChCol.withMultipliedSaturation(0.45f).withMultipliedBrightness(0.80f);
        const bool muted = sequencer.mute[idx(ch)].load(std::memory_order_acquire);
        // Real post-fader per-channel audio peak meter (reacts to VOL fader & synth decay!)
        const float voiceAudio = analyzerRef.getVoicePeak(ch);
        const float liveLevel = muted ? 0.0f : std::clamp(voiceAudio * 1.15f, 0.0f, 1.0f);

        // Per-Section Hardware Faceplate (909 Drum | Deeper Carbon Elektron Perc | Brushed Silver-Graphite TB-303!)
        const auto& th = SpaceColours::theme();
        g.setColour(muted ? th.rowBgMuted : SpaceColours::stripPanelColor(ch));
        g.fillRoundedRectangle(sr, 4.0f);
        if (th.isGlossy && !muted)
        {
            // Gleuomorphic Piano-Black glass lacquer reflection across top half of each strip!
            juce::ColourGradient pianoSheen(juce::Colours::white.withAlpha(0.085f), sr.getX(), sr.getY(),
                                            juce::Colours::transparentWhite, sr.getX(), sr.getY() + sr.getHeight() * 0.45f, false);
            g.setGradientFill(pianoSheen);
            g.fillRoundedRectangle(sr, 4.0f);
        }
        else if (th.isLight && !muted)
        {
            // Subtle luxury ceramic / marble satin top highlight
            juce::ColourGradient porcelainSheen(juce::Colours::white.withAlpha(0.55f), sr.getX(), sr.getY(),
                                                juce::Colours::transparentWhite, sr.getX(), sr.getBottom(), false);
            g.setGradientFill(porcelainSheen);
            g.fillRoundedRectangle(sr, 4.0f);
        }
        else if (ch >= 6 && !muted)
        {
            // Authentic brushed silver-graphite 303 vertical sheen
            juce::ColourGradient sheen303(juce::Colours::white.withAlpha(0.055f), sr.getX(), sr.getY(),
                                          juce::Colours::transparentWhite, sr.getX(), sr.getBottom(), false);
            g.setGradientFill(sheen303);
            g.fillRoundedRectangle(sr, 4.0f);
        }
        if (selected)
        {
            g.setColour(chCol.withAlpha(0.038f));
            g.fillRoundedRectangle(sr, 4.0f);
        }

        if (noiseTile.isValid())
        {
            juce::Graphics::ScopedSaveState ss(g);
            g.reduceClipRegion(sr.toNearestInt());
            g.setTiledImageFill(noiseTile, ch * 31, ch * 17, 0.24f);
            g.fillRect(sr);
        }

        // Top 1px metallic highlight bevel
        g.setColour(juce::Colours::white.withAlpha(0.065f));
        g.drawHorizontalLine(static_cast<int>(sr.getY()) + 1, sr.getX() + 4.0f, sr.getRight() - 4.0f);

        // Subtle refined taller 30px top strip header
        const auto hdr = sr.withHeight(30.0f);
        g.setColour(selected ? th.stripHeader.brighter(0.06f) : th.stripHeader);
        g.fillRoundedRectangle(hdr, 3.0f);
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.drawHorizontalLine(static_cast<int>(hdr.getBottom()), hdr.getX() + 1.0f, hdr.getRight() - 1.0f);
        // Subtle silkscreen accent line under header (uniform across all 8 channels)
        g.setColour(chCol.withAlpha(muted ? 0.12f : 0.32f));
        g.drawHorizontalLine(static_cast<int>(hdr.getBottom()) - 1, hdr.getX() + 8.0f, hdr.getRight() - 8.0f);

        // Minimal numbered channel indicator + geometric engine glyph (+ optional Trigger Halo!)
        const int vizM = SpaceColours::vizMode();
        const float trigGlow = muted ? 0.0f : std::max(channelTriggerGlow[idx(ch)], liveLevel);
        const auto badge = juce::Rectangle<float>(sr.getX() + 7.0f, sr.getY() + 7.0f, 16.0f, 16.0f);
        if (trigGlow > 0.06f)
        {
            const float haloAlpha = (vizM >= SpaceColours::VIZ_RAVE) ? 0.50f : 0.32f;
            g.setColour(chCol.withAlpha(trigGlow * haloAlpha));
            g.fillRoundedRectangle(badge.expanded(2.5f), 4.5f);
            if (vizM >= SpaceColours::VIZ_SUBTLE)
            {
                g.setColour(chCol.withAlpha(trigGlow * (vizM == SpaceColours::VIZ_RAVE ? 0.55f : 0.28f)));
                g.drawHorizontalLine(static_cast<int>(sr.getY()) + 1, sr.getX() + 6.0f, sr.getRight() - 6.0f);
            }
        }
        const auto badgeCol = muted ? chCol.withAlpha(0.22f)
                                    : chCol.brighter(trigGlow * 0.45f).withAlpha(selected ? 0.96f : (0.68f + trigGlow * 0.30f));
        g.setColour(badgeCol);
        g.fillRoundedRectangle(badge, 3.0f);
        g.setFont(SpaceArt::uiFont(10.0f, true));
        g.setColour(SpaceColours::theme().bg);
        g.drawText(juce::String(ch + 1), badge.toNearestInt(), juce::Justification::centred);

        // Channel title (clean geometric sans-serif!)
        g.setFont(SpaceArt::uiFont(12.0f, true));
        g.setColour(muted ? SpaceColours::txtDim() : (selected ? SpaceColours::txtBright() : SpaceColours::txtMid().brighter(th.isLight ? -0.15f : 0.25f)));
        g.drawText(kChannelTitles[ch], static_cast<int>(badge.getRight() + 8), static_cast<int>(sr.getY() + 5),
                   100, 20, juce::Justification::centredLeft);

        // Constant-stroke 1.25px geometric engine glyph (909 sine/snap/hat/tom | FM/Noise | 303 SAW/SQR)
        SpaceArt::drawChannelGlyph(g, ch, badge.getRight() + 92.0f, sr.getY() + 10.0f, 16.0f, 10.0f,
                                   muted ? SpaceColours::txtDim() : chCol);

        // Optional [909 kick] / [303 acid] tag (neatly spaced after the geometric engine glyph)
        if (kChannelBadge[ch][0] != '\0')
        {
            g.setFont(SpaceArt::uiFont(8.2f, false));
            g.setColour(SpaceColours::txtDim());
            g.drawText(kChannelBadge[ch], static_cast<int>(badge.getRight() + 114), static_cast<int>(sr.getY() + 8),
                       66, 14, juce::Justification::centredLeft);
        }

        // Uniform Left-to-Right Per-Channel Vertical LED Meter with 500ms Peak-Hold
        {
            const float mx = sr.getX() + 9.0f;
            const auto meterR = juce::Rectangle<float>(mx, sr.getY() + 38.0f, 8.0f, sr.getHeight() - 54.0f);
            drawChannelPillMeter(g, meterR, liveLevel, 10, chCol, false, muted ? 0.0f : voicePeakHold[idx(ch)]);

            const auto fb = volFaders[idx(ch)]->getBounds();
            g.setFont(SpaceArt::silkFont(7.6f, true));
            g.setColour(SpaceColours::txtDim());
            g.drawText("VOL", fb.getX() - 4, static_cast<int>(sr.getBottom()) - 17, fb.getWidth() + 8, 12, juce::Justification::centred);
        }

        // Face A (Live) vs Face B (Setup + Local LFO Card)
        if (!isFlipped[idx(ch)])
        {
            const auto slots = getStripKnobSlots(ch);
            // RAVE mode: 303 Acid Shimmer around CUTOFF knob when RES > 68% and channel triggers!
            if (vizM == SpaceColours::VIZ_RAVE && (ch == 6 || ch == 7) && trigGlow > 0.08f && slots[0].knob)
            {
                const float resVal = apvtsRef.getRawParameterValue(ch == 6 ? ParamId::BASS1_RESO : ParamId::BASS2_RESO)->load();
                if (resVal > 0.68f)
                {
                    const auto kb = slots[0].knob->getBounds().toFloat();
                    const float intensity = std::clamp((resVal - 0.68f) / 0.32f, 0.0f, 1.0f) * trigGlow;
                    g.setColour(chCol.withAlpha(0.35f * intensity));
                    g.drawEllipse(kb.reduced(1.0f), 2.2f);
                }
            }
            for (const auto& sl : slots)
            {
                if (sl.knob)
                {
                    const auto kb = sl.knob->getBounds();
                    const auto lblR = juce::Rectangle<int>(kb.getX() - 10, kb.getBottom() + 4, kb.getWidth() + 20, 14);
                    if (sl.knob->isShowingValue())
                        SpaceArt::drawValueWithUnit(g, sl.knob->getCompactValueText(), lblR, 9.5f, SpaceColours::txtBright());
                    else
                    {
                        g.setFont(SpaceArt::silkFont(10.0f, true));
                        g.setColour(muted ? SpaceColours::txtDim() : SpaceColours::txtMid());
                        g.drawText(sl.label, lblR, juce::Justification::centred);
                    }
                }
            }
        }
        else
        {
            // Draw labels for visible Face B setup knobs
            auto drawSetupLbl = [&](DjKnob* k, const char* lbl) {
                if (!k || !k->isVisible()) return;
                const auto kb = k->getBounds();
                const auto lblR = juce::Rectangle<int>(kb.getX() - 8, kb.getBottom() + 4, kb.getWidth() + 16, 14);
                if (k->isShowingValue())
                    SpaceArt::drawValueWithUnit(g, k->getCompactValueText(), lblR, 9.2f, SpaceColours::txtBright());
                else
                {
                    g.setFont(SpaceArt::silkFont(9.0f, true));
                    g.setColour(SpaceColours::txtMid());
                    g.drawText(lbl, lblR, juce::Justification::centred);
                }
            };
            if (ch == 0) { drawSetupLbl(channelParams[0].knobAt(4), "PTCHE"); drawSetupLbl(channelParams[0].knobAt(5), "SUB"); drawSetupLbl(channelParams[0].knobAt(6), "RMBL"); drawSetupLbl(panKnobs[0].get(), "PAN"); }
            else if (ch == 6 || ch == 7) { drawSetupLbl(channelParams[idx(ch)].knobAt(4), "ACCENT"); drawSetupLbl(channelParams[idx(ch)].knobAt(5), "SC"); drawSetupLbl(panKnobs[idx(ch)].get(), "PAN"); }
            else if (ch != 2) { drawSetupLbl(panKnobs[idx(ch)].get(), "PAN"); }

            // Local Channel LFO Card (interactive: click TARGET / RATE / WAVE / DEPTH directly on strip!)
            const auto lr = stripFlipLfoRect(ch);
            const auto& lc = lfoBankRef.channels[idx(ch)];
            const bool lOn = lc.enabled.load(std::memory_order_relaxed);
            const auto lCol = SpaceColours::themed(SpaceColours::neonPurple);
            g.setColour(SpaceColours::recessBg());
            g.fillRoundedRectangle(lr, 4.0f);
            g.setColour(lOn ? lCol.withAlpha(0.55f) : th.sectionLine.withAlpha(0.55f));
            g.drawRoundedRectangle(lr, 4.0f, 0.9f);

            g.setFont(SpaceArt::silkFont(7.2f, true));
            g.setColour(lOn ? lCol : SpaceColours::txtDim());
            g.drawText(juce::String("LFO // ") + BeatLfoBank::targetName(ch, lc.targetIdx.load(std::memory_order_relaxed)),
                       static_cast<int>(lr.getX() + 6), static_cast<int>(lr.getY() + 4), static_cast<int>(lr.getWidth() - 12), 13, juce::Justification::centredLeft);

            // Rate + Wave row
            const auto midR = juce::Rectangle<float>(lr.getX() + 6.0f, lr.getY() + 22.0f, lr.getWidth() - 12.0f, 20.0f);
            const float halfW = (midR.getWidth() - 4.0f) * 0.5f;
            g.setColour(SpaceColours::keyOffBg());
            g.fillRoundedRectangle(midR.getX(), midR.getY(), halfW, midR.getHeight(), 3.0f);
            g.fillRoundedRectangle(midR.getX() + halfW + 4.0f, midR.getY(), halfW, midR.getHeight(), 3.0f);
            g.setFont(SpaceArt::monoFont(8.5f, true));
            g.setColour(lOn ? SpaceColours::themed(SpaceColours::neonCyan) : SpaceColours::txtMid());
            g.drawText(BeatLfoBank::rateName(lc.rateIdx.load(std::memory_order_relaxed)),
                       static_cast<int>(midR.getX()), static_cast<int>(midR.getY()), static_cast<int>(halfW), static_cast<int>(midR.getHeight()), juce::Justification::centred);
            g.setColour(lOn ? SpaceColours::themed(SpaceColours::neonYellow) : SpaceColours::txtMid());
            g.drawText(BeatLfoBank::waveName(lc.waveIdx.load(std::memory_order_relaxed)),
                       static_cast<int>(midR.getX() + halfW + 4.0f), static_cast<int>(midR.getY()), static_cast<int>(halfW), static_cast<int>(midR.getHeight()), juce::Justification::centred);

            // Depth bar (0..50%)
            const auto depR = juce::Rectangle<float>(lr.getX() + 6.0f, lr.getBottom() - 24.0f, lr.getWidth() - 12.0f, 18.0f);
            const float dep = lc.depth.load(std::memory_order_relaxed);
            g.setColour(SpaceColours::recessBg());
            g.fillRoundedRectangle(depR, 3.0f);
            g.setColour((lOn ? lCol : SpaceColours::txtDim()).withAlpha(lOn ? 0.50f : 0.22f));
            g.fillRoundedRectangle(depR.getX() + 2.0f, depR.getY() + 2.0f, (dep / 0.50f) * (depR.getWidth() - 4.0f), depR.getHeight() - 4.0f, 2.0f);
            g.setFont(SpaceArt::monoFont(7.8f, true));
            g.setColour(SpaceColours::txtBright());
            g.drawText("DEPTH " + juce::String(static_cast<int>(std::round(dep * 100.0f))) + "%", depR.toNearestInt(), juce::Justification::centred);
        }

        // Quick Jam 4-Slot Pattern Preset Pill (1 | 2 | 3 | 4) right next to FLIP
        {
            const int8_t applied = sequencer.appliedQuickSlot[idx(ch)].exchange(-1, std::memory_order_acq_rel);
            if (applied >= 0 && applied < 4)
                activeQuickSlot[idx(ch)] = applied;
            const int queuedSlot = sequencer.queuedQuickSlot[idx(ch)].load(std::memory_order_relaxed);
            const auto qr = stripQuickSlotRect(ch).toFloat();
            const float segW = qr.getWidth() / 4.0f;
            const int actSlot = activeQuickSlot[idx(ch)];
            g.setColour(SpaceColours::keyOffBg());
            g.fillRoundedRectangle(qr, 2.5f);

            for (int s = 0; s < 4; ++s)
            {
                const auto cell = juce::Rectangle<float>(qr.getX() + static_cast<float>(s) * segW, qr.getY(), segW, qr.getHeight());
                const bool isAct    = (s == actSlot);
                const bool isQueued = (s == queuedSlot);
                if (isAct)
                {
                    g.setColour(chCol.withAlpha(th.isLight ? 0.28f : 0.34f));
                    g.fillRoundedRectangle(cell.reduced(0.8f), 2.0f);
                }
                if (isQueued)
                {
                    const auto qCol = SpaceColours::themed(SpaceColours::neonYellow);
                    const bool blink = ((juce::Time::getMillisecondCounter() / 220u) & 1u) != 0;
                    g.setColour(qCol.withAlpha(blink ? 0.52f : 0.24f));
                    g.fillRoundedRectangle(cell.reduced(0.8f), 2.0f);
                    g.setColour(qCol);
                    g.drawRoundedRectangle(cell.reduced(0.8f), 2.0f, 1.0f);
                }
                if (s > 0)
                {
                    g.setColour(th.sectionLine.withAlpha(0.55f));
                    g.drawVerticalLine(static_cast<int>(cell.getX()), qr.getY() + 2.0f, qr.getBottom() - 2.0f);
                }
                g.setFont(SpaceArt::monoFont(7.6f, true));
                g.setColour(isQueued ? SpaceColours::themed(SpaceColours::neonYellow)
                                     : (isAct ? (th.isLight ? chCol.darker(0.25f) : juce::Colours::white) : SpaceColours::txtDim()));
                g.drawText(juce::String(s + 1), cell.toNearestInt(), juce::Justification::centred);

                // Tiny custom-saved indicator dot at top-right if user Shift+Clicked to store custom groove
                if (quickSlots[idx(ch)][static_cast<size_t>(s)].isCustom)
                {
                    g.setColour(chCol.withAlpha(0.90f));
                    g.fillEllipse(cell.getRight() - 3.6f, cell.getY() + 1.8f, 2.2f, 2.2f);
                }
            }
            g.setColour(th.sectionLine.withAlpha(0.75f));
            g.drawRoundedRectangle(qr, 2.5f, 0.75f);
        }

        // Panel subtle top bevel + clean negative-space separation (no heavy boxy borders!)
        g.setColour(juce::Colours::white.withAlpha(0.055f));
        g.drawHorizontalLine(static_cast<int>(sr.getY()) + 1, sr.getX() + 4.0f, sr.getRight() - 4.0f);
        if (selected)
        {
            // Backlit studio highlight: soft outer micro-glow + refined 68% border
            g.setColour(chCol.withAlpha(0.11f));
            g.drawRoundedRectangle(sr.expanded(0.8f), 4.8f, 2.4f);
            g.setColour(chCol.withAlpha(0.68f));
            g.drawRoundedRectangle(sr, 4.0f, 1.1f);
        }
        else
        {
            g.setColour(juce::Colours::white.withAlpha(0.035f));
            g.drawRoundedRectangle(sr, 4.0f, 0.7f);
        }
    }
}

void StepGrid::paintCoreFrameAndStatus(juce::Graphics& g)
{
    const auto& th = SpaceColours::theme();
    // 1U Status Card (y=2..144, aligned 1:1 with Ch 1 / Ch 5) + 3U Main Core Card (y=148..582, aligned with Ch 2..4 / Ch 6..8)
    const auto statusCard = juce::Rectangle<float>(static_cast<float>(CORE_X), 2.0f,   static_cast<float>(CORE_W), 142.0f);
    const auto mainCard   = juce::Rectangle<float>(static_cast<float>(CORE_X), 148.0f, static_cast<float>(CORE_W), 434.0f);
    const auto greenCol   = SpaceColours::themed(SpaceColours::neonGreen);

    auto drawCoreCard = [&](juce::Rectangle<float> cardR, const char* badgeTxt, const char* titleTxt, juce::Colour accentCol)
    {
        g.setColour(th.panelBg);
        g.fillRoundedRectangle(cardR, 4.0f);
        if (noiseTile.isValid())
        {
            juce::Graphics::ScopedSaveState ss(g);
            g.reduceClipRegion(cardR.toNearestInt());
            g.setTiledImageFill(noiseTile, 19, 43, 0.14f);
            g.fillRect(cardR);
        }
        g.setColour(SpaceColours::bevelLight());
        g.drawHorizontalLine(static_cast<int>(cardR.getY()) + 1, cardR.getX() + 4.0f, cardR.getRight() - 4.0f);

        const auto hdr = cardR.withHeight(30.0f);
        g.setColour(th.stripHeader);
        g.fillRoundedRectangle(hdr, 3.0f);
        g.setColour(juce::Colours::black.withAlpha(0.35f));
        g.drawHorizontalLine(static_cast<int>(hdr.getBottom()), hdr.getX() + 1.0f, hdr.getRight() - 1.0f);
        g.setColour(accentCol.withAlpha(0.32f));
        g.drawHorizontalLine(static_cast<int>(hdr.getBottom()) - 1, hdr.getX() + 8.0f, hdr.getRight() - 8.0f);

        const auto badge = juce::Rectangle<float>(cardR.getX() + 7.0f, cardR.getY() + 7.0f, 16.0f, 16.0f);
        g.setColour(accentCol.withAlpha(0.92f));
        g.fillRoundedRectangle(badge, 3.0f);
        g.setFont(SpaceArt::uiFont(10.0f, true));
        g.setColour(th.bg);
        g.drawText(badgeTxt, badge.toNearestInt(), juce::Justification::centred);

        g.setFont(SpaceArt::uiFont(12.0f, true));
        g.setColour(SpaceColours::txtBright());
        g.drawText(titleTxt, static_cast<int>(badge.getRight() + 8), static_cast<int>(cardR.getY() + 5),
                   180, 20, juce::Justification::centredLeft);

        g.setColour(SpaceColours::borderSubtle());
        g.drawRoundedRectangle(cardR, 4.0f, 0.7f);
    };

    drawCoreCard(statusCard, "O", "LIVE", greenCol);
    drawCoreCard(mainCard,   "H", "CORE", greenCol);
    const auto coreRect = mainCard;

    // ── Header 1 Live DJ Telemetry: 4×4 Phrase Bar (16 beats) + Short-Term LUFS + Peak dBTP ──
    {
        const int64_t curBar = std::max<int64_t>(0, sequencer.currentBar.load(std::memory_order_relaxed));
        const int curStep0   = std::max(0, sequencer.currentSteps[0].load(std::memory_order_relaxed));
        const bool isPlay    = sequencer.isPlaying.load(std::memory_order_relaxed);
        const int phraseBar  = static_cast<int>(curBar & 3);
        const int curBeat    = (curStep0 / 4) & 3;
        const int phraseBeat = phraseBar * 4 + curBeat; // 0..15

        // 4 groups × 4 beat LEDs centered in statusCard header
        const float ledX0 = statusCard.getX() + 72.0f;
        const float ledY  = statusCard.getY() + 10.0f;
        for (int b = 0; b < 16; ++b)
        {
            const int grp = b / 4;
            const float x = ledX0 + static_cast<float>(b) * 8.0f + static_cast<float>(grp) * 5.0f;
            const bool isNow  = isPlay && (b == phraseBeat);
            const bool isPast = isPlay && (b < phraseBeat);
            const bool isBarStart = ((b & 3) == 0);
            const auto col = isNow ? SpaceColours::themed(SpaceColours::neonYellow)
                           : (isPast ? greenCol.withAlpha(0.75f)
                           : (isBarStart ? SpaceColours::txtMid().withAlpha(0.45f) : SpaceColours::txtDim().withAlpha(0.25f)));
            g.setColour(col);
            g.fillRoundedRectangle(x, ledY, isBarStart ? 6.0f : 5.0f, 10.0f, 1.5f);
        }

        // Right-aligned short-term loudness (EBU 'S') + true peak of the last 3 s
        const float lufs = analyzerRef.getShortTermLufs();
        const float tpDb = analyzerRef.getTruePeakDb();
        const juce::String lufsTxt = (lufs > -55.0f) ? (juce::String(lufs, 1) + " LUFS") : "-inf LUFS";
        const juce::String pkTxt   = (tpDb > -66.0f) ? (juce::String(tpDb, 1) + " dBTP") : "-inf dBTP";
        g.setFont(SpaceArt::monoFont(8.2f, true));
        g.setColour(lufs > -6.5f ? SpaceColours::themed(SpaceColours::neonOrange) : SpaceColours::themed(SpaceColours::neonCyan));
        g.drawText(lufsTxt, static_cast<int>(statusCard.getRight() - 156), static_cast<int>(statusCard.getY() + 7),
                   72, 16, juce::Justification::centredRight);
        g.setColour(tpDb > -0.72f ? SpaceColours::neonRed : SpaceColours::txtMid());
        g.drawText(pkTxt, static_cast<int>(statusCard.getRight() - 80), static_cast<int>(statusCard.getY() + 7),
                   72, 16, juce::Justification::centredRight);
    }

    // ── Header 2 Active FX Badges (XY / ROLL / FILL / TIGHT / MONO / AUTO) — zero heap allocs ──
    {
        struct FxBadge { const char* txt = nullptr; juce::Colour col; };
        std::array<FxBadge, 6> badges {};
        int badgeCount = 0;
        auto pushBadge = [&](const char* txt, juce::Colour col) {
            if (badgeCount < 6) badges[static_cast<size_t>(badgeCount++)] = { txt, col };
        };
        if (chaosillatorRef.engaged.load(std::memory_order_relaxed))
            pushBadge("XY", SpaceColours::themed(SpaceColours::neonMagenta));
        if (sequencer.fillHeld.load(std::memory_order_relaxed))
            pushBadge("ROLL", SpaceColours::themed(SpaceColours::neonCyan));
        else if (sequencer.fillStartBar.load(std::memory_order_relaxed) >= 0)
            pushBadge("FILL", SpaceColours::themed(SpaceColours::neonYellow));
        if (apvtsRef.getRawParameterValue(ParamId::TIGHT)->load() > 0.5f)
            pushBadge("TIGHT", SpaceColours::themed(SpaceColours::neonOrange));
        if (apvtsRef.getRawParameterValue(ParamId::MONO_SUB)->load() > 0.5f)
            pushBadge("MONO", greenCol);
        if (apvtsRef.getRawParameterValue(ParamId::AUTO_ENABLE)->load() > 0.5f)
            pushBadge("AUTO", SpaceColours::themed(SpaceColours::neonPurple));

        const bool patLenInHdr = (coreScreen == CoreScreen::Seq || coreScreen == CoreScreen::Matrix
                                  || coreScreen == CoreScreen::Mix || coreScreen == CoreScreen::Lfo);
        float rx = patLenInHdr ? (mainCard.getRight() - 166.0f) : (mainCard.getRight() - 8.0f);
        const float by = mainCard.getY() + 7.0f;
        g.setFont(SpaceArt::monoFont(7.6f, true));
        for (int i = badgeCount - 1; i >= 0; --i)
        {
            const auto& b = badges[static_cast<size_t>(i)];
            const float bw = std::max(34.0f, static_cast<float>(std::strlen(b.txt)) * 5.6f + 10.0f);
            rx -= bw;
            if (rx < mainCard.getX() + 76.0f) break;
            const auto br = juce::Rectangle<float>(rx, by, bw, 16.0f);
            g.setColour(b.col.withAlpha(th.isLight ? 0.20f : 0.24f));
            g.fillRoundedRectangle(br, 3.0f);
            g.setColour(b.col.withAlpha(0.85f));
            g.drawRoundedRectangle(br, 3.0f, 0.8f);
            g.setColour(th.isLight ? b.col.darker(0.35f) : b.col.brighter(0.25f));
            g.drawText(b.txt, br.toNearestInt(), juce::Justification::centred);
            rx -= 4.0f;
        }
    }

    // ── Compact Top CRT Status Monitor (tap to cycle screens!) ──
    const auto crt = statusCrtRect().toFloat();
    const auto amberCol  = SpaceColours::themed(SpaceColours::neonOrange);
    const auto yellowCol = SpaceColours::themed(SpaceColours::neonYellow);
    const int  vizM      = SpaceColours::vizMode();
    const float kickPulse = visualState.kickPulse.load(std::memory_order_relaxed);
    const int   animFrame = visualState.kickCount.load(std::memory_order_relaxed) & 1;

    // RAVE+: Chassis Edge LED Bars flanking the center core
    if (vizM >= SpaceColours::VIZ_RAVE)
    {
        const float subE = std::clamp((analyzerRef.getBand(0) + analyzerRef.getBand(1)) * 1.45f, 0.0f, 1.0f);
        const bool isFill = sequencer.fillStartBar.load(std::memory_order_relaxed) >= 0;
        const bool isDrop = ((sequencer.currentBar.load(std::memory_order_relaxed) % 16) == 15);
        juce::Colour edgeCol = isFill ? SpaceColours::themed(SpaceColours::neonCyan)
                             : isDrop ? SpaceColours::themed(SpaceColours::neonMagenta)
                                      : greenCol;
        if (vizM == SpaceColours::VIZ_STROBE)
            edgeCol = juce::Colours::white;

        const float drive = (vizM == SpaceColours::VIZ_STROBE) ? (kickPulse > 0.55f ? kickPulse : 0.0f) : subE;
        if (drive > 0.03f)
        {
            const float barH = (coreRect.getHeight() - 20.0f) * (0.20f + 0.80f * drive);
            const float barY = coreRect.getCentreY() - barH * 0.5f;
            g.setColour(edgeCol.withAlpha(0.18f + drive * 0.60f));
            g.fillRoundedRectangle(coreRect.getX() + 1.5f, barY, 2.5f, barH, 1.0f);
            g.fillRoundedRectangle(coreRect.getRight() - 4.0f, barY, 2.5f, barH, 1.0f);
        }
    }

    SpaceArt::drawCrtBezel(g, crt, greenCol, true, 7.0f, th.crtCenter, th.crtScanAlpha);

    // SUBTLE / RAVE+: Kick Sub-Breath on top CRT rim
    if (vizM >= SpaceColours::VIZ_SUBTLE && kickPulse > 0.03f)
    {
        const float breathA = kickPulse * (vizM >= SpaceColours::VIZ_RAVE ? 0.34f : 0.16f);
        g.setColour(greenCol.withAlpha(breathA));
        g.drawRoundedRectangle(crt.reduced(1.0f), 6.0f, 1.4f);
    }

    // RAVE+ modes: gentle 1/4-beat CRT phosphor scan wave across top HUD
    if (vizM >= SpaceColours::VIZ_RAVE && sequencer.isPlaying.load(std::memory_order_relaxed))
    {
        const int st = sequencer.currentSteps[0].load(std::memory_order_relaxed);
        const float phase = static_cast<float>(st % 4) / 4.0f;
        const float wy = crt.getY() + 6.0f + phase * (crt.getHeight() - 28.0f);
        g.setColour(greenCol.withAlpha(0.08f + kickPulse * 0.08f));
        g.fillRect(crt.getX() + 6.0f, wy, crt.getWidth() - 12.0f, 5.0f);
    }

    const float ix = crt.getX() + 10.0f;
    const float iy = crt.getY() + 7.0f;

    // Left: Living Beat-Synced Space Invaders Arcade Fleet (Bass / Mids / Highs + UFO Mothership + Lasers!)
    {
        const bool isPlay = sequencer.isPlaying.load(std::memory_order_relaxed);
        const int  step0  = std::max(0, sequencer.currentSteps[0].load(std::memory_order_relaxed));
        const float bassE = std::clamp((analyzerRef.getBand(0) + analyzerRef.getBand(1)) * 1.45f, 0.0f, 1.0f);
        const float midE  = std::clamp((analyzerRef.getBand(2) + analyzerRef.getBand(3) + analyzerRef.getBand(4)) * 1.15f, 0.0f, 1.0f);
        const float highE = std::clamp((analyzerRef.getBand(5) + analyzerRef.getBand(6) + analyzerRef.getBand(7)) * 1.35f, 0.0f, 1.0f);
        const float snareGlow = channelTriggerGlow[1];
        const float hatGlow   = channelTriggerGlow[2];
        const float acidGlow  = std::max(channelTriggerGlow[6], channelTriggerGlow[7]);

        // Classic arcade 8-step horizontal march (-3..+3 px) synced to 1/8th notes when playing
        static constexpr float kMarch[8] = { -3.0f, -1.5f, 0.0f, 1.5f, 3.0f, 1.5f, 0.0f, -1.5f };
        const float marchX = (isPlay && vizM > 0) ? kMarch[(step0 / 2) & 7] : 0.0f;
        const float raveBoost = (vizM == SpaceColours::VIZ_RAVE) ? 1.35f : (vizM == SpaceColours::VIZ_SUBTLE ? 0.90f : 0.35f);

        // 1. Mystery UFO Mothership cruising the top lane synced to 16-step bar + flashing on Highs/Hats!
        if (vizM > 0 || isPlay)
        {
            const float ufoPhase = static_cast<float>(step0 % 16) / 15.0f;
            const float ufoX = ix + 4.0f + ufoPhase * 80.0f;
            const float ufoY = iy - 1.5f - highE * 2.0f * raveBoost;
            const auto ufoCol = SpaceColours::themed(SpaceColours::neonMagenta).brighter(highE * 0.45f + hatGlow * 0.35f);
            g.setColour(ufoCol.withAlpha(0.70f + highE * 0.30f));
            g.fillRoundedRectangle(ufoX, ufoY + 2.0f, 16.0f, 3.2f, 1.5f);
            g.fillRoundedRectangle(ufoX + 4.0f, ufoY, 8.0f, 2.5f, 1.2f);
            g.setColour(juce::Colours::white.withAlpha(0.55f + hatGlow * 0.45f));
            g.fillRect(ufoX + 3.0f, ufoY + 3.0f, 2.0f, 1.2f);
            g.fillRect(ufoX + 7.0f, ufoY + 3.0f, 2.0f, 1.2f);
            g.fillRect(ufoX + 11.0f, ufoY + 3.0f, 2.0f, 1.2f);
        }

        // 2. Row 0 (4× Mid/High Crab Invaders: 250Hz..4kHz) & Row 1 (4× Heavy Sub/Bass Invaders: 60Hz..303)
        for (int r = 0; r < 2; ++r)
        {
            const float rowMarch = (r == 0) ? marchX : -marchX;
            for (int c = 0; c < 4; ++c)
            {
                const float bandVal = (r == 0)
                    ? std::clamp(analyzerRef.getBand(3 + c) * 2.2f, 0.0f, 1.0f)   // 500, 1K, 2K, 4K
                    : std::clamp(analyzerRef.getBand(c < 2 ? 0 : (c - 1)) * 2.0f, 0.0f, 1.0f); // 60, 60, 125, 250

                const float jump = (r == 0)
                    ? (-(bandVal * 4.2f + midE * 1.8f + snareGlow * 2.5f) * raveBoost)
                    : (-(bandVal * 3.8f + kickPulse * 3.4f + bassE * 1.6f) * raveBoost);

                const int pose = (r == 0)
                    ? ((animFrame ^ (step0 & 1) ^ c) & 1)
                    : ((animFrame ^ (c & 1)) & 1);

                const auto baseCol = (r == 0)
                    ? (c >= 2 ? SpaceColours::themed(SpaceColours::neonCyan) : greenCol)
                    : (acidGlow > 0.25f ? SpaceColours::themed(SpaceColours::neonMagenta) : yellowCol);
                const auto col = baseCol.brighter(bandVal * 0.35f + (r == 1 ? kickPulse * 0.25f : highE * 0.25f));
                const float glowA = 0.12f + bandVal * 0.26f + (r == 1 ? kickPulse * 0.22f : snareGlow * 0.18f);

                const float invX = ix + static_cast<float>(c) * 26.0f + rowMarch;
                const float invY = iy + 11.0f + static_cast<float>(r) * 22.0f + jump;
                SpaceArt::drawInvader(g, (r == 0 ? 0 : 1), pose, invX, invY, 2, col, glowA);

                // Arcade laser bolts on Snare / 303 Acid / High-Energy transients!
                if (vizM > 0 && ((r == 0 && snareGlow > 0.35f && ((c + step0) & 1) == 0)
                              || (r == 1 && acidGlow > 0.35f && ((c + step0) & 1) == 1)))
                {
                    const float boltX = invX + 10.0f;
                    const float boltY = (r == 0) ? (invY + 15.0f) : (invY - 6.0f);
                    g.setColour((r == 0 ? SpaceColours::themed(SpaceColours::neonCyan) : SpaceColours::themed(SpaceColours::neonMagenta)).withAlpha(0.85f));
                    g.fillRect(boltX, boltY, 1.8f, 5.0f);
                }
            }
        }

        // 3. Sub-Bass floor shockwave line under the fleet on Kick pulse
        if (vizM > 0 && (kickPulse > 0.05f || bassE > 0.12f))
        {
            const float floorE = std::max(kickPulse, bassE);
            const float fw = 104.0f * (0.35f + 0.65f * floorE);
            const float fx = ix + (104.0f - fw) * 0.5f;
            g.setColour(greenCol.withAlpha(0.20f + floorE * 0.55f));
            g.fillRoundedRectangle(fx, iy + 59.0f, fw, 2.0f, 1.0f);
        }
    }

    // Center: Live Mini Oscilloscope + 8-Band Spectrum OR Direct Live DSP Morphing Curve (#18)!
    // Clean borderless layout with subtle 15% vertical dividers (eliminates concentric box fatigue #24!)
    {
        const auto scopeR = juce::Rectangle<float>(ix + 114.0f, iy + 2.0f, 146.0f, 62.0f);
        g.setColour(greenCol.withAlpha(0.15f));
        g.drawVerticalLine(static_cast<int>(scopeR.getX() - 5.0f), iy + 3.0f, iy + 63.0f);
        g.drawVerticalLine(static_cast<int>(scopeR.getRight() + 5.0f), iy + 3.0f, iy + 63.0f);

        const auto& hudState = MusicalUnits::hud();
        const bool hudLive = hudState.activeParamId.isNotEmpty()
                          && (juce::Time::getMillisecondCounterHiRes() - hudState.lastUpdateMs < 1800.0);
        const auto& pid = hudState.activeParamId;
        const bool show303Curve   = hudLive && (pid.startsWith("bass1_") || pid.startsWith("bass2_"));
        const bool showKickCurve  = hudLive && pid.startsWith("kick_");
        const bool showDriveCurve = hudLive && (pid == ParamId::MASTER_DRIVE);
        const bool showWashCurve  = hudLive && (pid == ParamId::DJ_FILTER);

        if (show303Curve)
        {
            const bool isB2 = pid.startsWith("bass2_");
            const float cut = apvtsRef.getRawParameterValue(isB2 ? ParamId::BASS2_CUTOFF : ParamId::BASS1_CUTOFF)->load();
            const float res = apvtsRef.getRawParameterValue(isB2 ? ParamId::BASS2_RESO   : ParamId::BASS1_RESO)->load();
            const float env = apvtsRef.getRawParameterValue(isB2 ? ParamId::BASS2_ENVMOD : ParamId::BASS1_ENVMOD)->load();
            const auto curveCol = SpaceColours::channelColor(isB2 ? 7 : 6);
            juce::Path p;
            const float cutHz   = std::clamp(cut, 20.0f, 20000.0f);
            const float cutNorm = std::log(cutHz / 20.0f) / std::log(1000.0f); // 20..20000 Hz -> 0..1
            const float cutX    = 0.14f + cutNorm * 0.72f;
            for (int i = 0; i <= 48; ++i)
            {
                const float x = static_cast<float>(i) / 48.0f;
                const float dist = (x - cutX) * 6.5f;
                const float lp = 1.0f / (1.0f + std::exp(dist * 2.2f));
                const float peak = res * 0.58f * std::exp(-dist * dist * 1.4f);
                const float yVal = std::clamp(lp * 0.68f + peak, 0.02f, 0.98f);
                const float px = scopeR.getX() + 3.0f + x * (scopeR.getWidth() - 6.0f);
                const float py = scopeR.getBottom() - 4.0f - yVal * (scopeR.getHeight() - 10.0f);
                if (i == 0) p.startNewSubPath(px, py); else p.lineTo(px, py);
            }
            g.setColour(curveCol.withAlpha(0.28f));
            g.strokePath(p, juce::PathStrokeType(4.0f));
            g.setColour(curveCol);
            g.strokePath(p, juce::PathStrokeType(1.6f));
            g.setFont(SpaceArt::monoFont(6.5f, true));
            g.setColour(curveCol.withAlpha(0.80f));
            g.drawText("303 DIODE // ENV " + juce::String(static_cast<int>(env * 100.0f)) + "%",
                       static_cast<int>(scopeR.getX() + 4), static_cast<int>(scopeR.getY() + 2), 138, 10, juce::Justification::centredLeft);
        }
        else if (showKickCurve)
        {
            const float dec   = apvtsRef.getRawParameterValue(ParamId::KICK_DECAY)->load();
            const float punch = apvtsRef.getRawParameterValue(ParamId::KICK_PUNCH)->load();
            const float drv   = apvtsRef.getRawParameterValue(ParamId::KICK_DRIVE)->load();
            juce::Path p;
            const float midY = scopeR.getCentreY();
            for (int i = 0; i <= 64; ++i)
            {
                const float t = static_cast<float>(i) / 64.0f;
                const float env = std::exp(-t * (5.5f - dec * 3.8f));
                const float freq = 4.0f + punch * 14.0f * std::exp(-t * 10.0f);
                const float s = std::tanh(std::sin(t * freq * 3.14159f) * (1.0f + drv * 3.2f)) * env;
                const float px = scopeR.getX() + 3.0f + t * (scopeR.getWidth() - 6.0f);
                const float py = midY - s * (scopeR.getHeight() * 0.42f);
                if (i == 0) p.startNewSubPath(px, py); else p.lineTo(px, py);
            }
            g.setColour(greenCol.withAlpha(0.26f));
            g.strokePath(p, juce::PathStrokeType(4.0f));
            g.setColour(greenCol);
            g.strokePath(p, juce::PathStrokeType(1.6f));
            g.setFont(SpaceArt::monoFont(6.5f, true));
            g.setColour(greenCol.withAlpha(0.80f));
            g.drawText("909 KICK ENVELOPE", static_cast<int>(scopeR.getX() + 4), static_cast<int>(scopeR.getY() + 2), 138, 10, juce::Justification::centredLeft);
        }
        else if (showDriveCurve)
        {
            const float drv = apvtsRef.getRawParameterValue(ParamId::MASTER_DRIVE)->load();
            juce::Path p;
            for (int i = 0; i <= 48; ++i)
            {
                const float x = (static_cast<float>(i) / 48.0f) * 2.0f - 1.0f;
                const float y = std::tanh(x * (1.0f + drv * 5.0f));
                const float px = scopeR.getX() + 6.0f + (x * 0.5f + 0.5f) * (scopeR.getWidth() - 12.0f);
                const float py = scopeR.getCentreY() - y * (scopeR.getHeight() * 0.42f);
                if (i == 0) p.startNewSubPath(px, py); else p.lineTo(px, py);
            }
            g.setColour(amberCol.withAlpha(0.28f));
            g.strokePath(p, juce::PathStrokeType(4.0f));
            g.setColour(amberCol);
            g.strokePath(p, juce::PathStrokeType(1.6f));
            g.setFont(SpaceArt::monoFont(6.5f, true));
            g.setColour(amberCol.withAlpha(0.85f));
            g.drawText("MACKIE 1202 CURVE", static_cast<int>(scopeR.getX() + 4), static_cast<int>(scopeR.getY() + 2), 138, 10, juce::Justification::centredLeft);
        }
        else if (showWashCurve)
        {
            const float dj = apvtsRef.getRawParameterValue(ParamId::DJ_FILTER)->load();
            const auto cCol = SpaceColours::themed(SpaceColours::neonCyan);
            juce::Path p;
            for (int i = 0; i <= 48; ++i)
            {
                const float x = static_cast<float>(i) / 48.0f;
                float yVal = 0.65f;
                if (dj < -0.02f) { const float c = 1.0f + dj * 0.85f; yVal = 0.65f / (1.0f + std::exp((x - c) * 14.0f)); }
                else if (dj > 0.02f) { const float c = dj * 0.85f; yVal = 0.65f / (1.0f + std::exp((c - x) * 14.0f)); }
                const float px = scopeR.getX() + 3.0f + x * (scopeR.getWidth() - 6.0f);
                const float py = scopeR.getBottom() - 6.0f - yVal * (scopeR.getHeight() - 12.0f);
                if (i == 0) p.startNewSubPath(px, py); else p.lineTo(px, py);
            }
            g.setColour(cCol.withAlpha(0.28f));
            g.strokePath(p, juce::PathStrokeType(4.0f));
            g.setColour(cCol);
            g.strokePath(p, juce::PathStrokeType(1.6f));
            g.setFont(SpaceArt::monoFont(6.5f, true));
            g.setColour(cCol.withAlpha(0.85f));
            g.drawText("DJ ISOLATOR WASH", static_cast<int>(scopeR.getX() + 4), static_cast<int>(scopeR.getY() + 2), 138, 10, juce::Justification::centredLeft);
        }
        else
        {
            g.drawHorizontalLine(static_cast<int>(scopeR.getCentreY()), scopeR.getX(), scopeR.getRight());
            const int liveHead = analyzerRef.getScopeHead();
            const float midY = scopeR.getCentreY();
            const float amp  = scopeR.getHeight() * 0.40f;
            juce::Path p;
            for (int i = 0; i < OutputAnalyzer::SCOPE_SIZE; ++i)
            {
                const float s = analyzerRef.getScopeSample(liveHead + i);
                const float px = scopeR.getX() + 2.0f + (static_cast<float>(i) / static_cast<float>(OutputAnalyzer::SCOPE_SIZE - 1)) * (scopeR.getWidth() - 4.0f);
                const float py = midY - std::clamp(s, -1.0f, 1.0f) * amp;
                if (i == 0) p.startNewSubPath(px, py);
                else        p.lineTo(px, py);
            }
            g.setColour(greenCol.withAlpha(0.92f));
            g.strokePath(p, juce::PathStrokeType(1.3f));

            const float colW = (scopeR.getWidth() - 8.0f) / static_cast<float>(OutputAnalyzer::NUM_BANDS);
            for (int b = 0; b < OutputAnalyzer::NUM_BANDS; ++b)
            {
                const float v = std::clamp(analyzerRef.getBand(b) * 1.8f, 0.04f, 1.0f);
                const float bh = v * 26.0f;
                const float bx = scopeR.getX() + 4.0f + static_cast<float>(b) * colW;
                g.setColour((b < 3 ? yellowCol : amberCol).withAlpha(0.45f));
                g.fillRect(bx + 1.0f, scopeR.getBottom() - 2.0f - bh, colW - 3.0f, bh);
            }
        }
    }

    // Right: BPM Digital Readout + BAR counter + Standalone Tap Tempo / Nudge (±1.5%)
    {
        const auto bpmBox = juce::Rectangle<float>(crt.getRight() - 114.0f, iy + 2.0f, 104.0f, 62.0f);
        const bool isHost = hostPlayingRef.load(std::memory_order_relaxed);
        const float nudge = (!isHost && bpmNudgePtr != nullptr) ? bpmNudgePtr->load(std::memory_order_relaxed) : 0.0f;
        const int barNum  = static_cast<int>((std::max<int64_t>(0, sequencer.currentBar.load(std::memory_order_relaxed)) % 64) + 1);

        g.setFont(SpaceArt::monoFont(8.2f, true));
        g.setColour(greenCol.withAlpha(0.85f));
        g.drawText("BPM", static_cast<int>(bpmBox.getX() + 5), static_cast<int>(bpmBox.getY() + 2), 26, 11, juce::Justification::centredLeft);

        g.setFont(SpaceArt::monoFont(7.2f, true));
        g.setColour(SpaceColours::themed(SpaceColours::neonCyan).withAlpha(0.88f));
        g.drawText("B" + juce::String(barNum) + "/64",
                   static_cast<int>(bpmBox.getX() + 34), static_cast<int>(bpmBox.getY() + 2),
                   static_cast<int>(bpmBox.getWidth() - 39), 11, juce::Justification::centredRight);

        const float rawBpm = bpmRef.load(std::memory_order_relaxed);
        const float effBpm = rawBpm * (1.0f + nudge * 0.01f);
        g.setFont(SpaceArt::monoFont(22.0f, true));
        g.setColour(std::abs(nudge) > 0.05f ? SpaceColours::themed(SpaceColours::neonCyan) : yellowCol);
        g.drawText(juce::String(effBpm, std::abs(nudge) > 0.05f ? 1 : 0),
                   static_cast<int>(bpmBox.getX() + 4), static_cast<int>(bpmBox.getY() + 14),
                   static_cast<int>(bpmBox.getWidth() - 8), 24, juce::Justification::centred);

        if (isHost)
        {
            g.setFont(SpaceArt::monoFont(7.5f, true));
            g.setColour(SpaceColours::themed(SpaceColours::neonCyan).withAlpha(0.90f));
            g.drawText("HOST SYNC", static_cast<int>(bpmBox.getX() + 6), static_cast<int>(bpmBox.getBottom() - 14),
                       static_cast<int>(bpmBox.getWidth() - 12), 11, juce::Justification::centred);
        }
        else
        {
            // Standalone DJ controls: [-] [TAP] [+]
            const float rowY = bpmBox.getBottom() - 16.0f;
            const float rowH = 14.0f;
            const float x0   = bpmBox.getX() + 4.0f;
            const float wAll = bpmBox.getWidth() - 8.0f;
            const float btnW = 22.0f;
            const float tapW = wAll - btnW * 2.0f - 6.0f;
            const auto rMinus = juce::Rectangle<float>(x0, rowY, btnW, rowH);
            const auto rTap   = juce::Rectangle<float>(x0 + btnW + 3.0f, rowY, tapW, rowH);
            const auto rPlus  = juce::Rectangle<float>(rTap.getRight() + 3.0f, rowY, btnW, rowH);

            auto drawMicro = [&](juce::Rectangle<float> r, const char* txt, bool lit) {
                g.setColour(lit ? SpaceColours::themed(SpaceColours::neonCyan).withAlpha(0.32f)
                                : greenCol.withAlpha(0.10f));
                g.fillRoundedRectangle(r, 2.5f);
                g.setColour(lit ? SpaceColours::themed(SpaceColours::neonCyan) : greenCol.withAlpha(0.45f));
                g.drawRoundedRectangle(r, 2.5f, 0.8f);
                g.setFont(SpaceArt::monoFont(7.5f, true));
                g.setColour(lit ? juce::Colours::white : yellowCol.withAlpha(0.92f));
                g.drawText(txt, r.toNearestInt(), juce::Justification::centred);
            };
            drawMicro(rMinus, "-", nudge < -0.05f);
            drawMicro(rTap,   "TAP", false);
            drawMicro(rPlus,  "+", nudge > 0.05f);
        }
    }

    // Bottom status bar inside CRT: Live parameter HUD or real hardware telemetry (zero slop!)
    {
        const auto& hudState = MusicalUnits::hud();
        const bool hudLive = hudState.text.isNotEmpty()
                          && (juce::Time::getMillisecondCounterHiRes() - hudState.lastUpdateMs < 1800.0);
        g.setColour(greenCol.withAlpha(0.28f));
        g.drawHorizontalLine(static_cast<int>(crt.getBottom() - 20.0f), crt.getX() + 8.0f, crt.getRight() - 8.0f);

        juce::String idleTelemetry;
        bool queueUrgent = false;
        if (!hudLive)
        {
            static const char* kSceneName[4] = { "A", "B", "C", "D" };
            static const char* kScrName[7]   = { "SEQ", "MATRIX", "MIX", "LFO", "SMPL", "XY", "SCOPE" };
            const int qntMode = sequencer.quantizeMode.load(std::memory_order_relaxed);
            const int step0   = std::max(0, sequencer.currentSteps[0].load(std::memory_order_relaxed));
            const int beatsLeft = (qntMode == 1) ? 1
                                : (qntMode == 3) ? (2 - ((step0 / 4) & 1))
                                : (4 - ((step0 / 4) & 3));
            const juce::String inStr = " IN " + juce::String(beatsLeft) + (beatsLeft == 1 ? " BEAT" : " BEATS");

            const int qSc = sequencer.queuedScene.load(std::memory_order_relaxed);
            const bool qRev = sequencer.revertQueued.load(std::memory_order_relaxed);
            const bool qGrp = sequencer.hasQueuedMuteState.load(std::memory_order_relaxed);
            const uint8_t qMute = sequencer.queuedMuteMask.load(std::memory_order_relaxed);
            int qSlotCh = -1, qSlotIdx = -1;
            for (int c = 0; c < NUM_CH; ++c)
            {
                const int qs = sequencer.queuedQuickSlot[idx(c)].load(std::memory_order_relaxed);
                if (qs >= 0) { qSlotCh = c; qSlotIdx = qs; break; }
            }

            if (qSc >= 0 && qSc < 4)
            {
                idleTelemetry = "NEXT: SCENE " + juce::String(kSceneName[qSc]) + inStr;
                queueUrgent = true;
            }
            else if (qRev)
            {
                idleTelemetry = "NEXT: REVERT SCENE" + inStr;
                queueUrgent = true;
            }
            else if (qGrp)
            {
                idleTelemetry = "NEXT: MUTE GROUP" + inStr;
                queueUrgent = true;
            }
            else if (qMute != 0)
            {
                idleTelemetry = "NEXT: MUTE QUEUED" + inStr;
                queueUrgent = true;
            }
            else if (qSlotCh >= 0)
            {
                idleTelemetry = "NEXT: " + juce::String(kChannelTitles[qSlotCh]) + " P" + juce::String(qSlotIdx + 1) + inStr;
                queueUrgent = true;
            }
            else
            {
                const int scIdx  = std::clamp(sequencer.activeScene.load(std::memory_order_relaxed), 0, 3);
                const int scrIdx = std::clamp(static_cast<int>(coreScreen), 0, 6);
                const int patLen = sequencer.getPatternLength(selectedChannel);
                const int actQ   = activeQuickSlot[idx(selectedChannel)];
                const juce::String qStr = (actQ >= 0) ? ("  |  P" + juce::String(actQ + 1)) : "";
                idleTelemetry = "CH " + juce::String(selectedChannel + 1) + " " + kChannelTitles[selectedChannel]
                              + "  |  " + juce::String(patLen) + "S" + qStr + "  |  SCENE " + kSceneName[scIdx]
                              + "  |  " + kScrName[scrIdx];
            }
        }
        g.setFont(SpaceArt::monoFont((hudLive || queueUrgent) ? 9.5f : 8.8f, true));
        g.setColour(hudLive ? juce::Colours::white : (queueUrgent ? yellowCol : greenCol.withAlpha(0.86f)));
        g.drawText(hudLive ? hudState.text : idleTelemetry,
                   static_cast<int>(crt.getX() + 8), static_cast<int>(crt.getBottom() - 18),
                   static_cast<int>(crt.getWidth() - 16), 14, juce::Justification::centred);
    }

    // Transport strip labels
    {
        g.setFont(SpaceArt::monoFont(8.0f, true));
        g.setColour(SpaceColours::txtMid());
        g.drawText("QNT",   CORE_X + 6,   184, 38, 12, juce::Justification::centred);
        g.drawText("SWING", CORE_X + 44,  184, 38, 12, juce::Justification::centred);
        g.drawText("TRANS", CORE_X + 86,  184, 102, 12, juce::Justification::centred);
        g.drawText("SCENE", CORE_X + 196, 184, 118, 12, juce::Justification::centred);
    }

    // Segmented dark container behind Core Screen Tabs (SEQ..PRO)
    {
        const auto tabBarR = juce::Rectangle<float>(static_cast<float>(CORE_X + 6), 232.0f, 292.0f, 24.0f);
        g.setColour(SpaceColours::recessBg());
        g.fillRoundedRectangle(tabBarR, 4.0f);
        g.setColour(juce::Colours::white.withAlpha(0.045f));
        g.drawRoundedRectangle(tabBarR, 4.0f, 0.8f);
    }

    // Page indicator between < and >
    {
        const int curPage = viewPage[idx(selectedChannel)] + 1;
        const int totPages = std::max(1, (sequencer.getPatternLength(selectedChannel) + VISIBLE_STEPS - 1) / VISIBLE_STEPS);
        g.setFont(SpaceArt::monoFont(8.0f, true));
        g.setColour(SpaceColours::txtMid());
        g.drawText(juce::String(curPage) + "/" + juce::String(totPages), CORE_X + 370, 234, 18, 20, juce::Justification::centred);
    }
}

void StepGrid::paintMainScreen(juce::Graphics& g)
{
    const auto oled = mainScreenRect().toFloat();
    const auto accent = (coreScreen == CoreScreen::Matrix) ? SpaceColours::themed(SpaceColours::neonCyan)
                      : (coreScreen == CoreScreen::Mix)    ? SpaceColours::themed(SpaceColours::neonYellow)
                      : (coreScreen == CoreScreen::Lfo)    ? SpaceColours::themed(SpaceColours::neonPurple)
                      : (coreScreen == CoreScreen::Sampler) ? SpaceColours::themed(SpaceColours::neonMagenta)
                      : (coreScreen == CoreScreen::ChaosXy) ? SpaceColours::themed(SpaceColours::neonPurple)
                      : (coreScreen == CoreScreen::Scope)   ? SpaceColours::themed(SpaceColours::neonGreen)
                                                           : SpaceColours::channelColor(selectedChannel);
    const auto& th = SpaceColours::theme();
    SpaceArt::drawCrtBezel(g, oled, accent, true, 6.0f, th.crtCenter, th.crtScanAlpha);

    const int vizM = SpaceColours::vizMode();
    if (vizM >= SpaceColours::VIZ_SUBTLE)
    {
        const float kp = visualState.kickPulse.load(std::memory_order_relaxed);
        if (vizM == SpaceColours::VIZ_STROBE && kp > 0.62f)
        {
            g.setColour(juce::Colours::white.withAlpha((kp - 0.55f) * 0.35f));
            g.fillRoundedRectangle(oled.reduced(1.5f), 5.0f);
            g.setColour(juce::Colours::white.withAlpha(0.65f));
            g.drawRoundedRectangle(oled.reduced(1.0f), 5.0f, 1.6f);
        }
        else if (kp > 0.03f)
        {
            g.setColour(accent.withAlpha(kp * (vizM >= SpaceColours::VIZ_RAVE ? 0.28f : 0.12f)));
            g.drawRoundedRectangle(oled.reduced(1.0f), 5.0f, 1.3f);
        }
    }

    switch (coreScreen)
    {
        case CoreScreen::Seq:    paintSeqScreen(g, oled);    break;
        case CoreScreen::Matrix: paintMatrixScreen(g, oled); break;
        case CoreScreen::Mix:    paintMixScreen(g, oled);    break;
        case CoreScreen::Lfo:    paintLfoScreen(g, oled);    break;
        case CoreScreen::Sampler: paintChaosScreen(g, oled);   break;
        case CoreScreen::ChaosXy: paintChaosXyScreen(g, oled); break;
        case CoreScreen::Scope:   paintScopeScreen(g, oled);   break;
    }

    // Subtle OLED curved-glass corner vignette for extra realism
    juce::ColourGradient vig(juce::Colours::transparentBlack, oled.getCentreX(), oled.getCentreY(),
                             juce::Colours::black.withAlpha(0.28f), oled.getX(), oled.getY(), true);
    g.setGradientFill(vig);
    g.fillRoundedRectangle(oled.reduced(1.5f), 5.0f);
}

void StepGrid::paintSeqScreen(juce::Graphics& g, juce::Rectangle<float> oled)
{
    const int ch = selectedChannel;
    const auto chCol = SpaceColours::channelColor(ch);
    const int pageOff = viewPage[idx(ch)] * VISIBLE_STEPS;
    const int patLen = sequencer.getPatternLength(ch);
    const int curStep = sequencer.currentSteps[idx(ch)].load(std::memory_order_acquire);
    const bool playing = sequencer.isPlaying.load(std::memory_order_acquire);
    const bool isBass = (ch >= 6);

    {
        const auto hdrR = juce::Rectangle<float>(oled.getX() + 6.0f, oled.getY() + 6.0f, oled.getWidth() - 12.0f, 22.0f);
        g.setColour(chCol.withAlpha(0.10f));
        g.fillRoundedRectangle(hdrR, 3.0f);

        // Left: 4-bar phrase locator (1 2 3 4)
        const int phraseBar = static_cast<int>(std::max<int64_t>(0, sequencer.currentBar.load(std::memory_order_relaxed)) & 3);
        g.setFont(SpaceArt::monoFont(7.6f, true));
        for (int b = 0; b < 4; ++b)
        {
            const auto br = juce::Rectangle<float>(hdrR.getX() + 6.0f + static_cast<float>(b) * 16.0f, hdrR.getY() + 4.0f, 13.0f, 14.0f);
            const bool activeB = playing && (b == phraseBar);
            g.setColour(activeB ? chCol.withAlpha(0.85f) : SpaceColours::txtDim().withAlpha(0.22f));
            g.fillRoundedRectangle(br, 2.0f);
            g.setColour(activeB ? SpaceColours::oledBg() : SpaceColours::txtMid());
            g.drawText(juce::String(b + 1), br.toNearestInt(), juce::Justification::centred);
        }

        // Center: Channel title
        g.setFont(SpaceArt::monoFont(11.5f, true));
        g.setColour(chCol);
        g.drawText("<   " + juce::String(ch + 1) + "  " + juce::String(kChannelTitles[ch]) + "   >",
                   hdrR.toNearestInt(), juce::Justification::centred);

        // Right: Active / Queued Quick-Slot badge (P1..P4)
        const int qPending = sequencer.queuedQuickSlot[idx(ch)].load(std::memory_order_relaxed);
        const int qAct     = activeQuickSlot[idx(ch)];
        if (qPending >= 0 || qAct >= 0)
        {
            const bool isQ = (qPending >= 0);
            const int showIdx = isQ ? qPending : qAct;
            const auto qCol = isQ ? SpaceColours::themed(SpaceColours::neonYellow) : chCol;
            const juce::String badgeStr = "Q" + juce::String(showIdx + 1) + (isQ ? "*" : "");
            const auto qr = juce::Rectangle<float>(hdrR.getRight() - 42.0f, hdrR.getY() + 4.0f, 36.0f, 14.0f);
            g.setColour(qCol.withAlpha(0.24f));
            g.fillRoundedRectangle(qr, 2.5f);
            g.setColour(qCol);
            g.drawRoundedRectangle(qr, 2.5f, 0.8f);
            g.setFont(SpaceArt::monoFont(8.0f, true));
            g.drawText(badgeStr, qr.toNearestInt(), juce::Justification::centred);
        }
    }

    const float labelW = 42.0f;
    const float gridX  = oled.getX() + labelW;
    const float gridW  = oled.getWidth() - labelW - 10.0f;
    const float colW   = gridW / 16.0f;

    g.setFont(SpaceArt::monoFont(8.0f, true));
    for (int s = 0; s < 16; ++s)
    {
        const int absStep = pageOff + s;
        const bool isPlay = playing && (curStep == absStep);
        const bool beatHead = (s % 4 == 0);
        g.setColour(isPlay ? juce::Colours::white : (beatHead ? chCol.withAlpha(0.90f) : SpaceColours::txtDim()));
        g.drawText(juce::String(s + 1), static_cast<int>(gridX + static_cast<float>(s) * colW),
                   static_cast<int>(oled.getY() + 29), static_cast<int>(colW), 11, juce::Justification::centred);
    }

    g.setColour(juce::Colours::white.withAlpha(0.14f));
    for (int b = 1; b < 4; ++b)
    {
        const float bx = gridX + static_cast<float>(b * 4) * colW;
        g.drawVerticalLine(static_cast<int>(bx), oled.getY() + 32.0f, oled.getBottom() - 36.0f);
    }

    const float velY = oled.getY() + 46.0f;
    const float velH = 114.0f;
    g.setFont(SpaceArt::monoFont(8.0f, true));
    g.setColour(chCol.withAlpha(0.90f));
    g.drawText("VEL",  static_cast<int>(oled.getX() + 6), static_cast<int>(velY + velH * 0.42f), 34, 12, juce::Justification::centredLeft);

    for (int s = 0; s < 16; ++s)
    {
        const int absStep = pageOff + s;
        const bool inLen = (absStep < patLen);
        const bool on = inLen && sequencer.getStep(ch, absStep);
        const bool isPlay = playing && (curStep == absStep);
        const float vel = static_cast<float>(sequencer.getVelocity(ch, absStep)) / 127.0f;
        const auto colR = juce::Rectangle<float>(gridX + static_cast<float>(s) * colW + 2.0f, velY, colW - 4.0f, velH);

        if (isPlay)
        {
            g.setColour(juce::Colours::white.withAlpha(0.11f));
            g.fillRect(colR.expanded(1.0f, 2.0f));
        }

        const int segs = 10;
        const float segH = (velH - static_cast<float>(segs - 1) * 2.0f) / static_cast<float>(segs);
        const int lit = on ? std::max(1, static_cast<int>(std::round(vel * static_cast<float>(segs)))) : 0;
        for (int i = 0; i < segs; ++i)
        {
            const float sy = colR.getBottom() - static_cast<float>(i + 1) * segH - static_cast<float>(i) * 2.0f;
            const auto segR = juce::Rectangle<float>(colR.getX(), sy, colR.getWidth(), segH);
            if (i < lit)
            {
                g.setColour(chCol.withAlpha(isPlay ? 1.0f : 0.88f));
                g.fillRoundedRectangle(segR, 1.0f);
            }
            else
            {
                g.setColour(inLen ? SpaceColours::oledBg().brighter(0.10f) : SpaceColours::oledBg());
                g.fillRoundedRectangle(segR, 1.0f);
            }
        }
        // Elektron-style One-Shot FX Step-Lock indicator bar above locked steps
        if (inLen && sequencer.getFxLock(ch, absStep))
        {
            g.setColour(SpaceColours::themed(SpaceColours::neonMagenta));
            g.fillRoundedRectangle(colR.getX() + 1.0f, velY - 4.5f, colR.getWidth() - 2.0f, 3.0f, 1.0f);
        }
    }

    const float midY = velY + velH + 10.0f;
    if (isBass)
    {
        g.setFont(SpaceArt::monoFont(7.5f, true));
        g.setColour(SpaceColours::themed(SpaceColours::neonCyan));
        g.drawText("NOTE", static_cast<int>(oled.getX() + 6), static_cast<int>(midY + 2), 34, 14, juce::Justification::centredLeft);
        g.setColour(SpaceColours::themed(SpaceColours::neonOrange));
        g.drawText("SLD",  static_cast<int>(oled.getX() + 6), static_cast<int>(midY + 22), 34, 14, juce::Justification::centredLeft);
        g.setColour(SpaceColours::themed(SpaceColours::neonMagenta));
        g.drawText("ACC",  static_cast<int>(oled.getX() + 6), static_cast<int>(midY + 42), 34, 14, juce::Justification::centredLeft);

        for (int s = 0; s < 16; ++s)
        {
            const int absStep = pageOff + s;
            if (absStep >= patLen) continue;
            const float cx = gridX + static_cast<float>(s) * colW;
            const bool on = sequencer.getStep(ch, absStep);
            const bool sld = sequencer.getBassSlide(ch - 6, absStep);
            const bool acc = sequencer.getBassAccent(ch - 6, absStep);

            g.setFont(SpaceArt::monoFont(7.0f, true));
            g.setColour(on ? SpaceColours::textBright : SpaceColours::txtDim());
            g.drawText(noteNameFromOffset(sequencer.getBassNoteOffset(ch - 6, absStep)),
                       static_cast<int>(cx), static_cast<int>(midY + 2), static_cast<int>(colW), 14, juce::Justification::centred);

            g.setColour(sld ? SpaceColours::themed(SpaceColours::neonOrange) : SpaceColours::oledBg().brighter(0.14f));
            g.fillRoundedRectangle(cx + 2.5f, midY + 22.0f, colW - 5.0f, 13.0f, 2.0f);

            g.setColour(acc ? SpaceColours::themed(SpaceColours::neonMagenta) : SpaceColours::oledBg().brighter(0.14f));
            g.fillRoundedRectangle(cx + 2.5f, midY + 42.0f, colW - 5.0f, 13.0f, 2.0f);
        }
    }
    else
    {
        g.setFont(SpaceArt::monoFont(7.5f, true));
        g.setColour(SpaceColours::themed(SpaceColours::neonCyan));
        g.drawText("NUDGE", static_cast<int>(oled.getX() + 6), static_cast<int>(midY + 18), 36, 14, juce::Justification::centredLeft);

        const float centerY = midY + 26.0f;
        // Structured 0ms center axis + subtle +/- range rails
        g.setColour(juce::Colours::white.withAlpha(0.06f));
        g.drawHorizontalLine(static_cast<int>(centerY - 16.0f), gridX, gridX + gridW);
        g.drawHorizontalLine(static_cast<int>(centerY + 16.0f), gridX, gridX + gridW);
        g.setColour(SpaceColours::themed(SpaceColours::neonCyan).withAlpha(0.32f));
        g.drawHorizontalLine(static_cast<int>(centerY), gridX, gridX + gridW);

        for (int s = 0; s < 16; ++s)
        {
            const int absStep = pageOff + s;
            if (absStep >= patLen) continue;
            const float cx = gridX + (static_cast<float>(s) + 0.5f) * colW;
            const int8_t mt = sequencer.getMicroTiming(ch, absStep);
            const float dy = -static_cast<float>(mt) / 50.0f * 16.0f;
            const bool on = sequencer.getStep(ch, absStep);
            const bool nudged = (mt != 0);

            // Micro center tick at 0 ms reference
            g.setColour(juce::Colours::white.withAlpha(0.14f));
            g.drawVerticalLine(static_cast<int>(cx), centerY - 2.5f, centerY + 2.5f);

            if (nudged)
            {
                g.setColour(SpaceColours::themed(SpaceColours::neonCyan).withAlpha(on ? 0.90f : 0.45f));
                g.drawLine(cx, centerY, cx, centerY + dy, 1.6f);
            }
            g.setColour(on ? (nudged ? SpaceColours::themed(SpaceColours::neonCyan).brighter(0.25f) : SpaceColours::themed(SpaceColours::neonCyan).withAlpha(0.85f))
                           : SpaceColours::txtDim().withAlpha(0.40f));
            g.fillEllipse(cx - 2.8f, centerY + dy - 2.8f, 5.6f, 5.6f);
        }
    }

    const float probY = midY + 66.0f;
    const float probH = oled.getBottom() - 36.0f - probY;
    g.setFont(SpaceArt::monoFont(8.0f, true));
    const auto probCol = SpaceColours::themed(SpaceColours::neonOrange);
    g.setColour(probCol.withAlpha(0.75f));
    g.drawText("PROB%", static_cast<int>(oled.getX() + 6), static_cast<int>(probY + probH * 0.35f), 36, 12, juce::Justification::centredLeft);

    for (int s = 0; s < 16; ++s)
    {
        const int absStep = pageOff + s;
        const bool inLen = (absStep < patLen);
        const int probInt = sequencer.getProbability(ch, absStep);
        const float prob = static_cast<float>(probInt) / 100.0f;
        const bool isException = inLen && (probInt < 100);
        const auto colR = juce::Rectangle<float>(gridX + static_cast<float>(s) * colW + 2.0f, probY, colW - 4.0f, probH);

        const int segs = 7;
        const float segH = (probH - static_cast<float>(segs - 1) * 1.8f) / static_cast<float>(segs);
        const int lit = inLen ? static_cast<int>(std::round(prob * static_cast<float>(segs))) : 0;
        for (int i = 0; i < segs; ++i)
        {
            const float sy = colR.getBottom() - static_cast<float>(i + 1) * segH - static_cast<float>(i) * 1.8f;
            const auto segR = juce::Rectangle<float>(colR.getX(), sy, colR.getWidth(), segH);
            if (i < lit)
                // Calm muted amber when 100% (default), bright vivid amber when <100% (real exception!)
                g.setColour(isException ? probCol.withAlpha(0.92f) : probCol.withAlpha(0.36f));
            else
                g.setColour(SpaceColours::oledBg().brighter(0.08f));
            g.fillRoundedRectangle(segR, 1.0f);
        }
    }

    g.setColour(chCol.withAlpha(0.24f));
    g.drawHorizontalLine(static_cast<int>(oled.getBottom() - 33.0f), oled.getX() + 8.0f, oled.getRight() - 8.0f);
}

void StepGrid::paintMatrixScreen(juce::Graphics& g, juce::Rectangle<float> oled)
{
    g.setFont(SpaceArt::monoFont(10.0f, true));
    g.setColour(SpaceColours::themed(SpaceColours::neonCyan));
    g.drawText("8-TRACK MATRIX OVERVIEW  //  SWIPE TO PAINT",
               static_cast<int>(oled.getX() + 8), static_cast<int>(oled.getY() + 6),
               static_cast<int>(oled.getWidth() - 16), 16, juce::Justification::centred);

    // 4x4 rhythmic chunking with beat headers (1, 5, 9, 13) & 4px beat-group gaps!
    const float lblW = 50.0f;
    const float gx = oled.getX() + lblW;
    const float gy = oled.getY() + 38.0f;
    const float gw = oled.getWidth() - lblW - 10.0f;
    const float gh = oled.getHeight() - 46.0f;
    const float groupGap = 4.0f;
    const float colW = (gw - 3.0f * groupGap) / 16.0f;
    const float rowH = gh / 8.0f;
    const bool playing = sequencer.isPlaying.load(std::memory_order_acquire);

    auto stepX = [&](int s) -> float {
        return gx + static_cast<float>(s) * colW + static_cast<float>(s / 4) * groupGap;
    };

    // Beat-head step numbers (1, 5, 9, 13) + subtle 12% 4x4 vertical dividers
    g.setFont(SpaceArt::monoFont(7.8f, true));
    for (int s = 0; s < 16; ++s)
    {
        const bool isBeat = (s % 4 == 0);
        if (isBeat)
        {
            g.setColour(SpaceColours::themed(SpaceColours::neonCyan).withAlpha(0.85f));
            g.drawText(juce::String(s + 1), static_cast<int>(stepX(s)), static_cast<int>(oled.getY() + 24),
                       static_cast<int>(colW), 12, juce::Justification::centred);
        }
        else
        {
            g.setColour(SpaceColours::txtDim().withAlpha(0.55f));
            g.drawText(juce::String(s + 1), static_cast<int>(stepX(s)), static_cast<int>(oled.getY() + 24),
                       static_cast<int>(colW), 12, juce::Justification::centred);
        }
    }
    g.setColour(juce::Colours::white.withAlpha(0.12f));
    for (int b = 1; b < 4; ++b)
    {
        const float divX = stepX(b * 4) - groupGap * 0.5f;
        g.drawVerticalLine(static_cast<int>(divX), gy - 2.0f, gy + gh);
    }

    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        const auto chCol = SpaceColours::channelColor(ch);
        const float ry = gy + static_cast<float>(ch) * rowH;
        const bool sel = (ch == selectedChannel);
        const bool muted = sequencer.mute[idx(ch)].load(std::memory_order_acquire);
        const int pageOff = viewPage[idx(ch)] * VISIBLE_STEPS;
        const int patLen = sequencer.getPatternLength(ch);
        const int curStep = sequencer.currentSteps[idx(ch)].load(std::memory_order_acquire);

        if (sel)
        {
            g.setColour(chCol.withAlpha(0.10f));
            g.fillRect(oled.getX() + 4.0f, ry, oled.getWidth() - 8.0f, rowH - 1.0f);
        }

        g.setFont(SpaceArt::monoFont(8.5f, true));
        g.setColour(muted ? SpaceColours::txtDim() : chCol);
        g.drawText(muted ? (juce::String(kChannelShort[ch]) + " M") : juce::String(kChannelShort[ch]),
                   static_cast<int>(oled.getX() + 6), static_cast<int>(ry),
                   static_cast<int>(lblW - 6), static_cast<int>(rowH), juce::Justification::centredLeft);

        for (int s = 0; s < 16; ++s)
        {
            const int absStep = pageOff + s;
            const bool inLen = (absStep < patLen);
            const bool on = inLen && sequencer.getStep(ch, absStep);
            const bool isPlay = playing && (curStep == absStep);
            const auto cell = juce::Rectangle<float>(stepX(s) + 1.0f,
                                                     ry + 3.0f, colW - 2.0f, rowH - 6.0f);
            if (!inLen)
            {
                g.setColour(SpaceColours::oledBg());
                g.fillRoundedRectangle(cell, 2.5f);
            }
            else if (on)
            {
                g.setColour(muted ? chCol.withAlpha(0.18f) : chCol.withAlpha(isPlay ? 1.0f : 0.85f));
                g.fillRoundedRectangle(cell, 2.5f);
                if (isPlay)
                {
                    g.setColour(juce::Colours::white);
                    g.drawRoundedRectangle(cell, 2.5f, 1.3f);
                }
            }
            else
            {
                const bool grp = ((s / 4) & 1) == 0;
                g.setColour(isPlay ? chCol.withAlpha(0.35f) : SpaceColours::oledBg().brighter(grp ? 0.14f : 0.08f));
                g.fillRoundedRectangle(cell, 2.5f);
            }
        }
    }
}

void StepGrid::paintMixScreen(juce::Graphics& g, juce::Rectangle<float> oled)
{
    const auto yCol = SpaceColours::themed(SpaceColours::neonYellow);
    g.setFont(SpaceArt::monoFont(10.0f, true));
    g.setColour(yCol);
    g.drawText("VOICE EXTENDED  &  STEREO PAN CONSOLE",
               static_cast<int>(oled.getX() + 8), static_cast<int>(oled.getY() + 6),
               static_cast<int>(oled.getWidth() - 16), 15, juce::Justification::centred);

    g.setFont(SpaceArt::monoFont(8.5f, true));
    g.setColour(SpaceColours::txtMid());
    g.drawText("KICK & BASS 303 SECONDARY", static_cast<int>(oled.getX() + 14), static_cast<int>(oled.getY() + 26), 220, 14, juce::Justification::centredLeft);

    static const char* secLabels[7] = { "K-PENV", "K-SUB", "K-RMBL", "B1-ACC", "B1-SC", "B2-ACC", "B2-SC" };
    g.setFont(SpaceArt::monoFont(7.6f, true));
    for (int i = 0; i < 7; ++i)
    {
        if (auto* sk = mixSecKnobs[static_cast<size_t>(i)].get())
        {
            const auto kb = sk->getBounds();
            g.setColour(SpaceColours::txtBright().withAlpha(0.88f));
            g.drawText(secLabels[i], kb.getX() - 8, kb.getBottom() + 3, kb.getWidth() + 16, 12, juce::Justification::centred);
        }
    }

    g.setColour(yCol.withAlpha(0.22f));
    g.drawHorizontalLine(static_cast<int>(oled.getY() + 104.0f), oled.getX() + 12.0f, oled.getRight() - 12.0f);

    g.setFont(SpaceArt::monoFont(8.5f, true));
    g.setColour(SpaceColours::txtMid());
    g.drawText("STEREO PAN CONSOLE", static_cast<int>(oled.getX() + 14), static_cast<int>(oled.getY() + 110), 240, 14, juce::Justification::centredLeft);

    // Complete 4x2 Pan grid (all 8 channels) with flanking L / R micro-labels
    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        DjKnob* pk = mixPanKnobs[idx(ch)].get();
        if (!pk) continue;
        const auto kb = pk->getBounds();

        // Micro L / R markers on either side of each bipolar Pan knob
        g.setFont(SpaceArt::silkFont(7.0f, true));
        g.setColour(SpaceColours::txtDim());
        g.drawText("L", kb.getX() - 12, kb.getBottom() - 15, 11, 12, juce::Justification::centredRight);
        g.drawText("R", kb.getRight() + 1, kb.getBottom() - 15, 11, 12, juce::Justification::centredLeft);

        // Channel Pan label (or In-Place live value)
        const auto lblR = juce::Rectangle<int>(kb.getX() - 14, kb.getBottom() + 4, kb.getWidth() + 28, 14);
        if (pk->isShowingValue())
            SpaceArt::drawValueWithUnit(g, pk->getCompactValueText(), lblR, 9.2f, juce::Colours::white);
        else
        {
            g.setFont(SpaceArt::silkFont(9.0f, true));
            g.setColour(SpaceColours::channelColor(ch));
            g.drawText(juce::String(kChannelShort[ch]) + " PAN", lblR, juce::Justification::centred);
        }
    }
}

void StepGrid::paintLfoScreen(juce::Graphics& g, juce::Rectangle<float> oled)
{
    const auto lfoCol = SpaceColours::themed(SpaceColours::neonPurple);
    g.setFont(SpaceArt::silkFont(9.5f, true));
    g.setColour(lfoCol);
    g.drawText("BEAT-SYNCED 32-BAR LFO MATRIX  (MAX 50% RANGE)",
               static_cast<int>(oled.getX() + 8), static_cast<int>(oled.getY() + 8),
               static_cast<int>(oled.getWidth() - 16), 16, juce::Justification::centred);

    // Column headers (high contrast studio legibility)
    const float topY = oled.getY() + 30.0f;
    g.setFont(SpaceArt::silkFont(7.4f, true));
    g.setColour(SpaceColours::txtMid().brighter(0.15f));
    g.drawText("CH",     static_cast<int>(oled.getX() + 10),  static_cast<int>(topY), 48, 12, juce::Justification::centredLeft);
    g.drawText("ON",     static_cast<int>(oled.getX() + 62),  static_cast<int>(topY), 30, 12, juce::Justification::centred);
    g.drawText("TARGET", static_cast<int>(oled.getX() + 98),  static_cast<int>(topY), 58, 12, juce::Justification::centred);
    g.drawText("SYNC",   static_cast<int>(oled.getX() + 162), static_cast<int>(topY), 46, 12, juce::Justification::centred);
    g.drawText("WAVE",   static_cast<int>(oled.getX() + 214), static_cast<int>(topY), 40, 12, juce::Justification::centred);
    g.drawText("DEPTH",  static_cast<int>(oled.getX() + 260), static_cast<int>(topY), 76, 12, juce::Justification::centred);
    g.drawText("PHASE",  static_cast<int>(oled.getX() + 340), static_cast<int>(topY), 48, 12, juce::Justification::centred);

    const float rowStartY = topY + 16.0f;
    const float rowH = (oled.getBottom() - 26.0f - rowStartY) / 8.0f;
    const auto offTextCol = SpaceColours::txtMid();

    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        const auto& lc = lfoBankRef.channels[idx(ch)];
        const bool on    = lc.enabled.load(std::memory_order_relaxed);
        const int  tIdx  = lc.targetIdx.load(std::memory_order_relaxed);
        const int  rIdx  = lc.rateIdx.load(std::memory_order_relaxed);
        const int  wIdx  = lc.waveIdx.load(std::memory_order_relaxed);
        const float dep  = lc.depth.load(std::memory_order_relaxed); // 0..0.50
        const float ph   = lc.currentPhase.load(std::memory_order_relaxed);
        const float ry   = rowStartY + static_cast<float>(ch) * rowH;
        const auto chCol = SpaceColours::channelColor(ch);

        if (on)
        {
            g.setColour(lfoCol.withAlpha(0.11f));
            g.fillRoundedRectangle(oled.getX() + 6.0f, ry + 1.0f, oled.getWidth() - 12.0f, rowH - 2.0f, 3.0f);
        }
        else if ((ch & 1) == 0)
        {
            g.setColour(juce::Colours::white.withAlpha(0.03f));
            g.fillRect(oled.getX() + 6.0f, ry, oled.getWidth() - 12.0f, rowH - 1.0f);
        }

        // Channel label
        g.setFont(SpaceArt::uiFont(9.5f, true));
        g.setColour(on ? chCol.brighter(0.15f) : offTextCol);
        g.drawText(kChannelShort[ch], static_cast<int>(oled.getX() + 10), static_cast<int>(ry), 48, static_cast<int>(rowH), juce::Justification::centredLeft);

        auto drawCell = [&](float cx, float cw, const juce::String& txt, bool lit, juce::Colour col)
        {
            const auto cr = juce::Rectangle<float>(cx, ry + 4.0f, cw, rowH - 8.0f);
            g.setColour(lit ? col.withAlpha(0.30f) : SpaceColours::oledBg().brighter(0.12f));
            g.fillRoundedRectangle(cr, 3.0f);
            if (lit)
            {
                g.setColour(col.withAlpha(0.75f));
                g.drawRoundedRectangle(cr, 3.0f, 0.9f);
            }
            g.setFont(SpaceArt::monoFont(8.4f, true));
            g.setColour(lit ? juce::Colours::white : offTextCol);
            g.drawText(txt, cr.toNearestInt(), juce::Justification::centred);
        };

        drawCell(oled.getX() + 62.0f,  30.0f, on ? "ON" : "OFF", on, lfoCol);
        drawCell(oled.getX() + 98.0f,  58.0f, BeatLfoBank::targetName(ch, tIdx), on, chCol);
        drawCell(oled.getX() + 162.0f, 46.0f, BeatLfoBank::rateName(rIdx), on, SpaceColours::neonCyan);
        drawCell(oled.getX() + 214.0f, 40.0f, BeatLfoBank::waveName(wIdx), on, SpaceColours::neonYellow);

        // Depth bar (0..50%, clickable/draggable!)
        const auto depR = juce::Rectangle<float>(oled.getX() + 260.0f, ry + 5.0f, 74.0f, rowH - 10.0f);
        g.setColour(SpaceColours::oledBg().brighter(0.08f));
        g.fillRoundedRectangle(depR, 3.0f);
        const float fillW = (dep / 0.50f) * (depR.getWidth() - 4.0f);
        if (fillW > 1.0f)
        {
            g.setColour((on ? lfoCol.brighter(0.15f) : offTextCol).withAlpha(on ? 0.68f : 0.34f));
            g.fillRoundedRectangle(depR.getX() + 2.0f, depR.getY() + 2.0f, fillW, depR.getHeight() - 4.0f, 2.0f);
        }
        g.setFont(SpaceArt::monoFont(8.0f, true));
        g.setColour(on ? juce::Colours::white : offTextCol.brighter(0.15f));
        g.drawText(juce::String(static_cast<int>(std::round(dep * 100.0f))) + "%", depR.toNearestInt(), juce::Justification::centred);

        // Live LFO phase mini-wave + moving dot (high visibility even when bypassed!)
        const auto phR = juce::Rectangle<float>(oled.getX() + 340.0f, ry + 5.0f, 46.0f, rowH - 10.0f);
        juce::Path wp;
        for (int i = 0; i <= 16; ++i)
        {
            const float t = static_cast<float>(i) / 16.0f;
            const float v = BeatLfoBank::evalWave(wIdx, t);
            const float px = phR.getX() + t * phR.getWidth();
            const float py = phR.getCentreY() - v * (phR.getHeight() - 4.0f);
            if (i == 0) wp.startNewSubPath(px, py); else wp.lineTo(px, py);
        }
        if (on)
        {
            g.setColour(lfoCol.withAlpha(0.32f));
            g.strokePath(wp, juce::PathStrokeType(3.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour(lfoCol.brighter(0.35f));
            g.strokePath(wp, juce::PathStrokeType(1.55f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            const float dx = phR.getX() + ph * phR.getWidth();
            const float dy = phR.getCentreY() - BeatLfoBank::evalWave(wIdx, ph) * (phR.getHeight() - 4.0f);
            g.setColour(juce::Colours::white);
            g.fillEllipse(dx - 2.4f, dy - 2.4f, 4.8f, 4.8f);
        }
        else
        {
            g.setColour(offTextCol.withAlpha(0.55f));
            g.strokePath(wp, juce::PathStrokeType(1.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    g.setFont(SpaceArt::silkFont(7.2f, false));
    g.setColour(SpaceColours::txtMid());
    g.drawText("CLICK CELLS TO TOGGLE / CYCLE   |   CLICK DEPTH BAR TO SET 0-50%",
               static_cast<int>(oled.getX() + 8), static_cast<int>(oled.getBottom() - 20),
               static_cast<int>(oled.getWidth() - 16), 14, juce::Justification::centred);
}

void StepGrid::paintChaosXyScreen(juce::Graphics& g, juce::Rectangle<float> oled)
{
    const bool liveOn = chaosillatorRef.isLiveActive();
    const auto xyCol  = liveOn ? SpaceColours::neonCyan : SpaceColours::themed(SpaceColours::neonPurple);

    g.setFont(SpaceArt::monoFont(10.5f, true));
    g.setColour(xyCol);
    g.drawText("XY // LIVE FX PAD",
               static_cast<int>(oled.getX() + 8), static_cast<int>(oled.getY() + 6),
               static_cast<int>(oled.getWidth() - 16), 16, juce::Justification::centred);

    const auto padR = oled.reduced(14.0f, 0.0f).withTop(oled.getY() + 58.0f).withBottom(oled.getBottom() - 12.0f);
    g.setColour(SpaceColours::oledBg());
    g.fillRoundedRectangle(padR, 5.0f);
    g.setColour(xyCol.withAlpha(liveOn ? 0.85f : 0.45f));
    g.drawRoundedRectangle(padR, 5.0f, liveOn ? 1.5f : 1.0f);

    g.setColour(xyCol.withAlpha(0.14f));
    for (int i = 1; i < 4; ++i)
    {
        const float gx = padR.getX() + padR.getWidth()  * (static_cast<float>(i) * 0.25f);
        const float gy = padR.getY() + padR.getHeight() * (static_cast<float>(i) * 0.25f);
        g.drawVerticalLine(static_cast<int>(gx), padR.getY() + 4.0f, padR.getBottom() - 4.0f);
        g.drawHorizontalLine(static_cast<int>(gy), padR.getX() + 4.0f, padR.getRight() - 4.0f);
    }

    const float px = chaosillatorRef.padX.load(std::memory_order_relaxed);
    const float py = chaosillatorRef.padY.load(std::memory_order_relaxed);
    const float cx = padR.getX() + 8.0f + px * (padR.getWidth() - 16.0f);
    const float cy = padR.getBottom() - 8.0f - py * (padR.getHeight() - 16.0f);

    if (liveOn)
    {
        g.setColour(xyCol.withAlpha(0.24f));
        g.fillEllipse(cx - 18.0f, cy - 18.0f, 36.0f, 36.0f);
    }
    g.setColour(xyCol.withAlpha(0.45f));
    g.drawHorizontalLine(static_cast<int>(cy), padR.getX() + 4.0f, padR.getRight() - 4.0f);
    g.drawVerticalLine(static_cast<int>(cx), padR.getY() + 4.0f, padR.getBottom() - 4.0f);
    g.setColour(liveOn ? juce::Colours::white : xyCol);
    g.fillEllipse(cx - 5.5f, cy - 5.5f, 11.0f, 11.0f);

    const int xyMode = chaosillatorRef.mode.load(std::memory_order_relaxed);
    g.setFont(SpaceArt::monoFont(7.8f, true));
    g.setColour(xyCol.withAlpha(0.72f));
    g.drawText(juce::String("Y: ") + Chaosillator::axisYName(xyMode),
               static_cast<int>(padR.getX() + 8), static_cast<int>(padR.getY() + 5),
               120, 12, juce::Justification::centredLeft);
    g.drawText(juce::String("X: ") + Chaosillator::axisXName(xyMode),
               static_cast<int>(padR.getX() + 8), static_cast<int>(padR.getBottom() - 18),
               120, 14, juce::Justification::centredLeft);

    g.setFont(SpaceArt::monoFont(8.5f, false));
    g.setColour(SpaceColours::txtDim());
    g.drawText("X:" + juce::String(static_cast<int>(std::round(px * 100.0f)))
               + "% Y:" + juce::String(static_cast<int>(std::round(py * 100.0f))) + "%"
               + (liveOn ? " [LIVE]" : " [DRAG PAD]"),
               static_cast<int>(padR.getX() + 8), static_cast<int>(padR.getBottom() - 18),
               static_cast<int>(padR.getWidth() - 16), 14, juce::Justification::centredRight);
}

void StepGrid::paintChaosScreen(juce::Graphics& g, juce::Rectangle<float> oled)
{
    const auto magCol    = SpaceColours::themed(SpaceColours::neonMagenta);
    const auto cyanCol   = SpaceColours::themed(SpaceColours::neonCyan);
    const auto yellowCol = SpaceColours::themed(SpaceColours::neonYellow);
    const auto greenCol  = SpaceColours::themed(SpaceColours::neonGreen);
    const auto& bus      = activeChaosBus();
    const bool chaosOn   = apvtsRef.getRawParameterValue(
        activeSamplerIdx == 1 ? ParamId::CHAOS_B_ENABLE : ParamId::CHAOS_ENABLE)->load() > 0.5f;

    g.setFont(SpaceArt::monoFont(10.5f, true));
    g.setColour(magCol);
    g.drawText(activeSamplerIdx == 1 ? "SAMPLER B // 4x16 SEQUENCER" : "SAMPLER A // 4x16 SEQUENCER",
               static_cast<int>(oled.getX() + 72), static_cast<int>(oled.getY() + 8),
               static_cast<int>(oled.getWidth() - 80), 16, juce::Justification::centred);

    // 1. Compact waveform preview (48 px) for selected pad + live meter on right
    const auto waveR = juce::Rectangle<float>(oled.getX() + 14.0f, oled.getY() + 56.0f, oled.getWidth() - 48.0f, 48.0f);
    g.setColour(SpaceColours::oledBg());
    g.fillRoundedRectangle(waveR, 4.0f);
    g.setColour(magCol.withAlpha(0.32f));
    g.drawRoundedRectangle(waveR, 4.0f, 0.9f);
    g.setColour(magCol.withAlpha(0.14f));
    g.drawHorizontalLine(static_cast<int>(waveR.getCentreY()), waveR.getX() + 2.0f, waveR.getRight() - 2.0f);

    const int selPad = std::clamp(bus.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1);
    const bool anyPadLit = bus.anyPadPlayingUi();

    constexpr int NP = ChaosSampleBus::PREVIEW_POINTS;
    const float midY = waveR.getCentreY();
    const float ampH = waveR.getHeight() * 0.42f;
    const float barStep = (waveR.getWidth() - 10.0f) / static_cast<float>(NP);
    for (int i = 0; i < NP; ++i)
    {
        const float s = std::abs(bus.getPreviewSample(i));
        const float bh = std::max(2.0f, s * ampH * 2.0f);
        const float bx = waveR.getX() + 5.0f + static_cast<float>(i) * barStep;
        const auto barCol = (i % 4 == 0) ? cyanCol : magCol;
        g.setColour(barCol.withAlpha((chaosOn || anyPadLit) ? 0.88f : 0.45f));
        g.fillRoundedRectangle(bx, midY - bh * 0.5f, std::max(1.8f, barStep - 1.0f), bh, 1.0f);
    }

    // START + END slice markers + shaded trim bounds + playhead on compact waveform
    {
        const float slStart = std::clamp(bus.pads[static_cast<size_t>(selPad)].sliceStart.load(std::memory_order_relaxed), 0.0f, 0.94f);
        const float slEnd   = std::clamp(bus.pads[static_cast<size_t>(selPad)].sliceEnd.load(std::memory_order_relaxed), slStart + 0.04f, 1.0f);
        const float innerX  = waveR.getX() + 5.0f;
        const float innerW  = waveR.getWidth() - 10.0f;
        const float slX     = innerX + slStart * innerW;
        const float enX     = innerX + slEnd * innerW;
        if (slStart > 0.005f)
        {
            g.setColour(SpaceColours::oledBg().withAlpha(0.55f));
            g.fillRect(innerX, waveR.getY() + 2.0f, slX - innerX, waveR.getHeight() - 4.0f);
        }
        if (slEnd < 0.995f)
        {
            g.setColour(SpaceColours::oledBg().withAlpha(0.55f));
            g.fillRect(enX, waveR.getY() + 2.0f, (innerX + innerW) - enX, waveR.getHeight() - 4.0f);
        }
        g.setColour(cyanCol.withAlpha(0.88f));
        g.drawVerticalLine(static_cast<int>(slX), waveR.getY() + 2.0f, waveR.getBottom() - 2.0f);
        g.fillRoundedRectangle(slX, waveR.getY() + 2.0f, 15.0f, 8.0f, 1.5f);
        g.setFont(SpaceArt::monoFont(6.0f, true));
        g.setColour(SpaceColours::oledBg());
        g.drawText("ST", static_cast<int>(slX), static_cast<int>(waveR.getY() + 2), 15, 8, juce::Justification::centred);

        const auto endCol = SpaceColours::themed(SpaceColours::neonOrange);
        g.setColour(endCol.withAlpha(0.90f));
        g.drawVerticalLine(static_cast<int>(enX), waveR.getY() + 2.0f, waveR.getBottom() - 2.0f);
        const float enTagX = std::max(innerX, enX - 15.0f);
        g.fillRoundedRectangle(enTagX, waveR.getBottom() - 10.0f, 15.0f, 8.0f, 1.5f);
        g.setColour(SpaceColours::oledBg());
        g.drawText("EN", static_cast<int>(enTagX), static_cast<int>(waveR.getBottom() - 10), 15, 8, juce::Justification::centred);
    }
    const float padPh = bus.pads[static_cast<size_t>(selPad)].playheadNorm.load(std::memory_order_relaxed);
    const float ph = (padPh >= 0.0f) ? padPh : bus.getPlayheadNorm();
    if (ph >= 0.0f)
    {
        const float sx = waveR.getX() + 5.0f + ph * (waveR.getWidth() - 10.0f);
        g.setColour(juce::Colours::white.withAlpha(0.95f));
        g.fillRect(sx - 1.0f, waveR.getY() + 2.0f, 2.0f, waveR.getHeight() - 4.0f);
    }

    const auto smpMeterR = juce::Rectangle<float>(waveR.getRight() + 8.0f, waveR.getY() + 2.0f, 12.0f, waveR.getHeight() - 4.0f);
    const float rawPeak = (activeSamplerIdx == 1) ? analyzerRef.getChaosBPeak() : analyzerRef.getChaosPeak();
    drawChannelPillMeter(g, smpMeterR, std::clamp(rawPeak * 1.35f, 0.0f, 1.0f), 8, magCol, true);

    // 2. 4-Track x 16-Step Sample Sequencer Grid (P1..P4, swipe-to-paint, synced to master clock!)
    {
        const float gridTop = oled.getY() + 110.0f;
        const float lblX    = oled.getX() + 14.0f;
        const float lblW    = 80.0f;
        const float gridX   = lblX + lblW + 4.0f;
        const float gridW   = oled.getRight() - 14.0f - gridX;
        const float cellW   = gridW / 16.0f;
        const float rowH    = 26.0f;
        const float rowGap  = 3.0f;

        const bool isPlayClock = sequencer.isPlaying.load(std::memory_order_relaxed);
        const int curStep = isPlayClock ? (bus.getLastStep() & 15) : -1;

        // Step numbers 1..16
        g.setFont(SpaceArt::monoFont(7.0f, true));
        for (int s = 0; s < 16; ++s)
        {
            const float sx = gridX + static_cast<float>(s) * cellW;
            const bool isBeat = (s % 4 == 0);
            g.setColour(s == curStep ? juce::Colours::white
                                     : (isBeat ? magCol.withAlpha(0.85f) : SpaceColours::txtDim()));
            g.drawText(juce::String(s + 1), static_cast<int>(sx), static_cast<int>(gridTop),
                       static_cast<int>(cellW), 11, juce::Justification::centred);
        }

        const juce::Colour padCols[4] = { magCol, cyanCol, yellowCol, greenCol };

        for (int p = 0; p < ChaosSampleBus::NUM_PADS; ++p)
        {
            const auto& pad   = bus.pads[static_cast<size_t>(p)];
            const bool isSel  = (p == selPad);
            const bool isPlay = pad.playing.load(std::memory_order_relaxed);
            const bool isMute = pad.muted.load(std::memory_order_relaxed);
            const bool isLoop = pad.loopEnabled.load(std::memory_order_relaxed);
            const bool isRev  = pad.reverse.load(std::memory_order_relaxed);
            const uint16_t pat = bus.getPadPattern(p);
            const auto pCol   = padCols[p];
            const float ry    = gridTop + 13.0f + static_cast<float>(p) * (rowH + rowGap);

            // Pad row selector label (Left-click: select + audition | Right-click: Load WAV / Bank / LP / RV / Mute / Euc / Clear)
            const auto lr = juce::Rectangle<float>(lblX, ry, lblW, rowH);
            g.setColour(isSel ? pCol.withAlpha(0.22f) : SpaceColours::oledBg());
            g.fillRoundedRectangle(lr, 3.0f);
            g.setColour(isSel ? pCol.withAlpha(0.88f) : pCol.withAlpha(0.28f));
            g.drawRoundedRectangle(lr, 3.0f, isSel ? 1.1f : 0.7f);

            g.setFont(SpaceArt::monoFont(7.6f, true));
            g.setColour(isMute ? SpaceColours::txtDim() : (isSel ? juce::Colours::white : pCol));
            g.drawText("P" + juce::String(p + 1), static_cast<int>(lr.getX() + 4), static_cast<int>(lr.getY() + 2),
                       16, 12, juce::Justification::centredLeft);

            g.setFont(SpaceArt::monoFont(6.6f, true));
            g.setColour(isMute ? SpaceColours::txtDim().withAlpha(0.55f) : SpaceColours::txtMid());
            g.drawText(bus.getPadDisplayName(p).substring(0, 8),
                       static_cast<int>(lr.getX() + 20), static_cast<int>(lr.getY() + 2),
                       static_cast<int>(lr.getWidth() - 30), 12, juce::Justification::centredLeft);

            // Micro status flags bottom of label (M / LP / RV)
            juce::String flags;
            if (isMute) flags += "M ";
            if (isLoop) flags += "LP ";
            if (isRev)  flags += "RV";
            if (flags.isNotEmpty())
            {
                g.setFont(SpaceArt::monoFont(6.0f, true));
                g.setColour(isMute ? SpaceColours::neonRed : yellowCol);
                g.drawText(flags.trim(), static_cast<int>(lr.getX() + 4), static_cast<int>(lr.getBottom() - 10),
                           static_cast<int>(lr.getWidth() - 14), 9, juce::Justification::centredLeft);
            }

            // Live trigger LED
            g.setColour(isPlay ? greenCol : SpaceColours::txtDim().withAlpha(0.25f));
            g.fillEllipse(lr.getRight() - 9.0f, lr.getCentreY() - 2.5f, 5.0f, 5.0f);

            // 16 step cells
            for (int s = 0; s < 16; ++s)
            {
                const bool on = ((pat >> s) & 1u) != 0u;
                const bool isHead = (s == curStep);
                const auto cr = juce::Rectangle<float>(gridX + static_cast<float>(s) * cellW + 1.0f,
                                                       ry + 1.0f, cellW - 2.0f, rowH - 2.0f);
                const float muteDim = isMute ? 0.28f : 1.0f;

                if (on)
                {
                    g.setColour(pCol.withAlpha((isHead ? 0.96f : 0.72f) * muteDim));
                    g.fillRoundedRectangle(cr, 2.5f);
                }
                else
                {
                    const bool beatBg = ((s / 4) & 1) == 0;
                    g.setColour(isHead ? juce::Colours::white.withAlpha(0.14f)
                                       : (beatBg ? SpaceColours::keyOffBg() : SpaceColours::oledBg()));
                    g.fillRoundedRectangle(cr, 2.5f);
                }
                g.setColour(isHead ? juce::Colours::white.withAlpha(0.85f)
                                   : (on ? pCol.withAlpha(0.95f * muteDim) : SpaceColours::borderSubtle()));
                g.drawRoundedRectangle(cr, 2.5f, isHead ? 1.1f : 0.6f);
            }
        }
    }

    g.setFont(SpaceArt::monoFont(7.5f, false));
    g.setColour(SpaceColours::txtDim());
    g.drawText("SWIPE STEPS TO PAINT  |  R-CLICK P1-P4: WAV / BANK / EUC / LOOP / REV / CLEAR",
               static_cast<int>(oled.getX() + 10), static_cast<int>(oled.getBottom() - 20),
               static_cast<int>(oled.getWidth() - 20), 13, juce::Justification::centred);
}

void StepGrid::paintScopeScreen(juce::Graphics& g, juce::Rectangle<float> oled)
{
    const auto greenCol = SpaceColours::themed(SpaceColours::neonGreen);
    const auto amberCol = SpaceColours::themed(SpaceColours::neonOrange);
    const auto yellowCol = SpaceColours::themed(SpaceColours::neonYellow);
    const int animFrame = visualState.kickCount.load(std::memory_order_relaxed) & 1;

    // Clean studio-instrument header: OSCILLOSCOPE | short-term loudness and PSR | true peak.
    // PSR (peak to short-term loudness ratio) = true peak of the last 3 s minus LUFS-S.
    const float tpDb = analyzerRef.getTruePeakMaxDb();
    const float lufs = analyzerRef.getShortTermLufs();
    const float lufsM = analyzerRef.getMomentaryLufs();
    const juce::String dbStr = (tpDb > -66.0f)
        ? ("TP " + juce::String(tpDb, 1) + " dBTP")
        : "TP -inf dBTP";
    const juce::String drStr = (lufs > -55.0f)
        ? ("S " + juce::String(lufs, 1) + "  M " + juce::String(lufsM, 1) + "  PSR " + juce::String(analyzerRef.getPsrDb(), 1))
        : "S -inf  M -inf  PSR --";

    g.setFont(SpaceArt::monoFont(8.0f, true));
    g.setColour(greenCol.withAlpha(0.75f));
    g.drawText(analyzerRef.hasKickScope() ? "KICK SCOPE 32ms" : "OSCILLOSCOPE",
               static_cast<int>(oled.getX() + 12), static_cast<int>(oled.getY() + 8), 106, 14, juce::Justification::centredLeft);
    g.setColour(SpaceColours::themed(SpaceColours::neonCyan).withAlpha(0.88f));
    g.drawText(drStr, static_cast<int>(oled.getX() + 118), static_cast<int>(oled.getY() + 8), 162, 14, juce::Justification::centred);
    g.setColour(tpDb > -0.72f ? SpaceColours::neonRed : SpaceColours::txtMid());
    g.drawText(dbStr, static_cast<int>(oled.getRight() - 102), static_cast<int>(oled.getY() + 8), 90, 14, juce::Justification::centredRight);

    const auto scopeR = juce::Rectangle<float>(oled.getX() + 12.0f, oled.getY() + 26.0f, oled.getWidth() - 24.0f, 130.0f);
    // Whisper-subtle Tektronix graticule (7% grid so the phosphor trace pops with maximum contrast #27!)
    g.setColour(greenCol.withAlpha(0.07f));
    for (int gx = 1; gx < 10; ++gx)
        g.drawVerticalLine(static_cast<int>(scopeR.getX() + scopeR.getWidth() * (static_cast<float>(gx) / 10.0f)), scopeR.getY(), scopeR.getBottom());
    for (int gy = 1; gy < 6; ++gy)
        g.drawHorizontalLine(static_cast<int>(scopeR.getY() + scopeR.getHeight() * (static_cast<float>(gy) / 6.0f)), scopeR.getX(), scopeR.getRight());
    g.setColour(greenCol.withAlpha(0.12f));
    g.drawRect(scopeR, 0.7f);
    g.drawHorizontalLine(static_cast<int>(scopeR.getCentreY()), scopeR.getX(), scopeR.getRight());

    const int liveHead = analyzerRef.getScopeHead();
    const bool useKickScope = analyzerRef.hasKickScope();
    const float midY = scopeR.getCentreY();
    const float amp  = scopeR.getHeight() * 0.44f;
    for (int age = SCOPE_HIST - 1; age >= 0; --age)
    {
        const int hi = (scopeHistWrite - 1 - age + SCOPE_HIST) % SCOPE_HIST;
        const auto& frame = scopeHistory[static_cast<size_t>(hi)];
        juce::Path p;
        for (int i = 0; i < OutputAnalyzer::SCOPE_SIZE; ++i)
        {
            const float sample = (age == 0)
                ? (useKickScope ? analyzerRef.getKickScopeSample(i) : analyzerRef.getScopeSample(liveHead + i))
                : frame[static_cast<size_t>(i)];
            const float px = scopeR.getX() + 3.0f + (static_cast<float>(i) / static_cast<float>(OutputAnalyzer::SCOPE_SIZE - 1)) * (scopeR.getWidth() - 6.0f);
            const float py = midY - std::clamp(sample, -1.0f, 1.0f) * amp;
            if (i == 0) p.startNewSubPath(px, py);
            else        p.lineTo(px, py);
        }
        const float a = (age == 0) ? 0.96f : (0.16f * static_cast<float>(SCOPE_HIST - age));
        g.setColour((age == 0 ? greenCol : amberCol).withAlpha(a));
        g.strokePath(p, juce::PathStrokeType(age == 0 ? 1.8f : 1.0f));
    }

    // Phase Correlation Bar (-1 .. 0 .. +1 with explicit scale ticks & red/amber warning below 0!)
    const auto phR = juce::Rectangle<float>(oled.getX() + 12.0f, scopeR.getBottom() + 8.0f, oled.getWidth() - 24.0f, 22.0f);
    g.setColour(SpaceColours::oledBg());
    g.fillRoundedRectangle(phR, 3.0f);
    g.setColour(greenCol.withAlpha(0.18f));
    g.drawRoundedRectangle(phR, 3.0f, 0.7f);
    {
        const float corr = analyzerRef.getPhaseCorr(); // -1..+1
        const float trackX = phR.getX() + 64.0f;
        const float trackW = std::max(80.0f, phR.getWidth() - 210.0f);
        const float midX = trackX + trackW * 0.5f;
        const float dotX = std::clamp(trackX + (corr * 0.5f + 0.5f) * trackW, trackX + 4.0f, trackX + trackW - 4.0f);
        g.setFont(SpaceArt::monoFont(7.4f, true));
        g.setColour(SpaceColours::txtMid());
        g.drawText("CORR", static_cast<int>(phR.getX() + 6), static_cast<int>(phR.getY() + 4), 40, 14, juce::Justification::centredLeft);

        // Scale labels & ticks: -1, 0 (pronounced center tick), +1
        g.setFont(SpaceArt::monoFont(6.5f, true));
        g.setColour(SpaceColours::neonRed.withAlpha(0.75f));
        g.drawText("-1", static_cast<int>(trackX - 18), static_cast<int>(phR.getY() + 4), 15, 14, juce::Justification::centredRight);
        g.setColour(greenCol.withAlpha(0.80f));
        g.drawText("+1", static_cast<int>(trackX + trackW + 3), static_cast<int>(phR.getY() + 4), 18, 14, juce::Justification::centredLeft);

        // Track rail + pronounced center 0 tick
        g.setColour(juce::Colours::white.withAlpha(0.08f));
        g.drawHorizontalLine(static_cast<int>(phR.getCentreY()), trackX, trackX + trackW);
        g.setColour(juce::Colours::white.withAlpha(0.42f));
        g.drawVerticalLine(static_cast<int>(midX), phR.getY() + 3.0f, phR.getBottom() - 3.0f);

        const auto pCol = (corr < 0.0f) ? SpaceColours::neonRed : (corr > 0.65f ? greenCol : amberCol);
        g.setColour(pCol.withAlpha(0.55f));
        g.fillRect(std::min(midX, dotX), phR.getCentreY() - 2.5f, std::abs(dotX - midX), 5.0f);
        g.setColour(pCol);
        g.fillEllipse(dotX - 4.0f, phR.getCentreY() - 4.0f, 8.0f, 8.0f);
        g.setFont(SpaceArt::monoFont(7.2f, true));
        g.setColour(pCol);
        g.drawText(juce::String(corr >= 0.0f ? "+" : "") + juce::String(corr, 2),
                   static_cast<int>(phR.getRight() - 134), static_cast<int>(phR.getY() + 4), 38, 14, juce::Justification::centredRight);
        // Low-End (<120 Hz) Club Sub Phase Correlation badge
        const float lowCorr = analyzerRef.getLowPhaseCorr();
        const auto lCol = (lowCorr < 0.2f) ? SpaceColours::neonRed : (lowCorr > 0.75f ? greenCol : amberCol);
        g.setFont(SpaceArt::monoFont(6.8f, true));
        g.setColour(lCol);
        g.drawText("SUB " + juce::String(lowCorr >= 0.0f ? "+" : "") + juce::String(lowCorr, 2),
                   static_cast<int>(phR.getRight() - 92), static_cast<int>(phR.getY() + 4), 86, 14, juce::Justification::centredRight);
    }

    // Sub / Mid / High Sound-System Balance Bar (60-250 Hz / 500-2k Hz / 4k-8k Hz)
    const auto balR = juce::Rectangle<float>(oled.getX() + 12.0f, phR.getBottom() + 5.0f, oled.getWidth() - 24.0f, 16.0f);
    {
        const float subE  = analyzerRef.getBand(0) + analyzerRef.getBand(1) + analyzerRef.getBand(2);
        const float midE  = analyzerRef.getBand(3) + analyzerRef.getBand(4) + analyzerRef.getBand(5);
        const float highE = analyzerRef.getBand(6) + analyzerRef.getBand(7);
        const float totE  = subE + midE + highE;
        const float fSub  = (totE > 1.0e-5f) ? (subE  / totE) : 0.34f;
        const float fMid  = (totE > 1.0e-5f) ? (midE  / totE) : 0.33f;
        const float fHigh = (totE > 1.0e-5f) ? (highE / totE) : 0.33f;

        g.setColour(SpaceColours::oledBg());
        g.fillRoundedRectangle(balR, 3.0f);
        const float barX = balR.getX() + 4.0f;
        const float barW = balR.getWidth() - 8.0f;
        const float barY = balR.getY() + 2.0f;
        const float barH = balR.getHeight() - 4.0f;
        const float wSub = barW * fSub;
        const float wMid = barW * fMid;
        const float wHi  = std::max(0.0f, barW - wSub - wMid);

        g.setColour(yellowCol.withAlpha(0.32f));
        g.fillRect(barX, barY, wSub, barH);
        g.setColour(greenCol.withAlpha(0.30f));
        g.fillRect(barX + wSub, barY, wMid, barH);
        g.setColour(SpaceColours::themed(SpaceColours::neonCyan).withAlpha(0.30f));
        g.fillRect(barX + wSub + wMid, barY, wHi, barH);

        g.setColour(greenCol.withAlpha(0.16f));
        g.drawRoundedRectangle(balR, 3.0f, 0.7f);
        g.setFont(SpaceArt::monoFont(7.2f, true));
        g.setColour(yellowCol);
        g.drawText("SUB " + juce::String(static_cast<int>(std::round(fSub * 100.0f))) + "%",
                   static_cast<int>(balR.getX() + 8), static_cast<int>(balR.getY()), 90, 16, juce::Justification::centredLeft);
        g.setColour(greenCol);
        g.drawText("MID " + juce::String(static_cast<int>(std::round(fMid * 100.0f))) + "%",
                   balR.toNearestInt(), juce::Justification::centred);
        g.setColour(SpaceColours::themed(SpaceColours::neonCyan));
        g.drawText("HI " + juce::String(static_cast<int>(std::round(fHigh * 100.0f))) + "%",
                   static_cast<int>(balR.getRight() - 98), static_cast<int>(balR.getY()), 90, 16, juce::Justification::centredRight);
    }

    const auto specR = juce::Rectangle<float>(oled.getX() + 12.0f, balR.getBottom() + 5.0f, oled.getWidth() - 24.0f, oled.getBottom() - balR.getBottom() - 14.0f);
    g.setColour(greenCol.withAlpha(0.16f));
    g.drawRect(specR, 0.8f);

    static const char* bandLbls[8] = { "60", "125", "250", "500", "1K", "2K", "4K", "8K" };
    const float colW = (specR.getWidth() - 12.0f) / 8.0f;
    for (int b = 0; b < OutputAnalyzer::NUM_BANDS; ++b)
    {
        const float v = std::clamp(analyzerRef.getBand(b) * 2.2f, 0.05f, 1.0f);
        const float maxH = specR.getHeight() - 34.0f;
        const float bh = v * maxH;
        const float bx = specR.getX() + 6.0f + static_cast<float>(b) * colW;
        const auto col = (b < 3) ? yellowCol : (b < 6 ? greenCol : SpaceColours::themed(SpaceColours::neonCyan));

        SpaceArt::drawLedBar(g, { bx + 4.0f, specR.getBottom() - 16.0f - maxH, colW - 8.0f, maxH }, v, 14, true, false);
        SpaceArt::drawInvader(g, b % 3, animFrame ^ (b & 1),
                              bx + colW * 0.5f - 10.0f, specR.getBottom() - 34.0f - bh, 2, col, 0.16f);

        g.setFont(SpaceArt::monoFont(7.5f, true));
        g.setColour(SpaceColours::txtMid());
        g.drawText(bandLbls[b], static_cast<int>(bx), static_cast<int>(specR.getBottom() - 14), static_cast<int>(colW), 12, juce::Justification::centred);
    }
}

// ── Hit Testing & Mouse Interaction ──────────────────────────────────────────

std::pair<int,int> StepGrid::hitMatrixCell(int x, int y) const
{
    const auto oled = mainScreenRect().toFloat();
    const float lblW = 50.0f;
    const float gx = oled.getX() + lblW;
    const float gy = oled.getY() + 38.0f;
    const float gw = oled.getWidth() - lblW - 10.0f;
    const float gh = oled.getHeight() - 46.0f;
    const float fx = static_cast<float>(x);
    const float fy = static_cast<float>(y);
    if (fx < gx || fx >= gx + gw || fy < gy || fy >= gy + gh)
        return { -1, -1 };
    const int ch = std::clamp(static_cast<int>((fy - gy) / (gh / 8.0f)), 0, NUM_CH - 1);
    const float groupGap = 4.0f;
    const float colW = (gw - 3.0f * groupGap) / 16.0f;
    const float groupW = 4.0f * colW + groupGap;
    const float relX = fx - gx;
    const int grp = std::clamp(static_cast<int>(relX / groupW), 0, 3);
    const int inGrp = std::clamp(static_cast<int>((relX - static_cast<float>(grp) * groupW) / colW), 0, 3);
    return { ch, grp * 4 + inGrp };
}

void StepGrid::recordTapTempo()
{
    if (hostPlayingRef.load(std::memory_order_relaxed))
        return;
    const double nowMs = juce::Time::getMillisecondCounterHiRes();
    if (tapCount > 0 && (nowMs - tapTimesMs[static_cast<size_t>(tapCount - 1)]) > 2000.0)
        tapCount = 0;

    if (tapCount < 4)
    {
        tapTimesMs[static_cast<size_t>(tapCount++)] = nowMs;
    }
    else
    {
        for (int i = 0; i < 3; ++i)
            tapTimesMs[static_cast<size_t>(i)] = tapTimesMs[static_cast<size_t>(i + 1)];
        tapTimesMs[3] = nowMs;
    }

    if (tapCount >= 2)
    {
        double sumMs = 0.0;
        for (int i = 1; i < tapCount; ++i)
            sumMs += (tapTimesMs[static_cast<size_t>(i)] - tapTimesMs[static_cast<size_t>(i - 1)]);
        const double avgMs = sumMs / static_cast<double>(tapCount - 1);
        if (avgMs >= 220.0 && avgMs <= 1600.0)
        {
            const float newBpm = std::clamp(static_cast<float>(60000.0 / avgMs), 40.0f, 240.0f);
            bpmRef.store(newBpm, std::memory_order_relaxed);
            MusicalUnits::hud().text = "TAP TEMPO  " + juce::String(newBpm, 1) + " BPM";
            MusicalUnits::hud().activeParamId.clear();
            MusicalUnits::hud().lastUpdateMs = nowMs;
            repaint();
        }
    }
    else
    {
        MusicalUnits::hud().text = "TAP TEMPO  (TAP AGAIN...)";
        MusicalUnits::hud().activeParamId.clear();
        MusicalUnits::hud().lastUpdateMs = nowMs;
        repaint();
    }
}

void StepGrid::mouseDown(const juce::MouseEvent& e)
{
    // 0. Child-component MouseListener events carry coordinates local to e.eventComponent,
    // NEVER to StepGrid. Handle child popup menus here and return immediately so clicks on
    // LEN / 1S / VOL never fall through into bpmBoxRect() or stripRect(0).
    if (e.eventComponent != this)
    {
        for (int ch = 0; ch < NUM_CH; ++ch)
        {
            if (e.eventComponent == &oneShotButtons[idx(ch)] && e.mods.isPopupMenu())
            {
                showSlotFxMenu(ch);
                return;
            }
            if (e.eventComponent == volFaders[idx(ch)].get() && e.mods.isPopupMenu() && midiLearnRef != nullptr)
            {
                const juce::String volId = ParamId::vol(ch);
                const int mappedCc = midiLearnRef->getMappedCc(volId);
                juce::PopupMenu menu;
                menu.addSectionHeader(juce::String(kChannelTitles[ch]) + " VOL FADER");
                menu.addItem(1, mappedCc >= 0 ? ("MIDI Learn (CC " + juce::String(mappedCc) + ")...") : "MIDI Learn...");
                if (mappedCc >= 0) menu.addItem(2, "Clear MIDI CC " + juce::String(mappedCc));
                juce::Component::SafePointer<StepGrid> safeThis(this);
                menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(volFaders[idx(ch)].get()),
                    [safeThis, volId, ch](int r) {
                        if (safeThis == nullptr || safeThis->midiLearnRef == nullptr) return;
                        if (r == 1)
                        {
                            safeThis->midiLearnRef->toggleLearn(volId);
                            MusicalUnits::hud().text = juce::String(kChannelTitles[ch]) + " VOL  MIDI LEARN — MOVE CC";
                            MusicalUnits::hud().activeParamId = volId;
                            MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
                        }
                        else if (r == 2)
                        {
                            safeThis->midiLearnRef->clearMapping(volId);
                        }
                        safeThis->repaint();
                    });
                return;
            }
        }
        return;
    }

    // 1a. BPM box inside top CRT: Standalone [-] [TAP] [+] or vertical drag (40..240)
    const auto bBox = bpmBoxRect();
    if (bBox.contains(e.x, e.y))
    {
        if (!hostPlayingRef.load(std::memory_order_relaxed) && e.y >= bBox.getBottom() - 18)
        {
            const int relX = e.x - (bBox.getX() + 4);
            const int wAll = bBox.getWidth() - 8;
            if (relX < 24)
            {
                if (bpmNudgePtr != nullptr)
                {
                    bpmNudgePtr->store(-1.5f, std::memory_order_relaxed);
                    bpmNudgeActive = true;
                    repaint();
                }
                return;
            }
            if (relX > wAll - 24)
            {
                if (bpmNudgePtr != nullptr)
                {
                    bpmNudgePtr->store(1.5f, std::memory_order_relaxed);
                    bpmNudgeActive = true;
                    repaint();
                }
                return;
            }
            recordTapTempo();
            return;
        }
        dragMode = DragMode::BpmDrag;
        dragStartY = e.y;
        dragStartBpm = bpmRef.load(std::memory_order_relaxed);
        return;
    }

    // 1b. Top CRT cycle reaches all 7 screens (Seq, Matrix, Mix, Lfo, Sampler, ChaosXy, Scope)
    if (statusCrtRect().contains(e.x, e.y))
    {
        const int next = (static_cast<int>(coreScreen) + 1) % 7;
        setCoreScreen(static_cast<CoreScreen>(next));
        return;
    }

    // 2. Click on any channel strip header (select/audition/Euclidean) OR Face-B Local LFO card!
    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        const auto sr = stripRect(ch);
        const auto hdr = sr.withHeight(30);
        if (hdr.contains(e.x, e.y))
        {
            if (e.mods.isRightButtonDown())
            {
                juce::Component::SafePointer<StepGrid> safeThis(this);
                auto popup = std::make_unique<EuclideanPopup>(
                    sequencer.getPatternLength(ch), sequencer.getPattern(ch),
                    [safeThis, ch](uint64_t pat) {
                        if (safeThis == nullptr) return;
                        safeThis->undoRef.push(safeThis->sequencer);
                        safeThis->sequencer.setPattern(ch, pat);
                        safeThis->repaint();
                    });
                activeCallOut = &juce::CallOutBox::launchAsynchronously(std::move(popup),
                    localAreaToGlobal(hdr.withWidth(140)), nullptr);
                return;
            }
            setSelectedChannel(ch);
            voiceBank.requestTrigger(ch);
            return;
        }
        // Quick Jam 4-Slot Pattern Preset Pill (Click: load | Right-Click: off/clear | Shift+Click: save custom | Alt+Click: vary)
        const auto qr = stripQuickSlotRect(ch);
        if (qr.contains(e.x, e.y))
        {
            const int slotIdx = std::clamp((e.x - qr.getX()) * 4 / std::max(1, qr.getWidth()), 0, 3);
            if (e.mods.isRightButtonDown())
            {
                undoRef.push(sequencer);
                sequencer.clearChannel(ch);
                activeQuickSlot[idx(ch)] = -1;
                MusicalUnits::hud().text = juce::String(kChannelTitles[ch]) + "  QUICK PATTERN OFF";
                MusicalUnits::hud().activeParamId.clear();
                MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
            }
            else if (e.mods.isShiftDown() || e.mods.isCommandDown())
            {
                const auto captured = ChannelPatternPresets::capture(sequencer, ch);
                if (sceneLockPtr != nullptr)
                {
                    const juce::SpinLock::ScopedLockType sl(*sceneLockPtr);
                    quickSlots[idx(ch)][static_cast<size_t>(slotIdx)] = captured;
                }
                else
                {
                    quickSlots[idx(ch)][static_cast<size_t>(slotIdx)] = captured;
                }
                activeQuickSlot[idx(ch)] = slotIdx;
                MusicalUnits::hud().text = juce::String(kChannelTitles[ch]) + "  SAVED SLOT " + juce::String(slotIdx + 1);
                MusicalUnits::hud().activeParamId.clear();
                MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
            }
            else if (e.mods.isAltDown())
            {
                undoRef.push(sequencer);
                sequencer.smartRandomize(ch);
                activeQuickSlot[idx(ch)] = slotIdx;
                MusicalUnits::hud().text = juce::String(kChannelTitles[ch]) + "  VARIED SLOT " + juce::String(slotIdx + 1);
                MusicalUnits::hud().activeParamId.clear();
                MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
            }
            else
            {
                undoRef.push(sequencer);
                ChannelPatternPresets::Slot slotCopy {};
                if (sceneLockPtr != nullptr)
                {
                    const juce::SpinLock::ScopedLockType sl(*sceneLockPtr);
                    slotCopy = quickSlots[idx(ch)][static_cast<size_t>(slotIdx)];
                }
                else
                {
                    slotCopy = quickSlots[idx(ch)][static_cast<size_t>(slotIdx)];
                }
                const char* nm = slotCopy.isCustom ? "CUSTOM" : ChannelPatternPresets::slotTooltip(ch, slotIdx);
                const int qnt = sequencer.quantizeMode.load(std::memory_order_relaxed);
                if (sequencer.isPlaying.load(std::memory_order_relaxed) && qnt > 0)
                {
                    sequencer.queuedQuickSlot[idx(ch)].store(static_cast<int8_t>(slotIdx), std::memory_order_release);
                    const char* qntLbl = (qnt == 1) ? "1/4" : (qnt == 3 ? "1/2B" : "1B");
                    MusicalUnits::hud().text = juce::String(kChannelTitles[ch]) + "  P" + juce::String(slotIdx + 1)
                        + " QUEUED (" + qntLbl + ")";
                }
                else
                {
                    sequencer.queuedQuickSlot[idx(ch)].store(-1, std::memory_order_release);
                    ChannelPatternPresets::apply(slotCopy, sequencer, ch);
                    activeQuickSlot[idx(ch)] = slotIdx;
                    MusicalUnits::hud().text = juce::String(kChannelTitles[ch]) + "  P" + juce::String(slotIdx + 1) + "  " + nm;
                }
                MusicalUnits::hud().activeParamId.clear();
                MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
            }
            setSelectedChannel(ch);
            repaint();
            return;
        }
        if (isFlipped[idx(ch)])
        {
            const auto lr = stripFlipLfoRect(ch);
            const float fx = static_cast<float>(e.x), fy = static_cast<float>(e.y);
            if (lr.contains(fx, fy))
            {
                auto& lc = lfoBankRef.channels[idx(ch)];
                const float relY = fy - lr.getY();
                const float relX = fx - lr.getX();
                if (relY < 20.0f)
                    lc.targetIdx.store((lc.targetIdx.load(std::memory_order_relaxed) + 1) & 1, std::memory_order_relaxed);
                else if (relY < 46.0f)
                {
                    if (relX < lr.getWidth() * 0.5f)
                        lc.rateIdx.store((lc.rateIdx.load(std::memory_order_relaxed) + 1) % BeatLfoBank::NUM_RATES, std::memory_order_relaxed);
                    else
                        lc.waveIdx.store((lc.waveIdx.load(std::memory_order_relaxed) + 1) % BeatLfoBank::NUM_WAVES, std::memory_order_relaxed);
                }
                else
                {
                    const float norm = std::clamp((relX - 6.0f) / std::max(1.0f, lr.getWidth() - 12.0f), 0.0f, 1.0f);
                    lc.depth.store(norm * 0.50f, std::memory_order_relaxed);
                    lc.enabled.store(true, std::memory_order_relaxed);
                }
                repaint();
                return;
            }
        }
    }

    // 3. Main Screen interaction
    const auto oled = mainScreenRect().toFloat();
    if (!mainScreenRect().contains(e.x, e.y))
        return;

    const float ex = static_cast<float>(e.x);
    const float ey = static_cast<float>(e.y);
    const int ch = selectedChannel;
    const int pageOff = viewPage[idx(ch)] * VISIBLE_STEPS;
    const int patLen = sequencer.getPatternLength(ch);

    if (coreScreen == CoreScreen::Seq)
    {
        if (ey >= oled.getY() + 4.0f && ey <= oled.getY() + 30.0f)
        {
            if (ex < oled.getCentreX()) setSelectedChannel((ch + NUM_CH - 1) % NUM_CH);
            else                        setSelectedChannel((ch + 1) % NUM_CH);
            return;
        }

        const float labelW = 42.0f;
        const float gridX  = oled.getX() + labelW;
        const float gridW  = oled.getWidth() - labelW - 10.0f;
        const float colW   = gridW / 16.0f;
        if (ex < gridX || ex >= gridX + gridW) return;

        const int visStep = std::clamp(static_cast<int>((ex - gridX) / colW), 0, 15);
        const int absStep = pageOff + visStep;
        if (absStep >= patLen) return;

        const bool isBass = (ch >= 6);
        const float velY  = oled.getY() + 46.0f;
        const float velH  = 114.0f;
        const float midY  = velY + velH + 10.0f;
        const float probY = midY + 66.0f;

        undoRef.push(sequencer);
        if (ey >= velY && ey <= velY + velH)
        {
            if (e.mods.isRightButtonDown() || e.mods.isAltDown())
            {
                sequencer.toggleFxLock(ch, absStep);
                const bool locked = sequencer.getFxLock(ch, absStep);
                MusicalUnits::hud().text = juce::String(kChannelTitles[ch]) + "  STEP "
                    + juce::String(absStep + 1) + (locked ? "  1S FX LOCK ON" : "  1S FX LOCK OFF");
                MusicalUnits::hud().activeParamId.clear();
                MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
                repaint();
                return;
            }
            const bool newState = !sequencer.getStep(ch, absStep);
            sequencer.setStep(ch, absStep, newState);
            dragMode = DragMode::Velocity;
            dragCh = ch; dragStep = absStep; dragStartX = e.x; dragStartY = e.y;
            dragStepInitiallyOn = newState;
            dragStartVal = sequencer.getVelocity(ch, absStep);
            repaint();
        }
        else if (isBass && ey >= midY && ey < midY + 20.0f)
        {
            dragMode = DragMode::BassNote;
            dragCh = ch; dragStep = absStep; dragStartY = e.y;
            dragStartVal = sequencer.getBassNoteOffset(ch - 6, absStep);
        }
        else if (isBass && ey >= midY + 20.0f && ey < midY + 39.0f)
        {
            sequencer.toggleBassSlide(ch - 6, absStep);
            repaint();
        }
        else if (isBass && ey >= midY + 39.0f && ey < midY + 58.0f)
        {
            sequencer.toggleBassAccent(ch - 6, absStep);
            repaint();
        }
        else if (!isBass && ey >= midY && ey < probY)
        {
            dragMode = DragMode::MicroTiming;
            dragCh = ch; dragStep = absStep; dragStartY = e.y;
            dragStartVal = sequencer.getMicroTiming(ch, absStep);
        }
        else if (ey >= probY && ey <= oled.getBottom() - 36.0f)
        {
            const float norm = std::clamp((oled.getBottom() - 36.0f - ey) / std::max(1.0f, oled.getBottom() - 36.0f - probY), 0.0f, 1.0f);
            sequencer.setProbability(ch, absStep, static_cast<uint8_t>(std::round(norm * 100.0f)));
            dragMode = DragMode::Probability;
            dragCh = ch; dragStep = absStep; dragStartY = e.y;
            repaint();
        }
    }
    else if (coreScreen == CoreScreen::Matrix)
    {
        const float gy = oled.getY() + 38.0f;
        const float gh = oled.getHeight() - 46.0f;
        if (ex >= oled.getX() && ex < oled.getX() + 50.0f && ey >= gy && ey < gy + gh)
        {
            const int rowCh = std::clamp(static_cast<int>((ey - gy) / (gh / 8.0f)), 0, NUM_CH - 1);
            setSelectedChannel(rowCh);
            voiceBank.requestTrigger(rowCh);
            return;
        }
        const auto [mCh, mStep] = hitMatrixCell(e.x, e.y);
        if (mCh >= 0 && mStep >= 0)
        {
            const int absStep = viewPage[idx(mCh)] * VISIBLE_STEPS + mStep;
            if (absStep < sequencer.getPatternLength(mCh))
            {
                undoRef.push(sequencer);
                const bool newState = !sequencer.getStep(mCh, absStep);
                sequencer.setStep(mCh, absStep, newState);
                dragMode = newState ? DragMode::PaintOn : DragMode::PaintOff;
                dragCh = mCh; dragStep = absStep;
                setSelectedChannel(mCh);
                repaint();
            }
        }
    }
    else if (coreScreen == CoreScreen::Lfo)
    {
        const float rowStartY = oled.getY() + 46.0f;
        const float rowH = (oled.getBottom() - 26.0f - rowStartY) / 8.0f;
        if (ey >= rowStartY && ey < rowStartY + rowH * 8.0f)
        {
            const int rowCh = std::clamp(static_cast<int>((ey - rowStartY) / rowH), 0, NUM_CH - 1);
            auto& lc = lfoBankRef.channels[idx(rowCh)];
            const float rx = ex - oled.getX();
            if (rx >= 60.0f && rx < 94.0f)
                lc.enabled.store(!lc.enabled.load(std::memory_order_relaxed), std::memory_order_relaxed);
            else if (rx >= 96.0f && rx < 158.0f)
                lc.targetIdx.store((lc.targetIdx.load(std::memory_order_relaxed) + 1) & 1, std::memory_order_relaxed);
            else if (rx >= 160.0f && rx < 210.0f)
                lc.rateIdx.store((lc.rateIdx.load(std::memory_order_relaxed) + 1) % BeatLfoBank::NUM_RATES, std::memory_order_relaxed);
            else if (rx >= 212.0f && rx < 256.0f)
                lc.waveIdx.store((lc.waveIdx.load(std::memory_order_relaxed) + 1) % BeatLfoBank::NUM_WAVES, std::memory_order_relaxed);
            else if (rx >= 260.0f && rx <= 336.0f)
            {
                const float norm = std::clamp((rx - 260.0f) / 74.0f, 0.0f, 1.0f);
                lc.depth.store(norm * 0.50f, std::memory_order_relaxed);
                lc.enabled.store(true, std::memory_order_relaxed);
            }
            setSelectedChannel(rowCh);
            repaint();
        }
    }
    else if (coreScreen == CoreScreen::Sampler)
    {
        auto& bus = activeChaosBus();
        // 1. Click-to-Slice anywhere on the compact 48px OLED waveform (Click: Start | Shift+Click: End trim)
        const auto waveR = juce::Rectangle<float>(oled.getX() + 14.0f, oled.getY() + 56.0f, oled.getWidth() - 48.0f, 48.0f);
        if (waveR.contains(ex, ey))
        {
            const float normX = std::clamp((ex - (waveR.getX() + 5.0f)) / std::max(1.0f, waveR.getWidth() - 10.0f), 0.0f, 0.98f);
            const int selPad = std::clamp(bus.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1);
            auto& pad = bus.pads[static_cast<size_t>(selPad)];
            if (e.mods.isShiftDown())
            {
                const float curStart = pad.sliceStart.load(std::memory_order_relaxed);
                pad.sliceEnd.store(std::clamp(normX, curStart + 0.04f, 1.0f), std::memory_order_release);
            }
            else
            {
                const float newStart = std::min(normX, 0.94f);
                pad.sliceStart.store(newStart, std::memory_order_release);
                if (pad.sliceEnd.load(std::memory_order_relaxed) < newStart + 0.04f)
                    pad.sliceEnd.store(std::min(1.0f, newStart + 0.04f), std::memory_order_release);
                bus.sliceStartNorm.store(newStart, std::memory_order_relaxed);
            }
            bus.triggerPad(selPad);
            repaint();
            return;
        }

        // 2. 4x16 Sample Sequencer Grid (Left label: select/audition/menu | Right 16 cells: swipe-to-paint!)
        const float gridTop = oled.getY() + 110.0f;
        const float lblX    = oled.getX() + 14.0f;
        const float lblW    = 80.0f;
        const float gridX   = lblX + lblW + 4.0f;
        const float gridW   = oled.getRight() - 14.0f - gridX;
        const float cellW   = gridW / 16.0f;
        const float rowH    = 26.0f;
        const float rowGap  = 3.0f;

        for (int p = 0; p < ChaosSampleBus::NUM_PADS; ++p)
        {
            const float ry = gridTop + 13.0f + static_cast<float>(p) * (rowH + rowGap);
            const auto lr  = juce::Rectangle<float>(lblX, ry, lblW, rowH);
            const auto gr  = juce::Rectangle<float>(gridX, ry, gridW, rowH);

            if (lr.contains(ex, ey))
            {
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
                    menu.addItem(110, "Euclidean 4/16");
                    menu.addItem(111, "Euclidean 5/16");
                    menu.addItem(112, "Euclidean 8/16");
                    menu.addItem(113, "Clear Pad Pattern");
                    menu.addSeparator();
                    juce::PopupMenu bankSub;
                    const int curB = pad.bankIdx.load(std::memory_order_relaxed);
                    for (int b = 0; b < ChaosSampleBus::NUM_FACTORY_BANKS; ++b)
                        bankSub.addItem(200 + b, ChaosSampleBus::bankName(b), true, curB == b);
                    menu.addSubMenu("Factory Sample", bankSub);

                    juce::Component::SafePointer<StepGrid> safeThis(this);
                    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea(localAreaToGlobal(lr.toNearestInt())),
                        [safeThis, p](int r) {
                            if (safeThis == nullptr || r <= 0) return;
                            auto& bRef = safeThis->activeChaosBus();
                            if (r == 100 && safeThis->onRequestPadLoadWav) safeThis->onRequestPadLoadWav(p);
                            else if (r == 101) bRef.clearPadCustomFile(p, p % ChaosSampleBus::NUM_FACTORY_BANKS);
                            else if (r == 104) bRef.togglePadLoop(p);
                            else if (r == 105) bRef.togglePadReverse(p);
                            else if (r == 106) bRef.pads[static_cast<size_t>(p)].muted.store(
                                !bRef.pads[static_cast<size_t>(p)].muted.load(std::memory_order_relaxed), std::memory_order_release);
                            else if (r == 110) bRef.applyEuclideanToPad(p, 4, 0);
                            else if (r == 111) bRef.applyEuclideanToPad(p, 5, 0);
                            else if (r == 112) bRef.applyEuclideanToPad(p, 8, 0);
                            else if (r == 113) bRef.clearPadPattern(p);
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
                            safeThis->repaint();
                        });
                    repaint();
                    return;
                }

                // Left-click on pad label: select + immediate audition
                bus.triggerPad(p);
                MusicalUnits::hud().text = juce::String(activeSamplerIdx == 1 ? "SMP B  P" : "SMP A  P")
                    + juce::String(p + 1) + "  " + bus.getPadDisplayName(p);
                MusicalUnits::hud().activeParamId.clear();
                MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
                repaint();
                return;
            }

            if (gr.contains(ex, ey))
            {
                const int step = std::clamp(static_cast<int>((ex - gridX) / std::max(1.0f, cellW)), 0, 15);
                bus.selectedPad.store(p, std::memory_order_release);
                bus.syncPreviewFromPad(p);
                const bool nextState = !bus.getPadStep(p, step);
                bus.setPadStep(p, step, nextState);
                dragMode = nextState ? DragMode::SmplPaintOn : DragMode::SmplPaintOff;
                dragCh   = p;
                dragStep = step;
                repaint();
                return;
            }
        }
    }
    else if (coreScreen == CoreScreen::ChaosXy)
    {
        const auto padR = oled.reduced(14.0f, 0.0f).withTop(oled.getY() + 58.0f).withBottom(oled.getBottom() - 12.0f);
        if (padR.contains(ex, ey))
        {
            xyDragging = true;
            const float nx = std::clamp((ex - (padR.getX() + 8.0f)) / std::max(1.0f, padR.getWidth() - 16.0f), 0.0f, 1.0f);
            const float ny = std::clamp(1.0f - (ey - (padR.getY() + 8.0f)) / std::max(1.0f, padR.getHeight() - 16.0f), 0.0f, 1.0f);
            chaosillatorRef.padX.store(nx, std::memory_order_relaxed);
            chaosillatorRef.padY.store(ny, std::memory_order_relaxed);
            chaosillatorRef.engaged.store(true, std::memory_order_relaxed);
            if (auto* px = apvtsRef.getParameter(ParamId::XY_X)) px->setValueNotifyingHost(nx);
            if (auto* py = apvtsRef.getParameter(ParamId::XY_Y)) py->setValueNotifyingHost(ny);
            repaint();
        }
    }
    else if (coreScreen == CoreScreen::Scope)
    {
        setCoreScreen(CoreScreen::Seq);
    }
}

void StepGrid::mouseDrag(const juce::MouseEvent& e)
{
    if (xyDragging && coreScreen == CoreScreen::ChaosXy)
    {
        const auto padR = mainScreenRect().toFloat().reduced(14.0f, 0.0f).withTop(mainScreenRect().toFloat().getY() + 58.0f).withBottom(mainScreenRect().toFloat().getBottom() - 12.0f);
        const float nx = std::clamp((static_cast<float>(e.x) - (padR.getX() + 8.0f)) / std::max(1.0f, padR.getWidth() - 16.0f), 0.0f, 1.0f);
        const float ny = std::clamp(1.0f - (static_cast<float>(e.y) - (padR.getY() + 8.0f)) / std::max(1.0f, padR.getHeight() - 16.0f), 0.0f, 1.0f);
        chaosillatorRef.padX.store(nx, std::memory_order_relaxed);
        chaosillatorRef.padY.store(ny, std::memory_order_relaxed);
        if (auto* px = apvtsRef.getParameter(ParamId::XY_X)) px->setValueNotifyingHost(nx);
        if (auto* py = apvtsRef.getParameter(ParamId::XY_Y)) py->setValueNotifyingHost(ny);
        repaint();
        return;
    }

    if (dragMode == DragMode::BpmDrag)
    {
        const float delta = static_cast<float>(dragStartY - e.y) * (e.mods.isShiftDown() ? 0.25f : 0.5f);
        const float newBpm = std::clamp(std::round(dragStartBpm + delta), 40.0f, 240.0f);
        bpmRef.store(newBpm, std::memory_order_relaxed);
        repaint();
        return;
    }

    if (dragMode == DragMode::None || dragCh < 0) return;

    // Horizontal swipe-to-paint across 16 steps in SEQ mode!
    if (coreScreen == CoreScreen::Seq && (dragMode == DragMode::Velocity || dragMode == DragMode::Probability || dragMode == DragMode::MicroTiming))
    {
        if (dragMode == DragMode::Velocity && !dragStepInitiallyOn
            && std::abs(e.y - dragStartY) < 3 && std::abs(e.x - dragStartX) < 3)
            return;

        const auto oled = mainScreenRect().toFloat();
        const float gridX = oled.getX() + 42.0f;
        const float gridW = oled.getWidth() - 52.0f;
        const float colW  = gridW / 16.0f;
        const float ex = std::clamp(static_cast<float>(e.x), gridX, gridX + gridW - 1.0f);
        const float ey = static_cast<float>(e.y);
        {
            const int visStep = std::clamp(static_cast<int>((ex - gridX) / colW), 0, 15);
            const int absStep = viewPage[idx(dragCh)] * VISIBLE_STEPS + visStep;
            if (absStep < sequencer.getPatternLength(dragCh))
            {
                if (dragMode == DragMode::Velocity)
                {
                    dragStepInitiallyOn = true;
                    const float velY = oled.getY() + 46.0f;
                    const float velH = 114.0f;
                    const float norm = std::clamp((velY + velH - ey) / velH, 0.05f, 1.0f);
                    sequencer.setStep(dragCh, absStep, true);
                    sequencer.setVelocity(dragCh, absStep, static_cast<uint8_t>(std::round(norm * 127.0f)));
                    repaint();
                    return;
                }
                if (dragMode == DragMode::Probability)
                {
                    const float probY = oled.getY() + 236.0f;
                    const float norm = std::clamp((oled.getBottom() - 36.0f - ey) / std::max(1.0f, oled.getBottom() - 36.0f - probY), 0.0f, 1.0f);
                    sequencer.setProbability(dragCh, absStep, static_cast<uint8_t>(std::round(norm * 100.0f)));
                    repaint();
                    return;
                }
                if (dragMode == DragMode::MicroTiming)
                {
                    const float centerY = oled.getY() + 196.0f;
                    const float norm = std::clamp((centerY - ey) / 20.0f, -1.0f, 1.0f);
                    sequencer.setMicroTiming(dragCh, absStep, static_cast<int8_t>(std::round(norm * 50.0f)));
                    repaint();
                    return;
                }
            }
        }
    }

    if (dragMode == DragMode::Velocity && dragStep >= 0)
    {
        const int delta = (dragStartY - e.y) * 2;
        const int v = std::clamp(dragStartVal + delta, 1, 127);
        sequencer.setStep(dragCh, dragStep, true);
        sequencer.setVelocity(dragCh, dragStep, static_cast<uint8_t>(v));
        repaint();
        return;
    }
    if (dragMode == DragMode::BassNote && dragCh >= 6 && dragStep >= 0)
    {
        const int delta = (dragStartY - e.y) / 6;
        sequencer.setBassNoteOffset(dragCh - 6, dragStep, static_cast<int8_t>(std::clamp(dragStartVal + delta, -24, 24)));
        repaint();
        return;
    }
    if (dragMode == DragMode::MicroTiming && dragStep >= 0)
    {
        const int delta = (dragStartY - e.y) * 2;
        sequencer.setMicroTiming(dragCh, dragStep, static_cast<int8_t>(std::clamp(dragStartVal + delta, -50, 50)));
        repaint();
        return;
    }
    if (dragMode == DragMode::Probability && dragStep >= 0)
    {
        const auto oled = mainScreenRect().toFloat();
        const float probY = oled.getY() + 236.0f;
        const float norm = std::clamp((oled.getBottom() - 36.0f - static_cast<float>(e.y)) / std::max(1.0f, oled.getBottom() - 36.0f - probY), 0.0f, 1.0f);
        sequencer.setProbability(dragCh, dragStep, static_cast<uint8_t>(std::round(norm * 100.0f)));
        repaint();
        return;
    }
    if ((dragMode == DragMode::SmplPaintOn || dragMode == DragMode::SmplPaintOff) && coreScreen == CoreScreen::Sampler && dragCh >= 0)
    {
        const auto oled = mainScreenRect().toFloat();
        const float gridX = oled.getX() + 98.0f;
        const float gridW = oled.getRight() - 14.0f - gridX;
        const float cellW = gridW / 16.0f;
        const int step = std::clamp(static_cast<int>((static_cast<float>(e.x) - gridX) / std::max(1.0f, cellW)), 0, 15);
        activeChaosBus().setPadStep(dragCh, step, dragMode == DragMode::SmplPaintOn);
        repaint();
        return;
    }
    if ((dragMode == DragMode::PaintOn || dragMode == DragMode::PaintOff) && coreScreen == CoreScreen::Matrix)
    {
        const bool targetState = (dragMode == DragMode::PaintOn);
        const auto [mCh, mStep] = hitMatrixCell(e.x, e.y);
        if (mCh == dragCh && mStep >= 0)
        {
            const int absStep = viewPage[idx(mCh)] * VISIBLE_STEPS + mStep;
            if (absStep < sequencer.getPatternLength(mCh))
            {
                sequencer.setStep(mCh, absStep, targetState);
                repaint();
            }
        }
    }
}

void StepGrid::mouseUp(const juce::MouseEvent&)
{
    if (bpmNudgeActive)
    {
        bpmNudgeActive = false;
        if (bpmNudgePtr != nullptr)
            bpmNudgePtr->store(0.0f, std::memory_order_relaxed);
        repaint();
    }
    if (xyDragging)
    {
        xyDragging = false;
        chaosillatorRef.engaged.store(false, std::memory_order_relaxed);
        repaint();
    }
    dragMode = DragMode::None;
    dragCh = -1;
    dragStep = -1;
}

void StepGrid::mouseMove(const juce::MouseEvent&) {}
void StepGrid::mouseDoubleClick(const juce::MouseEvent& e)
{
    const auto bBox = bpmBoxRect();
    if (bBox.contains(e.x, e.y))
    {
        // Do not hijack fast Tap Tempo / Nudge clicks (>= 120 BPM) as a reset-to-155 double-click
        if (!hostPlayingRef.load(std::memory_order_relaxed) && e.y >= bBox.getBottom() - 18)
            return;
        bpmRef.store(155.0f, std::memory_order_relaxed);
        repaint();
    }
}

void StepGrid::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (std::abs(wheel.deltaY) < 1.0e-5f) return;
    const int dir = (wheel.deltaY > 0.0f) ? 1 : -1;

    if (bpmBoxRect().contains(e.x, e.y))
    {
        const float step = e.mods.isShiftDown() ? 5.0f : 1.0f;
        const float cur = bpmRef.load(std::memory_order_relaxed);
        bpmRef.store(std::clamp(std::round(cur + static_cast<float>(dir) * step), 40.0f, 240.0f), std::memory_order_relaxed);
        repaint();
        return;
    }

    // Mouse wheel on any channel's LEN button adjusts pattern length +/-1 step directly
    for (int ch = 0; ch < NUM_CH; ++ch)
    {
        if (e.eventComponent == &lenButtons[idx(ch)])
        {
            const int cur = sequencer.getPatternLength(ch);
            const int next = std::clamp(cur + dir, 1, Sequencer::MAX_STEPS);
            if (next != cur)
            {
                undoRef.push(sequencer);
                sequencer.expandPatternLength(ch, next);
                const int maxPage = std::max(0, (next - 1) / VISIBLE_STEPS);
                viewPage[idx(ch)] = std::min(viewPage[idx(ch)], maxPage);
                updateLenButton(ch);
                updateCoreButtons();
                repaint();
            }
            return;
        }
    }

    if (coreScreen == CoreScreen::Sampler && mainScreenRect().contains(e.x, e.y))
    {
        // Match exact 4-row Sampler sequencer geometry (Wheel: Vol | Shift+Wheel: Pitch | Alt+Wheel: Pan)
        const auto oled = mainScreenRect().toFloat();
        const float gridTop = oled.getY() + 110.0f;
        const float rowX    = oled.getX() + 14.0f;
        const float rowW    = oled.getWidth() - 28.0f;
        const float rowH    = 26.0f;
        const float rowGap  = 3.0f;
        const float ex = static_cast<float>(e.x), ey = static_cast<float>(e.y);
        for (int p = 0; p < ChaosSampleBus::NUM_PADS; ++p)
        {
            const float ry = gridTop + 13.0f + static_cast<float>(p) * (rowH + rowGap);
            const auto pr = juce::Rectangle<float>(rowX, ry, rowW, rowH);
            if (!pr.contains(ex, ey)) continue;
            auto& bus = activeChaosBus();
            if (e.mods.isAltDown())
            {
                auto& pd = bus.pads[static_cast<size_t>(p)];
                const float np = std::clamp(pd.pan.load(std::memory_order_relaxed) + static_cast<float>(dir) * 0.05f, 0.0f, 1.0f);
                pd.pan.store(np, std::memory_order_release);
                const int pct = static_cast<int>(std::lround((np - 0.5f) * 200.0f));
                const juce::String pStr = (pct == 0) ? "C" : ((pct < 0 ? "L" : "R") + juce::String(std::abs(pct)) + "%");
                MusicalUnits::hud().text = juce::String(activeSamplerIdx == 1 ? "SMP B  P" : "SMP A  P")
                    + juce::String(p + 1) + "  PAN " + pStr;
            }
            else if (e.mods.isShiftDown())
            {
                bus.adjustPadPitch(p, static_cast<float>(dir));
                const int st = static_cast<int>(std::round(bus.pads[static_cast<size_t>(p)].pitchSemis.load(std::memory_order_relaxed)));
                MusicalUnits::hud().text = juce::String(activeSamplerIdx == 1 ? "SMP B  P" : "SMP A  P")
                    + juce::String(p + 1) + "  PITCH " + (st >= 0 ? "+" : "") + juce::String(st) + " st";
            }
            else
            {
                bus.adjustPadGain(p, static_cast<float>(dir) * 0.05f);
                const int pct = static_cast<int>(std::round(bus.pads[static_cast<size_t>(p)].gain.load(std::memory_order_relaxed) * 100.0f));
                MusicalUnits::hud().text = juce::String(activeSamplerIdx == 1 ? "SMP B  P" : "SMP A  P")
                    + juce::String(p + 1) + "  VOL " + juce::String(pct) + "%";
            }
            MusicalUnits::hud().activeParamId.clear();
            MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
            repaint();
            return;
        }
    }

    if (coreScreen == CoreScreen::Seq && selectedChannel >= 6 && mainScreenRect().contains(e.x, e.y))
    {
        const auto oled = mainScreenRect().toFloat();
        const float gridX = oled.getX() + 42.0f;
        const float gridW = oled.getWidth() - 52.0f;
        const float midY  = oled.getY() + 46.0f + 114.0f + 10.0f;
        const float ex = static_cast<float>(e.x);
        const float ey = static_cast<float>(e.y);
        if (ex >= gridX && ex < gridX + gridW && ey >= midY && ey < midY + 20.0f)
        {
            const int visStep = std::clamp(static_cast<int>((ex - gridX) / (gridW / 16.0f)), 0, 15);
            const int absStep = viewPage[idx(selectedChannel)] * VISIBLE_STEPS + visStep;
            if (absStep < sequencer.getPatternLength(selectedChannel))
            {
                const int stepSemis = e.mods.isShiftDown() ? 12 : 1;
                const int cur = sequencer.getBassNoteOffset(selectedChannel - 6, absStep);
                sequencer.setBassNoteOffset(selectedChannel - 6, absStep,
                    static_cast<int8_t>(std::clamp(cur + dir * stepSemis, -24, 24)));
                repaint();
            }
        }
    }
}

void StepGrid::showSlotFxMenu(int ch)
{
    if (slotFxPtr == nullptr || ch < 0 || ch >= NUM_CH) return;
    auto& cfg = slotFxPtr->config[static_cast<size_t>(ch)];
    const int curType = cfg.type.load(std::memory_order_relaxed);
    const int curMode = cfg.mode.load(std::memory_order_relaxed);
    const float curMix = cfg.mix.load(std::memory_order_relaxed);
    const float curPar = cfg.param.load(std::memory_order_relaxed);

    juce::PopupMenu menu;
    menu.addSectionHeader(juce::String(kChannelTitles[ch]) + " // ASSIGNABLE 1S FX");
    for (int t = 0; t < SlotOneShotFx::TypeCount; ++t)
        menu.addItem(100 + t, SlotOneShotFx::typeName(t), true, curType == t);
    menu.addSeparator();
    menu.addSectionHeader("TRIGGER MODE");
    for (int m = 0; m < SlotOneShotFx::ModeCount; ++m)
        menu.addItem(200 + m, SlotOneShotFx::modeName(m), true, curMode == m);
    menu.addSeparator();
    {
        static constexpr int kMixVals[5] = { 25, 50, 75, 85, 100 };
        juce::PopupMenu mixSub;
        for (int i = 0; i < 5; ++i)
            mixSub.addItem(400 + i, juce::String(kMixVals[i]) + "%", true,
                           std::abs(curMix * 100.0f - static_cast<float>(kMixVals[i])) < 6.0f);
        menu.addSubMenu("Wet Mix (" + juce::String(static_cast<int>(std::lround(curMix * 100.0f))) + "%)", mixSub);

        static constexpr int kParVals[5] = { 0, 25, 50, 75, 100 };
        juce::PopupMenu parSub;
        for (int i = 0; i < 5; ++i)
            parSub.addItem(500 + i, juce::String(kParVals[i]) + "%", true,
                           std::abs(curPar * 100.0f - static_cast<float>(kParVals[i])) < 10.0f);
        menu.addSubMenu("FX Intensity (" + juce::String(static_cast<int>(std::lround(curPar * 100.0f))) + "%)", parSub);
    }
    menu.addSeparator();
    menu.addSectionHeader("STEP-LOCK QUICK PRESETS");
    menu.addItem(301, "Lock Beat 4 (Step 13)");
    menu.addItem(302, "Lock Turnaround (Step 16)");
    menu.addItem(303, "Lock Offbeats (Steps 3,7,11,15)");
    menu.addItem(304, "Clear All FX Step-Locks");

    juce::Component::SafePointer<StepGrid> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&oneShotButtons[idx(ch)]),
        [safeThis, ch](int r) {
            if (safeThis == nullptr || r <= 0 || safeThis->slotFxPtr == nullptr) return;
            auto& c = safeThis->slotFxPtr->config[static_cast<size_t>(ch)];
            static constexpr float kMixF[5] = { 0.25f, 0.50f, 0.75f, 0.85f, 1.00f };
            static constexpr float kParF[5] = { 0.00f, 0.25f, 0.50f, 0.75f, 1.00f };
            if (r >= 100 && r < 100 + SlotOneShotFx::TypeCount)
            {
                const int chosen = r - 100;
                if (chosen != SlotOneShotFx::Off)
                    safeThis->lastSlotFxType[idx(ch)] = chosen;
                c.type.store(chosen, std::memory_order_release);
                MusicalUnits::hud().text = juce::String(kChannelTitles[ch]) + "  1S FX: " + SlotOneShotFx::typeName(chosen);
            }
            else if (r >= 200 && r < 200 + SlotOneShotFx::ModeCount)
            {
                const int newMode = r - 200;
                if (newMode != SlotOneShotFx::Momentary)
                    c.held.store(false, std::memory_order_release);
                c.mode.store(newMode, std::memory_order_release);
                MusicalUnits::hud().text = juce::String(kChannelTitles[ch]) + "  1S MODE: " + SlotOneShotFx::modeName(newMode);
            }
            else if (r >= 400 && r < 405)
            {
                c.mix.store(kMixF[r - 400], std::memory_order_release);
                MusicalUnits::hud().text = juce::String(kChannelTitles[ch]) + "  1S MIX: " + juce::String(static_cast<int>(kMixF[r - 400] * 100.0f)) + "%";
            }
            else if (r >= 500 && r < 505)
            {
                c.param.store(kParF[r - 500], std::memory_order_release);
                MusicalUnits::hud().text = juce::String(kChannelTitles[ch]) + "  1S PARAM: " + juce::String(static_cast<int>(kParF[r - 500] * 100.0f)) + "%";
            }
            else if (r == 301) safeThis->sequencer.setFxLockPattern(ch, 1ULL << 12);
            else if (r == 302) safeThis->sequencer.setFxLockPattern(ch, 1ULL << 15);
            else if (r == 303) safeThis->sequencer.setFxLockPattern(ch, 0x4444ULL);
            else if (r == 304) safeThis->sequencer.setFxLockPattern(ch, 0ULL);
            MusicalUnits::hud().activeParamId.clear();
            MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
            safeThis->repaint();
        });
}
