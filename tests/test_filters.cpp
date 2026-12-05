// M6 acceptance: Filter 1 "Scream", Filter 2 "Shape", routing, Married, key track, ENV3.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "TestUtils.h"
#include "dsp/Filters.h"
#include <cmath>

using namespace additive::dsp;
using namespace additive::analysis;
using namespace testutil;

namespace {

constexpr double kSr = 192000.0;    // filters run at the processing rate

// Magnitude response from an impulse response (raw FFT; the IR decays inside the frame).
struct Response
{
    std::vector<double> mag; size_t N; double sr;
    double dbAt(double hz) const
    {
        const double b = hz * double(N) / sr; const size_t i = size_t(b); const double f = b - double(i);
        return toDb(mag[i] + f * (mag[std::min(i + 1, mag.size() - 1)] - mag[i]));
    }
};
template <typename Filter>
Response response(Filter& flt, double sr, size_t N = 1 << 17, float ampl = 1.0e-3f)
{
    std::vector<cfloat> buf(N, cfloat(0.0, 0.0));
    for (size_t i = 0; i < N; ++i) buf[i] = cfloat(double(flt.process(i == 0 ? ampl : 0.0f)) / double(ampl), 0.0);
    fft(buf);
    Response r; r.N = N; r.sr = sr; r.mag.resize(N / 2 + 1);
    for (size_t k = 0; k <= N / 2; ++k) r.mag[k] = std::abs(buf[k]);
    return r;
}

ParamValues base()
{
    ParamValues p = defaultParams();
    p[size_t(P::con_bypass)] = 1.0f; p[size_t(P::env2_velocity)] = 0.0f; p[size_t(P::env2_attack)] = 0.002f;
    return p;
}

// Hold one note and return the voice's effective cutoffs after the smoothers settle.
struct Held
{
    Synth synth; ParamValues p; std::vector<float> L, R; Transport tr;
    explicit Held(ParamValues params, int note) : p(std::move(params))
    {
        synth.setParams(p); synth.prepare(48000.0, 64); synth.setSafetyLimiter(false); L.assign(64, 0.0f); R.assign(64, 0.0f);
        MidiEvent e; e.type = MidiType::NoteOn; e.note = uint8_t(note); e.value = 0.8f;
        synth.process(L.data(), R.data(), 64, nullptr, nullptr, &e, 1, tr);
        settle();
    }
    void settle() { synth.setParams(p); for (int i = 0; i < 300; ++i) synth.process(L.data(), R.data(), 64, nullptr, nullptr, nullptr, 0, tr); }
    const Voice& voice() const { for (int i = 0; i < kMaxVoices; ++i) if (synth.voice(i).isActive()) return synth.voice(i); return synth.voice(0); }
};

} // namespace

TEST_CASE("M6: F1 LP slope is ~12 dB/oct and the modes are right")
{
    ScreamFilter f; f.prepare(kSr);
    f.setControl(1000.0, 0.0f, 0.0f, F1Mode::LP, 0);
    auto lp = response(f, kSr);
    INFO("LP: DC " << lp.dbAt(20.0) << ", 4 kHz " << lp.dbAt(4000.0) << ", 8 kHz " << lp.dbAt(8000.0));
    CHECK_THAT(lp.dbAt(20.0), Catch::Matchers::WithinAbs(0.0, 0.5));
    CHECK_THAT(lp.dbAt(8000.0) - lp.dbAt(4000.0), Catch::Matchers::WithinAbs(-12.0, 1.0));
    f.reset(); f.setControl(1000.0, 0.0f, 0.0f, F1Mode::HP, 0);
    auto hp = response(f, kSr);
    CHECK_THAT(hp.dbAt(20000.0), Catch::Matchers::WithinAbs(0.0, 0.5));
    CHECK_THAT(hp.dbAt(125.0) - hp.dbAt(250.0), Catch::Matchers::WithinAbs(-12.0, 1.0));
    f.reset(); f.setControl(1000.0, 0.5f, 0.0f, F1Mode::BP, 0);       // res 0.5: k = 1, unity peak
    auto bp = response(f, kSr);
    CHECK(bp.dbAt(1000.0) > bp.dbAt(250.0) + 10.0);
    CHECK(bp.dbAt(1000.0) > bp.dbAt(4000.0) + 10.0);
}

TEST_CASE("M6: F1 self-oscillates with no input at max resonance and tracks the keyboard")
{
    auto p = base();
    p[size_t(P::osc1_level)] = 0.0f; p[size_t(P::osc1_on)] = 0.0f;         // no input at all
    p[size_t(P::f1_cutoff)] = 261.63f; p[size_t(P::f1_res)] = 1.2f; p[size_t(P::f1_keytrack)] = 1.0f;
    p[size_t(P::f1_mode)] = 2.0f;                                             // BP output
    for (int note : { 36, 48, 60, 72, 84 })                                   // C2 .. C6
    {
        Synth synth; RenderOpts o; o.dur = 1.5;
        auto x = render(synth, p, { { note, 0.0, 1.5 } }, o);
        auto seg = slice(x, o.sr, 0.7, 0.7);
        auto st = stats(seg);
        auto s = spectrum(seg, o.sr, 1 << 18);
        const double expected = midiToHz(double(note));
        const double got = s.peakFreqNear(expected, 40);
        const double cents = 1200.0 * std::log2(got / expected);
        INFO("note " << note << ": level " << toDb(st.rms) << " dB RMS, " << got << " Hz vs " << expected << " Hz = " << cents << " cents");
        CHECK(toDb(st.rms) > -20.0);                                           // it oscillates
        CHECK(std::fabs(cents) < 15.0);                                        // and tracks
        CHECK(!st.hasNaN);
    }
}

TEST_CASE("M6: F2 impulse response decays at max resonance")
{
    ShapeFilter f; f.prepare(kSr);
    f.setControl(1000.0, 1.0f, 0.0f, F2Mode::BP, 0);
    const int n = int(kSr * 0.5);
    double early = 0.0, late = 0.0;
    for (int i = 0; i < n; ++i)
    {
        const double y = double(f.process(i == 0 ? 0.5f : 0.0f));
        if (i < n / 10) early += y * y; else if (i >= n * 9 / 10) late += y * y;
    }
    INFO("early energy " << toDb(std::sqrt(early)) << " dB, late " << toDb(std::sqrt(late)) << " dB");
    CHECK(late < early * 1.0e-8);
    CHECK(early > 0.0);
}

TEST_CASE("M6: F2 mode responses are correct")
{
    ShapeFilter f; f.prepare(kSr);
    f.setControl(1000.0, 0.0f, 0.0f, F2Mode::LP, 0);
    auto lp = response(f, kSr);
    CHECK_THAT(lp.dbAt(20.0), Catch::Matchers::WithinAbs(0.0, 0.5));
    CHECK_THAT(lp.dbAt(8000.0) - lp.dbAt(4000.0), Catch::Matchers::WithinAbs(-12.0, 1.0));
    f.reset(); f.setControl(1000.0, 0.0f, 0.0f, F2Mode::HP, 0);
    auto hp = response(f, kSr);
    CHECK_THAT(hp.dbAt(20000.0), Catch::Matchers::WithinAbs(0.0, 0.5));
    CHECK_THAT(hp.dbAt(125.0) - hp.dbAt(250.0), Catch::Matchers::WithinAbs(-12.0, 1.0));
    f.reset(); f.setControl(1000.0, 0.0f, 0.0f, F2Mode::BP, 0);
    auto bp = response(f, kSr);
    CHECK_THAT(bp.dbAt(250.0) - bp.dbAt(125.0), Catch::Matchers::WithinAbs(6.0, 1.0));      // 6 dB/oct skirts
    CHECK_THAT(bp.dbAt(4000.0) - bp.dbAt(8000.0), Catch::Matchers::WithinAbs(6.0, 1.0));
    f.reset(); f.setControl(1000.0, 0.0f, 0.0f, F2Mode::Notch, 0);
    auto notch = response(f, kSr);
    INFO("notch at 1 kHz " << notch.dbAt(1000.0) << " dB, 50 Hz " << notch.dbAt(50.0) << ", 20 kHz " << notch.dbAt(20000.0));
    CHECK(notch.dbAt(1000.0) < -40.0);
    CHECK_THAT(notch.dbAt(50.0), Catch::Matchers::WithinAbs(0.0, 0.5));
    CHECK_THAT(notch.dbAt(20000.0), Catch::Matchers::WithinAbs(0.0, 0.5));
    // Resonance raises the peak but never beyond the cap (Q 10 -> +20 dB).
    f.reset(); f.setControl(1000.0, 1.0f, 0.0f, F2Mode::LP, 0);
    auto res = response(f, kSr);
    CHECK(res.dbAt(1000.0) > 15.0);
    CHECK(res.dbAt(1000.0) < 21.0);
}

TEST_CASE("M6: key track 100% doubles the cutoff per octave")
{
    auto p = base(); p[size_t(P::f1_cutoff)] = 1000.0f; p[size_t(P::f1_keytrack)] = 1.0f;
    p[size_t(P::f2_cutoff)] = 500.0f; p[size_t(P::f2_keytrack)] = 1.0f;
    for (int note : { 48, 60, 72, 84 })
    {
        Held h(p, note);
        const double expect1 = 1000.0 * std::exp2((note - 60) / 12.0), expect2 = 500.0 * std::exp2((note - 60) / 12.0);
        INFO("note " << note << ": F1 " << h.voice().filter1Hz() << " Hz, F2 " << h.voice().filter2Hz() << " Hz");
        CHECK_THAT(h.voice().filter1Hz(), Catch::Matchers::WithinRel(expect1, 0.03));
        CHECK_THAT(h.voice().filter2Hz(), Catch::Matchers::WithinRel(expect2, 0.03));
    }
    // 0% key track: cutoff does not move.
    p[size_t(P::f1_keytrack)] = 0.0f;
    Held h(p, 84);
    CHECK_THAT(h.voice().filter1Hz(), Catch::Matchers::WithinRel(1000.0, 0.01));
}

TEST_CASE("M6: Married mode holds the semitone offset across a full cutoff sweep")
{
    auto p = base(); p[size_t(P::flt_married)] = 1.0f; p[size_t(P::flt_offset)] = 7.0f;   // a fifth above
    p[size_t(P::f1_keytrack)] = 1.0f; p[size_t(P::f2_keytrack)] = 0.0f;                   // F2's own key track is ignored
    Held h(p, 72);
    for (float cutoff : { 30.0f, 100.0f, 300.0f, 1000.0f, 3000.0f, 10000.0f })
    {
        h.p[size_t(P::f1_cutoff)] = cutoff; h.settle();
        const double ratio = h.voice().filter2Hz() / h.voice().filter1Hz();
        INFO("cutoff " << cutoff << ": F1 " << h.voice().filter1Hz() << " Hz, F2 " << h.voice().filter2Hz() << " Hz, ratio " << ratio);
        CHECK_THAT(ratio, Catch::Matchers::WithinRel(std::exp2(7.0 / 12.0), 0.01));
        CHECK_THAT(h.voice().filter1Hz(), Catch::Matchers::WithinRel(double(cutoff) * 2.0, 0.03));   // key track from C4 -> C5
    }
    // Clamp: the pair never exceeds 0.45 x the processing rate.
    h.p[size_t(P::f1_cutoff)] = 20000.0f; h.p[size_t(P::flt_offset)] = 48.0f; h.settle();
    CHECK(h.voice().filter2Hz() <= 0.45 * 48000.0 * h.synth.oversampling() + 1.0);
    // ENV3 moves both while married: a sustained envelope at +50% raises both by 5 octaves.
    h.p[size_t(P::f1_cutoff)] = 100.0f; h.p[size_t(P::flt_offset)] = 0.0f; h.p[size_t(P::env3_amount)] = 0.5f;
    h.p[size_t(P::env3_sustain)] = 1.0f; h.p[size_t(P::env3_attack)] = 0.001f; h.settle();
    INFO("ENV3: F1 " << h.voice().filter1Hz() << " Hz, F2 " << h.voice().filter2Hz() << " Hz");
    CHECK_THAT(h.voice().filter1Hz(), Catch::Matchers::WithinRel(100.0 * 2.0 * 32.0, 0.05));
    CHECK_THAT(h.voice().filter2Hz(), Catch::Matchers::WithinRel(h.voice().filter1Hz(), 0.01));
}

TEST_CASE("M6: routings differ and the parallel balance works")
{
    auto p = base(); p[size_t(P::osc1_shape)] = 0.5f;
    p[size_t(P::f1_cutoff)] = 300.0f; p[size_t(P::f1_res)] = 0.5f; p[size_t(P::f2_cutoff)] = 3000.0f; p[size_t(P::f2_mode)] = 0.0f;
    std::vector<std::vector<float>> outs;
    for (int routing = 0; routing < 3; ++routing)
    {
        p[size_t(P::flt_routing)] = float(routing);
        Synth s; RenderOpts o; o.dur = 1.0;
        outs.push_back(slice(render(s, p, { { 45, 0.0, 1.0 } }, o), o.sr, 0.3, 0.5));
    }
    auto rmsDb = [](const std::vector<float>& x) { return toDb(stats(x).rms); };
    INFO("F1>F2 " << rmsDb(outs[0]) << " dB, F2>F1 " << rmsDb(outs[1]) << " dB, parallel " << rmsDb(outs[2]) << " dB");
    // Series LP 300 then HP 3k leaves little; parallel keeps both bands.
    CHECK(rmsDb(outs[2]) > rmsDb(outs[0]) + 6.0);
    // Balance hard left = F1 only, hard right = F2 only, and they differ.
    p[size_t(P::flt_routing)] = 2.0f; p[size_t(P::flt_balance)] = -1.0f;
    Synth sa; RenderOpts o; o.dur = 1.0; auto a = slice(render(sa, p, { { 45, 0.0, 1.0 } }, o), o.sr, 0.3, 0.5);
    p[size_t(P::flt_balance)] = 1.0f;
    Synth sb; auto b = slice(render(sb, p, { { 45, 0.0, 1.0 } }, o), o.sr, 0.3, 0.5);
    const double hfA = toDb(spectrum(a, o.sr).peakNear(3630.0)), hfB = toDb(spectrum(b, o.sr).peakNear(3630.0));   // 33rd harmonic of 110 Hz
    INFO("3.6 kHz content: F1 only " << hfA << " dB, F2 only " << hfB << " dB");
    CHECK(hfB > hfA + 20.0);
}

TEST_CASE("M6: cutoff sweep is zipper-free")
{
    auto p = base(); p[size_t(P::osc1_shape)] = 0.5f; p[size_t(P::f1_res)] = 0.3f;
    RenderOpts o; o.dur = 2.5;
    Synth s1; auto stat = slice(render(s1, p, { { 45, 0.0, 2.5 } }, o), o.sr, 0.5, 1.5);
    o.automate = [](ParamValues& pv, double t) { pv[size_t(P::f1_cutoff)] = float(std::exp2(std::lerp(std::log2(200.0), std::log2(8000.0), std::clamp((t - 0.5) / 1.5, 0.0, 1.0)))); };
    Synth s2; auto swept = slice(render(s2, p, { { 45, 0.0, 2.5 } }, o), o.sr, 0.5, 1.5);
    const double dStatic = maxSampleDelta(stat.data(), stat.size()).maxDelta;
    const double dSweep = maxSampleDelta(swept.data(), swept.size()).maxDelta;
    const double flux = maxSpectralFlux(swept.data(), swept.size(), 2048);
    INFO("static max delta " << dStatic << ", sweep max delta " << dSweep << ", sweep flux " << flux);
    CHECK(dSweep <= dStatic * 1.1);
    CHECK(flux < 0.25);
}
