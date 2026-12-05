#include "plugin/PluginProcessor.h"
#include "ui/PluginEditor.h"

namespace additive {

namespace {
constexpr int kStateVersion = 1;
}

AdditiveProcessor::AdditiveProcessor()
    : AudioProcessor(BusesProperties()
                         .withOutput("Output", juce::AudioChannelSet::stereo(), true)
                         .withInput("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts_(*this, nullptr, "ADDITIVE_STATE", createParameterLayout())
{
    apvts_.state.setProperty("stateVersion", kStateVersion, nullptr);
}

AdditiveProcessor::~AdditiveProcessor() = default;

juce::AudioProcessorValueTreeState::ParameterLayout AdditiveProcessor::createParameterLayout()
{
    // M2 defines the full, permanent parameter layout. M0 ships a single master gain.
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    layout.add(std::make_unique<juce::AudioParameterFloat>(
        juce::ParameterID{"master_gain", 1}, "Output Gain",
        juce::NormalisableRange<float>(-24.0f, 24.0f, 0.01f), 0.0f,
        juce::AudioParameterFloatAttributes().withLabel("dB")));
    return layout;
}

void AdditiveProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    synth_.prepare(sampleRate, samplesPerBlock);
    midiScratch_.clear();
    midiScratch_.reserve(4096);
}

void AdditiveProcessor::releaseResources()
{
    synth_.reset();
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
        if (sc.getNumChannels() > 0) { scL = sc.getReadPointer(0); scR = sc.getReadPointer(sc.getNumChannels() > 1 ? 1 : 0); }
    }

    auto out = getBusBuffer(buffer, false, 0);
    float* outL = out.getWritePointer(0);
    float* outR = out.getNumChannels() > 1 ? out.getWritePointer(1) : nullptr;

    synth_.process(outL, outR, n, scL, scR, midiScratch_.data(), int(midiScratch_.size()), tr);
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
    if (auto xml = getXmlFromBinary(data, sizeInBytes))
        if (xml->hasTagName(apvts_.state.getType()))
            apvts_.replaceState(juce::ValueTree::fromXml(*xml));
}

} // namespace additive

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new additive::AdditiveProcessor();
}
