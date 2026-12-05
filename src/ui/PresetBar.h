#pragma once
// Top bar: plugin name, current preset name with prev/next, Save/Load of the full state to a file.
// M13 wires the preset library behind prev/next; here the bar and file round-trip exist so the layout is final.
#include <juce_audio_processors/juce_audio_processors.h>
#include "ui/Theme.h"

namespace additive::ui {

class PresetBar : public juce::Component
{
public:
    explicit PresetBar(juce::AudioProcessor& proc, juce::AudioProcessorValueTreeState& apvts);
    void paint(juce::Graphics&) override;
    void resized() override;
    static constexpr int kHeight = 32;
private:
    void save(); void load();
    juce::AudioProcessor& proc_;
    juce::AudioProcessorValueTreeState& apvts_;
    juce::TextButton prev_{ "<" }, next_{ ">" }, save_{ juce::String::fromUTF8("Save\xE2\x80\xA6") }, load_{ juce::String::fromUTF8("Load\xE2\x80\xA6") };
    juce::Label name_;
    std::unique_ptr<juce::FileChooser> chooser_;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PresetBar)
};

} // namespace additive::ui
