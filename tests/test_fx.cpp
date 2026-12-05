// M10 acceptance: every FX unit nulls at Mix 0, delay time within ±1 sample (free and synced), 110 % feedback
// bounded, reverb RT60 within ±20 % of Decay, and 30 s of silence after a tail costs no more than the tail.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "TestUtils.h"
#include "dsp/Effects.h"
#include <chrono>
#include <cmath>

using namespace additive::dsp;
using namespace additive::analysis;
using namespace testutil;

namespace {
constexpr double kSr = 48000.0;

ParamValues fxBase()
{
    ParamValues p = defaultParams();
    p[size_t(P::con_bypass)] = 1.0f; p[size_t(P::env2_velocity)] = 0.0f; p[size_t(P::osc1_shape)] = 0.5f;
    return p;
}
struct Stereo { std::vector<float> L, R; };
Stereo renderStereo(ParamValues p, const std::vector<Note>& notes, double dur, bool variable = false, unsigned seed = 1, double bpm = 0.0)
{
    Synth synth; synth.setParams(p); synth.prepare(kSr, 512); synth.setSafetyLimiter(false);
    const int total = int(dur * kSr + 0.5);
    Stereo out; out.L.assign(size_t(total), 0.0f); out.R.assign(size_t(total), 0.0f);
    struct Ev { int sample; MidiEvent e; }; std::vector<Ev> evs;
    for (auto& n : notes)
    {
        MidiEvent on; on.type = MidiType::NoteOn; on.note = uint8_t(n.note); on.value = n.vel;
        MidiEvent off; off.type = MidiType::NoteOff; off.note = uint8_t(n.note);
        evs.push_back({ int(n.start * kSr), on }); evs.push_back({ int((n.start + n.len) * kSr), off });
    }
    std::stable_sort(evs.begin(), evs.end(), [](auto& a, auto& b) { return a.sample < b.sample; });
    std::mt19937 rng(seed); int pos = 0; size_t ei = 0; std::vector<MidiEvent> blockEvs; Transport tr;
    if (bpm > 0.0) { tr.playing = true; tr.ppqValid = true; tr.bpm = bpm; }
    while (pos < total)
    {
        int n = variable ? int(1 + rng() % 512u) : 512; n = std::min(n, total - pos);
        blockEvs.clear();
        while (ei < evs.size() && evs[ei].sample < pos + n) { MidiEvent e = evs[ei].e; e.sampleOffset = std::max(0, evs[ei].sample - pos); blockEvs.push_back(e); ++ei; }
        synth.setParams(p);
        synth.process(out.L.data() + pos, out.R.data() + pos, n, nullptr, nullptr, blockEvs.data(), int(blockEvs.size()), tr);
        pos += n; if (tr.playing) tr.ppq += double(n) / kSr * tr.bpm / 60.0;
    }
    return out;
}
double maxDiff(const std::vector<float>& a, const std::vector<float>& b) { double m = 0.0; for (size_t i = 0; i < a.size(); ++i) m = std::max(m, double(std::fabs(a[i] - b[i]))); return m; }
double peakOf(const std::vector<float>& x) { double m = 0.0; for (float v : x) m = std::max(m, double(std::fabs(v))); return m; }
const std::vector<Note> kNote = { { 55, 0.0, 0.5, 0.8f } };

// Impulse response of a unit (mono impulse into both channels), `n` samples.
template <typename Fx, typename Setup>
Stereo impulse(Fx& fx, Setup setup, int n)
{
    fx.prepare(kSr, 512); setup(fx); fx.reset();
    Stereo y; y.L.assign(size_t(n), 0.0f); y.R.assign(size_t(n), 0.0f);
    y.L[0] = y.R[0] = 1.0f;
    for (int pos = 0; pos < n; pos += 512) fx.process(y.L.data() + pos, y.R.data() + pos, std::min(512, n - pos));
    return y;
}
// RT60 from the Schroeder backward integral of a wet impulse response, fitted between -5 and -35 dB.
double rt60(const std::vector<float>& ir, double sr)
{
    std::vector<double> e(ir.size()); double acc = 0.0;
    for (size_t i = ir.size(); i-- > 0;) { acc += double(ir[i]) * double(ir[i]); e[i] = acc; }
    const double e0 = e[0]; size_t a = 0, b = 0;
    for (size_t i = 0; i < e.size(); ++i) { const double db = 10.0 * std::log10(e[i] / e0 + 1e-30); if (a == 0 && db < -5.0) a = i; if (db < -35.0) { b = i; break; } }
    if (b <= a) return 0.0;
    return 2.0 * double(b - a) / sr;   // 30 dB -> 60 dB
}
}

TEST_CASE("M10: every FX unit nulls at Mix 0 and when bypassed, whatever its other settings")
{
    ParamValues p = fxBase();
    auto ref = renderStereo(p, kNote, 1.5);
    struct Case { P bypass, mix; std::vector<std::pair<P, float>> extra; };
    const std::vector<Case> cases = {
        { P::ch_bypass, P::ch_mix, { { P::ch_mode, 2.0f }, { P::ch_hiss, 1.0f } } },
        { P::dl_bypass, P::dl_mix, { { P::dl_feedback, 1.1f }, { P::dl_mode, 1.0f }, { P::dl_wow, 1.0f }, { P::dl_pingpong, 1.0f }, { P::dl_time, 20.0f } } },
        { P::rv_bypass, P::rv_mix, { { P::rv_decay, 20.0f }, { P::rv_size, 1.0f }, { P::rv_mode, 0.0f } } },
        { P::rv_bypass, P::rv_mix, { { P::rv_decay, 5.0f }, { P::rv_mode, 1.0f }, { P::rv_drip, 1.0f } } },
    };
    for (auto& c : cases)
    {
        ParamValues q = p; for (auto& [id, v] : c.extra) q[size_t(id)] = v;
        q[size_t(c.bypass)] = 0.0f; q[size_t(c.mix)] = 0.0f;
        INFO("unit " << def(c.bypass).id);
        CHECK(maxDiff(ref.L, renderStereo(q, kNote, 1.5).L) == 0.0);       // engaged, mix 0
        q[size_t(c.bypass)] = 1.0f; q[size_t(c.mix)] = 1.0f;
        CHECK(maxDiff(ref.L, renderStereo(q, kNote, 1.5).L) == 0.0);       // bypassed, mix 1
        q[size_t(c.bypass)] = 0.0f; q[size_t(c.mix)] = 0.5f;
        CHECK(maxDiff(ref.L, renderStereo(q, kNote, 1.5).L) > 1e-3);       // and it does something when on
    }
}

TEST_CASE("M10: delay time is within ±1 sample, free and tempo-synced")
{
    for (float ms : { 1.0f, 37.5f, 375.0f, 2000.0f })
    {
        Delay d; ParamValues p = defaultParams(); p[size_t(P::dl_bypass)] = 0.0f; p[size_t(P::dl_mix)] = 1.0f; p[size_t(P::dl_feedback)] = 0.0f; p[size_t(P::dl_time)] = ms;
        auto y = impulse(d, [&](Delay& x) { x.setParams(p, 120.0); }, int(2.2 * kSr));
        size_t peak = 1; for (size_t i = 1; i < y.L.size(); ++i) if (std::fabs(y.L[i]) > std::fabs(y.L[peak])) peak = i;
        INFO("time " << ms << " ms: echo at sample " << peak << ", expected " << ms * 0.001 * kSr);
        CHECK(std::fabs(double(peak) - ms * 0.001 * kSr) <= 1.0);
        CHECK(std::fabs(y.L[peak]) > 0.9);
    }
    // Sync: 1/8 at 120 bpm = 250 ms; 1/4D at 90 bpm = 1 s.
    Delay d; ParamValues p = defaultParams(); p[size_t(P::dl_bypass)] = 0.0f; p[size_t(P::dl_mix)] = 1.0f; p[size_t(P::dl_feedback)] = 0.0f; p[size_t(P::dl_sync)] = 1.0f; p[size_t(P::dl_div)] = 7.0f;
    auto y = impulse(d, [&](Delay& x) { x.setParams(p, 120.0); }, int(1.2 * kSr));
    size_t peak = 1; for (size_t i = 1; i < y.L.size(); ++i) if (std::fabs(y.L[i]) > std::fabs(y.L[peak])) peak = i;
    CHECK(std::fabs(double(peak) - 0.25 * kSr) <= 1.0);
    p[size_t(P::dl_div)] = 12.0f;
    y = impulse(d, [&](Delay& x) { x.setParams(p, 90.0); }, int(1.5 * kSr));
    peak = 1; for (size_t i = 1; i < y.L.size(); ++i) if (std::fabs(y.L[i]) > std::fabs(y.L[peak])) peak = i;
    CHECK(std::fabs(double(peak) - 1.0 * kSr) <= 1.0);
    // Through the synth with a host transport the synced time follows the bpm.
    ParamValues q = fxBase(); q[size_t(P::dl_bypass)] = 0.0f; q[size_t(P::dl_sync)] = 1.0f; q[size_t(P::dl_div)] = 10.0f;
    Synth s; s.setParams(q); s.prepare(kSr, 64); std::vector<float> L(64), R(64); Transport tr; tr.playing = true; tr.ppqValid = true; tr.bpm = 100.0;
    for (int i = 0; i < 40; ++i) s.process(L.data(), R.data(), 64, nullptr, nullptr, nullptr, 0, tr);
    CHECK_THAT(s.delay().currentTimeSamples(), Catch::Matchers::WithinAbs(0.6 * kSr, 1.0));
}

TEST_CASE("M10: delay feedback at 110 % stays bounded in both modes, with and without ping-pong")
{
    for (int mode = 0; mode < 2; ++mode)
        for (int pp = 0; pp < 2; ++pp)
        {
            Delay d; ParamValues p = defaultParams(); p[size_t(P::dl_bypass)] = 0.0f; p[size_t(P::dl_mix)] = 1.0f; p[size_t(P::dl_feedback)] = 1.1f; p[size_t(P::dl_time)] = 120.0f;
            p[size_t(P::dl_mode)] = float(mode); p[size_t(P::dl_pingpong)] = float(pp); p[size_t(P::dl_wow)] = 0.5f; p[size_t(P::dl_tone)] = 0.7f;
            auto y = impulse(d, [&](Delay& x) { x.setParams(p, 120.0); }, int(6.0 * kSr));
            bool finite = true; for (float v : y.L) finite &= std::isfinite(v); for (float v : y.R) finite &= std::isfinite(v);
            INFO("mode " << mode << " pingpong " << pp << ": peak " << peakOf(y.L));
            CHECK(finite);
            CHECK(peakOf(y.L) < 2.5); CHECK(peakOf(y.R) < 2.5);
            // Still ringing after 5 s (self-sustaining above 100 %), rather than decayed to nothing.
            CHECK(peakOf(slice(y.L, kSr, 5.0, 1.0)) > 0.05);
        }
}

TEST_CASE("M10: reverb RT60 is within ±20 % of Decay for Plate and Spring")
{
    for (int mode = 0; mode < 2; ++mode)
        for (float decay : { 0.6f, 1.5f, 4.0f })
        {
            Reverb r; ParamValues p = defaultParams(); p[size_t(P::rv_bypass)] = 0.0f; p[size_t(P::rv_mix)] = 1.0f; p[size_t(P::rv_decay)] = decay;
            p[size_t(P::rv_mode)] = float(mode); p[size_t(P::rv_damping)] = 0.0f; p[size_t(P::rv_predelay)] = 0.0f; p[size_t(P::rv_size)] = 0.5f;
            auto y = impulse(r, [&](Reverb& x) { x.setParams(p); }, int((decay * 2.0 + 1.0) * kSr));
            y.L[0] -= 1.0f;   // remove the dry impulse (mix law: dry + wet)
            const double t = rt60(y.L, kSr);
            INFO((mode ? "Spring" : "Plate") << " decay " << decay << " s: RT60 " << t << " s");
            CHECK_THAT(t, Catch::Matchers::WithinRel(double(decay), 0.2));
            bool finite = true; for (float v : y.L) finite &= std::isfinite(v); CHECK(finite);
        }
}

TEST_CASE("M10: 30 s of silence after a tail costs no more than the tail itself (denormals flushed) and ends at exact zero")
{
    ParamValues p = fxBase();
    p[size_t(P::rv_bypass)] = 0.0f; p[size_t(P::rv_decay)] = 3.0f; p[size_t(P::dl_bypass)] = 0.0f; p[size_t(P::dl_feedback)] = 0.6f; p[size_t(P::ch_bypass)] = 0.0f;
    Synth s; s.setParams(p); s.prepare(kSr, 512); s.setSafetyLimiter(false);
    std::vector<float> L(512), R(512); Transport tr;
    MidiEvent on; on.type = MidiType::NoteOn; on.note = 55; on.value = 0.9f; MidiEvent off = on; off.type = MidiType::NoteOff;
    s.process(L.data(), R.data(), 512, nullptr, nullptr, &on, 1, tr);
    for (int i = 0; i < 40; ++i) s.process(L.data(), R.data(), 512, nullptr, nullptr, nullptr, 0, tr);
    s.process(L.data(), R.data(), 512, nullptr, nullptr, &off, 1, tr);
    auto timeBlocks = [&](int blocks) { auto t0 = std::chrono::steady_clock::now(); for (int i = 0; i < blocks; ++i) s.process(L.data(), R.data(), 512, nullptr, nullptr, nullptr, 0, tr); return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count(); };
    const int blocksPer10s = int(10.0 * kSr / 512.0);
    const double tail = timeBlocks(blocksPer10s);          // 0-10 s after release: reverb/delay tail audible
    timeBlocks(blocksPer10s * 2);                          // 10-30 s: fading into nothing
    const double silence = timeBlocks(blocksPer10s);       // 30-40 s: should be dead quiet and cheap
    INFO("tail 10 s: " << tail * 1000.0 << " ms, silence 10 s: " << silence * 1000.0 << " ms");
    CHECK(silence < tail * 1.5 + 0.02);
    bool zero = true; for (int i = 0; i < 512; ++i) zero &= (L[size_t(i)] == 0.0f && R[size_t(i)] == 0.0f);
    CHECK(zero);
}

TEST_CASE("M10: chorus is stereo and its modes differ; the FX chain is block-size invariant and leaves a tail")
{
    ParamValues p = fxBase(); p[size_t(P::ch_bypass)] = 0.0f; p[size_t(P::ch_mix)] = 1.0f;
    auto a = renderStereo(p, { { 60, 0.0, 1.0, 0.8f } }, 1.2);
    CHECK(maxDiff(slice(a.L, kSr, 0.3, 0.5), slice(a.R, kSr, 0.3, 0.5)) > 0.01);
    p[size_t(P::ch_mode)] = 1.0f; auto b = renderStereo(p, { { 60, 0.0, 1.0, 0.8f } }, 1.2);
    CHECK(maxDiff(a.L, b.L) > 0.01);
    // Everything on, variable vs fixed blocks: identical.
    ParamValues q = fxBase(); q[size_t(P::ch_bypass)] = 0.0f; q[size_t(P::dl_bypass)] = 0.0f; q[size_t(P::dl_mode)] = 1.0f; q[size_t(P::dl_wow)] = 0.6f; q[size_t(P::rv_bypass)] = 0.0f;
    auto f = renderStereo(q, kNote, 1.5, false), v = renderStereo(q, kNote, 1.5, true, 5);
    CHECK(maxDiff(f.L, v.L) == 0.0); CHECK(maxDiff(f.R, v.R) == 0.0);
    // Tail: with the reverb on, 0.5 s after release there is still sound; with everything bypassed, none.
    CHECK(peakOf(slice(f.L, kSr, 1.2, 0.3)) > 1e-3);
    CHECK(peakOf(slice(renderStereo(fxBase(), kNote, 1.5).L, kSr, 1.2, 0.3)) == 0.0);
}
