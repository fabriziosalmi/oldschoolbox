#pragma once
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <vector>
#include "../voices/DspConstants.h"
#include "HalfBand2x.h"

// 10-Channel Assignable & One-Shot Per-Slot FX Engine (Ch 0..7 = KICK..BASS2, Ch 8 = SMPL A, Ch 9 = SMPL B).
//
// Engineering guarantees:
//   - 0 runtime allocations: all delay/grain/comb buffers are pre-allocated in prepare(sr) (~4.3 MB total)
//   - 5 ms click-free hot-swap state machine when changing FX type live while audio is playing
//   - Generic tail tracker (hasAudibleTail) so DubThrow / CombResonator ring out cleanly after voice stops
//   - 3 trigger modes per slot: StepLock (Elektron-style 64-step one-shot), Momentary (live hold), Latch (always on)
//   - 8 studio-grade FX algorithms:
//       0: Off
//       1: BeatRepeat     (1/16 BPM-synced glitch/stutter grain loop with 3 ms cosine crossfade)
//       2: TapeStop       (4-pt Hermite vinyl/tape brake deceleration 1.0x -> 0.0x)
//       3: DubThrow       (One-shot 3/16 dub delay send with 280 Hz HPF + 5.5 kHz damping + free tail)
//       4: TransientPunch (Dual-envelope attack transient booster)
//       5: CombResonator  (Tuned metallic comb resonator locked to acidScale root)
//       6: AcidChorus     (Mono-safe quadrature BBD stereo chorus)
//       7: FormantCarve   (Resonant TPT SVF bandpass + ADAA warmth)
class SlotOneShotFx
{
public:
    static constexpr int NUM_SLOTS = 10; // 0..7 voices + 8 Sampler A + 9 Sampler B

    enum FxType : int
    {
        Off            = 0,
        BeatRepeat     = 1,
        TapeStop       = 2,
        DubThrow       = 3,
        TransientPunch = 4,
        CombResonator  = 5,
        AcidChorus     = 6,
        FormantCarve   = 7,
        TypeCount      = 8
    };

    enum TriggerMode : int
    {
        StepLock  = 0, // Fires for 1-step / 1-beat on Sequencer fxLockMask steps or manual 1-shot click
        Momentary = 1, // Active while held (live performance throw/stutter)
        Latch     = 2, // Always active (assignable 3rd insert FX)
        ModeCount = 3
    };

    static const char* typeName(int t) noexcept
    {
        static const char* kNames[TypeCount] = {
            "OFF", "REPEAT", "TAPE STOP", "DUB THROW",
            "PUNCH", "ACID COMB", "CHORUS", "FORMANT"
        };
        return kNames[std::clamp(t, 0, TypeCount - 1)];
    }

    static const char* modeName(int m) noexcept
    {
        static const char* kModes[ModeCount] = { "STEP-LOCK", "HOLD", "LATCH" };
        return kModes[std::clamp(m, 0, ModeCount - 1)];
    }

    // Per-slot UI -> Audio lock-free configuration
    struct SlotConfig
    {
        std::atomic<int>   type    { Off };
        std::atomic<int>   mode    { StepLock };
        std::atomic<float> mix     { 0.85f }; // 0..1 wet blend
        std::atomic<float> param   { 0.50f }; // 0..1 FX-specific macro (subdivision / pitch / decay)
        std::atomic<bool>  held    { false }; // Momentary UI hold
        std::atomic<int>   manualTriggerBeats { 0 }; // >0 UI one-shot request (in 16th-steps)
    };
    std::array<SlotConfig, NUM_SLOTS> config {};

    void prepare(double sr)
    {
        sampleRate = std::max(8000.0, sr);
        rampStep   = static_cast<float>(1.0 / std::max(1.0, 0.005 * sampleRate)); // 5 ms anti-click ramp
        paramSmoothAlpha = 1.0f - static_cast<float>(std::exp(-1.0 / (0.005 * sampleRate))); // 5 ms param/mix smoother
        delSmoothAlpha   = 1.0f - static_cast<float>(std::exp(-1.0 / (0.020 * sampleRate))); // 20 ms dub delay smoother
        dcAlpha    = static_cast<float>(std::exp(-Dsp::TWO_PI * 18.0 / sampleRate));
        hp120Alpha = static_cast<float>(std::exp(-Dsp::TWO_PI * 120.0 / sampleRate));
        hp280Alpha = static_cast<float>(std::exp(-Dsp::TWO_PI * 280.0 / sampleRate));
        lp5500Alpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 5500.0 / sampleRate));
        combDampAlpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 7500.0 / sampleRate));
        fastEnvAtk = 1.0f - static_cast<float>(std::exp(-1.0 / (0.0012 * sampleRate)));
        fastEnvRel = 1.0f - static_cast<float>(std::exp(-1.0 / (0.025  * sampleRate)));
        slowEnvAtk = 1.0f - static_cast<float>(std::exp(-1.0 / (0.018  * sampleRate)));
        slowEnvRel = 1.0f - static_cast<float>(std::exp(-1.0 / (0.080  * sampleRate)));
        tailDecay  = static_cast<float>(std::exp(-1.0 / (0.025 * sampleRate)));

        // DubThrow covers 3/16 down to 40 BPM (0.5625 s) with generous margin; BeatRepeat covers 1/16 down to 40 BPM (0.375 s)
        const int dubLen   = std::max(64, static_cast<int>(std::ceil(sampleRate * 1.20)) + 8);
        const int grainLen = std::max(64, static_cast<int>(std::ceil(sampleRate * 0.50)) + 8);

        for (auto& st : states)
        {
            st.dubL.assign(static_cast<size_t>(dubLen), 0.0f);
            st.dubR.assign(static_cast<size_t>(dubLen), 0.0f);
            st.dubSize = dubLen;

            st.grainL.assign(static_cast<size_t>(grainLen), 0.0f);
            st.grainR.assign(static_cast<size_t>(grainLen), 0.0f);
            st.grainSize = grainLen;
        }
        resetStates();
    }

    void resetStates()
    {
        for (size_t i = 0; i < states.size(); ++i)
        {
            auto& st = states[i];
            clearSlotDspState(st);
            st.oneShotRemSamples = 0;
            st.wetEnv = 0.0f;
            st.swapFade = 1.0f;
            st.activeType = Off;
            st.smMix   = std::clamp(config[i].mix.load(std::memory_order_relaxed), 0.0f, 1.0f);
            st.smParam = std::clamp(config[i].param.load(std::memory_order_relaxed), 0.0f, 1.0f);
            st.smDubDelay  = -1.0f;
            st.smCombDelay = -1.0f;
            st.cachedCombParam = -1.0f;
            st.cachedCombScale = -1;
            st.cachedFormantParam = -1.0f;
        }
    }

    void clearPendingTriggers() noexcept
    {
        for (auto& cfg : config)
        {
            cfg.manualTriggerBeats.store(0, std::memory_order_release);
            cfg.held.store(false, std::memory_order_release);
        }
    }

    // UI thread: trigger a one-shot burst (default 2 steps = 1/8 note) on slot 0..9
    void requestManualOneShot(int slot, int steps = 2)
    {
        if (slot < 0 || slot >= NUM_SLOTS) return;
        config[static_cast<size_t>(slot)].manualTriggerBeats.store(std::clamp(steps, 1, 16), std::memory_order_release);
    }

    // Audio thread: sample-accurate trigger from Sequencer fxLockMask
    void triggerOneShot(int slot, int durationSamples) noexcept
    {
        if (slot < 0 || slot >= NUM_SLOTS) return;
        auto& st = states[static_cast<size_t>(slot)];
        const auto& cfg = config[static_cast<size_t>(slot)];
        const int t = cfg.type.load(std::memory_order_relaxed);
        if (t == Off) return;
        int effDur = std::max(64, durationSamples);
        if (t == BeatRepeat)
        {
            // Ensure a 1/16 step-lock always lasts at least 2x the captured slice so at least one
            // full stutter repeat actually plays instead of spending 100% of the step in capture.
            const float param = std::clamp(cfg.param.load(std::memory_order_relaxed), 0.0f, 1.0f);
            const double divBeats = (param >= 0.5f) ? 0.125 : 0.25;
            const int maxXfade = std::max(8, static_cast<int>(0.002 * sampleRate));
            const int sliceLen = std::clamp(static_cast<int>(std::lround(lastBeatSec * divBeats * sampleRate)),
                                            64, std::max(64, st.grainSize - maxXfade - 2));
            effDur = std::max(effDur, sliceLen * 2);
            if (st.repeatActive && st.wetEnv > 0.05f)
                st.swapFade = 0.0f; // click-free 5 ms re-entry on consecutive step-lock retrigger
            st.lockedSliceLen = sliceLen;
            st.repeatCapturePos = 0;
            st.repeatPlayPos = 0;
            st.repeatActive = true;
        }
        else if (t == TapeStop)
        {
            if (st.tapeActive && st.wetEnv > 0.05f)
                st.swapFade = 0.0f; // click-free 5 ms re-entry on consecutive step-lock retrigger
            st.tapeSpeed = 1.0;
            // Start strictly 4 samples behind grainWrite so the 4-pt Hermite stencil (i0..i3)
            // never reads unwritten future/stale slots from the ring buffer.
            st.tapeReadPos = static_cast<double>((st.grainWrite - 4 + st.grainSize) % st.grainSize);
            st.tapeActive = true;
        }
        st.oneShotRemSamples = std::max(st.oneShotRemSamples, effDur);
    }

    // Audio thread: consume pending UI manual one-shot clicks once per block
    void consumeUiTriggers(float bpm) noexcept
    {
        const float safeBpm = std::clamp(bpm, 40.0f, 240.0f);
        lastBeatSec = 60.0 / static_cast<double>(safeBpm);
        const double stepSec = 15.0 / static_cast<double>(safeBpm);
        for (int s = 0; s < NUM_SLOTS; ++s)
        {
            const int reqSteps = config[static_cast<size_t>(s)].manualTriggerBeats.exchange(0, std::memory_order_acquire);
            if (reqSteps > 0)
            {
                const int durSmp = static_cast<int>(std::lround(stepSec * static_cast<double>(reqSteps) * sampleRate));
                triggerOneShot(s, durSmp);
            }
        }
    }

    // Audio thread: advance mode/type/mix/param ramps while a voice is silent so toggling
    // Latch or FX type on an idle slot settles cleanly before the next note attack.
    void advanceRampsWhenIdle(int slot, int numSamples) noexcept
    {
        if (slot < 0 || slot >= NUM_SLOTS || numSamples <= 0) return;
        const auto& cfg = config[static_cast<size_t>(slot)];
        auto& st = states[static_cast<size_t>(slot)];

        const int reqType = std::clamp(cfg.type.load(std::memory_order_relaxed), 0, TypeCount - 1);
        const int mode    = std::clamp(cfg.mode.load(std::memory_order_relaxed), 0, ModeCount - 1);
        const float mix   = std::clamp(cfg.mix.load(std::memory_order_relaxed), 0.0f, 1.0f);
        const float param = std::clamp(cfg.param.load(std::memory_order_relaxed), 0.0f, 1.0f);
        const bool held   = cfg.held.load(std::memory_order_relaxed);

        const float delta = rampStep * static_cast<float>(numSamples);
        if (reqType != st.activeType)
        {
            st.swapFade -= delta;
            if (st.swapFade <= 0.0f)
            {
                clearSlotDspState(st);
                st.activeType = reqType;
                st.swapFade = std::min(1.0f, -st.swapFade);
            }
        }
        else if (st.swapFade < 1.0f)
        {
            st.swapFade = std::min(1.0f, st.swapFade + delta);
        }

        if (st.oneShotRemSamples > 0)
            st.oneShotRemSamples = std::max(0, st.oneShotRemSamples - numSamples);

        const bool wantActive = (st.activeType != Off)
            && ((mode == Latch) || held || st.oneShotRemSamples > 0);
        const float envTarget = wantActive ? 1.0f : 0.0f;
        st.wetEnv = (envTarget > st.wetEnv) ? std::min(envTarget, st.wetEnv + delta)
                                            : std::max(envTarget, st.wetEnv - delta);
        if (!wantActive && st.wetEnv <= 0.0f)
        {
            st.repeatActive = false;
            st.tapeActive = false;
            st.tapeSpeed = 1.0;
        }
        st.smMix = mix;
        st.smParam = param;
    }

    bool isSlotConfigured(int slot) const noexcept
    {
        if (slot < 0 || slot >= NUM_SLOTS) return false;
        return config[static_cast<size_t>(slot)].type.load(std::memory_order_relaxed) != Off;
    }

    bool hasAudibleTail(int slot) const noexcept
    {
        if (slot < 0 || slot >= NUM_SLOTS) return false;
        const auto& st = states[static_cast<size_t>(slot)];
        const int t = st.activeType;
        const bool tailBearing = (t == DubThrow || t == CombResonator || t == AcidChorus
                                  || t == BeatRepeat || t == TapeStop);
        return st.oneShotRemSamples > 0
            || st.contentHold > 0
            || st.tailPeak > 1.0e-4f
            || st.swapFade < 0.999f
            || (tailBearing && (std::abs(st.dcOutL) > 5.0e-5f || std::abs(st.dcOutR) > 5.0e-5f));
    }

    // Block-rate fast-skip check: avoids per-sample atomic loads when slot is completely off & idle
    bool isSlotIdleOff(int slot) const noexcept
    {
        if (slot < 0 || slot >= NUM_SLOTS) return true;
        const auto& cfg = config[static_cast<size_t>(slot)];
        const auto& st  = states[static_cast<size_t>(slot)];
        return cfg.type.load(std::memory_order_relaxed) == Off
            && st.activeType == Off
            && st.wetEnv <= 1.0e-5f
            && !hasAudibleTail(slot);
    }

    // Process one stereo sample for slot 0..9 (100% RT-safe, zero allocations)
    void processSample(int slot, float& L, float& R, float bpm, int acidScaleIdx = 0) noexcept
    {
        if (slot < 0 || slot >= NUM_SLOTS) return;
        const auto& cfg = config[static_cast<size_t>(slot)];
        auto& st = states[static_cast<size_t>(slot)];

        const int reqType = std::clamp(cfg.type.load(std::memory_order_relaxed), 0, TypeCount - 1);
        const int mode    = std::clamp(cfg.mode.load(std::memory_order_relaxed), 0, ModeCount - 1);
        const float mix   = std::clamp(cfg.mix.load(std::memory_order_relaxed), 0.0f, 1.0f);
        const float param = std::clamp(cfg.param.load(std::memory_order_relaxed), 0.0f, 1.0f);
        const bool held   = cfg.held.load(std::memory_order_relaxed);

        // Fast bypass when completely idle & off
        if (reqType == Off && st.activeType == Off && st.wetEnv < 1.0e-5f && !hasAudibleTail(slot))
            return;

        if (!std::isfinite(L)) L = 0.0f;
        if (!std::isfinite(R)) R = 0.0f;
        const float dryL = L;
        const float dryR = R;

        // 5 ms click-free hot-swap state machine on live FX type change
        if (reqType != st.activeType)
        {
            if (st.activeType == Off && st.wetEnv <= 1.0e-5f)
            {
                st.activeType = reqType;
                st.swapFade = 1.0f;
            }
            else
            {
                st.swapFade = std::max(0.0f, st.swapFade - rampStep);
                if (st.swapFade <= 0.0f)
                {
                    clearSlotDspState(st);
                    st.activeType = reqType;
                }
            }
        }
        else if (st.swapFade < 1.0f)
        {
            st.swapFade = std::min(1.0f, st.swapFade + rampStep);
        }

        st.smMix   += paramSmoothAlpha * (mix   - st.smMix);
        st.smParam += paramSmoothAlpha * (param - st.smParam);

        // Determine live engage gate based on TriggerMode
        bool wantActive = false;
        if (st.activeType != Off)
        {
            if (mode == Latch)
                wantActive = true;
            else
                wantActive = held || st.oneShotRemSamples > 0;
        }
        if (st.oneShotRemSamples > 0)
            --st.oneShotRemSamples;

        const float envTarget = wantActive ? 1.0f : 0.0f;
        st.wetEnv = (envTarget > st.wetEnv) ? std::min(envTarget, st.wetEnv + rampStep)
                                            : std::max(envTarget, st.wetEnv - rampStep);

        const int t = st.activeType;

        // Keep grain ring buffer continuously fed for instant TapeStop capture
        if (t == TapeStop)
        {
            st.grainL[static_cast<size_t>(st.grainWrite)] = dryL;
            st.grainR[static_cast<size_t>(st.grainWrite)] = dryR;
            if (++st.grainWrite >= st.grainSize) st.grainWrite = 0;
        }

        // Fast bypass for stateless / non-tail FX when fully gated off and idle
        if (!wantActive && st.wetEnv <= 1.0e-5f && st.swapFade >= 0.999f
            && (t == Off || t == TransientPunch || t == FormantCarve || (t == AcidChorus && st.contentHold <= 0)))
        {
            st.dcOutL = st.dcOutR = st.dcPrevL = st.dcPrevR = 0.0f;
            return;
        }

        const float safeBpm = std::clamp(bpm, 40.0f, 240.0f);
        const double beatSec = 60.0 / static_cast<double>(safeBpm);
        lastBeatSec = beatSec;

        float fxL = dryL, fxR = dryR;

        if (t == BeatRepeat)
        {
            // Keep rendering during the 5 ms release fade (wetEnv > 0) so release crossfades cleanly to dry!
            const bool running = wantActive || (st.repeatActive && st.wetEnv > 0.0f);
            if (running)
            {
                const int maxXfade = std::max(8, static_cast<int>(0.002 * sampleRate));
                if (!st.repeatActive)
                {
                    const double divBeats = (st.smParam >= 0.5f) ? 0.125 : 0.25;
                    st.lockedSliceLen = std::clamp(static_cast<int>(std::lround(beatSec * divBeats * sampleRate)),
                                                   64, std::max(64, st.grainSize - maxXfade - 2));
                    st.repeatCapturePos = 0;
                    st.repeatPlayPos = 0;
                    st.repeatActive = true;
                }
                const int sliceLen = std::clamp(st.lockedSliceLen, 64, std::max(64, st.grainSize - maxXfade - 2));
                const int xfade = std::min(sliceLen / 4, maxXfade);
                const int capLen = sliceLen + xfade;
                // Capture sliceLen + xfade samples so wrapping [sliceLen..sliceLen+xfade-1] onto [0..xfade-1]
                // yields an exact BPM-locked loop period of sliceLen samples (zero -2 ms/repeat drift!).
                if (st.repeatCapturePos < capLen)
                {
                    const int cp = st.repeatCapturePos;
                    st.grainL[static_cast<size_t>(cp)] = dryL;
                    st.grainR[static_cast<size_t>(cp)] = dryR;
                    ++st.repeatCapturePos;
                    if (cp >= sliceLen)
                    {
                        const int k = cp - sliceLen;
                        const float g = 0.5f - 0.5f * std::cos(Dsp::PI_F * static_cast<float>(k + 1) / static_cast<float>(xfade));
                        fxL = dryL * (1.0f - g) + st.grainL[static_cast<size_t>(k)] * g;
                        fxR = dryR * (1.0f - g) + st.grainR[static_cast<size_t>(k)] * g;
                    }
                    else
                    {
                        fxL = dryL;
                        fxR = dryR;
                    }
                    if (st.repeatCapturePos == capLen)
                        st.repeatPlayPos = xfade;
                }
                else
                {
                    const int idx = st.repeatPlayPos;
                    if (idx >= sliceLen)
                    {
                        const int k = idx - sliceLen;
                        const float g = 0.5f - 0.5f * std::cos(Dsp::PI_F * static_cast<float>(k + 1) / static_cast<float>(xfade));
                        fxL = st.grainL[static_cast<size_t>(idx)] * (1.0f - g) + st.grainL[static_cast<size_t>(k)] * g;
                        fxR = st.grainR[static_cast<size_t>(idx)] * (1.0f - g) + st.grainR[static_cast<size_t>(k)] * g;
                    }
                    else
                    {
                        fxL = st.grainL[static_cast<size_t>(idx)];
                        fxR = st.grainR[static_cast<size_t>(idx)];
                    }
                    ++st.repeatPlayPos;
                    if (st.repeatPlayPos >= capLen)
                        st.repeatPlayPos = xfade;
                }
            }
            if (!wantActive && st.wetEnv <= 0.0f)
            {
                st.repeatActive = false;
            }
        }
        else if (t == TapeStop)
        {
            // Keep rendering during the 5 ms release ramp so releasing TapeStop never clicks back to dry!
            const bool running = wantActive || (st.tapeActive && st.wetEnv > 0.0f);
            if (running)
            {
                if (!st.tapeActive)
                {
                    st.tapeSpeed = 1.0;
                    // Start 4 samples behind write head (which was just incremented above) so i0..i3
                    // in 4-pt Hermite always stay strictly inside freshly written audio.
                    st.tapeReadPos = static_cast<double>((st.grainWrite - 4 + st.grainSize) % st.grainSize);
                    st.tapeActive = true;
                }
                const double stopSec = 0.08 + static_cast<double>(st.smParam) * 0.22; // 80..300 ms brake
                const double decel = 1.0 / std::max(1.0, stopSec * sampleRate);
                st.tapeSpeed = std::max(0.0, st.tapeSpeed - decel);
                st.tapeReadPos += st.tapeSpeed;
                while (st.tapeReadPos >= static_cast<double>(st.grainSize)) st.tapeReadPos -= static_cast<double>(st.grainSize);
                const float g = static_cast<float>(std::min(1.0, st.tapeSpeed * 8.0)); // fade to 0 at stall
                fxL = readHermiteAbs(st.grainL, st.grainSize, st.tapeReadPos) * g;
                fxR = readHermiteAbs(st.grainR, st.grainSize, st.tapeReadPos) * g;
            }
            if (!wantActive && st.wetEnv <= 0.0f)
            {
                st.tapeActive = false;
                st.tapeSpeed = 1.0;
            }
        }
        else if (t == DubThrow)
        {
            // Parallel one-shot 3/16 (dotted eighth = 0.75 beats) dub delay: dry stays untouched, echoes ring freely!
            const float targetDel = std::clamp(static_cast<float>(beatSec * 0.75 * sampleRate),
                                               8.0f, static_cast<float>(st.dubSize - 4));
            if (st.smDubDelay < 0.0f) st.smDubDelay = targetDel;
            else st.smDubDelay += delSmoothAlpha * (targetDel - st.smDubDelay);
            const float dL = readHermiteRel(st.dubL, st.dubWrite, st.dubSize, st.smDubDelay);
            const float dR = readHermiteRel(st.dubR, st.dubWrite, st.dubSize, st.smDubDelay);
            const float fb = 0.45f + st.smParam * 0.35f; // 0.45..0.80 musical dub decay
            const float send = st.wetEnv * st.swapFade;
            const float inL = dryL * send + dR * fb * 0.92f; // subtle ping-pong stereo spread
            const float inR = dryR * send + dL * fb * 0.92f;
            st.dubHpL = hp280Alpha * (st.dubHpL + inL - st.dubHpPrevL); st.dubHpPrevL = inL;
            st.dubHpR = hp280Alpha * (st.dubHpR + inR - st.dubHpPrevR); st.dubHpPrevR = inR;
            st.dubLpL += lp5500Alpha * (st.dubHpL - st.dubLpL);
            st.dubLpR += lp5500Alpha * (st.dubHpR - st.dubLpR);
            const float wrL = fastTanh(st.dubLpL * 0.85f) * 1.15f;
            const float wrR = fastTanh(st.dubLpR * 0.85f) * 1.15f;
            st.dubL[static_cast<size_t>(st.dubWrite)] = wrL;
            st.dubR[static_cast<size_t>(st.dubWrite)] = wrR;
            if (++st.dubWrite >= st.dubSize) st.dubWrite = 0;

            const float wrPk = std::max(std::abs(wrL), std::abs(wrR));
            if (wrPk > 1.0e-4f)
                st.contentHold = static_cast<int>(st.smDubDelay) + 16;
            else if (st.contentHold > 0)
                --st.contentHold;

            const float outPk = std::max(std::abs(dL), std::abs(dR));
            st.tailPeak = (outPk > st.tailPeak) ? outPk : (st.tailPeak * tailDecay);
            // Parallel return: dry + wet echo (independent of st.wetEnv so tail rings freely!)
            L = dryL + dL * st.smMix * st.swapFade * 0.78f;
            R = dryR + dR * st.smMix * st.swapFade * 0.78f;
            return;
        }
        else if (t == TransientPunch)
        {
            const float mag = std::max(std::abs(dryL), std::abs(dryR));
            st.fastEnv += ((mag > st.fastEnv) ? fastEnvAtk : fastEnvRel) * (mag - st.fastEnv);
            st.slowEnv += ((mag > st.slowEnv) ? slowEnvAtk : slowEnvRel) * (mag - st.slowEnv);
            const float diff = std::max(0.0f, st.fastEnv - st.slowEnv);
            const float boost = 1.0f + std::min(1.6f, diff * (2.5f + st.smParam * 4.5f));
            fxL = fastTanhAdaa(static_cast<double>(dryL * boost), st.adaaU1L, st.adaaF1L);
            fxR = fastTanhAdaa(static_cast<double>(dryR * boost), st.adaaU1R, st.adaaF1R);
        }
        else if (t == CombResonator)
        {
            // Acid-scale tuned metallic comb resonator (C3=130.8 Hz .. C5=523.2 Hz)
            const int scaleIdx = std::clamp(acidScaleIdx, 0, 3);
            if (std::abs(param - st.cachedCombParam) > 1.0e-4f || scaleIdx != st.cachedCombScale)
            {
                st.cachedCombParam = param;
                st.cachedCombScale = scaleIdx;
                static constexpr float kScaleSemis[4] = { 0.0f, 3.0f, 7.0f, 6.0f };
                const float rootSemi = kScaleSemis[scaleIdx] + std::round(param * 12.0f);
                const float freq = 130.8128f * std::pow(2.0f, rootSemi / 12.0f);
                st.targetCombDelay = std::clamp(static_cast<float>(sampleRate / static_cast<double>(freq)),
                                                8.0f, static_cast<float>(st.grainSize - 4));
            }
            if (st.smCombDelay < 0.0f) st.smCombDelay = st.targetCombDelay;
            else st.smCombDelay += paramSmoothAlpha * (st.targetCombDelay - st.smCombDelay);
            const float cL = readHermiteRel(st.grainL, st.grainWrite, st.grainSize, st.smCombDelay);
            const float cR = readHermiteRel(st.grainR, st.grainWrite, st.grainSize, st.smCombDelay * 1.004f);
            st.combDampL += combDampAlpha * (cL - st.combDampL);
            st.combDampR += combDampAlpha * (cR - st.combDampR);
            // 120 Hz HPF inside feedback loop eliminates DC buildup (+13.6 dB DC loop gain)
            st.dubHpL = hp120Alpha * (st.dubHpL + st.combDampL - st.dubHpPrevL); st.dubHpPrevL = st.combDampL;
            st.dubHpR = hp120Alpha * (st.dubHpR + st.combDampR - st.dubHpPrevR); st.dubHpPrevR = st.combDampR;
            const float fb = 0.72f + st.smParam * 0.16f;
            const float wrL = fastTanh((dryL * st.wetEnv + st.dubHpL * fb) * 0.9f);
            const float wrR = fastTanh((dryR * st.wetEnv + st.dubHpR * fb) * 0.9f);
            st.grainL[static_cast<size_t>(st.grainWrite)] = wrL;
            st.grainR[static_cast<size_t>(st.grainWrite)] = wrR;
            if (++st.grainWrite >= st.grainSize) st.grainWrite = 0;

            if (std::max(std::abs(wrL), std::abs(wrR)) > 1.0e-4f)
                st.contentHold = static_cast<int>(st.smCombDelay) + 16;
            else if (st.contentHold > 0)
                --st.contentHold;
            const float pk = std::max(std::abs(cL), std::abs(cR));
            st.tailPeak = (pk > st.tailPeak) ? pk : (st.tailPeak * tailDecay);
            st.dcOutL = (cL - st.dcPrevL) + dcAlpha * st.dcOutL; st.dcPrevL = cL;
            st.dcOutR = (cR - st.dcPrevR) + dcAlpha * st.dcOutR; st.dcPrevR = cR;
            L = dryL + st.dcOutL * st.smMix * st.swapFade * 0.65f;
            R = dryR + st.dcOutR * st.smMix * st.swapFade * 0.65f;
            return;
        }
        else if (t == AcidChorus)
        {
            const float rateHz = 0.25f + st.smParam * 1.4f;
            st.chorusPhase += rateHz / static_cast<float>(sampleRate);
            if (st.chorusPhase >= 1.0f) st.chorusPhase -= 1.0f;
            const float lfoL = 0.5f + 0.5f * fastSin(st.chorusPhase * Dsp::TWO_PI_F);
            const float lfoR = 0.5f + 0.5f * fastSin((st.chorusPhase + 0.25f) * Dsp::TWO_PI_F);
            const float dL = static_cast<float>((0.004 + 0.008 * static_cast<double>(lfoL)) * sampleRate);
            const float dR = static_cast<float>((0.004 + 0.008 * static_cast<double>(lfoR)) * sampleRate);
            const float wrL = dryL * st.chorusWriteEnv;
            const float wrR = dryR * st.chorusWriteEnv;
            st.grainL[static_cast<size_t>(st.grainWrite)] = wrL;
            st.grainR[static_cast<size_t>(st.grainWrite)] = wrR;
            if (st.chorusWriteEnv < 1.0f)
                st.chorusWriteEnv = std::min(1.0f, st.chorusWriteEnv + rampStep);
            const float wL = readHermiteRel(st.grainL, st.grainWrite, st.grainSize, dL);
            const float wR = readHermiteRel(st.grainR, st.grainWrite, st.grainSize, dR);
            if (++st.grainWrite >= st.grainSize) st.grainWrite = 0;
            if (std::max(std::abs(wrL), std::abs(wrR)) > 1.0e-4f)
                st.contentHold = static_cast<int>(0.015 * sampleRate) + 8;
            else if (st.contentHold > 0)
                --st.contentHold;
            // Mono-safe positive summing (no phase inversion)
            fxL = dryL * 0.68f + wL * 0.68f;
            fxR = dryR * 0.68f + wR * 0.68f;
        }
        else if (t == FormantCarve)
        {
            if (std::abs(st.smParam - st.cachedFormantParam) > 1.0e-5f)
            {
                st.cachedFormantParam = st.smParam;
                const float fc = std::clamp(500.0f * std::pow(7.0f, st.smParam), 200.0f, static_cast<float>(sampleRate) * 0.42f);
                const float g  = std::tan(Dsp::PI_F * fc / static_cast<float>(sampleRate));
                const float k  = 0.45f; // musical resonant formant peak
                st.svfA1 = 1.0f / (1.0f + g * (g + k));
                st.svfA2 = g * st.svfA1;
                st.svfA3 = g * st.svfA2;
            }
            auto runBp = [&](float x, Svf& s) noexcept -> float {
                const float v3 = x - s.ic2;
                const float v1 = st.svfA1 * s.ic1 + st.svfA2 * v3;
                const float v2 = s.ic2 + st.svfA2 * s.ic1 + st.svfA3 * v3;
                s.ic1 = 2.0f * v1 - s.ic1;
                s.ic2 = 2.0f * v2 - s.ic2;
                return v1;
            };
            const float bpL = runBp(dryL, st.svfL);
            const float bpR = runBp(dryR, st.svfR);
            fxL = fastTanhAdaa(static_cast<double>(bpL) * 1.6, st.adaaU1L, st.adaaF1L);
            fxR = fastTanhAdaa(static_cast<double>(bpR) * 1.6, st.adaaU1R, st.adaaF1R);
        }

        // DC-block processed path cleanly
        st.dcOutL = (fxL - st.dcPrevL) + dcAlpha * st.dcOutL; st.dcPrevL = fxL;
        st.dcOutR = (fxR - st.dcPrevR) + dcAlpha * st.dcOutR; st.dcPrevR = fxR;
        // BeatRepeat and TapeStop replace the signal 100% wet while active (no dry bleed underneath!)
        const float effWetAmt = (t == BeatRepeat || t == TapeStop) ? 1.0f : st.smMix;
        const float effMix = st.wetEnv * st.swapFade * effWetAmt;
        L = dryL + effMix * (st.dcOutL - dryL);
        R = dryR + effMix * (st.dcOutR - dryR);
    }

private:
    struct Svf { float ic1 = 0.0f, ic2 = 0.0f; };

    struct SlotState
    {
        std::vector<float> dubL, dubR;
        std::vector<float> grainL, grainR;
        int   dubSize = 64, dubWrite = 0;
        int   grainSize = 64, grainWrite = 0;
        float smDubDelay = 8000.0f;
        float smCombDelay = 168.0f, targetCombDelay = 168.0f;
        float cachedCombParam = -1.0f;
        int   cachedCombScale = -1;
        float cachedFormantParam = -1.0f;
        float svfA1 = 0.0f, svfA2 = 0.0f, svfA3 = 0.0f;
        float smMix = 0.85f, smParam = 0.50f;
        float dubHpL = 0.0f, dubHpPrevL = 0.0f, dubHpR = 0.0f, dubHpPrevR = 0.0f;
        float dubLpL = 0.0f, dubLpR = 0.0f;
        float combDampL = 0.0f, combDampR = 0.0f;
        float dcPrevL = 0.0f, dcOutL = 0.0f, dcPrevR = 0.0f, dcOutR = 0.0f;
        Svf   svfL {}, svfR {};
        double adaaU1L = 0.0, adaaU1R = 0.0;
        double adaaF1L = fastTanhIntegral(0.0), adaaF1R = fastTanhIntegral(0.0);
        float fastEnv = 0.0f, slowEnv = 0.0f;
        int   lockedSliceLen = 256;
        int   repeatCapturePos = 0, repeatPlayPos = 0;
        bool  repeatActive = false;
        double tapeSpeed = 1.0, tapeReadPos = 0.0;
        bool  tapeActive = false;
        float chorusPhase = 0.0f;
        float chorusWriteEnv = 0.0f;
        int   oneShotRemSamples = 0;
        float wetEnv = 0.0f;
        float swapFade = 1.0f;
        int   activeType = Off;
        float tailPeak = 0.0f;
        int   contentHold = 0;
    };

    static void clearSlotDspState(SlotState& st) noexcept
    {
        std::fill(st.dubL.begin(), st.dubL.end(), 0.0f);
        std::fill(st.dubR.begin(), st.dubR.end(), 0.0f);
        std::fill(st.grainL.begin(), st.grainL.end(), 0.0f);
        std::fill(st.grainR.begin(), st.grainR.end(), 0.0f);
        st.dubWrite = st.grainWrite = 0;
        st.dubHpL = st.dubHpPrevL = st.dubHpR = st.dubHpPrevR = 0.0f;
        st.dubLpL = st.dubLpR = 0.0f;
        st.combDampL = st.combDampR = 0.0f;
        st.dcPrevL = st.dcOutL = st.dcPrevR = st.dcOutR = 0.0f;
        st.svfL = {}; st.svfR = {};
        st.adaaU1L = st.adaaU1R = 0.0;
        st.adaaF1L = st.adaaF1R = fastTanhIntegral(0.0);
        st.fastEnv = st.slowEnv = 0.0f;
        st.repeatCapturePos = st.repeatPlayPos = 0;
        st.repeatActive = false;
        st.tapeSpeed = 1.0;
        st.tapeReadPos = 0.0;
        st.tapeActive = false;
        st.chorusPhase = 0.0f;
        st.chorusWriteEnv = 0.0f;
        st.tailPeak = 0.0f;
        st.contentHold = 0;
    }

    static float readHermiteRel(const std::vector<float>& buf, int wPos, int sz, float del) noexcept
    {
        const int di = static_cast<int>(del);
        const float f = del - static_cast<float>(di);
        int i1 = wPos - di; if (i1 < 0) i1 += sz;
        int i0 = i1 + 1;    if (i0 >= sz) i0 -= sz;
        int i2 = i1 - 1;    if (i2 < 0) i2 += sz;
        int i3 = i2 - 1;    if (i3 < 0) i3 += sz;
        const float y0 = buf[static_cast<size_t>(i0)];
        const float y1 = buf[static_cast<size_t>(i1)];
        const float y2 = buf[static_cast<size_t>(i2)];
        const float y3 = buf[static_cast<size_t>(i3)];
        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + c0;
    }

    static float readHermiteAbs(const std::vector<float>& buf, int sz, double pos) noexcept
    {
        const double fl = std::floor(pos);
        int i1 = static_cast<int>(fl) % sz;
        if (i1 < 0) i1 += sz;
        const float f = static_cast<float>(pos - fl);
        const int i0 = (i1 - 1 + sz) % sz;
        const int i2 = (i1 + 1) % sz;
        const int i3 = (i1 + 2) % sz;
        const float y0 = buf[static_cast<size_t>(i0)];
        const float y1 = buf[static_cast<size_t>(i1)];
        const float y2 = buf[static_cast<size_t>(i2)];
        const float y3 = buf[static_cast<size_t>(i3)];
        const float c0 = y1;
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + c0;
    }

    double sampleRate = 44100.0;
    double lastBeatSec = 0.461538; // 130 BPM fallback until first block
    float  rampStep   = 1.0f / 220.0f;
    float  paramSmoothAlpha = 0.0045f;
    float  delSmoothAlpha   = 0.0011f;
    float  dcAlpha    = 0.997f;
    float  hp120Alpha = 0.983f;
    float  hp280Alpha = 0.96f;
    float  lp5500Alpha = 0.50f;
    float  combDampAlpha = 0.65f;
    float  fastEnvAtk = 0.02f, fastEnvRel = 0.001f;
    float  slowEnvAtk = 0.0015f, slowEnvRel = 0.0003f;
    float  tailDecay = 0.999f;

    std::array<SlotState, NUM_SLOTS> states {};
};
