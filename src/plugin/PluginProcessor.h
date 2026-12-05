#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Synth.h"
#include "plugin/Parameters.h"
#include <vector>

namespace additive {

class AdditiveProcessor : public juce::AudioProcessor
{
public:
    AdditiveProcessor();
    ~AdditiveProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return "Init"; }
    void changeProgramName(int, const juce::String&) override {}

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;
    static void migrateState(juce::ValueTree& tree, int fromVersion);
    static constexpr int stateVersion() { return 1; }

    juce::AudioProcessorValueTreeState& apvts() { return apvts_; }
    dsp::Synth& synth() { return synth_; }

private:
    juce::AudioProcessorValueTreeState apvts_;
    Parameters params_;
    dsp::ParamValues values_{};
    dsp::Synth synth_;
    std::vector<dsp::MidiEvent> midiScratch_;   // preallocated in prepareToPlay

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AdditiveProcessor)
};

} // namespace additive
