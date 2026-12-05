#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "TestUtils.h"
#include "dsp/Matrix.h"
#include <cmath>

using namespace additive::dsp;
using namespace additive::analysis;
using namespace testutil;

namespace {

ParamValues matrixBase()
{
    ParamValues p = defaultParams(); p[size_t(P::con_bypass)] = 1.0f;
    p[size_t(P::env2_velocity)] = 0.0f;
    p[size_t(P::env2_attack)] = 0.001f;
    p[size_t(P::osc1_level)] = 0.5f;            // 0.5-peak sine into the matrix
    return p;
}
void setSlot(ParamValues& p, int slot, DistType type, float driveDb, float bias = 0.0f, float tone = 0.0f, float mix = 1.0f)
{
    const size_t b = size_t(offsetParam(P::mx1_type, slot, kSlotStride));
    p[b] = float(int(type)); p[b + 1] = driveDb; p[b + 2] = bias; p[b + 3] = tone; p[b + 4] = mix; p[b + 5] = 0.0f; p[b + 6] = 0.0f;
}
struct Measured { Harmonics h; Stats st; std::vector<float> seg; };
Measured measure(const ParamValues& p, int note = 45, double f0 = 110.0, int numHarm = 32, float fine = 0.0f)
{
    ParamValues q = p; q[size_t(P::osc1_fine)] = fine;
    Synth synth; RenderOpts o; o.dur = 2.0;
    auto x = render(synth, q, { { note, 0.0, 2.0 } }, o);
    Measured m; m.seg = slice(x, o.sr, 0.6, 1.3);
    auto s = spectrum(m.seg, o.sr, 1 << 17);
    m.h = harmonics(s, f0, numHarm); m.st = stats(m.seg);
    return m;
}

} // namespace

TEST_CASE("M3: symmetric types with Bias 0 produce no even harmonics")
{
    for (DistType t : { DistType::Tape, DistType::HardClip, DistType::SineShaper })
    {
        auto p = matrixBase(); setSlot(p, 0, t, 18.0f);
        auto m = measure(p);
        for (int k = 2; k <= 8; k += 2)
        {
            INFO("type " << int(t) << " H" << k << " = " << m.h.levelDbc[size_t(k - 1)] << " dBc");
            CHECK(m.h.levelDbc[size_t(k - 1)] < -80.0);
        }
        CHECK(m.h.levelDbc[2] > -40.0);       // it is actually distorting (H3 present)
    }
}

TEST_CASE("M3: Tube at moderate drive has H2 above -40 dBc")
{
    auto p = matrixBase(); setSlot(p, 0, DistType::Tube, 12.0f);
    auto m = measure(p);
    INFO("H2 = " << m.h.levelDbc[1]);
    CHECK(m.h.levelDbc[1] > -40.0);
}

TEST_CASE("M3: Chebyshev with only H3 produces a dominant, clean third harmonic")
{
    auto p = matrixBase(); setSlot(p, 0, DistType::Chebyshev, 48.0f);
    p[size_t(P::mx1_h3)] = 1.0f;
    auto m = measure(p);
    const double h3 = m.h.levelDbc[2];
    INFO("H1 0 dBc, H3 " << h3 << " dBc");
    CHECK(h3 > 0.0);                                    // dominant over the fundamental
    for (int k = 1; k <= 16; ++k)
    {
        if (k == 3) continue;
        INFO("H" << k << " rel. to H3 = " << m.h.levelDbc[size_t(k - 1)] - h3);
        CHECK(m.h.levelDbc[size_t(k - 1)] - h3 < -60.0);
    }
}

TEST_CASE("M3: Hard Clip on a 3 kHz sine at 4x keeps aliasing below -60 dBc")
{
    auto p = matrixBase(); setSlot(p, 0, DistType::HardClip, 12.0f);
    p[size_t(P::mx_oversample)] = 2.0f;                 // 4x
    // note 102 = 2960 Hz; +23 ct ~= 3000 Hz (slightly off-grid so aliases are non-harmonic)
    auto m = measure(p, 102, 3000.0, 8, 23.0f);
    INFO("f0 " << m.h.fundamentalHz << " non-harmonic " << m.h.nonHarmonicDbc << " dBc, H3 " << m.h.levelDbc[2]);
    CHECK(m.h.levelDbc[2] > -30.0);                     // really clipping
    CHECK(m.h.nonHarmonicDbc < -60.0);
}

TEST_CASE("M3: DC stays below -60 dBFS after every type with Bias != 0")
{
    for (int t = 0; t <= 9; ++t)
    {
        auto p = matrixBase(); setSlot(p, 0, DistType(t), 12.0f, 0.5f);
        auto m = measure(p);
        INFO("type " << t << " dc " << toDb(std::fabs(m.st.dc)) << " dBFS, peak " << toDb(m.st.peak));
        CHECK(toDb(std::fabs(m.st.dc)) < -60.0);
        CHECK_FALSE(m.st.hasNaN);
    }
}

TEST_CASE("M3: a bypassed slot nulls exactly")
{
    Matrix mx; mx.prepare(192000.0, 48000.0);
    ParamValues p = defaultParams(); p[size_t(P::con_bypass)] = 1.0f;   // all four slots bypassed by default
    setSlot(p, 0, DistType::Wavefolder, 30.0f, 0.3f, 0.5f);
    p[size_t(P::mx1_bypass)] = 1.0f;
    mx.setParams(p); mx.snapParams();
    std::vector<float> in(4096), buf(4096);
    for (size_t i = 0; i < in.size(); ++i) { in[i] = float(0.7 * std::sin(0.01 * double(i))); buf[i] = in[i]; }
    mx.process(buf.data(), int(buf.size()));
    double maxDiff = 0.0;
    for (size_t i = 0; i < in.size(); ++i) maxDiff = std::max(maxDiff, std::fabs(double(buf[i] - in[i])));
    CHECK(maxDiff == 0.0);

    // Also through the full voice: bypass makes slot settings irrelevant (bit-identical renders).
    auto a = matrixBase(); setSlot(a, 0, DistType::Tape, 40.0f); a[size_t(P::mx1_bypass)] = 1.0f;
    auto b = matrixBase(); setSlot(b, 0, DistType::Crush, 5.0f, 0.9f); b[size_t(P::mx1_bypass)] = 1.0f;
    auto ma = measure(a), mb = measure(b);
    double d = 0.0;
    for (size_t i = 0; i < ma.seg.size(); ++i) d = std::max(d, std::fabs(double(ma.seg[i] - mb.seg[i])));
    CHECK(toDb(d) < -120.0);
}

TEST_CASE("M3: Series, Parallel and 2+2 produce measurably different results")
{
    auto p = matrixBase();
    setSlot(p, 0, DistType::Tape, 20.0f); setSlot(p, 1, DistType::Wavefolder, 10.0f);
    setSlot(p, 2, DistType::Rectifier, 6.0f, 0.0f, 1.0f); setSlot(p, 3, DistType::HardClip, 16.0f);
    p[size_t(P::mx_dry)] = 0.5f;
    std::vector<std::vector<float>> outs;
    for (int r = 0; r < 3; ++r) { p[size_t(P::mx_routing)] = float(r); outs.push_back(measure(p).seg); }
    for (int a = 0; a < 3; ++a) for (int b = a + 1; b < 3; ++b)
    {
        double diffSq = 0.0, refSq = 0.0;
        for (size_t i = 0; i < outs[0].size(); ++i) { const double d = outs[size_t(a)][i] - outs[size_t(b)][i]; diffSq += d * d; refSq += double(outs[size_t(a)][i]) * outs[size_t(a)][i]; }
        INFO("routing " << a << " vs " << b << ": diff " << toDb(std::sqrt(diffSq / (refSq + 1e-30))) << " dB");
        CHECK(toDb(std::sqrt(diffSq / (refSq + 1e-30))) > -20.0);
    }
}

TEST_CASE("M3: auto-gain holds RMS within 3 dB across the Drive range")
{
    for (int t = 0; t <= 9; ++t)
    {
        auto p = matrixBase(); setSlot(p, 0, DistType(t), 0.0f);
        if (t == int(DistType::Chebyshev)) p[size_t(P::mx1_h3)] = 1.0f;
        const double ref = toDb(measure(p).st.rms);
        for (float d : { 8.0f, 16.0f, 24.0f, 32.0f, 40.0f, 48.0f })
        {
            p[size_t(P::mx1_drive)] = d;
            const double rms = toDb(measure(p).st.rms);
            INFO("type " << t << " drive " << d << ": " << rms << " dB vs ref " << ref);
            CHECK(std::fabs(rms - ref) < 3.0);
        }
    }
}

TEST_CASE("M3: output is identical regardless of block size with the matrix engaged at 4x")
{
    auto p = matrixBase(); setSlot(p, 0, DistType::Tube, 20.0f, 0.2f); setSlot(p, 2, DistType::Crush, 20.0f, 0.0f, 0.3f);
    p[size_t(P::mx_oversample)] = 2.0f;
    std::vector<Note> notes = { { 48, 0.01, 0.5 }, { 55, 0.3, 0.6 }, { 60, 0.35, 0.2 } };
    RenderOpts a; a.dur = 1.2; a.block = 512;
    RenderOpts b = a; b.block = 1;
    RenderOpts c = a; c.block = 1024; c.variableBlocks = true; c.seed = 3;
    Synth s1, s2, s3;
    auto x = render(s1, p, notes, a), y = render(s2, p, notes, b), z = render(s3, p, notes, c);
    double maxDiff = 0.0;
    for (size_t i = 0; i < x.size(); ++i) maxDiff = std::max({ maxDiff, std::fabs(double(x[i] - y[i])), std::fabs(double(x[i] - z[i])) });
    CHECK(maxDiff == 0.0);
    CHECK(stats(x).peak > 0.01);
}
