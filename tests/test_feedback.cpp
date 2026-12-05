// M7 acceptance: per-voice feedback loop (bounded at 110 %, no DC, no NaN), External In (Per-Voice gating,
// Thru with no notes held), block-size invariance with both engaged, and the latency the plugin reports.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "TestUtils.h"
#include "dsp/Oversampler.h"
#include <cmath>
#include <random>

using namespace additive::dsp;
using namespace additive::analysis;
using namespace testutil;

namespace {

ParamValues base()
{
    ParamValues p = defaultParams();
    p[size_t(P::con_bypass)] = 1.0f; p[size_t(P::env2_velocity)] = 0.0f;
    p[size_t(P::env2_attack)] = 0.002f; p[size_t(P::env2_release)] = 0.05f;
    p[size_t(P::osc1_shape)] = 0.5f;
    return p;
}

// Render with an optional sidechain sine, fixed or variable block sizes. Mono (L) result.
struct SideOpts { double sr = 48000.0; int block = 64; double dur = 1.0; double extHz = 0.0; float extLevel = 0.0f; bool variable = false; unsigned seed = 1; };
std::vector<float> renderSide(ParamValues p, const std::vector<Note>& notes, const SideOpts& o)
{
    Synth synth; synth.setParams(p); synth.prepare(o.sr, o.block); synth.setSafetyLimiter(false);
    const int total = int(o.dur * o.sr + 0.5);
    std::vector<float> L(size_t(total), 0.0f), R(size_t(total), 0.0f), scL(size_t(o.block), 0.0f), scR(size_t(o.block), 0.0f);
    struct Ev { int sample; MidiEvent e; }; std::vector<Ev> evs;
    for (auto& n : notes)
    {
        MidiEvent on; on.type = MidiType::NoteOn; on.note = uint8_t(n.note); on.value = n.vel;
        MidiEvent off; off.type = MidiType::NoteOff; off.note = uint8_t(n.note);
        evs.push_back({ int(n.start * o.sr), on }); evs.push_back({ int((n.start + n.len) * o.sr), off });
    }
    std::stable_sort(evs.begin(), evs.end(), [](auto& a, auto& b) { return a.sample < b.sample; });
    std::mt19937 rng(o.seed); int pos = 0; size_t ei = 0; std::vector<MidiEvent> blockEvs; Transport tr;
    while (pos < total)
    {
        int n = o.variable ? int(1 + rng() % unsigned(o.block)) : o.block; n = std::min(n, total - pos);
        blockEvs.clear();
        while (ei < evs.size() && evs[ei].sample < pos + n) { MidiEvent e = evs[ei].e; e.sampleOffset = std::max(0, evs[ei].sample - pos); blockEvs.push_back(e); ++ei; }
        for (int i = 0; i < n; ++i) scL[size_t(i)] = scR[size_t(i)] = o.extLevel * float(std::sin(2.0 * kPiD * o.extHz * double(pos + i) / o.sr));
        synth.setParams(p);
        synth.process(L.data() + pos, R.data() + pos, n, o.extHz > 0.0 ? scL.data() : nullptr, o.extHz > 0.0 ? scR.data() : nullptr,
                      blockEvs.data(), int(blockEvs.size()), tr);
        pos += n;
    }
    return L;
}

double peakOf(const std::vector<float>& x) { double m = 0.0; for (float v : x) m = std::max(m, double(std::fabs(v))); return m; }
double meanOf(const std::vector<float>& x) { double s = 0.0; for (float v : x) s += v; return x.empty() ? 0.0 : s / double(x.size()); }
bool allFinite(const std::vector<float>& x) { for (float v : x) if (!std::isfinite(v)) return false; return true; }

} // namespace

TEST_CASE("M7: feedback at 110 % stays bounded (peak < +6 dBFS, no DC, no NaN) for every tap / tone / polarity")
{
    for (int tap = 0; tap < 2; ++tap)
        for (int inv = 0; inv < 2; ++inv)
            for (float tone : { -1.0f, 0.0f, 1.0f })
            {
                ParamValues p = base();
                p[size_t(P::fb_amount)] = 1.1f; p[size_t(P::fb_tap)] = float(tap); p[size_t(P::fb_invert)] = float(inv); p[size_t(P::fb_tone)] = tone;
                p[size_t(P::mx1_type)] = 1.0f; p[size_t(P::mx1_drive)] = 12.0f;   // a saturating slot so the loop has something to run away through
                SideOpts o; o.dur = 2.0;
                auto y = renderSide(p, { { 48, 0.0, 1.5, 0.8f } }, o);
                auto sus = slice(y, o.sr, 0.5, 1.0);
                INFO("tap " << tap << " inv " << inv << " tone " << tone << ": peak " << peakOf(y) << " dc " << meanOf(sus));
                REQUIRE(allFinite(y));
                CHECK(peakOf(y) < 2.0);                        // +6 dBFS
                CHECK(std::fabs(meanOf(sus)) < 0.01);          // < -40 dBFS DC
                CHECK(stats(sus).rms > 0.01);     // it is actually doing something
            }
}

TEST_CASE("M7: feedback at 110 % into a self-oscillating filter is still bounded and finite")
{
    ParamValues p = base();
    p[size_t(P::fb_amount)] = 1.1f; p[size_t(P::fb_tap)] = 1.0f;
    p[size_t(P::f1_cutoff)] = 800.0f; p[size_t(P::f1_res)] = 1.2f; p[size_t(P::f1_drive)] = 24.0f;
    p[size_t(P::mx1_type)] = 3.0f; p[size_t(P::mx1_drive)] = 36.0f;
    SideOpts o; o.dur = 3.0;
    auto y = renderSide(p, { { 36, 0.0, 2.5, 1.0f } }, o);
    INFO("peak " << peakOf(y));
    REQUIRE(allFinite(y));
    CHECK(peakOf(y) < 10.0);
}

TEST_CASE("M7: feedback amount changes the sound and 0 % nulls against no feedback")
{
    ParamValues p = base(); p[size_t(P::mx1_type)] = 1.0f; p[size_t(P::mx1_drive)] = 12.0f;
    SideOpts o; o.dur = 1.0;
    auto dry = renderSide(p, { { 48, 0.0, 0.8, 0.8f } }, o);
    p[size_t(P::fb_amount)] = 0.0f; p[size_t(P::fb_tap)] = 1.0f;
    auto zero = renderSide(p, { { 48, 0.0, 0.8, 0.8f } }, o);
    p[size_t(P::fb_amount)] = 0.8f;
    auto fb = renderSide(p, { { 48, 0.0, 0.8, 0.8f } }, o);
    double dz = 0.0, df = 0.0;
    for (size_t i = 0; i < dry.size(); ++i) { dz = std::max(dz, double(std::fabs(dry[i] - zero[i]))); df = std::max(df, double(std::fabs(dry[i] - fb[i]))); }
    INFO("0 % diff " << dz << ", 80 % diff " << df);
    CHECK(dz < 1.0e-6);
    CHECK(df > 0.05);
}

TEST_CASE("M7: Thru mode runs the sidechain through the chain with no notes held")
{
    ParamValues p = base();
    p[size_t(P::ext_mode)] = 1.0f; p[size_t(P::ext_level)] = 1.0f;
    SideOpts o; o.dur = 1.0; o.extHz = 220.0; o.extLevel = 0.5f;
    auto y = renderSide(p, {}, o);
    auto sus = slice(y, o.sr, 0.3, 0.6);
    REQUIRE(allFinite(y));
    const double inRms = 0.5 / std::sqrt(2.0), outRms = stats(sus).rms;
    INFO("in rms " << inRms << ", out rms " << outRms);
    CHECK(outRms > inRms * 0.5); CHECK(outRms < inRms * 2.0);
    auto spec = spectrum(sus.data(), sus.size(), o.sr);
    CHECK_THAT(spec.dominantFreq(), Catch::Matchers::WithinAbs(220.0, 2.0 * spec.binHz(1)));
    // Switching Thru off silences it again (no notes, Per-Voice has nothing to gate the input into).
    p[size_t(P::ext_mode)] = 0.0f;
    auto z = renderSide(p, {}, o);
    CHECK(peakOf(z) == 0.0);
}

TEST_CASE("M7: Per-Voice mode is gated by notes")
{
    ParamValues p = base();
    p[size_t(P::ext_mode)] = 0.0f; p[size_t(P::ext_level)] = 1.0f; p[size_t(P::osc1_level)] = 0.0f;
    SideOpts o; o.dur = 1.5; o.extHz = 220.0; o.extLevel = 0.5f;
    auto y = renderSide(p, { { 60, 0.2, 0.5, 0.8f } }, o);
    REQUIRE(allFinite(y));
    auto before = slice(y, o.sr, 0.0, 0.18), during = slice(y, o.sr, 0.3, 0.3), after = slice(y, o.sr, 1.0, 0.4);
    INFO("before " << peakOf(before) << " during " << stats(during).rms << " after " << peakOf(after));
    CHECK(peakOf(before) == 0.0);
    CHECK(stats(during).rms > 0.1);
    CHECK(peakOf(after) < 1.0e-3);
}

TEST_CASE("M7: output is identical across block sizes with feedback and External In engaged")
{
    ParamValues p = base();
    p[size_t(P::fb_amount)] = 0.9f; p[size_t(P::fb_tap)] = 1.0f; p[size_t(P::fb_tone)] = 0.5f;
    p[size_t(P::ext_mode)] = 0.0f; p[size_t(P::ext_level)] = 0.5f;
    p[size_t(P::mx1_type)] = 2.0f; p[size_t(P::mx1_drive)] = 18.0f; p[size_t(P::mx_oversample)] = 2.0f;
    std::vector<Note> notes = { { 48, 0.05, 0.6, 0.8f }, { 55, 0.3, 0.5, 0.7f } };
    SideOpts a; a.dur = 1.2; a.extHz = 110.0; a.extLevel = 0.4f; a.block = 64;
    SideOpts b = a; b.block = 512; b.variable = true; b.seed = 7;
    SideOpts c = a; c.block = 1;
    auto ya = renderSide(p, notes, a), yb = renderSide(p, notes, b), yc = renderSide(p, notes, c);
    double dab = 0.0, dac = 0.0;
    for (size_t i = 0; i < ya.size(); ++i) { dab = std::max(dab, double(std::fabs(ya[i] - yb[i]))); dac = std::max(dac, double(std::fabs(ya[i] - yc[i]))); }
    INFO("64 vs variable " << dab << ", 64 vs 1 " << dac);
    CHECK(dab == 0.0);
    CHECK(dac == 0.0);
}

TEST_CASE("M7: oversampling latency is zero at 1x and grows with the factor")
{
    CHECK(oversamplingLatencyBase(1) == 0);
    CHECK(oversamplingLatencyBase(2) > 0);
    CHECK(oversamplingLatencyBase(4) > oversamplingLatencyBase(2));
    CHECK(oversamplingLatencyBase(8) > oversamplingLatencyBase(4));
}
