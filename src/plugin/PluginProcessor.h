#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Synth.h"
#include "plugin/Parameters.h"
#include "plugin/Presets.h"
#include "plugin/ScopeTap.h"
#include <vector>

namespace additive {

class AdditiveProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    AdditiveProcessor();
    ~AdditiveProcessor() override;

    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;
    // Bypassed = silence. An instrument has no main input to delay, so the reported oversampling latency needs no
    // matching delay line here (JUCE's default asserts whenever latency is non-zero).
    void processBlockBypassed(juce::AudioBuffer<float>& b, juce::MidiBuffer&) override { b.clear(); }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 10.0; }

    // Presets live in the plugin's own browser (PresetLibrary), not in host programs: a program list makes the
    // VST3 wrapper add a program-change parameter that fights state restoration (DECISIONS #66).
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const juce::String getProgramName(int) override { return apvts_.state.getProperty("presetName", "Init").toString(); }
    void changeProgramName(int, const juce::String&) override {}
    PresetLibrary& presets() { return presets_; }

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;
    static void migrateState(juce::ValueTree& tree, int fromVersion);
    static constexpr int stateVersion() { return 1; }

    juce::AudioProcessorValueTreeState& apvts() { return apvts_; }
    dsp::Synth& synth() { return synth_; }
    void readParams(dsp::ParamValues& out) const noexcept { params_.read(out); }   // UI: current values, any thread
    const ScopeTap& scope() const noexcept { return scope_; }                       // UI: output waveform

private:
    juce::AudioProcessorValueTreeState apvts_;
    Parameters params_;
    dsp::ParamValues values_{};
    dsp::Synth synth_;
    PresetLibrary presets_;   // after apvts_/params_: scans the embedded factory list
    ScopeTap scope_;
    std::vector<dsp::MidiEvent> midiScratch_;   // preallocated in prepareToPlay
    std::vector<float> scL_, scR_;             // sidechain copy: the host's buffer aliases it with the output
    int reportedOs_ = 0;                        // oversampling factor the host latency was computed for
    void handleAsyncUpdate() override;          // reports latency on the message thread after an OS change

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AdditiveProcessor)
};

} // namespace additive
