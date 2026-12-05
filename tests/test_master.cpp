// M9 acceptance: Squash depth 0 nulls, Pre/Post-FX reorders the chain, Chord Drive, Width, the safety limiter
// never exceeds -0.3 dBFS, and Console is the last tone stage (chain-order tests).
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "TestUtils.h"
#include "dsp/Master.h"
#include <cmath>

using namespace additive::dsp;
using namespace additive::analysis;
using namespace testutil;

namespace {

constexpr double kSr = 48000.0;

struct Stereo { std::vector<float> L, R; };

// Stereo render of the whole synth (limiter ON unless told otherwise) with an optional FX hook.
Stereo renderStereo(ParamValues p, const std::vector<Note>& notes, double dur, Synth::FxHook hook = nullptr, void* ctx = nullptr, bool limiter = true, int block = 64)
{
    Synth synth; synth.setParams(p); synth.prepare(kSr, block); synth.setFxHookForTests(hook, ctx); synth.setSafetyLimiter(limiter);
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
    int pos = 0; size_t ei = 0; std::vector<MidiEvent> blockEvs; Transport tr;
    while (pos < total)
    {
        const int n = std::min(block, total - pos);
        blockEvs.clear();
        while (ei < evs.size() && evs[ei].sample < pos + n) { MidiEvent e = evs[ei].e; e.sampleOffset = std::max(0, evs[ei].sample - pos); blockEvs.push_back(e); ++ei; }
        synth.setParams(p);
        synth.process(out.L.data() + pos, out.R.data() + pos, n, nullptr, nullptr, blockEvs.data(), int(blockEvs.size()), tr);
        pos += n;
    }
    return out;
}

ParamValues base()
{
    ParamValues p = defaultParams();
    p[size_t(P::env2_velocity)] = 0.0f; p[size_t(P::env2_attack)] = 0.002f; p[size_t(P::osc1_shape)] = 0.5f;
    return p;
}
double peakOf(const std::vector<float>& x) { double m = 0.0; for (float v : x) m = std::max(m, double(std::fabs(v))); return m; }
double maxDiff(const std::vector<float>& a, const std::vector<float>& b) { double m = 0.0; for (size_t i = 0; i < a.size(); ++i) m = std::max(m, double(std::fabs(a[i] - b[i]))); return m; }
const std::vector<Note> kChord = { { 48, 0.0, 1.5, 0.9f }, { 52, 0.0, 1.5, 0.9f }, { 55, 0.0, 1.5, 0.9f } };

void gainHook(void* ctx, float* L, float* R, int n) { const float g = *static_cast<float*>(ctx); for (int i = 0; i < n; ++i) { L[i] *= g; R[i] *= g; } }
void stereoHook(void*, float* /*L*/, float* R, int n) { for (int i = 0; i < n; ++i) R[i] = 0.0f; }   // makes a hard-left signal
struct Capture { std::vector<float> L; };
void captureHook(void* ctx, float* L, float*, int n) { auto* c = static_cast<Capture*>(ctx); c->L.insert(c->L.end(), L, L + n); }

} // namespace

TEST_CASE("M9: Squash at Depth 0 nulls (exact bypass) and does something above it")
{
    ParamValues p = base(); p[size_t(P::con_bypass)] = 1.0f;
    auto ref = renderStereo(p, kChord, 1.0);
    ParamValues q = p; q[size_t(P::sq_depth)] = 0.0f; q[size_t(P::sq_in)] = 12.0f; q[size_t(P::sq_gain_lo)] = -12.0f; q[size_t(P::sq_gain_hi)] = 12.0f; q[size_t(P::sq_time)] = 0.1f; q[size_t(P::sq_up)] = 1.0f;
    auto zero = renderStereo(q, kChord, 1.0);
    CHECK(maxDiff(ref.L, zero.L) == 0.0);
    q[size_t(P::sq_depth)] = 0.8f;
    auto on = renderStereo(q, kChord, 1.0);
    CHECK(maxDiff(ref.L, on.L) > 0.05);
    // Module-level: a steady band at -40 dBFS gets lifted (upward), one at -6 dBFS gets reduced (downward).
    CHECK(Squash::staticGainDb(-40.0f, 1.0f, 1.0f, 0.0f) > 5.0f);
    CHECK(Squash::staticGainDb(-6.0f, 1.0f, 0.0f, 1.0f) < -5.0f);
    CHECK(Squash::staticGainDb(-40.0f, 0.0f, 1.0f, 1.0f) == 0.0f);
    CHECK(Squash::staticGainDb(-70.0f, 1.0f, 1.0f, 1.0f) == 0.0f);   // silence is not pumped up
}

TEST_CASE("M9: the Squash Pre/Post-FX switch provably reorders the chain")
{
    ParamValues p = base(); p[size_t(P::con_bypass)] = 1.0f;
    p[size_t(P::sq_depth)] = 1.0f; p[size_t(P::sq_up)] = 1.0f; p[size_t(P::sq_down)] = 1.0f; p[size_t(P::sq_time)] = 0.2f;
    float g = 0.1f;   // the "FX": -20 dB
    p[size_t(P::sq_position)] = 0.0f;
    auto pre = renderStereo(p, kChord, 1.5, gainHook, &g, false);
    p[size_t(P::sq_position)] = 1.0f;
    auto post = renderStereo(p, kChord, 1.5, gainHook, &g, false);
    auto sp = slice(pre.L, kSr, 0.5, 0.9), ss = slice(post.L, kSr, 0.5, 0.9);
    const double rp = toDb(stats(sp).rms), rs = toDb(stats(ss).rms);
    INFO("pre-FX squash: " << rp << " dB, post-FX squash: " << rs << " dB");
    // Pre: compress the loud chord, then -20 dB. Post: -20 dB first, then the upward compressor lifts the quiet signal.
    CHECK(rs > rp + 6.0);
    // The hook sees different signals too: squashed (pre) vs raw (post).
    Capture cPre, cPost;
    p[size_t(P::sq_position)] = 0.0f; renderStereo(p, kChord, 1.0, captureHook, &cPre);
    p[size_t(P::sq_position)] = 1.0f; renderStereo(p, kChord, 1.0, captureHook, &cPost);
    CHECK(maxDiff(cPre.L, cPost.L) > 0.05);
}

TEST_CASE("M9: Chord Drive distorts the summed chord (intermodulation), bypass is exact, every type is finite")
{
    ParamValues p = base(); p[size_t(P::con_bypass)] = 1.0f;
    std::vector<Note> two = { { 48, 0.0, 1.5, 0.9f }, { 52, 0.0, 1.5, 0.9f } };   // C3 + E3: difference tone 34 Hz
    // Limiter off here: two full-level notes would otherwise ride the limiter at their beat rate, which is itself IM.
    auto dry = renderStereo(p, two, 1.5, nullptr, nullptr, false);
    ParamValues q = p; q[size_t(P::cd_bypass)] = 0.0f; q[size_t(P::cd_type)] = 4.0f; q[size_t(P::cd_drive)] = 30.0f;
    auto hot = renderStereo(q, two, 1.5, nullptr, nullptr, false);
    auto sd = slice(dry.L, kSr, 0.5, 1.0), sh = slice(hot.L, kSr, 0.5, 1.0);
    auto specD = spectrum(sd, kSr), specH = spectrum(sh, kSr);
    const double f1 = 440.0 * std::pow(2.0, (48 - 69) / 12.0), f2 = 440.0 * std::pow(2.0, (52 - 69) / 12.0);
    const double imD = toDb(specD.peakNear(f2 - f1) / specD.peakNear(f1)), imH = toDb(specH.peakNear(f2 - f1) / specH.peakNear(f1));
    INFO("difference tone rel. to fundamental: dry " << imD << " dBc, chord drive " << imH << " dBc");
    CHECK(imH > imD + 20.0);
    // Bypass nulls against the default (bypassed) chain whatever the other Chord Drive settings are.
    ParamValues b = p; b[size_t(P::cd_drive)] = 40.0f; b[size_t(P::cd_tone)] = 1.0f; b[size_t(P::cd_output)] = -12.0f;
    CHECK(maxDiff(dry.L, renderStereo(b, two, 1.5, nullptr, nullptr, false).L) == 0.0);
    for (int t = 0; t < 6; ++t)
    {
        ParamValues r = q; r[size_t(P::cd_type)] = float(t); r[size_t(P::cd_drive)] = 24.0f; r[size_t(P::cd_tone)] = 0.5f;
        auto y = renderStereo(r, kChord, 0.8);
        bool finite = true; for (float v : y.L) finite &= std::isfinite(v);
        INFO("type " << t); CHECK(finite); CHECK(peakOf(y.L) > 0.05);
    }
}

TEST_CASE("M9: Width 0 collapses to mono and 200 % doubles the side signal")
{
    ParamValues p = base(); p[size_t(P::con_bypass)] = 1.0f;
    p[size_t(P::width)] = 1.0f; auto w1 = renderStereo(p, kChord, 0.6, stereoHook, nullptr, false);
    p[size_t(P::width)] = 0.0f; auto w0 = renderStereo(p, kChord, 0.6, stereoHook, nullptr, false);
    p[size_t(P::width)] = 2.0f; auto w2 = renderStereo(p, kChord, 0.6, stereoHook, nullptr, false);
    auto s1L = slice(w1.L, kSr, 0.3, 0.25), s1R = slice(w1.R, kSr, 0.3, 0.25), s0L = slice(w0.L, kSr, 0.3, 0.25), s0R = slice(w0.R, kSr, 0.3, 0.25), s2L = slice(w2.L, kSr, 0.3, 0.25), s2R = slice(w2.R, kSr, 0.3, 0.25);
    CHECK(maxDiff(s0L, s0R) < 1e-6);                                       // mono
    CHECK(stats(s1R).rms < 1e-6);                                          // hook made it hard left: R = 0 at width 1
    CHECK_THAT(stats(s2L).rms / stats(s1L).rms, Catch::Matchers::WithinAbs(1.5, 0.02));   // M + 2S = 1.5 L
    CHECK_THAT(stats(s2R).rms / stats(s1L).rms, Catch::Matchers::WithinAbs(0.5, 0.02));   // M - 2S = -0.5 L
}

TEST_CASE("M9: the safety limiter keeps a hot render at or below -0.3 dBFS and is transparent below it")
{
    ParamValues p = base(); p[size_t(P::output_gain)] = 24.0f; p[size_t(P::cd_bypass)] = 0.0f; p[size_t(P::cd_type)] = 4.0f; p[size_t(P::cd_drive)] = 36.0f;
    std::vector<Note> four = kChord; four.push_back({ 60, 0.0, 1.5, 1.0f });
    auto hot = renderStereo(p, four, 1.5);
    const double thr = double(SafetyLimiter::threshold());
    INFO("peak " << peakOf(hot.L) << " thr " << thr);
    CHECK(peakOf(hot.L) <= thr + 1e-6); CHECK(peakOf(hot.R) <= thr + 1e-6);
    CHECK(stats(slice(hot.L, kSr, 0.5, 0.5)).rms > 0.3);
    // Pre-limiter it clips hard
    CHECK(peakOf(renderStereo(p, four, 1.5, nullptr, nullptr, false).L) > 1.5);
    // Transparent: a quiet render is bit-identical with the limiter on and off.
    ParamValues q = base(); q[size_t(P::output_gain)] = -12.0f;
    CHECK(maxDiff(renderStereo(q, kChord, 1.0).L, renderStereo(q, kChord, 1.0, nullptr, nullptr, false).L) == 0.0);
}

TEST_CASE("M9: Console is the last tone stage (after Output gain and Chord Drive), the limiter after Console")
{
    // (a) Output gain before Console: a -58 dB signal (level 0.02, gain -24 dB) sees no distortion from the Console's
    //     max Input drive; were Console before Output gain it would get the full-scale voice (THD ~ -30 dB).
    ParamValues p = base(); p[size_t(P::output_gain)] = -24.0f; p[size_t(P::osc1_level)] = 0.02f; p[size_t(P::con_input)] = 1.0f; p[size_t(P::osc1_shape)] = 0.0f;
    auto quiet = renderStereo(p, { { 57, 0.0, 1.5, 0.9f } }, 1.5);
    auto sq = slice(quiet.L, kSr, 0.5, 1.0);
    auto h = harmonics(spectrum(sq, kSr), 220.0, 8);
    INFO("THD with Console at max drive on a -58 dB signal: " << h.thdDb << " dB");
    CHECK(h.thdDb < -50.0);
    // (b) Console output trim +24 dB still ends at the limiter ceiling: the limiter sits after Console.
    ParamValues q = base(); q[size_t(P::con_output)] = 24.0f;
    auto loud = renderStereo(q, kChord, 1.0);
    CHECK(peakOf(loud.L) <= double(SafetyLimiter::threshold()) + 1e-6); CHECK(peakOf(loud.L) > 0.9);
    // (c) Console EQ acts on the Chord Drive's output: +16 dB high shelf lifts the clipper's harmonics above 12 kHz
    //     (an EQ before a hard clipper could not change the clipped waveform's spectrum this much).
    ParamValues r = base(); r[size_t(P::output_gain)] = -12.0f; r[size_t(P::cd_bypass)] = 0.0f; r[size_t(P::cd_type)] = 4.0f; r[size_t(P::cd_drive)] = 36.0f; r[size_t(P::osc1_shape)] = 0.0f;
    auto flat = renderStereo(r, { { 36, 0.0, 1.5, 1.0f } }, 1.5);
    r[size_t(P::con_high_gain)] = 16.0f;
    auto bright = renderStereo(r, { { 36, 0.0, 1.5, 1.0f } }, 1.5);
    auto sf = spectrum(slice(flat.L, kSr, 0.5, 1.0), kSr), sb = spectrum(slice(bright.L, kSr, 0.5, 1.0), kSr);
    double hfF = 0.0, hfB = 0.0, fundF = sf.peakNear(65.4), fundB = sb.peakNear(65.4);
    for (size_t k = sf.hzToBin(14000.0); k < sf.hzToBin(20000.0); ++k) { hfF += sf.magnitude[k] * sf.magnitude[k]; hfB += sb.magnitude[k] * sb.magnitude[k]; }
    const double lift = toDb(std::sqrt(hfB) / fundB) - toDb(std::sqrt(hfF) / fundF);
    INFO("HF (14-20 kHz) lift relative to the fundamental with +16 dB high shelf: " << lift << " dB");
    CHECK(lift > 10.0);
}
