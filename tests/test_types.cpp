// M4 acceptance: signature and analog distortion types (Op-Amp, Transformer, Crossover, Self-Warp,
// Sag, Console) measured on the Matrix directly with generated sines, plus a random-parameter fuzz.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "TestUtils.h"
#include "dsp/Master.h"
#include "dsp/Matrix.h"
#include <cmath>
#include <cstdlib>
#include <random>

using namespace additive::dsp;
using namespace additive::analysis;
using namespace testutil;

namespace {

// One matrix slot (slot 1) with auto-gain off, processed at `procRate` on a generated signal.
struct Rig
{
    Matrix m; ParamValues p = defaultParams(); double sr;
    explicit Rig(double procRate) : sr(procRate)
    {
        p[size_t(P::mx_autogain)] = 0.0f;
        m.prepare(procRate, 48000.0);
    }
    void slot(DistType type, float driveDb, float bias = 0.0f, float tone = 0.0f)
    {
        const size_t b = size_t(P::mx1_type);
        p[b] = float(int(type)); p[b + 1] = driveDb; p[b + 2] = bias; p[b + 3] = tone; p[b + 4] = 1.0f; p[b + 5] = 0.0f; p[b + 6] = 0.0f;
    }
    std::vector<float> run(std::vector<float> x)
    {
        m.reset(); m.setParams(p); m.snapParams();
        m.process(x.data(), int(x.size()));
        return x;
    }
};

std::vector<float> sine(double sr, double f, double amp, double seconds)
{
    std::vector<float> x(size_t(sr * seconds), 0.0f);
    for (size_t i = 0; i < x.size(); ++i) x[i] = float(amp * std::sin(2.0 * M_PI * f * double(i) / sr));
    return x;
}

// THD of the steady part (skips the first 0.1 s).
double thdOf(const std::vector<float>& y, double sr, double f0, int numHarm)
{
    auto seg = slice(y, sr, 0.1, 0.5);
    auto s = spectrum(seg, sr, 1 << 17);
    return harmonics(s, f0, numHarm).thdDb;
}
double peakIn(const std::vector<float>& y, double sr, double from, double len)
{
    auto seg = slice(y, sr, from, len);
    return stats(seg).peak;
}

} // namespace

TEST_CASE("M4: Op-Amp distortion rises with frequency (slew limiting)")
{
    Rig r(192000.0); r.slot(DistType::OpAmp, 0.0f, 0.0f, -1.0f);
    const double thdLo = thdOf(r.run(sine(r.sr, 200.0, 0.5, 0.7)), r.sr, 200.0, 32);
    const double thdHi = thdOf(r.run(sine(r.sr, 5000.0, 0.5, 0.7)), r.sr, 5000.0, 8);
    INFO("THD 200 Hz " << thdLo << " dB, 5 kHz " << thdHi << " dB");
    CHECK(thdHi > thdLo + 6.0);
}

TEST_CASE("M4: Transformer saturates the low end first")
{
    Rig r(192000.0); r.slot(DistType::Transformer, 6.0f);
    const double thdLo = thdOf(r.run(sine(r.sr, 50.0, 0.5, 0.7)), r.sr, 50.0, 32);
    const double thdHi = thdOf(r.run(sine(r.sr, 1000.0, 0.5, 0.7)), r.sr, 1000.0, 32);
    INFO("THD 50 Hz " << thdLo << " dB, 1 kHz " << thdHi << " dB");
    CHECK(thdLo > thdHi + 6.0);
}

TEST_CASE("M4: Crossover gets dirtier as the signal gets quieter")
{
    Rig r(48000.0); r.slot(DistType::Crossover, 12.0f, 0.0f, 1.0f);
    const double thdLoud  = thdOf(r.run(sine(r.sr, 110.0, 0.25, 0.7)), r.sr, 110.0, 32);     // -6 dB (re 0.5)
    const double thdQuiet = thdOf(r.run(sine(r.sr, 110.0, 0.0315, 0.7)), r.sr, 110.0, 32);   // -24 dB
    INFO("THD loud " << thdLoud << " dB, quiet " << thdQuiet << " dB");
    CHECK(thdQuiet > thdLoud + 6.0);
    r.slot(DistType::Crossover, 12.0f, 0.0f, -1.0f);                                          // hard gap
    const double thdHard = thdOf(r.run(sine(r.sr, 110.0, 0.25, 0.7)), r.sr, 110.0, 32);
    INFO("THD hard gap " << thdHard << " dB");
    CHECK(thdHard > -40.0);
}

TEST_CASE("M4: Self-Warp sidebands scale with frequency unlike a static waveshaper")
{
    // A memoryless shaper's harmonic series does not depend on the input frequency; self phase
    // modulation's index (2*pi*f*depth) does, so its spectrum changes with pitch at equal drive.
    Rig w(192000.0); w.slot(DistType::SelfWarp, 24.0f, 0.0f, 1.0f);
    const double warpLo = thdOf(w.run(sine(w.sr, 110.0, 0.5, 0.7)), w.sr, 110.0, 32);
    const double warpHi = thdOf(w.run(sine(w.sr, 880.0, 0.5, 0.7)), w.sr, 880.0, 32);
    Rig t(192000.0); t.slot(DistType::Tape, 6.0f);
    const double tapeLo = thdOf(t.run(sine(t.sr, 110.0, 0.5, 0.7)), t.sr, 110.0, 32);
    const double tapeHi = thdOf(t.run(sine(t.sr, 880.0, 0.5, 0.7)), t.sr, 880.0, 32);
    INFO("Self-Warp THD 110 Hz " << warpLo << ", 880 Hz " << warpHi << " | Tape " << tapeLo << ", " << tapeHi);
    CHECK(warpHi > warpLo + 6.0);
    CHECK(std::fabs(tapeHi - tapeLo) < 0.5);
    CHECK(warpLo > -40.0);                       // it does distort at low pitch too
    // Bias adds asymmetry: even harmonics appear.
    w.slot(DistType::SelfWarp, 24.0f, 0.8f, 1.0f);
    auto seg = slice(w.run(sine(w.sr, 220.0, 0.5, 0.7)), w.sr, 0.1, 0.5);
    auto h = harmonics(spectrum(seg, w.sr, 1 << 17), 220.0, 8);
    INFO("H2 with bias " << h.levelDbc[1] << " dBc");
    CHECK(h.levelDbc[1] > -40.0);
}

TEST_CASE("M4: Sag lowers the clip threshold under sustained input and recovers per Tone")
{
    const double sr = 48000.0;
    auto signal = [&]() {
        auto a = sine(sr, 110.0, 0.5, 1.0), gap = std::vector<float>(size_t(sr * 0.2), 0.0f), b = sine(sr, 110.0, 0.5, 0.3);
        a.insert(a.end(), gap.begin(), gap.end()); a.insert(a.end(), b.begin(), b.end());
        return a;
    };
    for (float tone : { -1.0f, 1.0f })
    {
        Rig r(sr); r.slot(DistType::Sag, 12.0f, 0.0f, tone);
        auto y = r.run(signal());
        const double early = peakIn(y, sr, 0.0, 0.01), late = peakIn(y, sr, 0.9, 0.1), re = peakIn(y, sr, 1.2, 0.01);
        INFO("tone " << tone << ": early " << toDb(early) << " dB, late " << toDb(late) << " dB, after gap " << toDb(re) << " dB");
        CHECK(toDb(early) > toDb(late) + 3.0);
        if (tone < 0.0f) CHECK(toDb(re) > toDb(late) + 3.0);     // 50 ms recovery: back up after a 200 ms gap
        else             CHECK(toDb(re) < toDb(late) + 1.0);     // 2 s recovery: still sagged
    }
}

TEST_CASE("M4: Console type adds even harmonics and saturates low end first")
{
    Rig r(192000.0); r.slot(DistType::Console, 6.0f);
    auto seg = slice(r.run(sine(r.sr, 110.0, 0.5, 0.7)), r.sr, 0.1, 0.5);
    auto h = harmonics(spectrum(seg, r.sr, 1 << 17), 110.0, 16);
    INFO("H2 " << h.levelDbc[1] << " dBc, H3 " << h.levelDbc[2] << " dBc, THD " << h.thdDb);
    CHECK(h.levelDbc[1] > -40.0);
    const double thdLo = thdOf(r.run(sine(r.sr, 50.0, 0.5, 0.7)), r.sr, 50.0, 32);
    const double thdHi = thdOf(r.run(sine(r.sr, 2000.0, 0.5, 0.7)), r.sr, 2000.0, 16);
    INFO("THD 50 Hz " << thdLo << ", 2 kHz " << thdHi);
    CHECK(thdLo > thdHi + 3.0);
}

TEST_CASE("M4-M10: every type, filter, feedback, ext-in, modulation, master and FX setting survives a random-MIDI + random-parameter fuzz render without NaN or blow-up (60 s; ADDITIVE_FUZZ_SECONDS overrides)")
{
    Synth synth; ParamValues p = defaultParams();
    p[size_t(P::env2_attack)] = 0.005f; p[size_t(P::env2_release)] = 0.2f;
    const double sr = 48000.0; const int block = 512;
    const char* envDur = std::getenv("ADDITIVE_FUZZ_SECONDS");   // M11: the 10-minute acceptance run sets 600
    const double dur = envDur ? std::atof(envDur) : 60.0;
    synth.setParams(p); synth.prepare(sr, block);
    std::mt19937 rng(42);
    auto uni = [&](float lo, float hi) { return lo + (hi - lo) * float(rng() % 10000) / 9999.0f; };
    std::vector<float> L(size_t(block), 0.0f), R(size_t(block), 0.0f), sc(size_t(block), 0.0f);
    std::vector<MidiEvent> evs; int held[8] = { -1, -1, -1, -1, -1, -1, -1, -1 };
    const int total = int(sr * dur);
    double peak = 0.0; bool finite = true;
    for (int pos = 0; pos < total && finite; pos += block)
    {
        if (pos % 2400 == 0)   // every 50 ms: new random matrix / oscillator settings
        {
            p[size_t(P::mx_routing)] = float(rng() % 3);
            p[size_t(P::mx_oversample)] = float(rng() % 4);
            p[size_t(P::mx_in_trim)] = uni(-12.0f, 12.0f); p[size_t(P::mx_out_trim)] = uni(-12.0f, 12.0f);
            p[size_t(P::mx_dry)] = uni(0.0f, 1.0f); p[size_t(P::mx_balance)] = uni(-1.0f, 1.0f);
            p[size_t(P::mx_autogain)] = float(rng() % 2);
            p[size_t(P::osc1_shape)] = uni(0.0f, 1.0f); p[size_t(P::osc2_on)] = float(rng() % 2); p[size_t(P::osc2_shape)] = uni(0.0f, 1.0f);
            p[size_t(P::noise_level)] = uni(0.0f, 0.3f); p[size_t(P::sub_level)] = uni(0.0f, 0.5f);
            // Filters (M6): extreme settings included — full resonance, max drive, any routing / Married / offset.
            p[size_t(P::f1_cutoff)] = std::exp2(uni(std::log2(20.0f), std::log2(20000.0f))); p[size_t(P::f1_res)] = uni(0.0f, 1.2f);
            p[size_t(P::f1_drive)] = uni(0.0f, 24.0f); p[size_t(P::f1_mode)] = float(rng() % 3); p[size_t(P::f1_keytrack)] = uni(0.0f, 1.0f);
            p[size_t(P::f2_cutoff)] = std::exp2(uni(std::log2(20.0f), std::log2(20000.0f))); p[size_t(P::f2_res)] = uni(0.0f, 1.0f);
            p[size_t(P::f2_drive)] = uni(0.0f, 24.0f); p[size_t(P::f2_mode)] = float(rng() % 4); p[size_t(P::f2_keytrack)] = uni(0.0f, 1.0f);
            p[size_t(P::flt_routing)] = float(rng() % 3); p[size_t(P::flt_balance)] = uni(-1.0f, 1.0f);
            p[size_t(P::flt_married)] = float(rng() % 2); p[size_t(P::flt_offset)] = uni(-48.0f, 48.0f);
            p[size_t(P::env3_amount)] = uni(-1.0f, 1.0f);
            // Feedback + External In (M7): up to 110 %, both taps, both ext modes.
            p[size_t(P::fb_amount)] = uni(0.0f, 1.1f); p[size_t(P::fb_tap)] = float(rng() % 2); p[size_t(P::fb_tone)] = uni(-1.0f, 1.0f); p[size_t(P::fb_invert)] = float(rng() % 2);
            p[size_t(P::ext_mode)] = float(rng() % 2); p[size_t(P::ext_level)] = uni(0.0f, 1.0f);
            // Modulation (M8): random LFO settings and 16 random slots (any source, any destination index, any Via).
            for (int l = 0; l < 3; ++l)
            {
                const size_t b = size_t(offsetParam(P::lfo1_shape, l, kLfoStride));
                p[b] = float(rng() % 7); p[b + 1] = std::exp2(uni(std::log2(0.01f), std::log2(50.0f))); p[b + 2] = float(rng() % 2); p[b + 3] = float(rng() % 24);
                p[b + 4] = float(rng() % 2); p[b + 5] = float(rng() % 2); p[b + 6] = uni(0.0f, 360.0f); p[b + 7] = uni(0.0f, 2.0f); p[b + 8] = float(rng() % 2);
            }
            for (int m = 0; m < 16; ++m)
            {
                const size_t b = size_t(offsetParam(P::mod1_src, m, kModStride));
                p[b] = float(rng() % 18); p[b + 1] = float(rng() % 1024); p[b + 2] = uni(-1.0f, 1.0f); p[b + 3] = float(rng() % 18);
            }
            p[size_t(P::macro1)] = uni(0.0f, 1.0f); p[size_t(P::macro2)] = uni(0.0f, 1.0f);
            // Master chain (M9): hot output, random Chord Drive / Squash / Width; the limiter must hold -0.3 dBFS.
            p[size_t(P::output_gain)] = uni(0.0f, 24.0f); p[size_t(P::width)] = uni(0.0f, 2.0f);
            p[size_t(P::cd_bypass)] = float(rng() % 2); p[size_t(P::cd_type)] = float(rng() % 6); p[size_t(P::cd_drive)] = uni(0.0f, 48.0f); p[size_t(P::cd_tone)] = uni(-1.0f, 1.0f); p[size_t(P::cd_mix)] = uni(0.0f, 1.0f); p[size_t(P::cd_output)] = uni(-12.0f, 12.0f);
            p[size_t(P::sq_depth)] = uni(0.0f, 1.0f); p[size_t(P::sq_time)] = uni(0.0f, 1.0f); p[size_t(P::sq_up)] = uni(0.0f, 1.0f); p[size_t(P::sq_down)] = uni(0.0f, 1.0f);
            p[size_t(P::sq_gain_lo)] = uni(-12.0f, 12.0f); p[size_t(P::sq_gain_mid)] = uni(-12.0f, 12.0f); p[size_t(P::sq_gain_hi)] = uni(-12.0f, 12.0f); p[size_t(P::sq_in)] = uni(-12.0f, 12.0f); p[size_t(P::sq_out)] = uni(-12.0f, 12.0f);
            p[size_t(P::sq_low_x)] = uni(40.0f, 400.0f); p[size_t(P::sq_high_x)] = uni(1000.0f, 8000.0f); p[size_t(P::sq_position)] = float(rng() % 2);
            p[size_t(P::con_input)] = uni(0.0f, 1.0f); p[size_t(P::con_output)] = uni(-12.0f, 12.0f);
            // FX (M10): bypass toggles, time jumps, sync, 110 % feedback, both delay/reverb modes, size/decay sweeps.
            p[size_t(P::ch_bypass)] = float(rng() % 2); p[size_t(P::ch_mix)] = uni(0.0f, 1.0f); p[size_t(P::ch_mode)] = float(rng() % 3); p[size_t(P::ch_hiss)] = float(rng() % 2);
            p[size_t(P::dl_bypass)] = float(rng() % 2); p[size_t(P::dl_mix)] = uni(0.0f, 1.0f); p[size_t(P::dl_mode)] = float(rng() % 2); p[size_t(P::dl_time)] = uni(1.0f, 2000.0f);
            p[size_t(P::dl_sync)] = float(rng() % 2); p[size_t(P::dl_div)] = float(rng() % 24); p[size_t(P::dl_feedback)] = uni(0.0f, 1.1f); p[size_t(P::dl_tone)] = uni(-1.0f, 1.0f);
            p[size_t(P::dl_wow)] = uni(0.0f, 1.0f); p[size_t(P::dl_pingpong)] = float(rng() % 2);
            p[size_t(P::rv_bypass)] = float(rng() % 2); p[size_t(P::rv_mix)] = uni(0.0f, 1.0f); p[size_t(P::rv_mode)] = float(rng() % 2); p[size_t(P::rv_size)] = uni(0.0f, 1.0f);
            p[size_t(P::rv_decay)] = uni(0.2f, 20.0f); p[size_t(P::rv_predelay)] = uni(0.0f, 250.0f); p[size_t(P::rv_damping)] = uni(0.0f, 1.0f); p[size_t(P::rv_tension)] = uni(0.0f, 1.0f); p[size_t(P::rv_drip)] = uni(0.0f, 1.0f);
            for (int s = 0; s < 4; ++s)
            {
                const size_t b = size_t(offsetParam(P::mx1_type, s, kSlotStride));
                p[b] = float(rng() % int(DistType::Count)); p[b + 1] = uni(0.0f, 48.0f); p[b + 2] = uni(-1.0f, 1.0f);
                p[b + 3] = uni(-1.0f, 1.0f); p[b + 4] = uni(0.0f, 1.0f); p[b + 5] = uni(-12.0f, 12.0f); p[b + 6] = float(rng() % 2);
                for (int h = 0; h < 7; ++h) p[b + 7 + size_t(h)] = uni(0.0f, 1.0f);
            }
            evs.clear();
            // Random note activity: toggle one slot of the held set.
            const int k = int(rng() % 8);
            MidiEvent e{}; e.sampleOffset = int(rng() % unsigned(block)); e.channel = 1; e.value = 0.8f;
            if (held[k] >= 0) { e.type = MidiType::NoteOff; e.note = uint8_t(held[k]); held[k] = -1; }
            else { e.type = MidiType::NoteOn; e.note = uint8_t(24 + int(rng() % 84)); held[k] = e.note; }
            evs.push_back(e);
            synth.setParams(p);
        }
        for (int i = 0; i < block; ++i) sc[size_t(i)] = 0.5f * float(std::sin(2.0 * kPiD * 110.0 * double(pos + i) / sr));
        Transport tr; tr.playing = (pos / 48000) % 2 == 0; tr.ppqValid = true; tr.bpm = 100.0 + float(pos % 7000) / 100.0f; tr.ppq = double(pos) / sr * 2.0;
        synth.process(L.data(), R.data(), block, sc.data(), sc.data(), evs.data(), int(evs.size()), tr);
        evs.clear();
        for (int i = 0; i < block; ++i)
        {
            if (!std::isfinite(L[size_t(i)])) { finite = false; break; }
            peak = std::max(peak, double(std::fabs(L[size_t(i)])));
        }
    }
    INFO("peak " << peak);
    CHECK(finite);
    CHECK(peak <= double(SafetyLimiter::threshold()) + 1.0e-6);   // M9: the protection limiter holds -0.3 dBFS under a hot fuzz
    CHECK(peak > 0.5);
}
