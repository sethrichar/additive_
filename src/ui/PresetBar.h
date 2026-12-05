#pragma once
// Top bar: plugin name, prev/next preset, the preset name (click = browser menu by SPEC §16 category), Save… (user
// preset in ~/Library/Audio/Presets/Richardson Media Solutions/additive_/) and Init.
#include <juce_audio_processors/juce_audio_processors.h>
#include "ui/Theme.h"

namespace additive { class AdditiveProcessor; }

namespace additive::ui {

class PresetBar : public juce::Component, private juce::ValueTree::Listener
{
public:
    explicit PresetBar(AdditiveProcessor& proc);
    ~PresetBar() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    void showMenu();
    static constexpr int kHeight = 32;
private:
    void refresh();
    void saveAs();
    void valueTreePropertyChanged(juce::ValueTree&, const juce::Identifier&) override { refresh(); }
    AdditiveProcessor& proc_;
    juce::TextButton prev_{ "<" }, next_{ ">" }, save_{ juce::String::fromUTF8("Save\xE2\x80\xA6") }, init_{ "Init" };
    juce::TextButton name_;
    std::unique_ptr<juce::AlertWindow> prompt_;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(PresetBar)
};

} // namespace additive::ui
