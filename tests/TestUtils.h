#pragma once
// Helpers for engine tests: render the pure Synth with a note list and parameter overrides.
#include "dsp/Synth.h"
#include "analysis/Analysis.h"
#include <vector>
#include <functional>
#include <random>

namespace testutil {

struct Note { int note; double start, len; float vel = 0.8f; };

struct RenderOpts
{
    double sr = 48000.0;
    int block = 512;
    double dur = 2.0;
    bool variableBlocks = false;
    unsigned seed = 1;
    // Called at the start of every block with the elapsed time; may edit params for automation.
    std::function<void(additive::dsp::ParamValues&, double)> automate;
};

inline std::vector<float> render(additive::dsp::Synth& synth, additive::dsp::ParamValues p,
                                 const std::vector<Note>& notes, const RenderOpts& o)
{
    using namespace additive::dsp;
    const int total = int(o.dur * o.sr + 0.5);
    std::vector<float> L(static_cast<size_t>(total), 0.0f), R(static_cast<size_t>(total), 0.0f);
    struct Ev { int sample; MidiEvent e; };
    std::vector<Ev> evs;
    for (auto& n : notes)
    {
        MidiEvent on; on.type = MidiType::NoteOn; on.note = uint8_t(n.note); on.value = n.vel;
        MidiEvent off; off.type = MidiType::NoteOff; off.note = uint8_t(n.note);
        evs.push_back({ int(n.start * o.sr), on });
        evs.push_back({ int((n.start + n.len) * o.sr), off });
    }
    std::stable_sort(evs.begin(), evs.end(), [](auto& a, auto& b) { return a.sample < b.sample; });
    synth.setParams(p);
    synth.prepare(o.sr, o.block);
    synth.setSafetyLimiter(false);   // engine tests measure the raw path; the limiter has its own tests (M9)
    std::mt19937 rng(o.seed);
    int pos = 0; size_t ei = 0;
    std::vector<MidiEvent> blockEvs;
    Transport tr;
    while (pos < total)
    {
        int n = o.variableBlocks ? int(1 + rng() % unsigned(o.block)) : o.block;
        n = std::min(n, total - pos);
        blockEvs.clear();
        while (ei < evs.size() && evs[ei].sample < pos + n)
        {
            MidiEvent e = evs[ei].e; e.sampleOffset = std::max(0, evs[ei].sample - pos);
            blockEvs.push_back(e); ++ei;
        }
        if (o.automate) o.automate(p, double(pos) / o.sr);
        synth.setParams(p);
        synth.process(L.data() + pos, R.data() + pos, n, nullptr, nullptr, blockEvs.data(), int(blockEvs.size()), tr);
        pos += n;
    }
    return L;
}

inline std::vector<float> slice(const std::vector<float>& x, double sr, double from, double len)
{
    const size_t a = size_t(from * sr), n = size_t(len * sr);
    return std::vector<float>(x.begin() + long(a), x.begin() + long(std::min(a + n, x.size())));
}

} // namespace testutil
