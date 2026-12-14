// Product-level audio quality audit.
//
// Every sound source and effect is rendered through the full OldSchoolBoxProcessor
// (voice -> insert FX -> mixer -> master chain -> limiter) at 44.1 kHz and 96 kHz and
// measured with the same objective metrics:
//   - integrated loudness on the audible band (20 kHz 8th-order low-pass, then ITU-R
//     BS.1770-4 K-weighting, 400 ms blocks, -70 LUFS absolute and -10 LU relative gates)
//   - spectral centroid below 16 kHz (tone)
//   - decay time from the envelope peak (its first point within 1 dB) down to -40 dB
//   - true peak of every factory preset, stock and pushed into the limiter (16x reference)
//   - sample peak, DC offset, finiteness
//
// A professional instrument sounds the same at every host sample rate. The SR gate fails
// when a component's loudness, tone or decay moves between 44.1 kHz and 96 kHz by more
// than the tolerances below. The preset section reports the loudness spread of the 12
// factory presets, rendered as a full mix.
//
// Usage: quality_audit_probe [csv_out]

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "core/FactoryPresets.h"
#include "TruePeakRef.h"
#include "SpectralProbe.h"
#include "voices/KickVoice.h"
#include "voices/SnareVoice.h"
#include "voices/HatsVoice.h"
#include "voices/TomVoice.h"
#include "voices/Perc1Voice.h"
#include "voices/Perc2Voice.h"
#include "voices/BassVoice.h"

#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <string>
#include <vector>

namespace
{
constexpr double kLoudnessTolLu   = 1.0;   // |LUFS(96k) - LUFS(44.1k)|
constexpr double kRatioTol        = 0.10;  // centroid and decay ratio within +-10 %
constexpr double kPeakCeilingDb   = -0.2;  // limiter ceiling is -0.3 dBTP
constexpr double kDcTol           = 1.0e-3;
// Measurement anchor: the first 5 ms envelope point within kAnchorDb of the loudest one. The
// loudest point itself is a coin toss on a plateau (a sustained hit, or a loop of equal hits):
// 'sampler B pad2' peaks at 12 ms at 44.1 kHz and at 26 ms at 96 kHz within 0.01 dB of each
// other, and the spectral segment and the decay start moved with it.
constexpr double kAnchorDb        = 1.0;
constexpr double kPresetMaxDbtp   = -0.30; // limiter ceiling: no preset, even pushed, goes over it

struct Render
{
    double sr = 44100.0;
    std::vector<float> L, R;
};

struct Metrics
{
    bool   finite = true;
    double peakDb = -200.0;
    double lufs = -200.0;
    double centroidHz = 0.0;
    double decayMs = 0.0;
    double dc = 0.0;
    double bandDb = -200.0;  // energy below 16 kHz in the 180 ms analysis window
    double cutMs = -1.0;     // time of a hard cut (tail frozen or truncated), -1 = none
};

void setParam(OldSchoolBoxProcessor& p, const char* id, float value)
{
    auto* param = p.apvts.getParameter(id);
    if (param == nullptr) { std::fprintf(stderr, "missing param %s\n", id); std::exit(2); }
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

// Silence everything: no sequencer steps, no AUTO, no random sampler engine, no pad steps.
void baseSession(OldSchoolBoxProcessor& p, float bpm)
{
    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
    {
        p.sequencer.setPattern(ch, 0);
        p.sequencer.setPatternLength(ch, 16);
        p.sequencer.mute[static_cast<size_t>(ch)].store(false);
        p.sequencer.solo[static_cast<size_t>(ch)].store(false);
        p.sequencer.humanize[static_cast<size_t>(ch)].store(false);
        p.sequencer.autoVar[static_cast<size_t>(ch)].store(false);
    }
    for (auto* bus : { &p.chaosBus, &p.chaosBusB })
        for (auto& pad : bus->pads)
            pad.seqPattern.store(0);
    setParam(p, ParamId::AUTO_ENABLE, 0.0f);
    setParam(p, ParamId::CHAOS_ENABLE, 0.0f);
    setParam(p, ParamId::CHAOS_B_ENABLE, 0.0f);
    p.currentBpm.store(bpm);
}

using Setup = std::function<void(OldSchoolBoxProcessor&)>;

Render render(const Setup& setup, double sr, double seconds, float bpm = 120.0f)
{
    auto owner = std::make_unique<OldSchoolBoxProcessor>();
    auto& p = *owner;
    baseSession(p, bpm);
    p.prepareToPlay(sr, 512);
    setup(p);
    p.internalPlay.store(true);

    Render r;
    r.sr = sr;
    const int n = static_cast<int>(seconds * sr);
    r.L.resize(static_cast<size_t>(n));
    r.R.resize(static_cast<size_t>(n));
    juce::AudioBuffer<float> buf(2, 512);
    juce::MidiBuffer midi;
    for (int pos = 0; pos < n; pos += 512)
    {
        const int len = std::min(512, n - pos);
        buf.setSize(2, len, false, false, true);
        buf.clear();
        midi.clear();
        p.processBlock(buf, midi);
        std::copy(buf.getReadPointer(0), buf.getReadPointer(0) + len, r.L.begin() + pos);
        std::copy(buf.getReadPointer(1), buf.getReadPointer(1) + len, r.R.begin() + pos);
    }
    return r;
}

// ITU-R BS.1770-4 K-weighting biquads for an arbitrary sample rate (bilinear design).
struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    double run(double x)
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return y;
    }
};

void kWeighting(double sr, Biquad& shelf, Biquad& hp)
{
    {
        const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
        const double K = std::tan(M_PI * f0 / sr);
        const double Vh = std::pow(10.0, G / 20.0);
        const double Vb = std::pow(Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        shelf.b0 = (Vh + Vb * K / Q + K * K) / a0;
        shelf.b1 = 2.0 * (K * K - Vh) / a0;
        shelf.b2 = (Vh - Vb * K / Q + K * K) / a0;
        shelf.a1 = 2.0 * (K * K - 1.0) / a0;
        shelf.a2 = (1.0 - K / Q + K * K) / a0;
    }
    {
        const double f0 = 38.13547087602444, Q = 0.5003270373238773;
        const double K = std::tan(M_PI * f0 / sr);
        const double a0 = 1.0 + K / Q + K * K;
        hp.b0 = 1.0; hp.b1 = -2.0; hp.b2 = 1.0;
        hp.a1 = 2.0 * (K * K - 1.0) / a0;
        hp.a2 = (1.0 - K / Q + K * K) / a0;
    }
}

// 8th-order Butterworth low-pass at 20 kHz (4 cascaded bilinear biquads): loudness is measured on
// the audible band, so partials above 20 kHz, which only exist at high host rates, do not count.
std::array<Biquad, 4> audibleBandLp(double sr)
{
    std::array<Biquad, 4> st {};
    const double fc = std::min(20000.0, 0.45 * sr);
    const double K = std::tan(M_PI * fc / sr);
    for (int k = 0; k < 4; ++k)
    {
        const double q = 1.0 / (2.0 * std::cos(M_PI * (2.0 * k + 1.0) / 16.0));
        const double a0 = 1.0 + K / q + K * K;
        auto& b = st[static_cast<size_t>(k)];
        b.b0 = K * K / a0; b.b1 = 2.0 * b.b0; b.b2 = b.b0;
        b.a1 = 2.0 * (K * K - 1.0) / a0;
        b.a2 = (1.0 - K / q + K * K) / a0;
    }
    return st;
}

double integratedLufs(const Render& r)
{
    Biquad sL, hL, sR, hR;
    kWeighting(r.sr, sL, hL);
    kWeighting(r.sr, sR, hR);
    auto lpL = audibleBandLp(r.sr), lpR = audibleBandLp(r.sr);
    const size_t n = r.L.size();
    std::vector<double> pw(n);
    for (size_t i = 0; i < n; ++i)
    {
        double xl = r.L[i], xr = r.R[i];
        for (auto& b : lpL) xl = b.run(xl);
        for (auto& b : lpR) xr = b.run(xr);
        const double l = hL.run(sL.run(xl));
        const double rr = hR.run(sR.run(xr));
        pw[i] = l * l + rr * rr;
    }
    const size_t block = static_cast<size_t>(0.4 * r.sr);
    const size_t hop = block / 4;
    std::vector<double> z;
    for (size_t s = 0; s + block <= n; s += hop)
    {
        double acc = 0.0;
        for (size_t i = s; i < s + block; ++i) acc += pw[i];
        z.push_back(acc / static_cast<double>(block));
    }
    auto loud = [](double p) { return -0.691 + 10.0 * std::log10(std::max(p, 1.0e-20)); };
    double sum = 0.0; int cnt = 0;
    for (double v : z) if (loud(v) > -70.0) { sum += v; ++cnt; }
    if (cnt == 0) return -200.0;
    const double rel = loud(sum / cnt) - 10.0;
    sum = 0.0; cnt = 0;
    for (double v : z) if (loud(v) > -70.0 && loud(v) > rel) { sum += v; ++cnt; }
    return cnt == 0 ? -200.0 : loud(sum / cnt);
}

Metrics measure(const Render& r, bool isLoop = false)
{
    Metrics m;
    const size_t n = r.L.size();
    std::vector<float> mono(n);
    double peak = 0.0, dc = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        if (!std::isfinite(r.L[i]) || !std::isfinite(r.R[i])) { m.finite = false; return m; }
        peak = std::max({ peak, static_cast<double>(std::abs(r.L[i])), static_cast<double>(std::abs(r.R[i])) });
        mono[i] = 0.5f * (r.L[i] + r.R[i]);
        dc += mono[i];
    }
    m.peakDb = 20.0 * std::log10(std::max(peak, 1.0e-10));
    m.dc = dc / static_cast<double>(std::max<size_t>(1, n));
    m.lufs = integratedLufs(r);

    // 5 ms RMS envelope on a 1 ms hop -> anchor and -40 dB decay time. The frames start on the
    // grid of the onset (first sample within 20 dB of the peak), so they move with the signal: on
    // a grid fixed to sample 0, a 17-sample delay moved 'voice SNARE' band<16k by 0.9 dB.
    const size_t win = static_cast<size_t>(0.005 * r.sr), hop = static_cast<size_t>(0.001 * r.sr);
    double monoPeak = 0.0;
    for (float v : mono) monoPeak = std::max(monoPeak, static_cast<double>(std::abs(v)));
    size_t onset = 0;
    while (onset < n && std::abs(mono[onset]) < 0.1 * monoPeak) ++onset;
    const size_t s0 = onset % hop;
    std::vector<double> env;
    for (size_t s = s0; s + win <= n; s += hop)
    {
        double acc = 0.0;
        for (size_t i = s; i < s + win; ++i) acc += static_cast<double>(mono[i]) * mono[i];
        env.push_back(std::sqrt(acc / static_cast<double>(win)));
    }
    size_t pk = 0;
    for (size_t i = 0; i < env.size(); ++i) if (env[i] > env[pk]) pk = i;
    if (env.empty() || env[pk] < 1.0e-6) return m;
    size_t on = 0;
    if (isLoop)
    {
        // For multi-beat loops (full mix), anchor on the first beat onset rather than the
        // loudest beat (avoids Beat 1 vs Beat 2 coin-toss) and analyze the full loop spectrum.
        on = onset / hop;
    }
    else
    {
        const double near = env[pk] * std::pow(10.0, -kAnchorDb / 20.0);
        while (env[on] < near) ++on;
    }
    const double thr = env[pk] * std::pow(10.0, -40.0 / 20.0);
    size_t last = on;
    for (size_t i = on; i < env.size(); ++i) if (env[i] > thr) last = i;
    m.decayMs = static_cast<double>(last - on) * 1000.0 * static_cast<double>(hop) / r.sr;

    // Hard cut (click): a steady signal above -50 dB re peak (no more than 6 dB lower than
    // 2 ms earlier) whose 1 ms RMS envelope then falls by more than 40 dB within 2 ms.
    // A release fade of ~10 ms is already falling steeply before its last 2 ms, so it never
    // qualifies; a frozen insert tail, a truncated voice or a sub-2 ms sample-end fade does.
    {
        const size_t w1 = std::max<size_t>(1, static_cast<size_t>(0.001 * r.sr));
        const size_t h1 = std::max<size_t>(1, static_cast<size_t>(0.00025 * r.sr));
        std::vector<double> e1;
        for (size_t s0 = 0; s0 + w1 <= n; s0 += h1)
        {
            double acc = 0.0;
            for (size_t i = s0; i < s0 + w1; ++i) acc += static_cast<double>(mono[i]) * mono[i];
            e1.push_back(std::sqrt(acc / static_cast<double>(w1)));
        }
        double pk1 = 0.0;
        for (double v : e1) pk1 = std::max(pk1, v);
        const double hi = pk1 * std::pow(10.0, -50.0 / 20.0);
        const size_t span = 8;  // 8 x 0.25 ms = 2 ms
        for (size_t i = span; i + span < e1.size(); ++i)
            if (e1[i] > hi && e1[i] > e1[i - span] * 0.5 && e1[i + span] < e1[i] * 0.01)
            {
                m.cutMs = static_cast<double>(i) * 1000.0 * static_cast<double>(h1) / r.sr;
                break;
            }
    }

    // Spectral centroid and audible-band energy below 16 kHz over the same duration at every
    // sample rate (180 ms for single hits, 3.5 s for full multi-beat loops).
    const int seg = static_cast<int>((isLoop ? 3.5 : 0.18) * r.sr);
    int fft = 1;
    while (fft < seg) fft <<= 1;
    const long off = isLoop
        ? static_cast<long>(onset)
        : (static_cast<long>(s0 + on * hop) - static_cast<long>(0.002 * r.sr));
    std::vector<std::complex<double>> bins(static_cast<size_t>(fft), { 0.0, 0.0 });
    for (int i = 0; i < seg; ++i)
    {
        const long idx = off + i;  // the render starts in silence: before sample 0 is zero
        const double x = idx >= 0 && idx < static_cast<long>(n) ? static_cast<double>(mono[static_cast<size_t>(idx)]) : 0.0;
        bins[static_cast<size_t>(i)] = { x * (0.5 - 0.5 * std::cos(2.0 * M_PI * i / (seg - 1))), 0.0 };
    }
    spec::fft(bins, false);
    double num = 0.0, den = 0.0;
    for (size_t b = 1; b <= static_cast<size_t>(fft / 2); ++b)
    {
        const double f = static_cast<double>(b) * r.sr / fft;
        if (f > 16000.0) break;
        const double pw = std::norm(bins[b]);
        num += f * pw; den += pw;
    }
    // Parseval: sum of one-sided bin power * 2 / (fft * seg) = mean power of the windowed segment
    m.bandDb = 10.0 * std::log10(std::max(den * 2.0 / (static_cast<double>(fft) * seg), 1.0e-20));
    m.centroidHz = den > 0.0 ? num / den : 0.0;
    return m;
}

struct Scenario
{
    std::string name;
    Setup setup;
    double seconds = 1.5;
    bool quantizer = false;   // bit crusher: a tail under one LSB drops to zero by design
    double minDecayMs = 0.0;  // an echo effect must ring past the dry voice
    bool isLoop = false;      // multi-beat loop: measure full loop spectrum anchored on Beat 1
};

// Known sample-rate residuals, measured and explained but not fixed yet. They are printed as
// KNOWN on every run and do not fail the gate; when one comes back within tolerance the probe
// says so, and its entry must be removed here so the gate covers it again.
struct KnownIssue { const char* name; const char* why; };
constexpr KnownIssue kKnownIssues[] = {
    { nullptr, nullptr },
};

const char* knownIssue(const std::string& name)
{
    for (const auto& k : kKnownIssues)
        if (k.name != nullptr && name == k.name) return k.why;
    return nullptr;
}

Setup hit(int ch, Setup extra = {})
{
    return [ch, extra](OldSchoolBoxProcessor& p) {
        // One hit per render: a 64-step pattern at 120 BPM repeats after 8 s, so a
        // retrigger can never be mistaken for the envelope peak of the first hit.
        p.sequencer.setPatternLength(ch, 64);
        p.sequencer.setPattern(ch, 0x0001);
        if (extra) extra(p);
    };
}

Setup pad(bool deckB, int padIdx)
{
    return [deckB, padIdx](OldSchoolBoxProcessor& p) {
        auto& bus = deckB ? p.chaosBusB : p.chaosBus;
        bus.pads[static_cast<size_t>(padIdx)].seqPattern.store(0x0001);
    };
}

Setup withParam(int ch, const char* id, float v)
{
    return hit(ch, [id, v](OldSchoolBoxProcessor& p) { setParam(p, id, v); });
}

Setup busyMix()
{
    return [](OldSchoolBoxProcessor& p) {
        static const uint16_t pats[Sequencer::NUM_CHANNELS] = {
            0x1111, 0x1010, 0xFFFF, 0x0880, 0x2492, 0x4924, 0xAAAA, 0xB6DB };
        for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch) p.sequencer.setPattern(ch, pats[ch]);
        p.sequencer.setBassAccentPattern(1, 0x8888);
        p.sequencer.setBassSlidePattern(1, 0x4444);
        setParam(p, ParamId::DELAY_MIX, 0.30f);
        setParam(p, ParamId::REVERB_MIX, 0.25f);
        setParam(p, ParamId::COMP_AMOUNT, 0.5f);
    };
}
} // namespace

// Voice end: a voice must be silent when it stops, or the last hit before a break clicks.
// The master chain's DC/HP filters turn a step into a short exponential, so the click
// detector above (1 ms RMS falling 40 dB in 2 ms) cannot see it; this measures the voice
// itself: the loudest sample in the last 1 ms before it goes inactive, re its own peak.
// The bass is played with the gate held (no note-off), which runs into its 2.5 s cap.
constexpr double kVoiceEndMaxDb = -70.0;

template <class V, class Trig>
int voiceEndCheck(const char* name, std::initializer_list<float> decays, Trig trig)
{
    int bad = 0;
    double worst = -300.0;
    for (double sr : { 44100.0, 96000.0 })
        for (float d : decays)
        {
            V v;
            v.prepare(sr);
            typename V::Params p;
            p.decay = d;
            v.setParams(p);
            trig(v);
            const int w = std::max(1, static_cast<int>(0.001 * sr));
            std::vector<float> ring(static_cast<size_t>(w), 0.0f);
            float peak = 0.0f;
            long n = 0;
            while (v.isActive() && n < static_cast<long>(sr * 10.0))
            {
                const float x = v.tick();
                ring[static_cast<size_t>(n % w)] = x;
                peak = std::max(peak, std::abs(x));
                ++n;
            }
            float tail = 0.0f;
            for (float x : ring) tail = std::max(tail, std::abs(x));
            const double re = 20.0 * std::log10((static_cast<double>(tail) + 1e-12) / (static_cast<double>(peak) + 1e-12));
            worst = std::max(worst, re);
            if (re > kVoiceEndMaxDb || v.isActive())
            {
                std::printf("  FAIL %-6s decay %.3f @ %.0f Hz: last 1 ms at %.1f dB re peak%s\n",
                            name, static_cast<double>(d), sr, re, v.isActive() ? " (never stopped)" : "");
                ++bad;
            }
        }
    std::printf("voice end %-6s worst last-1ms level %7.1f dB re peak  %s\n", name, worst, bad ? "FAIL" : "ok");
    return bad;
}

int voiceEndGate()
{
    std::printf("\n-- voice end (limit %.0f dB re peak, 44.1 and 96 kHz) --\n", kVoiceEndMaxDb);
    int bad = 0;
    bad += voiceEndCheck<KickVoice>("kick",   { 0.05f, 0.2f, 0.45f, 0.8f }, [](auto& v) { v.trigger(1.0f); });
    bad += voiceEndCheck<SnareVoice>("snare", { 0.04f, 0.18f, 0.4f },       [](auto& v) { v.trigger(1.0f); });
    bad += voiceEndCheck<HatsVoice>("hats",   { 0.01f, 0.08f, 0.5f },       [](auto& v) { v.trigger(1.0f); });
    bad += voiceEndCheck<TomVoice>("tom",     { 0.08f, 0.3f, 0.6f },        [](auto& v) { v.trigger(1.0f); });
    bad += voiceEndCheck<Perc1Voice>("perc1", { 0.02f, 0.1f, 0.3f },        [](auto& v) { v.trigger(1.0f); });
    bad += voiceEndCheck<Perc2Voice>("perc2", { 0.02f, 0.12f, 0.35f },      [](auto& v) { v.trigger(1.0f); });
    bad += voiceEndCheck<BassVoice>("bass",   { 0.01f, 0.22f, 1.0f },       [](auto& v) { v.trigger(36, 1.0f); });
    return bad;
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    FILE* csv = argc > 1 ? std::fopen(argv[1], "w") : nullptr;
    if (csv) std::fprintf(csv, "section,name,sr,peak_db,lufs,centroid_hz,decay_ms,dc,finite\n");

    static const char* chNames[] = { "KICK", "SNARE", "HATS", "TOM", "PERC1", "PERC2", "BASS", "ACID" };
    std::vector<Scenario> scenarios;
    for (int ch = 0; ch < 8; ++ch)
        scenarios.push_back({ std::string("voice ") + chNames[ch], hit(ch) });
    for (int d = 0; d < 2; ++d)
        for (int pi = 0; pi < 4; ++pi)
            scenarios.push_back({ std::string("sampler ") + (d ? "B" : "A") + " pad" + std::to_string(pi + 1), pad(d == 1, pi) });
    for (int ch = 0; ch < 8; ++ch)
        for (int slot = 0; slot < 2; ++slot)
            scenarios.push_back({ std::string("insert ") + chNames[ch] + " FX" + std::to_string(slot + 1),
                                  hit(ch, [ch, slot](OldSchoolBoxProcessor& p) {
                                      p.channelFx.setMask(slot, static_cast<uint8_t>(1u << ch));
                                  }), 1.5, ch == 1 && slot == 1 /* SP-1200 crunch */,
                                  // PERC 1/2 FX2 = dub delay 2/3 beat (333 ms at 120 BPM): echoes after the hit
                                  (ch == 4 || ch == 5) && slot == 1 ? 600.0 : 0.0 });
    scenarios.push_back({ "master reverb",      withParam(4, ParamId::REVERB_MIX, 0.6f), 3.0 });
    scenarios.push_back({ "master delay",       withParam(4, ParamId::DELAY_MIX, 0.6f), 3.0 });
    scenarios.push_back({ "master drive",       withParam(0, ParamId::MASTER_DRIVE, 0.8f) });
    scenarios.push_back({ "master glue",        withParam(0, ParamId::COMP_AMOUNT, 0.9f) });
    scenarios.push_back({ "master wash LP",     withParam(4, ParamId::DJ_FILTER, -0.6f) });
    scenarios.push_back({ "master wash HP",     withParam(4, ParamId::DJ_FILTER, 0.6f) });
    scenarios.push_back({ "master spiral",      hit(4, [](OldSchoolBoxProcessor& p) { p.spiralFx.toggleLatch(); }), 3.0 });
    scenarios.push_back({ "sampler A grit max", [](OldSchoolBoxProcessor& p) {
                              p.chaosBus.pads[0].seqPattern.store(0x0001);
                              setParam(p, ParamId::CHAOS_GRIT, 1.0f);
                          } });
    scenarios.push_back({ "xy crush on master", hit(4, [](OldSchoolBoxProcessor& p) {
                              p.chaosillator.target.store(Chaosillator::TargetMaster);
                              p.chaosillator.mode.store(Chaosillator::ModeCrush);
                              p.chaosillator.padX.store(0.85f);
                              p.chaosillator.padY.store(0.9f);
                              p.chaosillator.hold.store(true);
                              p.chaosillator.engaged.store(true);
                          }), 1.5, true });
    scenarios.push_back({ "full mix",           busyMix(), 4.0, false, 0.0, true });

    int failures = 0;
    std::printf("%-22s %8s %8s %8s %8s | %7s %7s %7s  %s\n",
                "component", "LUFS44", "dLU", "cent44", "decay44", "c96/44", "d96/44", "dB<16k", "verdict");
    for (const auto& sc : scenarios)
    {
        const auto r44 = render(sc.setup, 44100.0, sc.seconds);
        const auto r96 = render(sc.setup, 96000.0, sc.seconds);
        const auto a = measure(r44, sc.isLoop), b = measure(r96, sc.isLoop);
        // A pure delay must move no metric (a latency change of the master chain is not a change of
        // sound): render-start silence is prepended to each render and every metric compared.
        bool delayVariant = false;
        for (const auto* rr : { &r44, &r96 })
            for (size_t d : { 17u, 50u })
            {
                Render dl = *rr;
                dl.L.insert(dl.L.begin(), d, 0.0f);
                dl.R.insert(dl.R.begin(), d, 0.0f);
                const auto md = measure(dl, sc.isLoop);
                const auto& m0 = rr == &r44 ? a : b;
                if (std::abs(md.bandDb - m0.bandDb) > 1.0e-9 || std::abs(md.centroidHz - m0.centroidHz) > 1.0e-9
                    || std::abs(md.decayMs - m0.decayMs) > 1.0e-9)
                    delayVariant = true;
            }
        if (const char* want = std::getenv("OSB_ENV"); want != nullptr && sc.name == want)
        {
            // Diagnostic: 50 ms RMS envelope of the 44.1 kHz render, dB re full scale
            const char* wms = std::getenv("OSB_ENV_MS");
            const size_t w = static_cast<size_t>((wms ? std::atof(wms) : 50.0) * 0.001 * r44.sr);
            for (size_t s0 = 0; s0 + w <= r44.L.size(); s0 += w)
            {
                double acc = 0.0;
                for (size_t i = s0; i < s0 + w; ++i) acc += 0.5 * (r44.L[i] * r44.L[i] + r44.R[i] * r44.R[i]);
                std::printf("  env %5.0f ms %7.1f dB\n", 1000.0 * s0 / r44.sr, 10.0 * std::log10(std::max(acc / w, 1e-20)));
            }
        }
        if (csv)
            for (const auto* mm : { &a, &b })
                std::fprintf(csv, "sr,%s,%d,%.2f,%.2f,%.0f,%.1f,%.6f,%d\n", sc.name.c_str(), mm == &a ? 44100 : 96000,
                             mm->peakDb, mm->lufs, mm->centroidHz, mm->decayMs, mm->dc, mm->finite ? 1 : 0);

        std::string why;
        if (delayVariant) why += "delay-variant ";
        const bool silent = a.lufs < -60.0;
        if (!a.finite || !b.finite) why += "NaN/Inf ";
        if (silent) why += "silent ";
        if (std::abs(a.dc) > kDcTol || std::abs(b.dc) > kDcTol) why += "DC ";
        if (std::max(a.peakDb, b.peakDb) > kPeakCeilingDb) why += "over-ceiling ";
        if (sc.minDecayMs > 0.0 && std::min(a.decayMs, b.decayMs) < sc.minDecayMs) why += "echoes-missing ";
        if (!sc.quantizer && (a.cutMs >= 0.0 || b.cutMs >= 0.0))
            why += "tail-cut@" + std::to_string(static_cast<int>(a.cutMs >= 0.0 ? a.cutMs : b.cutMs)) + "ms ";
        const double dLu = b.lufs - a.lufs;
        const double dBand = b.bandDb - a.bandDb;
        const double cRatio = a.centroidHz > 0.0 ? b.centroidHz / a.centroidHz : 1.0;
        const double dRatio = a.decayMs > 1.0 ? b.decayMs / a.decayMs : 1.0;
        if (!silent)
        {
            if (std::abs(dLu) > kLoudnessTolLu) why += "loudness@SR ";
            if (std::abs(dBand) > kLoudnessTolLu) why += "band<16k@SR ";
            if (std::abs(cRatio - 1.0) > kRatioTol) why += "tone@SR ";
            if (std::abs(dRatio - 1.0) > kRatioTol) why += "decay@SR ";
        }
        const char* known = knownIssue(sc.name);
        std::string verdict = why.empty() ? "ok" : ("FAIL " + why);
        if (known != nullptr)
        {
            if (why.empty())
            {
                verdict = "ok (listed as known issue: remove it from kKnownIssues)";
                ++failures;
            }
            else
                verdict = "KNOWN " + why + "(" + known + ")";
        }
        else if (!why.empty())
            ++failures;
        std::printf("%-22s %8.1f %+8.2f %8.0f %8.0f | %7.3f %7.3f %+7.2f  %s\n",
                    sc.name.c_str(), a.lufs, dLu, a.centroidHz, a.decayMs, cRatio, dRatio, dBand,
                    verdict.c_str());
        std::fflush(stdout);
    }

    // Factory preset loudness: full mix, 8 bars at the preset's nominal tempo (the BPM in its
    // name, 130 for the house/techno/garage presets that have none), 44.1 kHz, AUTO off.
    // Gate: every preset within +-1 LU of the factory target, unless its master fader and all
    // channel levels are already at the top of their range (quieter by sound design; listed).
    const TruePeakRef tpRef;
    double worstTp = -200.0, worstHotTp = -200.0;
    std::printf("\n%-24s %5s %8s %8s %8s %8s %7s  %s\n", "factory preset", "BPM", "LUFS", "peak", "dBTP", "to tgt", "master", "verdict");
    double lo = 1e9, hi = -1e9;
    const auto& presets = FactoryPresets::all();
    for (const auto& preset : presets)
    {
        float bpm = 130.0f;
        {
            const juce::String nm(preset.name);
            const int n = nm.fromLastOccurrenceOf(" ", false, false).getIntValue();
            if (n >= 60 && n <= 250) bpm = static_cast<float>(n);
        }
        float masterAfter = 0.0f;
        bool  atMaxLevel = false;
        const auto r = render([&preset, &masterAfter, &atMaxLevel](OldSchoolBoxProcessor& p) {
            Scenes::apply(preset.snapshot, p.sequencer);
            FactoryPresets::applyParams(preset, p.apvts);
            setParam(p, ParamId::AUTO_ENABLE, 0.0f);
            masterAfter = p.apvts.getRawParameterValue(ParamId::MASTER_VOL)->load();
            atMaxLevel = masterAfter >= 1.249f;
            for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
                atMaxLevel = atMaxLevel && p.apvts.getRawParameterValue(ParamId::vol(ch))->load() >= 0.999f;
        }, 44100.0, 8 * 4 * 60.0 / bpm, bpm);
        const auto m = measure(r);
        lo = std::min(lo, m.lufs); hi = std::max(hi, m.lufs);
        const double toTarget = FactoryPresets::kLoudnessTargetLufs - m.lufs;
        std::string verdict = "ok";
        if (!m.finite) verdict = "FAIL NaN/Inf";
        else if (std::abs(toTarget) > 1.0)
            verdict = (toTarget > 0.0 && atMaxLevel) ? "quieter by design (all levels at max)" : "FAIL off target";
        if (verdict.rfind("FAIL", 0) == 0) ++failures;
        const double tp = TruePeakRef::toDb(std::max(tpRef.peak(r.L), tpRef.peak(r.R)));
        worstTp = std::max(worstTp, tp);
        // The same preset pushed into the limiter: master fader and every channel level at the top.
        const auto hot = render([&preset](OldSchoolBoxProcessor& p) {
            Scenes::apply(preset.snapshot, p.sequencer);
            FactoryPresets::applyParams(preset, p.apvts);
            setParam(p, ParamId::AUTO_ENABLE, 0.0f);
            setParam(p, ParamId::MASTER_VOL, 1.25f);
            for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
                setParam(p, ParamId::vol(ch), 1.0f);
        }, 44100.0, 4 * 4 * 60.0 / bpm, bpm);
        const double hotTp = TruePeakRef::toDb(std::max(tpRef.peak(hot.L), tpRef.peak(hot.R)));
        worstHotTp = std::max(worstHotTp, hotTp);
        std::printf("%-24s %5.0f %8.1f %8.2f %8.2f %+8.1f %7.3f  %s  (hot: %.2f dBTP)\n", preset.name, bpm, m.lufs, m.peakDb, tp,
                    toTarget, masterAfter, verdict.c_str(), hotTp);
        if (csv) std::fprintf(csv, "preset,%s,44100,%.2f,%.2f,%.0f,%.1f,%.6f,%d\n", preset.name, m.peakDb, m.lufs,
                              m.centroidHz, m.decayMs, m.dc, m.finite ? 1 : 0);
    }
    std::printf("preset loudness spread: %.1f LU (min %.1f, max %.1f)\n", hi - lo, lo, hi);
    const bool tpOver = std::max(worstTp, worstHotTp) > kPresetMaxDbtp;
    std::printf("preset output true peak: worst %.2f dBTP, pushed into the limiter %.2f dBTP (max %.2f)  %s\n", worstTp,
                worstHotTp, kPresetMaxDbtp, tpOver ? "FAIL over the limiter ceiling" : "ok");
    if (tpOver) ++failures;
    if (csv) std::fclose(csv);

    failures += voiceEndGate();

    std::printf("%s: %d component(s) outside tolerance\n", failures == 0 ? "PASS" : "FAIL", failures);
    return failures == 0 ? 0 : 1;
}
