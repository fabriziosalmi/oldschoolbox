#include "PluginEditor.h"
#include "ui/UiLayout.h"
#include "core/UpdateChecker.h"
#include "BinaryData.h"
#include "core/ParamIds.h"
#include "core/Scenes.h"
#include "core/OutputAnalyzer.h"
#include "core/FactoryPresets.h"
#include "core/LoopExporter.h"
#include "core/MidiControllerPresets.h"
#include "core/UserPrefs.h"
#include "ui/SpaceArt.h"

#if defined(JucePlugin_Build_Standalone) && JucePlugin_Build_Standalone \
    && defined(__has_include) && __has_include(<juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>)
 #define OSB_HAS_STANDALONE_HOLDER 1
 #include <juce_audio_plugin_client/Standalone/juce_StandaloneFilterWindow.h>
#else
 #define OSB_HAS_STANDALONE_HOLDER 0
#endif

namespace
{
class HelpCheatsheet : public juce::Component
{
public:
    HelpCheatsheet() { setSize(500, 368); }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(SpaceColours::bg.brighter(0.05f));
        g.setColour(SpaceColours::neonGreen);
        g.setFont(SpaceArt::monoFont(13.0f, true));
        g.drawText("OLDSCHOOLBOX MKII // DJ & LIVE GESTURES", 12, 10, getWidth() - 24, 20,
                   juce::Justification::centredLeft);

        static const char* rows[][2] = {
            { "Tap Top CRT / Tabs",       "Cycle SEQ / MATRIX / MIX / LFO / SMPL / XY / SCOPE" },
            { "SEQ Bars (Click / Drag)",  "Toggle step & draw Velocity / Nudge / Prob%" },
            { "Channel VOL Fader",        "Direct channel level (Double-click: reset)" },
            { "Strip Header (L / R)",     "Select & Audition / Euclidean generator" },
            { "LEN / PATTERN LENGTH",     "1B-4B bars or Wheel/Shift/Alt: 1..64 steps" },
            { "Knobs (Alt + Drag)",       "Spring-Back Tweaking (snaps back on release)" },
            { "Knobs (Shift / Wheel)",    "Surgical fine precision / micro-adjust" },
            { "Knobs (Right-click)",      "1-Click MIDI Learn (Shift+R: clear CC)" },
            { "Scene A-D (Shift / Alt)",  "Save scene+params / Snap-Back REVERT" },
            { "QNT:1B / 1/2B / 1/4 / OFF","Quantize Scene switches & Mutes" },
            { "QWERTY 1-8 / Space / F",   "Quantized Mute 1-8 / Play / Fill" },
            { "QWERTY Q-R / C / K / V",   "Scenes A-D / Chaos / Kill Sub / Revert" },
            { "QWERTY T (Standalone)",    "Tap Tempo (4-tap rolling average)" },
            { "QWERTY [ / ]",             "Rotate selected channel pattern Left / Right" },
            { "Drag / Click EXPORT>",     "4-bar WAV loop, MIDI clip, or All Stems" },
            { "Settings Gear [⚙]",        "Themes, .osbtheme, 3 Knobs, 5 Visual FX, MIDI" },
            { "Cmd+Z / Shift+Cmd+Z",      "Undo / Redo sequencer edits" },
        };

        int y = 38;
        for (const auto& r : rows)
        {
            g.setFont(SpaceArt::monoFont(11.0f, true));
            g.setColour(SpaceColours::neonGreen.withAlpha(0.92f));
            g.drawText(r[0], 12, y, 198, 18, juce::Justification::centredLeft);
            g.setFont(SpaceArt::monoFont(11.0f, false));
            g.setColour(SpaceColours::textBright.withAlpha(0.92f));
            g.drawText(r[1], 214, y, getWidth() - 224, 18, juce::Justification::centredLeft);
            y += 21;
        }
    }
};
class VizDisclaimerDialog : public juce::Component
{
public:
    explicit VizDisclaimerDialog(std::function<void()> onAccepted)
        : acceptCb(std::move(onAccepted))
    {
        setSize(460, 224);
        agreeBox.setButtonText("I understand and want to enable Visual FX");
        agreeBox.setColour(juce::ToggleButton::textColourId, juce::Colour(0xffe6ebf5));
        agreeBox.setColour(juce::ToggleButton::tickColourId, juce::Colour(0xff46d98a));
        agreeBox.setColour(juce::ToggleButton::tickDisabledColourId, juce::Colour(0xff5f6675));
        agreeBox.onClick = [this] {
            okBtn.setEnabled(agreeBox.getToggleState());
        };
        addAndMakeVisible(agreeBox);

        cancelBtn.setButtonText("Cancel (Stay OFF)");
        cancelBtn.onClick = [this] {
            if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState(0);
        };
        addAndMakeVisible(cancelBtn);

        okBtn.setButtonText("Enable Visual FX");
        okBtn.setEnabled(false);
        okBtn.onClick = [this] {
            if (!agreeBox.getToggleState()) return;
            if (acceptCb) acceptCb();
            if (auto* dw = findParentComponentOfClass<juce::DialogWindow>())
                dw->exitModalState(1);
        };
        addAndMakeVisible(okBtn);
    }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(juce::Colour(0xff111318));
        g.setColour(juce::Colour(0xffe64553));
        g.drawRect(getLocalBounds().reduced(1), 1);

        g.setFont(SpaceArt::monoFont(12.5f, true));
        g.setColour(juce::Colour(0xffffb703));
        g.drawText("PHOTOSENSITIVITY & VISUAL COMFORT WARNING", 16, 14, getWidth() - 32, 20,
                   juce::Justification::centredLeft);

        g.setFont(SpaceArt::monoFont(10.5f, false));
        g.setColour(juce::Colour(0xffd4d8e2));
        g.drawFittedText(
            "Visual FX modes include beat-synced flashing lights, strobe pulses, and full-screen "
            "high-contrast negative color inversion.\n\n"
            "These effects may cause discomfort, eye strain, or trigger seizures in people with "
            "photosensitive epilepsy, migraine sensitivity, or color-vision sensitivity. "
            "Visual FX remain OFF by default until you confirm below.",
            16, 42, getWidth() - 32, 92, juce::Justification::topLeft, 8);
    }

    void resized() override
    {
        agreeBox.setBounds(16, 140, getWidth() - 32, 26);
        cancelBtn.setBounds(getWidth() - 278, 178, 126, 30);
        okBtn.setBounds(getWidth() - 144, 178, 128, 30);
    }

private:
    std::function<void()> acceptCb;
    juce::ToggleButton agreeBox;
    juce::TextButton cancelBtn, okBtn;
};

static void showVizDisclaimerAndApply(juce::Component* parent, std::function<void()> onAccept)
{
    juce::DialogWindow::LaunchOptions opts;
    opts.dialogTitle = "Visual FX Safety Warning";
    opts.dialogBackgroundColour = juce::Colour(0xff111318);
    opts.escapeKeyTriggersCloseButton = true;
    opts.useNativeTitleBar = true;
    opts.resizable = false;
    opts.componentToCentreAround = parent;
    opts.content.setOwned(new VizDisclaimerDialog(std::move(onAccept)));
    opts.launchAsync();
}

} // namespace

OldSchoolBoxView::OldSchoolBoxView(OldSchoolBoxProcessor& p)
    : processorRef(p),
      stepGrid(p.sequencer, p.voiceBank, p.apvts, p.currentBpm, p.internalPlay, p.hostPlaying,
               p.visualState, p.analyzer, p.sequencerUndo, p.chaosBus, p.chaosBusB, p.chaosillator, p.beatLfo,
               p.quickSlots, p.activeQuickSlot, &p.midiLearn, &p.channelFx, &p.slotFx),
      proHudOverlay(p.sequencer, p.sequencerUndo, p.chaosBus, p.chaosBusB, p.chaosillator, p.apvts)
{
    uiCtx.palette = SpaceColours::builtinTheme(p.instanceThemeIdx.load(std::memory_order_acquire));
    uiCtx.themeIdx = p.instanceThemeIdx.load(std::memory_order_acquire);
    uiCtx.knobStyle = p.instanceKnobStyle.load(std::memory_order_acquire);
    uiCtx.generation = p.instanceThemeGen.load(std::memory_order_acquire);
    spaceLnf.setInstanceContext(&uiCtx);
    stepGrid.setInstanceContext(&uiCtx);
    proHudOverlay.setInstanceContext(&uiCtx);
    SpaceColours::ScopedContext ctorGuard(&uiCtx);
    setLookAndFeel(&spaceLnf);
    setOpaque(true);
    setWantsKeyboardFocus(true);
    spaceLogo = juce::ImageCache::getFromMemory(BinaryData::space_invaders_logo_png,
                                                BinaryData::space_invaders_logo_pngSize);
    noiseTile = SpaceArt::makeNoiseTile(128);
    addAndMakeVisible(stepGrid);
    stepGrid.setBpmNudgePtr(&p.bpmNudgePercent);
    stepGrid.setSceneLock(&p.sceneDataLock);
    addChildComponent(proHudOverlay);

    stepGrid.onSelectedChannelChanged = [this](int ch) {
        proHudOverlay.setSelectedChannel(ch);
        repaint(0, getHeight() - MASTER_H, getWidth(), MASTER_H);
    };
    stepGrid.onCoreScreenChanged = [this](StepGrid::CoreScreen) { layoutChaosControls(); repaint(); };
    stepGrid.onOpenProHud = [this] { toggleProHud(!proHudOverlay.isVisible()); };
    stepGrid.onRequestPadLoadWav = [this](int padIdx) {
        wavChooser = std::make_unique<juce::FileChooser>(
            "Load Sample into Pad " + juce::String(padIdx + 1) + " (WAV/AIFF, max 8s)",
            juce::File{}, "*.wav;*.aif;*.aiff");
        juce::Component::SafePointer<OldSchoolBoxView> safeThis(this);
        wavChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis, padIdx](const juce::FileChooser& fc) {
                if (safeThis == nullptr) return;
                const auto f = fc.getResult();
                if (f.existsAsFile())
                {
                    auto& bus = safeThis->activeSamplerBus();
                    bus.loadPadCustomFileAsync(padIdx, f, [safeThis](bool ok) {
                        if (ok && safeThis != nullptr)
                        {
                            safeThis->proHudOverlay.refreshFromExternalChange();
                            safeThis->repaint();
                        }
                    });
                }
            });
    };
    stepGrid.onActiveSamplerChanged = [this](int idx) { setActiveSamplerDeck(idx); };
    proHudOverlay.onActiveSamplerChanged = [this](int idx) { setActiveSamplerDeck(idx); };

    proHudOverlay.onSelectedChannelChanged = [this](int ch) {
        stepGrid.setSelectedChannel(ch);
        repaint(0, getHeight() - MASTER_H, getWidth(), MASTER_H);
    };
    proHudOverlay.onRequestClose = [this] { toggleProHud(false); };
    proHudOverlay.onPatternChanged = [this] { stepGrid.repaint(); };
    proHudOverlay.onRequestChaosLoadWav = [this] { chaosWavButton.triggerClick(); };

    // ── Master FX knobs ──
    auto makeMK = [&](int idx, const char* paramId, const juce::String& label, juce::Colour col) {
        auto& mk = masterKnobs[static_cast<size_t>(idx)];
        mk.label = label;
        mk.knob = std::make_unique<DjKnob>(paramId, &p.apvts, &p.midiLearn, "MASTER " + label);
        mk.knob->setTooltip(label + " (Alt+drag: spring-back | Right-click: MIDI Learn)");
        mk.knob->setColour(juce::Slider::rotarySliderFillColourId, col);
        mk.knob->getProperties().set("knobStyle", "mackie");
        mk.knob->setPopupDisplayEnabled(false, false, nullptr);
        mk.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            p.apvts, paramId, *mk.knob);
        addAndMakeVisible(*mk.knob);
    };

    // Cohesive warm master-bus accent (eliminates bottom-rack rainbow clutter!)
    const auto masterGold = SpaceColours::neonYellow;
    makeMK(0, ParamId::MASTER_DRIVE, "DRIVE", masterGold);
    makeMK(1, ParamId::REVERB_SIZE,  "SIZE",  masterGold);
    makeMK(2, ParamId::REVERB_MIX,   "VERB",  masterGold);
    makeMK(3, ParamId::COMP_AMOUNT,  "GLUE",  masterGold);
    makeMK(4, ParamId::DELAY_TIME,   "TIME",  masterGold);
    makeMK(5, ParamId::DELAY_FB,     "FDBK",  masterGold);
    makeMK(6, ParamId::DELAY_MIX,    "MIX",   masterGold);
    makeMK(7, ParamId::DJ_FILTER,    "WASH",  masterGold);
    if (masterKnobs[7].knob) masterKnobs[7].knob->setBipolar(true);

    // Master Output Volume Fader (SSL vertical fader right next to OUT L/R meter!)
    masterVolFader = std::make_unique<juce::Slider>(juce::Slider::LinearVertical, juce::Slider::NoTextBox);
    masterVolFader->setTooltip("Master Output Level (Double-click: 0.0 dB unity | Right-click: MIDI Learn)");
    masterVolFader->setColour(juce::Slider::trackColourId, masterGold);
    masterVolFader->setDoubleClickReturnValue(true, 1.0);
    masterVolFader->onValueChange = [this] {
        if (masterVolFader && masterVolFader->isMouseOverOrDragging())
            MusicalUnits::publishHud("MASTER OUT", ParamId::MASTER_VOL, masterVolFader->getValue());
    };
    masterVolFader->addMouseListener(this, false);
    masterVolAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        p.apvts, ParamId::MASTER_VOL, *masterVolFader);
    addAndMakeVisible(*masterVolFader);

    // ── Chaos Sample Bus A & B controls (symmetric 424px bays matching Ch 1-8) ──
    auto wireSamplerOpen = [this](juce::TextButton& btn, int deckIdx, const char* tip) {
        btn.setButtonText("EDIT");
        btn.setTooltip(tip);
        btn.onClick = [this, deckIdx] {
            const bool sameDeck = (activeSamplerDeck == deckIdx);
            setActiveSamplerDeck(deckIdx);
            if (juce::ModifierKeys::getCurrentModifiers().isShiftDown())
            {
                if (proHudOverlay.isVisible()) toggleProHud(false);
                stepGrid.setCoreScreen((sameDeck && stepGrid.getCoreScreen() == StepGrid::CoreScreen::Sampler)
                    ? StepGrid::CoreScreen::Seq : StepGrid::CoreScreen::Sampler);
                return;
            }
            const bool closing = sameDeck && proHudOverlay.isVisible() && (proHudOverlay.getActiveTab() == ProHudOverlay::Tab::Sampler);
            if (closing)
                toggleProHud(false);
            else
            {
                proHudOverlay.setActiveTab(ProHudOverlay::Tab::Sampler);
                toggleProHud(true);
            }
        };
        addAndMakeVisible(btn);
    };

    chaosEnableButton.setButtonText("AUTO");
    chaosEnableButton.setTooltip("Sampler A Auto-Generator ON/OFF (C) — Pads 1-4 always active");
    chaosEnableButton.setClickingTogglesState(true);
    chaosEnableAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        p.apvts, ParamId::CHAOS_ENABLE, chaosEnableButton);
    addAndMakeVisible(chaosEnableButton);
    wireSamplerOpen(chaosOpenButton, 0, "Edit SAMPLER A in PRO HUD (Click) | Compact HUD (Shift+Click)");

    chaosBEnableButton.setButtonText("AUTO");
    chaosBEnableButton.setTooltip("Sampler B Auto-Generator ON/OFF — Pads 1-4 always active");
    chaosBEnableButton.setClickingTogglesState(true);
    chaosBEnableAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        p.apvts, ParamId::CHAOS_B_ENABLE, chaosBEnableButton);
    addAndMakeVisible(chaosBEnableButton);
    wireSamplerOpen(chaosBOpenButton, 1, "Edit SAMPLER B in PRO HUD (Click) | Compact HUD (Shift+Click)");

    auto makeSamplerFader = [&](std::unique_ptr<juce::Slider>& fader,
                                std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>& att,
                                const char* paramId, const char* hudName, const char* tip) {
        fader = std::make_unique<juce::Slider>(juce::Slider::LinearVertical, juce::Slider::NoTextBox);
        fader->setTooltip(tip);
        fader->setColour(juce::Slider::trackColourId, SpaceColours::neonMagenta);
        fader->setColour(juce::Slider::thumbColourId, SpaceColours::neonMagenta);
        fader->setDoubleClickReturnValue(true, 0.65);
        fader->onValueChange = [fPtr = fader.get(), paramId, hudName] {
            if (fPtr->isMouseOverOrDragging())
                MusicalUnits::publishHud(hudName, paramId, fPtr->getValue());
        };
        fader->addMouseListener(this, false);
        att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, paramId, *fader);
        addAndMakeVisible(*fader);
    };
    makeSamplerFader(chaosVolFader,  chaosVolAttachment,  ParamId::CHAOS_VOL,   "SAMPLER A VOL", "Sampler A Output Level (Double-click: reset | Right-click: MIDI Learn)");
    makeSamplerFader(chaosBVolFader, chaosBVolAttachment, ParamId::CHAOS_B_VOL, "SAMPLER B VOL", "Sampler B Output Level (Double-click: reset | Right-click: MIDI Learn)");

    // Per-deck Sampler A & B MUTE / SOLO (36 px body lane) + Header WAV / STP / DCK / CLN pills
    for (int d = 0; d < 2; ++d)
    {
        const juce::String dName = (d == 0) ? "SAMPLER A" : "SAMPLER B";
        samplerMuteBtn[d].setButtonText("M");
        samplerMuteBtn[d].setTooltip("Mute " + dName + " (5 ms click-free)");
        samplerMuteBtn[d].setClickingTogglesState(true);
        samplerMuteBtn[d].onClick = [this, d] {
            processorRef.samplerMute[static_cast<size_t>(d)].store(samplerMuteBtn[d].getToggleState(), std::memory_order_release);
        };
        addAndMakeVisible(samplerMuteBtn[d]);

        samplerSoloBtn[d].setButtonText("S");
        samplerSoloBtn[d].setTooltip("Solo " + dName + " (isolates deck)");
        samplerSoloBtn[d].setClickingTogglesState(true);
        samplerSoloBtn[d].onClick = [this, d] {
            processorRef.samplerSolo[static_cast<size_t>(d)].store(samplerSoloBtn[d].getToggleState(), std::memory_order_release);
        };
        addAndMakeVisible(samplerSoloBtn[d]);

        samplerFxBtn[d].setComponentID("slot1S");
        samplerFxBtn[d].setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonMagenta);
        samplerFxBtn[d].setButtonText("FX");
        samplerFxBtn[d].setTooltip(dName + " Assignable / One-Shot FX (Click: trigger/toggle | Right-Click: pick 8 FX & Mode)");
        samplerFxBtn[d].onStateChange = [this, d] {
            const int slot = OsbBus::COUNT + d;
            auto& cfg = processorRef.slotFx.config[static_cast<size_t>(slot)];
            if (cfg.mode.load(std::memory_order_relaxed) != SlotOneShotFx::Momentary)
                return;
            const bool isDown = samplerFxBtn[d].isDown();
            if (isDown && cfg.type.load(std::memory_order_relaxed) == SlotOneShotFx::Off)
            {
                const int fallbackType = (lastSamplerFxType[static_cast<size_t>(d)] > SlotOneShotFx::Off
                                          && lastSamplerFxType[static_cast<size_t>(d)] < SlotOneShotFx::TypeCount)
                    ? lastSamplerFxType[static_cast<size_t>(d)] : static_cast<int>(SlotOneShotFx::DubThrow);
                cfg.type.store(fallbackType, std::memory_order_release);
            }
            cfg.held.store(isDown, std::memory_order_release);
            repaint();
        };
        samplerFxBtn[d].onClick = [this, d] {
            const int slot = OsbBus::COUNT + d;
            auto& cfg = processorRef.slotFx.config[static_cast<size_t>(slot)];
            const int curType = cfg.type.load(std::memory_order_relaxed);
            const int curMode = cfg.mode.load(std::memory_order_relaxed);
            if (curMode == SlotOneShotFx::Momentary)
                return; // Momentary HOLD is driven directly by onStateChange while pressed
            const int fallbackType = (lastSamplerFxType[static_cast<size_t>(d)] > SlotOneShotFx::Off
                                      && lastSamplerFxType[static_cast<size_t>(d)] < SlotOneShotFx::TypeCount)
                ? lastSamplerFxType[static_cast<size_t>(d)] : static_cast<int>(SlotOneShotFx::DubThrow);
            if (curMode == SlotOneShotFx::Latch)
            {
                if (curType != SlotOneShotFx::Off)
                {
                    lastSamplerFxType[static_cast<size_t>(d)] = curType;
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
                    lastSamplerFxType[static_cast<size_t>(d)] = curType;
                processorRef.slotFx.requestManualOneShot(slot, 4);
            }
            MusicalUnits::hud().text = juce::String(d == 0 ? "SAMPLER A" : "SAMPLER B")
                + "  FX: " + SlotOneShotFx::typeName(cfg.type.load(std::memory_order_relaxed));
            MusicalUnits::hud().activeParamId.clear();
            MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
            repaint();
        };
        samplerFxBtn[d].addMouseListener(this, false);
        addAndMakeVisible(samplerFxBtn[d]);

        samplerStopBtn[d].setComponentID("compactPill");
        samplerStopBtn[d].setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonRed);
        samplerStopBtn[d].setButtonText("STP");
        samplerStopBtn[d].setTooltip("Stop all active/looping pads on " + dName + " immediately");
        samplerStopBtn[d].onClick = [this, d] {
            auto& bus = (d == 1) ? processorRef.chaosBusB : processorRef.chaosBus;
            bus.stopAllPads();
            repaint();
        };
        addAndMakeVisible(samplerStopBtn[d]);

        samplerWavBtn[d].setComponentID("compactPill");
        samplerWavBtn[d].setButtonText("WAV");
        samplerWavBtn[d].setTooltip("Load custom WAV / AIFF into selected Pad on " + dName);
        samplerWavBtn[d].onClick = [this, d] {
            setActiveSamplerDeck(d);
            chaosWavButton.triggerClick();
        };
        addAndMakeVisible(samplerWavBtn[d]);

        samplerDuckBtn[d].setComponentID("compactPill");
        samplerDuckBtn[d].setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonMagenta);
        samplerDuckBtn[d].setButtonText("DCK");
        samplerDuckBtn[d].setTooltip(dName + " Kick Sidechain Ducking ON/OFF (Right-Click: Sidechain Pro Menu)");
        samplerDuckBtn[d].setClickingTogglesState(true);
        samplerDuckAtt[d] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            p.apvts, d == 0 ? ParamId::CHAOS_DUCK : ParamId::CHAOS_B_DUCK, samplerDuckBtn[d]);
        samplerDuckBtn[d].addMouseListener(this, false);
        addAndMakeVisible(samplerDuckBtn[d]);

        samplerCleanBtn[d].setComponentID("compactPill");
        samplerCleanBtn[d].setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonCyan);
        samplerCleanBtn[d].setButtonText("CLN");
        samplerCleanBtn[d].setTooltip(dName + " Clean Full-Range Hi-Fi mode (bypasses 400 Hz HPF + megaphone BP)");
        samplerCleanBtn[d].setClickingTogglesState(true);
        samplerCleanAtt[d] = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            p.apvts, d == 0 ? ParamId::CHAOS_CLEAN : ParamId::CHAOS_B_CLEAN, samplerCleanBtn[d]);
        addAndMakeVisible(samplerCleanBtn[d]);
    }

    masterFlipButton.setButtonText("FX B");
    masterFlipButton.setTooltip("Flip Master FX bay (Face A: DRIVE/COMP/WASH | Face B: REVERB/DELAY)");
    masterFlipButton.onClick = [this] {
        masterFlipped = !masterFlipped;
        masterFlipButton.setButtonText(masterFlipped ? "FX A" : "FX B");
        updateMasterFaceVisibility();
        resized();
        repaint();
    };
    addAndMakeVisible(masterFlipButton);

    chaosTrigButton.setButtonText("TRIG");
    chaosTrigButton.setTooltip("Audition / trigger the currently selected Pad (P1-P4)");
    chaosTrigButton.onClick = [this] {
        auto& bus = activeSamplerBus();
        const int selPad = std::clamp(bus.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1);
        bus.triggerPad(selPad);
    };
    addAndMakeVisible(chaosTrigButton);

    chaosLoopButton.setButtonText("STOP ALL");
    chaosLoopButton.setTooltip("Stop all 4 playing/looping pads on the active Sampler deck immediately");
    chaosLoopButton.onClick = [this] {
        activeSamplerBus().stopAllPads();
        stepGrid.repaint();
        repaint();
    };
    addAndMakeVisible(chaosLoopButton);

    chaosRevButton.setButtonText("REV");
    chaosRevButton.setTooltip("Instant Reverse playback on active Sampler");
    chaosRevButton.setClickingTogglesState(true);
    chaosRevButton.onClick = [this] {
        activeSamplerBus().userReverse.store(chaosRevButton.getToggleState(), std::memory_order_relaxed);
    };
    addAndMakeVisible(chaosRevButton);

    chaosStutButton.setButtonText("STUT");
    chaosStutButton.setTooltip("Hold for live 1/16 beat-repeat stutter roll on current slice");
    chaosStutButton.onStateChange = [this] {
        activeSamplerBus().stutterHeld.store(chaosStutButton.isDown(), std::memory_order_relaxed);
    };
    addAndMakeVisible(chaosStutButton);

    chaosBankButton.setTooltip("Cycle sample for the selected Pad (8 Tekno DNA sounds + Custom WAV)");
    chaosBankButton.onClick = [this] {
        auto& bus = activeSamplerBus();
        const int selPad = std::clamp(bus.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1);
        const auto& pad = bus.pads[static_cast<size_t>(selPad)];
        const int maxB = pad.hasCustom.load(std::memory_order_acquire) ? ChaosSampleBus::CUSTOM_BANK_IDX : (ChaosSampleBus::NUM_FACTORY_BANKS - 1);
        const int next = (pad.bankIdx.load(std::memory_order_relaxed) + 1) % (maxB + 1);
        bus.setPadBank(selPad, next);
        updateChaosBankLabel();
        stepGrid.repaint();
    };
    addAndMakeVisible(chaosBankButton);

    chaosWavButton.setButtonText("DROP WAV");
    chaosWavButton.setTooltip("Load custom WAV/AIFF (max 8s) — or drag & drop WAV anywhere");
    chaosWavButton.onClick = [this] {
        wavChooser = std::make_unique<juce::FileChooser>("Load Underground Sample (WAV/AIFF, max 8s)",
                                                         juce::File{}, "*.wav;*.aif;*.aiff");
        juce::Component::SafePointer<OldSchoolBoxView> safeThis(this);
        wavChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& fc) {
                if (safeThis == nullptr) return;
                const auto f = fc.getResult();
                if (f.existsAsFile())
                {
                    const int deck = safeThis->activeSamplerDeck;
                    auto& bus = (deck == 1) ? safeThis->processorRef.chaosBusB : safeThis->processorRef.chaosBus;
                    const int padIdx = std::clamp(bus.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1);
                    const char* bankId = (deck == 1) ? ParamId::CHAOS_B_BANK : ParamId::CHAOS_BANK;
                    bus.loadCustomAndPadAsync(padIdx, f, [safeThis, bankId, padIdx, deck, f](bool ok) {
                        if (safeThis == nullptr) return;
                        if (ok)
                        {
                            safeThis->processorRef.apvts.getParameter(bankId)->setValueNotifyingHost(1.0f);
                            safeThis->updateChaosBankLabel();
                            safeThis->proHudOverlay.refreshFromExternalChange();
                            safeThis->repaint();
                            MusicalUnits::hud().text = "LOADED " + f.getFileName().substring(0, 22).toUpperCase()
                                + " -> SMP " + (deck == 1 ? "B" : "A") + " P" + juce::String(padIdx + 1);
                            MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
                        }
                        else
                        {
                            MusicalUnits::hud().text = "AUDIO LOAD FAILED: " + f.getFileName().substring(0, 24);
                            MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
                        }
                    });
                }
            });
    };
    addAndMakeVisible(chaosWavButton);

    auto makeSamplerKnobs = [&](std::array<MasterKnob, 4>& dst, const char* prefix,
                                const char* p0, const char* p1, const char* p2, const char* p3) {
        const char* ids[4]  = { p0, p1, p2, p3 };
        const char* lbls[4] = { "DENS", "GATE", "GRIT", "PTCH" };
        for (int i = 0; i < 4; ++i)
        {
            auto& ck = dst[static_cast<size_t>(i)];
            ck.label = lbls[i];
            ck.knob = std::make_unique<DjKnob>(ids[i], &p.apvts, &p.midiLearn, juce::String(prefix) + " " + lbls[i]);
            ck.knob->setTooltip(juce::String(prefix) + " " + lbls[i] + " (Alt+drag: spring-back | Right-click: MIDI Learn)");
            ck.knob->setColour(juce::Slider::rotarySliderFillColourId, SpaceColours::neonMagenta);
            ck.knob->setPopupDisplayEnabled(false, false, nullptr);
            ck.att = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(p.apvts, ids[i], *ck.knob);
            addAndMakeVisible(*ck.knob);
        }
    };
    makeSamplerKnobs(chaosKnobs,  "SAMPLER A", ParamId::CHAOS_DENSITY,   ParamId::CHAOS_GATE,   ParamId::CHAOS_GRIT,   ParamId::CHAOS_PITCH);
    makeSamplerKnobs(chaosBKnobs, "SAMPLER B", ParamId::CHAOS_B_DENSITY, ParamId::CHAOS_B_GATE, ParamId::CHAOS_B_GRIT, ParamId::CHAOS_B_PITCH);
    updateChaosBankLabel();

    // ── DUB THROW / SPIRAL FX / MONO <120 / KILL SUB / THEME ──
    dubThrowButton.setButtonText("DUB");
    dubThrowButton.setTooltip("Hold for live Dub Delay throw (82% feedback spike)");
    dubThrowButton.onStateChange = [this] {
        processorRef.dubThrowHeld.store(dubThrowButton.isDown(), std::memory_order_release);
    };
    addAndMakeVisible(dubThrowButton);

    auto wireSpiralBtn = [this](juce::TextButton& btn) {
        btn.setButtonText("SPIRAL");
        btn.setTooltip("Spiral FX (Percs + Samples): Jet Flanger + 3/16 Gated Decaying Delay + Drive — Click: Throw | Shift+Click: Latch");
        btn.setClickingTogglesState(false);
        btn.onClick = [this] {
            if (juce::ModifierKeys::currentModifiers.isShiftDown())
                processorRef.spiralFx.toggleLatch();
            else
                processorRef.spiralFx.triggerThrow();
        };
        addAndMakeVisible(btn);
    };
    wireSpiralBtn(spiralButton);
    wireSpiralBtn(chaosSpiralButton);

    spiralDriveKnob = std::make_unique<DjKnob>(ParamId::SPIRAL_DRIVE, &p.apvts, &p.midiLearn, "SPIRAL DRV");
    spiralDriveKnob->setTooltip("Spiral FX Distortion / Grit range (0% clean dub flange .. 100% Spiral scream)");
    spiralDriveKnob->setColour(juce::Slider::rotarySliderFillColourId, SpaceColours::neonYellow);
    spiralDriveKnob->setPopupDisplayEnabled(false, false, nullptr);
    spiralDriveAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        p.apvts, ParamId::SPIRAL_DRIVE, *spiralDriveKnob);
    addAndMakeVisible(*spiralDriveKnob);

    monoSubButton.setButtonText("MONO <120");
    monoSubButton.setTooltip("Elliptical M/S Mono-Maker (< 120 Hz Side HPF)");
    monoSubButton.setClickingTogglesState(true);
    monoSubAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        p.apvts, ParamId::MONO_SUB, monoSubButton);
    addAndMakeVisible(monoSubButton);

    killSubButton.setButtonText("KILL SUB");
    killSubButton.setTooltip("Hold (or press K) to cut <150 Hz for live drop builds");
    killSubButton.onStateChange = [this] {
        processorRef.killSubHeld.store(killSubButton.isDown(), std::memory_order_release);
    };
    addAndMakeVisible(killSubButton);

    auto wireIsoBtn = [this](juce::TextButton& btn, const char* label, const char* tip,
                             const char* paramId,
                             std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>& att) {
        btn.setButtonText(label);
        btn.setTooltip(tip);
        btn.setClickingTogglesState(true);
        btn.setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonRed.withAlpha(0.85f));
        btn.setColour(juce::TextButton::textColourOnId, juce::Colours::white);
        att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            processorRef.apvts, paramId, btn);
        addAndMakeVisible(btn);
    };
    wireIsoBtn(isoHighButton, "HI",  "3-Band DJ Isolator: Kill HIGH (> 2.5 kHz, 5 ms anti-click)", ParamId::ISO_KILL_HIGH, isoHighAtt);
    wireIsoBtn(isoMidButton,  "MID", "3-Band DJ Isolator: Kill MID (250 Hz..2.5 kHz, 5 ms anti-click)", ParamId::ISO_KILL_MID, isoMidAtt);
    wireIsoBtn(isoLowButton,  "LOW", "3-Band DJ Isolator: Kill LOW (< 250 Hz, 5 ms anti-click)", ParamId::ISO_KILL_LOW, isoLowAtt);

    // ── Master Header Controls: BYP | LIM | MONO | DIM | PNC (Phase 2 Master Unit Upgrade) ──
    auto wireMasterHeaderToggle = [&](juce::TextButton& btn, const char* txt, const char* tip,
                                      const char* paramId,
                                      std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>& att,
                                      const char* compId = "compactPill") {
        btn.setComponentID(compId);
        btn.setButtonText(txt);
        btn.setTooltip(tip);
        btn.setClickingTogglesState(true);
        att = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
            processorRef.apvts, paramId, btn);
        addAndMakeVisible(btn);
    };
    wireMasterHeaderToggle(masterFxBypassButton,  "BYP",  "Master FX A/B Bypass (latency-compensated, click-free)",
                           ParamId::MASTER_FX_BYPASS, masterFxBypassAtt, "compactPill");
    masterFxBypassButton.setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonRed);
    wireMasterHeaderToggle(masterLimButton,       "LIM",  "Master True-Peak Limiter ON/OFF (Right-Click: Ceiling & Input Trim)",
                           ParamId::MASTER_LIM_ON, masterLimAtt);
    masterLimButton.setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonGreen);
    masterLimButton.addMouseListener(this, false);
    wireMasterHeaderToggle(masterMonoCheckButton, "MONO", "Full-Band Mono Monitor Check (verify club PA mono compatibility)",
                           ParamId::MASTER_MONO_CHECK, masterMonoCheckAtt);
    masterMonoCheckButton.setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonYellow);
    wireMasterHeaderToggle(masterDimButton,       "DIM",  "Monitor Dim -18 dB (click-free)",
                           ParamId::MASTER_DIM, masterDimAtt);
    masterDimButton.setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonOrange);

    masterPanicButton.setComponentID("compactPill");
    masterPanicButton.setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonRed);
    masterPanicButton.setButtonText("PNC");
    masterPanicButton.setTooltip("PANIC: Kill all active Reverb, Delay, Spiral, Chaosillator tails & Sampler pads");
    masterPanicButton.onClick = [this] {
        processorRef.requestPanic();
        masterClipLatched = false;
        processorRef.analyzer.resetTruePeakMax();
        MusicalUnits::hud().text = "MASTER  PANIC — ALL TAILS KILLED";
        MusicalUnits::hud().activeParamId.clear();
        MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
        repaint();
    };
    addAndMakeVisible(masterPanicButton);

    // Master Face A extra toggles: DRIVE PRE/POST, Pre-Limiter CLIP amount, Glue NY parallel mix
    wireMasterHeaderToggle(masterDrivePostButton, "PRE", "Master Drive routing: PRE-FX (before Verb/Delay) or POST-FX (saturates tails)",
                           ParamId::MASTER_DRIVE_POST, masterDrivePostAtt);
    masterDrivePostButton.setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonOrange);
    masterDrivePostButton.onStateChange = [this] {
        masterDrivePostButton.setButtonText(masterDrivePostButton.getToggleState() ? "PST" : "PRE");
    };
    masterDrivePostButton.setButtonText(masterDrivePostButton.getToggleState() ? "PST" : "PRE");

    masterClipButton.setComponentID("compactPill");
    masterClipButton.setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonOrange);
    masterClipButton.setTooltip("Pre-Limiter 2x Oversampled Transient Clipper (Click: 0% / 35% / 70% / 100%)");
    masterClipButton.onClick = [this] {
        auto* param = processorRef.apvts.getParameter(ParamId::MASTER_CLIP);
        const float cur = processorRef.apvts.getRawParameterValue(ParamId::MASTER_CLIP)->load();
        const float next = (cur < 0.15f) ? 0.35f : (cur < 0.55f) ? 0.70f : (cur < 0.85f) ? 1.0f : 0.0f;
        param->setValueNotifyingHost(next);
        MusicalUnits::publishHud("MASTER CLIP", ParamId::MASTER_CLIP, next);
        repaint(0, getHeight() - MASTER_H, getWidth(), MASTER_H);
    };
    addAndMakeVisible(masterClipButton);

    masterCompMixButton.setComponentID("compactPill");
    masterCompMixButton.setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonCyan);
    masterCompMixButton.setTooltip("Glue Compressor NY Parallel Mix (Click: 100% / 75% / 50%)");
    masterCompMixButton.onClick = [this] {
        auto* param = processorRef.apvts.getParameter(ParamId::MASTER_COMP_MIX);
        const float cur = processorRef.apvts.getRawParameterValue(ParamId::MASTER_COMP_MIX)->load();
        const float next = (cur > 0.85f) ? 0.75f : (cur > 0.60f) ? 0.50f : 1.0f;
        param->setValueNotifyingHost(next);
        MusicalUnits::publishHud("GLUE NY MIX", ParamId::MASTER_COMP_MIX, next);
        repaint(0, getHeight() - MASTER_H, getWidth(), MASTER_H);
    };
    addAndMakeVisible(masterCompMixButton);

    masterScButton.setComponentID("compactPill");
    masterScButton.setColour(juce::TextButton::buttonOnColourId, SpaceColours::neonCyan);
    masterScButton.setButtonText("SC");
    masterScButton.setTooltip("Sidechain Pro Engine (Hold, Curve, BPM Sync, Ghost Kick, Shelf Hz, FX/Sampler/Tom Ducking)");
    masterScButton.onClick = [this] { showSidechainMenu(&masterScButton); };
    addAndMakeVisible(masterScButton);

    themeButton.setComponentID("themeBtn");
    themeButton.setButtonText(uiCtx.palette.name);
    themeButton.setTooltip("Switch Hardware Theme (18 skins) — Click: Next | Shift+Click: Pick from Menu");
    themeButton.onClick = [this] {
        auto applyThemeIdx = [this](int idx) {
            processorRef.setBuiltinTheme(idx);
            UserPrefs::saveTheme(idx, SpaceColours::NUM_THEMES);
            syncInstanceThemeFromProcessor(true);
        };
        if (juce::ModifierKeys::currentModifiers.isShiftDown())
        {
            juce::PopupMenu menu;
            const int cur = uiCtx.themeIdx;
            for (int i = 0; i < SpaceColours::NUM_THEMES; ++i)
                menu.addItem(i + 1, SpaceColours::builtinTheme(i).name, true, i == cur);
            juce::Component::SafePointer<OldSchoolBoxView> safeThis(this);
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&themeButton),
                [safeThis](int res) {
                    if (safeThis == nullptr || res <= 0) return;
                    const int idx = res - 1;
                    safeThis->processorRef.setBuiltinTheme(idx);
                    UserPrefs::saveTheme(idx, SpaceColours::NUM_THEMES);
                    safeThis->syncInstanceThemeFromProcessor(true);
                });
        }
        else
        {
            const int cur = uiCtx.themeIdx < 0 ? 0 : uiCtx.themeIdx;
            applyThemeIdx((cur + 1) % SpaceColours::NUM_THEMES);
        }
    };
    addChildComponent(themeButton);

    vizButton.setComponentID("vizBtn");
    vizButton.setButtonText(SpaceColours::vizModeName(SpaceColours::vizMode()));
    vizButton.setTooltip("Beat-Synced Visual FX (OFF by default — requires safety confirmation)");
    vizButton.onClick = [this] {
        const int nextM = (SpaceColours::vizMode() + 1) % SpaceColours::NUM_VIZ_MODES;
        if (nextM > SpaceColours::VIZ_OFF && !UserPrefs::load().vizDisclaimerAccepted)
        {
            juce::Component::SafePointer<OldSchoolBoxView> safeThis(this);
            showVizDisclaimerAndApply(this, [safeThis, nextM] {
                UserPrefs::saveVizDisclaimerAccepted(true);
                if (safeThis != nullptr)
                {
                    SpaceColours::vizMode() = nextM;
                    safeThis->vizButton.setButtonText(SpaceColours::vizModeName(nextM));
                    UserPrefs::saveVizMode(nextM);
                    safeThis->stepGrid.repaint();
                    safeThis->repaint();
                }
            });
        }
        else
        {
            SpaceColours::vizMode() = nextM;
            vizButton.setButtonText(SpaceColours::vizModeName(nextM));
            UserPrefs::saveVizMode(nextM);
            stepGrid.repaint();
            repaint();
        }
    };
    addChildComponent(vizButton);

    syncButton.onClick = [this] {
        auto* param = processorRef.apvts.getRawParameterValue(ParamId::DELAY_SYNC);
        const int cur = static_cast<int>(param->load());
        const int next = (cur + 1) % 7;
        processorRef.apvts.getParameter(ParamId::DELAY_SYNC)
            ->setValueNotifyingHost(static_cast<float>(next) / 6.0f);
        updateSyncLabel();
    };
    addAndMakeVisible(syncButton);
    updateSyncLabel();

    // ── Scenes A/B/C/D + REVERT + QNT ──
    static const char* sceneLabels[] = { "A", "B", "C", "D" };
    for (int i = 0; i < Scenes::COUNT; ++i)
    {
        sceneButtons[idx(i)].setButtonText(sceneLabels[i]);
        sceneButtons[idx(i)].setTooltip(
            juce::String("Scene ") + sceneLabels[i]
          + " (Q/W/E/R) — Click: quantized switch | Shift+Click: save | Alt+Click: REVERT");
        sceneButtons[idx(i)].onClick = [this, i] {
            const auto mods = juce::ModifierKeys::currentModifiers;
            if (mods.isShiftDown() || mods.isCommandDown())
            {
                {
                    const juce::SpinLock::ScopedLockType sl(processorRef.sceneDataLock);
                    Scenes::capture(processorRef.scenes[idx(i)], processorRef.sequencer);
                }
                processorRef.captureSceneParams(i);
                syncAllGhosts();
                refreshSceneVisuals();
            }
            else if (mods.isAltDown())
            {
                if (processorRef.sequencer.isPlaying.load(std::memory_order_acquire)
                    && processorRef.sequencer.quantizeMode.load(std::memory_order_relaxed) > 0)
                {
                    processorRef.sequencer.queuedScene.store(i, std::memory_order_release);
                    processorRef.sequencer.revertQueued.store(true, std::memory_order_release);
                }
                else
                {
                    {
                        const juce::SpinLock::ScopedLockType sl(processorRef.sceneDataLock);
                        Scenes::apply(processorRef.scenes[idx(i)], processorRef.sequencer);
                    }
                    processorRef.sequencer.activeScene.store(i, std::memory_order_release);
                    processorRef.sequencer.fillStartBar.store(-1, std::memory_order_release);
                    processorRef.applySceneParams(i);
                    syncAllGhosts();
                    stepGrid.repaint();
                    proHudOverlay.refreshFromExternalChange();
                }
                refreshSceneVisuals();
            }
            else
            {
                const int active = processorRef.sequencer.activeScene.load(std::memory_order_acquire);
                const bool playing = processorRef.sequencer.isPlaying.load(std::memory_order_acquire);
                const int  qnt     = processorRef.sequencer.quantizeMode.load(std::memory_order_relaxed);
                if (i == active)
                    processorRef.sequencer.queuedScene.store(-1, std::memory_order_release);
                else if (playing && qnt > 0)
                    processorRef.sequencer.queuedScene.store(i, std::memory_order_release);
                else
                {
                    {
                        const juce::SpinLock::ScopedLockType sl(processorRef.sceneDataLock);
                        Scenes::apply(processorRef.scenes[idx(i)], processorRef.sequencer);
                    }
                    processorRef.sequencer.activeScene.store(i, std::memory_order_release);
                    processorRef.sequencer.queuedScene.store(-1, std::memory_order_release);
                    processorRef.sequencer.fillStartBar.store(-1, std::memory_order_release);
                    processorRef.applySceneParams(i);
                    syncAllGhosts();
                    stepGrid.repaint();
                    proHudOverlay.refreshFromExternalChange();
                }
                refreshSceneVisuals();
            }
        };
        addAndMakeVisible(sceneButtons[idx(i)]);
    }

    revertButton.setButtonText("REVERT");
    revertButton.setTooltip("Snap-Back / Panic Reload (V)");
    revertButton.onClick = [this] {
        const int active = processorRef.sequencer.activeScene.load(std::memory_order_acquire);
        if (processorRef.sequencer.isPlaying.load(std::memory_order_acquire)
            && processorRef.sequencer.quantizeMode.load(std::memory_order_relaxed) > 0)
        {
            processorRef.sequencer.revertQueued.store(true, std::memory_order_release);
        }
        else
        {
            {
                const juce::SpinLock::ScopedLockType sl(processorRef.sceneDataLock);
                Scenes::apply(processorRef.scenes[idx(active)], processorRef.sequencer);
            }
            processorRef.applySceneParams(active);
            syncAllGhosts();
            stepGrid.repaint();
            proHudOverlay.refreshFromExternalChange();
        }
        refreshSceneVisuals();
    };
    addAndMakeVisible(revertButton);

    auto updateQntLabel = [this] {
        static const char* kQnt[4] = { "OFF", "1/4", "1B", "1/2B" };
        const int m = std::clamp(processorRef.sequencer.quantizeMode.load(std::memory_order_relaxed), 0, 3);
        qntButton.setButtonText(kQnt[m]);
        lastDisplayedQntMode = m;
    };
    qntButton.setTooltip("Live Quantize for Scenes, Mutes & Quick-Slots: 1B / 1/2B / 1/4 / OFF | Right-Click: Mute Groups");
    qntButton.addMouseListener(this, false);
    qntButton.onClick = [this, updateQntLabel] {
        // Musical cycle order preserving legacy enum values: OFF(0) -> 1/4(1) -> 1/2B(3) -> 1B(2) -> OFF(0)
        static constexpr int kNextQnt[4] = { 1, 3, 0, 2 };
        const int cur = std::clamp(processorRef.sequencer.quantizeMode.load(std::memory_order_relaxed), 0, 3);
        processorRef.sequencer.quantizeMode.store(kNextQnt[cur], std::memory_order_release);
        updateQntLabel();
    };
    updateQntLabel();
    addAndMakeVisible(qntButton);

    dragWavButton.setButtonText("EXPORT>");
    dragWavButton.setTooltip("Drag: Drop 4-Bar 24-bit Master WAV into DAW | Click / Right-click: Export WAV / MIDI / 10 Stems");
    dragWavButton.addMouseListener(this, false);
    dragWavButton.onClick = [this] { showExportMenu(); };
    dragWavButton.onGenerateFile = [this] {
        return processorRef.exportMasterWav4Bars(processorRef.getSampleRateSafe());
    };
    addAndMakeVisible(dragWavButton);

    dragMidiButton.setButtonText("MID>");
    dragMidiButton.setVisible(false);
    addChildComponent(dragMidiButton);

    undoButton.setButtonText("UNDO");
    undoButton.setTooltip("Undo last sequencer edit (Cmd+Z)");
    undoButton.onClick = [this] {
        if (processorRef.sequencerUndo.undo(processorRef.sequencer))
        {
            stepGrid.repaint();
            proHudOverlay.refreshFromExternalChange();
            refreshSceneVisuals();
        }
    };
    addAndMakeVisible(undoButton);

    redoButton.setButtonText("REDO");
    redoButton.setTooltip("Redo sequencer edit (Shift+Cmd+Z)");
    redoButton.onClick = [this] {
        if (processorRef.sequencerUndo.redo(processorRef.sequencer))
        {
            stepGrid.repaint();
            proHudOverlay.refreshFromExternalChange();
            refreshSceneVisuals();
        }
    };
    addAndMakeVisible(redoButton);

    helpButton.setButtonText("?");
    helpButton.setTooltip("Gestures & keyboard shortcuts cheatsheet");
    helpButton.onClick = [this] {
        auto sheet = std::make_unique<HelpCheatsheet>();
        juce::CallOutBox::launchAsynchronously(std::move(sheet),
            helpButton.getScreenBounds(), nullptr);
    };
    addAndMakeVisible(helpButton);

    settingsButton.setComponentID("sysBtn");
    settingsButton.setButtonText("");
    settingsButton.setTooltip("System & View: MIDI In/Out, 11 CC Presets, 18 Themes + Custom .osbtheme, 3 Knob Styles, 5 Visual FX");
    settingsButton.onClick = [this] {
        juce::PopupMenu menu;
        const bool midiOn = processorRef.apvts.getRawParameterValue(ParamId::MIDI_OUT)->load() > 0.5f;
        menu.addSectionHeader("MIDI & HARDWARE");

        juce::Array<juce::MidiDeviceInfo> midiInDevices;
       #if OSB_HAS_STANDALONE_HOLDER
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
        {
            midiInDevices = juce::MidiInput::getAvailableDevices();
            juce::PopupMenu midiInMenu;
            int activeInCount = 0;
            if (midiInDevices.isEmpty())
            {
                midiInMenu.addItem(697, "(No MIDI Input Devices Found)", false, false);
            }
            else
            {
                const int nDevs = std::min(midiInDevices.size(), 90);
                for (int i = 0; i < nDevs; ++i)
                {
                    const auto& dev = midiInDevices[i];
                    const bool enabled = holder->deviceManager.isMidiInputDeviceEnabled(dev.identifier);
                    if (enabled) ++activeInCount;
                    midiInMenu.addItem(1000 + i, dev.name, true, enabled);
                }
            }
            midiInMenu.addSeparator();
            midiInMenu.addItem(698, "Auto-Connect New MIDI Inputs", true, autoConnectMidiIn);
            midiInMenu.addItem(699, "Audio / MIDI Settings...");
            menu.addSubMenu("MIDI Input Devices (" + juce::String(activeInCount) + " active)", midiInMenu);
        }
        else
       #endif
        {
            menu.addItem(699, "MIDI In: Routed from DAW Host", false, false);
        }

        menu.addItem(1, "MIDI Out (Sequence External Gear)", true, midiOn);

        juce::PopupMenu ccMenu;
        for (int id = 1; id <= MidiControllerPresets::NUM_PRESETS; ++id)
            ccMenu.addItem(100 + id, MidiControllerPresets::presetName(id));
        ccMenu.addSeparator();
        ccMenu.addItem(199, "Clear All MIDI CC Mappings");
        const auto curMaps = processorRef.midiLearn.serializeMappings();
        const int mapCount = curMaps.isEmpty() ? 0 : (juce::StringArray::fromTokens(curMaps, ",", "").size());
        menu.addSubMenu("MIDI Controller CC Presets (" + juce::String(mapCount) + " mapped)", ccMenu);

        menu.addSeparator();
        menu.addSectionHeader("APPEARANCE");
        juce::PopupMenu themeMenu;
        const int curTheme = uiCtx.themeIdx;
        for (int i = 0; i < SpaceColours::NUM_THEMES; ++i)
            themeMenu.addItem(200 + i, SpaceColours::builtinTheme(i).name, true, i == curTheme);

        // User custom .osbtheme files from ~/Documents/OldSchoolBox/Themes/
        const auto themesDir = UserPrefs::userThemesDir();
        juce::Array<juce::File> userThemeFiles;
        if (themesDir.isDirectory())
        {
            themesDir.findChildFiles(userThemeFiles, juce::File::findFiles, false, "*.osbtheme");
            userThemeFiles.sort();
            if (!userThemeFiles.isEmpty())
            {
                themeMenu.addSeparator();
                themeMenu.addSectionHeader("USER THEMES (.osbtheme)");
                const int nUser = std::min(userThemeFiles.size(), 40);
                for (int u = 0; u < nUser; ++u)
                {
                    const auto uName = userThemeFiles[u].getFileNameWithoutExtension();
                    themeMenu.addItem(500 + u, uName, true, curTheme < 0 && uiCtx.palette.name == uName);
                }
            }
        }
        themeMenu.addSeparator();
        themeMenu.addItem(290, "Import Theme (.osbtheme)...");
        themeMenu.addItem(291, "Export Current Theme (.osbtheme)...");
        themeMenu.addItem(292, "Open Themes Folder");
        menu.addSubMenu("Hardware Theme (" + uiCtx.palette.name + ")", themeMenu);

        juce::PopupMenu knobMenu;
        const int curKnob = uiCtx.knobStyle;
        for (int k = 0; k < SpaceColours::NUM_KNOB_STYLES; ++k)
            knobMenu.addItem(400 + k, SpaceColours::knobStyleName(k), true, curKnob == k);
        menu.addSubMenu("Knob Style (" + juce::String(SpaceColours::knobStyleName(curKnob)) + ")", knobMenu);

        juce::PopupMenu vizMenu;
        const int curViz = SpaceColours::vizMode();
        vizMenu.addSectionHeader("STUDIO & LIVE (READABLE)");
        for (int v = 0; v <= SpaceColours::VIZ_RAVE; ++v)
            vizMenu.addItem(300 + v, SpaceColours::vizModeName(v), true, curViz == v);
        vizMenu.addSeparator();
        vizMenu.addSectionHeader("SOUND SYSTEM / CONTROLLER");
        vizMenu.addItem(300 + SpaceColours::VIZ_STROBE, SpaceColours::vizModeName(SpaceColours::VIZ_STROBE), true, curViz == SpaceColours::VIZ_STROBE);
        vizMenu.addItem(300 + SpaceColours::VIZ_NEG_KICK, SpaceColours::vizModeName(SpaceColours::VIZ_NEG_KICK), true, curViz == SpaceColours::VIZ_NEG_KICK);
        menu.addSubMenu("Visual FX (" + juce::String(SpaceColours::vizModeName(curViz)) + ")", vizMenu);

        juce::Component::SafePointer<OldSchoolBoxView> safeThis(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&settingsButton),
            [safeThis, userThemeFiles, midiInDevices](int r)
            {
                if (safeThis == nullptr || r == 0) return;
               #if OSB_HAS_STANDALONE_HOLDER
                if (r >= 1000 && r < 1000 + midiInDevices.size())
                {
                    if (auto* holder = juce::StandalonePluginHolder::getInstance())
                    {
                        const auto& dev = midiInDevices[r - 1000];
                        const bool enabled = holder->deviceManager.isMidiInputDeviceEnabled(dev.identifier);
                        holder->deviceManager.setMidiInputDeviceEnabled(dev.identifier, !enabled);
                        holder->saveAudioDeviceState();
                    }
                    return;
                }
                if (r == 698)
                {
                    safeThis->autoConnectMidiIn = !safeThis->autoConnectMidiIn;
                    UserPrefs::saveAutoConnectMidiIn(safeThis->autoConnectMidiIn);
                    safeThis->knownMidiInputs = juce::MidiInput::getAvailableDevices();
                    safeThis->midiPollTick = 0;
                    return;
                }
                if (r == 699)
                {
                    if (auto* holder = juce::StandalonePluginHolder::getInstance())
                        holder->showAudioSettingsDialog();
                    return;
                }
               #endif
                if (r == 1)
                {
                    if (auto* mp = safeThis->processorRef.apvts.getParameter(ParamId::MIDI_OUT))
                    {
                        const bool cur = mp->getValue() > 0.5f;
                        mp->setValueNotifyingHost(cur ? 0.0f : 1.0f);
                    }
                }
                else if (r >= 101 && r <= 100 + MidiControllerPresets::NUM_PRESETS)
                {
                    MidiControllerPresets::apply(safeThis->processorRef.midiLearn,
                        static_cast<MidiControllerPresets::PresetId>(r - 100));
                }
                else if (r == 199)
                {
                    safeThis->processorRef.midiLearn.deserializeMappings("");
                }
                else if (r >= 200 && r < 200 + SpaceColours::NUM_THEMES)
                {
                    safeThis->processorRef.setBuiltinTheme(r - 200);
                    UserPrefs::saveTheme(r - 200, SpaceColours::NUM_THEMES);
                    safeThis->syncInstanceThemeFromProcessor(true);
                }
                else if (r >= 500 && r < 500 + userThemeFiles.size())
                {
                    const auto f = userThemeFiles[r - 500];
                    const auto jsonText = f.loadFileAsString();
                    SpaceColours::ThemePalette testPal;
                    if (SpaceColours::paletteFromJson(jsonText, testPal))
                    {
                        safeThis->processorRef.setCustomTheme(testPal.name, jsonText);
                        safeThis->syncInstanceThemeFromProcessor(true);
                    }
                }
                else if (r == 290)
                {
                    auto dir = UserPrefs::userThemesDir();
                    dir.createDirectory();
                    safeThis->themeChooser = std::make_unique<juce::FileChooser>(
                        "Import OldSchoolBox Theme (.osbtheme)", dir, "*.osbtheme;*.json");
                    safeThis->themeChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                        [safeThis](const juce::FileChooser& fc) {
                            if (safeThis == nullptr) return;
                            const auto f = fc.getResult();
                            if (!f.existsAsFile()) return;
                            const auto jsonText = f.loadFileAsString();
                            SpaceColours::ThemePalette pal;
                            if (SpaceColours::paletteFromJson(jsonText, pal))
                            {
                                safeThis->processorRef.setCustomTheme(pal.name, jsonText);
                                safeThis->syncInstanceThemeFromProcessor(true);
                            }
                        });
                }
                else if (r == 291)
                {
                    auto dir = UserPrefs::userThemesDir();
                    dir.createDirectory();
                    const auto safeName = safeThis->uiCtx.palette.name.replaceCharacters(" /\\:*?\"<>|", "___________");
                    safeThis->themeChooser = std::make_unique<juce::FileChooser>(
                        "Export Current Theme (.osbtheme)",
                        dir.getChildFile(safeName + ".osbtheme"), "*.osbtheme");
                    safeThis->themeChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                        [safeThis](const juce::FileChooser& fc) {
                            if (safeThis == nullptr) return;
                            auto f = fc.getResult();
                            if (f == juce::File{}) return;
                            if (!f.hasFileExtension(".osbtheme"))
                                f = f.withFileExtension(".osbtheme");
                            f.replaceWithText(SpaceColours::paletteToJson(safeThis->uiCtx.palette));
                        });
                }
                else if (r == 292)
                {
                    auto dir = UserPrefs::userThemesDir();
                    dir.createDirectory();
                    dir.revealToUser();
                }
                else if (r >= 400 && r < 400 + SpaceColours::NUM_KNOB_STYLES)
                {
                    safeThis->processorRef.setKnobStyle(r - 400);
                    UserPrefs::saveKnobStyle(r - 400);
                    safeThis->syncInstanceThemeFromProcessor(true);
                }
                else if (r >= 300 && r < 300 + SpaceColours::NUM_VIZ_MODES)
                {
                    const int targetViz = r - 300;
                    if (targetViz > SpaceColours::VIZ_OFF && !UserPrefs::load().vizDisclaimerAccepted)
                    {
                        showVizDisclaimerAndApply(safeThis.getComponent(), [safeThis, targetViz] {
                            UserPrefs::saveVizDisclaimerAccepted(true);
                            if (safeThis != nullptr)
                            {
                                SpaceColours::vizMode() = targetViz;
                                UserPrefs::saveVizMode(targetViz);
                                safeThis->stepGrid.repaint();
                                safeThis->repaint();
                            }
                        });
                    }
                    else
                    {
                        SpaceColours::vizMode() = targetViz;
                        UserPrefs::saveVizMode(targetViz);
                        safeThis->stepGrid.repaint();
                    }
                }
                safeThis->repaint();
            });
    };
    addAndMakeVisible(settingsButton);

    updateDownloadUrl = UpdateChecker::kReleasesPageUrl;
    updateButton.setButtonText(juce::String("v") + ProjectInfo::versionString);
    updateButton.setTooltip(juce::String("OldSchoolBox v") + ProjectInfo::versionString
                            + " — click to open Releases (" + UpdateChecker::expectedAssetSubstring() + ")");
    updateButton.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
    updateButton.setColour(juce::TextButton::textColourOffId, SpaceColours::txtDim());
    updateButton.onClick = [this] {
        juce::URL(updateDownloadUrl).launchInDefaultBrowser();
    };
    addAndMakeVisible(updateButton);

    {
        juce::Component::SafePointer<OldSchoolBoxView> safeThis(this);
        UpdateChecker::startCheckAsync(ProjectInfo::versionString, [safeThis](const UpdateChecker::Result& res) {
            if (safeThis == nullptr || !res.valid || !res.updateAvailable)
                return;
            safeThis->updateDownloadUrl = res.downloadUrl;
            safeThis->updateButton.setButtonText("^ " + res.latestTag);
            safeThis->updateButton.setTooltip("Update available: " + res.latestTag
                                              + " — click to download (" + UpdateChecker::expectedAssetSubstring() + ")");
            const auto col = SpaceColours::themed(SpaceColours::neonYellow);
            safeThis->updateButton.setColour(juce::TextButton::textColourOffId, col);
            safeThis->updateButton.setColour(juce::TextButton::buttonColourId, col.withAlpha(0.16f));
            safeThis->updateButton.repaint();
        });
    }

    fillButton.setButtonText("FILL");
    fillButton.setTooltip("Fill — Click/F: 1-bar Smart Fill (4 variants, respects mutes) | Right-Click: Roll Mode | Shift+F: Hold Roll");
    fillButton.addMouseListener(this, false);
    fillButton.onClick = [this] {
        auto& seq = processorRef.sequencer;
        if (seq.fillStartBar.load(std::memory_order_acquire) < 0)
        {
            const juce::SpinLock::ScopedLockType sl(processorRef.sceneDataLock);
            Scenes::capture(processorRef.preFillSnapshot, seq);
        }
        const int64_t cb = seq.currentBar.load(std::memory_order_acquire);
        seq.fillStartBar.store(cb + 1, std::memory_order_release);
    };
    addAndMakeVisible(fillButton);

    initButton.setButtonText("PRESET");
    initButton.setTooltip("Init / User & Factory Presets");
    initButton.onClick = [this] {
        juce::PopupMenu menu;
        menu.addItem(1, "Init (clear all)");
        menu.addSeparator();
        menu.addSectionHeader("User Presets (.osb)");
        menu.addItem(9001, "Save User Preset (.osb)...");
        menu.addItem(9002, "Load User Preset (.osb)...");
        menu.addItem(9003, "Open Presets Folder");

        juce::Array<juce::File> userFiles;
        const auto presetsDir = UserPrefs::userPresetsDir();
        if (presetsDir.isDirectory())
        {
            userFiles = presetsDir.findChildFiles(juce::File::findFiles, false, "*.osb");
            userFiles.sort();
            if (!userFiles.isEmpty())
            {
                menu.addSeparator();
                for (int i = 0; i < userFiles.size() && i < 64; ++i)
                    menu.addItem(9100 + i, userFiles[i].getFileNameWithoutExtension());
            }
        }

        menu.addSeparator();
        menu.addSectionHeader("Factory Presets");
        const auto& presets = FactoryPresets::all();
        for (size_t i = 0; i < presets.size(); ++i)
            menu.addItem(static_cast<int>(i + 2), presets[i].name);

        juce::Component::SafePointer<OldSchoolBoxView> safeThis(this);
        menu.showMenuAsync(
            juce::PopupMenu::Options().withTargetComponent(&initButton),
            [safeThis, userFiles, presetsDir](int result)
            {
                if (safeThis == nullptr || result == 0) return;
                if (result == 9001)
                {
                    presetsDir.createDirectory();
                    safeThis->ioChooser = std::make_unique<juce::FileChooser>(
                        "Save OldSchoolBox User Preset",
                        presetsDir.getChildFile("OldSchoolBox_Preset.osb"),
                        "*.osb");
                    safeThis->ioChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                        [safeThis](const juce::FileChooser& fc)
                        {
                            if (safeThis == nullptr) return;
                            auto f = fc.getResult();
                            if (f == juce::File{}) return;
                            if (!f.hasFileExtension(".osb"))
                                f = f.withFileExtension(".osb");
                            juce::MemoryBlock mb;
                            safeThis->processorRef.getStateInformation(mb);
                            f.replaceWithData(mb.getData(), mb.getSize());
                        });
                    return;
                }
                if (result == 9002)
                {
                    safeThis->ioChooser = std::make_unique<juce::FileChooser>(
                        "Load OldSchoolBox User Preset",
                        presetsDir.isDirectory() ? presetsDir : juce::File::getSpecialLocation(juce::File::userDocumentsDirectory),
                        "*.osb");
                    safeThis->ioChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                        [safeThis](const juce::FileChooser& fc)
                        {
                            if (safeThis == nullptr) return;
                            const auto f = fc.getResult();
                            if (!f.existsAsFile()) return;
                            juce::MemoryBlock mb;
                            if (f.loadFileAsData(mb) && mb.getSize() > 0)
                            {
                                safeThis->processorRef.setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
                                safeThis->syncAllGhosts();
                                safeThis->stepGrid.repaint();
                                safeThis->proHudOverlay.refreshFromExternalChange();
                                safeThis->refreshSceneVisuals();
                                safeThis->repaint();
                            }
                        });
                    return;
                }
                if (result == 9003)
                {
                    presetsDir.createDirectory();
                    presetsDir.revealToUser();
                    return;
                }
                if (result >= 9100 && result < 9100 + userFiles.size())
                {
                    const auto f = userFiles[result - 9100];
                    juce::MemoryBlock mb;
                    if (f.existsAsFile() && f.loadFileAsData(mb) && mb.getSize() > 0)
                    {
                        safeThis->processorRef.setStateInformation(mb.getData(), static_cast<int>(mb.getSize()));
                        safeThis->syncAllGhosts();
                        safeThis->stepGrid.repaint();
                        safeThis->proHudOverlay.refreshFromExternalChange();
                        safeThis->refreshSceneVisuals();
                        safeThis->repaint();
                    }
                    return;
                }
                auto& seq = safeThis->processorRef.sequencer;
                safeThis->processorRef.sequencerUndo.push(seq);
                if (result == 1)
                {
                    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
                    {
                        seq.clearChannel(ch);
                        seq.setPatternLength(ch, 16);
                        seq.autoVar[idx(ch)].store(false, std::memory_order_release);
                        seq.mute[idx(ch)].store(false, std::memory_order_release);
                        seq.solo[idx(ch)].store(false, std::memory_order_release);
                        seq.humanize[idx(ch)].store(false, std::memory_order_release);
                        for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
                        {
                            seq.setVelocity(ch, s, 100);
                            seq.setProbability(ch, s, 100);
                            seq.setMicroTiming(ch, s, 0);
                        }
                    }
                    for (int bi = 0; bi < 2; ++bi)
                    {
                        seq.setBassSlidePattern(bi, 0);
                        seq.setBassAccentPattern(bi, 0);
                        seq.setBassOctUpPattern(bi, 0);
                        seq.setBassOctDownPattern(bi, 0);
                    }
                }
                else
                {
                    const auto& preset = FactoryPresets::all()[static_cast<size_t>(result - 2)];
                    // Reset live solo/mute/autoVar/insert/slotFX/LFO/sampler/spiral overrides so the
                    // Factory Preset plays its full calibrated mix (not default Kick-only Solo!).
                    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
                    {
                        seq.mute[static_cast<size_t>(ch)].store(false, std::memory_order_relaxed);
                        seq.solo[static_cast<size_t>(ch)].store(false, std::memory_order_relaxed);
                        seq.autoVar[static_cast<size_t>(ch)].store(false, std::memory_order_relaxed);
                    }
                    safeThis->processorRef.channelFx.setMask(0, 0);
                    safeThis->processorRef.channelFx.setMask(1, 0);
                    for (int s = 0; s < SlotOneShotFx::NUM_SLOTS; ++s)
                    {
                        auto& cfg = safeThis->processorRef.slotFx.config[static_cast<size_t>(s)];
                        cfg.type.store(SlotOneShotFx::Off, std::memory_order_release);
                        cfg.held.store(false, std::memory_order_release);
                    }
                    for (int ch = 0; ch < BeatLfoBank::NUM_CH; ++ch)
                        safeThis->processorRef.beatLfo.channels[BeatLfoBank::idx(ch)].enabled.store(false, std::memory_order_relaxed);
                    for (int d = 0; d < 2; ++d)
                    {
                        safeThis->processorRef.samplerMute[static_cast<size_t>(d)].store(false, std::memory_order_relaxed);
                        safeThis->processorRef.samplerSolo[static_cast<size_t>(d)].store(false, std::memory_order_relaxed);
                    }
                    for (auto* sb : { &safeThis->processorRef.chaosBus, &safeThis->processorRef.chaosBusB })
                    {
                        sb->stopAllPads();
                        sb->loopMode.store(0, std::memory_order_relaxed);
                        for (int padI = 0; padI < ChaosSampleBus::NUM_PADS; ++padI)
                        {
                            sb->pads[static_cast<size_t>(padI)].seqPattern.store(0, std::memory_order_relaxed);
                            sb->pads[static_cast<size_t>(padI)].loopEnabled.store(false, std::memory_order_relaxed);
                        }
                    }
                    safeThis->processorRef.spiralFx.setLatched(false);
                    Scenes::apply(preset.snapshot, seq);
                    FactoryPresets::applyParams(preset, safeThis->processorRef.apvts);
                }
                {
                    const juce::SpinLock::ScopedLockType sl(safeThis->processorRef.sceneDataLock);
                    for (auto& sc : safeThis->processorRef.scenes)
                        Scenes::capture(sc, seq);
                }
                for (int si = 0; si < Scenes::COUNT; ++si)
                    safeThis->processorRef.captureSceneParams(si);
                seq.activeScene.store(0, std::memory_order_release);
                seq.queuedScene.store(-1, std::memory_order_release);
                seq.fillStartBar.store(-1, std::memory_order_release);
                safeThis->syncAllGhosts();
                safeThis->stepGrid.repaint();
                safeThis->proHudOverlay.refreshFromExternalChange();
                safeThis->refreshSceneVisuals();
            });
    };
    addAndMakeVisible(initButton);

    midiOutButton.setButtonText("MIDI");
    midiOutButton.setTooltip("MIDI Out — sequence external gear (Left-click) | Controller CC Presets (Right-click)");
    midiOutButton.setClickingTogglesState(true);
    midiOutButton.addMouseListener(this, false);
    midiOutAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        p.apvts, ParamId::MIDI_OUT, midiOutButton);
    addChildComponent(midiOutButton);

    tightButton.setButtonText("TIGHT");
    tightButton.setTooltip("Tight Bass — lower mono fold (150 Hz) + master low-cut HP @ 40 Hz");
    tightButton.setClickingTogglesState(true);
    tightAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        p.apvts, ParamId::TIGHT, tightButton);
    addAndMakeVisible(tightButton);

    autoButton.setButtonText("AUTO");
    autoButton.setTooltip("Auto Mode — cruise control pattern evolution");
    autoButton.setClickingTogglesState(true);
    autoAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(
        p.apvts, ParamId::AUTO_ENABLE, autoButton);
    addAndMakeVisible(autoButton);

    autoMutKnob = std::make_unique<DjKnob>(ParamId::AUTO_MUTATION, &p.apvts, &p.midiLearn, "AUTO MUT");
    autoMutKnob->setTooltip("Auto Mutation rate");
    autoMutKnob->setColour(juce::Slider::rotarySliderFillColourId, SpaceColours::neonYellow);
    autoMutKnob->setPopupDisplayEnabled(false, false, nullptr);
    autoMutAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        p.apvts, ParamId::AUTO_MUTATION, *autoMutKnob);
    addAndMakeVisible(*autoMutKnob);

    autoDriftKnob = std::make_unique<DjKnob>(ParamId::AUTO_DRIFT, &p.apvts, &p.midiLearn, "AUTO DRF");
    autoDriftKnob->setTooltip("Auto Drift pull-back to anchor");
    autoDriftKnob->setColour(juce::Slider::rotarySliderFillColourId, SpaceColours::neonYellow);
    autoDriftKnob->setPopupDisplayEnabled(false, false, nullptr);
    autoDriftAttachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
        p.apvts, ParamId::AUTO_DRIFT, *autoDriftKnob);
    addAndMakeVisible(*autoDriftKnob);

    refreshSceneVisuals();
    syncAllGhosts();

    bootStartMs = juce::Time::getMillisecondCounterHiRes();
    autoConnectMidiIn = UserPrefs::load().autoConnectMidiIn;
   #if OSB_HAS_STANDALONE_HOLDER
    if (auto* holder = juce::StandalonePluginHolder::getInstance())
    {
        // Seed known inputs so startup preserves any manually enabled/disabled ports;
        // only apply MidiCam preset if MidiCam is already enabled and no CC map exists.
        knownMidiInputs = juce::MidiInput::getAvailableDevices();
        if (autoConnectMidiIn)
        {
            for (const auto& d : knownMidiInputs)
            {
                const bool isMidiCam = d.name.containsIgnoreCase("OldSchoolBox Webcam")
                                    || d.name.containsIgnoreCase("MidiCam");
                if (isMidiCam && holder->deviceManager.isMidiInputDeviceEnabled(d.identifier)
                    && processorRef.midiLearn.serializeMappings().isEmpty())
                {
                    MidiControllerPresets::apply(processorRef.midiLearn,
                        MidiControllerPresets::PresetId::MidiCamDj);
                    MusicalUnits::hud().text = "MIDICAM DJ PRESET LOADED (39 CC)";
                    MusicalUnits::hud().activeParamId.clear();
                }
            }
        }
    }
   #endif
    for (auto* child : getChildren())
        if (auto* btn = dynamic_cast<juce::Button*>(child))
            btn->setWantsKeyboardFocus(false);

    updateMasterFaceVisibility();
    syncInstanceThemeFromProcessor(true);
    setSize(baseWidth(), baseHeight());
    startTimerHz(60);
}

OldSchoolBoxView::~OldSchoolBoxView()
{
    setComponentEffect(nullptr);
    if (masterVolFader) masterVolFader->removeMouseListener(this);
    if (chaosVolFader)  chaosVolFader->removeMouseListener(this);
    if (chaosBVolFader) chaosBVolFader->removeMouseListener(this);
    for (int d = 0; d < 2; ++d)
    {
        samplerFxBtn[d].removeMouseListener(this);
        samplerDuckBtn[d].removeMouseListener(this);
    }
    masterLimButton.removeMouseListener(this);
    qntButton.removeMouseListener(this);
    fillButton.removeMouseListener(this);
    dragWavButton.removeMouseListener(this);
    midiOutButton.removeMouseListener(this);
    stopTimer();
    setLookAndFeel(nullptr);
}

juce::Rectangle<int> OldSchoolBoxView::patLenBoxRect() const
{
    // Right-aligned inside the 3U CORE HUD header (y = TITLE_H + 148..178)
    return { StepGrid::CORE_X + StepGrid::CORE_W - 158, TITLE_H + 154, 112, 18 };
}

void OldSchoolBoxView::toggleProHud(bool open)
{
    if (open)
        proHudOverlay.setSelectedChannel(stepGrid.getSelectedChannel());
    stepGrid.setOccludedByOverlay(open);
    proHudOverlay.setVisible(open);
    if (open)
        proHudOverlay.toFront(false);

    // Hide OldSchoolBoxView overlays that sit on top of StepGrid while PRO HUD is open
    const bool showCockpitOverlays = !open;
    qntButton.setVisible(showCockpitOverlays);
    revertButton.setVisible(showCockpitOverlays);
    for (auto& b : sceneButtons) b.setVisible(showCockpitOverlays);
    fillButton.setVisible(showCockpitOverlays);
    tightButton.setVisible(showCockpitOverlays);
    layoutChaosControls();
    if (!open) stepGrid.repaint();
}

void OldSchoolBoxView::layoutChaosControls()
{
    const bool inChaos = !proHudOverlay.isVisible() && (stepGrid.getCoreScreen() == StepGrid::CoreScreen::Sampler);
    const auto scr = stepGrid.mainScreenRect().translated(0, TITLE_H);

    chaosBankButton.setVisible(inChaos);
    chaosTrigButton.setVisible(inChaos);
    chaosLoopButton.setVisible(inChaos); // STOP ALL
    chaosRevButton.setVisible(false);    // Per-pad RV lives directly on each pad P1..P4
    chaosStutButton.setVisible(inChaos);
    chaosSpiralButton.setVisible(inChaos);
    chaosWavButton.setVisible(inChaos);

    if (inChaos)
    {
        chaosBankButton.setBounds(scr.getX() + 14,       scr.getY() + 30, 142, 24);
        chaosTrigButton.setBounds(scr.getX() + 162,      scr.getY() + 30, 48,  24);
        chaosWavButton.setBounds (scr.getRight() - 124,  scr.getY() + 30, 110, 24);

        // Clean 3-button deck FX strip below 4-Pad Mini-Sampler Bank (y = +242): STOP ALL | STUT | SPIRAL
        const int vibeY = scr.getY() + 242;
        const int wAll = scr.getWidth() - 28;
        const int gap = 8;
        const int bW = (wAll - gap * 2) / 3;
        chaosLoopButton.setBounds  (scr.getX() + 14,               vibeY, bW, 22);
        chaosStutButton.setBounds  (scr.getX() + 14 + bW + gap,    vibeY, bW, 22);
        chaosSpiralButton.setBounds(scr.getX() + 14 + (bW + gap) * 2, vibeY, wAll - (bW + gap) * 2, 22);
        updateChaosBankLabel();
    }
}

void OldSchoolBoxView::syncAllGhosts()
{
    const int active = std::clamp(processorRef.sequencer.activeScene.load(std::memory_order_acquire), 0, Scenes::COUNT - 1);
    const auto& saved = processorRef.sceneParams[idx(active)];
    if (!saved.isValid()) return;

    stepGrid.syncGhosts(processorRef.apvts, saved);
    auto syncOne = [&](DjKnob* k) {
        if (!k) return;
        const auto pid = k->getParamId();
        if (auto* p = processorRef.apvts.getParameter(pid))
        {
            float norm = p->getDefaultValue();
            for (int c = 0; c < saved.getNumChildren(); ++c)
            {
                const auto child = saved.getChild(c);
                if (child.getProperty("id").toString() == pid)
                {
                    norm = p->convertTo0to1(static_cast<float>(child.getProperty("value")));
                    break;
                }
            }
            k->setGhostNormalized(norm);
        }
    };
    for (auto& mk : masterKnobs) syncOne(mk.knob.get());
    for (auto& ck : chaosKnobs)  syncOne(ck.knob.get());
    for (auto& ck : chaosBKnobs) syncOne(ck.knob.get());
    syncOne(spiralDriveKnob.get());
    syncOne(autoMutKnob.get());
    syncOne(autoDriftKnob.get());
}

void OldSchoolBoxView::syncInstanceThemeFromProcessor(bool force)
{
    const uint32_t gen = processorRef.instanceThemeGen.load(std::memory_order_acquire);
    if (!force && gen == lastSyncedThemeGen)
        return;

    uiCtx.themeIdx   = processorRef.instanceThemeIdx.load(std::memory_order_acquire);
    uiCtx.knobStyle  = processorRef.instanceKnobStyle.load(std::memory_order_acquire);
    uiCtx.generation = gen;
    if (uiCtx.themeIdx < 0)
    {
        juce::String ctName, ctJson;
        processorRef.getCustomTheme(ctName, ctJson);
        if (!SpaceColours::paletteFromJson(ctJson, uiCtx.palette))
        {
            uiCtx.themeIdx = 0;
            uiCtx.palette  = SpaceColours::builtinTheme(0);
        }
    }
    else
    {
        uiCtx.palette = SpaceColours::builtinTheme(uiCtx.themeIdx);
    }

    lastSyncedThemeGen = gen;
    SpaceColours::ScopedContext ctxGuard(&uiCtx);
    themeButton.setButtonText(uiCtx.palette.name);
    const auto mCol = uiCtx.palette.masterAccent;
    for (auto& mk : masterKnobs)
        if (mk.knob) mk.knob->setColour(juce::Slider::rotarySliderFillColourId, mCol);
    if (masterVolFader) masterVolFader->setColour(juce::Slider::trackColourId, mCol);
    stepGrid.refreshThemeColors();
    stepGrid.repaint();
    repaint();
}

void OldSchoolBoxView::timerCallback()
{
    syncInstanceThemeFromProcessor(false);
    SpaceColours::ScopedContext ctxGuard(&uiCtx);
    auto& seq = processorRef.sequencer;

    // ── 5-Level Visual FX: Negative/X-Ray Controller-Only component filter ──
    {
        const int vizM = SpaceColours::vizMode();
        const float kp = processorRef.visualState.kickPulse.load(std::memory_order_relaxed);
        const bool playing = seq.isPlaying.load(std::memory_order_relaxed);

        float negStr = 0.0f;
        if (vizM == SpaceColours::VIZ_NEG_KICK)
            negStr = (kp > 0.35f) ? std::clamp((kp - 0.25f) * 1.65f, 0.0f, 1.0f) : 0.0f;

        negativeFx.strength = negStr;
        const bool wantAttach = (negStr > 0.02f);
        if (wantAttach != negativeEffectAttached)
        {
            setComponentEffect(wantAttach ? &negativeFx : nullptr);
            negativeEffectAttached = wantAttach;
        }
        if (vizM >= SpaceColours::VIZ_STROBE && (playing || kp > 0.05f || wantAttach))
            repaint();
    }
    const int active = seq.activeScene.load(std::memory_order_acquire);
    const int queued = seq.queuedScene.load(std::memory_order_acquire);
    const bool revQ  = seq.revertQueued.load(std::memory_order_acquire);
    const int64_t fb = seq.fillStartBar.load(std::memory_order_acquire);

    if (active != lastDrawnActive || queued != lastDrawnQueued || revQ != lastDrawnRevertQueued || fb != lastDrawnFillBar)
    {
        lastDrawnActive = active;
        lastDrawnQueued = queued;
        lastDrawnRevertQueued = revQ;
        lastDrawnFillBar = fb;
        refreshSceneVisuals();
    }

    const int syncDiv = static_cast<int>(processorRef.apvts.getRawParameterValue(ParamId::DELAY_SYNC)->load());
    if (syncDiv != lastDrawnSyncDiv)
    {
        lastDrawnSyncDiv = syncDiv;
        updateSyncLabel();
    }

    const int cBank = static_cast<int>(processorRef.apvts.getRawParameterValue(ParamId::CHAOS_BANK)->load());
    if (cBank != lastDrawnChaosBank)
    {
        const bool initialSync = (lastDrawnChaosBank < 0);
        lastDrawnChaosBank = cBank;
        if (initialSync)
            processorRef.chaosBus.syncPreviewFromPad(std::clamp(processorRef.chaosBus.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1));
        else
            processorRef.chaosBus.syncPreviewBank(cBank);
        if (activeSamplerDeck == 0) updateChaosBankLabel();
    }
    const int cBankB = static_cast<int>(processorRef.apvts.getRawParameterValue(ParamId::CHAOS_B_BANK)->load());
    if (cBankB != lastDrawnChaosBBank)
    {
        const bool initialSync = (lastDrawnChaosBBank < 0);
        lastDrawnChaosBBank = cBankB;
        if (initialSync)
            processorRef.chaosBusB.syncPreviewFromPad(std::clamp(processorRef.chaosBusB.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1));
        else
            processorRef.chaosBusB.syncPreviewBank(cBankB);
        if (activeSamplerDeck == 1) updateChaosBankLabel();
    }

    const float rawL = std::min(1.0f, processorRef.analyzer.getPeakL());
    const float rawR = std::min(1.0f, processorRef.analyzer.getPeakR());
    if (processorRef.masterClipping.load(std::memory_order_relaxed))
        masterClipLatched = true;
    const float clipVal = processorRef.apvts.getRawParameterValue(ParamId::MASTER_CLIP)->load();
    const juce::String clipTxt = (clipVal <= 0.01f) ? "CLP"
                               : (clipVal >= 0.95f) ? "MAX"
                                                    : ("C" + juce::String(static_cast<int>(std::lround(clipVal * 100.0f))));
    if (masterClipButton.getButtonText() != clipTxt)
        masterClipButton.setButtonText(clipTxt);
    if (masterClipButton.getToggleState() != (clipVal > 0.01f))
        masterClipButton.setToggleState(clipVal > 0.01f, juce::dontSendNotification);
    const float nyVal = processorRef.apvts.getRawParameterValue(ParamId::MASTER_COMP_MIX)->load();
    const juce::String nyTxt = "NY" + juce::String(static_cast<int>(std::lround(nyVal * 100.0f)));
    if (masterCompMixButton.getButtonText() != nyTxt)
        masterCompMixButton.setButtonText(nyTxt);
    if (masterCompMixButton.getToggleState() != (nyVal < 0.99f))
        masterCompMixButton.setToggleState(nyVal < 0.99f, juce::dontSendNotification);
    {
        const bool kSub = processorRef.killSubHeld.load(std::memory_order_relaxed);
        if (killSubButton.getToggleState() != kSub)
        {
            killSubButton.setToggleState(kSub, juce::dontSendNotification);
            killSubButton.repaint();
        }
    }
    for (int d = 0; d < 2; ++d)
    {
        const bool mOn = processorRef.samplerMute[static_cast<size_t>(d)].load(std::memory_order_relaxed);
        const bool sOn = processorRef.samplerSolo[static_cast<size_t>(d)].load(std::memory_order_relaxed);
        const bool fxOn = processorRef.slotFx.isSlotConfigured(OsbBus::COUNT + d);
        if (samplerMuteBtn[d].getToggleState() != mOn)
            samplerMuteBtn[d].setToggleState(mOn, juce::dontSendNotification);
        if (samplerSoloBtn[d].getToggleState() != sOn)
            samplerSoloBtn[d].setToggleState(sOn, juce::dontSendNotification);
        if (samplerFxBtn[d].getToggleState() != fxOn)
            samplerFxBtn[d].setToggleState(fxOn, juce::dontSendNotification);
    }
    masterMeterL = (rawL > masterMeterL) ? (masterMeterL + 0.65f * (rawL - masterMeterL)) : (masterMeterL * 0.88f);
    masterMeterR = (rawR > masterMeterR) ? (masterMeterR + 0.65f * (rawR - masterMeterR)) : (masterMeterR * 0.88f);
    if (masterMeterL >= masterPeakHoldL) { masterPeakHoldL = masterMeterL; masterPeakTicksL = 30; }
    else if (masterPeakTicksL > 0) --masterPeakTicksL;
    else masterPeakHoldL = std::max(masterMeterL, masterPeakHoldL - 0.020f);

    if (masterMeterR >= masterPeakHoldR) { masterPeakHoldR = masterMeterR; masterPeakTicksR = 30; }
    else if (masterPeakTicksR > 0) --masterPeakTicksR;
    else masterPeakHoldR = std::max(masterMeterR, masterPeakHoldR - 0.020f);

    if (stepGrid.getCoreScreen() == StepGrid::CoreScreen::Sampler)
        updateChaosBankLabel();
    {
        const int curQnt = std::clamp(processorRef.sequencer.quantizeMode.load(std::memory_order_relaxed), 0, 3);
        if (curQnt != lastDisplayedQntMode)
        {
            static const char* kQnt[4] = { "OFF", "1/4", "1B", "1/2B" };
            qntButton.setButtonText(kQnt[curQnt]);
            lastDisplayedQntMode = curQnt;
        }
    }
    processorRef.midiLearn.flushToParameters();
    {
        const uint32_t curMidi = processorRef.midiInCount.load(std::memory_order_relaxed);
        if (curMidi != lastMidiInCount)
        {
            lastMidiInCount = curMidi;
            midiInFlashTicks = 6;
        }
        else if (midiInFlashTicks > 0)
        {
            --midiInFlashTicks;
        }
        const bool midiInActive = midiInFlashTicks > 0;
        if (static_cast<bool>(settingsButton.getProperties()["midiInActive"]) != midiInActive)
        {
            settingsButton.getProperties().set("midiInActive", midiInActive);
            settingsButton.repaint();
        }
    }
   #if OSB_HAS_STANDALONE_HOLDER
    if (autoConnectMidiIn && ++midiPollTick >= 30)
    {
        midiPollTick = 0;
        if (auto* holder = juce::StandalonePluginHolder::getInstance())
        {
            const auto devs = juce::MidiInput::getAvailableDevices();
            if (devs != knownMidiInputs)
            {
                for (const auto& d : devs)
                {
                    if (!knownMidiInputs.contains(d))
                    {
                        holder->deviceManager.setMidiInputDeviceEnabled(d.identifier, true);
                        const bool isMidiCam = d.name.containsIgnoreCase("OldSchoolBox Webcam")
                                            || d.name.containsIgnoreCase("MidiCam");
                        if (isMidiCam && processorRef.midiLearn.serializeMappings().isEmpty())
                        {
                            MidiControllerPresets::apply(processorRef.midiLearn,
                                MidiControllerPresets::PresetId::MidiCamDj);
                            MusicalUnits::hud().text = "MIDICAM DJ PRESET LOADED (39 CC)";
                            MusicalUnits::hud().activeParamId.clear();
                        }
                    }
                }
                knownMidiInputs = devs;
            }
        }
    }
   #endif
    const int pendingParamScene = processorRef.sequencer.pendingParamSceneApply.exchange(-1, std::memory_order_acq_rel);
    const bool uiSceneSync = processorRef.uiSceneSyncPending.exchange(false, std::memory_order_acq_rel);
    if (pendingParamScene >= 0 && pendingParamScene < Scenes::COUNT)
        processorRef.applySceneParams(pendingParamScene);
    if ((pendingParamScene >= 0 && pendingParamScene < Scenes::COUNT) || uiSceneSync)
    {
        processorRef.chaosBus.syncPreviewFromPad(std::clamp(processorRef.chaosBus.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1));
        processorRef.chaosBusB.syncPreviewFromPad(std::clamp(processorRef.chaosBusB.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1));
        syncAllGhosts();
        stepGrid.repaint();
        proHudOverlay.refreshFromExternalChange();
        refreshSceneVisuals();
    }

    {
        const bool autoOn   = processorRef.apvts.getRawParameterValue(ParamId::AUTO_ENABLE)->load() > 0.5f;
        const bool chaosOn  = processorRef.apvts.getRawParameterValue(ParamId::CHAOS_ENABLE)->load() > 0.5f;
        const bool chaosBOn = processorRef.apvts.getRawParameterValue(ParamId::CHAOS_B_ENABLE)->load() > 0.5f;
        const float kp = processorRef.visualState.kickPulse.load(std::memory_order_relaxed);
        const float si = processorRef.visualState.sustainedIntensity.load(std::memory_order_relaxed);
        if (masterKnobs[0].knob)  masterKnobs[0].knob->setModOffset(autoOn ? (si * 0.14f) : 0.0f);
        if (masterKnobs[3].knob)  masterKnobs[3].knob->setModOffset(kp * 0.16f);
        if (chaosKnobs[0].knob)   chaosKnobs[0].knob->setModOffset(chaosOn ? (si * 0.18f) : 0.0f);
        if (chaosBKnobs[0].knob)  chaosBKnobs[0].knob->setModOffset(chaosBOn ? (si * 0.18f) : 0.0f);
    }

    for (auto& mk : masterKnobs)  if (mk.knob) mk.knob->refreshLearnVisual();
    for (auto& ck : chaosKnobs)   if (ck.knob) ck.knob->refreshLearnVisual();
    for (auto& ck : chaosBKnobs)  if (ck.knob) ck.knob->refreshLearnVisual();
    if (autoMutKnob)     autoMutKnob->refreshLearnVisual();
    if (autoDriftKnob)   autoDriftKnob->refreshLearnVisual();
    if (spiralDriveKnob) spiralDriveKnob->refreshLearnVisual();
    {
        auto refreshFaderLearn = [&](juce::Slider* f, const char* paramId) {
            if (!f) return;
            const bool armed = processorRef.midiLearn.isLearning(paramId);
            if (static_cast<bool>(f->getProperties()["midiLearnArmed"]) != armed)
            {
                f->getProperties().set("midiLearnArmed", armed);
                f->repaint();
            }
            else if (armed)
            {
                f->repaint();
            }
        };
        refreshFaderLearn(masterVolFader.get(), ParamId::MASTER_VOL);
        refreshFaderLearn(chaosVolFader.get(),  ParamId::CHAOS_VOL);
        refreshFaderLearn(chaosBVolFader.get(), ParamId::CHAOS_B_VOL);
    }

    // Poll component under mouse for non-intrusive Top-Bar Info View (replaces floating TooltipWindow!)
    {
        juce::String newHint;
        if (auto* under = juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse())
        {
            if (isParentOf(under))
            {
                for (auto* c = under; c != nullptr && c != this; c = c->getParentComponent())
                {
                    if (auto* tc = dynamic_cast<juce::TooltipClient*>(c))
                    {
                        const auto tip = tc->getTooltip();
                        if (tip.isNotEmpty()) { newHint = tip; break; }
                    }
                }
            }
        }
        if (newHint != activeTopHint)
        {
            activeTopHint = newHint;
            repaint(StepGrid::CORE_X, 0, StepGrid::CORE_W, TITLE_H);
        }
    }

    // UI-thread garbage collector for retired Chaos WAV buffers (zero delete on audio thread!)
    processorRef.chaosBus.collectGarbage();
    processorRef.chaosBusB.collectGarbage();

    const bool spiralOn = processorRef.spiralFx.isActive();
    if (spiralButton.getToggleState() != spiralOn)
    {
        spiralButton.setToggleState(spiralOn, juce::dontSendNotification);
        chaosSpiralButton.setToggleState(spiralOn, juce::dontSendNotification);
        spiralButton.repaint();
        chaosSpiralButton.repaint();
    }

    undoButton.setEnabled(processorRef.sequencerUndo.canUndo());
    redoButton.setEnabled(processorRef.sequencerUndo.canRedo());

    const bool autoOn = autoButton.getToggleState();
    if (autoOn != lastAutoExpanded)
    {
        lastAutoExpanded = autoOn;
        if (autoMutKnob)   autoMutKnob->setVisible(autoOn);
        if (autoDriftKnob) autoDriftKnob->setVisible(autoOn);
        repaint(0, 0, getWidth(), TITLE_H);
    }

    if (!bootDone)
    {
        if (juce::Time::getMillisecondCounterHiRes() - bootStartMs >= 360.0)
            bootDone = true;
        repaint();
    }
    else
    {
        const bool isPlay = processorRef.sequencer.isPlaying.load(std::memory_order_relaxed);
        const bool viewActive = isPlay
            || masterMeterL > 0.002f || masterMeterR > 0.002f
            || masterPeakHoldL > 0.002f || masterPeakHoldR > 0.002f
            || processorRef.analyzer.getCompGrDb() > 0.05f
            || processorRef.analyzer.getLimGrDb() > 0.05f
            || processorRef.analyzer.getClipActivity() > 0.01f
            || processorRef.chaosBus.isPlaying() || processorRef.chaosBusB.isPlaying()
            || processorRef.chaosillator.isLiveActive()
            || midiInFlashTicks > 0 || spiralOn;
        if (viewActive || lastViewActive)
        {
            repaint(0, 0, getWidth(), TITLE_H);
            repaint(0, getHeight() - MASTER_H, getWidth(), MASTER_H);
        }
        lastViewActive = viewActive;
    }
}

void OldSchoolBoxView::showExportMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader("EXPORT 4-BAR LOOP");
    menu.addItem(1, "Save 24-bit Master WAV...");
    menu.addItem(2, "Save Drums + 303 MIDI (.mid)...");
    menu.addItem(3, "Export 10 Bus + Sampler Stems (WAV)...");
    juce::Component::SafePointer<OldSchoolBoxView> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&dragWavButton),
        [safeThis](int r)
        {
            if (safeThis == nullptr) return;
            if (r == 1)
            {
                safeThis->ioChooser = std::make_unique<juce::FileChooser>(
                    "Save 4-Bar 24-bit Master WAV",
                    juce::File::getSpecialLocation(juce::File::userDesktopDirectory)
                        .getChildFile("OldSchoolBox_Master.wav"), "*.wav");
                safeThis->ioChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                    [safeThis](const juce::FileChooser& fc)
                    {
                        if (safeThis == nullptr) return;
                        auto dst = fc.getResult();
                        if (dst == juce::File{}) return;
                        if (!dst.hasFileExtension(".wav"))
                            dst = dst.withFileExtension(".wav");
                        auto tmp = safeThis->processorRef.exportMasterWav4Bars(safeThis->processorRef.getSampleRateSafe());
                        const bool ok = tmp.existsAsFile() && tmp.copyFileTo(dst);
                        if (tmp.existsAsFile()) tmp.deleteFile();
                        MusicalUnits::hud().text = ok ? ("SAVED WAV: " + dst.getFileName().substring(0, 26))
                                                      : "WAV EXPORT FAILED";
                        MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
                    });
            }
            else if (r == 2)
            {
                safeThis->ioChooser = std::make_unique<juce::FileChooser>(
                    "Save 4-Bar Drums + 303 MIDI",
                    juce::File::getSpecialLocation(juce::File::userDesktopDirectory)
                        .getChildFile("OldSchoolBox_Loop.mid"), "*.mid");
                safeThis->ioChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                    [safeThis](const juce::FileChooser& fc)
                    {
                        if (safeThis == nullptr) return;
                        auto dst = fc.getResult();
                        if (dst == juce::File{}) return;
                        if (!dst.hasFileExtension(".mid"))
                            dst = dst.withFileExtension(".mid");
                        auto tmp = LoopExporter::exportMidi4Bars(
                            safeThis->processorRef.sequencer,
                            safeThis->processorRef.currentBpm.load(std::memory_order_relaxed),
                            safeThis->processorRef.apvts.getRawParameterValue(ParamId::SWING)->load());
                        const bool ok = tmp.existsAsFile() && tmp.copyFileTo(dst);
                        if (tmp.existsAsFile()) tmp.deleteFile();
                        MusicalUnits::hud().text = ok ? ("SAVED MIDI: " + dst.getFileName().substring(0, 25))
                                                      : "MIDI EXPORT FAILED";
                        MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
                    });
            }
            else if (r == 3)
            {
                safeThis->ioChooser = std::make_unique<juce::FileChooser>(
                    "Export 10 Bus + Sampler Stems (24-bit 4-Bar WAVs)",
                    juce::File::getSpecialLocation(juce::File::userDesktopDirectory));
                safeThis->ioChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories,
                    [safeThis](const juce::FileChooser& fc)
                    {
                        if (safeThis == nullptr) return;
                        const auto dir = fc.getResult();
                        if (dir == juce::File{}) return;
                        LoopExporter::exportStems4Bars(
                            safeThis->processorRef.sequencer, safeThis->processorRef.apvts,
                            safeThis->processorRef.currentBpm.load(std::memory_order_relaxed),
                            safeThis->processorRef.getSampleRateSafe(), dir,
                            &safeThis->processorRef.chaosBus, &safeThis->processorRef.chaosBusB,
                            &safeThis->processorRef.beatLfo, &safeThis->processorRef.channelFx,
                            &safeThis->processorRef.slotFx, &safeThis->processorRef.samplerMute,
                            &safeThis->processorRef.samplerSolo);
                    });
            }
        });
}

void OldSchoolBoxView::mouseDown(const juce::MouseEvent& e)
{
    if (e.eventComponent != this)
    {
        for (int d = 0; d < 2; ++d)
        {
            if (e.eventComponent == &samplerFxBtn[d] && e.mods.isPopupMenu())
            {
                showSamplerFxMenu(d);
                return;
            }
            if (e.eventComponent == &samplerDuckBtn[d] && e.mods.isPopupMenu())
            {
                showSidechainMenu(&samplerDuckBtn[d]);
                return;
            }
        }
        if (e.eventComponent == &masterLimButton && e.mods.isPopupMenu())
        {
            showLimiterMenu();
            return;
        }
        // Right-click MIDI Learn on Master / Sampler A / Sampler B vertical VOL faders
        auto checkFaderMidiLearn = [&](juce::Slider* fader, const char* paramId, const char* title) -> bool {
            if (e.eventComponent != fader || !e.mods.isPopupMenu()) return false;
            const juce::String pId(paramId);
            const int mappedCc = processorRef.midiLearn.getMappedCc(pId);
            juce::PopupMenu menu;
            menu.addSectionHeader(juce::String(title) + " FADER");
            menu.addItem(1, mappedCc >= 0 ? ("MIDI Learn (CC " + juce::String(mappedCc) + ")...") : "MIDI Learn...");
            if (mappedCc >= 0) menu.addItem(2, "Clear MIDI CC " + juce::String(mappedCc));
            juce::Component::SafePointer<OldSchoolBoxView> safeThis(this);
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(fader),
                [safeThis, pId, title](int r) {
                    if (safeThis == nullptr) return;
                    if (r == 1)
                    {
                        safeThis->processorRef.midiLearn.toggleLearn(pId);
                        MusicalUnits::hud().text = juce::String(title) + "  MIDI LEARN — MOVE CC";
                        MusicalUnits::hud().activeParamId = pId;
                        MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
                    }
                    else if (r == 2)
                    {
                        safeThis->processorRef.midiLearn.clearMapping(pId);
                    }
                    safeThis->repaint();
                });
            return true;
        };
        if (checkFaderMidiLearn(masterVolFader.get(), ParamId::MASTER_VOL,  "MASTER OUT"))    return;
        if (checkFaderMidiLearn(chaosVolFader.get(),  ParamId::CHAOS_VOL,   "SAMPLER A VOL")) return;
        if (checkFaderMidiLearn(chaosBVolFader.get(), ParamId::CHAOS_B_VOL, "SAMPLER B VOL")) return;
        if (e.eventComponent == &dragWavButton && e.mods.isPopupMenu())
        {
            showExportMenu();
            return;
        }

        if (e.eventComponent == &qntButton && e.mods.isPopupMenu())
        {
            juce::PopupMenu menu;
            menu.addSectionHeader("QUANTIZED MUTE GROUPS");
            menu.addItem(1, "ALL ON (Unmute All)       [Shift+1]");
            menu.addItem(2, "NO KICK (Drop Kick)       [Shift+2]");
            menu.addItem(3, "DRUMS ONLY (Mute 303s)    [Shift+3]");
            menu.addItem(4, "ACID ONLY (303s Only)     [Shift+4]");
            juce::Component::SafePointer<OldSchoolBoxView> safeThis(this);
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&qntButton),
                [safeThis](int r)
                {
                    if (safeThis == nullptr) return;
                    auto& seq = safeThis->processorRef.sequencer;
                    if (r == 1)      seq.queueMuteGroup(0x00u);
                    else if (r == 2) seq.queueMuteGroup(0x01u); // bit 0 = KICK muted
                    else if (r == 3) seq.queueMuteGroup(0xC0u); // bits 6,7 = BASS1,BASS2 muted
                    else if (r == 4) seq.queueMuteGroup(0x3Fu); // bits 0..5 = DRUMS muted
                    if (r >= 1 && r <= 4)
                    {
                        static const char* kNames[4] = { "ALL ON", "NO KICK", "DRUMS ONLY", "ACID ONLY" };
                        MusicalUnits::hud().text = juce::String("MUTE GROUP  ") + kNames[r - 1];
                        MusicalUnits::hud().activeParamId.clear();
                        MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
                        safeThis->stepGrid.repaint();
                    }
                });
            return;
        }

        if (e.eventComponent == &fillButton && e.mods.isPopupMenu())
        {
            const int curMode = processorRef.sequencer.fillRollMode.load(std::memory_order_relaxed);
            const bool held   = processorRef.sequencer.fillHeld.load(std::memory_order_relaxed);
            juce::PopupMenu menu;
            menu.addSectionHeader("DYNAMIC FILL / ROLL MODE");
            menu.addItem(1, "1B Smart Fill (4 variants)", true, curMode == 0);
            menu.addItem(2, "1/8 Roll",                   true, curMode == 1);
            menu.addItem(3, "1/16 Roll",                  true, curMode == 2);
            menu.addItem(4, "1/32 Stutter Roll",          true, curMode == 3);
            menu.addSeparator();
            menu.addItem(10, held ? "Stop Live Roll Hold [Shift+F]" : "Latch Live Roll Hold [Shift+F]", true, held);
            juce::Component::SafePointer<OldSchoolBoxView> safeThis(this);
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&fillButton),
                [safeThis](int r)
                {
                    if (safeThis == nullptr) return;
                    if (r >= 1 && r <= 4)
                    {
                        safeThis->processorRef.sequencer.fillRollMode.store(r - 1, std::memory_order_release);
                        static const char* kModes[4] = { "1B SMART", "1/8 ROLL", "1/16 ROLL", "1/32 STUTTER" };
                        MusicalUnits::hud().text = juce::String("FILL MODE  ") + kModes[r - 1];
                        MusicalUnits::hud().activeParamId.clear();
                        MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
                    }
                    else if (r == 10)
                    {
                        const bool cur = safeThis->processorRef.sequencer.fillHeld.load(std::memory_order_relaxed);
                        safeThis->processorRef.sequencer.fillHeld.store(!cur, std::memory_order_release);
                    }
                    safeThis->stepGrid.repaint();
                });
            return;
        }

        if (e.eventComponent == &midiOutButton && e.mods.isPopupMenu())
        {
            juce::PopupMenu menu;
            menu.addSectionHeader("MIDI CONTROLLER CC PRESETS");
            menu.addItem(1, "Standard / Generic 16-Knob");
            menu.addItem(2, "Novation LaunchControl XL");
            menu.addItem(3, "Akai MidiMix");
            menu.addItem(4, "Live 303 + Master (Compact 16)");
            menu.addSeparator();
            menu.addItem(99, "Clear All MIDI CC Mappings");
            juce::Component::SafePointer<OldSchoolBoxView> safeThis(this);
            menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&midiOutButton),
                [safeThis](int r)
                {
                    if (safeThis == nullptr) return;
                    if (r >= 1 && r <= 4)
                        MidiControllerPresets::apply(safeThis->processorRef.midiLearn,
                            static_cast<MidiControllerPresets::PresetId>(r));
                    else if (r == 99)
                        safeThis->processorRef.midiLearn.deserializeMappings("");
                    safeThis->repaint();
                });
            return;
        }
        return;
    }

    // Space Invader top-right easter egg: require Shift+Click so accidental clicks never wipe all 8 patterns!
    if (e.y < TITLE_H && e.x > getWidth() - 34)
    {
        if (e.mods.isShiftDown())
        {
            processorRef.sequencerUndo.push(processorRef.sequencer);
            for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
                processorRef.sequencer.smartRandomize(ch);
            MusicalUnits::hud().text = "RANDOMIZED ALL 8 CHANNELS (CMD+Z TO UNDO)";
            MusicalUnits::hud().activeParamId.clear();
            MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
            stepGrid.repaint();
        }
        else
        {
            MusicalUnits::hud().text = "SHIFT+CLICK INVADER TO RANDOMIZE ALL 8 CHANNELS";
            MusicalUnits::hud().activeParamId.clear();
            MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
        }
        repaint(0, 0, getWidth(), TITLE_H);
        return;
    }

    const auto curScr = stepGrid.getCoreScreen();
    const bool showPatLen = (curScr == StepGrid::CoreScreen::Seq || curScr == StepGrid::CoreScreen::Matrix
                             || curScr == StepGrid::CoreScreen::Mix || curScr == StepGrid::CoreScreen::Lfo);
    const auto pBox = patLenBoxRect();
    if (showPatLen && pBox.contains(e.x, e.y))
    {
        const int segW = pBox.getWidth() / 4;
        const int barIdx = std::clamp((e.x - pBox.getX()) / std::max(1, segW), 0, 3);
        const int ch = stepGrid.getSelectedChannel();
        processorRef.sequencerUndo.push(processorRef.sequencer);
        processorRef.sequencer.expandPatternLength(ch, (barIdx + 1) * 16);
        stepGrid.repaint();
        repaint(pBox.expanded(4));
        return;
    }

    // Always-visible 4-Pad quick launch pills [1|2|3|4] in SAMPLER A & SAMPLER B headers!
    {
        const int modY = getHeight() - MASTER_H + 2;
        const auto bay = UiLayout::BottomBay::compute(getWidth(), modY, 142);
        auto checkPill = [&](const juce::Rectangle<float>& bayR, ChaosSampleBus& bus, int deckIdx) -> bool {
            const auto pillR = juce::Rectangle<int>(static_cast<int>(bayR.getRight()) - 318, modY + 6, 94, 18);
            if (!pillR.contains(e.x, e.y)) return false;
            const int p = std::clamp((e.x - pillR.getX()) * 4 / std::max(1, pillR.getWidth()), 0, 3);
            bus.selectedPad.store(p, std::memory_order_release);
            bus.syncPreviewFromPad(p);
            if (e.mods.isRightButtonDown())
                bus.stopPad(p);
            else if (e.mods.isAltDown())
                bus.togglePadLoop(p);
            else if (e.mods.isShiftDown())
                bus.togglePadPlay(p);
            else
                bus.queueOrTogglePad(p, processorRef.sequencer.isPlaying.load(std::memory_order_relaxed),
                                     processorRef.sequencer.quantizeMode.load(std::memory_order_relaxed));
            MusicalUnits::hud().text = juce::String(deckIdx == 1 ? "SMP B  P" : "SMP A  P")
                + juce::String(p + 1) + "  " + bus.getPadDisplayName(p);
            MusicalUnits::hud().activeParamId.clear();
            MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
            repaint(pillR.expanded(4));
            stepGrid.repaint();
            proHudOverlay.refreshFromExternalChange();
            return true;
        };
        if (checkPill(bay.samplerABay, processorRef.chaosBus, 0)) return;
        if (checkPill(bay.samplerBBay, processorRef.chaosBusB, 1)) return;

        // Click on Master CLIP LED -> clear clip latch + reset True-Peak max hold
        const auto clipLedR = juce::Rectangle<int>(436, modY + 114, 42, 18);
        if (!masterFlipped && clipLedR.contains(e.x, e.y))
        {
            masterClipLatched = false;
            processorRef.analyzer.resetTruePeakMax();
            repaint(clipLedR.expanded(6));
            return;
        }
        // Click on Master Loudness / True-Peak readout -> cycle LUFS-S / LUFS-M / LUFS-I / dBTP (Right-click: reset)
        const auto lufsR = juce::Rectangle<int>(780, modY + 142 - 16, 66, 16);
        if (lufsR.contains(e.x, e.y))
        {
            if (e.mods.isRightButtonDown())
            {
                masterClipLatched = false;
                processorRef.analyzer.resetTruePeakMax();
                processorRef.analyzer.resetIntegratedLufs();
            }
            else
            {
                masterLoudnessMode = (masterLoudnessMode + 1) % 4;
            }
            repaint(lufsR.expanded(6));
            return;
        }
    }
}

void OldSchoolBoxView::mouseWheelMove(const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (std::abs(wheel.deltaY) < 1.0e-5f) return;
    if (patLenBoxRect().contains(e.x, e.y))
    {
        const int dir = (wheel.deltaY > 0.0f) ? 1 : -1;
        const int ch = stepGrid.getSelectedChannel();
        const int cur = processorRef.sequencer.getPatternLength(ch);
        const int next = std::clamp(cur + dir, 1, Sequencer::MAX_STEPS);
        if (next != cur)
        {
            processorRef.sequencerUndo.push(processorRef.sequencer);
            processorRef.sequencer.expandPatternLength(ch, next);
            stepGrid.repaint();
            proHudOverlay.refreshFromExternalChange();
            repaint(patLenBoxRect().expanded(8));
        }
    }
}

bool OldSchoolBoxView::isInterestedInFileDrag(const juce::StringArray& files)
{
    for (const auto& f : files)
        if (f.endsWithIgnoreCase(".wav") || f.endsWithIgnoreCase(".aif") || f.endsWithIgnoreCase(".aiff"))
            return true;
    return false;
}

void OldSchoolBoxView::filesDropped(const juce::StringArray& files, int x, int)
{
    for (const auto& path : files)
    {
        if (!path.endsWithIgnoreCase(".wav") && !path.endsWithIgnoreCase(".aif") && !path.endsWithIgnoreCase(".aiff"))
            continue;
        juce::File f(path);
        if (f.existsAsFile())
        {
            // Target Sampler deck by drop X coordinate (left half -> Sampler A, right half -> Sampler B)
            const int deck = (x > getWidth() / 2) ? 1 : 0;
            setActiveSamplerDeck(deck);
            auto& bus = (deck == 1) ? processorRef.chaosBusB : processorRef.chaosBus;
            const int padIdx = std::clamp(bus.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1);
            const char* bankId = (deck == 1) ? ParamId::CHAOS_B_BANK : ParamId::CHAOS_BANK;
            juce::Component::SafePointer<OldSchoolBoxView> safeThis(this);
            bus.loadCustomAndPadAsync(padIdx, f, [safeThis, bankId, padIdx, deck, f](bool ok) {
                if (safeThis == nullptr) return;
                if (ok)
                {
                    safeThis->processorRef.apvts.getParameter(bankId)->setValueNotifyingHost(1.0f);
                    safeThis->updateChaosBankLabel();
                    safeThis->stepGrid.setCoreScreen(StepGrid::CoreScreen::Sampler);
                    safeThis->proHudOverlay.refreshFromExternalChange();
                    safeThis->repaint();
                    MusicalUnits::hud().text = "LOADED " + f.getFileName().substring(0, 22).toUpperCase()
                        + " -> SMP " + (deck == 1 ? "B" : "A") + " P" + juce::String(padIdx + 1);
                    MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
                }
                else
                {
                    MusicalUnits::hud().text = "AUDIO LOAD FAILED: " + f.getFileName().substring(0, 24);
                    MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
                }
            });
            break;
        }
    }
}

bool OldSchoolBoxView::keyPressed(const juce::KeyPress& key)
{
    const int code = key.getKeyCode();
    const auto mods = key.getModifiers();

    if (mods.isCommandDown() && (code == 'z' || code == 'Z'))
    {
        bool changed = mods.isShiftDown()
            ? processorRef.sequencerUndo.redo(processorRef.sequencer)
            : processorRef.sequencerUndo.undo(processorRef.sequencer);
        if (changed)
        {
            stepGrid.repaint();
            proHudOverlay.refreshFromExternalChange();
            refreshSceneVisuals();
        }
        return true;
    }

    if (mods.isCommandDown() || mods.isCtrlDown() || mods.isAltDown())
        return false;

    if (code == juce::KeyPress::tabKey)
    {
        toggleProHud(!proHudOverlay.isVisible());
        return true;
    }
    if (code == juce::KeyPress::escapeKey && proHudOverlay.isVisible())
    {
        toggleProHud(false);
        return true;
    }

    if (code == juce::KeyPress::upKey || code == juce::KeyPress::downKey)
    {
        const int ch = stepGrid.getSelectedChannel();
        if (auto* p = processorRef.apvts.getParameter(ParamId::vol(ch)))
        {
            const float step = mods.isShiftDown() ? 0.08f : 0.02f;
            const float dir  = (code == juce::KeyPress::upKey) ? 1.0f : -1.0f;
            p->setValueNotifyingHost(std::clamp(p->getValue() + dir * step, 0.0f, 1.0f));
        }
        return true;
    }

    // Shift+1..4 -> Quantized Mute Groups (ALL ON / NO KICK / DRUMS ONLY / ACID ONLY)
    // Match US (!@#$), IT/DE/UK shifted symbols ("£§), and raw digit keyCodes on international keyboards
    if (mods.isShiftDown() && (code == '1' || code == '2' || code == '3' || code == '4'
                               || code == '!' || code == '@' || code == '#' || code == '$'
                               || code == '"' || code == 0x00A3 || code == 0x00A7))
    {
        int grp = 0;
        if (code == '2' || code == '@' || code == '"') grp = 1;
        else if (code == '3' || code == '#' || code == 0x00A3 || code == 0x00A7) grp = 2;
        else if (code == '4' || code == '$') grp = 3;
        static constexpr uint8_t kMasks[4] = { 0x00u, 0x01u, 0xC0u, 0x3Fu };
        static const char* kNames[4] = { "ALL ON", "NO KICK", "DRUMS ONLY", "ACID ONLY" };
        processorRef.sequencer.queueMuteGroup(kMasks[grp]);
        MusicalUnits::hud().text = juce::String("MUTE GROUP  ") + kNames[grp];
        MusicalUnits::hud().activeParamId.clear();
        MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
        stepGrid.repaint();
        return true;
    }

    if (code >= '1' && code <= '8') { stepGrid.triggerMuteToggle(code - '1'); return true; }
    if (code == 't' || code == 'T') { stepGrid.recordTapTempo(); return true; }
    if (code == juce::KeyPress::spaceKey)
    {
        // Only handle Spacebar in Standalone builds; in VST3/AU hosts pass it through to the DAW transport!
        if (processorRef.wrapperType != juce::AudioProcessor::wrapperType_Standalone)
            return false;
        const bool cur = processorRef.internalPlay.load(std::memory_order_acquire);
        processorRef.internalPlay.store(!cur, std::memory_order_release);
        return true;
    }
    if (code == 'f' || code == 'F')
    {
        if (mods.isShiftDown())
        {
            const bool cur = processorRef.sequencer.fillHeld.load(std::memory_order_relaxed);
            processorRef.sequencer.fillHeld.store(!cur, std::memory_order_release);
            MusicalUnits::hud().text = !cur ? "FILL ROLL  LIVE HOLD ON" : "FILL ROLL  OFF";
            MusicalUnits::hud().activeParamId.clear();
            MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
            stepGrid.repaint();
        }
        else
        {
            fillButton.triggerClick();
        }
        return true;
    }
    if (code == 'q' || code == 'Q') { sceneButtons[0].triggerClick(); return true; }
    if (code == 'w' || code == 'W') { sceneButtons[1].triggerClick(); return true; }
    if (code == 'e' || code == 'E') { sceneButtons[2].triggerClick(); return true; }
    if (code == 'r' || code == 'R') { sceneButtons[3].triggerClick(); return true; }
    if (code == 'c' || code == 'C') { chaosEnableButton.triggerClick(); return true; }
    if (code == 'v' || code == 'V') { revertButton.triggerClick(); return true; }
    if (code == 'k' || code == 'K')
    {
        const bool cur = processorRef.killSubHeld.load(std::memory_order_acquire);
        processorRef.killSubHeld.store(!cur, std::memory_order_release);
        return true;
    }
    if (code == '[' || code == ']')
    {
        const int ch = stepGrid.getSelectedChannel();
        processorRef.sequencerUndo.push(processorRef.sequencer);
        processorRef.sequencer.rotateChannel(ch, code == ']' ? 1 : -1);
        stepGrid.repaint();
        proHudOverlay.refreshFromExternalChange();
        return true;
    }
    return false;
}

void OldSchoolBoxView::refreshSceneVisuals()
{
    const int active = processorRef.sequencer.activeScene.load(std::memory_order_acquire);
    const int queued = processorRef.sequencer.queuedScene.load(std::memory_order_acquire);
    const bool revArmed = processorRef.sequencer.revertQueued.load(std::memory_order_acquire);

    for (int i = 0; i < Scenes::COUNT; ++i)
    {
        juce::Colour bg;
        if (i == active)       bg = SpaceColours::neonGreen.withAlpha(0.88f);
        else if (i == queued)  bg = SpaceColours::neonCyan.withAlpha(0.55f);
        else                   bg = SpaceColours::bg.brighter(0.08f);
        sceneButtons[idx(i)].setColour(juce::TextButton::buttonColourId, bg);
    }

    revertButton.setColour(juce::TextButton::buttonColourId,
        revArmed ? SpaceColours::neonRed.withAlpha(0.85f) : SpaceColours::bg.brighter(0.08f));

    const int64_t fb = processorRef.sequencer.fillStartBar.load(std::memory_order_acquire);
    const bool armed = (fb >= 0);
    fillButton.setColour(juce::TextButton::buttonColourId,
        armed ? SpaceColours::neonGreen.withAlpha(0.85f) : SpaceColours::bg.brighter(0.08f));
}

void OldSchoolBoxView::paint(juce::Graphics& g)
{
    SpaceColours::ScopedContext ctxGuard(&uiCtx);
    const float w = static_cast<float>(getWidth());
    const float h = static_cast<float>(getHeight());
    const bool isClipping = processorRef.masterClipping.load(std::memory_order_relaxed);
    const float kickPulse = processorRef.visualState.kickPulse.load(std::memory_order_relaxed);
    const int animFrame = processorRef.visualState.kickCount.load(std::memory_order_relaxed) & 1;

    const auto& th = SpaceColours::theme();
    g.fillAll(th.bg);

    // ── Studio Minimal 3-Pillar Top Header Bar (Left 0..428 | Center 432..848 | Right 852..1280) ──
    {
        g.setColour(th.headerBg);
        g.fillRect(0, 0, getWidth(), TITLE_H);

        // Left Pillar: Brand + version | PRESET | Undo/Redo pill
        g.setFont(SpaceArt::silkFont(8.5f, true));
        g.setColour(SpaceColours::txtDim());
        g.drawText("OLDSCHOOLBOX", 12, 6, 96, 14, juce::Justification::centredLeft);

        const bool autoOn = autoButton.getToggleState();
        const auto topLay = UiLayout::TopBar::compute(StepGrid::CORE_X, StepGrid::CORE_W, autoOn);
        auto drawTopGroupPill = [&](juce::Rectangle<float> r) {
            g.setColour(SpaceColours::keyOffBg());
            g.fillRoundedRectangle(r, 3.0f);
            g.setColour(SpaceColours::borderSubtle());
            g.drawRoundedRectangle(r, 3.0f, 0.7f);
        };
        drawTopGroupPill(topLay.editGroupPill); // [↺ ↻]
        drawTopGroupPill(topLay.autoGroupPill); // [AUTO] or [AUTO MUT DRF]

        // Center Pillar (432..848 — pixel-exact alignment with Center Core CRT; clean hint bar)
        {
            const auto midR = juce::Rectangle<float>(static_cast<float>(StepGrid::CORE_X), 3.0f,
                                                     static_cast<float>(StepGrid::CORE_W), 20.0f);
            if (activeTopHint.isNotEmpty())
            {
                g.setColour(SpaceColours::keyHoverBg());
                g.fillRoundedRectangle(midR, 3.0f);
                g.setColour(th.sectionLine.withAlpha(0.75f));
                g.drawRoundedRectangle(midR, 3.0f, 0.7f);
                g.setFont(SpaceArt::uiFont(11.5f, false));
                g.setColour(SpaceColours::txtBright().withAlpha(0.94f));
                g.drawFittedText(activeTopHint, midR.reduced(8.0f, 1.0f).toNearestInt(),
                                 juce::Justification::centred, 1, 0.85f);
            }
            else
            {
                const double srK = processorRef.getSampleRateSafe() / 1000.0;
                const juce::String status = juce::String(srK, 1) + " kHz";
                g.setFont(SpaceArt::monoFont(9.5f, true));
                g.setColour(SpaceColours::txtDim());
                g.drawText(status, midR.toNearestInt(), juce::Justification::centred);
            }
        }

        // Right Pillar: Micro-labels for AUTO MUT & DRF mini-knobs (only visible when AUTO is ON)
        if (autoOn)
        {
            g.setFont(SpaceArt::silkFont(7.0f, true));
            g.setColour(SpaceColours::txtMid());
            g.drawText("MUT", 996, 6, 24, 14, juce::Justification::centredRight);
            g.drawText("DRF", 1050, 6, 24, 14, juce::Justification::centredRight);
        }

        SpaceArt::drawInvader(g, 0, animFrame, w - 26.0f, 6.0f, 2,
                              isClipping ? SpaceColours::neonRed : SpaceColours::themed(SpaceColours::neonGreen),
                              0.14f + kickPulse * 0.16f);

        g.setColour(th.sectionLine.withAlpha(0.65f));
        g.drawHorizontalLine(TITLE_H - 1, 0.0f, w);
    }

    // ── Symmetric Bottom Hardware Rack (y = getHeight() - MASTER_H) ──
    const int masterY = getHeight() - MASTER_H;
    const int modY    = masterY + 2;
    const int modH    = 142; // Exact match with StepGrid::STRIP_H - 4
    {
        g.setColour(th.bg);
        g.fillRect(0, masterY, getWidth(), MASTER_H);
        g.setColour(th.sectionLine.withAlpha(0.55f));
        g.drawHorizontalLine(masterY, 0.0f, w);

        const auto bay = UiLayout::BottomBay::compute(getWidth(), modY, modH);
        const auto magCol = SpaceColours::themed(SpaceColours::neonMagenta);
        const auto mstrCol = SpaceColours::themed(SpaceColours::neonYellow);

        // Shared 30px strip header matching Ch 1-8 (SAMPLER A | MASTER | SAMPLER B)
        auto drawBottomStripFrame = [&](juce::Rectangle<float> bayR, const char* badgeTxt,
                                        const char* titleTxt, juce::Colour accentCol)
        {
            g.setColour(th.panelBg);
            g.fillRoundedRectangle(bayR, 4.0f);
            g.setColour(SpaceColours::bevelLight());
            g.drawHorizontalLine(static_cast<int>(bayR.getY()) + 1, bayR.getX() + 4.0f, bayR.getRight() - 4.0f);

            const auto hdr = bayR.withHeight(30.0f);
            g.setColour(th.stripHeader);
            g.fillRoundedRectangle(hdr, 3.0f);
            g.setColour(juce::Colours::black.withAlpha(0.35f));
            g.drawHorizontalLine(static_cast<int>(hdr.getBottom()), hdr.getX() + 1.0f, hdr.getRight() - 1.0f);
            g.setColour(accentCol.withAlpha(0.32f));
            g.drawHorizontalLine(static_cast<int>(hdr.getBottom()) - 1, hdr.getX() + 8.0f, hdr.getRight() - 8.0f);

            const auto badge = juce::Rectangle<float>(bayR.getX() + 7.0f, bayR.getY() + 7.0f, 16.0f, 16.0f);
            g.setColour(accentCol.withAlpha(0.92f));
            g.fillRoundedRectangle(badge, 3.0f);
            g.setFont(SpaceArt::uiFont(10.0f, true));
            g.setColour(th.bg);
            g.drawText(badgeTxt, badge.toNearestInt(), juce::Justification::centred);

            g.setFont(SpaceArt::uiFont(12.0f, true));
            g.setColour(SpaceColours::txtBright());
            g.drawText(titleTxt, static_cast<int>(badge.getRight() + 8), static_cast<int>(bayR.getY() + 5),
                       140, 20, juce::Justification::centredLeft);

            g.setColour(SpaceColours::borderSubtle());
            g.drawRoundedRectangle(bayR, 4.0f, 0.7f);
        };

        // Shared symmetric Sampler Bay painter (matches Ch 1-8: 30px header + [Meter + VOL] -> [4x 52px Knobs])
        auto drawSamplerBay = [&](juce::Rectangle<float> bayR, const char* badgeTxt, const char* title,
                                  float peakVal, const std::array<MasterKnob, 4>& knobs, const juce::Slider* volFader)
        {
            drawBottomStripFrame(bayR, badgeTxt, title, magCol);

            const float bx = bayR.getX();
            const auto smR = juce::Rectangle<float>(bx + 9.0f, static_cast<float>(modY + 38), 8.0f, static_cast<float>(modH - 54));
            g.setColour(SpaceColours::oledBg());
            g.fillRoundedRectangle(smR, 2.5f);
            const float smpVal = std::clamp(peakVal * 1.35f, 0.0f, 1.0f);
            const int segs = 10;
            const int lit = static_cast<int>(std::round(smpVal * static_cast<float>(segs)));
            const float sh = (smR.getHeight() - 8.0f - static_cast<float>(segs - 1) * 2.0f) / static_cast<float>(segs);
            for (int i = 0; i < segs; ++i)
            {
                const float sy = smR.getBottom() - 4.0f - static_cast<float>(i + 1) * sh - static_cast<float>(i) * 2.0f;
                const auto c = (i >= 7) ? SpaceColours::themed(SpaceColours::neonCyan) : magCol;
                g.setColour(i < lit ? c : c.withAlpha(0.10f));
                g.fillRoundedRectangle(smR.getX() + 1.5f, sy, smR.getWidth() - 3.0f, sh, 1.2f);
            }
            g.setColour(magCol.withAlpha(0.32f));
            g.drawRoundedRectangle(smR, 2.5f, 0.75f);

            if (volFader)
            {
                const auto fb = volFader->getBounds();
                g.setFont(SpaceArt::silkFont(7.6f, true));
                g.setColour(SpaceColours::txtDim());
                g.drawText("VOL", fb.getX() - 4, modY + modH - 17, fb.getWidth() + 8, 12, juce::Justification::centred);
            }

            for (const auto& ck : knobs)
            {
                if (ck.knob)
                {
                    const auto r = juce::Rectangle<int>(ck.knob->getX() - 10, ck.knob->getBottom() + 4,
                                                        ck.knob->getWidth() + 20, 14);
                    if (ck.knob->isShowingValue())
                        SpaceArt::drawValueWithUnit(g, ck.knob->getCompactValueText(), r, 9.5f, SpaceColours::txtBright());
                    else
                    {
                        g.setFont(SpaceArt::silkFont(10.0f, true));
                        g.setColour(SpaceColours::txtMid());
                        g.drawText(ck.label, r, juce::Justification::centred);
                    }
                }
            }
        };

        auto drawSamplerPadPills = [&](const juce::Rectangle<float>& bayR, const ChaosSampleBus& bus)
        {
            const auto pillR = juce::Rectangle<float>(bayR.getRight() - 318.0f, static_cast<float>(modY + 6), 94.0f, 18.0f);
            const float segW = pillR.getWidth() / 4.0f;
            const auto greenCol  = SpaceColours::themed(SpaceColours::neonGreen);
            const auto yellowCol = SpaceColours::themed(SpaceColours::neonYellow);
            g.setColour(SpaceColours::keyOffBg());
            g.fillRoundedRectangle(pillR, 2.5f);
            g.setColour(magCol.withAlpha(0.45f));
            g.drawRoundedRectangle(pillR, 2.5f, 0.7f);
            for (int p = 0; p < ChaosSampleBus::NUM_PADS; ++p)
            {
                const auto& pad = bus.pads[static_cast<size_t>(p)];
                const bool isPlay   = pad.playing.load(std::memory_order_relaxed);
                const bool isQueued = pad.queuedTrigger.load(std::memory_order_relaxed);
                const bool isLoop   = pad.loopEnabled.load(std::memory_order_relaxed);
                const auto cell = juce::Rectangle<float>(pillR.getX() + static_cast<float>(p) * segW, pillR.getY(), segW, pillR.getHeight());
                if (isQueued)
                {
                    g.setColour(yellowCol.withAlpha(0.38f));
                    g.fillRoundedRectangle(cell.reduced(0.8f), 2.0f);
                }
                else if (isPlay)
                {
                    g.setColour(greenCol.withAlpha(0.36f));
                    g.fillRoundedRectangle(cell.reduced(0.8f), 2.0f);
                }
                if (p > 0)
                {
                    g.setColour(SpaceColours::theme().sectionLine.withAlpha(0.55f));
                    g.drawVerticalLine(static_cast<int>(cell.getX()), pillR.getY() + 2.0f, pillR.getBottom() - 2.0f);
                }
                g.setFont(SpaceArt::monoFont(8.0f, true));
                g.setColour(isQueued ? yellowCol : (isPlay ? juce::Colours::white : SpaceColours::txtMid()));
                g.drawText(juce::String(p + 1), cell.toNearestInt(), juce::Justification::centred);
                if (isLoop)
                {
                    g.setColour(yellowCol);
                    g.fillEllipse(cell.getRight() - 4.5f, cell.getY() + 2.0f, 3.0f, 3.0f);
                }
            }
        };

        drawSamplerBay(bay.samplerABay, "A", "SMPL A", processorRef.analyzer.getChaosPeak(),  chaosKnobs,  chaosVolFader.get());
        drawSamplerBay(bay.samplerBBay, "B", "SMPL B", processorRef.analyzer.getChaosBPeak(), chaosBKnobs, chaosBVolFader.get());
        drawSamplerPadPills(bay.samplerABay, processorRef.chaosBus);
        drawSamplerPadPills(bay.samplerBBay, processorRef.chaosBusB);

        // ── CENTER BAY (x = 432..848): MASTER OUT + FLIPPABLE FX (DRIVE/COMP/WASH <-> REVERB/DELAY) ──
        {
            const auto b2 = bay.masterBay;
            drawBottomStripFrame(b2, "M", "MASTER", mstrCol);

            g.setFont(SpaceArt::silkFont(8.2f, true));
            g.setColour(SpaceColours::txtDim());
            if (!masterFlipped)
            {
                // Single clean label per knob lives below the knob (DRIVE / GLUE / WASH) — no duplicate top text!
            }
            else
            {
                g.drawText("REVERB", 436, modY + 34, 108, 12, juce::Justification::centred);
                g.drawText("DELAY",  548, modY + 34, 196, 12, juce::Justification::centred);
            }
            g.setColour(SpaceColours::txtBright());
            g.drawText("OUT", 756, modY + 34, 28, 12, juce::Justification::centred);

            g.setColour(th.sectionLine.withAlpha(0.65f));
            if (!masterFlipped)
            {
                for (int dx : { 500, 584, 746 })
                    g.drawVerticalLine(dx, static_cast<float>(modY + 34), static_cast<float>(modY + modH - 8));
            }
            else
            {
                for (int dx : { 546, 746 })
                    g.drawVerticalLine(dx, static_cast<float>(modY + 34), static_cast<float>(modY + modH - 8));
            }

            // Visible Master Knob Labels (tight +/-6px margin so adjacent sections & GR meter never collide)
            for (const auto& mk : masterKnobs)
                if (mk.knob && mk.knob->isVisible())
                {
                    const auto r = juce::Rectangle<int>(mk.knob->getX() - 6, mk.knob->getBottom() + 2, mk.knob->getWidth() + 12, 13);
                    if (mk.knob->isShowingValue())
                        SpaceArt::drawValueWithUnit(g, mk.knob->getCompactValueText(), r, 9.0f, SpaceColours::txtBright());
                    else
                    {
                        g.setFont(SpaceArt::silkFont(9.2f, true));
                        g.setColour(SpaceColours::txtMid());
                        g.drawText(mk.label, r, juce::Justification::centred);
                    }
                }

            if (!masterFlipped)
            {
                // Latched true-CLIP / overload LED under DRIVE (click to clear)
                const float clipAct = processorRef.analyzer.getClipActivity();
                const bool  clipLit = isClipping || masterClipLatched;
                const int clipX = 438, clipY = modY + 118;
                g.setColour(clipLit ? SpaceColours::neonRed
                                    : (clipAct > 0.05f ? SpaceColours::themed(SpaceColours::neonOrange)
                                                       : SpaceColours::neonRed.withAlpha(0.20f)));
                g.fillEllipse(static_cast<float>(clipX), static_cast<float>(clipY), 7.0f, 7.0f);
                g.setFont(SpaceArt::monoFont(6.8f, true));
                g.setColour(clipLit ? SpaceColours::neonRed : SpaceColours::txtDim());
                g.drawText("CLIP", clipX + 9, clipY - 1, 24, 10, juce::Justification::centredLeft);

                // Vertical 1176/SSL-style Gain Reduction (GR) meter right next to COMP GLUE knob
                const float grDb = processorRef.analyzer.getCompGrDb();
                const float grNorm = std::clamp(grDb / 10.0f, 0.0f, 1.0f);
                const auto grR = juce::Rectangle<float>(562.0f, static_cast<float>(modY + 42), 12.0f, 66.0f);
                g.setColour(SpaceColours::oledBg());
                g.fillRoundedRectangle(grR, 2.5f);
                g.setColour(SpaceColours::theme().sectionLine.withAlpha(0.65f));
                g.drawRoundedRectangle(grR, 2.5f, 0.75f);

                const int segs = 10;
                const int lit = static_cast<int>(std::round(grNorm * static_cast<float>(segs)));
                const float sh = (grR.getHeight() - 6.0f - static_cast<float>(segs - 1) * 1.5f) / static_cast<float>(segs);
                for (int i = 0; i < segs; ++i)
                {
                    const float sy = grR.getY() + 3.0f + static_cast<float>(i) * (sh + 1.5f);
                    const auto c = (i >= 6) ? SpaceColours::neonRed : SpaceColours::themed(SpaceColours::neonOrange);
                    g.setColour(i < lit ? c : c.withAlpha(0.12f));
                    g.fillRoundedRectangle(grR.getX() + 2.0f, sy, grR.getWidth() - 4.0f, sh, 1.0f);
                }
                g.setFont(SpaceArt::monoFont(6.8f, true));
                g.setColour(grDb > 0.2f ? SpaceColours::themed(SpaceColours::neonOrange) : SpaceColours::txtMid());
                g.drawText(grDb > 0.2f ? ("-" + juce::String(grDb, 1)) : "GR",
                           552, modY + 116, 30, 12, juce::Justification::centred);
            }
            else
            {
                g.setFont(SpaceArt::silkFont(7.2f, true));
                g.setColour(SpaceColours::themed(SpaceColours::neonYellow).brighter(0.15f));
                g.drawText("DRV", 692, modY + 118, 22, 12, juce::Justification::centredRight);
            }

            // Always-visible Center MASTER OUT L/R Stereo Meter (True Logarithmic dB scale: -48..0 dB)
            auto linToLogBar = [](float v) -> float {
                if (v <= 1.0e-4f) return 0.0f;
                const float db = 20.0f * std::log10(v);
                return std::clamp((db + 48.0f) / 48.0f, 0.0f, 1.0f);
            };
            const float liveL = std::max(masterMeterL, std::min(1.0f, processorRef.analyzer.getPeakL()));
            const float liveR = std::max(masterMeterR, std::min(1.0f, processorRef.analyzer.getPeakR()));
            const float logL  = linToLogBar(liveL);
            const float logR  = linToLogBar(liveR);
            const float holdLogL = linToLogBar(std::max(masterPeakHoldL, liveL));
            const float holdLogR = linToLogBar(std::max(masterPeakHoldR, liveR));
            auto drawMasterBar = [&](float bx, float val, float pkHold)
            {
                const auto r = juce::Rectangle<float>(bx, static_cast<float>(modY + 38), 12.0f, static_cast<float>(modH - 54));
                g.setColour(SpaceColours::oledBg());
                g.fillRoundedRectangle(r, 2.5f);
                const auto inner = r.reduced(2.0f);
                SpaceArt::drawLedBar(g, inner, val, 14, true, false);
                if (pkHold > 0.02f)
                {
                    const float py = inner.getBottom() - std::clamp(pkHold, 0.0f, 1.0f) * inner.getHeight();
                    g.setColour(juce::Colours::white.withAlpha(0.92f));
                    g.fillRect(inner.getX(), py, inner.getWidth(), 2.0f);
                }
                g.setColour(SpaceColours::borderSubtle());
                g.drawRoundedRectangle(r, 2.5f, 0.8f);
            };
            drawMasterBar(784.0f, logL, holdLogL);
            drawMasterBar(798.0f, logR, holdLogR);
            // Dedicated 4 px Master Limiter GR bar (top-down red/amber) next to L/R meter
            {
                const float limGr = processorRef.analyzer.getLimGrDb();
                const auto lgrR = juce::Rectangle<float>(812.0f, static_cast<float>(modY + 38), 4.0f, static_cast<float>(modH - 54));
                g.setColour(SpaceColours::oledBg());
                g.fillRoundedRectangle(lgrR, 1.5f);
                const float grFrac = std::clamp(limGr / 12.0f, 0.0f, 1.0f);
                if (grFrac > 0.01f)
                {
                    g.setColour(limGr > 4.0f ? SpaceColours::neonRed : SpaceColours::themed(SpaceColours::neonOrange));
                    g.fillRoundedRectangle(lgrR.getX(), lgrR.getY(), lgrR.getWidth(), lgrR.getHeight() * grFrac, 1.0f);
                }
            }
            // True log dB tick labels matching -48..0 dB scale (all strictly inside bay right edge x=848)
            const float barTop = static_cast<float>(modY + 40);
            const float barH   = static_cast<float>(modH - 58);
            g.setFont(SpaceArt::monoFont(6.3f, true));
            g.setColour(SpaceColours::txtDim());
            g.drawText("0",   818, static_cast<int>(barTop - 4), 24, 10, juce::Justification::centredLeft);
            g.drawText("-6",  818, static_cast<int>(barTop + barH * (6.0f  / 48.0f) - 4), 24, 10, juce::Justification::centredLeft);
            g.drawText("-18", 818, static_cast<int>(barTop + barH * (18.0f / 48.0f) - 4), 24, 10, juce::Justification::centredLeft);
            g.drawText("-36", 818, static_cast<int>(barTop + barH * (36.0f / 48.0f) - 4), 24, 10, juce::Justification::centredLeft);

            // Clickable Loudness / True-Peak readout: LUFS-S | LUFS-M | LUFS-I | dBTP max (R-Click resets)
            juce::String meterTxt;
            juce::Colour meterCol = SpaceColours::txtDim();
            if (masterLoudnessMode == 3)
            {
                const float tp = processorRef.analyzer.getTruePeakMaxDb();
                meterTxt = (tp <= -65.0f) ? "-inf dBTP" : (juce::String(tp, 1) + " dBTP");
                meterCol = (tp > -0.4f) ? SpaceColours::neonRed
                         : (tp > -1.5f) ? SpaceColours::themed(SpaceColours::neonYellow)
                                        : SpaceColours::themed(SpaceColours::neonGreen);
                if (tp <= -65.0f) meterCol = SpaceColours::txtDim();
            }
            else
            {
                const float lv = (masterLoudnessMode == 0) ? processorRef.analyzer.getShortTermLufs()
                               : (masterLoudnessMode == 1) ? processorRef.analyzer.getMomentaryLufs()
                                                           : processorRef.analyzer.getIntegratedLufs();
                const char* tag = (masterLoudnessMode == 0) ? "S " : (masterLoudnessMode == 1) ? "M " : "I ";
                meterTxt = (lv <= -59.5f) ? (juce::String(tag) + "-inf") : (juce::String(tag) + juce::String(lv, 1) + " LU");
                meterCol = (lv <= -59.5f) ? SpaceColours::txtDim()
                         : (lv > -6.0f)   ? SpaceColours::neonRed
                         : (lv > -9.5f)   ? SpaceColours::themed(SpaceColours::neonYellow)
                                          : SpaceColours::themed(SpaceColours::neonGreen);
            }
            g.setFont(SpaceArt::monoFont(6.9f, true));
            g.setColour(meterCol);
            g.drawText(meterTxt, 782, modY + modH - 13, 64, 11, juce::Justification::centred);
        }

        SpaceArt::drawTorxScrew(g, 11.0f, h - 10.0f, 3.6f);
        SpaceArt::drawTorxScrew(g, w - 11.0f, h - 10.0f, 3.6f);
    }

    // ── CRT Power-On Sequence (350 ms) ──
    if (!bootDone)
    {
        const float elapsed = static_cast<float>(juce::Time::getMillisecondCounterHiRes() - bootStartMs);
        if (elapsed < 200.0f)
        {
            const float t = std::clamp(elapsed / 200.0f, 0.0f, 1.0f);
            const float openH = std::max(2.0f, h * t * t);
            const float topMask = (h - openH) * 0.5f;
            g.setColour(juce::Colours::black.withAlpha(0.95f * (1.0f - t * 0.35f)));
            g.fillRect(0.0f, 0.0f, w, topMask);
            g.fillRect(0.0f, h - topMask, w, topMask);
            g.setColour(juce::Colours::white.withAlpha((1.0f - t) * 0.90f));
            g.fillRect(0.0f, h * 0.5f - 1.5f, w, 3.0f);
        }
    }
}

void OldSchoolBoxView::paintOverChildren(juce::Graphics& g)
{
    SpaceColours::ScopedContext ctxGuard(&uiCtx);
    if (proHudOverlay.isVisible())
        return;

    const auto scr = stepGrid.getCoreScreen();
    const bool showPatLen = (scr == StepGrid::CoreScreen::Seq || scr == StepGrid::CoreScreen::Matrix
                             || scr == StepGrid::CoreScreen::Mix || scr == StepGrid::CoreScreen::Lfo);
    if (showPatLen)
    {
        // Compact PATTERN LENGTH pills [1B|2B|3B|4B] + step readout inside the 3U CORE HUD header
        const auto& th = SpaceColours::theme();
        const int selCh  = stepGrid.getSelectedChannel();
        const int curLen = processorRef.sequencer.getPatternLength(selCh);
        const auto pBox  = patLenBoxRect();

        const int segW = pBox.getWidth() / 4;
        static const char* kBarLbl[4] = { "1B", "2B", "3B", "4B" };
        for (int i = 0; i < 4; ++i)
        {
            const auto r = juce::Rectangle<float>(static_cast<float>(pBox.getX() + i * segW + 1),
                                                  static_cast<float>(pBox.getY()),
                                                  static_cast<float>(segW - 2),
                                                  static_cast<float>(pBox.getHeight()));
            const bool active = (curLen == (i + 1) * 16);
            const auto col = SpaceColours::themed(SpaceColours::neonGreen);
            g.setColour(active ? col.withAlpha(0.24f) : SpaceColours::keyOffBg());
            g.fillRoundedRectangle(r, 3.0f);
            g.setColour(active ? col : th.sectionLine);
            g.drawRoundedRectangle(r, 3.0f, active ? 1.2f : 0.75f);
            g.setFont(SpaceArt::monoFont(8.4f, true));
            g.setColour(active ? (th.isLight ? col.darker(0.20f) : col) : SpaceColours::txtMid());
            g.drawText(kBarLbl[i], r.toNearestInt(), juce::Justification::centred);
        }

        g.setFont(SpaceArt::monoFont(8.0f, true));
        g.setColour(SpaceColours::txtMid());
        g.drawText(juce::String(curLen) + "S",
                   pBox.getRight() + 4, pBox.getY(), 36, pBox.getHeight(), juce::Justification::centredLeft);
    }

    // ── Full-Console Visual FX Post-Overlays (Modes 3..4, 100% UI thread) ──
    const int vizM = SpaceColours::vizMode();
    if (vizM < SpaceColours::VIZ_STROBE)
        return;

    const float w = static_cast<float>(getWidth());
    const float h = static_cast<float>(getHeight());
    const float kp = processorRef.visualState.kickPulse.load(std::memory_order_relaxed);
    const float sust = processorRef.visualState.sustainedIntensity.load(std::memory_order_relaxed);
    const int step0 = std::max(0, processorRef.sequencer.currentSteps[0].load(std::memory_order_relaxed));

    // Mode 3: STROBE
    if (vizM == SpaceColours::VIZ_STROBE && kp > 0.52f)
    {
        const float flashA = std::clamp((kp - 0.45f) * 0.48f, 0.0f, 0.42f);
        const bool redHit = ((step0 & 4) != 0);
        g.setColour((redHit ? juce::Colour(0xffff2442) : juce::Colours::white).withAlpha(flashA));
        g.fillRect(0.0f, 0.0f, w, h);
        g.setColour(juce::Colours::white.withAlpha(flashA * 1.4f));
        g.drawRect(2.0f, 2.0f, w - 4.0f, h - 4.0f, 4.0f);
    }

    // Mode 4: NEGATIVE KICK Perimeter Frame
    if (vizM == SpaceColours::VIZ_NEG_KICK && (kp > 0.2f || sust > 0.2f))
    {
        g.setColour(SpaceColours::themed(SpaceColours::neonGreen).withAlpha(std::clamp(0.25f + kp * 0.55f, 0.0f, 0.85f)));
        g.drawRect(1.5f, 1.5f, w - 3.0f, h - 3.0f, 3.0f + kp * 3.0f);
    }
}

void OldSchoolBoxView::resized()
{
    const int masterY = getHeight() - MASTER_H;
    const int modY    = masterY + 2;

    stepGrid.setBounds(0, TITLE_H, getWidth(), masterY - TITLE_H);
    proHudOverlay.setBounds(0, TITLE_H, getWidth(), masterY - TITLE_H);

    // ── Studio Minimal 3-Pillar Top Header Utility Controls (procedural UiLayout::TopBar) ──
    const bool autoOn = autoButton.getToggleState();
    lastAutoExpanded = autoOn;
    const auto topLay = UiLayout::TopBar::compute(StepGrid::CORE_X, StepGrid::CORE_W, autoOn);
    updateButton.setBounds  (topLay.update);
    initButton.setBounds    (topLay.init);
    undoButton.setBounds    (topLay.undo);
    redoButton.setBounds    (topLay.redo);

    dragWavButton.setBounds (topLay.wav);
    autoButton.setBounds    (topLay.autoBtn);
    autoMutKnob->setBounds  (topLay.autoMut);
    autoDriftKnob->setBounds(topLay.autoDrift);
    autoMutKnob->setVisible  (autoOn);
    autoDriftKnob->setVisible(autoOn);

    settingsButton.setBounds(topLay.settings);
    helpButton.setBounds    (topLay.help);

    // ── Center Core Transport Strip Overlay (all aligned on 28px row inside 3U Main HUD) ──
    const int ty = TITLE_H + 198;
    const int cx = StepGrid::CORE_X;
    qntButton.setBounds   (cx + 6,   ty, 36, 28);
    revertButton.setBounds(cx + 138, ty, 52, 28);

    for (int i = 0; i < Scenes::COUNT; ++i)
        sceneButtons[idx(i)].setBounds(cx + 196 + i * 30, ty, 26, 28);

    fillButton.setBounds (cx + 320, ty, 42, 28);
    tightButton.setBounds(cx + 366, ty, 44, 28);

    // ── Symmetric 3-Column Bottom Bays (424 | 416 | 424, 142px height = pixel-exact parity with Ch 1-8!) ──
    const int modH = 142;
    const auto bay = UiLayout::BottomBay::compute(getWidth(), modY, modH);

    auto layoutSamplerBay = [&](int deckIdx, const juce::Rectangle<float>& bayR, juce::TextButton& enBtn, juce::TextButton& edBtn,
                                juce::Slider* fader, std::array<MasterKnob, 4>& knobs)
    {
        const int bx = static_cast<int>(bayR.getX());
        const int bw = static_cast<int>(bayR.getWidth());
        const int right = static_cast<int>(bayR.getRight());
        // 30px Header pills aligned right: [1|2|3|4] | WAV | STP | DCK | CLN | EDIT | AUTO
        enBtn.setBounds                  (right - 46,  modY + 6, 40, 18);
        edBtn.setBounds                  (right - 84,  modY + 6, 34, 18);
        samplerCleanBtn[deckIdx].setBounds(right - 118, modY + 6, 30, 18);
        samplerDuckBtn[deckIdx].setBounds (right - 152, modY + 6, 30, 18);
        samplerStopBtn[deckIdx].setBounds (right - 186, modY + 6, 30, 18);
        samplerWavBtn[deckIdx].setBounds  (right - 220, modY + 6, 30, 18);
        // Body: exact same [Meter + VOL Fader + M/S] + [4x 52px Knobs] formula as Ch 1-8!
        if (fader) fader->setBounds(bx + 24, modY + 34, 26, modH - 52);
        samplerMuteBtn[deckIdx].setBounds(bx + 57, modY + 42, 20, 20);
        samplerSoloBtn[deckIdx].setBounds(bx + 57, modY + 68, 20, 20);
        samplerFxBtn[deckIdx].setBounds  (bx + 55, modY + 96, 24, 18);
        const int knobAreaX = bx + 86;
        const float pitch = static_cast<float>(bw - 92) / 4.0f;
        for (size_t i = 0; i < knobs.size(); ++i)
            if (knobs[i].knob)
            {
                const int kx = knobAreaX + static_cast<int>(std::round((static_cast<float>(i) + 0.5f) * pitch)) - 26;
                knobs[i].knob->setBounds(kx, modY + 45, 52, 52);
            }
    };
    layoutSamplerBay(0, bay.samplerABay, chaosEnableButton,  chaosOpenButton,  chaosVolFader.get(),  chaosKnobs);
    layoutSamplerBay(1, bay.samplerBBay, chaosBEnableButton, chaosBOpenButton, chaosBVolFader.get(), chaosBKnobs);

    // Center MASTER Bay: 30px header pills [BYP|LIM|MONO|DIM|PNC|FX B] + always-visible OUT fader + Face A/B
    {
        const int mr = static_cast<int>(bay.masterBay.getRight());
        masterFlipButton.setBounds     (mr - 46,  modY + 6, 40, 18);
        masterPanicButton.setBounds    (mr - 84,  modY + 6, 34, 18);
        masterDimButton.setBounds      (mr - 120, modY + 6, 32, 18);
        masterMonoCheckButton.setBounds(mr - 164, modY + 6, 40, 18);
        masterLimButton.setBounds      (mr - 200, modY + 6, 32, 18);
        masterFxBypassButton.setBounds (mr - 238, modY + 6, 34, 18);
    }
    if (masterVolFader) masterVolFader->setBounds(755, modY + 48, 24, modH - 66);

    // Face A: DRIVE (+ PRE/POST + CLP), COMP (+ NY + GR), ISO/WASH/SC
    if (masterKnobs[0].knob) masterKnobs[0].knob->setBounds(445, modY + 50, 44, 44); // DRIVE
    masterDrivePostButton.setBounds(438, modY + 34, 28, 13);
    masterClipButton.setBounds     (468, modY + 34, 28, 13);
    if (masterKnobs[3].knob) masterKnobs[3].knob->setBounds(508, modY + 46, 44, 44); // COMP
    masterCompMixButton.setBounds  (511, modY + 114, 38, 16);
    isoHighButton.setBounds(591, modY + 46, 42, 16);
    isoMidButton.setBounds (591, modY + 65, 42, 16);
    isoLowButton.setBounds (591, modY + 84, 42, 16);
    if (masterKnobs[7].knob) masterKnobs[7].knob->setBounds(648, modY + 46, 44, 44); // WASH
    masterScButton.setBounds(702, modY + 50, 36, 18);
    monoSubButton.setBounds(592, modY + 114, 68, 18);
    killSubButton.setBounds(664, modY + 114, 64, 18);

    // Face B: REVERB, DELAY
    if (masterKnobs[1].knob) masterKnobs[1].knob->setBounds(442, modY + 50, 44, 44); // SIZE
    if (masterKnobs[2].knob) masterKnobs[2].knob->setBounds(494, modY + 50, 44, 44); // VERB
    if (masterKnobs[4].knob) masterKnobs[4].knob->setBounds(558, modY + 50, 42, 42); // TIME
    if (masterKnobs[5].knob) masterKnobs[5].knob->setBounds(614, modY + 50, 42, 42); // FDBK
    if (masterKnobs[6].knob) masterKnobs[6].knob->setBounds(670, modY + 50, 42, 42); // MIX
    syncButton.setBounds     (554, modY + 114, 42, 18);
    dubThrowButton.setBounds (600, modY + 114, 38, 18);
    spiralButton.setBounds   (642, modY + 114, 48, 18);
    if (spiralDriveKnob) spiralDriveKnob->setBounds(718, modY + 112, 22, 22);

    layoutChaosControls();
}

void OldSchoolBoxView::updateMasterFaceVisibility()
{
    const bool faceA = !masterFlipped;
    const bool faceB = masterFlipped;
    if (masterKnobs[0].knob) masterKnobs[0].knob->setVisible(faceA); // DRIVE
    if (masterKnobs[3].knob) masterKnobs[3].knob->setVisible(faceA); // COMP
    if (masterKnobs[7].knob) masterKnobs[7].knob->setVisible(faceA); // WASH
    masterDrivePostButton.setVisible(faceA);
    masterClipButton.setVisible(faceA);
    masterCompMixButton.setVisible(faceA);
    masterScButton.setVisible(faceA);
    isoHighButton.setVisible(faceA);
    isoMidButton.setVisible(faceA);
    isoLowButton.setVisible(faceA);
    monoSubButton.setVisible(faceA);
    killSubButton.setVisible(faceA);

    if (masterKnobs[1].knob) masterKnobs[1].knob->setVisible(faceB); // SIZE
    if (masterKnobs[2].knob) masterKnobs[2].knob->setVisible(faceB); // VERB
    if (masterKnobs[4].knob) masterKnobs[4].knob->setVisible(faceB); // TIME
    if (masterKnobs[5].knob) masterKnobs[5].knob->setVisible(faceB); // FDBK
    if (masterKnobs[6].knob) masterKnobs[6].knob->setVisible(faceB); // MIX
    syncButton.setVisible(faceB);
    dubThrowButton.setVisible(faceB);
    spiralButton.setVisible(faceB);
    if (spiralDriveKnob) spiralDriveKnob->setVisible(faceB);
}

void OldSchoolBoxView::updateSyncLabel()
{
    static const char* labels[] = { "FREE", "1/4", "1/8", "1/8d", "1/16", "1/16d", "1/32" };
    const int val = static_cast<int>(processorRef.apvts.getRawParameterValue(ParamId::DELAY_SYNC)->load());
    syncButton.setButtonText(labels[std::clamp(val, 0, 6)]);
}

void OldSchoolBoxView::setActiveSamplerDeck(int idx)
{
    const int clamped = std::clamp(idx, 0, 1);
    activeSamplerDeck = clamped;
    stepGrid.setActiveSampler(clamped);
    proHudOverlay.setActiveSampler(clamped);
    chaosLoopButton.setButtonText("STOP ALL");
    chaosLoopButton.setToggleState(false, juce::dontSendNotification);
    updateChaosBankLabel();
    repaint();
}

void OldSchoolBoxView::updateChaosBankLabel()
{
    const auto& bus = activeSamplerBus();
    const int selPad = std::clamp(bus.selectedPad.load(std::memory_order_relaxed), 0, ChaosSampleBus::NUM_PADS - 1);
    const juce::String nextTxt = "P" + juce::String(selPad + 1) + "  " + bus.getPadDisplayName(selPad);
    if (chaosBankButton.getButtonText() != nextTxt)
        chaosBankButton.setButtonText(nextTxt);
}

// ── Resizable wrapper editor ──────────────────────────────────────────────────

static UserPrefs::Data applyGlobalUserPrefsOnce()
{
    const auto prefs = UserPrefs::load(UserPrefs::defaultSettingsFile(), SpaceColours::NUM_THEMES);
    SpaceColours::vizMode() = prefs.vizMode;
    return prefs;
}

OldSchoolBoxEditor::OldSchoolBoxEditor(OldSchoolBoxProcessor& p)
    : AudioProcessorEditor(&p),
      view((applyGlobalUserPrefsOnce(), p))
{
    addAndMakeVisible(view);
    setWantsKeyboardFocus(true);

    const int bw = OldSchoolBoxView::baseWidth();
    const int bh = OldSchoolBoxView::baseHeight();
    const double aspect = static_cast<double>(bw) / static_cast<double>(bh);

    setResizable(true, true);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio(aspect);
    setResizeLimits(static_cast<int>(std::round(bw * 0.65)),
                    static_cast<int>(std::round(bh * 0.65)),
                    static_cast<int>(std::round(bw * 2.00)),
                    static_cast<int>(std::round(bh * 2.00)));

    float initScale = 1.0f;
    if (const auto* disp = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
    {
        const auto area = disp->userArea;
        const float maxW = static_cast<float>(area.getWidth()) * 0.92f;
        const float maxH = static_cast<float>(area.getHeight()) * 0.88f;
        initScale = std::min({ 1.0f, maxW / static_cast<float>(bw), maxH / static_cast<float>(bh) });
        initScale = std::clamp(initScale, 0.65f, 1.0f);
    }

    const auto prefs = UserPrefs::load(UserPrefs::defaultSettingsFile(), SpaceColours::NUM_THEMES);
    if (prefs.zoom >= 0.65 && prefs.zoom <= 2.00)
        initScale = static_cast<float>(prefs.zoom);

    lastSavedZoom = static_cast<double>(initScale);
    setSize(static_cast<int>(std::round(static_cast<float>(bw) * initScale)),
            static_cast<int>(std::round(static_cast<float>(bh) * initScale)));
    prefsReady = true;
}

void OldSchoolBoxEditor::resized()
{
    const float bw = static_cast<float>(OldSchoolBoxView::baseWidth());
    const float bh = static_cast<float>(OldSchoolBoxView::baseHeight());
    const float scale = std::min(static_cast<float>(getWidth()) / bw,
                                 static_cast<float>(getHeight()) / bh);
    view.setBounds(0, 0, OldSchoolBoxView::baseWidth(), OldSchoolBoxView::baseHeight());
    view.setTransform(juce::AffineTransform::scale(scale));

    if (prefsReady && isShowing() && std::abs(static_cast<double>(scale) - lastSavedZoom) > 0.015)
    {
        lastSavedZoom = static_cast<double>(scale);
        UserPrefs::saveZoom(lastSavedZoom);
    }
}

bool OldSchoolBoxEditor::keyPressed(const juce::KeyPress& key)
{
    return view.keyPressed(key);
}

void OldSchoolBoxView::showSamplerFxMenu(int deckIdx)
{
    if (deckIdx < 0 || deckIdx > 1) return;
    const int slot = OsbBus::COUNT + deckIdx;
    auto& cfg = processorRef.slotFx.config[static_cast<size_t>(slot)];
    const int curType = cfg.type.load(std::memory_order_relaxed);
    const int curMode = cfg.mode.load(std::memory_order_relaxed);
    const float curMix = cfg.mix.load(std::memory_order_relaxed);
    const float curPar = cfg.param.load(std::memory_order_relaxed);
    const juce::String dName = (deckIdx == 0) ? "SAMPLER A" : "SAMPLER B";

    juce::PopupMenu menu;
    menu.addSectionHeader(dName + " // ASSIGNABLE FX");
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

    juce::Component::SafePointer<OldSchoolBoxView> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&samplerFxBtn[deckIdx]),
        [safeThis, deckIdx, slot, dName](int r) {
            if (safeThis == nullptr || r <= 0) return;
            auto& c = safeThis->processorRef.slotFx.config[static_cast<size_t>(slot)];
            static constexpr float kMixF[5] = { 0.25f, 0.50f, 0.75f, 0.85f, 1.00f };
            static constexpr float kParF[5] = { 0.00f, 0.25f, 0.50f, 0.75f, 1.00f };
            if (r >= 100 && r < 100 + SlotOneShotFx::TypeCount)
            {
                const int chosen = r - 100;
                if (chosen != SlotOneShotFx::Off)
                    safeThis->lastSamplerFxType[static_cast<size_t>(deckIdx)] = chosen;
                c.type.store(chosen, std::memory_order_release);
                MusicalUnits::hud().text = dName + "  FX: " + SlotOneShotFx::typeName(chosen);
            }
            else if (r >= 200 && r < 200 + SlotOneShotFx::ModeCount)
            {
                const int newMode = r - 200;
                if (newMode != SlotOneShotFx::Momentary)
                    c.held.store(false, std::memory_order_release);
                c.mode.store(newMode, std::memory_order_release);
                MusicalUnits::hud().text = dName + "  MODE: " + SlotOneShotFx::modeName(newMode);
            }
            else if (r >= 400 && r < 405)
            {
                c.mix.store(kMixF[r - 400], std::memory_order_release);
                MusicalUnits::hud().text = dName + "  FX MIX: " + juce::String(static_cast<int>(kMixF[r - 400] * 100.0f)) + "%";
            }
            else if (r >= 500 && r < 505)
            {
                c.param.store(kParF[r - 500], std::memory_order_release);
                MusicalUnits::hud().text = dName + "  FX PARAM: " + juce::String(static_cast<int>(kParF[r - 500] * 100.0f)) + "%";
            }
            MusicalUnits::hud().activeParamId.clear();
            MusicalUnits::hud().lastUpdateMs = juce::Time::getMillisecondCounterHiRes();
            safeThis->repaint();
        });
}

void OldSchoolBoxView::showLimiterMenu()
{
    const float curCeil = processorRef.apvts.getRawParameterValue(ParamId::MASTER_LIM_CEIL)->load();
    const float curTrim = processorRef.apvts.getRawParameterValue(ParamId::MASTER_LIM_TRIM)->load();

    static constexpr float kCeils[6] = { -0.3f, -0.5f, -1.0f, -1.5f, -2.0f, -3.0f };
    static constexpr float kTrims[8] = { -6.0f, -3.0f, -1.5f, 0.0f, 1.5f, 3.0f, 4.5f, 6.0f };

    juce::PopupMenu menu;
    menu.addSectionHeader("MASTER TRUE-PEAK LIMITER");
    {
        juce::PopupMenu ceilSub;
        for (int i = 0; i < 6; ++i)
            ceilSub.addItem(100 + i, juce::String(kCeils[i], 1) + " dBTP" + (i == 0 ? " (Club)" : (i == 2 ? " (Streaming)" : "")),
                            true, std::abs(curCeil - kCeils[i]) < 0.06f);
        menu.addSubMenu("Ceiling (" + juce::String(curCeil, 1) + " dBTP)", ceilSub);
    }
    {
        juce::PopupMenu trimSub;
        for (int i = 0; i < 8; ++i)
        {
            const juce::String lbl = (kTrims[i] > 0.0f ? "+" : "") + juce::String(kTrims[i], 1) + " dB"
                                   + (std::abs(kTrims[i]) < 0.05f ? " (Nominal)" : "");
            trimSub.addItem(200 + i, lbl, true, std::abs(curTrim - kTrims[i]) < 0.06f);
        }
        menu.addSubMenu("Input Trim (" + juce::String(curTrim >= 0.0f ? "+" : "") + juce::String(curTrim, 1) + " dB)", trimSub);
    }

    juce::Component::SafePointer<OldSchoolBoxView> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&masterLimButton),
        [safeThis](int r) {
            if (safeThis == nullptr || r <= 0) return;
            if (r >= 100 && r < 106)
            {
                const float v = kCeils[r - 100];
                if (auto* p = safeThis->processorRef.apvts.getParameter(ParamId::MASTER_LIM_CEIL))
                    p->setValueNotifyingHost(p->convertTo0to1(v));
                MusicalUnits::publishHud("LIM CEILING", ParamId::MASTER_LIM_CEIL, v);
            }
            else if (r >= 200 && r < 208)
            {
                const float v = kTrims[r - 200];
                if (auto* p = safeThis->processorRef.apvts.getParameter(ParamId::MASTER_LIM_TRIM))
                    p->setValueNotifyingHost(p->convertTo0to1(v));
                MusicalUnits::publishHud("LIM TRIM", ParamId::MASTER_LIM_TRIM, v);
            }
            safeThis->repaint();
        });
}

void OldSchoolBoxView::showSidechainMenu(juce::Component* target)
{
    auto rawVal = [&](const char* id) { return processorRef.apvts.getRawParameterValue(id)->load(); };
    const float curHold    = rawVal(ParamId::SC_HOLD);
    const int   curCurve   = static_cast<int>(std::lround(rawVal(ParamId::SC_CURVE)));
    const int   curSync    = static_cast<int>(std::lround(rawVal(ParamId::SC_SYNC)));
    const bool  curGhost   = rawVal(ParamId::SC_GHOST) > 0.5f;
    const bool  curB1Low   = rawVal(ParamId::SC_BASS1_LOWBAND) > 0.5f;
    const bool  curB2Low   = rawVal(ParamId::SC_BASS2_LOWBAND) > 0.5f;
    const float curShelfHz = rawVal(ParamId::SC_SHELF_HZ);
    const float curFxDep   = rawVal(ParamId::SC_FX_DEPTH);
    const float curSmpDep  = rawVal(ParamId::SC_SAMPLER_DEPTH);
    const float curTomDep  = rawVal(ParamId::SC_TOM_DEPTH);
    const float curRel     = rawVal(ParamId::SC_RELEASE);

    static constexpr float kHolds[5]    = { 0.0f, 0.015f, 0.030f, 0.050f, 0.080f };
    static constexpr const char* kCurves[4] = { "EXP (Punchy)", "LIN (Linear)", "S-CURVE (Smooth)", "CONVEX (Hard Pump)" };
    static constexpr const char* kSyncs[6]  = { "FREE (ms)", "1/16", "1/8", "1/8 Dotted", "1/4", "1/2" };
    static constexpr float kRels[5]     = { 0.05f, 0.10f, 0.15f, 0.25f, 0.40f };
    static constexpr float kShelves[5]  = { 100.0f, 150.0f, 200.0f, 250.0f, 300.0f };
    static constexpr float kDepths[5]   = { 0.0f, 0.25f, 0.45f, 0.70f, 0.90f };

    juce::PopupMenu menu;
    menu.addSectionHeader("SIDECHAIN PUMP ENGINE");

    {
        juce::PopupMenu sub;
        for (int i = 0; i < 4; ++i) sub.addItem(100 + i, kCurves[i], true, curCurve == i);
        menu.addSubMenu("Curve: " + juce::String(kCurves[std::clamp(curCurve, 0, 3)]), sub);
    }
    {
        juce::PopupMenu sub;
        for (int i = 0; i < 6; ++i) sub.addItem(110 + i, kSyncs[i], true, curSync == i);
        menu.addSubMenu("Release Sync: " + juce::String(kSyncs[std::clamp(curSync, 0, 5)]), sub);
    }
    {
        juce::PopupMenu sub;
        for (int i = 0; i < 5; ++i)
            sub.addItem(120 + i, juce::String(static_cast<int>(std::lround(kRels[i] * 1000.0f))) + " ms",
                        true, std::abs(curRel - kRels[i]) < 0.02f);
        menu.addSubMenu("Free Release (" + juce::String(static_cast<int>(std::lround(curRel * 1000.0f))) + " ms)", sub);
    }
    {
        juce::PopupMenu sub;
        for (int i = 0; i < 5; ++i)
            sub.addItem(130 + i, juce::String(static_cast<int>(std::lround(kHolds[i] * 1000.0f))) + " ms",
                        true, std::abs(curHold - kHolds[i]) < 0.005f);
        menu.addSubMenu("Peak Hold (" + juce::String(static_cast<int>(std::lround(curHold * 1000.0f))) + " ms)", sub);
    }
    menu.addSeparator();
    menu.addItem(200, "Ghost Kick (Duck Even When Kick Muted)", true, curGhost);
    menu.addItem(201, "BASS 1 Low-Band Shelf Only (Unchecked = Full-Band)", true, curB1Low);
    menu.addItem(202, "ACID 2 Low-Band Shelf Only (Unchecked = Full-Band)", true, curB2Low);
    {
        juce::PopupMenu sub;
        for (int i = 0; i < 5; ++i)
            sub.addItem(210 + i, juce::String(static_cast<int>(kShelves[i])) + " Hz",
                        true, std::abs(curShelfHz - kShelves[i]) < 15.0f);
        menu.addSubMenu("Low-Band Shelf (" + juce::String(static_cast<int>(std::lround(curShelfHz))) + " Hz)", sub);
    }
    menu.addSeparator();
    auto addDepthSub = [&](const juce::String& title, float cur, int baseId) {
        juce::PopupMenu sub;
        for (int i = 0; i < 5; ++i)
            sub.addItem(baseId + i, juce::String(static_cast<int>(std::lround(kDepths[i] * 100.0f))) + "%",
                        true, std::abs(cur - kDepths[i]) < 0.08f);
        menu.addSubMenu(title + " (" + juce::String(static_cast<int>(std::lround(cur * 100.0f))) + "%)", sub);
    };
    addDepthSub("Master FX Wet Duck", curFxDep,  300);
    addDepthSub("Sampler A/B Duck",   curSmpDep, 310);
    addDepthSub("Tom / Percs Duck",   curTomDep, 320);

    juce::Component::SafePointer<OldSchoolBoxView> safeThis(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(target ? target : &masterScButton),
        [safeThis](int r) {
            if (safeThis == nullptr || r <= 0) return;
            auto setP = [&](const char* id, float val, const char* hud) {
                if (auto* p = safeThis->processorRef.apvts.getParameter(id))
                    p->setValueNotifyingHost(p->convertTo0to1(val));
                MusicalUnits::publishHud(hud, id, val);
            };
            if (r >= 100 && r < 104) setP(ParamId::SC_CURVE, static_cast<float>(r - 100), "SC CURVE");
            else if (r >= 110 && r < 116) setP(ParamId::SC_SYNC, static_cast<float>(r - 110), "SC SYNC");
            else if (r >= 120 && r < 125) setP(ParamId::SC_RELEASE, kRels[r - 120], "SC RELEASE");
            else if (r >= 130 && r < 135) setP(ParamId::SC_HOLD, kHolds[r - 130], "SC HOLD");
            else if (r == 200) setP(ParamId::SC_GHOST, safeThis->processorRef.apvts.getRawParameterValue(ParamId::SC_GHOST)->load() > 0.5f ? 0.0f : 1.0f, "SC GHOST");
            else if (r == 201) setP(ParamId::SC_BASS1_LOWBAND, safeThis->processorRef.apvts.getRawParameterValue(ParamId::SC_BASS1_LOWBAND)->load() > 0.5f ? 0.0f : 1.0f, "SC B1 BAND");
            else if (r == 202) setP(ParamId::SC_BASS2_LOWBAND, safeThis->processorRef.apvts.getRawParameterValue(ParamId::SC_BASS2_LOWBAND)->load() > 0.5f ? 0.0f : 1.0f, "SC B2 BAND");
            else if (r >= 210 && r < 215) setP(ParamId::SC_SHELF_HZ, kShelves[r - 210], "SC SHELF");
            else if (r >= 300 && r < 305) setP(ParamId::SC_FX_DEPTH, kDepths[r - 300], "SC FX DEPTH");
            else if (r >= 310 && r < 315) setP(ParamId::SC_SAMPLER_DEPTH, kDepths[r - 310], "SC SMP DEPTH");
            else if (r >= 320 && r < 325) setP(ParamId::SC_TOM_DEPTH, kDepths[r - 320], "SC TOM DEPTH");
            safeThis->repaint();
        });
}
