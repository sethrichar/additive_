#include <catch2/catch_test_macros.hpp>
#include "dsp/Synth.h"
#include <vector>

TEST_CASE("M0: Synth outputs silence")
{
    additive::dsp::Synth synth;
    synth.prepare(48000.0, 256);
    std::vector<float> L(256, 1.0f), R(256, 1.0f);
    additive::dsp::MidiEvent on; on.type = additive::dsp::MidiType::NoteOn; on.note = 60; on.value = 1.0f;
    additive::dsp::Transport tr;
    synth.process(L.data(), R.data(), 256, nullptr, nullptr, &on, 1, tr);
    for (int i = 0; i < 256; ++i) { REQUIRE(L[i] == 0.0f); REQUIRE(R[i] == 0.0f); }
}
