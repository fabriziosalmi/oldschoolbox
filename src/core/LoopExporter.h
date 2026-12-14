#pragma once
#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include "../Sequencer.h"
#include "VoiceBank.h"
#include "Scenes.h"
#include "TransportSync.h"
#include "ChaosSampleBus.h"
#include "ChannelInsertFx.h"
#include "SlotOneShotFx.h"
#include "ParamIds.h"
#include "BeatLfo.h"

// Zero-dialog 4-bar WAV & MIDI exporter for direct DAW Drag & Drop ([↗ WAV] / [↗ MIDI]).
namespace LoopExporter
{
    // Export 4 bars (64 16th-note steps) of the current Sequencer as a Standard MIDI File.
    // Drums (ch 0..5) → MIDI ch 10 (GM notes), BASS1 → ch 1, BASS2 → ch 2 with 303 slide/accent/oct.
    // Applies global swing and per-step micro-timing to match live TransportSync playback.
    inline juce::File exportMidi4Bars(const Sequencer& seq, float bpm, float swing = 0.0f)
    {
        const double safeBpm = std::clamp(static_cast<double>(bpm), 40.0, 240.0);
        const double safeSwing = std::clamp(static_cast<double>(swing), 0.0, 1.0);
        constexpr int TPQ = 960;
        constexpr double ticksPerStep = TPQ / 4.0; // 16th note = 240 ticks
        constexpr int totalSteps = 64;             // 4 bars

        juce::MidiMessageSequence track;
        track.addEvent(juce::MidiMessage::tempoMetaEvent(static_cast<int>(std::llround(60000000.0 / safeBpm))), 0.0);

        static constexpr int drumNotes[6] = {
            MidiMap::KICK, MidiMap::SNARE, MidiMap::HAT,
            MidiMap::TOM,  MidiMap::PERC1, MidiMap::PERC2
        };
        for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
        {
            if (!seq.isChannelAudible(ch)) continue;
            const int len = std::max(1, seq.getPatternLength(ch));
            const int midiCh = (ch < 6) ? 10 : (ch == 6 ? 1 : 2);

            for (int g = 0; g < totalSteps; ++g)
            {
                const int st = g % len;
                if (!seq.getStep(ch, st)) continue;
                if (seq.getProbability(ch, st) == 0) continue;

                const double swingTicks = ((g & 1) != 0) ? (safeSwing * 0.5 * ticksPerStep) : 0.0;
                const double mtTicks    = (static_cast<double>(seq.getMicroTiming(ch, st)) / 100.0) * ticksPerStep;
                const double maxEndTick = static_cast<double>(totalSteps) * ticksPerStep;
                const double startTick  = std::clamp(static_cast<double>(g) * ticksPerStep + swingTicks + mtTicks,
                                                     0.0, maxEndTick - 2.0);
                int note = (ch < 6) ? drumNotes[ch] : 36;
                int vel  = std::clamp(static_cast<int>(seq.getVelocity(ch, st)), 1, 127);
                double durTicks = ticksPerStep * 0.5;

                auto stepStartTick = [&](int gIdx) -> double {
                    const int sLoc = gIdx % len;
                    const double sw = ((gIdx & 1) != 0) ? (safeSwing * 0.5 * ticksPerStep) : 0.0;
                    const double mt = (static_cast<double>(seq.getMicroTiming(ch, sLoc)) / 100.0) * ticksPerStep;
                    return std::clamp(static_cast<double>(gIdx) * ticksPerStep + sw + mt, 0.0, maxEndTick - 2.0);
                };
                auto bassNoteAt = [&](int biIdx, int sLoc) -> int {
                    int nVal = 48 + static_cast<int>(seq.getBassNoteOffset(biIdx, sLoc));
                    if (seq.getBassOctUp(biIdx, sLoc))   nVal += 12;
                    if (seq.getBassOctDown(biIdx, sLoc)) nVal -= 12;
                    return std::clamp(nVal, 12, 108);
                };

                if (ch >= 6)
                {
                    const int bi = ch - 6;
                    note = bassNoteAt(bi, st);
                    if (seq.getBassAccent(bi, st)) vel = std::min(127, vel + 44); // matches live +0.35 accent boost
                    if (seq.getBassSlide(bi, st))
                    {
                        // Follow tied slide chain across consecutive steps/rests until next note or non-slid rest
                        int gEnd = g + 1;
                        while (gEnd < totalSteps)
                        {
                            const int nSt = gEnd % len;
                            const bool activeNext = seq.getStep(ch, nSt) && seq.getProbability(ch, nSt) > 0;
                            if (activeNext)
                            {
                                const double nStart = stepStartTick(gEnd);
                                const int nextNote = bassNoteAt(bi, nSt);
                                if (nextNote == note)
                                    durTicks = std::max(1.0, nStart - startTick - 1.0);
                                else
                                    durTicks = std::max(ticksPerStep * 0.5, (nStart - startTick) + ticksPerStep * 0.15);
                                break;
                            }
                            if (!seq.getBassSlide(bi, nSt))
                            {
                                durTicks = std::max(ticksPerStep * 0.5, stepStartTick(gEnd) - startTick);
                                break;
                            }
                            ++gEnd;
                        }
                        if (gEnd >= totalSteps)
                            durTicks = maxEndTick - startTick;
                    }
                }

                // Prevent same-pitch NoteOff from colliding with an early-micro-timed next step on the same channel
                if (g + 1 < totalSteps)
                {
                    const int nSt = (g + 1) % len;
                    if (seq.getStep(ch, nSt) && seq.getProbability(ch, nSt) > 0)
                    {
                        const int nextNote = (ch < 6) ? drumNotes[ch] : bassNoteAt(ch - 6, nSt);
                        if (nextNote == note)
                        {
                            const double nStart = stepStartTick(g + 1);
                            if (startTick + durTicks >= nStart)
                                durTicks = std::max(1.0, nStart - startTick - 1.0);
                        }
                    }
                }

                const double endTick = std::clamp(startTick + durTicks, startTick + 1.0, maxEndTick);
                track.addEvent(juce::MidiMessage::noteOn(midiCh, note, static_cast<juce::uint8>(vel)), startTick);
                track.addEvent(juce::MidiMessage::noteOff(midiCh, note), endTick);
            }
        }
        track.addEvent(juce::MidiMessage::endOfTrack(), static_cast<double>(totalSteps) * ticksPerStep);
        track.sort();
        track.updateMatchedPairs();

        juce::MidiFile mf;
        mf.setTicksPerQuarterNote(TPQ);
        mf.addTrack(track);

        static std::atomic<uint32_t> exportSeq { 0 };
        const uint32_t uid = ++exportSeq;
        const auto outFile = juce::File::getSpecialLocation(juce::File::tempDirectory)
                                 .getChildFile("OldSchoolBox_4bar_" + juce::String(static_cast<int>(std::round(safeBpm)))
                                               + "bpm_" + juce::String(uid) + ".mid");
        juce::TemporaryFile tmpOut(outFile);
        bool writeOk = false;
        if (auto stream = tmpOut.getFile().createOutputStream())
        {
            writeOk = mf.writeTo(*stream);
            stream->flush();
        }
        if (!writeOk || !tmpOut.overwriteTargetFileWithTemporary())
            return {};
        return outFile;
    }

    // Export 4 bars of offline-rendered stereo 24-bit WAV using current Sequencer & APVTS parameters.
    inline juce::File exportWav4Bars(const Sequencer& srcSeq,
                                     juce::AudioProcessorValueTreeState& apvts,
                                     float bpm,
                                     double sampleRate = 44100.0)
    {
        const double safeBpm = std::clamp(static_cast<double>(bpm), 40.0, 240.0);
        const double sr = (sampleRate >= 22050.0) ? sampleRate : 44100.0;
        const int totalSamples = static_cast<int>(std::ceil((16.0 * 60.0 / safeBpm) * sr)); // 4 bars = 16 beats
        constexpr int blockSize = 512;

        // Clone sequencer state safely on message thread (non-intrusive to live audio)
        Sequencer seq;
        Scenes::Snapshot snap;
        Scenes::capture(snap, srcSeq);
        Scenes::apply(snap, seq);
        for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
        {
            seq.mute[static_cast<size_t>(ch)].store(srcSeq.mute[static_cast<size_t>(ch)].load(std::memory_order_relaxed), std::memory_order_relaxed);
            seq.solo[static_cast<size_t>(ch)].store(srcSeq.solo[static_cast<size_t>(ch)].load(std::memory_order_relaxed), std::memory_order_relaxed);
            seq.autoVar[static_cast<size_t>(ch)].store(srcSeq.autoVar[static_cast<size_t>(ch)].load(std::memory_order_relaxed), std::memory_order_relaxed);
        }

        VoiceBank voices(apvts);
        voices.prepare(sr);
        voices.setActiveBpm(static_cast<float>(safeBpm));
        voices.setKickAudible(seq.isChannelAudible(OsbBus::KICK));

        std::array<int, Sequencer::NUM_CHANNELS> lastSteps;
        lastSteps.fill(-1);
        std::array<int, Sequencer::NUM_CHANNELS> pendingMidi;
        pendingMidi.fill(-1);
        int64_t prevBar = -1;
        uint32_t rng = 0xC0FFEE42u;
        double ppq = 0.0;
        VisualState vis;
        std::array<Scenes::Snapshot, Scenes::COUNT> dummyScenes;
        for (auto& sc : dummyScenes) sc = snap;

        const float swing = apvts.getRawParameterValue(ParamId::SWING)->load();
        std::array<float, OsbBus::COUNT> vol {}, pan {};
        for (int b = 0; b < OsbBus::COUNT; ++b)
        {
            vol[static_cast<size_t>(b)] = apvts.getRawParameterValue(ParamId::vol(b))->load();
            pan[static_cast<size_t>(b)] = apvts.getRawParameterValue(ParamId::pan(b))->load();
        }

        juce::AudioBuffer<float> outBuf(2, totalSamples);
        outBuf.clear();

        // 2-Pass Seamless Loop Wrap-Around: cap global step strictly < 64 in BOTH Pass 0 and Pass 1
        // so neither fractional-sample BPMs nor negative step-0 micro-timing ever double-trigger Beat 1.
        juce::AudioBuffer<float> scratch(2, blockSize);
        float tmpL[blockSize], tmpR[blockSize];
        for (int pass = 0; pass < 2; ++pass)
        {
            if (pass == 1)
            {
                ppq = 0.0;
                lastSteps.fill(-1);
                prevBar = -1;
            }
            const int passLen = totalSamples;
            int pos = 0;
            while (pos < passLen)
            {
                const int n = std::min(blockSize, passLen - pos);
                TransportSync::EventQueue evQ;
                TransportSync::process(nullptr, seq, voices, lastSteps, prevBar, swing,
                                       dummyScenes.data(), snap, rng, nullptr, pendingMidi,
                                       vis, nullptr, 0.0f, 0.0f,
                                       true, ppq, static_cast<float>(safeBpm), sr, n, &evQ,
                                       nullptr, nullptr, nullptr, nullptr, /*maxGlobalStepExclusive=*/64);

                scratch.clear();
                float* outL = scratch.getWritePointer(0);
                float* outR = scratch.getWritePointer(1);

                int nextEv = 0;
                for (int off = 0; off < n; )
                {
                    while (nextEv < evQ.count && evQ.events[static_cast<size_t>(nextEv)].sampleOffset <= off)
                    {
                        TransportSync::dispatchEvent(voices, evQ.events[static_cast<size_t>(nextEv)]);
                        ++nextEv;
                    }
                    int split = n;
                    if (nextEv < evQ.count)
                        split = std::min(split, evQ.events[static_cast<size_t>(nextEv)].sampleOffset);
                    const int subN = std::max(1, split - off);

                    for (int b = 0; b < OsbBus::COUNT; ++b)
                    {
                        const bool audible = seq.isChannelAudible(b);
                        if (!audible)
                        {
                            // Keep tom/perc & bass sidechain envelopes advancing even when muted
                            if (b >= OsbBus::TOM)
                                voices.renderBus(b, tmpL, tmpR, subN, 0.0f);
                            continue;
                        }
                        std::memset(tmpL, 0, static_cast<size_t>(subN) * sizeof(float));
                        std::memset(tmpR, 0, static_cast<size_t>(subN) * sizeof(float));
                        voices.renderBus(b, tmpL, tmpR, subN, vol[static_cast<size_t>(b)]);
                        // Equal-Power -3 dB Pan Law (p in 0..1, 0.5 = centre)
                        const float p  = std::clamp(pan[static_cast<size_t>(b)], 0.0f, 1.0f);
                        const float gL = std::sin((1.0f - p) * Dsp::HALF_PI_F);
                        const float gR = std::sin(p * Dsp::HALF_PI_F);
                        for (int i = 0; i < subN; ++i)
                        {
                            outL[off + i] += tmpL[i] * gL;
                            outR[off + i] += tmpR[i] * gR;
                        }
                    }
                    off += subN;
                }
                while (nextEv < evQ.count)
                {
                    TransportSync::dispatchEvent(voices, evQ.events[static_cast<size_t>(nextEv)]);
                    ++nextEv;
                }

                if (pass == 1)
                {
                    for (int i = 0; i < n; ++i)
                    {
                        outL[i] = std::tanh(outL[i]);
                        outR[i] = std::tanh(outR[i]);
                    }
                    outBuf.copyFrom(0, pos, scratch, 0, 0, n);
                    outBuf.copyFrom(1, pos, scratch, 1, 0, n);
                }
                pos += n;
            }
        }

        static std::atomic<uint32_t> wavExportSeq { 0 };
        const uint32_t uid = ++wavExportSeq;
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

    // Export all 8 individual stereo bus stems (01_KICK..08_BASS2) + optional active Sampler A/B stems
    // (09_SAMPLER_A, 10_SAMPLER_B) as 24-bit 4-bar seamless WAV loops.
    inline int exportStems4Bars(const Sequencer& srcSeq,
                                juce::AudioProcessorValueTreeState& apvts,
                                float bpm,
                                double sampleRate,
                                const juce::File& targetDir,
                                const ChaosSampleBus* srcChaosA = nullptr,
                                const ChaosSampleBus* srcChaosB = nullptr,
                                const BeatLfoBank* srcLfo = nullptr,
                                const ChannelInsertFx* srcFx = nullptr,
                                const SlotOneShotFx* srcSlotFx = nullptr,
                                const std::array<std::atomic<bool>, 2>* srcSamplerMute = nullptr,
                                const std::array<std::atomic<bool>, 2>* srcSamplerSolo = nullptr)
    {
        if (!targetDir.isDirectory() && !targetDir.createDirectory())
            return 0;

        const double safeBpm = std::clamp(static_cast<double>(bpm), 40.0, 240.0);
        const double sr = (sampleRate >= 22050.0) ? sampleRate : 44100.0;
        const int totalSamples = static_cast<int>(std::ceil((16.0 * 60.0 / safeBpm) * sr));
        constexpr int blockSize = 512;

        Sequencer seq;
        Scenes::Snapshot snap;
        Scenes::capture(snap, srcSeq);
        Scenes::apply(snap, seq);
        seq.acidScale.store(srcSeq.acidScale.load(std::memory_order_relaxed), std::memory_order_relaxed);
        for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
        {
            seq.mute[static_cast<size_t>(ch)].store(srcSeq.mute[static_cast<size_t>(ch)].load(std::memory_order_relaxed), std::memory_order_relaxed);
            seq.solo[static_cast<size_t>(ch)].store(srcSeq.solo[static_cast<size_t>(ch)].load(std::memory_order_relaxed), std::memory_order_relaxed);
            seq.autoVar[static_cast<size_t>(ch)].store(srcSeq.autoVar[static_cast<size_t>(ch)].load(std::memory_order_relaxed), std::memory_order_relaxed);
        }

        const bool smpMuteA = srcSamplerMute ? (*srcSamplerMute)[0].load(std::memory_order_relaxed) : false;
        const bool smpMuteB = srcSamplerMute ? (*srcSamplerMute)[1].load(std::memory_order_relaxed) : false;
        const bool smpSoloA = srcSamplerSolo ? (*srcSamplerSolo)[0].load(std::memory_order_relaxed) : false;
        const bool smpSoloB = srcSamplerSolo ? (*srcSamplerSolo)[1].load(std::memory_order_relaxed) : false;
        const bool anySmpSolo = smpSoloA || smpSoloB;
        const bool anyGlobalSolo = anySmpSolo || seq.anyChannelSolo();
        const bool smpAudA = anyGlobalSolo ? (smpSoloA && !smpMuteA) : !smpMuteA;
        const bool smpAudB = anyGlobalSolo ? (smpSoloB && !smpMuteB) : !smpMuteB;

        BeatLfoBank lfoCopy;
        if (srcLfo != nullptr)
        {
            for (int ch = 0; ch < BeatLfoBank::NUM_CH; ++ch)
            {
                const auto& sc = srcLfo->channels[BeatLfoBank::idx(ch)];
                auto& dc = lfoCopy.channels[BeatLfoBank::idx(ch)];
                dc.enabled.store(sc.enabled.load(std::memory_order_relaxed), std::memory_order_relaxed);
                dc.rateIdx.store(sc.rateIdx.load(std::memory_order_relaxed), std::memory_order_relaxed);
                dc.waveIdx.store(sc.waveIdx.load(std::memory_order_relaxed), std::memory_order_relaxed);
                dc.targetIdx.store(sc.targetIdx.load(std::memory_order_relaxed), std::memory_order_relaxed);
                dc.depth.store(sc.depth.load(std::memory_order_relaxed), std::memory_order_relaxed);
            }
        }

        VoiceBank voices(apvts);
        voices.prepare(sr);
        voices.setActiveBpm(static_cast<float>(safeBpm));
        voices.setKickAudible(seq.isChannelAudible(OsbBus::KICK, anySmpSolo));
        if (srcLfo != nullptr) voices.setLfoBank(&lfoCopy);

        ChannelInsertFx fxCopy;
        fxCopy.prepare(sr);
        if (srcFx != nullptr)
        {
            fxCopy.setMask(0, srcFx->getMask(0));
            fxCopy.setMask(1, srcFx->getMask(1));
        }

        SlotOneShotFx slotFxCopy;
        slotFxCopy.prepare(sr);
        if (srcSlotFx != nullptr)
        {
            for (int s = 0; s < SlotOneShotFx::NUM_SLOTS; ++s)
            {
                const auto& sc = srcSlotFx->config[static_cast<size_t>(s)];
                auto& dc = slotFxCopy.config[static_cast<size_t>(s)];
                dc.type.store(sc.type.load(std::memory_order_relaxed), std::memory_order_relaxed);
                dc.mode.store(sc.mode.load(std::memory_order_relaxed), std::memory_order_relaxed);
                dc.mix.store(sc.mix.load(std::memory_order_relaxed), std::memory_order_relaxed);
                dc.param.store(sc.param.load(std::memory_order_relaxed), std::memory_order_relaxed);
            }
        }
        const int activeAcidScale = seq.acidScale.load(std::memory_order_relaxed);
        const int oneShotStepSamples = std::max(64, static_cast<int>(std::lround((15.0 / safeBpm) * sr)));

        const bool tightMode = apvts.getRawParameterValue(ParamId::TIGHT)->load() > 0.5f;
        const float xoAlpha = 1.0f - static_cast<float>(std::exp(-Dsp::TWO_PI * (tightMode ? 150.0 : 300.0) / sr));
        std::array<float, OsbBus::COUNT> xoLpL {}, xoLpR {};

        const bool chaosAOn    = apvts.getRawParameterValue(ParamId::CHAOS_ENABLE)->load() > 0.5f;
        const bool chaosBOn    = apvts.getRawParameterValue(ParamId::CHAOS_B_ENABLE)->load() > 0.5f;
        const bool chaosAClean = apvts.getRawParameterValue(ParamId::CHAOS_CLEAN)->load() > 0.5f;
        const bool chaosADuck  = apvts.getRawParameterValue(ParamId::CHAOS_DUCK)->load() > 0.5f;
        const bool chaosBClean = apvts.getRawParameterValue(ParamId::CHAOS_B_CLEAN)->load() > 0.5f;
        const bool chaosBDuck  = apvts.getRawParameterValue(ParamId::CHAOS_B_DUCK)->load() > 0.5f;
        const int   chaosABank  = static_cast<int>(apvts.getRawParameterValue(ParamId::CHAOS_BANK)->load());
        const float chaosADens  = apvts.getRawParameterValue(ParamId::CHAOS_DENSITY)->load();
        const float chaosAGate  = apvts.getRawParameterValue(ParamId::CHAOS_GATE)->load();
        const float chaosAGrit  = apvts.getRawParameterValue(ParamId::CHAOS_GRIT)->load();
        const float chaosAPitch = apvts.getRawParameterValue(ParamId::CHAOS_PITCH)->load();
        const float chaosAVol   = apvts.getRawParameterValue(ParamId::CHAOS_VOL)->load();
        const int   chaosBBank  = static_cast<int>(apvts.getRawParameterValue(ParamId::CHAOS_B_BANK)->load());
        const float chaosBDens  = apvts.getRawParameterValue(ParamId::CHAOS_B_DENSITY)->load();
        const float chaosBGate  = apvts.getRawParameterValue(ParamId::CHAOS_B_GATE)->load();
        const float chaosBGrit  = apvts.getRawParameterValue(ParamId::CHAOS_B_GRIT)->load();
        const float chaosBPitch = apvts.getRawParameterValue(ParamId::CHAOS_B_PITCH)->load();
        const float chaosBVol   = apvts.getRawParameterValue(ParamId::CHAOS_B_VOL)->load();

        auto copySamplerState = [&](ChaosSampleBus& dst, const ChaosSampleBus* src) -> bool {
            dst.prepare(sr);
            bool anyPadActive = false;
            if (src != nullptr)
            {
                dst.loopMode.store(src->loopMode.load(std::memory_order_relaxed), std::memory_order_relaxed);
                dst.userReverse.store(src->userReverse.load(std::memory_order_relaxed), std::memory_order_relaxed);
                dst.sliceStartNorm.store(src->sliceStartNorm.load(std::memory_order_relaxed), std::memory_order_relaxed);
                const auto customDeckPath = src->getCustomFilePath();
                if (customDeckPath.isNotEmpty())
                {
                    juce::File f(customDeckPath);
                    if (f.existsAsFile()) dst.loadCustomFile(f);
                }
                for (int p = 0; p < ChaosSampleBus::NUM_PADS; ++p)
                {
                    const auto& sp = src->pads[static_cast<size_t>(p)];
                    auto& dp = dst.pads[static_cast<size_t>(p)];
                    const int savedBank = sp.bankIdx.load(std::memory_order_relaxed);
                    dp.bankIdx.store(savedBank, std::memory_order_relaxed);
                    dp.loopEnabled.store(sp.loopEnabled.load(std::memory_order_relaxed), std::memory_order_relaxed);
                    dp.reverse.store(sp.reverse.load(std::memory_order_relaxed), std::memory_order_relaxed);
                    const bool padMuted = sp.muted.load(std::memory_order_relaxed);
                    dp.muted.store(padMuted, std::memory_order_relaxed);
                    dp.gain.store(sp.gain.load(std::memory_order_relaxed), std::memory_order_relaxed);
                    dp.pitchSemis.store(sp.pitchSemis.load(std::memory_order_relaxed), std::memory_order_relaxed);
                    dp.pan.store(sp.pan.load(std::memory_order_relaxed), std::memory_order_relaxed);
                    dp.sliceStart.store(sp.sliceStart.load(std::memory_order_relaxed), std::memory_order_relaxed);
                    dp.sliceEnd.store(sp.sliceEnd.load(std::memory_order_relaxed), std::memory_order_relaxed);
                    dp.attackMs.store(sp.attackMs.load(std::memory_order_relaxed), std::memory_order_relaxed);
                    dp.decayNorm.store(sp.decayNorm.load(std::memory_order_relaxed), std::memory_order_relaxed);
                    dp.chokeGroup.store(sp.chokeGroup.load(std::memory_order_relaxed), std::memory_order_relaxed);
                    const uint16_t pat = sp.seqPattern.load(std::memory_order_relaxed);
                    dp.seqPattern.store(pat, std::memory_order_relaxed);
                    const auto padWavPath = src->getPadCustomFilePath(p);
                    if (padWavPath.isNotEmpty())
                    {
                        juce::File pf(padWavPath);
                        if (pf.existsAsFile())
                            dst.loadPadCustomFile(p, pf, /*selectCustomBank=*/savedBank == ChaosSampleBus::CUSTOM_BANK_IDX);
                    }
                    if (!padMuted && (pat != 0u || (src->isPadPlaying(p) && sp.loopEnabled.load(std::memory_order_relaxed))))
                    {
                        anyPadActive = true;
                        if (src->isPadPlaying(p) && sp.loopEnabled.load(std::memory_order_relaxed))
                            dst.triggerPad(p);
                    }
                }
            }
            return anyPadActive;
        };

        ChaosSampleBus busA, busB;
        const bool padsAActive = copySamplerState(busA, srcChaosA);
        const bool padsBActive = copySamplerState(busB, srcChaosB);
        const bool renderA = smpAudA && (chaosAOn || padsAActive) && chaosAVol > 0.001f;
        const bool renderB = smpAudB && (chaosBOn || padsBActive) && chaosBVol > 0.001f;

        std::array<int, Sequencer::NUM_CHANNELS> lastSteps;
        lastSteps.fill(-1);
        std::array<int, Sequencer::NUM_CHANNELS> pendingMidi;
        pendingMidi.fill(-1);
        int64_t prevBar = -1;
        uint32_t rng = 0xC0FFEE42u;
        double ppq = 0.0;
        VisualState vis;
        std::array<Scenes::Snapshot, Scenes::COUNT> dummyScenes;
        for (auto& sc : dummyScenes) sc = snap;

        const float swing = apvts.getRawParameterValue(ParamId::SWING)->load();
        std::array<float, OsbBus::COUNT> vol {}, pan {};
        for (int b = 0; b < OsbBus::COUNT; ++b)
        {
            vol[static_cast<size_t>(b)] = apvts.getRawParameterValue(ParamId::vol(b))->load();
            pan[static_cast<size_t>(b)] = apvts.getRawParameterValue(ParamId::pan(b))->load();
        }

        std::array<juce::AudioBuffer<float>, OsbBus::COUNT> stems;
        for (int b = 0; b < OsbBus::COUNT; ++b)
        {
            stems[static_cast<size_t>(b)].setSize(2, totalSamples);
            stems[static_cast<size_t>(b)].clear();
        }
        juce::AudioBuffer<float> stemSamplerA, stemSamplerB;
        if (renderA) { stemSamplerA.setSize(2, totalSamples); stemSamplerA.clear(); }
        if (renderB) { stemSamplerB.setSize(2, totalSamples); stemSamplerB.clear(); }

        // Cap global step strictly < 64 in BOTH Pass 0 and Pass 1 so neither fractional-sample BPMs
        // nor negative step-0 micro-timing ever double-trigger Beat 1 at the loop boundary.
        const double ppqPerSmp = safeBpm / (60.0 * sr);
        float tmpL[blockSize], tmpR[blockSize], samplerDuckBuf[blockSize];
        for (int pass = 0; pass < 2; ++pass)
        {
            // Align Pass 1 cleanly to Bar 0 Beat 1 while preserving warmed FX/reverb/delay tails from Pass 0
            if (pass == 1)
            {
                ppq = 0.0;
                lastSteps.fill(-1);
                prevBar = -1;
            }
            const int passLen = totalSamples;
            int pos = 0;
            while (pos < passLen)
            {
                const int n = std::min(blockSize, passLen - pos);
                const double blockStartPpq = ppq;
                TransportSync::EventQueue evQ;
                TransportSync::process(nullptr, seq, voices, lastSteps, prevBar, swing,
                                       dummyScenes.data(), snap, rng, nullptr, pendingMidi,
                                       vis, nullptr, 0.0f, 0.0f,
                                       true, ppq, static_cast<float>(safeBpm), sr, n, &evQ,
                                       nullptr, nullptr, nullptr, nullptr, /*maxGlobalStepExclusive=*/64, anySmpSolo);
                if (srcLfo != nullptr) lfoCopy.update(blockStartPpq);
                busA.consumeManualTrigger(chaosABank);
                busB.consumeManualTrigger(chaosBBank);
                slotFxCopy.consumeUiTriggers(static_cast<float>(safeBpm));

                const int64_t cBar = seq.currentBar.load(std::memory_order_relaxed);
                bool dummyThrow = false;

                auto handleEvent = [&](const TransportSync::ScheduledEvent& ev) {
                    if (ev.type == TransportSync::ScheduledEvent::Type::ChaosStep)
                    {
                        if (renderA) busA.onPadSeqStep(ev.note, cBar, chaosAGate, &rng);
                        if (renderB) busB.onPadSeqStep(ev.note, cBar, chaosBGate, &rng);
                        if (renderA && chaosAOn) busA.onStep(ev.note, cBar, false, chaosABank, chaosADens, chaosAGate, chaosAPitch, rng, dummyThrow);
                        if (renderB && chaosBOn) busB.onStep(ev.note, cBar, false, chaosBBank, chaosBDens, chaosBGate, chaosBPitch, rng, dummyThrow);
                    }
                    else if (ev.type == TransportSync::ScheduledEvent::Type::FxOneShot)
                    {
                        slotFxCopy.triggerOneShot(ev.ch, oneShotStepSamples);
                    }
                    else
                    {
                        TransportSync::dispatchEvent(voices, ev);
                    }
                };

                int nextEv = 0;
                for (int off = 0; off < n; )
                {
                    while (nextEv < evQ.count && evQ.events[static_cast<size_t>(nextEv)].sampleOffset <= off)
                    {
                        handleEvent(evQ.events[static_cast<size_t>(nextEv)]);
                        ++nextEv;
                    }
                    int split = n;
                    if (nextEv < evQ.count)
                        split = std::min(split, evQ.events[static_cast<size_t>(nextEv)].sampleOffset);
                    const int subN = std::max(1, split - off);
                    const double subPpq = blockStartPpq + static_cast<double>(off) * ppqPerSmp;

                    for (int b = 0; b < OsbBus::COUNT; ++b)
                    {
                        const bool audible = seq.isChannelAudible(b, anySmpSolo);
                        const bool tailAlive = fxCopy.hasAudibleTail(b) || slotFxCopy.hasAudibleTail(b);
                        if (!audible && !tailAlive)
                        {
                            if (b >= OsbBus::TOM)
                                voices.renderBus(b, tmpL, tmpR, subN, 0.0f);
                            fxCopy.advanceRampsWhenIdle(b, subN);
                            slotFxCopy.advanceRampsWhenIdle(b, subN);
                            continue;
                        }
                        std::memset(tmpL, 0, static_cast<size_t>(subN) * sizeof(float));
                        std::memset(tmpR, 0, static_cast<size_t>(subN) * sizeof(float));
                        if (audible)
                            voices.renderBus(b, tmpL, tmpR, subN, 1.0f);
                        else if (b >= OsbBus::TOM)
                        {
                            voices.renderBus(b, tmpL, tmpR, subN, 0.0f);
                            std::memset(tmpL, 0, static_cast<size_t>(subN) * sizeof(float));
                            std::memset(tmpR, 0, static_cast<size_t>(subN) * sizeof(float));
                        }

                        const float chVol = audible ? vol[static_cast<size_t>(b)] : 0.0f;
                        const float p  = std::clamp(pan[static_cast<size_t>(b)], 0.0f, 1.0f);
                        const float gL = std::sin((1.0f - p) * Dsp::HALF_PI_F);
                        const float gR = std::sin(p * Dsp::HALF_PI_F);
                        const size_t bi = static_cast<size_t>(b);
                        for (int i = 0; i < subN; ++i)
                        {
                            float mono = tmpL[i];
                            fxCopy.processPreFaderMono(b, mono);
                            mono *= chVol;
                            float sL = mono * gL;
                            float sR = mono * gR;
                            xoLpL[bi] += xoAlpha * (sL - xoLpL[bi]);
                            xoLpR[bi] += xoAlpha * (sR - xoLpR[bi]);
                            const float loMono = 0.5f * (xoLpL[bi] + xoLpR[bi]);
                            sL = loMono + (sL - xoLpL[bi]);
                            sR = loMono + (sR - xoLpR[bi]);
                            fxCopy.processSample(b, sL, sR, static_cast<float>(safeBpm), subPpq + static_cast<double>(i) * ppqPerSmp, /*postFaderOnly=*/true);
                            slotFxCopy.processSample(b, sL, sR, static_cast<float>(safeBpm), activeAcidScale);
                            tmpL[i] = std::isfinite(sL) ? std::clamp(sL, -1.0f, 1.0f) : 0.0f;
                            tmpR[i] = std::isfinite(sR) ? std::clamp(sR, -1.0f, 1.0f) : 0.0f;
                        }
                        if (pass == 1)
                        {
                            float* dstL = stems[bi].getWritePointer(0, pos + off);
                            float* dstR = stems[bi].getWritePointer(1, pos + off);
                            std::memcpy(dstL, tmpL, static_cast<size_t>(subN) * sizeof(float));
                            std::memcpy(dstR, tmpR, static_cast<size_t>(subN) * sizeof(float));
                        }
                    }

                    for (int i = 0; i < subN; ++i)
                    {
                        (void) voices.tickFxDuck();
                        samplerDuckBuf[i] = voices.tickSamplerDuck();
                    }

                    if (renderA)
                    {
                        float* dstL = (pass == 1) ? stemSamplerA.getWritePointer(0, pos + off) : nullptr;
                        float* dstR = (pass == 1) ? stemSamplerA.getWritePointer(1, pos + off) : nullptr;
                        for (int i = 0; i < subN; ++i)
                        {
                            float cL = 0.0f, cR = 0.0f;
                            busA.process(cL, cR, chaosAGrit, chaosAVol, chaosADuck ? samplerDuckBuf[i] : 1.0f, chaosAPitch, chaosAOn, chaosAClean);
                            slotFxCopy.processSample(OsbBus::COUNT + 0, cL, cR, static_cast<float>(safeBpm), activeAcidScale);
                            if (pass == 1)
                            {
                                dstL[i] = std::isfinite(cL) ? std::clamp(cL, -1.0f, 1.0f) : 0.0f;
                                dstR[i] = std::isfinite(cR) ? std::clamp(cR, -1.0f, 1.0f) : 0.0f;
                            }
                        }
                    }
                    if (renderB)
                    {
                        float* dstL = (pass == 1) ? stemSamplerB.getWritePointer(0, pos + off) : nullptr;
                        float* dstR = (pass == 1) ? stemSamplerB.getWritePointer(1, pos + off) : nullptr;
                        for (int i = 0; i < subN; ++i)
                        {
                            float cL = 0.0f, cR = 0.0f;
                            busB.process(cL, cR, chaosBGrit, chaosBVol, chaosBDuck ? samplerDuckBuf[i] : 1.0f, chaosBPitch, chaosBOn, chaosBClean);
                            slotFxCopy.processSample(OsbBus::COUNT + 1, cL, cR, static_cast<float>(safeBpm), activeAcidScale);
                            if (pass == 1)
                            {
                                dstL[i] = std::isfinite(cL) ? std::clamp(cL, -1.0f, 1.0f) : 0.0f;
                                dstR[i] = std::isfinite(cR) ? std::clamp(cR, -1.0f, 1.0f) : 0.0f;
                            }
                        }
                    }
                    off += subN;
                }
                while (nextEv < evQ.count)
                {
                    handleEvent(evQ.events[static_cast<size_t>(nextEv)]);
                    ++nextEv;
                }
                pos += n;
            }
        }

        static constexpr const char* kStemNames[OsbBus::COUNT] = {
            "01_KICK", "02_SNARE", "03_HATS", "04_TOM",
            "05_PERC1", "06_PERC2", "07_BASS1", "08_BASS2"
        };
        juce::WavAudioFormat wav;
        int written = 0;
        const int bpmInt = static_cast<int>(std::round(safeBpm));
        auto writeStem = [&](const char* stemName, const juce::AudioBuffer<float>& buf) {
            const auto outFile = targetDir.getChildFile(
                juce::String(stemName) + "_" + juce::String(bpmInt) + "bpm.wav");
            juce::TemporaryFile tmpOut(outFile);
            bool writeOk = false;
            if (auto stream = std::unique_ptr<juce::OutputStream>(tmpOut.getFile().createOutputStream()))
            {
                const auto opts = juce::AudioFormatWriterOptions{}
                                      .withSampleRate(sr)
                                      .withNumChannels(2)
                                      .withBitsPerSample(24);
                if (auto writer = wav.createWriterFor(stream, opts))
                    writeOk = writer->writeFromAudioSampleBuffer(buf, 0, totalSamples);
            }
            if (writeOk && tmpOut.overwriteTargetFileWithTemporary())
                ++written;
        };

        for (int b = 0; b < OsbBus::COUNT; ++b)
            writeStem(kStemNames[b], stems[static_cast<size_t>(b)]);
        if (renderA) writeStem("09_SAMPLER_A", stemSamplerA);
        if (renderB) writeStem("10_SAMPLER_B", stemSamplerB);
        return written;
    }
} // namespace LoopExporter
