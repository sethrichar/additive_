#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "TestUtils.h"
#include "dsp/Wavetable.h"
#include <cmath>

using namespace additive::dsp;
using namespace additive::analysis;
using namespace testutil;

static ParamValues basicParams()
{
    ParamValues p = defaultParams(); p[size_t(P::con_bypass)] = 1.0f;   // measure the raw voice path
    p[size_t(P::env2_velocity)] = 0.0f;
    p[size_t(P::osc1_level)] = 0.5f;
    return p;
}

TEST_CASE("M1: wavetable frame 0 is a pure sine, mips are band-limited")
{
    const auto& t = MorphTable::instance();
    REQUIRE(t.numFrames() == 256);
    const int n = 65536, cycles = 32;
    std::vector<float> x(static_cast<size_t>(n), 0.0f);
    for (int i = 0; i < n; ++i) x[size_t(i)] = t.read(0, 0, std::fmod(double(i) * cycles / n, 1.0));
    auto s = spectrum(x, double(n), 65536);
    auto h = harmonics(s, double(cycles), 8, false);
    CHECK(h.thdDb < -100.0);
    CHECK(WaveSet::mipForFreq(110.0, 24000.0) == 3);     // 127 harmonics fit, 255 don't
    CHECK(WaveSet::mipForFreq(4000.0, 24000.0) == 8);    // 3 harmonics fit
    CHECK(MorphTable::shapeToFramePos(0.5f) == 128.0f);
    CHECK(MorphTable::shapeToFramePos(1.0f) == 255.0f);
}

TEST_CASE("M1: sine (Shape 0) THD < -90 dB")
{
    Synth synth;
    auto p = basicParams();
    RenderOpts o; o.dur = 3.0;
    auto x = render(synth, p, { { 57, 0.0, 3.0 } }, o);
    auto seg = slice(x, o.sr, 1.0, 1.5);
    auto s = spectrum(seg, o.sr);
    auto h = harmonics(s, 220.0, 16);
    INFO("THD dB = " << h.thdDb);
    CHECK(h.thdDb < -90.0);
    CHECK(h.nonHarmonicDbc < -90.0);
    CHECK(std::fabs(stats(seg).dc) < 1e-4);
}

TEST_CASE("M1: saw at 110 Hz follows 1/n within 0.5 dB for harmonics 1-32")
{
    Synth synth;
    auto p = basicParams();
    p[size_t(P::osc1_shape)] = 0.5f;
    RenderOpts o; o.dur = 3.0;
    auto x = render(synth, p, { { 45, 0.0, 3.0 } }, o);   // A1 = 110 Hz
    auto seg = slice(x, o.sr, 1.0, 1.5);
    auto s = spectrum(seg, o.sr, 1 << 18);
    auto h = harmonics(s, 110.0, 32);
    for (int n = 1; n <= 32; ++n)
    {
        const double expected = -20.0 * std::log10(double(n));
        INFO("harmonic " << n << " measured " << h.levelDbc[size_t(n - 1)] << " expected " << expected);
        CHECK(std::fabs(h.levelDbc[size_t(n - 1)] - expected) < 0.5);
    }
}

TEST_CASE("M1: saw at 4 kHz has no non-harmonic component above -70 dBc")
{
    Synth synth;
    auto p = basicParams();
    p[size_t(P::osc1_shape)] = 0.5f;
    p[size_t(P::osc1_fine)] = 21.0f;          // note 107 (3951 Hz) + 21 ct ~= 4000 Hz
    RenderOpts o; o.dur = 3.0;
    auto x = render(synth, p, { { 107, 0.0, 3.0 } }, o);
    auto seg = slice(x, o.sr, 1.0, 1.5);
    auto s = spectrum(seg, o.sr, 1 << 18);
    auto h = harmonics(s, 4000.0, 6);
    INFO("f0 " << h.fundamentalHz << " non-harmonic dBc " << h.nonHarmonicDbc);
    CHECK(std::fabs(h.fundamentalHz - 4000.0) < 10.0);
    CHECK(h.nonHarmonicDbc < -70.0);
}

TEST_CASE("M1: shape sweep 0 -> 1 over 2 s produces no clicks")
{
    RenderOpts o; o.dur = 3.0; o.block = 64;
    // Control: static renders at the extremes give the natural max sample delta.
    double staticMaxDelta = 0.0;
    for (float sh : { 0.0f, 0.25f, 0.5f, 0.75f, 1.0f })
    {
        Synth synth; auto p = basicParams(); p[size_t(P::osc1_shape)] = sh;
        auto x = render(synth, p, { { 57, 0.0, 3.0 } }, o);
        auto seg = slice(x, o.sr, 0.5, 2.0);
        staticMaxDelta = std::max(staticMaxDelta, maxSampleDelta(seg.data(), seg.size()).maxDelta);
    }
    // Sweep.
    Synth synth; auto p = basicParams();
    o.automate = [](ParamValues& pv, double t) { pv[size_t(P::osc1_shape)] = float(std::clamp((t - 0.5) / 2.0, 0.0, 1.0)); };
    auto x = render(synth, p, { { 57, 0.0, 3.0 } }, o);
    auto seg = slice(x, o.sr, 0.5, 2.0);
    const double sweepDelta = maxSampleDelta(seg.data(), seg.size()).maxDelta;
    const double sweepFlux = maxSpectralFlux(seg.data(), seg.size(), 2048);
    // Control for the flux detector: an instant jump from sine to pulse must register as a click.
    Synth synth2; auto p2 = basicParams();
    o.automate = [](ParamValues& pv, double t) { pv[size_t(P::osc1_shape)] = t < 1.5 ? 0.0f : 1.0f; };
    auto xj = render(synth2, p2, { { 57, 0.0, 3.0 } }, o);
    auto segj = slice(xj, o.sr, 0.5, 2.0);
    const double jumpFlux = maxSpectralFlux(segj.data(), segj.size(), 2048);
    INFO("static max delta " << staticMaxDelta << " sweep delta " << sweepDelta << " sweep flux " << sweepFlux << " jump flux " << jumpFlux);
    CHECK(sweepDelta <= staticMaxDelta * 1.05);
    CHECK(sweepFlux < 0.35 * jumpFlux);
    CHECK(sweepFlux < 0.25);
}

TEST_CASE("M1: output is identical regardless of block size")
{
    auto p = basicParams();
    p[size_t(P::osc1_shape)] = 0.6f; p[size_t(P::sub_level)] = 0.3f; p[size_t(P::glide_time)] = 0.2f;
    std::vector<Note> notes = { { 60, 0.01, 0.5 }, { 64, 0.3, 0.6 }, { 67, 0.35, 0.2 }, { 72, 0.9, 0.5 } };
    RenderOpts a; a.dur = 1.6; a.block = 512;
    RenderOpts b = a; b.block = 1;
    RenderOpts c = a; c.block = 4096; c.variableBlocks = true; c.seed = 7;
    Synth s1, s2, s3;
    auto x = render(s1, p, notes, a), y = render(s2, p, notes, b), z = render(s3, p, notes, c);
    double maxDiff = 0.0;
    for (size_t i = 0; i < x.size(); ++i) maxDiff = std::max({ maxDiff, std::fabs(double(x[i] - y[i])), std::fabs(double(x[i] - z[i])) });
    CHECK(maxDiff == 0.0);
}
