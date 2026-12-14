#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <vector>
#include "DspConstants.h"
#include "../core/HalfBand2x.h"

// SOTA synthesized kick for Acid / Free Tekno / Hard Techno.
// - Dual-stage pitch drop + tonal knock + beater + HP click (deterministic seed rotation)
// - Split-band 2x oversampled Dual-Stage Drive (@ 85 Hz: clean sub < 85 Hz, Valve A tube + Valve B punch clipper > 85 Hz)
// - Phase-locked sub-octave oscillator with 34 Hz floor
// - Optional Berghain/Tekno RUMBLE (dark comb network + rhythmic tap + 190 Hz LP + kick-ducked sidechain)
// - DC control, 1.8 ms retrigger de-click, and final soft ceiling.
class KickVoice
{
public:
    struct Params
    {
        float tune     = 60.0f;   // Hz — fundamental frequency (40–120)
        float decay    = 0.45f;   // sec — overall decay (0.05–0.80)
        float punch    = 0.40f;   // 0–1 — click transient intensity
        float pitchEnv = 0.80f;   // 0–1 — pitch sweep depth
        float drive    = 0.30f;   // 0–1 — split-band dual-stage body distortion
        float sub      = 0.50f;   // 0–1 — phase-locked sub-octave mix
        float rumble   = 0.00f;   // 0–1 — Berghain/Tekno kick-ducked dark sub rumble
    };

    void prepare(double sr)
    {
        sampleRate = std::max(8000.0, sr);
        noiseGen.setSampleRate(sampleRate);
        phase = 0.0;
        subPhase = 0.0;
        knockPhase = 0.0;
        samplesRemaining = 0;
        hitCounter = 0;
        pitchDecayCoeff = static_cast<float>(std::exp(-1.0 / (0.030 * sampleRate)));
        const auto clickHpV = voicedOnePoleHp(3600.0, sampleRate);
        clickHpAlpha = clickHpV.alpha;
        clickHpGain  = clickHpV.gain;
        clickLpAlpha = voicedOnePoleLp(16000.0, sampleRate);
        clickLpState = 0.0f;
        outLpAlpha = voicedOnePoleLp(14500.0, sampleRate);
        outLpState = 0.0f;
        subLpState = 0.0f;
        // Split-band crossover @ 85 Hz running at 2x oversampled rate
        splitLpAlpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 85.0 / (2.0 * sampleRate)));
        splitLpState = 0.0f;
        dec2x.reset();
        driveSmoothAlpha = 1.0f - static_cast<float>(std::exp(-1.0 / (0.005 * sampleRate)));
        smDrive = params.drive;
        smRumble = params.rumble;
        ceilAdaaU1 = 0.0;
        ceilAdaaF1 = fastTanhIntegral(0.0);
        // DC blocker — removes asymmetry from drive saturation
        dcBlockerAlpha = static_cast<float>(std::exp(-Dsp::TWO_PI * 20.0 / sampleRate));
        dcInPrev = dcOut = 0.0f;
        declickCoeff = static_cast<float>(std::exp(-1.0 / (0.0018 * sampleRate))); // 1.8 ms retrigger de-click
        declickTail = lastOut = 0.0f;
        beaterPhase = 0.0;
        beaterEnv = 0.0f;
        knockEnv = 0.0f;
        subFade = 1.0f;

        // Berghain/Tekno RUMBLE network (pre-allocated here, zero RT allocs in tick())
        static constexpr double kRumbleMs[NUM_RUMBLE_TAPS] = { 19.1, 29.3, 43.7, 91.0 };
        for (size_t t = 0; t < NUM_RUMBLE_TAPS; ++t)
        {
            const int len = std::max(8, static_cast<int>(std::round(kRumbleMs[t] * 0.001 * sampleRate)));
            rumbleBuf[t].assign(static_cast<size_t>(len), 0.0f);
            rumblePos[t] = 0;
        }
        rumbleLpAlpha  = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * 190.0 / sampleRate));
        rumbleHpAlpha  = static_cast<float>(std::exp(-Dsp::TWO_PI * 34.0 / sampleRate));
        rumbleDuckRel  = 1.0f - static_cast<float>(std::exp(-1.0 / (0.105 * sampleRate))); // 105 ms swell between kicks
        rumbleEnergyDecay = static_cast<float>(std::exp(-1.0 / (0.0227 * sampleRate)));   // SR-invariant 22.7 ms tracker
        rumbleLp1 = rumbleLp2 = rumbleHpState = rumbleHpPrev = 0.0f;
        rumbleDuck = 1.0f;
        rumbleEnergy = 0.0f;
    }

    // Zero-allocation RT-safe panic reset (does not call std::vector::assign on audio thread)
    void reset() noexcept
    {
        samplesRemaining = 0;
        declickTail = lastOut = 0.0f;
        phase = subPhase = beaterPhase = knockPhase = 0.0;
        bodyEnv = subEnv = clickEnv = beaterEnv = knockEnv = pitchEnvState = 0.0f;
        subLpState = clickHpState = clickLpState = splitLpState = outLpState = 0.0f;
        dcInPrev = dcOut = 0.0f;
        dec2x.reset();
        ceilAdaaU1 = 0.0;
        ceilAdaaF1 = fastTanhIntegral(0.0);
        for (size_t t = 0; t < NUM_RUMBLE_TAPS; ++t)
        {
            std::fill(rumbleBuf[t].begin(), rumbleBuf[t].end(), 0.0f);
            rumblePos[t] = 0;
        }
        rumbleLp1 = rumbleLp2 = rumbleHpState = rumbleHpPrev = 0.0f;
        rumbleDuck = 1.0f;
        rumbleEnergy = 0.0f;
        smDrive = params.drive;
        smRumble = params.rumble;
    }

    void setParams(const Params& p)
    {
        params.tune     = std::clamp(p.tune, 35.0f, 130.0f);
        params.decay    = std::clamp(p.decay, 0.05f, 0.95f);
        params.punch    = std::clamp(p.punch, 0.0f, 1.0f);
        params.pitchEnv = std::clamp(p.pitchEnv, 0.0f, 1.0f);
        params.drive    = std::clamp(p.drive, 0.0f, 1.0f);
        params.sub      = std::clamp(p.sub, 0.0f, 1.0f);
        params.rumble   = std::clamp(p.rumble, 0.0f, 1.0f);
    }

    void trigger(float velocity = 1.0f)
    {
        if (samplesRemaining > 0)
            declickTail = std::clamp(declickTail + lastOut, -1.0f, 1.0f);
        vel = std::clamp(velocity, 0.0f, 1.0f);
        const double extraRumbleSec = (params.rumble > 0.01f) ? (1.10 + params.rumble * 1.15) : 0.0;
        durationSamples  = static_cast<int>(sampleRate * (params.decay * 3.25 + extraRumbleSec));
        samplesRemaining = durationSamples;
        endFadeSamples   = std::max(1, std::min(durationSamples, static_cast<int>(VOICE_END_FADE_SEC * sampleRate)));
        phase            = 0.0;
        subPhase         = 0.0;
        beaterPhase      = 0.0;
        knockPhase       = 0.0;
        splitLpState     = 0.0f;
        dec2x.reset();
        smDrive          = params.drive;
        smRumble         = params.rumble;
        ceilAdaaU1       = 0.0;
        ceilAdaaF1       = fastTanhIntegral(0.0);
        clickLpState     = 0.0f;
        pitchEnvState    = 1.0f;
        // K2: deterministic per-hit click seed rotation (reproducible across loads, zero mechanical repetition)
        ++hitCounter;
        noiseGen.reset(12345u ^ (hitCounter * 0x9E3779B9u));

        // K3: fast sidechain duck on rumble at kick onset so rumble swells cleanly between beats
        rumbleDuck = 0.06f;

        // Two-stage amp envelope: fast body decay + slow sub tail.
        bodyEnv  = 1.0f;
        subEnv   = 1.0f;
        bodyDecayCoeff = static_cast<float>(std::exp(-1.0 / (params.decay * 0.30 * sampleRate)));
        subDecayCoeff  = static_cast<float>(std::exp(-1.0 / (params.decay * 1.35 * sampleRate)));
        punchBodyEnv = 1.0f;
        punchBodyCoeff = static_cast<float>(std::exp(-1.0 / (0.026 * sampleRate)));
        knockEnv = 1.0f;
        knockCoeff = static_cast<float>(std::exp(-1.0 / ((0.018 + params.decay * 0.030) * sampleRate)));
        subFade = 0.0f;
        subFadeInc = 1.0f / static_cast<float>(std::max(1.0, sampleRate * 0.012));
        subLpState = 0.0f;
        subLpAlpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * (170.0 + params.tune * 2.0) / sampleRate));

        // Click transient and short tonal beater layer.
        clickEnv   = 1.0f;
        clickCoeff = static_cast<float>(std::exp(-1.0 / ((0.0014 + 0.0012 * params.punch) * sampleRate)));
        clickHpState = 0.0f;
        beaterEnv = 1.0f;
        beaterCoeff = static_cast<float>(std::exp(-1.0 / ((0.0045 + 0.0065 * params.punch) * sampleRate)));

        // Anti-click attack ramp (~0.3ms)
        attackSamples = static_cast<int>(sampleRate * 0.0003);
        attackCounter = 0;

        // Pitch sweep: fast knock + slower body movement.
        pitchEnvSlow = 1.0f;
        const double fastPitchMs = 0.010 + (1.0 - params.pitchEnv) * 0.016;
        pitchDecayCoeff = static_cast<float>(std::exp(-1.0 / (fastPitchMs * sampleRate)));
        pitchSlowCoeff = static_cast<float>(std::exp(-1.0 / ((0.060 + params.decay * 0.045) * sampleRate)));
    }

    bool isActive() const { return samplesRemaining > 0; }

    float tick()
    {
        if (samplesRemaining <= 0) return 0.0f;
        --samplesRemaining;

        // ── Two-stage amplitude envelope ──
        bodyEnv *= bodyDecayCoeff;
        subEnv  *= subDecayCoeff;
        punchBodyEnv *= punchBodyCoeff;
        knockEnv *= knockCoeff;

        // ── Pitch envelope: fast + slow blend for realistic kick sweep ──
        pitchEnvState *= pitchDecayCoeff;
        pitchEnvSlow  *= pitchSlowCoeff;

        const float pitchSweep = pitchEnvState * 0.7f + pitchEnvSlow * 0.3f;
        const float extraPitch = params.tune * params.pitchEnv * (3.0f + params.pitchEnv * 3.6f);
        // 808 "sigh": the pitch also follows the body level, +8% (about 1.3 semitones) at full
        // level relaxing to the set tune as the hit decays, like the level-dependent pitch drop of
        // an analog bass drum (Plaits analog_bass_drum models it as self-FM). The sub follows it
        // (subFreq below).
        const double freq = static_cast<double>(std::clamp(params.tune + extraPitch * pitchSweep,
                                                           25.0f, 1300.0f))
                          * (1.0 + 0.08 * static_cast<double>(bodyEnv));

        // ── Main body oscillator (2x oversampled with K1 Split-Band Dual-Stage Drive @ 85 Hz) ──
        smDrive += driveSmoothAlpha * (params.drive - smDrive);
        const float drv = smDrive;
        const double phaseInc = (Dsp::TWO_PI * freq) / sampleRate;
        const float punchScale = 1.0f + punchBodyEnv * params.punch * 4.60f;
        const float h2Gain = (0.035f + drv * 0.075f) * bodyEnv;
        const float h3Gain = drv * 0.115f * bodyEnv;
        knockPhase += (Dsp::TWO_PI * (115.0 + params.tune * 1.25 + params.pitchEnv * 85.0)) / sampleRate;
        if (knockPhase >= Dsp::TWO_PI) knockPhase -= Dsp::TWO_PI;
        const float knockAmt = (0.08f + params.punch * 0.16f + params.pitchEnv * 0.06f) * (1.0f - params.sub * 0.18f);
        const float knockSample = fastSinD(knockPhase) * knockEnv * knockAmt;

        // Smooth C1 engage blend over drive in [0, 0.12] prevents the +4.3 dB mid cliff over 0.00 -> 0.02
        // while keeping all 12 factory presets (lowest KICK_DRIVE = 0.15) 100% bit-identical.
        const float driveBlend = std::clamp(drv / 0.12f, 0.0f, 1.0f);

        auto evalBody = [&](double ph) -> float
        {
            float b = fastSinD(ph);
            double h2 = ph * 2.0;
            if (h2 >= Dsp::TWO_PI) h2 -= Dsp::TWO_PI;
            b += fastSinD(h2) * h2Gain;
            double h3 = ph * 3.0;
            while (h3 >= Dsp::TWO_PI) h3 -= Dsp::TWO_PI;
            b += fastSinD(h3) * h3Gain;
            b = b * punchScale + knockSample;

            // Split-band crossover @ 85 Hz: keep sub fundamental monolithic while driving mid/punch!
            splitLpState += splitLpAlpha * (b - splitLpState);
            if (driveBlend > 0.0f)
            {
                const float lo = splitLpState;
                const float hi = b - lo;

                // Clean-warm sub (< 85 Hz) — preserves sound-system weight even at DRIVE = 1.0
                const float loClean = fastTanh(lo * (1.0f + drv * 0.45f));

                // Valve A: C1-smooth asymmetric tube saturation on mid/punch (> 85 Hz)
                const float valveAIn = hi + hi * hi * (0.12f * drv);
                float valveA = fastTanh(valveAIn * (1.0f + drv * 11.0f));
                valveA *= (1.0f - drv * 0.05f * (1.0f + fastTanh(valveA * 3.0f)));

                // Valve B: rational hard-shoulder punch clipper (hard techno / tekno bite)
                const float vBIn = valveA * (1.0f + drv * 2.8f);
                const float valveB = vBIn / (1.0f + std::abs(vBIn) * (0.45f + drv * 0.35f));
                const float bite = fastTanh((valveB - hi) * (1.8f + drv * 4.2f));

                const float hiOut = hi * (1.0f - drv * 0.55f)
                                  + valveA * (0.28f + drv * 0.36f)
                                  + valveB * (drv * 0.42f)
                                  + bite   * (drv * 0.28f);

                const float driven = (loClean + hiOut) * (0.90f / (0.74f + drv * 0.24f));
                b = b + driveBlend * (driven - b);
            }
            return b;
        };

        phase += phaseInc * 0.5;
        if (phase >= Dsp::TWO_PI) phase -= Dsp::TWO_PI;
        const float bodyMid = evalBody(phase);

        phase += phaseInc * 0.5;
        if (phase >= Dsp::TWO_PI) phase -= Dsp::TWO_PI;
        const float bodyEnd = evalBody(phase);

        // True 4-coef HIIR 2x polyphase half-band IIR decimation (-53 to -74 dB stopband)
        float body = dec2x.downsample(bodyMid, bodyEnd) * bodyEnv;

        // ── K2: Phase-locked sub oscillator (half-rate locked to body sweep, 34 Hz floor) ──
        subFade = std::min(1.0f, subFade + subFadeInc);
        const double subFreq = std::max(34.0, freq * 0.5);
        subPhase += (Dsp::TWO_PI * subFreq) / sampleRate;
        if (subPhase >= Dsp::TWO_PI) subPhase -= Dsp::TWO_PI;
        const float subRaw = fastSinD(subPhase) * subEnv * params.sub * subFade;
        subLpState += subLpAlpha * (subRaw - subLpState);
        float subOsc = subLpState;

        // Velocity → attack snap (vel=1 unchanged; soft hits lose the beater click)
        const float velAttack = 0.6f + 0.4f * vel;

        // ── Click transient — band-limited HP noise + tonal beater for speaker translation ──
        float click = 0.0f;
        if (clickEnv > 0.0001f)
        {
            float raw = noiseGen.tick() * clickEnv;
            clickHpState += clickHpAlpha * (raw - clickHpState);
            const float hp = (raw - clickHpState) * clickHpGain;
            clickLpState += clickLpAlpha * (hp - clickLpState);
            click = clickLpState * params.punch * 1.5f * velAttack;
            clickEnv *= clickCoeff;
        }

        float beater = 0.0f;
        if (beaterEnv > 0.0001f)
        {
            const double beaterFreq = 820.0 + 1350.0 * params.punch + 430.0 * params.pitchEnv + 320.0 * params.drive;
            beaterPhase += (Dsp::TWO_PI * beaterFreq) / sampleRate;
            if (beaterPhase >= Dsp::TWO_PI) beaterPhase -= Dsp::TWO_PI;
            double beaterOvertonePhase = beaterPhase * 2.0;
            if (beaterOvertonePhase >= Dsp::TWO_PI) beaterOvertonePhase -= Dsp::TWO_PI;
            beater = (fastSinD(beaterPhase) * beaterEnv * params.punch * (0.10f + params.drive * 0.12f)
                   +  fastSinD(beaterOvertonePhase) * beaterEnv * params.punch * params.drive * 0.055f) * velAttack;
            beaterEnv *= beaterCoeff;
        }

        // ── Core dry kick mix ──
        const float velBody = 0.55f + 0.45f * vel;
        float out = (body * 0.52f + subOsc * 0.41f) * velBody + click * 0.17f + beater * 0.24f;

        // ── K3: Berghain / Tekno RUMBLE (dark comb network + 190 Hz LP + kick-ducked sidechain) ──
        if (params.rumble > 0.001f || rumbleEnergy > 1.0e-5f)
        {
            rumbleDuck += rumbleDuckRel * (1.0f - rumbleDuck);
            const float feed = (body * 0.55f + subOsc * 0.45f) * velBody * params.rumble;
            const float fb = 0.48f + params.rumble * 0.26f;
            float sum = 0.0f;
            for (size_t t = 0; t < NUM_RUMBLE_TAPS; ++t)
            {
                auto& buf = rumbleBuf[t];
                const int sz = static_cast<int>(buf.size());
                if (sz <= 0) continue;
                int& p = rumblePos[t];
                const float delayed = buf[static_cast<size_t>(p)];
                const float w = fastTanh(feed + delayed * fb);
                buf[static_cast<size_t>(p)] = std::isfinite(w) ? w : 0.0f;
                if (++p >= sz) p = 0;
                sum += delayed * (t == 3 ? 0.40f : 0.28f);
            }
            // 2-pole dark LP @ 190 Hz + 34 Hz HP sub-floor
            rumbleLp1 += rumbleLpAlpha * (sum - rumbleLp1);
            rumbleLp2 += rumbleLpAlpha * (rumbleLp1 - rumbleLp2);
            rumbleHpState = rumbleHpAlpha * (rumbleHpState + rumbleLp2 - rumbleHpPrev);
            rumbleHpPrev = rumbleLp2;
            smRumble += driveSmoothAlpha * (params.rumble - smRumble);
            const float rOut = fastTanh(rumbleHpState * 1.4f) * rumbleDuck * (0.48f * smRumble);
            rumbleEnergy = rumbleEnergy * rumbleEnergyDecay + std::abs(rumbleLp2) * (1.0f - rumbleEnergyDecay);
            out += rOut;
        }

        // ── DC blocker (removes drive-asymmetry offset) ──
        const float dcIn = out;
        dcOut = (dcIn - dcInPrev) + dcBlockerAlpha * dcOut;
        dcInPrev = dcIn;
        out = dcOut;

        // ── Output LP filter @ 14.5kHz (analog bandwidth) ──
        outLpState += outLpAlpha * (out - outLpState);
        out = outLpState;

        // ── Anti-click ramp ──
        if (attackCounter < attackSamples)
            out *= static_cast<float>(attackCounter++) / static_cast<float>(attackSamples);

        // Soft ceiling with ADAA (suppresses click/beater ceiling aliasing) + 1.8 ms retrigger de-click tail
        const double ceilDrive = static_cast<double>(1.10f + drv * 0.28f);
        float finalOut = fastTanhAdaa(static_cast<double>(out) * ceilDrive, ceilAdaaU1, ceilAdaaF1) * (0.94f - drv * 0.04f);
        if (std::abs(declickTail) > 1.0e-5f)
        {
            finalOut = std::clamp(finalOut + declickTail, -0.98f, 0.98f);
            declickTail *= declickCoeff;
        }
        else
        {
            declickTail = 0.0f;
        }
        finalOut *= voiceEndFade(samplesRemaining, endFadeSamples);
        if (samplesRemaining == 0 && rumbleEnergy > 0.0f)
        {
            for (auto& buf : rumbleBuf) std::fill(buf.begin(), buf.end(), 0.0f);
            rumblePos.fill(0);
            rumbleLp1 = rumbleLp2 = rumbleHpState = rumbleHpPrev = 0.0f;
            rumbleEnergy = 0.0f;
        }
        lastOut = std::isfinite(finalOut) ? finalOut : 0.0f;
        return lastOut;
    }

private:
    static constexpr size_t NUM_RUMBLE_TAPS = 4;
    HalfBand2x dec2x {};
    float      smDrive = 0.30f;
    float      driveSmoothAlpha = 0.0045f;
    double     ceilAdaaU1 = 0.0;
    double     ceilAdaaF1 = fastTanhIntegral(0.0);

    Params   params;
    float    vel              = 1.0f;
    double   sampleRate       = 44100.0;
    int      samplesRemaining = 0;
    int      durationSamples  = 0;
    uint32_t hitCounter       = 0;

    // Oscillator phase
    double  phase            = 0.0;
    double  subPhase         = 0.0;
    double  beaterPhase      = 0.0;
    double  knockPhase       = 0.0;

    // Split-band crossover @ 85 Hz (2x oversampled)
    float   splitLpAlpha     = 0.006f;
    float   splitLpState     = 0.0f;

    // Pitch envelope (dual-stage: fast transient + slow body)
    float   pitchEnvState    = 1.0f;
    float   pitchDecayCoeff  = 0.999f;
    float   pitchEnvSlow     = 1.0f;
    float   pitchSlowCoeff   = 0.9999f;

    // Amplitude envelope (dual-stage: body + sub tail)
    float   bodyEnv          = 0.0f;
    float   bodyDecayCoeff   = 0.999f;
    float   punchBodyEnv     = 0.0f;
    float   punchBodyCoeff   = 0.999f;
    float   knockEnv         = 0.0f;
    float   knockCoeff       = 0.999f;
    float   subEnv           = 0.0f;
    float   subDecayCoeff    = 0.9999f;
    float   subFade          = 1.0f;
    float   subFadeInc       = 1.0f;
    float   subLpState       = 0.0f;
    float   subLpAlpha       = 0.04f;

    // Click transient
    float   clickEnv         = 0.0f;
    float   clickCoeff       = 0.0f;
    float   clickHpState     = 0.0f;
    float   clickHpAlpha     = 0.01f;
    float   clickHpGain      = 1.0f;
    float   clickLpState     = 0.0f;
    float   clickLpAlpha     = 0.8f;
    float   beaterEnv        = 0.0f;
    float   beaterCoeff      = 0.0f;

    // Berghain / Tekno RUMBLE network
    std::array<std::vector<float>, NUM_RUMBLE_TAPS> rumbleBuf {};
    std::array<int, NUM_RUMBLE_TAPS>                rumblePos {};
    float   rumbleLpAlpha    = 0.025f;
    float   rumbleHpAlpha    = 0.995f;
    float   rumbleDuckRel    = 0.0002f;
    float   rumbleLp1        = 0.0f;
    float   rumbleLp2        = 0.0f;
    float   rumbleHpState    = 0.0f;
    float   rumbleHpPrev     = 0.0f;
    float   rumbleDuck       = 1.0f;
    float   rumbleEnergy     = 0.0f;
    float   rumbleEnergyDecay = 0.999f;
    float   smRumble         = 0.0f;

    // Output LP filter (analog bandwidth limit)
    float   outLpState       = 0.0f;
    float   outLpAlpha       = 0.1f;

    // DC blocker (removes asymmetry from `drive` saturation)
    float   dcBlockerAlpha   = 0.997f;
    float   dcInPrev         = 0.0f;
    float   dcOut            = 0.0f;

    NoiseGen noiseGen { 12345 };
    int     attackSamples    = 22;
    int     endFadeSamples   = 1;
    int     attackCounter    = 22;
    float   declickCoeff     = 0.985f;
    float   declickTail      = 0.0f;
    float   lastOut          = 0.0f;
};
