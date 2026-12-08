// Offline render of the website demo with the real OldSchoolBox engine.
//
// 170 BPM, 4/4, 16 bars of a four-on-the-floor kick whose character evolves bar by bar
// (tight -> rumble -> drive/punch -> peak), ending with a snare roll while the DJ wash
// low-pass closes and the master fader fades to true silence. Notes are sample-accurate
// MIDI note-ons (channel 10, note 36 kick, 38 snare); parameters are automated per block
// through the APVTS exactly as a host would.
//
// Usage: render_demo [out.wav]   (default build/demo/oldschoolbox-demo-170bpm.wav)
// Exit code != 0 if the render is not finite, peaks above -0.3 dBFS, or does not end in silence.

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "core/ParamIds.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <vector>

namespace
{
constexpr double kSr      = 48000.0;
constexpr double kBpm     = 170.0;
constexpr int    kBars    = 16;
constexpr int    kBlock   = 256;
constexpr double kTailSec = 1.5;
constexpr double kFader   = 1.25;   // master fader for bars 1-14 (+1.9 dB, top of its range)

void setParam(OldSchoolBoxProcessor& p, const char* id, float value)
{
    auto* param = p.apvts.getParameter(id);
    if (param == nullptr) { std::fprintf(stderr, "missing param %s\n", id); std::exit(2); }
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

// Kick character at the start of each bar (bar 17 = end anchor). Values are interpolated
// linearly inside a bar, so every parameter moves continuously.
struct KickAnchor { float tune, decay, punch, pitchEnv, drive, sub, rumble; };
constexpr std::array<KickAnchor, kBars + 1> kAnchors = {{
    // bars 1-4: tight and clean
    { 52.0f, 0.28f, 0.45f, 0.60f, 0.12f, 0.45f, 0.00f },
    { 52.0f, 0.28f, 0.45f, 0.60f, 0.12f, 0.45f, 0.00f },
    { 52.0f, 0.28f, 0.45f, 0.60f, 0.12f, 0.45f, 0.00f },
    { 52.0f, 0.28f, 0.45f, 0.60f, 0.12f, 0.45f, 0.00f },
    // bars 5-8: rumble opens, sub up
    { 52.0f, 0.28f, 0.45f, 0.60f, 0.12f, 0.45f, 0.00f },
    { 52.0f, 0.31f, 0.45f, 0.62f, 0.14f, 0.55f, 0.20f },
    { 52.0f, 0.34f, 0.46f, 0.64f, 0.16f, 0.63f, 0.38f },
    { 52.0f, 0.36f, 0.47f, 0.66f, 0.18f, 0.70f, 0.55f },
    // bars 9-12: drive and punch up, deeper pitch envelope, slight tune glide
    { 52.0f, 0.36f, 0.50f, 0.70f, 0.20f, 0.70f, 0.55f },
    { 51.0f, 0.37f, 0.60f, 0.78f, 0.32f, 0.71f, 0.57f },
    { 50.0f, 0.38f, 0.70f, 0.86f, 0.44f, 0.72f, 0.60f },
    { 49.0f, 0.39f, 0.78f, 0.92f, 0.55f, 0.74f, 0.62f },
    // bars 13-14: peak
    { 49.0f, 0.40f, 0.85f, 0.95f, 0.65f, 0.75f, 0.65f },
    { 49.0f, 0.40f, 0.85f, 0.95f, 0.65f, 0.75f, 0.65f },
    // bars 15-16: finale, the kick tightens while the mix dissolves
    { 49.0f, 0.40f, 0.85f, 0.95f, 0.65f, 0.75f, 0.65f },
    { 49.0f, 0.35f, 0.80f, 0.92f, 0.60f, 0.72f, 0.52f },
    { 49.0f, 0.30f, 0.75f, 0.90f, 0.55f, 0.70f, 0.40f },
}};

struct Note { int64_t sample; int note; float vel; };

std::vector<Note> buildNotes(double samplesPerBeat)
{
    std::vector<Note> notes;
    for (int bar = 0; bar < kBars; ++bar)
        for (int beat = 0; beat < 4; ++beat)
        {
            const double b = bar * 4.0 + beat;
            notes.push_back({ static_cast<int64_t>(std::llround(b * samplesPerBeat)), 36, beat == 0 ? 1.0f : 0.92f });
        }

    // Snare roll: bar 15 eighths, bar 16 first half sixteenths, second half 32nds,
    // last hit on the "and" of beat 4 of bar 16. Velocity crescendo 0.35 -> 1.0.
    std::vector<double> rollBeats;
    for (int i = 0; i < 8; ++i)  rollBeats.push_back(56.0 + i * 0.5);    // bar 15, 8ths
    for (int i = 0; i < 8; ++i)  rollBeats.push_back(60.0 + i * 0.25);   // bar 16 beats 1-2, 16ths
    for (int i = 0; i <= 12; ++i) rollBeats.push_back(62.0 + i * 0.125); // bar 16 beats 3-4, 32nds up to 63.5
    const double first = rollBeats.front(), last = rollBeats.back();
    for (double b : rollBeats)
    {
        const float t = static_cast<float>((b - first) / (last - first));
        notes.push_back({ static_cast<int64_t>(std::llround(b * samplesPerBeat)), 38, 0.35f + 0.65f * t });
    }
    std::sort(notes.begin(), notes.end(), [](const Note& a, const Note& b) { return a.sample < b.sample; });
    return notes;
}

// ── Measurement (copied from tests/quality_audit_probe.cpp) ─────────────────────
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

double integratedLufs(const std::vector<float>& L, const std::vector<float>& R, double sr)
{
    Biquad sL, hL, sR, hR;
    kWeighting(sr, sL, hL);
    kWeighting(sr, sR, hR);
    auto lpL = audibleBandLp(sr), lpR = audibleBandLp(sr);
    const size_t n = L.size();
    std::vector<double> pw(n);
    for (size_t i = 0; i < n; ++i)
    {
        double xl = L[i], xr = R[i];
        for (auto& b : lpL) xl = b.run(xl);
        for (auto& b : lpR) xr = b.run(xr);
        const double l = hL.run(sL.run(xl));
        const double rr = hR.run(sR.run(xr));
        pw[i] = l * l + rr * rr;
    }
    const size_t block = static_cast<size_t>(0.4 * sr);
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

double rmsDb(const std::vector<float>& L, const std::vector<float>& R, size_t a, size_t b)
{
    double acc = 0.0;
    for (size_t i = a; i < b; ++i) acc += 0.5 * (static_cast<double>(L[i]) * L[i] + static_cast<double>(R[i]) * R[i]);
    return 10.0 * std::log10(std::max(acc / static_cast<double>(std::max<size_t>(1, b - a)), 1.0e-20));
}
} // namespace

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;
    const juce::File outWav = argc > 1 ? juce::File::getCurrentWorkingDirectory().getChildFile(argv[1])
                                       : juce::File::getCurrentWorkingDirectory().getChildFile("build/demo/oldschoolbox-demo-170bpm.wav");

    auto owner = std::make_unique<OldSchoolBoxProcessor>();
    auto& p = *owner;

    // Only our MIDI plays: no sequencer steps, no AUTO, no samplers, no pad steps.
    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
    {
        p.sequencer.setPattern(ch, 0);
        p.sequencer.mute[static_cast<size_t>(ch)].store(false);
        p.sequencer.solo[static_cast<size_t>(ch)].store(false);
    }
    for (auto* bus : { &p.chaosBus, &p.chaosBusB })
        for (auto& pad : bus->pads)
            pad.seqPattern.store(0);
    setParam(p, ParamId::AUTO_ENABLE, 0.0f);
    setParam(p, ParamId::CHAOS_ENABLE, 0.0f);
    setParam(p, ParamId::CHAOS_B_ENABLE, 0.0f);
    setParam(p, ParamId::COMP_AMOUNT, 0.35f);
    setParam(p, ParamId::REVERB_MIX, 0.08f);
    setParam(p, ParamId::DELAY_MIX, 0.0f);
    setParam(p, ParamId::MASTER_DRIVE, 0.08f);
    setParam(p, ParamId::SNARE_DECAY, 0.14f);
    setParam(p, ParamId::SNARE_SNAP, 0.70f);      // crisp roll that cuts through the driven kick
    setParam(p, ParamId::vol(1), 1.0f);           // snare channel at full level
    setParam(p, ParamId::DJ_FILTER, 0.0f);
    setParam(p, ParamId::MASTER_VOL, static_cast<float>(kFader));
    p.currentBpm.store(static_cast<float>(kBpm));
    p.internalPlay.store(false);
    p.prepareToPlay(kSr, kBlock);

    const double samplesPerBeat = kSr * 60.0 / kBpm;
    const double samplesPerBar  = samplesPerBeat * 4.0;
    const int64_t musicLen = static_cast<int64_t>(std::llround(kBars * samplesPerBar));
    const int64_t total    = musicLen + static_cast<int64_t>(kTailSec * kSr);
    const auto notes = buildNotes(samplesPerBeat);

    std::vector<float> L(static_cast<size_t>(total)), R(static_cast<size_t>(total));
    juce::AudioBuffer<float> buf(2, kBlock);
    juce::MidiBuffer midi;
    size_t nextNote = 0;

    for (int64_t pos = 0; pos < total; pos += kBlock)
    {
        const int len = static_cast<int>(std::min<int64_t>(kBlock, total - pos));

        // Automation at the block start (bar position in [0, 16])
        const double barPos = std::min(static_cast<double>(kBars), static_cast<double>(pos) / samplesPerBar);
        const int    bi     = std::min(kBars - 1, static_cast<int>(barPos));
        const float  f      = static_cast<float>(barPos - bi);
        const auto&  a      = kAnchors[static_cast<size_t>(bi)];
        const auto&  b      = kAnchors[static_cast<size_t>(bi + 1)];
        auto lerp = [f](float x, float y) { return x + (y - x) * f; };
        setParam(p, ParamId::KICK_TUNE,     lerp(a.tune, b.tune));
        setParam(p, ParamId::KICK_DECAY,    lerp(a.decay, b.decay));
        setParam(p, ParamId::KICK_PUNCH,    lerp(a.punch, b.punch));
        setParam(p, ParamId::KICK_PITCHENV, lerp(a.pitchEnv, b.pitchEnv));
        setParam(p, ParamId::KICK_DRIVE,    lerp(a.drive, b.drive));
        setParam(p, ParamId::KICK_SUB,      lerp(a.sub, b.sub));
        setParam(p, ParamId::KICK_RUMBLE,   lerp(a.rumble, b.rumble));

        // Finale (bars 15-16): wash low-pass closes and the fader reaches 0 at the end of bar 16.
        const double t = std::clamp((barPos - 14.0) / 2.0, 0.0, 1.0);
        // Cubic curves keep the roll's crescendo up front and push the dissolve into its last beats.
        const double t3 = t * t * t;
        setParam(p, ParamId::DJ_FILTER,  static_cast<float>(-0.5 * t3));
        setParam(p, ParamId::MASTER_VOL, static_cast<float>(kFader * std::cos(0.5 * M_PI * t3)));

        midi.clear();
        while (nextNote < notes.size() && notes[nextNote].sample < pos + len)
        {
            const auto& n = notes[nextNote++];
            midi.addEvent(juce::MidiMessage::noteOn(10, n.note, n.vel), static_cast<int>(n.sample - pos));
        }

        buf.setSize(2, len, false, false, true);
        buf.clear();
        p.processBlock(buf, midi);
        std::copy(buf.getReadPointer(0), buf.getReadPointer(0) + len, L.begin() + pos);
        std::copy(buf.getReadPointer(1), buf.getReadPointer(1) + len, R.begin() + pos);
    }

    // ── Measure ──
    bool finite = true;
    double peak = 0.0;
    for (size_t i = 0; i < L.size(); ++i)
    {
        if (!std::isfinite(L[i]) || !std::isfinite(R[i])) { finite = false; break; }
        peak = std::max({ peak, static_cast<double>(std::abs(L[i])), static_cast<double>(std::abs(R[i])) });
    }
    const double peakDb = 20.0 * std::log10(std::max(peak, 1.0e-10));
    const double lufs = finite ? integratedLufs(L, R, kSr) : -200.0;
    std::printf("render_demo: %d bars @ %.0f BPM, %.0f Hz, %.3f s (+%.1f s tail)\n",
                kBars, kBpm, kSr, static_cast<double>(musicLen) / kSr, kTailSec);
    std::printf("bar  RMS dB\n");
    for (int bar = 0; bar < kBars; ++bar)
    {
        const size_t a0 = static_cast<size_t>(std::llround(bar * samplesPerBar));
        const size_t a1 = static_cast<size_t>(std::llround((bar + 1) * samplesPerBar));
        std::printf("%3d  %6.1f\n", bar + 1, rmsDb(L, R, a0, a1));
    }
    const size_t tailStart = L.size() - static_cast<size_t>(0.5 * kSr);
    double tailPeak = 0.0;
    for (size_t i = tailStart; i < L.size(); ++i)
        tailPeak = std::max({ tailPeak, static_cast<double>(std::abs(L[i])), static_cast<double>(std::abs(R[i])) });
    const double tailRmsDb  = rmsDb(L, R, tailStart, L.size());
    const double tailPeakDb = 20.0 * std::log10(std::max(tailPeak, 1.0e-10));
    std::printf("integrated loudness (audible band): %.1f LUFS\n", lufs);
    std::printf("sample peak: %.2f dBFS\n", peakDb);
    std::printf("last 0.5 s: RMS %.1f dBFS, peak %.1f dBFS\n", tailRmsDb, tailPeakDb);
    std::printf("finite: %s\n", finite ? "yes" : "NO");

    // ── Write 24-bit WAV ──
    outWav.getParentDirectory().createDirectory();
    outWav.deleteFile();
    {
        juce::AudioBuffer<float> out(2, static_cast<int>(total));
        std::copy(L.begin(), L.end(), out.getWritePointer(0));
        std::copy(R.begin(), R.end(), out.getWritePointer(1));
        juce::WavAudioFormat wav;
        if (auto stream = std::unique_ptr<juce::OutputStream>(outWav.createOutputStream()))
        {
            const auto opts = juce::AudioFormatWriterOptions{}
                                  .withSampleRate(kSr)
                                  .withNumChannels(2)
                                  .withBitsPerSample(24);
            if (auto writer = wav.createWriterFor(stream, opts))
                writer->writeFromAudioSampleBuffer(out, 0, static_cast<int>(total));
        }
    }
    std::printf("wrote %s (%lld bytes)\n", outWav.getFullPathName().toRawUTF8(),
                static_cast<long long>(outWav.getSize()));

    const bool ok = finite && peakDb <= -0.3 && tailPeakDb < -70.0 && outWav.getSize() > 0;
    std::printf("%s\n", ok ? "PASS" : "FAIL: render outside spec (finite, peak <= -0.3 dBFS, last 0.5 s < -70 dBFS)");
    return ok ? 0 : 1;
}
