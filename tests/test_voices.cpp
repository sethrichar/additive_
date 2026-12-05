#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "TestUtils.h"

using namespace additive::dsp;
using namespace testutil;

namespace {
struct Rig
{
    Synth synth;
    ParamValues p = defaultParams();
    std::vector<float> L, R;
    Transport tr;
    Rig() { p[size_t(P::con_bypass)] = 1.0f; synth.setParams(p); synth.prepare(48000.0, 64); synth.setSafetyLimiter(false); L.assign(64, 0.0f); R.assign(64, 0.0f); }
    void apply() { synth.setParams(p); }
    void on(int note, float vel = 0.8f) { MidiEvent e; e.type = MidiType::NoteOn; e.note = uint8_t(note); e.value = vel; synth.setParams(p); synth.process(L.data(), R.data(), 1, nullptr, nullptr, &e, 1, tr); }
    void off(int note) { MidiEvent e; e.type = MidiType::NoteOff; e.note = uint8_t(note); synth.setParams(p); synth.process(L.data(), R.data(), 1, nullptr, nullptr, &e, 1, tr); }
    void run(double seconds) { int n = int(seconds * 48000.0); synth.setParams(p); while (n > 0) { const int k = std::min(n, 64); synth.process(L.data(), R.data(), k, nullptr, nullptr, nullptr, 0, tr); n -= k; } }
    int voiceOf(int note) const { for (int i = 0; i < kMaxVoices; ++i) if (synth.voice(i).isActive() && synth.voice(i).note() == note) return i; return -1; }
};
}

TEST_CASE("M1: poly allocates 8 voices and steals oldest released first")
{
    Rig r;
    for (int i = 0; i < 8; ++i) r.on(60 + i);
    REQUIRE(r.synth.numActiveVoices() == 8);
    r.off(63);                       // voice holding 63 is now releasing
    r.run(0.001);
    const int releasedVoice = r.voiceOf(63);
    REQUIRE(releasedVoice >= 0);
    r.on(80);
    CHECK(r.voiceOf(80) == releasedVoice);   // stole the released voice
    CHECK(r.synth.numActiveVoices() == 8);
}

TEST_CASE("M1: poly steals the oldest voice when none are released and all equally loud")
{
    Rig r;
    r.p[size_t(P::env2_attack)] = 0.0005f;
    for (int i = 0; i < 8; ++i) { r.on(60 + i); r.run(0.01); }   // all reach full level
    const int oldest = r.voiceOf(60);
    r.on(90);
    CHECK(r.voiceOf(90) == oldest);
}

TEST_CASE("M1: poly steals the quietest voice when none are released")
{
    Rig r;
    r.p[size_t(P::env2_attack)] = 0.0005f; r.p[size_t(P::env2_decay)] = 2.0f; r.p[size_t(P::env2_sustain)] = 0.0f;
    for (int i = 0; i < 7; ++i) { r.on(60 + i); r.run(0.05); }  // decaying: earlier = quieter
    r.p[size_t(P::env2_decay)] = 0.0005f; r.apply();
    r.on(70); r.run(0.01);                                     // this one decays to 0 fast -> quietest
    r.p[size_t(P::env2_decay)] = 2.0f; r.apply();
    const int quiet = r.voiceOf(70);
    REQUIRE(quiet >= 0);
    r.on(90);
    CHECK(r.voiceOf(90) == quiet);
}

TEST_CASE("M1: mono has last-note priority and returns to held notes")
{
    Rig r;
    r.p[size_t(P::voice_mode)] = 1.0f; r.apply();
    r.on(60); r.run(0.01);
    r.on(64); r.run(0.01);
    CHECK(r.synth.numActiveVoices() == 1);
    CHECK(r.synth.voice(0).note() == 64);
    r.off(64); r.run(0.01);
    CHECK(r.synth.voice(0).note() == 60);
    CHECK_FALSE(r.synth.voice(0).isReleased());
    r.off(60); r.run(0.001);
    CHECK(r.synth.voice(0).isReleased());
}

TEST_CASE("M1: mono retriggers the envelope, legato does not")
{
    for (int mode : { 1, 2 })
    {
        Rig r;
        r.p[size_t(P::voice_mode)] = float(mode);
        r.p[size_t(P::env2_attack)] = 0.1f; r.p[size_t(P::env2_decay)] = 0.1f; r.p[size_t(P::env2_sustain)] = 0.2f; r.apply();
        r.on(60); r.run(0.6);                 // attack + decay done -> sustain 0.2
        const float before = r.synth.voice(0).ampLevel();
        CHECK_THAT(before, Catch::Matchers::WithinAbs(0.2, 1e-3));
        r.on(64); r.run(0.1);
        const float after = r.synth.voice(0).ampLevel();
        if (mode == 1) CHECK(after > 0.9f);                  // attack restarted from the current level
        else           CHECK_THAT(after, Catch::Matchers::WithinAbs(0.2, 1e-3));   // continued
    }
}

TEST_CASE("M1: glide reaches the target pitch within 1 cent")
{
    Rig r;
    r.p[size_t(P::glide_time)] = 0.5f; r.p[size_t(P::voice_mode)] = 1.0f; r.apply();
    r.on(60); r.run(0.05);
    r.on(72); r.run(0.25);
    const double mid = r.synth.voice(0).currentPitchSemis();
    CHECK(mid > 63.0); CHECK(mid < 69.0);
    r.run(0.26);
    CHECK_THAT(r.synth.voice(0).currentPitchSemis(), Catch::Matchers::WithinAbs(72.0, 0.01));
}

TEST_CASE("M1: glide 'Legato only' does not glide detached notes")
{
    Rig r;
    r.p[size_t(P::glide_time)] = 0.5f; r.p[size_t(P::glide_mode)] = 1.0f; r.apply();
    r.on(60); r.run(0.05); r.off(60); r.run(0.01);
    r.on(72); r.run(0.001);
    CHECK_THAT(r.synth.voice(r.voiceOf(72)).currentPitchSemis(), Catch::Matchers::WithinAbs(72.0, 1e-9));
}
