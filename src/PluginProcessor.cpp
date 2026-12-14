#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "core/MidiRouter.h"
#include "core/TransportSync.h"
#include "core/ParamIds.h"
#include "core/UserPrefs.h"
#include "voices/DspConstants.h"

static constexpr uint64_t kDefaultPatterns[8] = {
    0x1111, 0x1010, 0x0444, 0x0080, 0x0400, 0x2000, 0x0204, 0x2080
};

OldSchoolBoxProcessor::OldSchoolBoxProcessor()
    : AudioProcessor(BusesProperties()
        .withOutput("Main",  juce::AudioChannelSet::stereo(), true)
        .withOutput("Kick",  juce::AudioChannelSet::stereo(), false)
        .withOutput("Snare", juce::AudioChannelSet::stereo(), false)
        .withOutput("Hats",  juce::AudioChannelSet::stereo(), false)
        .withOutput("Tom",   juce::AudioChannelSet::stereo(), false)
        .withOutput("Perc1", juce::AudioChannelSet::stereo(), false)
        .withOutput("Perc2", juce::AudioChannelSet::stereo(), false)
        .withOutput("Bass1",    juce::AudioChannelSet::stereo(), false)
        .withOutput("Bass2",    juce::AudioChannelSet::stereo(), false)
        .withOutput("SamplerA", juce::AudioChannelSet::stereo(), false)
        .withOutput("SamplerB", juce::AudioChannelSet::stereo(), false)),
      apvts(*this, nullptr, "STATE", ParamLayout::create()),
      voiceBank(apvts)
{
    lastSteps.fill(-1);
    pendingMidiNotes.fill(-1);
    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
    {
        sequencer.setPattern(ch, kDefaultPatterns[ch]);
        activeQuickSlot[idx(ch)] = -1;
        for (int s = 0; s < ChannelPatternPresets::SLOTS_PER_CH; ++s)
            quickSlots[idx(ch)][static_cast<size_t>(s)] = ChannelPatternPresets::factorySlot(ch, s);
    }
    for (int ch = 0; ch < OsbBus::COUNT; ++ch)
    {
        volParams[idx(ch)] = apvts.getRawParameterValue(ParamId::vol(ch));
        panParams[idx(ch)] = apvts.getRawParameterValue(ParamId::pan(ch));
    }
    auto pRaw = [&](const char* id) { return apvts.getRawParameterValue(id); };
    procParams.swing        = pRaw(ParamId::SWING);
    procParams.midiOut      = pRaw(ParamId::MIDI_OUT);
    procParams.autoEnable   = pRaw(ParamId::AUTO_ENABLE);
    procParams.autoMut      = pRaw(ParamId::AUTO_MUTATION);
    procParams.autoDrift    = pRaw(ParamId::AUTO_DRIFT);
    procParams.chaosEnable  = pRaw(ParamId::CHAOS_ENABLE);
    procParams.chaosBank    = pRaw(ParamId::CHAOS_BANK);
    procParams.chaosDens    = pRaw(ParamId::CHAOS_DENSITY);
    procParams.chaosGate    = pRaw(ParamId::CHAOS_GATE);
    procParams.chaosGrit    = pRaw(ParamId::CHAOS_GRIT);
    procParams.chaosPitch   = pRaw(ParamId::CHAOS_PITCH);
    procParams.chaosVol     = pRaw(ParamId::CHAOS_VOL);
    procParams.chaosClean   = pRaw(ParamId::CHAOS_CLEAN);
    procParams.chaosDuck    = pRaw(ParamId::CHAOS_DUCK);
    procParams.chaosBEnable = pRaw(ParamId::CHAOS_B_ENABLE);
    procParams.chaosBBank   = pRaw(ParamId::CHAOS_B_BANK);
    procParams.chaosBDens   = pRaw(ParamId::CHAOS_B_DENSITY);
    procParams.chaosBGate   = pRaw(ParamId::CHAOS_B_GATE);
    procParams.chaosBGrit   = pRaw(ParamId::CHAOS_B_GRIT);
    procParams.chaosBPitch  = pRaw(ParamId::CHAOS_B_PITCH);
    procParams.chaosBVol    = pRaw(ParamId::CHAOS_B_VOL);
    procParams.chaosBClean  = pRaw(ParamId::CHAOS_B_CLEAN);
    procParams.chaosBDuck   = pRaw(ParamId::CHAOS_B_DUCK);
    procParams.monoSub      = pRaw(ParamId::MONO_SUB);
    procParams.dubThrow     = pRaw(ParamId::DUB_THROW);
    procParams.tight        = pRaw(ParamId::TIGHT);
    procParams.masterDrive  = pRaw(ParamId::MASTER_DRIVE);
    procParams.delayFb      = pRaw(ParamId::DELAY_FB);
    procParams.delayMix     = pRaw(ParamId::DELAY_MIX);
    procParams.delaySync    = pRaw(ParamId::DELAY_SYNC);
    procParams.delayTime    = pRaw(ParamId::DELAY_TIME);
    procParams.reverbSize   = pRaw(ParamId::REVERB_SIZE);
    procParams.reverbMix    = pRaw(ParamId::REVERB_MIX);
    procParams.compAmt      = pRaw(ParamId::COMP_AMOUNT);
    procParams.spiralDrive  = pRaw(ParamId::SPIRAL_DRIVE);
    procParams.compMix      = pRaw(ParamId::MASTER_COMP_MIX);
    procParams.drivePost    = pRaw(ParamId::MASTER_DRIVE_POST);
    procParams.fxBypass     = pRaw(ParamId::MASTER_FX_BYPASS);
    procParams.masterClip   = pRaw(ParamId::MASTER_CLIP);
    procParams.limOn        = pRaw(ParamId::MASTER_LIM_ON);
    procParams.limCeil      = pRaw(ParamId::MASTER_LIM_CEIL);
    procParams.limTrim      = pRaw(ParamId::MASTER_LIM_TRIM);
    procParams.monoCheck    = pRaw(ParamId::MASTER_MONO_CHECK);
    procParams.dim          = pRaw(ParamId::MASTER_DIM);
    procParams.xyX          = pRaw(ParamId::XY_X);
    procParams.xyY          = pRaw(ParamId::XY_Y);
    procParams.xyMix        = pRaw(ParamId::XY_MIX);
    procParams.xyMode       = pRaw(ParamId::XY_MODE);
    procParams.xyTarget     = pRaw(ParamId::XY_TARGET);
    procParams.xyHold       = pRaw(ParamId::XY_HOLD);
    procParams.isoKillLow   = pRaw(ParamId::ISO_KILL_LOW);
    procParams.isoKillMid   = pRaw(ParamId::ISO_KILL_MID);
    procParams.isoKillHigh  = pRaw(ParamId::ISO_KILL_HIGH);
    procParams.djFilter     = pRaw(ParamId::DJ_FILTER);
    procParams.masterVol    = pRaw(ParamId::MASTER_VOL);

    midiLearn.init(apvts);
    midiFlushTimer.startTimerHz(60);
    voiceBank.setLfoBank(&beatLfo);
    chaosBus.initDefaultPadBanks(0);
    chaosBusB.initDefaultPadBanks(4);
    initSceneParamPtrs();
    for (int s = 0; s < Scenes::COUNT; ++s)
    {
        Scenes::capture(scenes[idx(s)], sequencer);
        captureSceneParams(s);
    }
    const auto prefs = UserPrefs::load(UserPrefs::defaultSettingsFile(), 18);
    instanceThemeIdx.store(prefs.themeIdx, std::memory_order_release);
    instanceKnobStyle.store(prefs.knobStyle, std::memory_order_release);
}

bool OldSchoolBoxProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    if (layouts.outputBuses.isEmpty() || layouts.outputBuses.size() > 1 + TOTAL_AUX_BUSES)
        return false;
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    for (int i = 1; i < layouts.outputBuses.size(); ++i)
    {
        const auto& set = layouts.outputBuses.getReference(i);
        if (!set.isDisabled() && set != juce::AudioChannelSet::stereo())
            return false;
    }
    return true;
}

void OldSchoolBoxProcessor::prepareToPlay(double sampleRate, int)
{
    lastSteps.fill(-1);
    prevBar = -1;
    internalPpq = 0.0;
    currentSampleRate = sampleRate;
    crossoverAlpha     = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 300.0 / sampleRate));
    tightCrossoverAlpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 150.0 / sampleRate));
    tightHpAlpha       = static_cast<float>(std::exp(-Dsp::TWO_PI * 40.0  / sampleRate));
    tightHpL = tightHpR = 0.0f;
    tightHpPrevL = tightHpPrevR = 0.0f;

    // Master 8 Hz DC Blocker + Linkwitz-Riley LR4 (24 dB/oct) Side HPF @ 120 Hz + Reverb/Delay HPFs
    masterDcAlpha = static_cast<float>(std::exp(-Dsp::TWO_PI * 8.0 / sampleRate));
    masterDcPrevL = masterDcOutL = masterDcPrevR = masterDcOutR = 0.0f;
    {
        // Butterworth 2nd-order HPF @ 120 Hz (Q = 0.70710678); cascaded twice = true LR4 (24 dB/oct)!
        const double w0 = Dsp::TWO_PI * 120.0 / sampleRate;
        const double cosW = std::cos(w0);
        const double alpha = std::sin(w0) / std::sqrt(2.0);
        const double a0 = 1.0 + alpha;
        lr4B0 = static_cast<float>(((1.0 + cosW) * 0.5) / a0);
        lr4B1 = static_cast<float>((-(1.0 + cosW)) / a0);
        lr4B2 = lr4B0;
        lr4A1 = static_cast<float>((-2.0 * cosW) / a0);
        lr4A2 = static_cast<float>((1.0 - alpha) / a0);
        sideLr4A = {};
        sideLr4B = {};
        midLr4A  = {};
        midLr4B  = {};
        midAp2   = {};
        sideAp2  = {};
        bypDcPrevL = bypDcOutL = bypDcPrevR = bypDcOutR = 0.0f;
        bypAp2L  = {};
        bypAp2R  = {};
        bypIsoAp1[0] = bypIsoAp1[1] = {};
        bypIsoAp2[0] = bypIsoAp2[1] = {};
    }
    fxWetHpAlpha = static_cast<float>(std::exp(-Dsp::TWO_PI * 250.0 / sampleRate));
    delHpAlpha   = static_cast<float>(std::exp(-Dsp::TWO_PI * 300.0 / sampleRate));
    delLpAlpha   = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 6000.0 / sampleRate));
    delHp1L = delHp1PrevL = delHp2L = delHp2PrevL = 0.0f;
    delHp1R = delHp1PrevR = delHp2R = delHp2PrevR = 0.0f;
    delLpL  = delLpR      = 0.0f;
    revWetHpL = revWetHpR = revWetPrevL = revWetPrevR = 0.0f;
    reverbContentHold = 0;

    // Parameter smoothing (~10 ms) (#28)
    paramSmoothAlpha = 1.0f - static_cast<float>(std::exp(-1.0 / (0.010 * sampleRate)));
    toggleRampStep   = static_cast<float>(1.0 / (0.005 * sampleRate));
    for (int v = 0; v < OsbBus::COUNT; ++v)
        smAudible[idx(v)] = sequencer.isChannelAudible(v, anySamplerSolo()) ? 1.0f : 0.0f;
    smSamplerAudible[0] = isSamplerAudible(0) ? 1.0f : 0.0f;
    smSamplerAudible[1] = isSamplerAudible(1) ? 1.0f : 0.0f;
    smChaosVol[0] = loadParam(procParams.chaosVol);
    smChaosVol[1] = loadParam(procParams.chaosBVol);
    lastActiveXyTarget.store(chaosillator.target.load(std::memory_order_relaxed), std::memory_order_relaxed);
    smTight   = apvts.getRawParameterValue(ParamId::TIGHT)->load()    > 0.5f ? 1.0f : 0.0f;
    smMonoSub = apvts.getRawParameterValue(ParamId::MONO_SUB)->load() > 0.5f ? 1.0f : 0.0f;
    smDrive     = apvts.getRawParameterValue(ParamId::MASTER_DRIVE)->load();
    smDelayMix  = apvts.getRawParameterValue(ParamId::DELAY_MIX)->load();
    smReverbMix = apvts.getRawParameterValue(ParamId::REVERB_MIX)->load();
    smCompAmt   = apvts.getRawParameterValue(ParamId::COMP_AMOUNT)->load();
    smDjFilter  = apvts.getRawParameterValue(ParamId::DJ_FILTER)->load();
    smMasterVol = apvts.getRawParameterValue(ParamId::MASTER_VOL)->load();
    djSvfL = {}; djSvfR = {};
    cachedDjValid = false;
    delaySmoothCoeff = 1.0f - static_cast<float>(std::exp(-1.0 / (0.055 * sampleRate))); // 55 ms tape glide
    delayThrowAlpha  = 1.0f - static_cast<float>(std::exp(-1.0 / (0.005 * sampleRate))); // 5 ms send gate
    killFadeAlpha = 1.0f - static_cast<float>(std::exp(-1.0 / (0.012 * sampleRate))); // 12 ms clickless crossfade
    smKillSub     = 0.0f;
    for (int ch = 0; ch < OsbBus::COUNT; ++ch)
    {
        smVol[idx(ch)] = volParams[idx(ch)]->load();
        smPan[idx(ch)] = panParams[idx(ch)]->load();
        cachedPanIn[idx(ch)] = -1.0f;
    }

    voiceBank.prepare(sampleRate);
    chaosBus.prepare(sampleRate);
    chaosBusB.prepare(sampleRate);
    channelFx.prepare(sampleRate);
    slotFx.prepare(sampleRate);
    spiralFx.prepare(sampleRate);
    plateReverb.prepare(sampleRate);
    bandIsolator.prepare(sampleRate);
    bypIsoAp1[0] = bypIsoAp1[1] = {};
    bypIsoAp2[0] = bypIsoAp2[1] = {};
    chaosillator.prepare(sampleRate);
    masterDrive.prepare(sampleRate);
    masterClipper.prepare(sampleRate);
    glueComp.setMix(apvts.getRawParameterValue(ParamId::MASTER_COMP_MIX)->load());
    glueComp.prepare(sampleRate);
    masterLimiter.prepare(sampleRate);
    smClipAmt = apvts.getRawParameterValue(ParamId::MASTER_CLIP)->load();
    smMasterFxBypass = apvts.getRawParameterValue(ParamId::MASTER_FX_BYPASS)->load() > 0.5f ? 1.0f : 0.0f;
    smMonoCheck = apvts.getRawParameterValue(ParamId::MASTER_MONO_CHECK)->load() > 0.5f ? 1.0f : 0.0f;
    smDim = apvts.getRawParameterValue(ParamId::MASTER_DIM)->load() > 0.5f ? 1.0f : 0.0f;
    masterLimiter.setThreshold(0.90f);
    masterLimiter.setCeiling(0.966f); // -0.3 dBTP True-Peak ceiling (#30)
    const int limLatency = masterLimiter.getLatencySamples();
    setLatencySamples(limLatency);
    for (auto& ad : auxLatency) ad.prepare(limLatency);
    outMidiBuffer.ensureSize(2048);
    masterLimiter.setHeadroomDb(-1.5f);
    masterLimiter.setCeilingDb(apvts.getRawParameterValue(ParamId::MASTER_LIM_CEIL)->load());
    masterLimiter.setHeadroomDb(-1.5f + apvts.getRawParameterValue(ParamId::MASTER_LIM_TRIM)->load());
    masterLimiter.setBypass(apvts.getRawParameterValue(ParamId::MASTER_LIM_ON)->load() < 0.5f);
    masterLimiter.reset();
    analyzer.prepare(sampleRate);
    for (auto& cs : crossover) { cs.lpSide = 0.0f; }

    delay.size = std::max(2, static_cast<int>(std::ceil(sampleRate * 2.0)) + 2);
    delay.bufL.assign(static_cast<size_t>(delay.size), 0.0f);
    delay.bufR.assign(static_cast<size_t>(delay.size), 0.0f);
    delay.writePos = 0;
    delay.smoothedDelay = -1.0f;
    delay.throwSendEnv = 0.0f;
    delay.tailEnergy = 0.0f;
    delay.contentHold = 0;
    delay.throwTailActive = false;
}

void OldSchoolBoxProcessor::processBlock(juce::AudioBuffer<float>& buffer,
                                          juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    // ── PANIC: kill all active FX tails & Sampler pads cleanly on audio thread (0 allocs) ──
    bool panicMidiOff = false;
    std::array<int, Sequencer::NUM_CHANNELS> panicNotes {};
    panicNotes.fill(-1);
    if (panicRequest.exchange(false, std::memory_order_acquire))
    {
        plateReverb.reset();
        std::fill(delay.bufL.begin(), delay.bufL.end(), 0.0f);
        std::fill(delay.bufR.begin(), delay.bufR.end(), 0.0f);
        delay.tailEnergy = 0.0f;
        delay.contentHold = 0;
        delay.throwTailActive = false;
        delay.throwSendEnv = 0.0f;
        delHp1L = delHp1PrevL = delHp2L = delHp2PrevL = 0.0f;
        delHp1R = delHp1PrevR = delHp2R = delHp2PrevR = 0.0f;
        delLpL = delLpR = 0.0f;
        revWetHpL = revWetHpR = revWetPrevL = revWetPrevR = 0.0f;
        reverbContentHold = 0;
        spiralFx.resetStates();
        channelFx.resetStates();
        slotFx.clearPendingTriggers();
        slotFx.resetStates();
        bandIsolator.reset();
        bypIsoAp1[0] = bypIsoAp1[1] = {};
        bypIsoAp2[0] = bypIsoAp2[1] = {};
        bypDcPrevL = bypDcOutL = bypDcPrevR = bypDcOutR = 0.0f;
        bypAp2L = {}; bypAp2R = {};
        masterDcPrevL = masterDcOutL = masterDcPrevR = masterDcOutR = 0.0f;
        sideLr4A = {}; sideLr4B = {}; midLr4A = {}; midLr4B = {}; midAp2 = {}; sideAp2 = {};
        tightHpL = tightHpR = tightHpPrevL = tightHpPrevR = 0.0f;
        djSvfL = {}; djSvfR = {};
        for (auto& cs : crossover) { cs.lpSide = 0.0f; }
        masterDrive.reset();
        glueComp.reset();
        masterClipper.reset();
        masterLimiter.reset();
        for (auto& ad : auxLatency) ad.reset();
        chaosillator.reset();
        chaosBus.stopAllAudioThread();
        chaosBusB.stopAllAudioThread();
        voiceBank.panicSilence();
        midiHeldBassNotes.fill(-1);
        midiPrevHeldBassNotes.fill(-1);
        panicNotes = pendingMidiNotes;
        panicMidiOff = true;
        pendingMidiNotes.fill(-1);
    }

    // Sync BPM from DAW first so activeBpm and kickAudible are up-to-date before UI/MIDI triggers
    bool isHostPlaying = false;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            isHostPlaying = pos->getIsPlaying();
            if (auto bpm = pos->getBpm())
            {
                const float hBpm = static_cast<float>(*bpm);
                if (hBpm >= 20.0f && (isHostPlaying || std::abs(hBpm - lastHostBpm) > 0.05f))
                {
                    currentBpm.store(hBpm, std::memory_order_relaxed);
                    lastHostBpm = hBpm;
                }
            }
        }
    }
    hostPlaying.store(isHostPlaying, std::memory_order_relaxed);

    const float baseBpm   = std::clamp(currentBpm.load(std::memory_order_relaxed), 40.0f, 240.0f);
    const float nudgePct  = isHostPlaying ? 0.0f : std::clamp(bpmNudgePercent.load(std::memory_order_relaxed), -6.0f, 6.0f);
    const float activeBpm = std::clamp(baseBpm * (1.0f + nudgePct * 0.01f), 40.0f, 240.0f);
    const bool  intPlay   = internalPlay.load(std::memory_order_acquire);
    const bool  anySmpSolo = anySamplerSolo();

    voiceBank.setActiveBpm(activeBpm);
    voiceBank.setKickAudible(sequencer.isChannelAudible(OsbBus::KICK, anySmpSolo));
    voiceBank.consumeUiTriggers();
    if (voiceBank.consumeKickTriggered())
        analyzer.notifyKickTrigger();
    if (!midi.isEmpty())
        midiInCount.fetch_add(1, std::memory_order_relaxed);
    midiLearn.processIncomingMidi(midi);
    TransportSync::EventQueue subBlockEvents;
    MidiRouter::process(midi, voiceBank, &subBlockEvents, buffer.getNumSamples(),
                        &sequencer, &internalPlay, &preFillSnapshot, &sceneDataLock,
                        &midiHeldBassNotes, &midiPrevHeldBassNotes);

    const float swing       = loadParam(procParams.swing);
    const bool  midiOut     = loadParam(procParams.midiOut) > 0.5f;
    const bool  autoEnabled = loadParam(procParams.autoEnable) > 0.5f;
    const float autoMut     = loadParam(procParams.autoMut);
    const float autoDr      = loadParam(procParams.autoDrift);

    // Capture anchor on rising edge of AUTO_ENABLE
    if (autoEnabled && !autoPrevEnabled)
    {
        Scenes::Snapshot snap;
        Scenes::capture(snap, sequencer);
        autoMode.setAnchor(snap);
    }
    autoPrevEnabled = autoEnabled;

    const bool  chaosOn    = loadParam(procParams.chaosEnable) > 0.5f;
    const int   chaosBank  = static_cast<int>(loadParam(procParams.chaosBank));
    const float chaosDens  = loadParam(procParams.chaosDens);
    const float chaosGate  = loadParam(procParams.chaosGate);
    const float chaosGrit  = loadParam(procParams.chaosGrit);
    const float chaosPitch = loadParam(procParams.chaosPitch);
    const float chaosVol   = loadParam(procParams.chaosVol);

    const bool  chaosBOn    = loadParam(procParams.chaosBEnable) > 0.5f;
    const int   chaosBBank  = static_cast<int>(loadParam(procParams.chaosBBank));
    const float chaosBDens  = loadParam(procParams.chaosBDens);
    const float chaosBGate  = loadParam(procParams.chaosBGate);
    const float chaosBGrit  = loadParam(procParams.chaosBGrit);
    const float chaosBPitch = loadParam(procParams.chaosBPitch);
    const float chaosBVol   = loadParam(procParams.chaosBVol);
    const bool  monoSubOn  = loadParam(procParams.monoSub) > 0.5f;
    const bool  dubThrowUi = dubThrowHeld.load(std::memory_order_acquire)
                          || (loadParam(procParams.dubThrow) > 0.5f);

    bool autoDubThrow = false;

    outMidiBuffer.clear();
    if (panicMidiOff && midiOut)
    {
        for (int c = 0; c < Sequencer::NUM_CHANNELS; ++c)
        {
            if (panicNotes[idx(c)] >= 0)
            {
                const int mCh = (c < 6) ? 10 : (c == 6 ? 1 : 2);
                outMidiBuffer.addEvent(juce::MidiMessage::noteOff(mCh, panicNotes[idx(c)]), 0);
            }
        }
    }
    // Snapshot block-start PPQ BEFORE TransportSync advances internalPpq so BeatLfo, ChannelInsertFx,
    // SpiralFx, and Chaosillator stay in exact 0-block phase alignment with sequencer events.
    const double blockStartInternalPpq = internalPpq;
    auto applySceneAudioCb = [](void* ctx, int slot) {
        static_cast<OldSchoolBoxProcessor*>(ctx)->applySceneParamsAudioThread(slot);
    };
    TransportSync::process(getPlayHead(), sequencer, voiceBank, lastSteps, prevBar, swing,
                            scenes.data(), preFillSnapshot, audioRng,
                            midiOut ? &outMidiBuffer : nullptr, pendingMidiNotes,
                            visualState,
                            autoEnabled ? &autoMode : nullptr, autoMut, autoDr,
                            intPlay, internalPpq, activeBpm, currentSampleRate, buffer.getNumSamples(),
                            &subBlockEvents, &quickSlots, applySceneAudioCb, this, &sceneDataLock,
                            exportMaxGlobalStep, anySmpSolo);

    // Fallback for non-deferred callers; deferred QntBoundary events dispatch sample-accurately below
    if (sequencer.qntBoundaryPulse.exchange(false, std::memory_order_acq_rel))
    {
        chaosBus.consumeQuantizedPads();
        chaosBusB.consumeQuantizedPads();
    }

    // Ensure incoming MIDI events are sorted even when sequencer transport is stopped
    subBlockEvents.sortByOffset();

    // Update Beat-Synced 32-Bar LFO Bank deterministically from host PPQ or internal clock
    double activePpq = intPlay ? blockStartInternalPpq : internalPpq;
    {
        if (isHostPlaying)
        {
            if (auto* ph = getPlayHead())
                if (auto pos = ph->getPosition())
                    if (auto ppq = pos->getPpqPosition())
                        activePpq = *ppq;
        }
        beatLfo.update(activePpq);
    }

    const int64_t chaosBar = sequencer.currentBar.load(std::memory_order_acquire);
    const int64_t chaosFillBar = sequencer.fillStartBar.load(std::memory_order_acquire);
    const bool chaosInFill = (chaosFillBar >= 0 && chaosBar == chaosFillBar);

    // Advance the visual sample counter (drives all decay envelopes in UI)
    visualState.advance(buffer.getNumSamples());

    if (midiOut)
    {
        // Replace the input MIDI buffer with our generated events for the host
        midi.clear();
        midi.addEvents(outMidiBuffer, 0, buffer.getNumSamples(), 0);
    }
    else
    {
        // MIDI out disabled — block incoming MIDI Thru and flush final NoteOff for any pending notes!
        midi.clear();
        for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
        {
            if (pendingMidiNotes[idx(ch)] >= 0)
            {
                const int midiCh = (ch >= OsbBus::BASS1) ? (MidiMap::BASS1_CH + (ch - OsbBus::BASS1)) : 10;
                midi.addEvent(juce::MidiMessage::noteOff(midiCh, pendingMidiNotes[idx(ch)]), 0);
                pendingMidiNotes[idx(ch)] = -1;
            }
        }
    }

    const int numSamples = buffer.getNumSamples();

    // Master FX params (cached atomic pointers, zero string lookups)
    const float driveAmt     = loadParam(procParams.masterDrive);
    const float delayFb      = loadParam(procParams.delayFb);
    const float delayMix     = loadParam(procParams.delayMix);
    const int   delaySyncDiv = static_cast<int>(loadParam(procParams.delaySync));
    const float reverbSize   = loadParam(procParams.reverbSize);
    const float reverbMix    = loadParam(procParams.reverbMix);
    const float compAmt      = loadParam(procParams.compAmt);
    const float spiralDrive  = loadParam(procParams.spiralDrive);
    const bool  tightMode    = loadParam(procParams.tight) > 0.5f;

    plateReverb.setParams(tightMode ? (reverbSize * 0.72f) : reverbSize, 0.30f);
    glueComp.setAmount(compAmt);

    // Pick crossover alpha based on TIGHT toggle
    const float xoAlpha = tightMode ? tightCrossoverAlpha : crossoverAlpha;

    // Calculate delay time — synced to BPM or free-running
    float delayTimeSec;
    if (delaySyncDiv > 0)
    {
        // BPM-synced divisions using activeBpm (respects DJ pitch nudge)
        const float beat = 60.0f / std::max(20.0f, activeBpm);
        // 0=off, 1=1/4, 2=1/8, 3=1/8d, 4=1/16, 5=1/16d, 6=1/32
        static constexpr float divMul[] = { 0.f, 1.0f, 0.5f, 0.75f, 0.25f, 0.375f, 0.125f };
        delayTimeSec = beat * divMul[std::clamp(delaySyncDiv, 0, 6)];
    }
    else
    {
        delayTimeSec = loadParam(procParams.delayTime);
    }
    const int delaySamples = std::max(1, std::min(static_cast<int>(delayTimeSec * currentSampleRate),
                                                     delay.size - 1));

    // ── Main stereo output + optional per-voice aux stereo outputs (buses 1..8) ──
    // Clear all active output buses BEFORE taking write pointers so JUCE marks buffers non-clear.
    buffer.clear();
    auto mainBus = getBusBuffer(buffer, false, 0);
    auto* mainL = mainBus.getWritePointer(0);
    auto* mainR = mainBus.getWritePointer(1);

    // BUG FIX: process in chunks to handle buffers > STACK_MAX (offline bounce)
    analyzer.beginBlock(numSamples);
    chaosBus.consumeManualTrigger(chaosBank);
    chaosBusB.consumeManualTrigger(chaosBBank);
    slotFx.consumeUiTriggers(activeBpm);
    const int activeAcidScale = sequencer.acidScale.load(std::memory_order_relaxed);
    const int oneShotStepSamples = std::max(64, static_cast<int>(std::lround((15.0 / static_cast<double>(std::max(40.0f, activeBpm))) * currentSampleRate)));

    constexpr int STACK_MAX = 2048;
    float tmpL[STACK_MAX], tmpR[STACK_MAX];
    float spiralInL[STACK_MAX], spiralInR[STACK_MAX];
    float xyBusL[STACK_MAX], xyBusR[STACK_MAX];
    float preMasterFxL[STACK_MAX], preMasterFxR[STACK_MAX];
    const float compMixTarget   = loadParam(procParams.compMix);
    const bool  drivePostFx     = loadParam(procParams.drivePost) > 0.5f;
    const bool  masterFxBypass  = loadParam(procParams.fxBypass) > 0.5f;
    const float clipTarget      = loadParam(procParams.masterClip);
    const bool  limOn           = loadParam(procParams.limOn) > 0.5f;
    const float limCeilDb       = loadParam(procParams.limCeil);
    const float limTrimDb       = loadParam(procParams.limTrim);
    const bool  monoCheckOn     = loadParam(procParams.monoCheck) > 0.5f;
    const bool  dimOn           = loadParam(procParams.dim) > 0.5f;
    const bool  chaosClean      = loadParam(procParams.chaosClean) > 0.5f;
    const bool  chaosDuckOn     = loadParam(procParams.chaosDuck) > 0.5f;
    const bool  chaosBClean     = loadParam(procParams.chaosBClean) > 0.5f;
    const bool  chaosBDuckOn    = loadParam(procParams.chaosBDuck) > 0.5f;
    const bool  isoKillLow      = loadParam(procParams.isoKillLow)  > 0.5f;
    const bool  isoKillMid      = loadParam(procParams.isoKillMid)  > 0.5f;
    const bool  isoKillHigh     = loadParam(procParams.isoKillHigh) > 0.5f;
    const float djTarget        = loadParam(procParams.djFilter);
    const float masterVolTarget = loadParam(procParams.masterVol);
    const bool  killSub         = killSubHeld.load(std::memory_order_relaxed);
    const bool  transportPlayingNow = sequencer.isPlaying.load(std::memory_order_relaxed);

    // Sync DAW-automated / MIDI-learned Chaosillator APVTS params -> atomics BEFORE snapshotting xyTarget
    {
        const float ax = loadParam(procParams.xyX);
        const float ay = loadParam(procParams.xyY);
        const float am = loadParam(procParams.xyMix);
        const int   amd = static_cast<int>(std::lround(loadParam(procParams.xyMode)));
        const int   atg = static_cast<int>(std::lround(loadParam(procParams.xyTarget)));
        const bool  ahd = loadParam(procParams.xyHold) > 0.5f;
        if (std::abs(ax - lastApvtsXyX.load(std::memory_order_relaxed)) > 1.0e-5f) { lastApvtsXyX.store(ax, std::memory_order_relaxed); chaosillator.padX.store(ax, std::memory_order_relaxed); }
        if (std::abs(ay - lastApvtsXyY.load(std::memory_order_relaxed)) > 1.0e-5f) { lastApvtsXyY.store(ay, std::memory_order_relaxed); chaosillator.padY.store(ay, std::memory_order_relaxed); }
        if (std::abs(am - lastApvtsXyMix.load(std::memory_order_relaxed)) > 1.0e-5f) { lastApvtsXyMix.store(am, std::memory_order_relaxed); chaosillator.wetScale.store(am, std::memory_order_relaxed); }
        if (amd != lastApvtsXyMode.load(std::memory_order_relaxed)) { lastApvtsXyMode.store(amd, std::memory_order_relaxed); chaosillator.mode.store(std::clamp(amd, 0, Chaosillator::ModeCount - 1), std::memory_order_relaxed); }
        if (atg != lastApvtsXyTarget.load(std::memory_order_relaxed)) { lastApvtsXyTarget.store(atg, std::memory_order_relaxed); chaosillator.target.store(std::clamp(atg, 0, Chaosillator::TargetCount - 1), std::memory_order_relaxed); }
        if (ahd != lastApvtsXyHold.load(std::memory_order_relaxed)) { lastApvtsXyHold.store(ahd, std::memory_order_relaxed); chaosillator.hold.store(ahd, std::memory_order_relaxed); }
    }
    // Single consistent xyTarget snapshot for the entire block (eliminates uninitialized xyBusL/R UB & dropped blocks)
    const int xyTarget = chaosillator.target.load(std::memory_order_relaxed);
    if (xyTarget != lastActiveXyTarget.load(std::memory_order_relaxed))
    {
        lastActiveXyTarget.store(xyTarget, std::memory_order_relaxed);
        chaosillator.notifyTargetChanged();
    }
    voiceBank.setKickAudible(sequencer.isChannelAudible(OsbBus::KICK, anySmpSolo));
    glueComp.setMix(compMixTarget);
    masterLimiter.setBypass(!limOn);
    masterLimiter.setCeilingDb(limCeilDb);
    masterLimiter.setHeadroomDb(-1.5f + limTrimDb);

    // True 1-sample-accurate sub-block splitting: split audio rendering at every scheduled
    // sequencer event's exact sampleOffset (identical timing at 32 or 2048 samples!)
    bool clippedThisBlock = false;
    int nextEventIdx = 0;
    for (int offset = 0; offset < numSamples; )
    {
    while (nextEventIdx < subBlockEvents.count
           && subBlockEvents.events[static_cast<size_t>(nextEventIdx)].sampleOffset <= offset)
    {
        const auto& ev = subBlockEvents.events[static_cast<size_t>(nextEventIdx)];
        if (ev.type == TransportSync::ScheduledEvent::Type::QntBoundary)
        {
            chaosBus.consumeQuantizedPads();
            chaosBusB.consumeQuantizedPads();
        }
        else if (ev.type == TransportSync::ScheduledEvent::Type::ChaosStep)
        {
            // 4x16 per-pad sequencer + live GATE/STUT always run on master clock (independent of AUTO)
            chaosBus.onPadSeqStep(ev.note, chaosBar, chaosGate, &audioRng, chaosOn);
            chaosBusB.onPadSeqStep(ev.note, chaosBar, chaosBGate, &audioRng, chaosBOn);
            bool dubA = false, dubB = false;
            if (chaosOn)
                chaosBus.onStep(ev.note, chaosBar, chaosInFill, chaosBank, chaosDens, chaosGate, chaosPitch, audioRng, dubA);
            if (chaosBOn)
                chaosBusB.onStep(ev.note, chaosBar, chaosInFill, chaosBBank, chaosBDens, chaosBGate, chaosBPitch, audioRng, dubB);
            if (dubA || dubB) autoDubThrow = true;
        }
        else if (ev.type == TransportSync::ScheduledEvent::Type::FxOneShot)
        {
            slotFx.triggerOneShot(ev.ch, oneShotStepSamples);
        }
        else
        {
            TransportSync::dispatchEvent(voiceBank, ev);
            if (voiceBank.consumeKickTriggered())
                analyzer.notifyKickTrigger();
        }
        ++nextEventIdx;
    }

    int nextSplit = std::min(numSamples, offset + STACK_MAX);
    if (nextEventIdx < subBlockEvents.count)
        nextSplit = std::min(nextSplit, subBlockEvents.events[static_cast<size_t>(nextEventIdx)].sampleOffset);

    const int blockSize = std::max(1, nextSplit - offset);
    std::memset(spiralInL, 0, static_cast<size_t>(blockSize) * sizeof(float));
    std::memset(spiralInR, 0, static_cast<size_t>(blockSize) * sizeof(float));
    if (xyTarget != Chaosillator::TargetMaster)
    {
        std::memset(xyBusL, 0, static_cast<size_t>(blockSize) * sizeof(float));
        std::memset(xyBusR, 0, static_cast<size_t>(blockSize) * sizeof(float));
    }

    const double chunkPpq = activePpq + (static_cast<double>(offset) * static_cast<double>(activeBpm)) / (60.0 * std::max(8000.0, currentSampleRate));
    for (int voice = 0; voice < OsbBus::COUNT; ++voice)
    {
        const bool active = voiceBank.isActive(voice);
        const bool audible = sequencer.isChannelAudible(voice, anySmpSolo);
        // A finished voice whose insert room / dub delay still holds echoes keeps running its
        // channel strip on silence, so the tail rings out instead of freezing until the next hit.
        const bool insertTail = channelFx.hasAudibleTail(voice) || slotFx.hasAudibleTail(voice);

        // Inactive voices only tick the bass sidechain. Muted voices keep rendering
        // (so their envelopes advance in real time) and fade through a ~5 ms ramp,
        // so mute, unmute and solo never cut a waveform mid-cycle.
        float& gSm = smAudible[idx(voice)];
        const float gTarget = audible ? 1.0f : 0.0f;
        if (!active && !insertTail)
        {
            gSm = gTarget;
            channelFx.advanceRampsWhenIdle(voice, blockSize);
            slotFx.advanceRampsWhenIdle(voice, blockSize);
            if (voice >= OsbBus::TOM)
                voiceBank.renderBus(voice, nullptr, nullptr, blockSize, 0.0f);
            // Drain any remaining lookahead samples in enabled DAW multi-out Aux bus so tails
            // are never truncated or pre-rung before the next hit.
            auto& lat = auxLatency[idx(voice)];
            if (lat.needsDrain())
            {
                const int auxIdxIdle = voice + 1;
                if (auxIdxIdle < getBusCount(false))
                {
                    if (auto* bus = getBus(false, auxIdxIdle); bus != nullptr && bus->isEnabled())
                    {
                        auto auxBuf = getBusBuffer(buffer, false, auxIdxIdle);
                        if (auxBuf.getNumChannels() >= 2)
                        {
                            auto* auxL = auxBuf.getWritePointer(0);
                            auto* auxR = auxBuf.getWritePointer(1);
                            for (int i = 0; i < blockSize; ++i)
                            {
                                float aL = 0.0f, aR = 0.0f;
                                lat.process(aL, aR);
                                auxL[offset + i] += aL;
                                auxR[offset + i] += aR;
                            }
                        }
                    }
                    else
                    {
                        lat.reset();
                    }
                }
            }
            continue;
        }

        const float targetVol = volParams[idx(voice)]->load();
        const float targetPan = panParams[idx(voice)]->load();

        // Render voice at unity into temp buffer, then apply click-free smoothed vol + equal-power pan
        std::memset(tmpL, 0, static_cast<size_t>(blockSize) * sizeof(float));
        std::memset(tmpR, 0, static_cast<size_t>(blockSize) * sizeof(float));
        voiceBank.renderBus(voice, tmpL, tmpR, blockSize, 1.0f);

        // ── Smoothed per-voice volume & equal-power panning (#28) ──
        float& vSm = smVol[idx(voice)];
        float& pSm = smPan[idx(voice)];
        float& cIn = cachedPanIn[idx(voice)];
        float& cL  = cachedPanL[idx(voice)];
        float& cR  = cachedPanR[idx(voice)];
        const bool chFxIdleOff = channelFx.isChannelIdleOff(voice);
        const bool slotFxIdleOff = slotFx.isSlotIdleOff(voice);
        for (int i = 0; i < blockSize; ++i)
        {
            vSm += paramSmoothAlpha * (targetVol - vSm);
            pSm += paramSmoothAlpha * (targetPan - pSm);
            if (std::abs(pSm - cIn) > 1.0e-7f)
            {
                cIn = pSm;
                cR  = fastSin(pSm * Dsp::HALF_PI_F);
                cL  = fastSin((1.0f - pSm) * Dsp::HALF_PI_F);
            }
            gSm = gTarget > gSm ? std::min(gTarget, gSm + toggleRampStep)
                                : std::max(gTarget, gSm - toggleRampStep);
            float mono = tmpL[i];
            if (!chFxIdleOff)
                channelFx.processPreFaderMono(voice, mono); // pre-fader mono saturation/HPF (level-invariant drive)
            const float s = mono * vSm * gSm;
            tmpL[i] = s * cL;
            tmpR[i] = s * cR;
        }
        analyzer.feedVoiceBlock(voice, tmpL, tmpR, blockSize);

        // ── Per-voice mono crossover (TIGHT toggle → tighter @ 150Hz; single Side LP with centered fast-skip) ──
        {
            auto& cs = crossover[idx(voice)];
            if (std::abs(pSm - 0.5f) >= 1.0e-5f || std::abs(targetPan - 0.5f) >= 1.0e-5f || std::abs(cs.lpSide) >= 1.0e-7f)
            {
                for (int i = 0; i < blockSize; ++i)
                {
                    const float side = 0.5f * (tmpL[i] - tmpR[i]);
                    cs.lpSide += xoAlpha * (side - cs.lpSide);
                    tmpL[i] -= cs.lpSide;
                    tmpR[i] += cs.lpSide;
                }
            }
        }

        // ── Write to individual aux stereo bus if enabled by DAW ──
        const int auxIdx = voice + 1;
        // ── Per-Channel Insert FX (8x2 fixed) + Assignable / One-Shot Per-Slot FX (Step-Lock / Hold / Latch) ──
        if (!chFxIdleOff || !slotFxIdleOff)
        {
            const double ppqPerSmp = static_cast<double>(activeBpm) / (60.0 * std::max(8000.0, currentSampleRate));
            for (int i = 0; i < blockSize; ++i)
            {
                if (!chFxIdleOff)
                    channelFx.processSample(voice, tmpL[i], tmpR[i], activeBpm, chunkPpq + static_cast<double>(i) * ppqPerSmp, /*postFaderOnly=*/true);
                if (!slotFxIdleOff)
                    slotFx.processSample(voice, tmpL[i], tmpR[i], activeBpm, activeAcidScale);
            }
        }

        if (auxIdx < getBusCount(false))
        {
            if (auto* bus = getBus(false, auxIdx); bus != nullptr && bus->isEnabled())
            {
                auto auxBuf = getBusBuffer(buffer, false, auxIdx);
                if (auxBuf.getNumChannels() >= 2)
                {
                    auto* auxL = auxBuf.getWritePointer(0);
                    auto* auxR = auxBuf.getWritePointer(1);
                    auto& lat = auxLatency[idx(voice)];
                    for (int i = 0; i < blockSize; ++i)
                    {
                        float aL = tmpL[i], aR = tmpR[i];
                        lat.process(aL, aR);
                        auxL[offset + i] += aL;
                        auxR[offset + i] += aR;
                    }
                }
            }
        }

        // ── Sum into main output (or exclusive Chaosillator bus) (+ tap PERC 1 & PERC 2 into Spiral FX send) ──
        const bool toSpiral = (voice == OsbBus::PERC1 || voice == OsbBus::PERC2);
        const bool toXy     = Chaosillator::matchesVoiceForTarget(xyTarget, voice);
        float* dstL = toXy ? xyBusL : (mainL + offset);
        float* dstR = toXy ? xyBusR : (mainR + offset);
        for (int i = 0; i < blockSize; ++i)
        {
            dstL[i] += tmpL[i];
            dstR[i] += tmpR[i];
            if (toSpiral)
            {
                spiralInL[i] += tmpL[i];
                spiralInR[i] += tmpR[i];
            }
        }
    }

    // ── Kick-driven wet ducking envelopes for Master Delay/Reverb/Spiral and Sampler A/B (#15/#27) ──
    float fxDuckBuf[STACK_MAX];
    float samplerDuckBuf[STACK_MAX];
    for (int i = 0; i < blockSize; ++i)
    {
        fxDuckBuf[i]      = voiceBank.tickFxDuck();
        samplerDuckBuf[i] = voiceBank.tickSamplerDuck();
    }

    // ── Underground Chaos Sample Bus A & B (per-deck Mute/Solo, Clean/Duck, Aux 9/10, independent XY routing) ──
    auto renderSamplerDeck = [&](int deckIdx, ChaosSampleBus& bus, bool busOn, float grit, float vol,
                                 float pitch, bool cleanOn, bool duckOn, bool toXy, int auxBusIdx) {
        const bool aud = isSamplerAudible(deckIdx);
        const float targetG = aud ? 1.0f : 0.0f;
        float& gSm = smSamplerAudible[static_cast<size_t>(deckIdx)];
        float& vSm = smChaosVol[static_cast<size_t>(deckIdx)];
        const int slotIdx = OsbBus::COUNT + deckIdx; // 8 = Sampler A, 9 = Sampler B
        const bool deckActive = busOn || bus.isPlaying();
        if (deckActive || slotFx.hasAudibleTail(slotIdx))
        {
            float* dstL = toXy ? xyBusL : (mainL + offset);
            float* dstR = toXy ? xyBusR : (mainR + offset);
            float* auxL = nullptr;
            float* auxR = nullptr;
            if (auxBusIdx < getBusCount(false))
            {
                if (auto* b = getBus(false, auxBusIdx); b != nullptr && b->isEnabled())
                {
                    auto auxBuf = getBusBuffer(buffer, false, auxBusIdx);
                    if (auxBuf.getNumChannels() >= 2)
                    {
                        auxL = auxBuf.getWritePointer(0);
                        auxR = auxBuf.getWritePointer(1);
                    }
                }
            }
            const bool slotOff = slotFx.isSlotIdleOff(slotIdx);
            auto& lat = auxLatency[static_cast<size_t>(auxBusIdx - 1)];
            if (deckActive)
                bus.beginAudioBlock();
            for (int i = 0; i < blockSize; ++i)
            {
                gSm = (targetG > gSm) ? std::min(targetG, gSm + toggleRampStep)
                                      : std::max(targetG, gSm - toggleRampStep);
                vSm += paramSmoothAlpha * (vol - vSm);
                float cL = 0.0f, cR = 0.0f;
                if (deckActive)
                    bus.process(cL, cR, grit, vSm, duckOn ? samplerDuckBuf[i] : 1.0f, pitch, busOn, cleanOn);
                if (!slotOff)
                    slotFx.processSample(slotIdx, cL, cR, activeBpm, activeAcidScale);
                cL *= gSm;
                cR *= gSm;
                if (deckIdx == 0) analyzer.feedChaosSample(cL, cR);
                else              analyzer.feedChaosBSample(cL, cR);
                if (auxL != nullptr)
                {
                    float aL = cL, aR = cR;
                    lat.process(aL, aR);
                    auxL[offset + i] += aL;
                    auxR[offset + i] += aR;
                }
                dstL[i] += cL;
                dstR[i] += cR;
                spiralInL[i] += cL;
                spiralInR[i] += cR;
            }
            if (deckActive)
                bus.endAudioBlock();
            else
                bus.decayIdleMeters(blockSize);
        }
        else
        {
            gSm = targetG;
            vSm = vol;
            bus.decayIdleMeters(blockSize);
            slotFx.advanceRampsWhenIdle(slotIdx, blockSize);
            auto& lat = auxLatency[static_cast<size_t>(auxBusIdx - 1)];
            if (lat.needsDrain() && auxBusIdx < getBusCount(false))
            {
                if (auto* b = getBus(false, auxBusIdx); b != nullptr && b->isEnabled())
                {
                    auto auxBuf = getBusBuffer(buffer, false, auxBusIdx);
                    if (auxBuf.getNumChannels() >= 2)
                    {
                        auto* auxL = auxBuf.getWritePointer(0);
                        auto* auxR = auxBuf.getWritePointer(1);
                        for (int i = 0; i < blockSize; ++i)
                        {
                            float aL = 0.0f, aR = 0.0f;
                            lat.process(aL, aR);
                            auxL[offset + i] += aL;
                            auxR[offset + i] += aR;
                        }
                    }
                }
                else
                {
                    lat.reset();
                }
            }
        }
    };
    renderSamplerDeck(0, chaosBus,  chaosOn,  chaosGrit,  chaosVol,  chaosPitch,  chaosClean,  chaosDuckOn,
                      Chaosillator::matchesSamplerAForTarget(xyTarget), OsbBus::COUNT + 1);
    renderSamplerDeck(1, chaosBusB, chaosBOn, chaosBGrit, chaosBVol, chaosBPitch, chaosBClean, chaosBDuckOn,
                      Chaosillator::matchesSamplerBForTarget(xyTarget), OsbBus::COUNT + 2);

    // ── Exclusive non-master Chaosillator routing (single channel / DRUMS / BASS / CHAOS) ──
    if (xyTarget != Chaosillator::TargetMaster)
    {
        chaosillator.processBlock(xyBusL, xyBusR, blockSize, activeBpm, chunkPpq, transportPlayingNow);
        for (int i = 0; i < blockSize; ++i)
        {
            mainL[offset + i] += xyBusL[i];
            mainR[offset + i] += xyBusR[i];
        }
    }

    // Snapshot pre-Master-FX dry mix, DC-, AP2(120 Hz)-, and AP2(250)+AP2(2500)-aligned with the
    // dry master bus so live A/B MASTER_FX_BYPASS crossfades have zero phase notches and zero DC pop.
    for (int i = 0; i < blockSize; ++i)
    {
        const float xL = mainL[offset + i];
        const float xR = mainR[offset + i];
        bypDcOutL = (xL - bypDcPrevL) + masterDcAlpha * bypDcOutL;
        bypDcPrevL = xL;
        bypDcOutR = (xR - bypDcPrevR) + masterDcAlpha * bypDcOutR;
        bypDcPrevR = xR;
        const float yL = lr4A2 * bypDcOutL + bypAp2L.z1;
        bypAp2L.z1 = lr4A1 * bypDcOutL - lr4A1 * yL + bypAp2L.z2;
        bypAp2L.z2 = bypDcOutL - lr4A2 * yL;
        const float yR = lr4A2 * bypDcOutR + bypAp2R.z1;
        bypAp2R.z1 = lr4A1 * bypDcOutR - lr4A1 * yR + bypAp2R.z2;
        bypAp2R.z2 = bypDcOutR - lr4A2 * yR;
        preMasterFxL[i] = yL;
        preMasterFxR[i] = yR;
    }
    bandIsolator.processAllpassMatchBlock(preMasterFxL, preMasterFxR, blockSize, bypIsoAp1, bypIsoAp2);

    // ── Master Drive ("Mackie 1202 Redline" 2× oversampled, smoothed #26/#28) — PRE-FX mode ──
    if (!drivePostFx && (driveAmt > 0.001f || smDrive > 0.001f || masterDrive.isBypassRamping()))
    {
        for (int i = 0; i < blockSize; ++i)
        {
            smDrive += paramSmoothAlpha * (driveAmt - smDrive);
            masterDrive.process(mainL[offset + i], mainR[offset + i], smDrive);
        }
    }

    // ── Spiral FX (Jet Flanger + 3/16 Gated Decaying Dub Delay + Distortion for Percs & Samples) ──
    spiralFx.process(spiralInL, spiralInR, mainL + offset, mainR + offset, fxDuckBuf,
                     blockSize, activeBpm, chunkPpq, spiralDrive);

    // ── Master Delay (4-pt Hermite Cubic tape delay + authentic Dub Throw send gate + 300 Hz HPF) ──
    const bool  throwActive   = dubThrowUi || autoDubThrow;
    if (throwActive)
        delay.throwTailActive = true;
    const bool  dubTailBoost  = throwActive || delay.throwTailActive;
    const float baseDelayFb   = tightMode ? (delayFb * 0.75f) : delayFb;
    const bool  delayNeeded   = dubTailBoost || delayMix > 0.001f || smDelayMix > 0.001f
                             || delay.throwSendEnv > 0.001f || delay.tailEnergy > 0.0015f
                             || delay.contentHold > 0;
    if (delayNeeded)
    {
        auto& dl = delay;
        const float targetDelay = static_cast<float>(delaySamples);
        if (dl.smoothedDelay < 0.0f)
            dl.smoothedDelay = targetDelay; // snap on first engage (no 55 ms pitch dive)
        const float smoothCoeff = delaySmoothCoeff;
        const float throwAlpha  = delayThrowAlpha;
        const float effDelayFb  = dubTailBoost ? std::max(baseDelayFb, 0.78f) : baseDelayFb;
        const float targetWet   = dubTailBoost ? std::max(delayMix, 0.58f) : delayMix;

        auto readHermite = [](const std::vector<float>& buf, int wPos, int sz, float del) -> float {
            const int di = static_cast<int>(del);
            const float f = del - static_cast<float>(di);
            int i1 = wPos - di;     if (i1 < 0)   i1 += sz;
            int i0 = i1 + 1;        if (i0 >= sz) i0 -= sz;
            int i2 = i1 - 1;        if (i2 < 0)   i2 += sz;
            int i3 = i2 - 1;        if (i3 < 0)   i3 += sz;
            const float y0 = buf[static_cast<size_t>(i0)];
            const float y1 = buf[static_cast<size_t>(i1)];
            const float y2 = buf[static_cast<size_t>(i2)];
            const float y3 = buf[static_cast<size_t>(i3)];
            const float c0 = y1;
            const float c1 = 0.5f * (y2 - y0);
            const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
            const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
            return ((c3 * f + c2) * f + c1) * f + c0;
        };

        float blockTailPeak = 0.0f;
        for (int i = 0; i < blockSize; ++i)
        {
            smDelayMix += paramSmoothAlpha * (targetWet - smDelayMix);
            dl.throwSendEnv += throwAlpha * ((throwActive ? 1.0f : 0.0f) - dl.throwSendEnv);
            dl.smoothedDelay += smoothCoeff * (targetDelay - dl.smoothedDelay);
            const float readDelay = std::max(2.0f, std::min(dl.smoothedDelay,
                                    static_cast<float>(dl.size - 3)));

            const float dL = readHermite(dl.bufL, dl.writePos, dl.size, readDelay);
            const float dR = readHermite(dl.bufR, dl.writePos, dl.size, readDelay);

            // Authentic Dub Console send gate: when DUB THROW is released, input send closes smoothly
            // (if base delayMix == 0) while existing echoes keep decaying freely on the beat!
            const float inSend = (delayMix > 0.001f) ? 1.0f : dl.throwSendEnv;
            const float sendL = mainL[offset + i] * inSend + dL * effDelayFb;
            const float sendR = mainR[offset + i] * inSend + dR * effDelayFb;

            delHp1L = delHpAlpha * (delHp1L + sendL - delHp1PrevL); delHp1PrevL = sendL;
            delHp2L = delHpAlpha * (delHp2L + delHp1L - delHp2PrevL); delHp2PrevL = delHp1L;
            delHp1R = delHpAlpha * (delHp1R + sendR - delHp1PrevR); delHp1PrevR = sendR;
            delHp2R = delHpAlpha * (delHp2R + delHp1R - delHp2PrevR); delHp2PrevR = delHp1R;

            // Gentle 6 kHz analog-style damping inside feedback loop (NaN/Inf protected)
            delLpL += delLpAlpha * (delHp2L - delLpL);
            delLpR += delLpAlpha * (delHp2R - delLpR);
            if (!std::isfinite(delLpL)) delLpL = 0.0f;
            if (!std::isfinite(delLpR)) delLpR = 0.0f;

            // Warm analog tape saturation inside feedback loop (tamed +2.8 dBFS ceiling vs old +7.5 dBFS)
            const float wrL = fastTanh(delLpL * 0.72f) * 1.38f;
            const float wrR = fastTanh(delLpR * 0.72f) * 1.38f;
            dl.bufL[static_cast<size_t>(dl.writePos)] = wrL;
            dl.bufR[static_cast<size_t>(dl.writePos)] = wrR;
            if (std::max(std::abs(wrL), std::abs(wrR)) > 1.0e-4f)
                dl.contentHold = static_cast<int>(readDelay) + 8;
            else if (dl.contentHold > 0)
                --dl.contentHold;

            // Balanced mono-leaning wet return (mid + 30% side) — rock-solid phase & club-safe
            const float wetMid  = 0.5f * (dL + dR);
            const float wetSide = 0.5f * (dL - dR) * 0.30f;
            const float wetAmt  = smDelayMix * fxDuckBuf[i] * 0.85f;
            mainL[offset + i] += (wetMid + wetSide) * wetAmt;
            mainR[offset + i] += (wetMid - wetSide) * wetAmt;

            blockTailPeak = std::max(blockTailPeak, std::max(std::abs(dL), std::abs(dR)));
            if (++dl.writePos >= dl.size) dl.writePos = 0;
        }
        dl.tailEnergy = blockTailPeak;
        if (!throwActive && dl.tailEnergy <= 0.0015f && dl.contentHold <= 0)
            dl.throwTailActive = false;
    }

    // ── Master Reverb (parallel send/return Dattorro plate tank: dry stays 0 dB, natural tail drain) ──
    if (reverbMix > 0.001f || smReverbMix > 0.001f || reverbContentHold > 0)
    {
        const int revDrainLen = static_cast<int>(currentSampleRate * 2.5);
        for (int i = 0; i < blockSize; ++i)
        {
            smReverbMix += paramSmoothAlpha * (reverbMix - smReverbMix);
            const float sendAmt = std::clamp(smReverbMix, 0.0f, 1.0f);
            const float inL = mainL[offset + i] * sendAmt;
            const float inR = mainR[offset + i] * sendAmt;
            float wL = 0.0f, wR = 0.0f;
            plateReverb.process(inL, inR, wL, wR);
            revWetHpL = fxWetHpAlpha * (revWetHpL + wL - revWetPrevL); revWetPrevL = wL;
            revWetHpR = fxWetHpAlpha * (revWetHpR + wR - revWetPrevR); revWetPrevR = wR;
            const float wetGain = 0.85f * fxDuckBuf[i];
            mainL[offset + i] += revWetHpL * wetGain;
            mainR[offset + i] += revWetHpR * wetGain;
            if (std::max(std::abs(inL), std::abs(inR)) > 1.0e-4f || std::max(std::abs(wL), std::abs(wR)) > 1.0e-4f)
                reverbContentHold = revDrainLen;
            else if (reverbContentHold > 0)
                --reverbContentHold;
        }
    }

    // ── Master 8 Hz DC Blocker (removes any accumulated DC bias before Glue/Phase/Limiter) ──
    for (int i = 0; i < blockSize; ++i)
    {
        const float xL = mainL[offset + i];
        const float xR = mainR[offset + i];
        masterDcOutL = (xL - masterDcPrevL) + masterDcAlpha * masterDcOutL;
        masterDcPrevL = xL;
        masterDcOutR = (xR - masterDcPrevR) + masterDcAlpha * masterDcOutR;
        masterDcPrevR = xR;
        mainL[offset + i] = masterDcOutL;
        mainR[offset + i] = masterDcOutR;
    }

    // ── Optional POST-FX Master Drive (saturates Reverb/Delay/Spiral tails before Glue) ──
    if (drivePostFx && (driveAmt > 0.001f || smDrive > 0.001f || masterDrive.isBypassRamping()))
    {
        for (int i = 0; i < blockSize; ++i)
        {
            smDrive += paramSmoothAlpha * (driveAmt - smDrive);
            masterDrive.process(mainL[offset + i], mainR[offset + i], smDrive);
        }
    }

    // ── Master Glue Compressor ──
    if (compAmt > 0.001f || smCompAmt > 0.001f)
    {
        for (int i = 0; i < blockSize; ++i)
        {
            smCompAmt += paramSmoothAlpha * (compAmt - smCompAmt);
            glueComp.setAmount(std::clamp(smCompAmt, 0.0f, 1.0f));
            glueComp.process(mainL[offset + i], mainR[offset + i]);
        }
        analyzer.setCompGrDb(glueComp.getAppliedReductionDb());
    }
    else
    {
        analyzer.setCompGrDb(0.0f);
    }

    // ── Master Linkwitz-Riley LR4 (24 dB/oct) Phase-Coherent M/S Mono-Maker (< 120 Hz Side HPF) ──
    // AP2(120 Hz) matches the exact phase of LR4 HPF(120 Hz) on both Mid and dry Side, eliminating
    // 180-deg L/R phase inversion near 120 Hz and preventing cancellation notches during toggle ramps.
    {
        auto runHp2 = [&](float x, BiquadState& st) -> float {
            const float y = lr4B0 * x + st.z1;
            st.z1 = lr4B1 * x - lr4A1 * y + st.z2;
            st.z2 = lr4B2 * x - lr4A2 * y;
            return y;
        };
        auto runAp2 = [&](float x, BiquadState& st) -> float {
            const float y = lr4A2 * x + st.z1;
            st.z1 = lr4A1 * x - lr4A1 * y + st.z2;
            st.z2 = x - lr4A2 * y;
            return y;
        };
        const float targetKill = killSub ? 1.0f : 0.0f;
        for (int i = 0; i < blockSize; ++i)
        {
            const float mid  = 0.5f * (mainL[offset + i] + mainR[offset + i]);
            const float side = 0.5f * (mainL[offset + i] - mainR[offset + i]);
            smMonoSub = monoSubOn ? std::min(1.0f, smMonoSub + toggleRampStep)
                                  : std::max(0.0f, smMonoSub - toggleRampStep);
            smKillSub += killFadeAlpha * (targetKill - smKillSub);
            const float midAligned  = runAp2(mid,  midAp2);
            const float sideAligned = runAp2(side, sideAp2);
            const float midLr4      = runHp2(runHp2(mid,  midLr4A),  midLr4B);
            const float sideLr4     = runHp2(runHp2(side, sideLr4A), sideLr4B);
            // Both MONO<120 and momentary KILL SUB crossfade AP2(120 Hz) -> LR4_HP(120 Hz):
            // 0-deg phase locked across 80..300 Hz, eliminating the -inf dB 120 Hz cancellation notch!
            const float midOut  = midAligned  + smKillSub * (midLr4 - midAligned);
            const float sideMix = std::max(smMonoSub, smKillSub);
            const float sideOut = sideAligned + sideMix * (sideLr4 - sideAligned);
            mainL[offset + i] = midOut + sideOut;
            mainR[offset + i] = midOut - sideOut;
        }
    }

    // ── TIGHT low-cut HP (pre-limiter) ──
    // Always run so the HP state is warm when TIGHT flips on.
    {
        for (int i = 0; i < blockSize; ++i)
        {
            smTight = tightMode ? std::min(1.0f, smTight + toggleRampStep)
                                : std::max(0.0f, smTight - toggleRampStep);
            const float xL = mainL[offset + i];
            const float xR = mainR[offset + i];
            tightHpL = tightHpAlpha * (tightHpL + xL - tightHpPrevL);
            tightHpR = tightHpAlpha * (tightHpR + xR - tightHpPrevR);
            tightHpPrevL = xL;
            tightHpPrevR = xR;
            const float wet = 0.85f * smTight;
            mainL[offset + i] = tightHpL * wet + xL * (1.0f - wet);
            mainR[offset + i] = tightHpR * wet + xR * (1.0f - wet);
        }
    }

    // ── Exclusive Master Chaosillator (when target == MASTER) ──
    if (xyTarget == Chaosillator::TargetMaster)
        chaosillator.processBlock(mainL + offset, mainR + offset, blockSize, activeBpm, chunkPpq, transportPlayingNow);

    // ── Master 3-Band DJ Isolator (LOW <250 Hz / MID 250..2500 Hz / HIGH >2500 Hz, 5 ms anti-click) ──
    bandIsolator.processBlock(mainL + offset, mainR + offset, blockSize, isoKillLow, isoKillMid, isoKillHigh);

    // ── Master Bipolar DJ Isolator ("WASH") ──
    if (std::abs(djTarget) > 0.006f || std::abs(smDjFilter) > 0.006f)
    {
        const float srF = static_cast<float>(std::max(8000.0, currentSampleRate));
        for (int i = 0; i < blockSize; ++i)
        {
            smDjFilter += paramSmoothAlpha * (djTarget - smDjFilter);
            const float amt = std::abs(smDjFilter);
            if (amt > 0.008f)
            {
                if (!cachedDjValid || std::abs(smDjFilter - cachedDjVal) > 1.0e-4f)
                {
                    cachedDjValid = true;
                    cachedDjVal   = smDjFilter;
                    cachedDjIsHp  = (smDjFilter > 0.0f);
                    // Exponential musical sweep: LP 18kHz → 160Hz | HP 35Hz → 7.5kHz
                    const float fc = cachedDjIsHp
                        ? (35.0f * std::pow(215.0f, amt))
                        : (18000.0f * std::pow(160.0f / 18000.0f, amt));
                    const float g = std::tan(Dsp::PI_F * std::clamp(fc, 25.0f, srF * 0.44f) / srF);
                    cachedDjK   = 1.15f - 0.55f * amt; // subtle resonant DJ peak as you sweep
                    cachedDjA1  = 1.0f / (1.0f + g * (g + cachedDjK));
                    cachedDjA2  = g * cachedDjA1;
                    cachedDjA3  = g * cachedDjA2;
                    cachedDjMix = std::clamp((amt - 0.008f) * 13.0f, 0.0f, 1.0f); // continuous fade-in from 0 at detent
                }

                const float a1 = cachedDjA1, a2 = cachedDjA2, a3 = cachedDjA3, k = cachedDjK;
                const bool  isHp = cachedDjIsHp;
                const float mix  = cachedDjMix;
                auto procSvf = [&](float x, DjSvf& st) {
                    const float v3 = x - st.ic2;
                    const float v1 = a1 * st.ic1 + a2 * v3;
                    const float v2 = st.ic2 + a2 * st.ic1 + a3 * v3;
                    const float nextIc1 = 2.0f * v1 - st.ic1;
                    st.ic1 = fastTanh(nextIc1 * 0.85f) * 1.176f;
                    st.ic2 = 2.0f * v2 - st.ic2;
                    return isHp ? (x - k * v1 - v2) : v2;
                };
                const float wetL = procSvf(mainL[offset + i], djSvfL);
                const float wetR = procSvf(mainR[offset + i], djSvfR);
                mainL[offset + i] = mainL[offset + i] * (1.0f - mix) + wetL * mix;
                mainR[offset + i] = mainR[offset + i] * (1.0f - mix) + wetR * mix;
            }
            else
            {
                // Clean state reset inside center detent so fast LP <-> HP sweeps never pop
                djSvfL = {};
                djSvfR = {};
            }
        }
    }

    // ── Click-free A/B Master FX Bypass crossfade (preserves limiter latency & phase coherence) ──
    if (masterFxBypass || smMasterFxBypass > 0.0005f)
    {
        for (int i = 0; i < blockSize; ++i)
        {
            smMasterFxBypass = masterFxBypass ? std::min(1.0f, smMasterFxBypass + toggleRampStep)
                                              : std::max(0.0f, smMasterFxBypass - toggleRampStep);
            mainL[offset + i] += smMasterFxBypass * (preMasterFxL[i] - mainL[offset + i]);
            mainR[offset + i] += smMasterFxBypass * (preMasterFxR[i] - mainR[offset + i]);
        }
    }

    // ── Master output fader + Pre-Limiter 2x Clipper + True-Peak Limiter + Mono Check + Dim + Analyzer ──
    for (int i = 0; i < blockSize; ++i)
    {
        smMasterVol += paramSmoothAlpha * (masterVolTarget - smMasterVol);
        smClipAmt   += paramSmoothAlpha * (clipTarget - smClipAmt);
        smMonoCheck  = monoCheckOn ? std::min(1.0f, smMonoCheck + toggleRampStep)
                                   : std::max(0.0f, smMonoCheck - toggleRampStep);
        smDim        = dimOn       ? std::min(1.0f, smDim + toggleRampStep)
                                   : std::max(0.0f, smDim - toggleRampStep);
        float& sL = mainL[offset + i];
        float& sR = mainR[offset + i];
        sL *= smMasterVol;
        sR *= smMasterVol;
        if (!std::isfinite(sL)) sL = 0.0f;
        if (!std::isfinite(sR)) sR = 0.0f;
        const float effClip = (smMasterFxBypass < 0.999f) ? (smClipAmt * (1.0f - smMasterFxBypass)) : 0.0f;
        masterClipper.process(sL, sR, effClip);
        masterLimiter.process(sL, sR);
        // True clip/overload detection separated from routine 0.5-3 dB limiting (zero per-sample log10)
        if (std::abs(sL) > 0.96f || std::abs(sR) > 0.96f || masterLimiter.isHeavyGainReduction())
            clippedThisBlock = true;
        // Post-limiter full-band Mono Check (for club PA mono compatibility verification)
        if (smMonoCheck > 0.0005f)
        {
            const float m = 0.5f * (sL + sR);
            sL += smMonoCheck * (m - sL);
            sR += smMonoCheck * (m - sR);
        }
        // Post-limiter -18 dB monitor Dim
        if (smDim > 0.0005f)
        {
            const float dimGain = 1.0f - smDim * (1.0f - 0.12589254f);
            sL *= dimGain;
            sR *= dimGain;
        }
        sL = std::isfinite(sL) ? std::clamp(sL, -1.0f, 1.0f) : 0.0f;
        sR = std::isfinite(sR) ? std::clamp(sR, -1.0f, 1.0f) : 0.0f;
        analyzer.process(sL, sR);
    }
    analyzer.setLimGrDb(masterLimiter.getGainReductionDb());
    analyzer.setClipActivity(masterClipper.getActivity());

    offset += blockSize;
    } // end offset loop

    masterClipping.store(clippedThisBlock, std::memory_order_relaxed);

    // Dispatch any remaining events scheduled at the exact buffer end
    while (nextEventIdx < subBlockEvents.count)
    {
        const auto& ev = subBlockEvents.events[static_cast<size_t>(nextEventIdx)];
        if (ev.type == TransportSync::ScheduledEvent::Type::ChaosStep)
        {
            chaosBus.onPadSeqStep(ev.note, chaosBar, chaosGate, &audioRng);
            chaosBusB.onPadSeqStep(ev.note, chaosBar, chaosBGate, &audioRng);
            bool dubA = false, dubB = false;
            if (chaosOn)
                chaosBus.onStep(ev.note, chaosBar, chaosInFill, chaosBank, chaosDens, chaosGate, chaosPitch, audioRng, dubA);
            if (chaosBOn)
                chaosBusB.onStep(ev.note, chaosBar, chaosInFill, chaosBBank, chaosBDens, chaosBGate, chaosBPitch, audioRng, dubB);
        }
        else if (ev.type == TransportSync::ScheduledEvent::Type::FxOneShot)
        {
            slotFx.triggerOneShot(ev.ch, oneShotStepSamples);
        }
        else
        {
            TransportSync::dispatchEvent(voiceBank, ev);
            if (voiceBank.consumeKickTriggered())
                analyzer.notifyKickTrigger();
        }
        ++nextEventIdx;
    }

    analyzer.publish();  // commit meter/spectrum snapshots once per buffer
}

juce::AudioProcessorEditor* OldSchoolBoxProcessor::createEditor()
{
    return new OldSchoolBoxEditor(*this);
}

void OldSchoolBoxProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    stripSeqChildren(state);
    auto seqNode = juce::ValueTree("SEQ");

    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
    {
        // Pattern (uint64_t saved as int64)
        seqNode.setProperty("p" + juce::String(ch),
                            static_cast<juce::int64>(sequencer.getPattern(ch)), nullptr);

        // Pattern length
        seqNode.setProperty("l" + juce::String(ch),
                            sequencer.getPatternLength(ch), nullptr);

        // Velocities as a 64-byte base64 blob
        juce::MemoryBlock mb(static_cast<size_t>(Sequencer::MAX_STEPS));
        for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
            static_cast<uint8_t*>(mb.getData())[s] = sequencer.getVelocity(ch, s);
        seqNode.setProperty("vel" + juce::String(ch), mb.toBase64Encoding(), nullptr);

        // Probability (uint8) per step
        juce::MemoryBlock pb(static_cast<size_t>(Sequencer::MAX_STEPS));
        for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
            static_cast<uint8_t*>(pb.getData())[s] = sequencer.getProbability(ch, s);
        seqNode.setProperty("prob" + juce::String(ch), pb.toBase64Encoding(), nullptr);

        // Micro-timing (int8) per step
        juce::MemoryBlock tb(static_cast<size_t>(Sequencer::MAX_STEPS));
        for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
            static_cast<int8_t*>(tb.getData())[s] = sequencer.getMicroTiming(ch, s);
        seqNode.setProperty("tim" + juce::String(ch), tb.toBase64Encoding(), nullptr);

        // Auto-variation flag
        seqNode.setProperty("av" + juce::String(ch),
                            sequencer.autoVar[idx(ch)].load(std::memory_order_acquire) ? 1 : 0, nullptr);

        // Humanize flag
        seqNode.setProperty("hm" + juce::String(ch),
                            sequencer.humanize[idx(ch)].load(std::memory_order_acquire) ? 1 : 0, nullptr);

        // Mute
        seqNode.setProperty("mt" + juce::String(ch),
                            sequencer.mute[idx(ch)].load(std::memory_order_relaxed) ? 1 : 0, nullptr);

        // Solo
        seqNode.setProperty("sl" + juce::String(ch),
                            sequencer.solo[idx(ch)].load(std::memory_order_relaxed) ? 1 : 0, nullptr);

        // One-Shot FX Step-Lock 64-step mask
        seqNode.setProperty("fxl" + juce::String(ch),
                            static_cast<juce::int64>(sequencer.getFxLockPattern(ch)), nullptr);
    }

    // 303 per-step attributes
    for (int bi = 0; bi < 2; ++bi)
    {
        seqNode.setProperty("sld" + juce::String(bi), static_cast<juce::int64>(sequencer.getBassSlidePattern(bi)), nullptr);
        seqNode.setProperty("acc" + juce::String(bi), static_cast<juce::int64>(sequencer.getBassAccentPattern(bi)), nullptr);
        seqNode.setProperty("oup" + juce::String(bi), static_cast<juce::int64>(sequencer.getBassOctUpPattern(bi)), nullptr);
        seqNode.setProperty("odn" + juce::String(bi), static_cast<juce::int64>(sequencer.getBassOctDownPattern(bi)), nullptr);

        juce::MemoryBlock nb(static_cast<size_t>(Sequencer::MAX_STEPS));
        for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
            static_cast<int8_t*>(nb.getData())[s] = sequencer.getBassNoteOffset(bi, s);
        seqNode.setProperty("bno" + juce::String(bi), nb.toBase64Encoding(), nullptr);
    }

    // Scenes — structured, versioned ValueTree nodes (ABI-safe across struct changes)
    {
    const juce::SpinLock::ScopedLockType sceneGuard(sceneDataLock);
    for (int i = 0; i < Scenes::COUNT; ++i)
    {
        const auto& sc = scenes[idx(i)];
        juce::ValueTree scNode("SCENE");
        scNode.setProperty("version", 2, nullptr);
        scNode.setProperty("index", i, nullptr);

        for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
        {
            scNode.setProperty("p"  + juce::String(ch), static_cast<juce::int64>(sc.patterns[ch]), nullptr);
            scNode.setProperty("l"  + juce::String(ch), static_cast<int>(sc.patternLengths[ch]), nullptr);
            scNode.setProperty("hm" + juce::String(ch), static_cast<int>(sc.humanize[ch]), nullptr);
            scNode.setProperty("fxl" + juce::String(ch), static_cast<juce::int64>(sc.fxLockMask[ch]), nullptr);

            juce::MemoryBlock vb(sc.velocities[ch], static_cast<size_t>(Sequencer::MAX_STEPS));
            scNode.setProperty("vel" + juce::String(ch), vb.toBase64Encoding(), nullptr);

            juce::MemoryBlock pb(sc.probabilities[ch], static_cast<size_t>(Sequencer::MAX_STEPS));
            scNode.setProperty("prob" + juce::String(ch), pb.toBase64Encoding(), nullptr);

            juce::MemoryBlock tb(sc.microTiming[ch], static_cast<size_t>(Sequencer::MAX_STEPS));
            scNode.setProperty("tim" + juce::String(ch), tb.toBase64Encoding(), nullptr);
        }

        for (int bi = 0; bi < 2; ++bi)
        {
            scNode.setProperty("sld" + juce::String(bi), static_cast<juce::int64>(sc.bassSlide[bi]), nullptr);
            scNode.setProperty("acc" + juce::String(bi), static_cast<juce::int64>(sc.bassAccent[bi]), nullptr);
            scNode.setProperty("oup" + juce::String(bi), static_cast<juce::int64>(sc.bassOctUp[bi]), nullptr);
            scNode.setProperty("odn" + juce::String(bi), static_cast<juce::int64>(sc.bassOctDown[bi]), nullptr);

            juce::MemoryBlock nb(sc.bassNoteOffsets[bi], static_cast<size_t>(Sequencer::MAX_STEPS));
            scNode.setProperty("bno" + juce::String(bi), nb.toBase64Encoding(), nullptr);
        }

        if (sc.hasSamplerState)
        {
            for (int d = 0; d < 2; ++d)
            {
                const auto& sd = sc.samplers[d];
                juce::ValueTree smpNode(d == 0 ? "SCENE_SMP0" : "SCENE_SMP1");
                smpNode.setProperty("lm",  static_cast<int>(sd.loopMode), nullptr);
                smpNode.setProperty("urv", static_cast<int>(sd.userReverse), nullptr);
                smpNode.setProperty("dmt", static_cast<int>(sd.deckMute), nullptr);
                smpNode.setProperty("dsl", static_cast<int>(sd.deckSolo), nullptr);
                smpNode.setProperty("usl", static_cast<double>(sd.sliceStartNorm), nullptr);
                for (int p = 0; p < 4; ++p)
                {
                    const auto& sp = sd.pads[p];
                    const juce::String ps(p);
                    smpNode.setProperty("b"  + ps, static_cast<int>(sp.bankIdx), nullptr);
                    smpNode.setProperty("lp" + ps, static_cast<int>(sp.loopEnabled), nullptr);
                    smpNode.setProperty("rv" + ps, static_cast<int>(sp.reverse), nullptr);
                    smpNode.setProperty("mt" + ps, static_cast<int>(sp.muted), nullptr);
                    smpNode.setProperty("cg" + ps, static_cast<int>(sp.chokeGroup), nullptr);
                    smpNode.setProperty("gn" + ps, static_cast<double>(sp.gain), nullptr);
                    smpNode.setProperty("pt" + ps, static_cast<double>(sp.pitchSemis), nullptr);
                    smpNode.setProperty("pn" + ps, static_cast<double>(sp.pan), nullptr);
                    smpNode.setProperty("sl" + ps, static_cast<double>(sp.sliceStart), nullptr);
                    smpNode.setProperty("se" + ps, static_cast<double>(sp.sliceEnd), nullptr);
                    smpNode.setProperty("ak" + ps, static_cast<double>(sp.attackMs), nullptr);
                    smpNode.setProperty("dc" + ps, static_cast<double>(sp.decayNorm), nullptr);
                    smpNode.setProperty("sq" + ps, static_cast<int>(sp.seqPattern), nullptr);
                }
                scNode.addChild(smpNode, -1, nullptr);
            }
        }

        if (sceneParams[idx(i)].isValid())
        {
            juce::ValueTree spWrapper("SCENE_PARAMS");
            auto spCopy = sceneParams[idx(i)].createCopy();
            stripSeqChildren(spCopy);
            spWrapper.addChild(spCopy, -1, nullptr);
            scNode.addChild(spWrapper, -1, nullptr);
        }

        seqNode.addChild(scNode, -1, nullptr);
    }
    }
    seqNode.setProperty("activeScene",
                        sequencer.activeScene.load(std::memory_order_acquire), nullptr);
    seqNode.setProperty("acidScale",
                        sequencer.acidScale.load(std::memory_order_relaxed), nullptr);
    seqNode.setProperty("qntMode",
                        sequencer.quantizeMode.load(std::memory_order_relaxed), nullptr);
    seqNode.setProperty("bpm",
                        static_cast<double>(currentBpm.load(std::memory_order_relaxed)), nullptr);
    seqNode.setProperty("xyTarget", chaosillator.target.load(std::memory_order_relaxed), nullptr);
    seqNode.setProperty("xyMode",   chaosillator.mode.load(std::memory_order_relaxed), nullptr);
    seqNode.setProperty("xyHold",   chaosillator.hold.load(std::memory_order_relaxed) ? 1 : 0, nullptr);
    seqNode.setProperty("xyX",      static_cast<double>(chaosillator.padX.load(std::memory_order_relaxed)), nullptr);
    seqNode.setProperty("xyY",      static_cast<double>(chaosillator.padY.load(std::memory_order_relaxed)), nullptr);
    seqNode.setProperty("xyMix",    static_cast<double>(chaosillator.wetScale.load(std::memory_order_relaxed)), nullptr);
    seqNode.setProperty("spiralLatched", spiralFx.isLatched() ? 1 : 0, nullptr);

    if (const auto customA = chaosBus.getCustomFilePath(); customA.isNotEmpty())
        seqNode.setProperty("chaosCustomA", customA, nullptr);
    if (const auto customB = chaosBusB.getCustomFilePath(); customB.isNotEmpty())
        seqNode.setProperty("chaosCustomB", customB, nullptr);

    // 4-Pad Mini-Sampler state for Sampler A and Sampler B (+ deck loop/rev/slice/mute/solo)
    auto savePadBank = [&](const ChaosSampleBus& bus, const char* tag, int deckIdx) {
        juce::ValueTree node(tag);
        node.setProperty("sel", bus.selectedPad.load(std::memory_order_relaxed), nullptr);
        node.setProperty("lm",  bus.loopMode.load(std::memory_order_relaxed), nullptr);
        node.setProperty("urv", bus.userReverse.load(std::memory_order_relaxed) ? 1 : 0, nullptr);
        node.setProperty("usl", static_cast<double>(bus.sliceStartNorm.load(std::memory_order_relaxed)), nullptr);
        node.setProperty("dmt", samplerMute[static_cast<size_t>(deckIdx)].load(std::memory_order_relaxed) ? 1 : 0, nullptr);
        node.setProperty("dsl", samplerSolo[static_cast<size_t>(deckIdx)].load(std::memory_order_relaxed) ? 1 : 0, nullptr);
        for (int p = 0; p < ChaosSampleBus::NUM_PADS; ++p)
        {
            const auto& pad = bus.pads[static_cast<size_t>(p)];
            const juce::String ps(p);
            node.setProperty("b"  + ps, pad.bankIdx.load(std::memory_order_relaxed), nullptr);
            node.setProperty("lp" + ps, pad.loopEnabled.load(std::memory_order_relaxed) ? 1 : 0, nullptr);
            node.setProperty("rv" + ps, pad.reverse.load(std::memory_order_relaxed) ? 1 : 0, nullptr);
            node.setProperty("mt" + ps, pad.muted.load(std::memory_order_relaxed) ? 1 : 0, nullptr);
            node.setProperty("gn" + ps, static_cast<double>(pad.gain.load(std::memory_order_relaxed)), nullptr);
            node.setProperty("pt" + ps, static_cast<double>(pad.pitchSemis.load(std::memory_order_relaxed)), nullptr);
            node.setProperty("pn" + ps, static_cast<double>(pad.pan.load(std::memory_order_relaxed)), nullptr);
            node.setProperty("sl" + ps, static_cast<double>(pad.sliceStart.load(std::memory_order_relaxed)), nullptr);
            node.setProperty("se" + ps, static_cast<double>(pad.sliceEnd.load(std::memory_order_relaxed)), nullptr);
            node.setProperty("ak" + ps, static_cast<double>(pad.attackMs.load(std::memory_order_relaxed)), nullptr);
            node.setProperty("dc" + ps, static_cast<double>(pad.decayNorm.load(std::memory_order_relaxed)), nullptr);
            node.setProperty("cg" + ps, pad.chokeGroup.load(std::memory_order_relaxed), nullptr);
            node.setProperty("sq" + ps, static_cast<int>(pad.seqPattern.load(std::memory_order_relaxed)), nullptr);
            if (const auto pw = bus.getPadCustomFilePath(p); pw.isNotEmpty())
                node.setProperty("wav" + ps, pw, nullptr);
        }
        seqNode.addChild(node, -1, nullptr);
    };
    savePadBank(chaosBus,  "PADS_A", 0);
    savePadBank(chaosBusB, "PADS_B", 1);

    // Per-slot Assignable & One-Shot FX (10 channels: Ch 0..7 + Sampler A/B)
    {
        juce::ValueTree sfxNode("SLOTFX");
        for (int s = 0; s < SlotOneShotFx::NUM_SLOTS; ++s)
        {
            const auto& cfg = slotFx.config[static_cast<size_t>(s)];
            const juce::String ss(s);
            sfxNode.setProperty("t" + ss, cfg.type.load(std::memory_order_relaxed), nullptr);
            sfxNode.setProperty("m" + ss, cfg.mode.load(std::memory_order_relaxed), nullptr);
            sfxNode.setProperty("w" + ss, static_cast<double>(cfg.mix.load(std::memory_order_relaxed)), nullptr);
            sfxNode.setProperty("p" + ss, static_cast<double>(cfg.param.load(std::memory_order_relaxed)), nullptr);
        }
        seqNode.addChild(sfxNode, -1, nullptr);
    }

    // Per-channel Beat-Synced LFO Bank
    {
        juce::ValueTree lfoNode("LFO");
        for (int ch = 0; ch < BeatLfoBank::NUM_CH; ++ch)
        {
            const auto& c = beatLfo.channels[BeatLfoBank::idx(ch)];
            lfoNode.setProperty("en" + juce::String(ch), c.enabled.load(std::memory_order_relaxed) ? 1 : 0, nullptr);
            lfoNode.setProperty("rt" + juce::String(ch), c.rateIdx.load(std::memory_order_relaxed), nullptr);
            lfoNode.setProperty("wv" + juce::String(ch), c.waveIdx.load(std::memory_order_relaxed), nullptr);
            lfoNode.setProperty("tg" + juce::String(ch), c.targetIdx.load(std::memory_order_relaxed), nullptr);
            lfoNode.setProperty("dp" + juce::String(ch), static_cast<double>(c.depth.load(std::memory_order_relaxed)), nullptr);
        }
        seqNode.addChild(lfoNode, -1, nullptr);
    }

    // Custom Quick-Jam slots (only persist user-customized slots)
    {
    const juce::SpinLock::ScopedLockType sceneGuard(sceneDataLock);
    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
    {
        for (int s = 0; s < ChannelPatternPresets::SLOTS_PER_CH; ++s)
        {
            const auto& sl = quickSlots[idx(ch)][static_cast<size_t>(s)];
            if (!sl.isCustom) continue;
            juce::ValueTree qsNode("QSLOT");
            qsNode.setProperty("ch",   ch, nullptr);
            qsNode.setProperty("slot", s, nullptr);
            qsNode.setProperty("p",    static_cast<juce::int64>(sl.pattern), nullptr);
            qsNode.setProperty("sld",  static_cast<juce::int64>(sl.slide), nullptr);
            qsNode.setProperty("acc",  static_cast<juce::int64>(sl.accent), nullptr);
            qsNode.setProperty("oup",  static_cast<juce::int64>(sl.octUp), nullptr);
            qsNode.setProperty("odn",  static_cast<juce::int64>(sl.octDown), nullptr);
            juce::MemoryBlock vb(sl.vel.data(), sl.vel.size());
            qsNode.setProperty("vel",  vb.toBase64Encoding(), nullptr);
            juce::MemoryBlock nb(sl.notes.data(), sl.notes.size());
            qsNode.setProperty("bno",  nb.toBase64Encoding(), nullptr);
            seqNode.addChild(qsNode, -1, nullptr);
        }
    }
    }

    seqNode.setProperty("chFx1", static_cast<int>(channelFx.getMask(0)), nullptr);
    seqNode.setProperty("chFx2", static_cast<int>(channelFx.getMask(1)), nullptr);

    seqNode.setProperty("themeIdx",  instanceThemeIdx.load(std::memory_order_acquire), nullptr);
    seqNode.setProperty("knobStyle", instanceKnobStyle.load(std::memory_order_acquire), nullptr);
    {
        juce::String ctName, ctJson;
        getCustomTheme(ctName, ctJson);
        if (ctJson.isNotEmpty())
        {
            seqNode.setProperty("customThemeName", ctName, nullptr);
            seqNode.setProperty("customThemeJson", ctJson, nullptr);
        }
    }

    const auto midiMappings = midiLearn.serializeMappings();
    if (midiMappings.isNotEmpty())
        seqNode.setProperty("midiMappings", midiMappings, nullptr);

    state.addChild(seqNode, -1, nullptr);
    copyXmlToBinary(*state.createXml(), destData);
}

void OldSchoolBoxProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (!xml || !xml->hasTagName(apvts.state.getType())) return;
    auto tree = juce::ValueTree::fromXml(*xml);

    // Extract the most recent SEQ node (if legacy bloated state had multiple SEQ nodes,
    // the last one is the newest) and strip ALL SEQ children before passing tree to APVTS
    // so APVTS never retains nested SEQ copies across save/load cycles!
    juce::ValueTree seq;
    for (int i = tree.getNumChildren() - 1; i >= 0; --i)
    {
        if (tree.getChild(i).hasType("SEQ"))
        {
            seq = tree.getChild(i).createCopy();
            break;
        }
    }
    stripSeqChildren(tree);
    apvts.replaceState(tree);

    if (seq.isValid())
    {
        for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
        {
            sequencer.setPattern(ch, static_cast<uint64_t>(
                static_cast<juce::int64>(seq.getProperty("p" + juce::String(ch), 0))));

            sequencer.setPatternLength(ch,
                static_cast<int>(seq.getProperty("l" + juce::String(ch), 16)));

            auto velStr = seq.getProperty("vel" + juce::String(ch)).toString();
            if (velStr.isNotEmpty())
            {
                juce::MemoryBlock mb;
                mb.fromBase64Encoding(velStr);
                if (static_cast<int>(mb.getSize()) >= Sequencer::MAX_STEPS)
                    for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
                        sequencer.setVelocity(ch, s,
                            static_cast<const uint8_t*>(mb.getData())[s]);
            }

            auto probStr = seq.getProperty("prob" + juce::String(ch)).toString();
            if (probStr.isNotEmpty())
            {
                juce::MemoryBlock pb;
                pb.fromBase64Encoding(probStr);
                if (static_cast<int>(pb.getSize()) >= Sequencer::MAX_STEPS)
                    for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
                        sequencer.setProbability(ch, s,
                            static_cast<const uint8_t*>(pb.getData())[s]);
            }

            auto timStr = seq.getProperty("tim" + juce::String(ch)).toString();
            if (timStr.isNotEmpty())
            {
                juce::MemoryBlock tb;
                tb.fromBase64Encoding(timStr);
                if (static_cast<int>(tb.getSize()) >= Sequencer::MAX_STEPS)
                    for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
                        sequencer.setMicroTiming(ch, s,
                            static_cast<const int8_t*>(tb.getData())[s]);
            }

            // Auto-variation flag
            sequencer.autoVar[idx(ch)].store(
                static_cast<int>(seq.getProperty("av" + juce::String(ch), 0)) != 0,
                std::memory_order_release);

            // Humanize flag
            sequencer.humanize[idx(ch)].store(
                static_cast<int>(seq.getProperty("hm" + juce::String(ch), 0)) != 0,
                std::memory_order_release);

            // Mute
            sequencer.mute[idx(ch)].store(
                static_cast<int>(seq.getProperty("mt" + juce::String(ch), 0)) != 0,
                std::memory_order_release);

            // Solo
            sequencer.solo[idx(ch)].store(
                static_cast<int>(seq.getProperty("sl" + juce::String(ch), 0)) != 0,
                std::memory_order_release);
        }

        // 303 per-step attributes
        for (int bi = 0; bi < 2; ++bi)
        {
            sequencer.setBassSlidePattern(bi, static_cast<uint64_t>(static_cast<juce::int64>(seq.getProperty("sld" + juce::String(bi), 0))));
            sequencer.setBassAccentPattern(bi, static_cast<uint64_t>(static_cast<juce::int64>(seq.getProperty("acc" + juce::String(bi), 0))));
            sequencer.setBassOctUpPattern(bi, static_cast<uint64_t>(static_cast<juce::int64>(seq.getProperty("oup" + juce::String(bi), 0))));
            sequencer.setBassOctDownPattern(bi, static_cast<uint64_t>(static_cast<juce::int64>(seq.getProperty("odn" + juce::String(bi), 0))));

            auto bnoStr = seq.getProperty("bno" + juce::String(bi)).toString();
            if (bnoStr.isNotEmpty())
            {
                juce::MemoryBlock nb;
                nb.fromBase64Encoding(bnoStr);
                if (static_cast<int>(nb.getSize()) >= Sequencer::MAX_STEPS)
                    for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
                        sequencer.setBassNoteOffset(bi, s,
                            static_cast<const int8_t*>(nb.getData())[s]);
            }
        }

        // Reset optional / legacy-omitted fields so loading an older or clean preset never leaks prior state
        for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
            sequencer.setFxLockPattern(ch, 0ull);
        for (int s = 0; s < SlotOneShotFx::NUM_SLOTS; ++s)
        {
            auto& cfg = slotFx.config[static_cast<size_t>(s)];
            cfg.type.store(SlotOneShotFx::Off, std::memory_order_relaxed);
            cfg.mode.store(SlotOneShotFx::StepLock, std::memory_order_relaxed);
            cfg.mix.store(0.85f, std::memory_order_relaxed);
            cfg.param.store(0.50f, std::memory_order_relaxed);
            cfg.held.store(false, std::memory_order_relaxed);
        }
        for (int ch = 0; ch < BeatLfoBank::NUM_CH; ++ch)
        {
            auto& c = beatLfo.channels[BeatLfoBank::idx(ch)];
            c.enabled.store(false, std::memory_order_relaxed);
            c.rateIdx.store(6, std::memory_order_relaxed);
            c.waveIdx.store(0, std::memory_order_relaxed);
            c.targetIdx.store(0, std::memory_order_relaxed);
            c.depth.store(0.35f, std::memory_order_relaxed);
        }
        samplerMute[0].store(false, std::memory_order_relaxed);
        samplerMute[1].store(false, std::memory_order_relaxed);
        samplerSolo[0].store(false, std::memory_order_relaxed);
        samplerSolo[1].store(false, std::memory_order_relaxed);
        chaosBus.clearCustomFile();
        chaosBusB.clearCustomFile();
        for (int p = 0; p < ChaosSampleBus::NUM_PADS; ++p)
        {
            chaosBus.clearPadCustomFile(p, p % ChaosSampleBus::NUM_FACTORY_BANKS);
            chaosBusB.clearPadCustomFile(p, (4 + p) % ChaosSampleBus::NUM_FACTORY_BANKS);
        }
        spiralFx.setLatched(false);

        // Scenes — prefer structured versioned SCENE children; fall back to legacy raw blobs
        bool anySceneLoaded = false;
        {
        const juce::SpinLock::ScopedLockType sceneGuard(sceneDataLock);
        for (int c = 0; c < seq.getNumChildren(); ++c)
        {
            const auto scNode = seq.getChild(c);
            if (!scNode.hasType("SCENE")) continue;
            const int si = static_cast<int>(scNode.getProperty("index", -1));
            if (si < 0 || si >= Scenes::COUNT) continue;

            Scenes::Snapshot sc{};
            for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
            {
                sc.patterns[ch]       = static_cast<uint64_t>(static_cast<juce::int64>(scNode.getProperty("p" + juce::String(ch), 0)));
                sc.patternLengths[ch] = static_cast<uint8_t>(std::clamp(static_cast<int>(scNode.getProperty("l" + juce::String(ch), 16)), 1, 64));
                sc.humanize[ch]       = static_cast<int>(scNode.getProperty("hm" + juce::String(ch), 0)) != 0 ? 1 : 0;
                sc.fxLockMask[ch]     = static_cast<uint64_t>(static_cast<juce::int64>(scNode.getProperty("fxl" + juce::String(ch), 0)));

                for (int s = 0; s < Sequencer::MAX_STEPS; ++s)
                {
                    sc.velocities[ch][s]    = 100;
                    sc.probabilities[ch][s] = 100;
                    sc.microTiming[ch][s]   = 0;
                }

                auto loadBytes = [&](const juce::String& prop, void* dst) {
                    const auto str = scNode.getProperty(prop).toString();
                    if (str.isNotEmpty())
                    {
                        juce::MemoryBlock mb;
                        mb.fromBase64Encoding(str);
                        if (static_cast<int>(mb.getSize()) >= Sequencer::MAX_STEPS)
                            std::memcpy(dst, mb.getData(), static_cast<size_t>(Sequencer::MAX_STEPS));
                    }
                };
                loadBytes("vel"  + juce::String(ch), sc.velocities[ch]);
                loadBytes("prob" + juce::String(ch), sc.probabilities[ch]);
                loadBytes("tim"  + juce::String(ch), sc.microTiming[ch]);
            }
            for (int bi = 0; bi < 2; ++bi)
            {
                sc.bassSlide[bi]   = static_cast<uint64_t>(static_cast<juce::int64>(scNode.getProperty("sld" + juce::String(bi), 0)));
                sc.bassAccent[bi]  = static_cast<uint64_t>(static_cast<juce::int64>(scNode.getProperty("acc" + juce::String(bi), 0)));
                sc.bassOctUp[bi]   = static_cast<uint64_t>(static_cast<juce::int64>(scNode.getProperty("oup" + juce::String(bi), 0)));
                sc.bassOctDown[bi] = static_cast<uint64_t>(static_cast<juce::int64>(scNode.getProperty("odn" + juce::String(bi), 0)));
                const auto bnoStr = scNode.getProperty("bno" + juce::String(bi)).toString();
                if (bnoStr.isNotEmpty())
                {
                    juce::MemoryBlock nb;
                    nb.fromBase64Encoding(bnoStr);
                    if (static_cast<int>(nb.getSize()) >= Sequencer::MAX_STEPS)
                        std::memcpy(sc.bassNoteOffsets[bi], nb.getData(), static_cast<size_t>(Sequencer::MAX_STEPS));
                }
            }
            for (int d = 0; d < 2; ++d)
            {
                if (auto smpNode = scNode.getChildWithName(d == 0 ? "SCENE_SMP0" : "SCENE_SMP1"); smpNode.isValid())
                {
                    auto& sd = sc.samplers[d];
                    sd.loopMode       = static_cast<uint8_t>(std::clamp(static_cast<int>(smpNode.getProperty("lm", 0)), 0, 4));
                    sd.userReverse    = static_cast<int>(smpNode.getProperty("urv", 0)) != 0 ? 1 : 0;
                    sd.deckMute       = static_cast<int>(smpNode.getProperty("dmt", 0)) != 0 ? 1 : 0;
                    sd.deckSolo       = static_cast<int>(smpNode.getProperty("dsl", 0)) != 0 ? 1 : 0;
                    sd.sliceStartNorm = std::clamp(static_cast<float>(static_cast<double>(smpNode.getProperty("usl", 0.0))), 0.0f, 0.95f);
                    for (int p = 0; p < 4; ++p)
                    {
                        auto& sp = sd.pads[p];
                        const juce::String ps(p);
                        sp.bankIdx     = static_cast<uint8_t>(std::clamp(static_cast<int>(smpNode.getProperty("b" + ps, p)), 0, ChaosSampleBus::CUSTOM_BANK_IDX));
                        sp.loopEnabled = static_cast<int>(smpNode.getProperty("lp" + ps, 0)) != 0 ? 1 : 0;
                        sp.reverse     = static_cast<int>(smpNode.getProperty("rv" + ps, 0)) != 0 ? 1 : 0;
                        sp.muted       = static_cast<int>(smpNode.getProperty("mt" + ps, 0)) != 0 ? 1 : 0;
                        sp.chokeGroup  = static_cast<uint8_t>(std::clamp(static_cast<int>(smpNode.getProperty("cg" + ps, 0)), 0, 2));
                        sp.gain        = std::clamp(static_cast<float>(static_cast<double>(smpNode.getProperty("gn" + ps, 0.92))), 0.0f, 1.2f);
                        sp.pitchSemis  = std::clamp(static_cast<float>(static_cast<double>(smpNode.getProperty("pt" + ps, 0.0))), -12.0f, 12.0f);
                        sp.pan         = std::clamp(static_cast<float>(static_cast<double>(smpNode.getProperty("pn" + ps, 0.5))), 0.0f, 1.0f);
                        sp.sliceStart  = std::clamp(static_cast<float>(static_cast<double>(smpNode.getProperty("sl" + ps, 0.0))), 0.0f, 0.94f);
                        sp.sliceEnd    = std::clamp(static_cast<float>(static_cast<double>(smpNode.getProperty("se" + ps, 1.0))), 0.05f, 1.0f);
                        sp.attackMs    = std::clamp(static_cast<float>(static_cast<double>(smpNode.getProperty("ak" + ps, 1.5))), 1.5f, 250.0f);
                        sp.decayNorm   = std::clamp(static_cast<float>(static_cast<double>(smpNode.getProperty("dc" + ps, 1.0))), 0.02f, 1.0f);
                        sp.seqPattern  = static_cast<uint16_t>(static_cast<int>(smpNode.getProperty("sq" + ps, 0)) & 0xFFFF);
                    }
                    sc.hasSamplerState = true;
                }
            }
            scenes[idx(si)] = sc;
            if (auto spWrapper = scNode.getChildWithName("SCENE_PARAMS"); spWrapper.isValid() && spWrapper.getNumChildren() > 0)
            {
                auto spCopy = spWrapper.getChild(0).createCopy();
                stripSeqChildren(spCopy);
                sceneParams[idx(si)] = std::move(spCopy);
            }
            else
                sceneParams[idx(si)] = apvts.copyState();
            anySceneLoaded = true;
        }
        if (!anySceneLoaded)
        {
            for (int i = 0; i < Scenes::COUNT; ++i)
            {
                auto sceneStr = seq.getProperty("scene" + juce::String(i)).toString();
                if (sceneStr.isNotEmpty())
                {
                    juce::MemoryBlock mb;
                    mb.fromBase64Encoding(sceneStr);
                    if (mb.getSize() == sizeof(Scenes::Snapshot))
                    {
                        std::memcpy(&scenes[idx(i)], mb.getData(), sizeof(Scenes::Snapshot));
                        anySceneLoaded = true;
                    }
                }
            }
        }
        if (!anySceneLoaded)
        {
            // Legacy state without scenes — snapshot the loaded sequencer into all 4
            for (int i = 0; i < Scenes::COUNT; ++i)
            {
                Scenes::capture(scenes[idx(i)], sequencer);
                sceneParams[idx(i)] = apvts.copyState();
            }
        }
        } // release sceneDataLock
        // Rebuild audio-thread SceneParamSnapshots from loaded sceneParams trees so headless/quantized
        // scene switching & REVERT apply the loaded project's parameters instead of factory defaults.
        for (int i = 0; i < Scenes::COUNT; ++i)
            rebuildSceneParamSnapshotFromTree(i);

        sequencer.activeScene.store(
            std::clamp(static_cast<int>(seq.getProperty("activeScene", 0)), 0, Scenes::COUNT - 1),
            std::memory_order_release);
        sequencer.acidScale.store(
            std::clamp(static_cast<int>(seq.getProperty("acidScale", 0)), 0, static_cast<int>(Sequencer::AcidScale::Count) - 1),
            std::memory_order_relaxed);
        sequencer.quantizeMode.store(
            std::clamp(static_cast<int>(seq.getProperty("qntMode", 2)), 0, 3),
            std::memory_order_relaxed);
        if (seq.hasProperty("bpm"))
        {
            const float savedBpm = std::clamp(static_cast<float>(static_cast<double>(seq.getProperty("bpm", 160.0))), 40.0f, 240.0f);
            currentBpm.store(savedBpm, std::memory_order_relaxed);
        }
        const int   loadedXyTarget = std::clamp(static_cast<int>(seq.getProperty("xyTarget", 0)), 0, Chaosillator::TargetCount - 1);
        const int   loadedXyMode   = std::clamp(static_cast<int>(seq.getProperty("xyMode", 0)), 0, Chaosillator::ModeCount - 1);
        const bool  loadedXyHold   = static_cast<int>(seq.getProperty("xyHold", 0)) != 0;
        const float loadedXyX      = std::clamp(static_cast<float>(static_cast<double>(seq.getProperty("xyX", 0.5))), 0.0f, 1.0f);
        const float loadedXyY      = std::clamp(static_cast<float>(static_cast<double>(seq.getProperty("xyY", 0.5))), 0.0f, 1.0f);
        const float loadedXyMix    = seq.hasProperty("xyMix")
            ? std::clamp(static_cast<float>(static_cast<double>(seq.getProperty("xyMix", 1.0))), 0.0f, 1.0f)
            : std::clamp(apvts.getRawParameterValue(ParamId::XY_MIX)->load(), 0.0f, 1.0f);
        chaosillator.target.store(loadedXyTarget, std::memory_order_relaxed);
        chaosillator.mode.store(loadedXyMode, std::memory_order_relaxed);
        chaosillator.hold.store(loadedXyHold, std::memory_order_relaxed);
        chaosillator.padX.store(loadedXyX, std::memory_order_relaxed);
        chaosillator.padY.store(loadedXyY, std::memory_order_relaxed);
        chaosillator.wetScale.store(loadedXyMix, std::memory_order_relaxed);
        // Atomically sync APVTS shadow values so processBlock() does not clobber loaded XY state
        // while still noticing any subsequent setParam() call before the next block.
        lastApvtsXyX.store(apvts.getRawParameterValue(ParamId::XY_X)->load(), std::memory_order_relaxed);
        lastApvtsXyY.store(apvts.getRawParameterValue(ParamId::XY_Y)->load(), std::memory_order_relaxed);
        lastApvtsXyMix.store(apvts.getRawParameterValue(ParamId::XY_MIX)->load(), std::memory_order_relaxed);
        lastApvtsXyMode.store(static_cast<int>(std::lround(apvts.getRawParameterValue(ParamId::XY_MODE)->load())), std::memory_order_relaxed);
        lastApvtsXyTarget.store(static_cast<int>(std::lround(apvts.getRawParameterValue(ParamId::XY_TARGET)->load())), std::memory_order_relaxed);
        lastApvtsXyHold.store(apvts.getRawParameterValue(ParamId::XY_HOLD)->load() > 0.5f, std::memory_order_relaxed);
        lastActiveXyTarget.store(loadedXyTarget, std::memory_order_relaxed);
        if (seq.hasProperty("spiralLatched"))
            spiralFx.setLatched(static_cast<int>(seq.getProperty("spiralLatched", 0)) != 0);

        // Restore 10-channel Assignable & One-Shot Per-Slot FX
        if (auto sfxNode = seq.getChildWithName("SLOTFX"); sfxNode.isValid())
        {
            for (int s = 0; s < SlotOneShotFx::NUM_SLOTS; ++s)
            {
                auto& cfg = slotFx.config[static_cast<size_t>(s)];
                const juce::String ss(s);
                cfg.type.store(std::clamp(static_cast<int>(sfxNode.getProperty("t" + ss, 0)), 0, SlotOneShotFx::TypeCount - 1), std::memory_order_relaxed);
                cfg.mode.store(std::clamp(static_cast<int>(sfxNode.getProperty("m" + ss, 0)), 0, SlotOneShotFx::ModeCount - 1), std::memory_order_relaxed);
                cfg.mix.store(std::clamp(static_cast<float>(static_cast<double>(sfxNode.getProperty("w" + ss, 0.85))), 0.0f, 1.0f), std::memory_order_relaxed);
                cfg.param.store(std::clamp(static_cast<float>(static_cast<double>(sfxNode.getProperty("p" + ss, 0.50))), 0.0f, 1.0f), std::memory_order_relaxed);
            }
        }
        for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
        {
            if (seq.hasProperty("fxl" + juce::String(ch)))
                sequencer.setFxLockPattern(ch, static_cast<uint64_t>(static_cast<juce::int64>(seq.getProperty("fxl" + juce::String(ch), 0))));
        }

        // Restore Beat-Synced LFO Bank
        if (auto lfoNode = seq.getChildWithName("LFO"); lfoNode.isValid())
        {
            for (int ch = 0; ch < BeatLfoBank::NUM_CH; ++ch)
            {
                auto& c = beatLfo.channels[BeatLfoBank::idx(ch)];
                c.enabled.store(static_cast<int>(lfoNode.getProperty("en" + juce::String(ch), 0)) != 0, std::memory_order_relaxed);
                c.rateIdx.store(std::clamp(static_cast<int>(lfoNode.getProperty("rt" + juce::String(ch), 6)), 0, BeatLfoBank::NUM_RATES - 1), std::memory_order_relaxed);
                c.waveIdx.store(std::clamp(static_cast<int>(lfoNode.getProperty("wv" + juce::String(ch), 0)), 0, BeatLfoBank::NUM_WAVES - 1), std::memory_order_relaxed);
                c.targetIdx.store(static_cast<int>(lfoNode.getProperty("tg" + juce::String(ch), 0)) & 1, std::memory_order_relaxed);
                c.depth.store(std::clamp(static_cast<float>(static_cast<double>(lfoNode.getProperty("dp" + juce::String(ch), 0.35))), 0.0f, 0.50f), std::memory_order_relaxed);
            }
        }

        // Restore Quick-Jam slots (reset to factory first, then overlay custom QSLOT children)
        {
        const juce::SpinLock::ScopedLockType sceneGuard(sceneDataLock);
        for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
        {
            activeQuickSlot[idx(ch)] = -1;
            for (int s = 0; s < ChannelPatternPresets::SLOTS_PER_CH; ++s)
                quickSlots[idx(ch)][static_cast<size_t>(s)] = ChannelPatternPresets::factorySlot(ch, s);
        }
        for (int c = 0; c < seq.getNumChildren(); ++c)
        {
            const auto qsNode = seq.getChild(c);
            if (!qsNode.hasType("QSLOT")) continue;
            const int ch = static_cast<int>(qsNode.getProperty("ch", -1));
            const int s  = static_cast<int>(qsNode.getProperty("slot", -1));
            if (ch < 0 || ch >= Sequencer::NUM_CHANNELS || s < 0 || s >= ChannelPatternPresets::SLOTS_PER_CH)
                continue;
            auto& sl = quickSlots[idx(ch)][static_cast<size_t>(s)];
            sl.pattern  = static_cast<uint64_t>(static_cast<juce::int64>(qsNode.getProperty("p", 0)));
            sl.slide    = static_cast<uint64_t>(static_cast<juce::int64>(qsNode.getProperty("sld", 0)));
            sl.accent   = static_cast<uint64_t>(static_cast<juce::int64>(qsNode.getProperty("acc", 0)));
            sl.octUp    = static_cast<uint64_t>(static_cast<juce::int64>(qsNode.getProperty("oup", 0)));
            sl.octDown  = static_cast<uint64_t>(static_cast<juce::int64>(qsNode.getProperty("odn", 0)));
            sl.isCustom = true;
            if (const auto velStr = qsNode.getProperty("vel").toString(); velStr.isNotEmpty())
            {
                juce::MemoryBlock vb;
                vb.fromBase64Encoding(velStr);
                if (vb.getSize() >= sl.vel.size())
                    std::memcpy(sl.vel.data(), vb.getData(), sl.vel.size());
            }
            if (const auto bnoStr = qsNode.getProperty("bno").toString(); bnoStr.isNotEmpty())
            {
                juce::MemoryBlock nb;
                nb.fromBase64Encoding(bnoStr);
                if (nb.getSize() >= sl.notes.size())
                    std::memcpy(sl.notes.data(), nb.getData(), sl.notes.size());
            }
        }
        }

        // Restore custom Sampler A/B WAV files if their paths exist on disk.
        // Use async background decode for large files (>512 KB) when an editor is open so DAW UI stays hitch-free;
        // keep synchronous decode for headless / offline export / small files for deterministic recall.
        const bool preferAsyncWav = (getActiveEditor() != nullptr);
        if (const auto pathA = seq.getProperty("chaosCustomA").toString(); pathA.isNotEmpty())
        {
            juce::File f(pathA);
            if (f.existsAsFile())
            {
                if (preferAsyncWav && f.getSize() > 512 * 1024) chaosBus.loadCustomFileAsync(f, {});
                else chaosBus.loadCustomFile(f);
            }
        }
        if (const auto pathB = seq.getProperty("chaosCustomB").toString(); pathB.isNotEmpty())
        {
            juce::File f(pathB);
            if (f.existsAsFile())
            {
                if (preferAsyncWav && f.getSize() > 512 * 1024) chaosBusB.loadCustomFileAsync(f, {});
                else chaosBusB.loadCustomFile(f);
            }
        }

        // Restore 4-Pad Mini-Sampler banks for Sampler A and Sampler B (+ deck loop/rev/slice/mute/solo)
        auto loadPadBank = [&](ChaosSampleBus& bus, const char* tag, int deckIdx) {
            auto node = seq.getChildWithName(tag);
            if (!node.isValid())
            {
                // Legacy state without PADS_A/PADS_B: reset deck & pad controls to clean defaults
                bus.selectedPad.store(0, std::memory_order_relaxed);
                bus.loopMode.store(0, std::memory_order_relaxed);
                bus.userReverse.store(false, std::memory_order_relaxed);
                bus.sliceStartNorm.store(0.0f, std::memory_order_relaxed);
                samplerMute[static_cast<size_t>(deckIdx)].store(false, std::memory_order_relaxed);
                samplerSolo[static_cast<size_t>(deckIdx)].store(false, std::memory_order_relaxed);
                for (int p = 0; p < ChaosSampleBus::NUM_PADS; ++p)
                {
                    auto& pad = bus.pads[static_cast<size_t>(p)];
                    pad.bankIdx.store((deckIdx == 0 ? p : (4 + p)) % ChaosSampleBus::NUM_FACTORY_BANKS, std::memory_order_release);
                    pad.loopEnabled.store(false, std::memory_order_release);
                    pad.reverse.store(false, std::memory_order_release);
                    pad.muted.store(false, std::memory_order_release);
                    pad.gain.store(0.92f, std::memory_order_release);
                    pad.pitchSemis.store(0.0f, std::memory_order_release);
                    pad.pan.store(0.5f, std::memory_order_release);
                    pad.sliceStart.store(0.0f, std::memory_order_release);
                    pad.sliceEnd.store(1.0f, std::memory_order_release);
                    pad.attackMs.store(1.5f, std::memory_order_release);
                    pad.decayNorm.store(1.0f, std::memory_order_release);
                    pad.chokeGroup.store(0, std::memory_order_release);
                    pad.seqPattern.store(0, std::memory_order_release);
                }
                return;
            }
            bus.selectedPad.store(std::clamp(static_cast<int>(node.getProperty("sel", 0)), 0, ChaosSampleBus::NUM_PADS - 1),
                                  std::memory_order_relaxed);
            bus.loopMode.store(std::clamp(static_cast<int>(node.getProperty("lm", 0)), 0, 4), std::memory_order_relaxed);
            bus.userReverse.store(static_cast<int>(node.getProperty("urv", 0)) != 0, std::memory_order_relaxed);
            bus.sliceStartNorm.store(std::clamp(static_cast<float>(static_cast<double>(node.getProperty("usl", 0.0))), 0.0f, 0.95f),
                                     std::memory_order_relaxed);
            samplerMute[static_cast<size_t>(deckIdx)].store(static_cast<int>(node.getProperty("dmt", 0)) != 0, std::memory_order_relaxed);
            samplerSolo[static_cast<size_t>(deckIdx)].store(static_cast<int>(node.getProperty("dsl", 0)) != 0, std::memory_order_relaxed);
            for (int p = 0; p < ChaosSampleBus::NUM_PADS; ++p)
            {
                auto& pad = bus.pads[static_cast<size_t>(p)];
                const juce::String ps(p);
                const int savedBank = std::clamp(static_cast<int>(node.getProperty("b" + ps, p)), 0, ChaosSampleBus::CUSTOM_BANK_IDX);
                pad.bankIdx.store(savedBank, std::memory_order_release);
                pad.loopEnabled.store(static_cast<int>(node.getProperty("lp" + ps, 0)) != 0, std::memory_order_release);
                pad.reverse.store(static_cast<int>(node.getProperty("rv" + ps, 0)) != 0, std::memory_order_release);
                pad.muted.store(static_cast<int>(node.getProperty("mt" + ps, 0)) != 0, std::memory_order_release);
                pad.gain.store(std::clamp(static_cast<float>(static_cast<double>(node.getProperty("gn" + ps, 0.92))), 0.0f, 1.2f),
                               std::memory_order_release);
                pad.pitchSemis.store(std::clamp(static_cast<float>(static_cast<double>(node.getProperty("pt" + ps, 0.0))), -12.0f, 12.0f),
                                     std::memory_order_release);
                pad.pan.store(std::clamp(static_cast<float>(static_cast<double>(node.getProperty("pn" + ps, 0.5))), 0.0f, 1.0f),
                              std::memory_order_release);
                pad.sliceStart.store(std::clamp(static_cast<float>(static_cast<double>(node.getProperty("sl" + ps, 0.0))), 0.0f, 0.94f),
                                     std::memory_order_release);
                pad.sliceEnd.store(std::clamp(static_cast<float>(static_cast<double>(node.getProperty("se" + ps, 1.0))), 0.05f, 1.0f),
                                   std::memory_order_release);
                pad.attackMs.store(std::clamp(static_cast<float>(static_cast<double>(node.getProperty("ak" + ps, 1.5))), 1.5f, 250.0f),
                                   std::memory_order_release);
                pad.decayNorm.store(std::clamp(static_cast<float>(static_cast<double>(node.getProperty("dc" + ps, 1.0))), 0.02f, 1.0f),
                                    std::memory_order_release);
                pad.chokeGroup.store(std::clamp(static_cast<int>(node.getProperty("cg" + ps, 0)), 0, 2),
                                     std::memory_order_release);
                pad.seqPattern.store(static_cast<uint16_t>(static_cast<int>(node.getProperty("sq" + ps, 0)) & 0xFFFF),
                                     std::memory_order_release);
                if (const auto wav = node.getProperty("wav" + ps).toString(); wav.isNotEmpty())
                {
                    juce::File f(wav);
                    if (f.existsAsFile())
                    {
                        const bool useCustom = (savedBank == ChaosSampleBus::CUSTOM_BANK_IDX);
                        if (preferAsyncWav && f.getSize() > 512 * 1024) bus.loadPadCustomFileAsync(p, f, {}, useCustom);
                        else bus.loadPadCustomFile(p, f, useCustom);
                    }
                }
            }
        };
        loadPadBank(chaosBus,  "PADS_A", 0);
        loadPadBank(chaosBusB, "PADS_B", 1);

        channelFx.setMask(0, static_cast<uint8_t>(static_cast<int>(seq.getProperty("chFx1", 0)) & 0xFF));
        channelFx.setMask(1, static_cast<uint8_t>(static_cast<int>(seq.getProperty("chFx2", 0)) & 0xFF));
        if (seq.hasProperty("knobStyle"))
            setKnobStyle(static_cast<int>(seq.getProperty("knobStyle", 0)));
        if (seq.hasProperty("themeIdx"))
        {
            const int loadedTheme = static_cast<int>(seq.getProperty("themeIdx", 0));
            const auto ctName = seq.getProperty("customThemeName", "").toString();
            const auto ctJson = seq.getProperty("customThemeJson", "").toString();
            if (loadedTheme < 0 && ctJson.isNotEmpty())
                setCustomTheme(ctName, ctJson);
            else
                setBuiltinTheme(loadedTheme);
        }
        sequencer.queuedScene.store(-1, std::memory_order_release);
        sequencer.fillStartBar.store(-1, std::memory_order_release);
        sequencer.revertQueued.store(false, std::memory_order_release);
        sequencer.queuedMuteMask.store(0, std::memory_order_release);
        sequencer.hasQueuedMuteState.store(false, std::memory_order_release);
        sequencer.pendingParamSceneApply.store(-1, std::memory_order_release);
        midiLearn.deserializeMappings(seq.getProperty("midiMappings", "").toString());
    }
}

juce::File OldSchoolBoxProcessor::exportMasterWav4Bars(double sampleRate)
{
    const double safeBpm = std::clamp(static_cast<double>(currentBpm.load(std::memory_order_relaxed)), 40.0, 240.0);
    const double sr = (sampleRate >= 22050.0) ? sampleRate : getSampleRateSafe();
    const int totalSamples = static_cast<int>(std::ceil((16.0 * 60.0 / safeBpm) * sr)); // 4 bars = 16 beats
    constexpr int blockSize = 512;

    juce::MemoryBlock stateBlob;
    getStateInformation(stateBlob);

    auto offline = std::make_unique<OldSchoolBoxProcessor>();
    // Prepare at target SR BEFORE loading state so custom WAVs decode directly at sr (no 44.1 kHz double-resampling)
    offline->prepareToPlay(sr, blockSize);
    offline->setStateInformation(stateBlob.getData(), static_cast<int>(stateBlob.getSize()));
    offline->currentBpm.store(static_cast<float>(safeBpm), std::memory_order_relaxed);
    offline->internalPlay.store(true, std::memory_order_release);
    if (auto* p = offline->apvts.getParameter(ParamId::AUTO_ENABLE))       p->setValueNotifyingHost(0.0f);
    if (auto* p = offline->apvts.getParameter(ParamId::MIDI_OUT))          p->setValueNotifyingHost(0.0f);
    if (auto* p = offline->apvts.getParameter(ParamId::MASTER_DIM))        p->setValueNotifyingHost(0.0f);
    if (auto* p = offline->apvts.getParameter(ParamId::MASTER_MONO_CHECK)) p->setValueNotifyingHost(0.0f);
    offline->spiralFx.setLatched(spiralFx.isLatched());
    // Re-trigger any unmuted looping Sampler A/B pads that were actively playing in live session
    for (int p = 0; p < ChaosSampleBus::NUM_PADS; ++p)
    {
        if (chaosBus.isPadPlaying(p)
            && chaosBus.pads[static_cast<size_t>(p)].loopEnabled.load(std::memory_order_relaxed)
            && !chaosBus.pads[static_cast<size_t>(p)].muted.load(std::memory_order_relaxed))
            offline->chaosBus.triggerPad(p);
        if (chaosBusB.isPadPlaying(p)
            && chaosBusB.pads[static_cast<size_t>(p)].loopEnabled.load(std::memory_order_relaxed)
            && !chaosBusB.pads[static_cast<size_t>(p)].muted.load(std::memory_order_relaxed))
            offline->chaosBusB.triggerPad(p);
    }

    juce::AudioBuffer<float> outBuf(2, totalSamples);
    outBuf.clear();

    const int limLatency = offline->masterLimiter.getLatencySamples();
    const int numCh = std::max(2, offline->getTotalNumOutputChannels());
    juce::AudioBuffer<float> scratch(numCh, blockSize);
    juce::MidiBuffer emptyMidi;

    // 2-Pass seamless loop wrap-around with exact MasterLimiter latency compensation:
    // Cap global step strictly < 64 in BOTH Pass 0 and Pass 1 so neither fractional-sample BPMs
    // nor negative step-0 micro-timing ever double-trigger Beat 1 or truncate the Pass 0 tail.
    offline->exportMaxGlobalStep = 64;
    for (int pass = 0; pass < 2; ++pass)
    {
        if (pass == 1)
        {
            offline->internalPpq = 0.0;
            offline->lastSteps.fill(-1);
            offline->prevBar = -1;
        }
        const int passLen = (pass == 0) ? totalSamples : (totalSamples + limLatency);
        int pos = 0;
        while (pos < passLen)
        {
            const int n = std::min(blockSize, passLen - pos);
            scratch.setSize(numCh, n, false, false, true);
            scratch.clear();
            emptyMidi.clear();
            offline->processBlock(scratch, emptyMidi);
            if (pass == 1)
            {
                const int blkEnd = pos + n;
                if (blkEnd > limLatency)
                {
                    const int srcOff = std::max(0, limLatency - pos);
                    const int dstOff = std::max(0, pos - limLatency);
                    const int copyN  = std::min(n - srcOff, totalSamples - dstOff);
                    if (copyN > 0)
                    {
                        outBuf.copyFrom(0, dstOff, scratch, 0, srcOff, copyN);
                        outBuf.copyFrom(1, dstOff, scratch, 1, srcOff, copyN);
                    }
                }
            }
            pos += n;
        }
    }

    static std::atomic<uint32_t> masterExportSeq { 0 };
    const uint32_t uid = ++masterExportSeq;
    const auto outFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
                             .getChildFile("OldSchoolBox_4bar_" + juce::String(static_cast<int>(std::round(safeBpm)))
                                           + "bpm_" + juce::String(uid) + ".wav");
    juce::TemporaryFile tmpOut(outFile);
    juce::WavAudioFormat wav;
    bool writeOk = false;
    if (auto stream = std::unique_ptr<juce::OutputStream>(tmpOut.getFile().createOutputStream()))
    {
        const auto opts = juce::AudioFormatWriterOptions{}
                              .withSampleRate(sr)
                              .withNumChannels(2)
                              .withBitsPerSample(24);
        if (auto writer = wav.createWriterFor(stream, opts))
            writeOk = writer->writeFromAudioSampleBuffer(outBuf, 0, totalSamples);
    }
    if (!writeOk || !tmpOut.overwriteTargetFileWithTemporary())
        return {};
    return outFile;
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new OldSchoolBoxProcessor();
}
