// M8 acceptance: LFO rate accuracy, tempo sync, poly/retrigger phase, shared global phase, poly aftertouch
// per voice, Via scaling, per-voice source -> global destination following the most recent voice, and
// block-size invariance with everything modulating.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "TestUtils.h"
#include "dsp/Modulation.h"
#include <cmath>

using namespace additive::dsp;
using namespace additive::analysis;
using namespace testutil;

namespace {

constexpr double kSr = 48000.0;
constexpr double kTick = kSr / kControlInterval;   // 3000 Hz

ParamValues base()
{
    ParamValues p = defaultParams();
    p[size_t(P::con_bypass)] = 1.0f; p[size_t(P::env2_velocity)] = 0.0f; p[size_t(P::env2_attack)] = 0.002f;
    return p;
}
size_t lfoP(int i, int field) { return size_t(offsetParam(P::lfo1_shape, i, kLfoStride)) + size_t(field); }   // 0 shape 1 rate 2 sync 3 div 4 poly 5 retrig 6 phase 7 fade 8 bipolar
size_t modP(int slot, int field) { return size_t(offsetParam(P::mod1_src, slot, kModStride)) + size_t(field); }   // 0 src 1 dst 2 amount 3 via
void setMod(ParamValues& p, int slot, ModSrc src, P dst, float amount, ModSrc via = ModSrc::None)
{
    p[modP(slot, 0)] = float(int(src)); p[modP(slot, 1)] = float(int(dst)); p[modP(slot, 2)] = amount; p[modP(slot, 3)] = float(int(via));
}

// Rate from the rising crossings of the mid value in a sampled sequence (ticks per sample = `dt` s).
double measureRateHz(const std::vector<double>& x, double dt)
{
    double lo = 1e30, hi = -1e30; for (double v : x) { lo = std::min(lo, v); hi = std::max(hi, v); }
    const double mid = 0.5 * (lo + hi);
    double first = -1.0, last = -1.0; int count = 0;
    for (size_t i = 1; i < x.size(); ++i)
        if (x[i - 1] < mid && x[i] >= mid)
        {
            const double t = (double(i - 1) + (mid - x[i - 1]) / (x[i] - x[i - 1])) * dt;   // interpolated crossing
            if (first < 0.0) first = t; last = t; ++count;
        }
    return count >= 2 ? double(count - 1) / (last - first) : 0.0;
}

// A synth with one or more held notes; samples per-tick introspection values.
struct Rig
{
    Synth synth; ParamValues p; std::vector<float> L, R; Transport tr;
    explicit Rig(ParamValues params) : p(std::move(params)) { synth.setParams(p); synth.prepare(kSr, 64); synth.setSafetyLimiter(false); L.assign(64, 0.0f); R.assign(64, 0.0f); }
    void event(MidiEvent e) { e.sampleOffset = 0; synth.setParams(p); synth.process(L.data(), R.data(), kControlInterval, nullptr, nullptr, &e, 1, tr); }
    void on(int note, float vel = 0.8f) { MidiEvent e; e.type = MidiType::NoteOn; e.note = uint8_t(note); e.value = vel; event(e); }
    void off(int note) { MidiEvent e; e.type = MidiType::NoteOff; e.note = uint8_t(note); event(e); }
    void polyAT(int note, float v) { MidiEvent e; e.type = MidiType::PolyPressure; e.note = uint8_t(note); e.value = v; event(e); }
    void ticks(int n, int block = kControlInterval) { synth.setParams(p); for (int i = 0; i < n; ++i) { synth.process(L.data(), R.data(), block, nullptr, nullptr, nullptr, 0, tr); if (tr.playing) tr.ppq += double(block) / kSr * tr.bpm / 60.0; } }
    int voiceOf(int note) const { for (int i = 0; i < kMaxVoices; ++i) if (synth.voice(i).isActive() && synth.voice(i).note() == note) return i; return -1; }
};

} // namespace

TEST_CASE("M8: LFO rate is within 0.5 % for every shape, free and tempo-synced")
{
    for (int shape = 0; shape < 5; ++shape)
        for (double rate : { 0.5, 3.3, 20.0 })
        {
            LFO l; l.prepare(kTick, 1u);
            LfoSettings s; s.shape = LfoShape(shape); s.rateHz = rate; l.setSettings(s, 120.0); l.reset();
            std::vector<double> x; const int n = int(kTick * (rate < 1.0 ? 40.0 : 10.0));
            for (int i = 0; i < n; ++i) x.push_back(l.tick());
            const double meas = measureRateHz(x, 1.0 / kTick);
            INFO("shape " << shape << " rate " << rate << " measured " << meas);
            CHECK_THAT(meas, Catch::Matchers::WithinRel(rate, 0.005));
        }
    LFO l; l.prepare(kTick, 1u);
    LfoSettings s; s.sync = true; s.division = 10; l.setSettings(s, 150.0); l.reset();   // 1/4 at 150 bpm = 2.5 Hz
    std::vector<double> x; for (int i = 0; i < int(kTick * 10.0); ++i) x.push_back(l.tick());
    CHECK_THAT(measureRateHz(x, 1.0 / kTick), Catch::Matchers::WithinRel(2.5, 0.005));
    CHECK_THAT(lfoRateHz(LfoSettings{ LfoShape::Sine, 1.0, true, 6, false, false, 0.0f, 0.0f, true }, 120.0), Catch::Matchers::WithinRel(2.0 / 0.375, 1e-9));   // 1/16D at 120: 2 beats/s / 0.375 beats
}

TEST_CASE("M8: LFO1 -> Filter 1 cutoff oscillates at the LFO rate in the engine")
{
    ParamValues p = base();
    p[lfoP(0, 1)] = 2.0f; p[size_t(P::f1_cutoff)] = 1000.0f;
    setMod(p, 0, ModSrc::Lfo1, P::f1_cutoff, 0.3f);
    Rig r(p); r.on(60);
    std::vector<double> x;
    for (int i = 0; i < int(kTick * 6.0); ++i) { r.ticks(1); x.push_back(std::log2(r.synth.voice(r.voiceOf(60)).filter1Hz())); }
    const double meas = measureRateHz(x, 1.0 / kTick);
    INFO("measured " << meas);
    CHECK_THAT(meas, Catch::Matchers::WithinRel(2.0, 0.005));
    double lo = 1e9, hi = 0; for (double v : x) { lo = std::min(lo, v); hi = std::max(hi, v); }
    CHECK(hi - lo > 1.0);   // more than an octave of sweep
}

TEST_CASE("M8: tempo sync locks the global LFO to the host position")
{
    ParamValues p = base();
    p[lfoP(0, 2)] = 1.0f; p[lfoP(0, 3)] = 10.0f;   // sync, 1/4
    Rig r(p); r.tr.playing = true; r.tr.ppqValid = true; r.tr.bpm = 150.0; r.tr.ppq = 0.0;
    std::vector<double> x;
    for (int i = 0; i < int(kTick * 8.0); ++i) { r.ticks(1); x.push_back(r.synth.globalLfo(0)); }
    CHECK_THAT(measureRateHz(x, 1.0 / kTick), Catch::Matchers::WithinRel(2.5, 0.005));
    // Phase follows the position, not elapsed time: jumping the host to a beat start puts the sine back at 0 rising.
    r.tr.ppq = 100.0; r.ticks(1);
    CHECK_THAT(r.synth.globalLfo(0), Catch::Matchers::WithinAbs(0.0, 1e-3));
    r.ticks(1);
    CHECK_THAT(r.synth.globalLfo(0), Catch::Matchers::WithinAbs(std::sin(2.0 * kPiD * (1.0 / 3000.0) * 2.5), 1e-3));
    // Not playing: free-runs at the synced rate.
    r.tr.playing = false; x.clear();
    for (int i = 0; i < int(kTick * 8.0); ++i) { r.ticks(1); x.push_back(r.synth.globalLfo(0)); }
    CHECK_THAT(measureRateHz(x, 1.0 / kTick), Catch::Matchers::WithinRel(2.5, 0.005));
}

TEST_CASE("M8: Poly + Retrigger starts each voice's LFO at its start phase; Poly off shares one phase")
{
    ParamValues p = base();
    p[lfoP(0, 1)] = 1.0f; p[lfoP(0, 4)] = 1.0f; p[lfoP(0, 5)] = 1.0f; p[lfoP(0, 6)] = 90.0f;   // poly, retrig, 90 deg -> sine = 1
    Rig r(p);
    r.on(60); CHECK_THAT(r.synth.voice(r.voiceOf(60)).lfo(0), Catch::Matchers::WithinAbs(1.0, 0.01));
    r.ticks(int(kTick * 0.37));
    r.on(64); CHECK_THAT(r.synth.voice(r.voiceOf(64)).lfo(0), Catch::Matchers::WithinAbs(1.0, 0.01));
    CHECK(std::fabs(r.synth.voice(r.voiceOf(60)).lfo(0) - 1.0f) > 0.3f);   // the first voice has moved on
    // Poly off: both voices read the same global value whenever they started.
    ParamValues q = base(); q[lfoP(0, 1)] = 1.0f;
    Rig g(q); g.on(60); g.ticks(int(kTick * 0.37)); g.on(64); g.ticks(5);
    CHECK(g.synth.voice(g.voiceOf(60)).sources()[ModSrc::Lfo1] == g.synth.voice(g.voiceOf(64)).sources()[ModSrc::Lfo1]);
    CHECK(g.synth.voice(g.voiceOf(60)).sources()[ModSrc::Lfo1] == g.synth.globalLfo(0));
    // Global + Retrigger: first note after all notes released restarts the global LFO at the start phase.
    ParamValues h = base(); h[lfoP(0, 1)] = 1.0f; h[lfoP(0, 5)] = 1.0f; h[lfoP(0, 6)] = 90.0f;
    Rig k(h); k.ticks(int(kTick * 0.4)); k.on(60); CHECK_THAT(k.synth.globalLfo(0), Catch::Matchers::WithinAbs(1.0, 0.01));
    k.ticks(int(kTick * 0.3)); k.on(64); CHECK(std::fabs(k.synth.globalLfo(0) - 1.0f) > 0.3f);   // a note is still held: no reset
}

TEST_CASE("M8: poly aftertouch on one note modulates only that voice")
{
    ParamValues p = base(); p[size_t(P::f1_cutoff)] = 1000.0f;
    setMod(p, 0, ModSrc::PolyAftertouch, P::f1_cutoff, 0.4f);
    Rig r(p); r.on(60); r.on(67); r.ticks(300);
    const double a0 = r.synth.voice(r.voiceOf(60)).filter1Hz(), b0 = r.synth.voice(r.voiceOf(67)).filter1Hz();
    CHECK_THAT(a0, Catch::Matchers::WithinRel(1000.0, 0.01)); CHECK_THAT(b0, Catch::Matchers::WithinRel(1000.0, 0.01));
    r.polyAT(60, 1.0f); r.ticks(300);
    const double a1 = r.synth.voice(r.voiceOf(60)).filter1Hz(), b1 = r.synth.voice(r.voiceOf(67)).filter1Hz();
    INFO("a " << a0 << " -> " << a1 << ", b " << b0 << " -> " << b1);
    CHECK(a1 > a0 * 2.0);
    CHECK_THAT(b1, Catch::Matchers::WithinRel(b0, 1e-6));
    // Expected value: +0.4 of the knob in the plugin's skewed normalised space.
    CHECK_THAT(a1, Catch::Matchers::WithinRel(double(fromNorm(def(P::f1_cutoff), toNorm(def(P::f1_cutoff), 1000.0f) + 0.4f)), 0.02));
}

TEST_CASE("M8: Via scales the amount; channel sources reach every voice")
{
    ParamValues p = base(); p[size_t(P::osc1_level)] = 0.5f; p[size_t(P::macro1)] = 1.0f;
    setMod(p, 0, ModSrc::Macro1, P::osc1_level, 0.4f, ModSrc::Macro2);
    Rig r(p); r.on(60); r.ticks(2);
    const int v = r.voiceOf(60);
    CHECK_THAT(r.synth.voiceParams(v)[size_t(P::osc1_level)], Catch::Matchers::WithinAbs(0.5, 1e-6));           // macro2 = 0: no modulation
    r.p[size_t(P::macro2)] = 0.5f; r.ticks(2);
    CHECK_THAT(r.synth.voiceParams(v)[size_t(P::osc1_level)], Catch::Matchers::WithinAbs(0.7, 1e-6));
    r.p[size_t(P::macro2)] = 1.0f; r.ticks(2);
    CHECK_THAT(r.synth.voiceParams(v)[size_t(P::osc1_level)], Catch::Matchers::WithinAbs(0.9, 1e-6));
    r.p[size_t(P::macro1)] = 0.0f; r.ticks(2);
    CHECK_THAT(r.synth.voiceParams(v)[size_t(P::osc1_level)], Catch::Matchers::WithinAbs(0.5, 1e-6));
    // Mod wheel reaches every voice; the result is clamped to the range.
    ParamValues q = base(); q[size_t(P::osc1_level)] = 0.8f; setMod(q, 1, ModSrc::ModWheel, P::osc1_level, 1.0f);
    Rig w(q); w.on(60); w.on(64);
    MidiEvent e; e.type = MidiType::ModWheel; e.value = 0.5f; w.event(e); w.ticks(2);
    CHECK_THAT(w.synth.voiceParams(w.voiceOf(60))[size_t(P::osc1_level)], Catch::Matchers::WithinAbs(1.0, 1e-6));
    CHECK_THAT(w.synth.voiceParams(w.voiceOf(64))[size_t(P::osc1_level)], Catch::Matchers::WithinAbs(1.0, 1e-6));
}

TEST_CASE("M8: a per-voice source on a global destination follows the most recently triggered voice")
{
    ParamValues p = base();
    setMod(p, 0, ModSrc::Velocity, P::output_gain, 1.0f);   // -24..24 dB linear: 0 dB = 0.5 normalised
    Rig r(p); r.on(60, 0.25f); r.ticks(2);
    CHECK_THAT(r.synth.globalParams()[size_t(P::output_gain)], Catch::Matchers::WithinAbs(12.0, 1e-4));    // 0.5 + 0.25 -> 0.75 -> +12 dB
    r.on(64, 0.75f); r.ticks(2);
    CHECK_THAT(r.synth.globalParams()[size_t(P::output_gain)], Catch::Matchers::WithinAbs(24.0, 1e-4));    // clamped at the top
    r.off(64); r.ticks(2);
    CHECK_THAT(r.synth.globalParams()[size_t(P::output_gain)], Catch::Matchers::WithinAbs(24.0, 1e-4));    // still the most recent voice
    r.on(55, 0.1f); r.ticks(2);
    CHECK_THAT(r.synth.globalParams()[size_t(P::output_gain)], Catch::Matchers::WithinAbs(4.8, 1e-4));     // 0.5 + 0.1 -> 0.6 -> +4.8 dB
    // The voice's own copy is untouched for a global destination? No: every voice carries the full table; the
    // global stage reads globalParams(). Key -> an unmodulatable Int destination must do nothing.
    setMod(r.p, 1, ModSrc::Key, P::voice_mode, 1.0f); r.ticks(2);
    CHECK(r.synth.globalParams()[size_t(P::voice_mode)] == 0.0f);
}

TEST_CASE("M8: random-per-note is deterministic per voice sequence and the S&H / smooth-random LFOs stay in range")
{
    ParamValues p = base();
    Rig a(p), b(p); a.on(60); b.on(60);
    CHECK(a.synth.voice(a.voiceOf(60)).randomPerNote() == b.synth.voice(b.voiceOf(60)).randomPerNote());
    a.off(60); a.ticks(400); a.on(60);
    CHECK(a.synth.voice(a.voiceOf(60)).randomPerNote() != b.synth.voice(b.voiceOf(60)).randomPerNote());
    for (int shape : { 5, 6 })
    {
        LFO l; l.prepare(kTick, 3u); LfoSettings s; s.shape = LfoShape(shape); s.rateHz = 7.0; l.setSettings(s, 120.0); l.reset();
        float lo = 1e9f, hi = -1e9f; int changes = 0; float prev = l.tick();
        for (int i = 0; i < int(kTick * 4.0); ++i) { const float v = l.tick(); lo = std::min(lo, v); hi = std::max(hi, v); if (v != prev) ++changes; prev = v; }
        CHECK(lo >= -1.0f); CHECK(hi <= 1.0f); CHECK(hi - lo > 0.5f);
        if (shape == 5) CHECK(changes < 40);        // S&H: a new value only once per cycle (28 cycles)
        else CHECK(changes > 1000);                 // smooth random moves every tick
    }
    // Unipolar + fade-in: starts at 0 and ends in 0..1.
    LFO l; l.prepare(kTick, 3u); LfoSettings s; s.rateHz = 2.0; s.fadeSeconds = 1.0f; s.bipolar = false; l.setSettings(s, 120.0); l.reset();
    CHECK(l.value() == 0.0f);
    float early = 0.0f; for (int i = 0; i < 300; ++i) early = std::max(early, l.tick());
    float late = 0.0f, lateMin = 1.0f; for (int i = 0; i < 6000; ++i) { const float v = l.tick(); late = std::max(late, v); lateMin = std::min(lateMin, v); }
    CHECK(early < 0.15f); CHECK_THAT(late, Catch::Matchers::WithinAbs(1.0, 0.01)); CHECK(lateMin >= 0.0f);
}

TEST_CASE("M8: output is identical across block sizes with LFOs and the mod matrix running")
{
    ParamValues p = base(); p[size_t(P::f1_cutoff)] = 800.0f; p[size_t(P::mx1_type)] = 2.0f; p[size_t(P::mx1_drive)] = 12.0f;
    p[lfoP(0, 1)] = 3.0f; p[lfoP(1, 1)] = 0.7f; p[lfoP(1, 0)] = 6.0f; p[lfoP(1, 4)] = 1.0f; p[lfoP(1, 5)] = 1.0f;
    setMod(p, 0, ModSrc::Lfo1, P::f1_cutoff, 0.3f); setMod(p, 1, ModSrc::Lfo2, P::osc1_shape, 0.5f, ModSrc::Velocity);
    setMod(p, 2, ModSrc::Env4, P::mx1_drive, 0.5f); setMod(p, 3, ModSrc::Key, P::output_gain, -0.2f);
    std::vector<Note> notes = { { 48, 0.05, 0.6, 0.8f }, { 55, 0.3, 0.5, 0.5f } };
    RenderOpts a; a.sr = kSr; a.dur = 1.2; a.block = 64;
    RenderOpts b = a; b.block = 512; b.variableBlocks = true; b.seed = 3;
    RenderOpts c = a; c.block = 1;
    Synth s1, s2, s3;
    auto ya = render(s1, p, notes, a), yb = render(s2, p, notes, b), yc = render(s3, p, notes, c);
    double dab = 0.0, dac = 0.0, pk = 0.0;
    for (size_t i = 0; i < ya.size(); ++i) { dab = std::max(dab, double(std::fabs(ya[i] - yb[i]))); dac = std::max(dac, double(std::fabs(ya[i] - yc[i]))); pk = std::max(pk, double(std::fabs(ya[i]))); }
    INFO("64 vs variable " << dab << ", 64 vs 1 " << dac << ", peak " << pk);
    CHECK(pk > 0.05);
    CHECK(dab == 0.0);
    CHECK(dac == 0.0);
}
