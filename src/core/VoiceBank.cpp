#include "VoiceBank.h"
#include "ParamIds.h"

VoiceBank::VoiceBank(juce::AudioProcessorValueTreeState& a) : apvts(a)
{
    for (auto& t : uiTriggers) t.store(false);
    for (auto& n : uiBassNotes) n.store(48);
    channelVelocity.fill(1.0f);

    // Bass1 = warm sub-reinforced 303 with phase-reset for rock-solid low end
    bass[0].setWaveMix(0.0f);         // pure saw
    bass[0].setSubMix(0.25f);         // clean -1 oct sub layer
    bass[0].setPhaseReset(true);      // consistent phase vs kick
    bass[0].setOutputHighPassHz(0.0f);

    // Bass2 = aggressive acid 303 with 135 Hz HPF so it never clashes with Bass1 sub
    bass[1].setWaveMix(0.65f);        // asymmetric hollow 303 square lean
    bass[1].setSubMix(0.0f);
    bass[1].setPhaseReset(false);
    bass[1].setOutputHighPassHz(135.0f);

    // Cache all hot-path APVTS raw pointers & ranged parameters once (zero string hashing on audio thread)
    auto cacheRaw = [&](const char* id) { return apvts.getRawParameterValue(id); };
    auto cacheRanged = [&](const char* id) { return dynamic_cast<juce::RangedAudioParameter*>(apvts.getParameter(id)); };
    pCache.tight          = cacheRaw(ParamId::TIGHT);
    pCache.kickTune       = cacheRaw(ParamId::KICK_TUNE);
    pCache.kickDecay      = cacheRaw(ParamId::KICK_DECAY);
    pCache.kickPunch      = cacheRaw(ParamId::KICK_PUNCH);
    pCache.kickPitchEnv   = cacheRaw(ParamId::KICK_PITCHENV);
    pCache.kickDrive      = cacheRaw(ParamId::KICK_DRIVE);
    pCache.kickSub        = cacheRaw(ParamId::KICK_SUB);
    pCache.kickRumble     = cacheRaw(ParamId::KICK_RUMBLE);
    pCache.snareTune      = cacheRaw(ParamId::SNARE_TUNE);
    pCache.snareDecay     = cacheRaw(ParamId::SNARE_DECAY);
    pCache.snareSnap      = cacheRaw(ParamId::SNARE_SNAP);
    pCache.snareNoise     = cacheRaw(ParamId::SNARE_NOISE);
    pCache.hatsDecay      = cacheRaw(ParamId::HATS_DECAY);
    pCache.hatsTone       = cacheRaw(ParamId::HATS_TONE);
    pCache.hatsBody       = cacheRaw(ParamId::HATS_BODY);
    pCache.tomTune        = cacheRaw(ParamId::TOM_TUNE);
    pCache.tomDecay       = cacheRaw(ParamId::TOM_DECAY);
    pCache.tomPitchEnv    = cacheRaw(ParamId::TOM_PITCHENV);
    pCache.tomAttack      = cacheRaw(ParamId::TOM_ATTACK);
    pCache.perc1Tune      = cacheRaw(ParamId::PERC1_TUNE);
    pCache.perc1Decay     = cacheRaw(ParamId::PERC1_DECAY);
    pCache.perc1Detune    = cacheRaw(ParamId::PERC1_DETUNE);
    pCache.perc1Drive     = cacheRaw(ParamId::PERC1_DRIVE);
    pCache.perc2Tune      = cacheRaw(ParamId::PERC2_TUNE);
    pCache.perc2Decay     = cacheRaw(ParamId::PERC2_DECAY);
    pCache.perc2Noise     = cacheRaw(ParamId::PERC2_NOISE);
    pCache.perc2Pitch     = cacheRaw(ParamId::PERC2_PITCH);
    pCache.bass1Cutoff    = cacheRaw(ParamId::BASS1_CUTOFF);
    pCache.bass1Reso      = cacheRaw(ParamId::BASS1_RESO);
    pCache.bass1EnvMod    = cacheRaw(ParamId::BASS1_ENVMOD);
    pCache.bass1Decay     = cacheRaw(ParamId::BASS1_DECAY);
    pCache.bass1Accent    = cacheRaw(ParamId::BASS1_ACCENT);
    pCache.bass2Cutoff    = cacheRaw(ParamId::BASS2_CUTOFF);
    pCache.bass2Reso      = cacheRaw(ParamId::BASS2_RESO);
    pCache.bass2EnvMod    = cacheRaw(ParamId::BASS2_ENVMOD);
    pCache.bass2Decay     = cacheRaw(ParamId::BASS2_DECAY);
    pCache.bass2Accent    = cacheRaw(ParamId::BASS2_ACCENT);
    pCache.scGhost        = cacheRaw(ParamId::SC_GHOST);
    pCache.scBass1        = cacheRaw(ParamId::SC_BASS1);
    pCache.scBass2        = cacheRaw(ParamId::SC_BASS2);
    pCache.scRelease      = cacheRaw(ParamId::SC_RELEASE);
    pCache.scHold         = cacheRaw(ParamId::SC_HOLD);
    pCache.scCurve        = cacheRaw(ParamId::SC_CURVE);
    pCache.scSync         = cacheRaw(ParamId::SC_SYNC);
    pCache.scFxDepth      = cacheRaw(ParamId::SC_FX_DEPTH);
    pCache.scSamplerDepth = cacheRaw(ParamId::SC_SAMPLER_DEPTH);
    pCache.scTomDepth     = cacheRaw(ParamId::SC_TOM_DEPTH);
    pCache.scBass1LowBand = cacheRaw(ParamId::SC_BASS1_LOWBAND);
    pCache.scBass2LowBand = cacheRaw(ParamId::SC_BASS2_LOWBAND);
    pCache.scShelfHz      = cacheRaw(ParamId::SC_SHELF_HZ);
    pCache.modParam[0][0] = cacheRanged(ParamId::KICK_TUNE);
    pCache.modParam[0][1] = cacheRanged(ParamId::KICK_DECAY);
    pCache.modParam[1][0] = cacheRanged(ParamId::SNARE_TUNE);
    pCache.modParam[1][1] = cacheRanged(ParamId::SNARE_SNAP);
    pCache.modParam[2][0] = cacheRanged(ParamId::HATS_DECAY);
    pCache.modParam[2][1] = cacheRanged(ParamId::HATS_TONE);
    pCache.modParam[3][0] = cacheRanged(ParamId::TOM_TUNE);
    pCache.modParam[3][1] = cacheRanged(ParamId::TOM_DECAY);
    pCache.modParam[4][0] = cacheRanged(ParamId::PERC1_TUNE);
    pCache.modParam[4][1] = cacheRanged(ParamId::PERC1_DRIVE);
    pCache.modParam[5][0] = cacheRanged(ParamId::PERC2_TUNE);
    pCache.modParam[5][1] = cacheRanged(ParamId::PERC2_PITCH);
    pCache.modParam[6][0] = cacheRanged(ParamId::BASS1_CUTOFF);
    pCache.modParam[6][1] = cacheRanged(ParamId::BASS1_RESO);
    pCache.modParam[7][0] = cacheRanged(ParamId::BASS2_CUTOFF);
    pCache.modParam[7][1] = cacheRanged(ParamId::BASS2_RESO);
}

float VoiceBank::moddedCached(int ch, int targetSlot, const std::atomic<float>* rawPtr) const
{
    const float v = loadRaw(rawPtr);
    if (!lfoBank) return v;
    const float off = lfoBank->getOffsetFor(ch, targetSlot);
    if (std::abs(off) < 1.0e-5f) return v;
    if (auto* p = pCache.modParam[ch][targetSlot])
    {
        const float norm = std::clamp(p->convertTo0to1(v) + off, 0.0f, 1.0f);
        return p->convertFrom0to1(norm);
    }
    return v;
}

float VoiceBank::raw(const char* id) const
{
    return apvts.getRawParameterValue(id)->load();
}

float VoiceBank::modded(int ch, int targetSlot, const char* id) const
{
    if (!lfoBank) return raw(id);
    const float off = lfoBank->getOffsetFor(ch, targetSlot);
    if (std::abs(off) < 1.0e-5f) return raw(id);
    if (auto* p = apvts.getParameter(id))
    {
        const float norm = std::clamp(p->convertTo0to1(raw(id)) + off, 0.0f, 1.0f);
        return p->convertFrom0to1(norm);
    }
    return raw(id);
}

void VoiceBank::prepare(double sr)
{
    storedSampleRate = sr;
    kick.prepare(sr);  snare.prepare(sr); hats.prepare(sr);
    tom.prepare(sr);   perc1.prepare(sr); perc2.prepare(sr);
    // Distinct fixed seeds: BASS1 and BASS2 keep different analog character, reproducibly.
    bass[0].setToleranceSeed(0x5DEECE66u ^ 0x0B455001u);
    bass[1].setToleranceSeed(0x5DEECE66u ^ 0x0B455002u);
    for (auto& b : bass) b.prepare(sr);

    // Init sidechain attack/release from current param
    const float scRel = raw(ParamId::SC_RELEASE);
    for (auto& sc : sidechain) sc.prepare(sr, scRel);
    for (auto& ds : duckShelf) ds.prepare(sr, raw(ParamId::SC_SHELF_HZ));
    lowBandDuck[0] = raw(ParamId::SC_BASS1_LOWBAND) > 0.5f;
    lowBandDuck[1] = raw(ParamId::SC_BASS2_LOWBAND) > 0.5f;
    lowBandMix[0]  = lowBandDuck[0] ? 1.0f : 0.0f;
    lowBandMix[1]  = lowBandDuck[1] ? 1.0f : 0.0f;
    lowBandRampStep = static_cast<float>(1.0 / std::max(1.0, 0.005 * std::max(8000.0, sr)));
    fxDuck.prepare(sr, scRel);      // wet ducking on Master Reverb/Delay/Spiral (follows SC_RELEASE/SC_SYNC)
    samplerDuck.prepare(sr, scRel); // ducking on Sampler A/B (follows SC_RELEASE/SC_SYNC)
    for (auto& td : tomPercDuck) td.prepare(sr, scRel);
    kickTriggeredFlag = false;
}

// UI thread → sets atomic flag
void VoiceBank::requestTrigger(int ch)
{
    if (validBus(ch))
        uiTriggers[busIndex(ch)].store(true);
}

void VoiceBank::requestBassNote(int idx, int midiNote)
{
    if (validBass(idx))
    {
        uiBassNotes[bassIndex(idx)].store(midiNote);
        uiTriggers[busIndex(OsbBus::BASS1 + idx)].store(true);
    }
}

int VoiceBank::getBassNote(int bassIdx) const
{
    if (validBass(bassIdx))
        return uiBassNotes[bassIndex(bassIdx)].load(std::memory_order_relaxed);
    return 48;
}

// Audio thread → consumes pending UI requests
void VoiceBank::consumeUiTriggers()
{
    for (int i = 0; i < 6; ++i)
        if (uiTriggers[busIndex(i)].exchange(false)) trigger(i, 1.0f);

    for (int i = 0; i < 2; ++i)
        if (uiTriggers[busIndex(OsbBus::BASS1 + i)].exchange(false))
            triggerBass(i, uiBassNotes[bassIndex(i)].load(), 1.0f);
}

// Audio thread → trigger a drum voice (reads fresh params)
void VoiceBank::trigger(int ch, float vel)
{
    if (validBus(ch))
        channelVelocity[busIndex(ch)] = vel;
    // TIGHT performance macro: tightens all 6 drum decays to 0.62x for instant pre-drop punch!
    const float tightDec = (loadRaw(pCache.tight) > 0.5f) ? 0.62f : 1.0f;
    switch (ch)
    {
        case OsbBus::KICK:
            kick.setParams({ moddedCached(0, 0, pCache.kickTune), moddedCached(0, 1, pCache.kickDecay) * tightDec,
                             loadRaw(pCache.kickPunch), loadRaw(pCache.kickPitchEnv),
                             loadRaw(pCache.kickDrive), loadRaw(pCache.kickSub),
                             loadRaw(pCache.kickRumble) });
            kick.trigger(vel);
            kickTriggeredFlag = true;

            // Trigger sidechain duckers (respecting Ghost Kick vs Post-Mute Kick toggle)
            if (loadRaw(pCache.scGhost) > 0.5f || kickAudible)
            {
                const float scAmt1   = loadRaw(pCache.scBass1);
                const float scAmt2   = loadRaw(pCache.scBass2);
                const float scHold   = loadRaw(pCache.scHold);
                const int   scCurve  = static_cast<int>(std::lround(loadRaw(pCache.scCurve)));
                const int   scSync   = static_cast<int>(std::lround(loadRaw(pCache.scSync)));
                // BPM-synced release divisions: 0=FREE, 1=1/16, 2=1/8, 3=1/8d, 4=1/4, 5=1/2
                static constexpr float kSyncMul[6] = { 0.0f, 0.25f, 0.50f, 0.75f, 1.0f, 2.0f };
                const float beatSec   = 60.0f / std::max(20.0f, activeBpm);
                // Shaped curves (LIN/S-CURVE/CONVEX) finish recovery in 2.6 * relSec, whereas EXP
                // decays to ~-20 dB in 2.2 * relSec; scale by 1/2.6 so shaped curves land exactly on-grid.
                const float syncScale = (scCurve == 0) ? 0.45f : (1.0f / 2.6f);
                const float scRel     = (scSync > 0 && scSync < 6)
                    ? std::clamp(beatSec * kSyncMul[scSync] * syncScale, 0.015f, 0.80f)
                    : loadRaw(pCache.scRelease);

                for (auto& sc : sidechain)
                {
                    sc.setRelease(storedSampleRate, scRel);
                    sc.setHold(storedSampleRate, scHold);
                    sc.setCurve(scCurve);
                }
                if (scAmt1 > 0.001f) sidechain[0].trigger(scAmt1);
                if (scAmt2 > 0.001f) sidechain[1].trigger(scAmt2);

                const float fxDepth = loadRaw(pCache.scFxDepth);
                fxDuck.setRelease(storedSampleRate, scRel);
                fxDuck.setHold(storedSampleRate, scHold * 0.5f);
                fxDuck.setCurve(scCurve);
                if (fxDepth > 0.001f) fxDuck.trigger(fxDepth * vel);

                const float smpDepth = loadRaw(pCache.scSamplerDepth);
                samplerDuck.setRelease(storedSampleRate, scRel);
                samplerDuck.setHold(storedSampleRate, scHold * 0.5f);
                samplerDuck.setCurve(scCurve);
                if (smpDepth > 0.001f) samplerDuck.trigger(smpDepth * vel);

                const float tomDepth = loadRaw(pCache.scTomDepth);
                for (auto& td : tomPercDuck)
                {
                    td.setRelease(storedSampleRate, scRel);
                    td.setHold(storedSampleRate, scHold);
                    td.setCurve(scCurve);
                    if (tomDepth > 0.001f) td.trigger(tomDepth * vel);
                }
            }
            break;

        case OsbBus::SNARE:
            snare.setParams({ moddedCached(1, 0, pCache.snareTune), loadRaw(pCache.snareDecay) * tightDec,
                              moddedCached(1, 1, pCache.snareSnap), loadRaw(pCache.snareNoise) });
            snare.trigger(vel); break;

        case OsbBus::HAT:
            hats.setParams({ moddedCached(2, 0, pCache.hatsDecay) * tightDec, moddedCached(2, 1, pCache.hatsTone),
                             loadRaw(pCache.hatsBody) });
            hats.trigger(vel); break;

        case OsbBus::TOM:
            tom.setParams({ moddedCached(3, 0, pCache.tomTune), moddedCached(3, 1, pCache.tomDecay) * tightDec,
                            loadRaw(pCache.tomPitchEnv), loadRaw(pCache.tomAttack) });
            tom.trigger(vel); break;

        case OsbBus::PERC1:
            perc1.setParams({ moddedCached(4, 0, pCache.perc1Tune), loadRaw(pCache.perc1Decay) * tightDec,
                              loadRaw(pCache.perc1Detune), moddedCached(4, 1, pCache.perc1Drive) });
            perc1.trigger(vel); break;

        case OsbBus::PERC2:
            perc2.setParams({ moddedCached(5, 0, pCache.perc2Tune), loadRaw(pCache.perc2Decay) * tightDec,
                              loadRaw(pCache.perc2Noise), moddedCached(5, 1, pCache.perc2Pitch) });
            perc2.trigger(vel); break;

        default: break;
    }
}

void VoiceBank::triggerBass(int idx, int midiNote, float vel)
{
    triggerBass303(idx, midiNote, vel, false, false);
}

void VoiceBank::triggerBass303(int idx, int midiNote, float vel, bool slide, bool accent)
{
    if (validBass(idx))
    {
        channelVelocity[busIndex(OsbBus::BASS1 + idx)] = vel;
        uiBassNotes[bassIndex(idx)].store(midiNote, std::memory_order_relaxed);

        // Read and apply 303 params for this bass channel (with BeatLfo modulation!)
        if (idx == 0)
            bass[0].setParams({ moddedCached(6, 0, pCache.bass1Cutoff), moddedCached(6, 1, pCache.bass1Reso),
                                loadRaw(pCache.bass1EnvMod), loadRaw(pCache.bass1Decay),
                                loadRaw(pCache.bass1Accent) });
        else
            bass[1].setParams({ moddedCached(7, 0, pCache.bass2Cutoff), moddedCached(7, 1, pCache.bass2Reso),
                                loadRaw(pCache.bass2EnvMod), loadRaw(pCache.bass2Decay),
                                loadRaw(pCache.bass2Accent) });

        bass[bassIndex(idx)].trigger303(midiNote, vel, slide, accent);
    }
}

void VoiceBank::noteOffBass(int idx)
{
    if (validBass(idx))
        bass[bassIndex(idx)].noteOff();
}

void VoiceBank::panicSilence()
{
    hats.choke();
    bass[0].noteOff();
    bass[1].noteOff();
    kick.reset();
    snare.prepare(storedSampleRate);
    tom.prepare(storedSampleRate);
    perc1.prepare(storedSampleRate);
    perc2.prepare(storedSampleRate);
    for (auto& sc : sidechain) sc.prepare(storedSampleRate, raw(ParamId::SC_RELEASE));
    for (auto& ds : duckShelf) ds.reset();
    fxDuck.prepare(storedSampleRate, raw(ParamId::SC_RELEASE));
    samplerDuck.prepare(storedSampleRate, raw(ParamId::SC_RELEASE));
    for (auto& td : tomPercDuck) td.prepare(storedSampleRate, raw(ParamId::SC_RELEASE));
    kickTriggeredFlag = false;
}

bool VoiceBank::isActive(int ch) const
{
    switch (ch)
    {
        case OsbBus::KICK:  return kick.isActive();
        case OsbBus::SNARE: return snare.isActive();
        case OsbBus::HAT:   return hats.isActive();
        case OsbBus::TOM:   return tom.isActive();
        case OsbBus::PERC1: return perc1.isActive();
        case OsbBus::PERC2: return perc2.isActive();
        case OsbBus::BASS1: return bass[0].isActive();
        case OsbBus::BASS2: return bass[1].isActive();
        default:            return false;
    }
}

void VoiceBank::renderBus(int ch, float* L, float* R, int n, float vol)
{
    // For bass channels: apply sidechain ducking per-sample, below SC_SHELF_HZ or full band.
    // BassVoice::tick() already scales output linearly by vel, so avoid double vel^2 attenuation.
    const bool isBass = (ch == OsbBus::BASS1 || ch == OsbBus::BASS2);
    const float gain = isBass ? vol : (vol * (validBus(ch) ? channelVelocity[busIndex(ch)] : 1.0f));
    const bool isTomPerc = (ch == OsbBus::TOM || ch == OsbBus::PERC1 || ch == OsbBus::PERC2);
    const int scIdx = ch - OsbBus::BASS1;  // 0 or 1
    const auto sc = isBass ? bassIndex(scIdx) : std::size_t {};
    const auto tpIdx = isTomPerc ? static_cast<std::size_t>(ch - OsbBus::TOM) : std::size_t {};
    if (isBass)
    {
        lowBandDuck[sc] = loadRaw(sc == 0 ? pCache.scBass1LowBand : pCache.scBass2LowBand) > 0.5f;
        duckShelf[sc].setFrequency(static_cast<double>(loadRaw(pCache.scShelfHz)));
    }
    const float lbTarget = (isBass && lowBandDuck[sc]) ? 1.0f : 0.0f;

    auto fill = [&](auto& v) {
        for (int i = 0; i < n; ++i)
        {
            float s = v.tick() * gain;
            if (isBass)
            {
                const float g = sidechain[sc].tick();
                float& lbMix = lowBandMix[sc];
                const float prevMix = lbMix;
                lbMix = (lbTarget > lbMix) ? std::min(lbTarget, lbMix + lowBandRampStep)
                                           : std::max(lbTarget, lbMix - lowBandRampStep);
                if (prevMix <= 0.0f && lbMix > 0.0f)
                    duckShelf[sc].reset();
                if (lbMix >= 1.0f)
                {
                    s = duckShelf[sc].process(s, g);
                }
                else if (lbMix <= 0.0f)
                {
                    s *= g;
                }
                else
                {
                    const float sLow  = duckShelf[sc].process(s, g);
                    const float sFull = s * g;
                    s = sFull + lbMix * (sLow - sFull);
                }
            }
            else if (isTomPerc)
            {
                s *= tomPercDuck[tpIdx].tick();
            }
            L[i] = s;
            R[i] = s;
        }
    };

    // When bass or tom/perc voice is inactive, just tick the sidechain ducker so it decays
    if (isBass && !isActive(ch))
    {
        for (int i = 0; i < n; ++i) sidechain[sc].tick();
        lowBandMix[sc] = lbTarget;
        duckShelf[sc].reset();
        return;  // no audio to render
    }
    if (isTomPerc && !isActive(ch))
    {
        for (int i = 0; i < n; ++i) tomPercDuck[tpIdx].tick();
        return;
    }

    // Safety: if called with null buffers, nothing to do
    if (L == nullptr) return;

    // Refresh Kick & Bass params every buffer so live tweaks (RUMBLE/DRIVE/CUTOFF/RESO) & BeatLfo track smoothly
    if (ch == OsbBus::KICK)
    {
        const float tightDec = (loadRaw(pCache.tight) > 0.5f) ? 0.62f : 1.0f;
        kick.setParams({ moddedCached(0, 0, pCache.kickTune), moddedCached(0, 1, pCache.kickDecay) * tightDec,
                         loadRaw(pCache.kickPunch), loadRaw(pCache.kickPitchEnv),
                         loadRaw(pCache.kickDrive), loadRaw(pCache.kickSub),
                         loadRaw(pCache.kickRumble) });
    }
    else if (ch == OsbBus::BASS1)
        bass[0].setParams({ moddedCached(6, 0, pCache.bass1Cutoff), moddedCached(6, 1, pCache.bass1Reso),
                            loadRaw(pCache.bass1EnvMod), loadRaw(pCache.bass1Decay),
                            loadRaw(pCache.bass1Accent) });
    else if (ch == OsbBus::BASS2)
        bass[1].setParams({ moddedCached(7, 0, pCache.bass2Cutoff), moddedCached(7, 1, pCache.bass2Reso),
                            loadRaw(pCache.bass2EnvMod), loadRaw(pCache.bass2Decay),
                            loadRaw(pCache.bass2Accent) });

    switch (ch)
    {
        case OsbBus::KICK:  fill(kick);     break;
        case OsbBus::SNARE: fill(snare);    break;
        case OsbBus::HAT:   fill(hats);     break;
        case OsbBus::TOM:   fill(tom);      break;
        case OsbBus::PERC1: fill(perc1);    break;
        case OsbBus::PERC2: fill(perc2);    break;
        case OsbBus::BASS1: fill(bass[0]);  break;
        case OsbBus::BASS2: fill(bass[1]);  break;
        default: break;
    }
}
