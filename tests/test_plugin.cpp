#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "plugin/PluginProcessor.h"

TEST_CASE("Processor constructs, prepares and processes a block")
{
    juce::ScopedJuceInitialiser_GUI init;
    additive::AdditiveProcessor p;
    p.setPlayConfigDetails(0, 2, 48000.0, 512);
    p.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> buf(2, 512);
    buf.clear();
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 0);
    p.processBlock(buf, midi);
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 512; ++i) REQUIRE(std::isfinite(buf.getSample(ch, i)));
    p.releaseResources();
}

TEST_CASE("State round-trips")
{
    juce::ScopedJuceInitialiser_GUI init;
    additive::AdditiveProcessor p;
    if (auto* g = p.apvts().getParameter("master_gain"))
        g->setValueNotifyingHost(g->convertTo0to1(-6.0f));
    juce::MemoryBlock mb;
    p.getStateInformation(mb);
    additive::AdditiveProcessor q;
    q.setStateInformation(mb.getData(), int(mb.getSize()));
    REQUIRE(q.apvts().getRawParameterValue("master_gain")->load() == Catch::Approx(-6.0f).margin(1e-4));
}
