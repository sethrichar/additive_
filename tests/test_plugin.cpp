#include <catch2/catch_test_macros.hpp>
#include <catch2/catch_approx.hpp>
#include "plugin/PluginProcessor.h"
#include "ui/PluginEditor.h"
#include "ui/HarmonicDisplay.h"
#include <set>
#include "dsp/Params.h"
#include "dsp/Oversampler.h"
#include <random>
#include <cmath>

using namespace additive;

TEST_CASE("Processor constructs, prepares and processes a block")
{
    juce::ScopedJuceInitialiser_GUI init;
    AdditiveProcessor p;
    p.setPlayConfigDetails(0, 2, 48000.0, 512);
    p.prepareToPlay(48000.0, 512);
    juce::AudioBuffer<float> buf(2, 512);
    buf.clear();
    juce::MidiBuffer midi;
    midi.addEvent(juce::MidiMessage::noteOn(1, 60, 0.8f), 0);
    p.processBlock(buf, midi);
    bool nonZero = false;
    for (int ch = 0; ch < 2; ++ch)
        for (int i = 0; i < 512; ++i) { REQUIRE(std::isfinite(buf.getSample(ch, i))); nonZero |= buf.getSample(ch, i) != 0.0f; }
    CHECK(nonZero);
    p.releaseResources();
}

TEST_CASE("M2: every parameter exists in the APVTS with the table's defaults")
{
    juce::ScopedJuceInitialiser_GUI init;
    AdditiveProcessor p;
    for (size_t i = 0; i < dsp::kNumParams; ++i)
    {
        const auto& d = dsp::kParamDefs[i];
        auto* raw = p.apvts().getRawParameterValue(d.id);
        REQUIRE(raw != nullptr);
        CHECK(raw->load() == Catch::Approx(d.def).margin(1e-5));
    }
}

TEST_CASE("M2: state round-trips every parameter exactly")
{
    juce::ScopedJuceInitialiser_GUI init;
    AdditiveProcessor a;
    std::mt19937 rng(42);
    std::vector<float> expected(dsp::kNumParams);
    for (size_t i = 0; i < dsp::kNumParams; ++i)
    {
        const auto& d = dsp::kParamDefs[i];
        auto* param = a.apvts().getParameter(d.id);
        REQUIRE(param != nullptr);
        // Pick a random normalised value, snap it through the parameter so we compare like with like.
        const float norm = std::uniform_real_distribution<float>(0.0f, 1.0f)(rng);
        param->setValueNotifyingHost(norm);
        expected[i] = a.apvts().getRawParameterValue(d.id)->load();
    }
    juce::MemoryBlock mb;
    a.getStateInformation(mb);
    AdditiveProcessor b;
    b.setStateInformation(mb.getData(), int(mb.getSize()));
    for (size_t i = 0; i < dsp::kNumParams; ++i)
    {
        INFO(dsp::kParamDefs[i].id);
        CHECK(b.apvts().getRawParameterValue(dsp::kParamDefs[i].id)->load() == expected[i]);
    }
    CHECK(int(b.apvts().state.getProperty("stateVersion")) == AdditiveProcessor::stateVersion());
}

TEST_CASE("M2: loading a state with a missing parameter falls back to its default")
{
    juce::ScopedJuceInitialiser_GUI init;
    AdditiveProcessor a;
    a.apvts().getParameter("osc1_shape")->setValueNotifyingHost(0.9f);
    a.apvts().getParameter("f1_cutoff")->setValueNotifyingHost(0.1f);
    juce::MemoryBlock mb;
    a.getStateInformation(mb);
    // Strip f1_cutoff from the saved XML, as an older version that lacked the parameter would have.
    auto xml = AdditiveProcessor::getXmlFromBinary(mb.getData(), int(mb.getSize()));
    REQUIRE(xml != nullptr);
    for (auto* child : xml->getChildIterator())
        if (child->getStringAttribute("id") == "f1_cutoff") { xml->removeChildElement(child, true); break; }
    xml->setAttribute("stateVersion", 0);
    juce::MemoryBlock stripped;
    AdditiveProcessor::copyXmlToBinary(*xml, stripped);

    AdditiveProcessor b;
    b.apvts().getParameter("f1_cutoff")->setValueNotifyingHost(0.5f);    // non-default before load
    b.setStateInformation(stripped.getData(), int(stripped.getSize()));
    CHECK(b.apvts().getRawParameterValue("f1_cutoff")->load() == Catch::Approx(dsp::def(dsp::P::f1_cutoff).def));
    CHECK(b.apvts().getRawParameterValue("osc1_shape")->load() == Catch::Approx(a.apvts().getRawParameterValue("osc1_shape")->load()));
}

TEST_CASE("M2: parameter IDs are unique and append-only sentinel count")
{
    std::set<std::string> ids;
    for (size_t i = 0; i < dsp::kNumParams; ++i) ids.insert(dsp::kParamDefs[i].id);
    CHECK(ids.size() == dsp::kNumParams);
    // The count is frozen at v0.2; appending is allowed, removing or reordering is not.
    CHECK(dsp::kNumParams >= 291);   // 291 at v0.2
}

TEST_CASE("M7: the sidechain bus enables, Thru mode renders it with no notes, and latency is reported")
{
    juce::ScopedJuceInitialiser_GUI init;
    AdditiveProcessor p;
    p.setPlayConfigDetails(0, 2, 48000.0, 256);
    REQUIRE(p.getBusCount(true) == 1);
    REQUIRE(p.getBus(true, 0)->enable());
    p.prepareToPlay(48000.0, 256);
    CHECK(p.getLatencySamples() == dsp::oversamplingLatencyBase(p.synth().oversampling()));
    auto* mode = p.apvts().getParameter("ext_mode"); auto* lvl = p.apvts().getParameter("ext_level");
    REQUIRE(mode); REQUIRE(lvl);
    mode->setValueNotifyingHost(1.0f); lvl->setValueNotifyingHost(1.0f);
    juce::AudioBuffer<float> buf(2, 256); juce::MidiBuffer midi;
    double peak = 0.0;
    for (int blk = 0; blk < 60; ++blk)
    {
        for (int i = 0; i < 256; ++i) { const float v = 0.5f * std::sin(float(2.0 * juce::MathConstants<double>::pi * 220.0 * double(blk * 256 + i) / 48000.0)); buf.setSample(0, i, v); buf.setSample(1, i, v); }
        p.processBlock(buf, midi);
        if (blk > 30) for (int i = 0; i < 256; ++i) { REQUIRE(std::isfinite(buf.getSample(0, i))); peak = std::max(peak, double(std::fabs(buf.getSample(0, i)))); }
    }
    INFO("peak " << peak);
    CHECK(peak > 0.1);
    p.releaseResources();
}

namespace {
struct TestPlayHead : juce::AudioPlayHead
{
    double bpm = 120.0, ppq = 0.0; bool playing = true;
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setIsPlaying(playing); p.setBpm(bpm); p.setPpqPosition(ppq); return p; }
};
}

TEST_CASE("M8: a tempo-synced LFO follows the host playhead through processBlock")
{
    juce::ScopedJuceInitialiser_GUI init;
    AdditiveProcessor p;
    p.setPlayConfigDetails(0, 2, 48000.0, 64);
    TestPlayHead ph; ph.bpm = 90.0; p.setPlayHead(&ph);
    p.prepareToPlay(48000.0, 64);
    p.apvts().getParameter("lfo1_sync")->setValueNotifyingHost(1.0f);
    p.apvts().getParameter("lfo1_div")->setValueNotifyingHost(p.apvts().getParameter("lfo1_div")->convertTo0to1(7.0f));   // 1/8 at 90 bpm = 3 Hz
    juce::AudioBuffer<float> buf(2, 64); juce::MidiBuffer midi;
    std::vector<double> x;
    for (int blk = 0; blk < 48000 * 6 / 64; ++blk)
    {
        ph.ppq = double(blk * 64) / 48000.0 * 90.0 / 60.0;
        buf.clear(); p.processBlock(buf, midi);
        x.push_back(p.synth().globalLfo(0));
    }
    // Rising crossings of 0 -> rate.
    double first = -1, last = -1; int count = 0; const double dt = 64.0 / 48000.0;
    for (size_t i = 1; i < x.size(); ++i) if (x[i - 1] < 0.0 && x[i] >= 0.0) { const double t = (double(i - 1) + (0.0 - x[i - 1]) / (x[i] - x[i - 1])) * dt; if (first < 0) first = t; last = t; ++count; }
    const double rate = double(count - 1) / (last - first);
    INFO("rate " << rate);
    CHECK(std::fabs(rate - 3.0) / 3.0 < 0.005);
    p.setPlayHead(nullptr); p.releaseResources();
}

TEST_CASE("M12: every parameter is reachable from the editor, and the editor opens and closes repeatedly")
{
    juce::ScopedJuceInitialiser_GUI init;
    AdditiveProcessor proc;
    proc.prepareToPlay(48000.0, 256);
    for (int i = 0; i < 5; ++i)
    {
        auto* ed = dynamic_cast<AdditiveEditor*>(proc.createEditorIfNeeded());
        REQUIRE(ed != nullptr);
        ed->setSize(1400 * (i % 2 == 0 ? 1 : 2), 860 * (i % 2 == 0 ? 1 : 2));
        ed->showVariant(i);
        if (i == 0)
        {
            std::set<juce::String> ids;
            for (auto& id : ed->attachedParameterIds()) ids.insert(id);
            std::vector<juce::String> missing;
            for (size_t p = 0; p < dsp::kNumParams; ++p) if (ids.count(dsp::kParamDefs[p].id) == 0) missing.push_back(dsp::kParamDefs[p].id);
            INFO("missing from UI: " << (missing.empty() ? juce::String("none") : juce::StringArray(missing.data(), int(missing.size())).joinIntoString(", ")).toStdString());
            CHECK(missing.empty());
            CHECK(ids.size() == dsp::kNumParams);
        }
        auto img = ed->createComponentSnapshot(ed->getLocalBounds(), false, 1.0f);
        CHECK(img.getWidth() == ed->getWidth());
        proc.editorBeingDeleted(ed);
        delete ed;
    }
    CHECK(proc.getActiveEditor() == nullptr);
}

TEST_CASE("M12: the harmonic display reads the matrix — a bypassed matrix shows only partial 1, a hard clip adds odd partials")
{
    dsp::ParamValues p = dsp::defaultParams();
    auto clean = ui::HarmonicDisplay::analyse(p);
    CHECK(clean[0] > -1.0f); CHECK(clean[0] < 1.0f);
    CHECK(clean[2] < -50.0f);
    p[size_t(dsp::P::mx1_bypass)] = 0.0f; p[size_t(dsp::P::mx1_type)] = 1.0f; p[size_t(dsp::P::mx1_drive)] = 24.0f;   // Hard Clip, +24 dB
    auto clipped = ui::HarmonicDisplay::analyse(p);
    CHECK(clipped[2] > -20.0f);           // H3 strong
    CHECK(clipped[1] < clipped[2] - 20.0f); // H2 much weaker than H3 (symmetric clip)
}
