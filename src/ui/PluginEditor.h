#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "plugin/PluginProcessor.h"

namespace additive {

// M0: generic parameter editor. M12 replaces this with the custom vector UI.
class AdditiveEditor : public juce::AudioProcessorEditor
{
public:
    explicit AdditiveEditor(AdditiveProcessor&);
    ~AdditiveEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;
private:
    AdditiveProcessor& processor_;
    juce::GenericAudioProcessorEditor generic_;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AdditiveEditor)
};

} // namespace additive
