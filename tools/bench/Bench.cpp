// additive_bench: measures the pure Synth's CPU load for the SPEC §17 target
// (8 voices, 4x oversampling, every module on, 48 kHz / 128 samples: under 20 % of one core).
// Usage: additive_bench [--sr 48000] [--block 128] [--seconds 10] [--os 2] [--voices 8]
// Prints the % of one core used and exits 1 when over the target (so it can gate CI on a Release build).
#include "dsp/Synth.h"
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

using namespace additive::dsp;

namespace {
ParamValues everythingOn(int os)
{
    ParamValues p = defaultParams();
    auto set = [&](P id, float v) { p[size_t(id)] = v; };
    set(P::osc2_on, 1.0f); set(P::noise_level, 0.2f); set(P::sub_level, 0.3f);
    set(P::mx_oversample, float(os)); set(P::mx_routing, 2.0f);                     // 2+2: all four slots run
    for (int s = 0; s < 4; ++s)
    {
        const size_t b = size_t(offsetParam(P::mx1_type, s, kSlotStride));
        p[b] = float(1 + s * 3); p[b + 1] = 18.0f; p[b + 2] = 0.2f; p[b + 3] = 0.3f; p[b + 4] = 1.0f;
    }
    set(P::f1_cutoff, 2000.0f); set(P::f1_res, 0.8f); set(P::f1_drive, 12.0f); set(P::f1_keytrack, 0.5f);
    set(P::f2_cutoff, 300.0f);  set(P::f2_res, 0.6f); set(P::f2_drive, 6.0f);  set(P::f2_mode, 2.0f);
    set(P::flt_routing, 1.0f); set(P::env3_amount, 0.5f);
    set(P::fb_amount, 0.6f); set(P::fb_tone, 0.3f);
    set(P::ext_level, 0.0f);
    for (int l = 0; l < 3; ++l)
    {
        const size_t b = size_t(offsetParam(P::lfo1_shape, l, kLfoStride));
        p[b] = float(l); p[b + 1] = 0.5f + float(l);
    }
    const int dsts[16] = { 130, 11, 75, 7, 135, 76, 89, 103, 131, 136, 12, 20, 186, 74, 77, 78 };
    for (int m = 0; m < 16; ++m)
    {
        const size_t b = size_t(offsetParam(P::mod1_src, m, kModStride));
        p[b] = float(4 + (m % 3)); p[b + 1] = float(dsts[m]); p[b + 2] = 0.3f; p[b + 3] = float(m % 2 == 0 ? 0 : 7);
    }
    set(P::cd_bypass, 0.0f); set(P::cd_drive, 12.0f); set(P::cd_mix, 1.0f);
    set(P::sq_depth, 0.7f); set(P::sq_up, 0.5f); set(P::sq_down, 0.5f);
    set(P::width, 1.3f);
    set(P::ch_bypass, 0.0f); set(P::ch_mix, 0.5f);
    set(P::dl_bypass, 0.0f); set(P::dl_mix, 0.4f); set(P::dl_feedback, 0.5f); set(P::dl_mode, 1.0f); set(P::dl_pingpong, 1.0f);
    set(P::rv_bypass, 0.0f); set(P::rv_mix, 0.3f);
    set(P::con_bypass, 0.0f);
    set(P::output_gain, 0.0f);
    return p;
}
}

int main(int argc, char** argv)
{
    double sr = 48000.0; int block = 128; double seconds = 10.0; int os = 2; int voices = 8;
    for (int i = 1; i + 1 < argc; i += 2)
    {
        if (!std::strcmp(argv[i], "--sr")) sr = std::atof(argv[i + 1]);
        else if (!std::strcmp(argv[i], "--block")) block = std::atoi(argv[i + 1]);
        else if (!std::strcmp(argv[i], "--seconds")) seconds = std::atof(argv[i + 1]);
        else if (!std::strcmp(argv[i], "--os")) os = std::atoi(argv[i + 1]);
        else if (!std::strcmp(argv[i], "--voices")) voices = std::atoi(argv[i + 1]);
    }
    Synth synth; ParamValues p = everythingOn(os);
    synth.setParams(p); synth.prepare(sr, block);
    std::vector<float> L(size_t(block), 0.0f), R(size_t(block), 0.0f), sc(size_t(block), 0.0f);
    std::vector<MidiEvent> evs;
    for (int v = 0; v < voices; ++v) { MidiEvent e; e.type = MidiType::NoteOn; e.note = uint8_t(40 + v * 5); e.value = 0.9f; e.sampleOffset = v; evs.push_back(e); }
    Transport tr; tr.playing = true; tr.ppqValid = true; tr.bpm = 120.0;

    // Warm-up: one second so every voice, envelope and FX tail is running at steady state.
    const int warm = int(sr) / block;
    for (int b = 0; b < warm; ++b) { synth.process(L.data(), R.data(), block, sc.data(), sc.data(), b == 0 ? evs.data() : nullptr, b == 0 ? int(evs.size()) : 0, tr); tr.ppq += block / sr * 2.0; }

    const int blocks = int(seconds * sr / block);
    double sink = 0.0;
    const auto t0 = std::chrono::steady_clock::now();
    for (int b = 0; b < blocks; ++b)
    {
        synth.process(L.data(), R.data(), block, sc.data(), sc.data(), nullptr, 0, tr);
        tr.ppq += block / sr * 2.0;
        sink += double(L[0]);
    }
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    const double audio = double(blocks) * block / sr;
    const double pct = 100.0 * elapsed / audio;
    std::printf("additive_bench: %d voices, %dx oversampling, every module on, %.0f Hz / %d samples\n", voices, 1 << os, sr, block);
    std::printf("rendered %.1f s of audio in %.3f s -> %.1f %% of one core (target < 20 %%)%s\n", audio, elapsed, pct, sink == 12345.678 ? "!" : "");
#ifndef NDEBUG
    std::printf("note: this is a Debug build; judge the target on a Release build (cmake -DCMAKE_BUILD_TYPE=Release)\n");
    return 0;
#else
    return pct < 20.0 ? 0 : 1;
#endif
}
