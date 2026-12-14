#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <atomic>
#include <array>
#include <cmath>
#include <cstddef>
#include "../voices/KickVoice.h"
#include "../voices/SnareVoice.h"
#include "../voices/HatsVoice.h"
#include "../voices/TomVoice.h"
#include "../voices/Perc1Voice.h"
#include "../voices/Perc2Voice.h"
#include "../voices/BassVoice.h"
#include "BusLayout.h"
#include "BeatLfo.h"
#include "DuckShelf.h"

// Sidechain ducker: kick triggers a click-free 0.3 ms attack, optional peak hold (0..80 ms),
// and selectable recovery curve (0=Exp, 1=Linear, 2=S-Curve, 3=Convex late-snap pumping).
struct SidechainDucker
{
    float env          = 0.0f;
    float targetEnv    = 0.0f;
    float attackCoeff  = 0.07f;
    float releaseCoeff = 0.999f;
    float relPeak      = 0.0f;
    float relPhase     = 1.0f;
    float relPhaseInc  = 0.0001f;
    int   holdSamples  = 0;
    int   holdRem      = 0;
    int   curve        = 0; // 0=EXP, 1=LIN, 2=S-CURVE, 3=CONVEX
    bool  inAttack     = false;

    void prepare(double sr, float relSec = 0.15f)
    {
        const double safeSr = std::max(8000.0, sr);
        attackCoeff = 1.0f - static_cast<float>(std::exp(-1.0 / (0.0003 * safeSr))); // 0.3 ms click-free punch attack
        setRelease(safeSr, relSec);
        env = targetEnv = relPeak = 0.0f;
        relPhase = 1.0f;
        holdSamples = holdRem = 0;
        curve = 0;
        inAttack = false;
    }

    void trigger(float amount)
    {
        const float clamped = std::clamp(amount, 0.0f, 0.98f);
        if (clamped <= 1.0e-5f) return;
        if (clamped <= env)
        {
            // Softer retrigger while already deeper: keep current depth (zero +6..+15 dB click)
            // and re-arm peak hold / recovery from the current envelope.
            inAttack = false;
            targetEnv = 0.0f;
            holdRem = holdSamples;
            relPeak = env;
            relPhase = 0.0f;
            return;
        }
        targetEnv = clamped;
        inAttack = true;
    }

    void setRelease(double sr, float relSec)
    {
        const double safeSr  = std::max(8000.0, sr);
        const double safeRel = std::max(0.01, static_cast<double>(relSec));
        releaseCoeff = static_cast<float>(std::exp(-1.0 / (safeRel * safeSr)));
        // Non-exponential shapes reach full recovery in 2.6 * relSec (matches perceived exp release)
        relPhaseInc  = static_cast<float>(1.0 / std::max(1.0, safeRel * 2.6 * safeSr));
    }

    void setHold(double sr, float holdSec)
    {
        holdSamples = static_cast<int>(std::lround(std::clamp(holdSec, 0.0f, 0.080f) * std::max(8000.0, sr)));
    }

    void setCurve(int c)
    {
        const int next = std::clamp(c, 0, 3);
        if (next != curve)
        {
            if (env < 1.0e-4f)
            {
                relPeak = 0.0f;
                relPhase = 1.0f;
            }
            else if (next != 0 && !inAttack && holdRem == 0)
            {
                // Switching curves mid-release (EXP or LIN/S-CURVE/CONVEX): re-anchor smoothly from current env
                relPeak = env;
                relPhase = 0.0f;
            }
            curve = next;
        }
    }

    // Returns gain multiplier: 1.0 = no duck, 0.0 = fully ducked
    float tick()
    {
        if (inAttack)
        {
            if (targetEnv <= env)
            {
                inAttack = false;
                targetEnv = 0.0f;
                holdRem = holdSamples;
                relPeak = env;
                relPhase = 0.0f;
            }
            else
            {
                env += attackCoeff * (targetEnv - env);
                if (targetEnv - env < 0.005f)
                {
                    env = targetEnv;
                    targetEnv = 0.0f;
                    inAttack = false;
                    holdRem = holdSamples;
                    relPeak = env;
                    relPhase = 0.0f;
                }
            }
        }
        else if (holdRem > 0)
        {
            --holdRem;
        }
        else if (curve == 0)
        {
            env *= releaseCoeff;
            if (env < 1.0e-4f)
            {
                env = 0.0f;
                relPeak = 0.0f;
                relPhase = 1.0f;
            }
        }
        else if (relPhase < 1.0f)
        {
            relPhase = std::min(1.0f, relPhase + relPhaseInc);
            if (curve == 1)
                env = relPeak * (1.0f - relPhase);
            else if (curve == 2)
                env = relPeak * 0.5f * (1.0f + fastSin(Dsp::HALF_PI_F - Dsp::PI_F * relPhase));
            else
                env = relPeak * (1.0f - relPhase * relPhase); // convex late-snap pumping
            if (relPhase >= 1.0f || env < 1.0e-4f)
            {
                env = 0.0f;
                relPeak = 0.0f;
                relPhase = 1.0f;
            }
        }
        else
        {
            env = 0.0f;
            relPeak = 0.0f;
        }
        return 1.0f - env;
    }
};

// Owns all 8 voices. Single point of contact for trigger, render, and UI requests.
class VoiceBank
{
public:
    explicit VoiceBank(juce::AudioProcessorValueTreeState& apvts);

    // Audio thread
    void prepare(double sampleRate);
    void consumeUiTriggers();
    void trigger(int ch, float vel = 1.0f);                      // drums 0-5
    void triggerBass(int idx, int midiNote, float vel = 1.0f);  // bass 0-1
    void triggerBass303(int idx, int midiNote, float vel, bool slide, bool accent);
    void noteOffBass(int idx);
    void panicSilence();
    void renderBus(int ch, float* L, float* R, int numSamples, float vol);
    bool isActive(int ch) const;

    // UI / message thread
    void requestTrigger(int ch);
    void requestBassNote(int bassIdx, int midiNote);
    int  getBassNote(int bassIdx) const;

    // Master FX & Sampler wet ducking driven by kick (audio thread)
    float tickFxDuck()      { return fxDuck.tick(); }
    float tickSamplerDuck() { return samplerDuck.tick(); }

    void setLfoBank(const BeatLfoBank* bank) { lfoBank = bank; }
    void setActiveBpm(float bpm) noexcept { activeBpm = std::clamp(bpm, 20.0f, 300.0f); }
    void setKickAudible(bool audible) noexcept { kickAudible = audible; }
    bool consumeKickTriggered() noexcept { const bool k = kickTriggeredFlag; kickTriggeredFlag = false; return k; }

    // Kick ducking of each bass channel: below SC_SHELF_HZ only (DuckShelf), or the whole band.
    static constexpr double kDuckShelfHz = 150.0;
    std::array<bool, 2> lowBandDuck { true, false };

private:
    juce::AudioProcessorValueTreeState& apvts;
    const BeatLfoBank* lfoBank = nullptr;
    double storedSampleRate = 44100.0;

    KickVoice  kick;
    SnareVoice snare;
    HatsVoice  hats;
    TomVoice   tom;
    Perc1Voice perc1;
    Perc2Voice perc2;
    std::array<BassVoice, 2> bass;

    // Sidechain duckers (2 bass channels + Master FX + Sampler A/B + Tom/Perc1/Perc2)
    std::array<SidechainDucker, 2> sidechain;
    std::array<DuckShelf, 2> duckShelf;
    std::array<float, 2> lowBandMix { 1.0f, 0.0f };
    float lowBandRampStep = 1.0f / 220.0f;
    SidechainDucker fxDuck;
    SidechainDucker samplerDuck;
    std::array<SidechainDucker, 3> tomPercDuck; // TOM, PERC1, PERC2
    float activeBpm = 130.0f;
    bool  kickAudible = true;
    bool  kickTriggeredFlag = false;

    std::array<std::atomic<bool>, OsbBus::COUNT> uiTriggers {};
    std::array<std::atomic<int>,  2>             uiBassNotes {};   // init in constructor
    std::array<float, OsbBus::COUNT>             channelVelocity {};

    // Cached APVTS atomic pointers (eliminates string-hash lookups on audio thread)
    struct CachedParams
    {
        std::atomic<float>* tight = nullptr;
        std::atomic<float>* kickTune = nullptr, *kickDecay = nullptr, *kickPunch = nullptr, *kickPitchEnv = nullptr;
        std::atomic<float>* kickDrive = nullptr, *kickSub = nullptr, *kickRumble = nullptr;
        std::atomic<float>* snareTune = nullptr, *snareDecay = nullptr, *snareSnap = nullptr, *snareNoise = nullptr;
        std::atomic<float>* hatsDecay = nullptr, *hatsTone = nullptr, *hatsBody = nullptr;
        std::atomic<float>* tomTune = nullptr, *tomDecay = nullptr, *tomPitchEnv = nullptr, *tomAttack = nullptr;
        std::atomic<float>* perc1Tune = nullptr, *perc1Decay = nullptr, *perc1Detune = nullptr, *perc1Drive = nullptr;
        std::atomic<float>* perc2Tune = nullptr, *perc2Decay = nullptr, *perc2Noise = nullptr, *perc2Pitch = nullptr;
        std::atomic<float>* bass1Cutoff = nullptr, *bass1Reso = nullptr, *bass1EnvMod = nullptr, *bass1Decay = nullptr, *bass1Accent = nullptr;
        std::atomic<float>* bass2Cutoff = nullptr, *bass2Reso = nullptr, *bass2EnvMod = nullptr, *bass2Decay = nullptr, *bass2Accent = nullptr;
        std::atomic<float>* scGhost = nullptr, *scBass1 = nullptr, *scBass2 = nullptr, *scRelease = nullptr;
        std::atomic<float>* scHold = nullptr, *scCurve = nullptr, *scSync = nullptr;
        std::atomic<float>* scFxDepth = nullptr, *scSamplerDepth = nullptr, *scTomDepth = nullptr;
        std::atomic<float>* scBass1LowBand = nullptr, *scBass2LowBand = nullptr, *scShelfHz = nullptr;
        juce::RangedAudioParameter* modParam[8][2] {};
    } pCache;

    static float loadRaw(const std::atomic<float>* p) noexcept { return p ? p->load(std::memory_order_relaxed) : 0.0f; }
    float moddedCached(int ch, int targetSlot, const std::atomic<float>* rawPtr) const;
    float raw(const char* id) const;
    float modded(int ch, int targetSlot, const char* id) const;
    static bool validBus(int ch) { return ch >= 0 && ch < OsbBus::COUNT; }
    static bool validBass(int idx) { return idx == 0 || idx == 1; }
    static std::size_t busIndex(int ch) { return static_cast<std::size_t>(ch); }
    static std::size_t bassIndex(int idx) { return static_cast<std::size_t>(idx); }

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VoiceBank)
};
