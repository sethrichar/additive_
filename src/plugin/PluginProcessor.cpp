#include "plugin/PluginProcessor.h"
#include "ui/PluginEditor.h"
#include <cstring>
#include <cstdlib>
#include <csignal>
#include <execinfo.h>
#include <unistd.h>

namespace {
// Debug aid (off unless ADDITIVE_CRASH_BT is set): print a native backtrace on a crash before the host's own
// handler swallows it. Lets `pluginval --validate-in-process` crashes be located without a debugger.
void crashBacktrace(int sig)
{
    void* frames[64]; const int n = backtrace(frames, 64);
    const char* msg = "\n== additive_ crash backtrace ==\n";
    write(2, msg, strlen(msg));
    backtrace_symbols_fd(frames, n, 2);
    _exit(128 + sig);
}
void installCrashBacktrace()
{
    static bool installed = false;
    if (installed || std::getenv("ADDITIVE_CRASH_BT") == nullptr) return;
    installed = true;
    std::signal(SIGSEGV, crashBacktrace); std::signal(SIGBUS, crashBacktrace); std::signal(SIGILL, crashBacktrace); std::signal(SIGABRT, crashBacktrace);
}
}

namespace additive {

namespace {
constexpr int kStateVersion = 1;
}

AdditiveProcessor::AdditiveProcessor()
    : AudioProcessor(BusesProperties()
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                         .withInput("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts_(*this, nullptr, "ADDITIVE_STATE", Parameters::createLayout()),
      presets_(*this)
{
    installCrashBacktrace();
    apvts_.state.setProperty("stateVersion", kStateVersion, nullptr);
    params_.attach(apvts_);
    // A fresh instance is the Init preset (levelled like the rest of the bank), not the bare parameter table.
    if (const int init = presets_.indexOf(PresetLibrary::kInitName); init >= 0) presets_.load(init);
    params_.read(values_);
    synth_.setParams(values_);
}

AdditiveProcessor::~AdditiveProcessor() = default;

void AdditiveProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    params_.read(values_);
    synth_.setParams(values_);
    synth_.prepare(sampleRate, samplesPerBlock);
    midiScratch_.clear();
    midiScratch_.reserve(4096);
    scL_.assign(size_t(samplesPerBlock) + 64, 0.0f); scR_.assign(size_t(samplesPerBlock) + 64, 0.0f);
    // Latency = the per-voice decimator chain (and the sidechain interpolator, which matches it).
    reportedOs_ = synth_.oversampling();
    setLatencySamples(dsp::oversamplingLatencyBase(reportedOs_));
}

void AdditiveProcessor::handleAsyncUpdate()
{
    reportedOs_ = synth_.oversampling();
    setLatencySamples(dsp::oversamplingLatencyBase(reportedOs_));
}

void AdditiveProcessor::releaseResources()
{
    synth_.reset();
    scope_.clear();
}

bool AdditiveProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    const auto sc = layouts.getChannelSet(true, 0);
    return sc.isDisabled() || sc == juce::AudioChannelSet::stereo() || sc == juce::AudioChannelSet::mono();
}

void AdditiveProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    params_.read(values_);
    synth_.setParams(values_);

    // Translate MIDI into framework-free events (no allocation: capacity reserved in prepareToPlay).
    midiScratch_.clear();
    for (const auto meta : midi)
    {
        if (midiScratch_.size() >= midiScratch_.capacity()) break;
        const auto m = meta.getMessage();
        dsp::MidiEvent e;
        e.sampleOffset = meta.samplePosition;
        e.channel = juce::uint8(m.getChannel());
        if (m.isNoteOn())            { e.type = dsp::MidiType::NoteOn;  e.note = juce::uint8(m.getNoteNumber()); e.value = m.getFloatVelocity(); }
        else if (m.isNoteOff())      { e.type = dsp::MidiType::NoteOff; e.note = juce::uint8(m.getNoteNumber()); e.value = m.getFloatVelocity(); }
        else if (m.isPitchWheel())   { e.type = dsp::MidiType::PitchBend; e.value = float(m.getPitchWheelValue() - 8192) / 8192.0f; }
        else if (m.isChannelPressure()) { e.type = dsp::MidiType::ChannelPressure; e.value = float(m.getChannelPressureValue()) / 127.0f; }
        else if (m.isAftertouch())   { e.type = dsp::MidiType::PolyPressure; e.note = juce::uint8(m.getNoteNumber()); e.value = float(m.getAfterTouchValue()) / 127.0f; }
        else if (m.isAllNotesOff() || m.isAllSoundOff()) { e.type = dsp::MidiType::AllNotesOff; }
        else if (m.isController())
        {
            if (m.getControllerNumber() == 1) { e.type = dsp::MidiType::ModWheel; e.value = float(m.getControllerValue()) / 127.0f; }
            else { e.type = dsp::MidiType::Controller; e.controller = juce::uint8(m.getControllerNumber()); e.value = float(m.getControllerValue()) / 127.0f; }
        }
        else continue;
        midiScratch_.push_back(e);
    }

    dsp::Transport tr;
    if (auto* ph = getPlayHead())
    {
        if (auto pos = ph->getPosition())
        {
            tr.playing = pos->getIsPlaying();
            if (auto bpm = pos->getBpm()) tr.bpm = *bpm;
            if (auto ppq = pos->getPpqPosition()) { tr.ppq = *ppq; tr.ppqValid = true; }
        }
    }

    const float* scL = nullptr; const float* scR = nullptr;
    if (getBusCount(true) > 0 && getBus(true, 0)->isEnabled())
    {
        auto sc = getBusBuffer(buffer, true, 0);
        // The sidechain shares channels with the output in the host's buffer, so copy it out before rendering.
        if (sc.getNumChannels() > 0 && n <= int(scL_.size()))
        {
            std::memcpy(scL_.data(), sc.getReadPointer(0), sizeof(float) * size_t(n));
            std::memcpy(scR_.data(), sc.getReadPointer(sc.getNumChannels() > 1 ? 1 : 0), sizeof(float) * size_t(n));
            scL = scL_.data(); scR = scR_.data();
        }
    }

    auto out = getBusBuffer(buffer, false, 0);
    float* outL = out.getWritePointer(0);
    float* outR = out.getNumChannels() > 1 ? out.getWritePointer(1) : nullptr;

    synth_.process(outL, outR, n, scL, scR, midiScratch_.data(), int(midiScratch_.size()), tr);
    if (synth_.oversampling() != reportedOs_) triggerAsyncUpdate();   // latency changed: tell the host off-thread
    scope_.push(outL, outR, n);
    if (outR == nullptr && out.getNumChannels() == 1) { /* mono out: L already written */ }

    // Clear any extra output channels the host may have given us.
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch) buffer.clear(ch, 0, n);
}

juce::AudioProcessorEditor* AdditiveProcessor::createEditor()
{
    return new AdditiveEditor(*this);
}

void AdditiveProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts_.copyState();
    state.setProperty("stateVersion", kStateVersion, nullptr);
    if (auto xml = state.createXml()) copyXmlToBinary(*xml, destData);
}

void AdditiveProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary(data, sizeInBytes);
    if (xml == nullptr || !xml->hasTagName(apvts_.state.getType())) return;
    auto tree = juce::ValueTree::fromXml(*xml);
    const int version = tree.getProperty("stateVersion", 0);
    migrateState(tree, version);
    // Any parameter missing from the saved state falls back to its default.
    for (size_t i = 0; i < dsp::kNumParams; ++i)
    {
        const juce::String id(dsp::kParamDefs[i].id);
        bool found = false;
        for (const auto& child : tree)
            if (child.hasType("PARAM") && child.getProperty("id").toString() == id) { found = true; break; }
        if (!found)
        {
            juce::ValueTree param("PARAM");
            param.setProperty("id", id, nullptr);
            param.setProperty("value", dsp::kParamDefs[i].def, nullptr);
            tree.appendChild(param, nullptr);
        }
    }
    tree.setProperty("stateVersion", kStateVersion, nullptr);
    apvts_.replaceState(tree);
}

// State migrations: bump kStateVersion and add a case here whenever saved state needs translating.
// Parameter IDs are permanent from v0.2; new parameters are appended and get defaults via the fallback above.
void AdditiveProcessor::migrateState(juce::ValueTree& tree, int fromVersion)
{
    juce::ignoreUnused(tree);
    switch (fromVersion)
    {
        case 0: [[fallthrough]];   // pre-release states: nothing to translate
        case 1: break;
        default: break;
    }
}

} // namespace additive

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new additive::AdditiveProcessor();
}
