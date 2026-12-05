// M11 robustness: zero audio-thread allocations, every SPEC §17 sample rate / block size (fixed, 1-sample
// and variable) renders bit-identically, and the engine survives abuse (huge blocks, rate changes, resets).
#include <catch2/catch_test_macros.hpp>
#include "TestUtils.h"
#include <atomic>
#include <cstdlib>
#include <new>
#include <random>
using namespace additive::dsp;
using namespace testutil;
using namespace additive::analysis;

// ---------------------------------------------------------------- allocation hook
// Replaces the global allocator for this test binary; counts only while g_countAllocs is set.
namespace {
std::atomic<long> g_allocs{ 0 };
std::atomic<bool> g_countAllocs{ false };
inline void* countedAlloc(std::size_t n) { if (g_countAllocs.load(std::memory_order_relaxed)) g_allocs.fetch_add(1, std::memory_order_relaxed); if (void* p = std::malloc(n ? n : 1)) return p; throw std::bad_alloc(); }
}
void* operator new(std::size_t n) { return countedAlloc(n); }
void* operator new[](std::size_t n) { return countedAlloc(n); }
void* operator new(std::size_t n, const std::nothrow_t&) noexcept { if (g_countAllocs.load()) g_allocs.fetch_add(1); return std::malloc(n ? n : 1); }
void* operator new[](std::size_t n, const std::nothrow_t&) noexcept { if (g_countAllocs.load()) g_allocs.fetch_add(1); return std::malloc(n ? n : 1); }
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace {
ParamValues everythingOn()
{
    ParamValues p = defaultParams();
    auto set = [&](P id, float v) { p[size_t(id)] = v; };
    set(P::osc2_on, 1.0f); set(P::noise_level, 0.2f); set(P::sub_level, 0.3f); set(P::mx_routing, 2.0f);
    for (int s = 0; s < 4; ++s) { const size_t b = size_t(offsetParam(P::mx1_type, s, kSlotStride)); p[b] = float(1 + s * 3); p[b + 1] = 18.0f; p[b + 2] = 0.2f; }
    set(P::f1_cutoff, 2000.0f); set(P::f1_res, 0.8f); set(P::f1_drive, 12.0f); set(P::f2_cutoff, 300.0f); set(P::f2_res, 0.6f); set(P::flt_routing, 1.0f); set(P::env3_amount, 0.5f);
    set(P::fb_amount, 0.6f);
    for (int l = 0; l < 3; ++l) { const size_t b = size_t(offsetParam(P::lfo1_shape, l, kLfoStride)); p[b] = float(l); p[b + 1] = 0.5f + float(l); p[b + 2] = float(l == 1); }
    const int dsts[6] = { 130, 11, 75, 7, 135, 186 };
    for (int m = 0; m < 6; ++m) { const size_t b = size_t(offsetParam(P::mod1_src, m, kModStride)); p[b] = float(4 + (m % 3)); p[b + 1] = float(dsts[m]); p[b + 2] = 0.3f; }
    set(P::cd_bypass, 0.0f); set(P::cd_drive, 12.0f); set(P::sq_depth, 0.7f); set(P::width, 1.3f);
    set(P::ch_bypass, 0.0f); set(P::ch_mix, 0.5f);
    set(P::dl_bypass, 0.0f); set(P::dl_mix, 0.4f); set(P::dl_feedback, 0.5f); set(P::dl_sync, 1.0f); set(P::dl_mode, 1.0f); set(P::dl_wow, 0.5f); set(P::dl_pingpong, 1.0f);
    set(P::rv_bypass, 0.0f); set(P::rv_mix, 0.3f);
    return p;
}

double maxAbsDiff(const std::vector<float>& a, const std::vector<float>& b)
{
    double d = 0.0; const size_t n = std::min(a.size(), b.size());
    for (size_t i = 0; i < n; ++i) d = std::max(d, double(std::fabs(a[i] - b[i])));
    return d;
}
}

TEST_CASE("M11: Synth::process and setParams never allocate on the audio thread")
{
    Synth synth; ParamValues p = everythingOn();
    const int block = 256; const double sr = 48000.0;
    synth.setParams(p); synth.prepare(sr, block);
    std::vector<float> L(size_t(block), 0.0f), R(size_t(block), 0.0f), sc(size_t(block), 0.1f);
    std::vector<MidiEvent> evs; evs.reserve(16);
    std::mt19937 rng(11);
    auto uni = [&](float lo, float hi) { return lo + (hi - lo) * float(rng() % 10000) / 9999.0f; };
    int held[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
    Transport tr; tr.playing = true; tr.ppqValid = true;
    g_allocs = 0;
    for (int b = 0; b < 600; ++b)   // ~3.2 s, every block: parameter churn incl. oversampling, FX bypass toggles, notes
    {
        p[size_t(P::mx_oversample)] = float(rng() % 4);
        p[size_t(P::mx_routing)] = float(rng() % 3);
        p[size_t(P::f1_cutoff)] = uni(20.0f, 20000.0f); p[size_t(P::dl_time)] = uni(1.0f, 2000.0f); p[size_t(P::dl_sync)] = float(rng() % 2);
        p[size_t(P::rv_size)] = uni(0.0f, 1.0f); p[size_t(P::rv_mode)] = float(rng() % 2); p[size_t(P::rv_decay)] = uni(0.2f, 20.0f);
        p[size_t(P::ch_bypass)] = float(rng() % 2); p[size_t(P::dl_bypass)] = float(rng() % 2); p[size_t(P::rv_bypass)] = float(rng() % 2);
        p[size_t(P::cd_bypass)] = float(rng() % 2); p[size_t(P::cd_type)] = float(rng() % 6); p[size_t(P::sq_depth)] = uni(0.0f, 1.0f); p[size_t(P::sq_position)] = float(rng() % 2);
        p[size_t(P::ext_mode)] = float(rng() % 2); p[size_t(P::ext_level)] = uni(0.0f, 1.0f);
        p[size_t(P::flt_routing)] = float(rng() % 3); p[size_t(P::flt_married)] = float(rng() % 2);
        for (int m = 0; m < 16; ++m) { const size_t s = size_t(offsetParam(P::mod1_src, m, kModStride)); p[s] = float(rng() % 18); p[s + 1] = float(rng() % 1024); p[s + 2] = uni(-1.0f, 1.0f); }
        evs.clear();
        for (int k = 0; k < 2; ++k)
        {
            const int slot = int(rng() % 8); MidiEvent e{}; e.sampleOffset = int(rng() % unsigned(block)); e.value = 0.8f;
            if (held[slot] >= 0) { e.type = MidiType::NoteOff; e.note = uint8_t(held[slot]); held[slot] = -1; }
            else { e.type = MidiType::NoteOn; e.note = uint8_t(24 + int(rng() % 84)); held[slot] = e.note; }
            evs.push_back(e);
        }
        if (b % 97 == 0) { MidiEvent e{}; e.type = MidiType::PitchBend; e.value = uni(-1.0f, 1.0f); evs.push_back(e); }
        if (b % 131 == 0) { MidiEvent e{}; e.type = MidiType::AllNotesOff; evs.push_back(e); for (auto& h : held) h = -1; }
        tr.bpm = 60.0 + double(b % 120); tr.ppq += block / sr * tr.bpm / 60.0;
        g_countAllocs = true;
        synth.setParams(p);
        synth.process(L.data(), R.data(), block, sc.data(), sc.data(), evs.data(), int(evs.size()), tr);
        if (b == 300) synth.reset();
        g_countAllocs = false;
    }
    CHECK(g_allocs.load() == 0);
}

TEST_CASE("M11: every SPEC §17 sample rate renders bit-identically at fixed, 1-sample and variable block sizes")
{
    const std::vector<Note> notes = { { 48, 0.0, 0.25, 0.9f }, { 55, 0.02, 0.2, 0.7f }, { 64, 0.05, 0.15, 0.8f } };
    for (double sr : { 44100.0, 48000.0, 88200.0, 96000.0, 192000.0 })
    {
        Synth a, b, c;
        RenderOpts fixed; fixed.sr = sr; fixed.dur = 0.3; fixed.block = 4096;
        RenderOpts one = fixed; one.block = 1;
        RenderOpts var = fixed; var.variableBlocks = true; var.seed = unsigned(sr);
        const auto xa = render(a, everythingOn(), notes, fixed), xb = render(b, everythingOn(), notes, one), xc = render(c, everythingOn(), notes, var);
        INFO("sr " << sr);
        CHECK(stats(xa).peak > 0.01);
        CHECK(maxAbsDiff(xa, xb) == 0.0);
        CHECK(maxAbsDiff(xa, xc) == 0.0);
        for (float v : xa) if (!std::isfinite(v)) { FAIL("non-finite output at sr " << sr); break; }
    }
}

TEST_CASE("M11: sample-rate change, re-prepare mid-note, reset and a block larger than prepared stay finite and silent-when-idle")
{
    Synth synth; ParamValues p = everythingOn();
    synth.setParams(p); synth.prepare(44100.0, 64);
    std::vector<float> L(8192, 0.0f), R(8192, 0.0f);
    MidiEvent on{}; on.type = MidiType::NoteOn; on.note = 60; on.value = 0.9f;
    Transport tr;
    synth.process(L.data(), R.data(), 64, nullptr, nullptr, &on, 1, tr);
    synth.prepare(192000.0, 1024);                                        // host changes rate mid-note: must not carry stale state
    for (int i = 0; i < 20; ++i) synth.process(L.data(), R.data(), 1024, nullptr, nullptr, nullptr, 0, tr);
    double peakAfterPrepare = 0.0; for (int i = 0; i < 1024; ++i) peakAfterPrepare = std::max(peakAfterPrepare, double(std::fabs(L[size_t(i)])));
    CHECK(peakAfterPrepare == 0.0);                                       // prepare() silences: nothing sounding after a re-prepare
    synth.process(L.data(), R.data(), 1024, nullptr, nullptr, &on, 1, tr);
    synth.process(L.data(), R.data(), 8192, nullptr, nullptr, nullptr, 0, tr);   // bigger than prepared: must clamp, not overrun
    bool finite = true; double peak = 0.0;
    for (int i = 0; i < 8192; ++i) { finite = finite && std::isfinite(L[size_t(i)]) && std::isfinite(R[size_t(i)]); peak = std::max(peak, double(std::fabs(L[size_t(i)]))); }
    CHECK(finite);
    CHECK(peak > 0.0);
    synth.reset();
    synth.process(L.data(), R.data(), 1024, nullptr, nullptr, nullptr, 0, tr);
    double tail = 0.0; for (int i = 0; i < 1024; ++i) tail = std::max(tail, double(std::fabs(L[size_t(i)])));
    CHECK(tail == 0.0);
}
