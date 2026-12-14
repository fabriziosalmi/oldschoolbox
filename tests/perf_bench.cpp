// Offline performance bench + bit-identity fingerprint.
//
// Renders a fixed, busy session (all 8 channels, chaos bus, Spiral latched,
// delay, reverb, comp, drive, DJ filter off-centre) at a fixed buffer size and
// reports:
//   - per-block processBlock time (median, p99, max) in microseconds
//   - real-time CPU load (render time / audio time)
//   - heap allocations made inside processBlock (operator new counter)
//   - a 64-bit FNV-1a hash of every output float, to prove bit-identity
//
// Usage: perf_bench [seconds=60] [blockSize=512] [sampleRate=44100] [midiOut=0]
// Exit code is 0; the hash and numbers are the evidence, compared across commits.

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <vector>
#if defined(__APPLE__)
#include <dlfcn.h>
#endif
#if defined(_WIN32)
#include <malloc.h>
#endif
#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "core/ParamIds.h"

namespace
{
thread_local bool     gCounting = false;
std::atomic<uint64_t> gAllocs   { 0 };
} // namespace

void* operator new(std::size_t n)
{
    if (gCounting) gAllocs.fetch_add(1, std::memory_order_relaxed);
    if (void* p = std::malloc(n == 0 ? 1 : n)) return p;
    throw std::bad_alloc();
}
void* operator new[](std::size_t n) { return operator new(n); }
void* operator new(std::size_t n, const std::nothrow_t&) noexcept
{
    if (gCounting) gAllocs.fetch_add(1, std::memory_order_relaxed);
    return std::malloc(n == 0 ? 1 : n);
}
void* operator new[](std::size_t n, const std::nothrow_t& t) noexcept { return operator new(n, t); }
void* operator new(std::size_t n, std::align_val_t a)
{
    if (gCounting) gAllocs.fetch_add(1, std::memory_order_relaxed);
    const std::size_t align = std::max<std::size_t>(sizeof(void*), static_cast<std::size_t>(a));
    const std::size_t sz    = (n == 0 ? 1 : n);
#if defined(_WIN32)
    void* p = _aligned_malloc(sz, align);
    if (!p) throw std::bad_alloc();
    return p;
#else
    void* p = nullptr;
    if (posix_memalign(&p, align, sz) != 0) throw std::bad_alloc();
    return p;
#endif
}
void* operator new[](std::size_t n, std::align_val_t a) { return operator new(n, a); }
void* operator new(std::size_t n, std::align_val_t a, const std::nothrow_t&) noexcept
{
    try { return operator new(n, a); } catch (...) { return nullptr; }
}
#if defined(_WIN32)
void  operator delete(void* p, std::align_val_t) noexcept { _aligned_free(p); }
void  operator delete[](void* p, std::align_val_t) noexcept { _aligned_free(p); }
void  operator delete(void* p, std::size_t, std::align_val_t) noexcept { _aligned_free(p); }
#else
void  operator delete(void* p, std::align_val_t) noexcept { std::free(p); }
void  operator delete[](void* p, std::align_val_t) noexcept { std::free(p); }
void  operator delete(void* p, std::size_t, std::align_val_t) noexcept { std::free(p); }
#endif
void  operator delete(void* p, const std::nothrow_t&) noexcept { std::free(p); }
void  operator delete[](void* p, const std::nothrow_t&) noexcept { std::free(p); }
void  operator delete(void* p) noexcept { std::free(p); }
void  operator delete[](void* p) noexcept { std::free(p); }
void  operator delete(void* p, std::size_t) noexcept { std::free(p); }
void  operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace
{
void setParam(OldSchoolBoxProcessor& p, const char* id, float value)
{
    auto* param = p.apvts.getParameter(id);
    if (param == nullptr) { std::fprintf(stderr, "missing param %s\n", id); std::exit(2); }
    param->setValueNotifyingHost(param->convertTo0to1(value));
}

void setupBusySession(OldSchoolBoxProcessor& p, double sr, int block)
{
    p.prepareToPlay(sr, block);
    static const uint16_t pats[Sequencer::NUM_CHANNELS] = {
        0x1111, // kick four on the floor
        0x1010, // snare 2 and 4
        0xFFFF, // hats 16ths
        0x0880, // tom
        0x2492, // perc1
        0x4924, // perc2
        0xAAAA, // bass1 offbeats
        0xB6DB, // bass2 busy acid
    };
    for (int ch = 0; ch < Sequencer::NUM_CHANNELS; ++ch)
    {
        p.sequencer.setPattern(ch, pats[ch]);
        p.sequencer.setPatternLength(ch, 16);
        p.sequencer.mute[static_cast<size_t>(ch)].store(false);
        p.sequencer.solo[static_cast<size_t>(ch)].store(false);
        p.sequencer.humanize[static_cast<size_t>(ch)].store(false);
        p.sequencer.autoVar[static_cast<size_t>(ch)].store(false);
    }
    p.sequencer.setBassAccentPattern(1, 0x8888);
    p.sequencer.setBassSlidePattern(1, 0x4444);
    setParam(p, ParamId::AUTO_ENABLE, 0.0f);
    setParam(p, ParamId::CHAOS_ENABLE, 1.0f);
    setParam(p, ParamId::CHAOS_DENSITY, 0.6f);
    setParam(p, ParamId::CHAOS_B_ENABLE, 1.0f);
    setParam(p, ParamId::CHAOS_B_DENSITY, 0.5f);
    setParam(p, ParamId::DELAY_MIX, 0.35f);
    setParam(p, ParamId::REVERB_MIX, 0.30f);
    setParam(p, ParamId::COMP_AMOUNT, 0.5f);
    setParam(p, ParamId::MASTER_DRIVE, 0.4f);
    setParam(p, ParamId::MASTER_CLIP, 0.45f);
    setParam(p, ParamId::DJ_FILTER, -0.3f);
    setParam(p, ParamId::BASS2_RESO, 0.85f);
    setParam(p, ParamId::TIGHT, 1.0f);
    setParam(p, ParamId::MONO_SUB, 1.0f);
    setParam(p, ParamId::XY_HOLD, 1.0f);
    setParam(p, ParamId::XY_MODE, 1.0f); // Dub
    p.channelFx.setMask(0, 0x5B);        // Kick/Snare/Tom/Perc1/Bass1 FX1 active
    p.slotFx.config[OsbBus::SNARE].type.store(SlotOneShotFx::DubThrow, std::memory_order_release);
    p.slotFx.config[OsbBus::SNARE].mode.store(SlotOneShotFx::Latch, std::memory_order_release);
    p.spiralFx.toggleLatch();
    p.currentBpm.store(140.0f);
    p.internalPlay.store(true);
}
} // namespace

// Optional system-wide malloc counter (macOS, DYLD_INSERT_LIBRARIES=libmalloc_count.dylib).
// JUCE allocates through malloc/realloc, which the operator new counter cannot see.
using CountSet = void (*)(int);
using CountGet = unsigned long long (*)();
static CountSet mallocCountSet = nullptr;
static CountGet mallocCountGet = nullptr;

int main(int argc, char** argv)
{
#if defined(__APPLE__)
    mallocCountSet = reinterpret_cast<CountSet>(dlsym(RTLD_DEFAULT, "osb_malloc_count_set"));
    mallocCountGet = reinterpret_cast<CountGet>(dlsym(RTLD_DEFAULT, "osb_malloc_count_get"));
#endif
    juce::ScopedJuceInitialiser_GUI juceInit;
    const double seconds = argc > 1 ? std::atof(argv[1]) : 60.0;
    const int    block   = argc > 2 ? std::atoi(argv[2]) : 512;
    const double sr      = argc > 3 ? std::atof(argv[3]) : 44100.0;
    const int    blocks  = static_cast<int>(seconds * sr / block);

    auto owner = std::make_unique<OldSchoolBoxProcessor>();
    auto& p = *owner;
    setupBusySession(p, sr, block);
    if (argc > 4 && std::atoi(argv[4]) != 0) setParam(p, ParamId::MIDI_OUT, 1.0f);

    juce::AudioBuffer<float> buf(2, block);
    juce::MidiBuffer midi;
    midi.ensureSize(2048);
    std::vector<double> us;
    us.reserve(static_cast<size_t>(blocks));
    uint64_t hash = 1469598103934665603ull;
    FILE* dump = (argc > 5) ? std::fopen(argv[5], "wb") : nullptr;

    for (int b = 0; b < blocks; ++b)
    {
        buf.clear();
        midi.clear();
        gCounting = true;
        if (mallocCountSet) mallocCountSet(1);
        const auto t0 = std::chrono::steady_clock::now();
        p.processBlock(buf, midi);
        const auto t1 = std::chrono::steady_clock::now();
        if (mallocCountSet) mallocCountSet(0);
        gCounting = false;
        us.push_back(std::chrono::duration<double, std::micro>(t1 - t0).count());
        for (int c = 0; c < 2; ++c)
        {
            const auto* d = reinterpret_cast<const unsigned char*>(buf.getReadPointer(c));
            for (size_t i = 0; i < static_cast<size_t>(block) * sizeof(float); ++i)
                hash = (hash ^ d[i]) * 1099511628211ull;
            if (dump) std::fwrite(buf.getReadPointer(c), sizeof(float), static_cast<size_t>(block), dump);
        }
    }

    if (dump) std::fclose(dump);
    std::vector<double> sorted = us;
    std::sort(sorted.begin(), sorted.end());
    double total = 0.0;
    for (double v : us) total += v;
    const double audioUs = seconds * 1.0e6;
    const double blockUs = block / sr * 1.0e6;
    std::printf("perf_bench sr=%.0f block=%d seconds=%.1f blocks=%d\n", sr, block, seconds, blocks);
    std::printf("  block time us: median=%.1f p99=%.1f max=%.1f (budget %.1f)\n",
                sorted[sorted.size() / 2], sorted[sorted.size() * 99 / 100], sorted.back(), blockUs);
    std::printf("  rt load: %.2f%%\n", 100.0 * total / audioUs);
    std::printf("  allocations inside processBlock: %llu\n", static_cast<unsigned long long>(gAllocs.load()));
    if (mallocCountGet)
        std::printf("  malloc/calloc/realloc inside processBlock: %llu\n", mallocCountGet());
    else
        std::printf("  malloc counter: not loaded (run with DYLD_INSERT_LIBRARIES=build/libmalloc_count.dylib)\n");
    std::printf("  output hash: %016llx\n", static_cast<unsigned long long>(hash));
    return 0;
}
