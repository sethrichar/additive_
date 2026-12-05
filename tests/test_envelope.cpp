#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "dsp/Envelope.h"
#include "TestUtils.h"

using namespace additive::dsp;

static int samplesUntil(ADSR& e, const std::function<bool(float, ADSR::Stage)>& pred, int limit = 10'000'000)
{
    for (int i = 0; i < limit; ++i) { const float v = e.next(); if (pred(v, e.stage())) return i + 1; }
    return -1;
}

TEST_CASE("M2: ADSR stage timings are within 1%")
{
    const double sr = 48000.0;
    for (float curve : { 0.0f, 0.5f, 1.0f })
    {
        ADSR e; e.setSampleRate(sr);
        ADSR::Settings s; s.attack = 0.25f; s.decay = 0.4f; s.sustain = 0.3f; s.release = 0.6f; s.curve = curve; s.velocity = 0.0f;
        e.set(s);
        e.noteOn(1.0f);
        const int a = samplesUntil(e, [](float, ADSR::Stage st) { return st == ADSR::Stage::Decay; });
        CHECK_THAT(double(a) / sr, Catch::Matchers::WithinRel(0.25, 0.01));
        CHECK_THAT(e.level(), Catch::Matchers::WithinAbs(1.0, 1e-6));
        const int d = samplesUntil(e, [](float, ADSR::Stage st) { return st == ADSR::Stage::Sustain; });
        CHECK_THAT(double(d) / sr, Catch::Matchers::WithinRel(0.4, 0.01));
        CHECK_THAT(e.level(), Catch::Matchers::WithinAbs(0.3, 1e-6));
        for (int i = 0; i < 1000; ++i) e.next();
        CHECK_THAT(e.level(), Catch::Matchers::WithinAbs(0.3, 1e-6));
        e.noteOff();
        const int r = samplesUntil(e, [](float, ADSR::Stage st) { return st == ADSR::Stage::Idle; });
        CHECK_THAT(double(r) / sr, Catch::Matchers::WithinRel(0.6, 0.01));
        CHECK(e.level() == 0.0f);
    }
}

TEST_CASE("M2: ADSR curve shapes and velocity")
{
    const double sr = 48000.0;
    ADSR lin, expo; lin.setSampleRate(sr); expo.setSampleRate(sr);
    ADSR::Settings s; s.attack = 1.0f; s.curve = 0.0f; lin.set(s); s.curve = 1.0f; expo.set(s);
    lin.noteOn(1.0f); expo.noteOn(1.0f);
    for (int i = 0; i < 12000; ++i) { lin.next(); expo.next(); }   // 25% into the attack
    CHECK_THAT(lin.level(), Catch::Matchers::WithinAbs(0.25, 1e-3));
    CHECK(expo.level() > 0.6f);                                      // exponential attack is convex (fast start)

    ADSR v; v.setSampleRate(sr); s.curve = 0.5f; s.velocity = 1.0f; s.attack = 0.001f; v.set(s);
    v.noteOn(0.5f);
    for (int i = 0; i < 1000; ++i) v.next();
    CHECK_THAT(v.output(), Catch::Matchers::WithinAbs(0.5, 1e-3));
    s.velocity = 0.0f; v.set(s); v.noteOn(0.5f);
    for (int i = 0; i < 1000; ++i) v.next();
    CHECK_THAT(v.output(), Catch::Matchers::WithinAbs(1.0, 1e-3));
}

TEST_CASE("M2: ENV1 drive depth 0 leaves the level constant; depth 1 follows the envelope")
{
    using namespace testutil;
    using namespace additive::analysis;
    ParamValues p = defaultParams(); p[size_t(P::con_bypass)] = 1.0f;
    p[size_t(P::env2_velocity)] = 0.0f; p[size_t(P::env2_attack)] = 0.0005f;
    p[size_t(P::env1_attack)] = 0.0005f; p[size_t(P::env1_decay)] = 0.5f; p[size_t(P::env1_sustain)] = 0.0f;
    RenderOpts o; o.dur = 1.5;
    Synth s0; p[size_t(P::env1_depth)] = 0.0f;
    auto a = render(s0, p, { { 57, 0.0, 1.5 } }, o);
    Synth s1; p[size_t(P::env1_depth)] = 1.0f;
    auto b = render(s1, p, { { 57, 0.0, 1.5 } }, o);
    const auto a0 = stats(slice(a, o.sr, 0.05, 0.1)), a1 = stats(slice(a, o.sr, 1.0, 0.3));
    const auto b0 = stats(slice(b, o.sr, 0.05, 0.1)), b1 = stats(slice(b, o.sr, 1.0, 0.3));
    CHECK_THAT(a1.rms, Catch::Matchers::WithinRel(a0.rms, 0.01));   // depth 0: constant
    CHECK(b1.rms < b0.rms * 0.05);                                    // depth 1: decayed to sustain 0
}

TEST_CASE("M2: automated level sweep has no zipper steps")
{
    using namespace testutil;
    using namespace additive::analysis;
    // Sweep osc level and output gain over 1 s in 64-sample blocks (~750 parameter steps).
    ParamValues p = defaultParams(); p[size_t(P::con_bypass)] = 1.0f; p[size_t(P::env2_velocity)] = 0.0f;
    RenderOpts o; o.dur = 2.0; o.block = 64;
    o.automate = [](ParamValues& pv, double t) {
        const float u = float(std::clamp((t - 0.5) / 1.0, 0.0, 1.0));
        pv[size_t(P::osc1_level)] = 0.1f + 0.8f * u;
        pv[size_t(P::output_gain)] = -12.0f + 12.0f * u;
    };
    Synth s; auto x = render(s, p, { { 57, 0.0, 2.0 } }, o);
    auto seg = slice(x, o.sr, 0.6, 0.8);
    // A stepped gain would scatter energy away from the sine's harmonics; measure it as non-harmonic content.
    auto spec = spectrum(seg, o.sr);
    auto h = harmonics(spec, 220.0, 8);
    INFO("non-harmonic dBc during sweep: " << h.nonHarmonicDbc);
    CHECK(h.nonHarmonicDbc < -70.0);
    // And the sample-to-sample delta never exceeds the natural slope of the sine by more than 5%.
    const double natural = 2.0 * M_PI * 220.0 / o.sr * stats(seg).peak;
    CHECK(maxSampleDelta(seg.data(), seg.size()).maxDelta < natural * 1.05);
}
