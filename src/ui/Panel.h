#pragma once
// A titled panel that builds its controls from parameter IDs: knobs, choice boxes, toggles and section
// headings laid out in flowing rows. Every control is attached to the APVTS so each parameter is reachable.
#include <juce_audio_processors/juce_audio_processors.h>
#include "ui/Knob.h"
#include "ui/VSlider.h"

namespace additive::ui {

class Panel : public juce::Component
{
public:
    Panel(juce::AudioProcessorValueTreeState& apvts, const juce::String& title);
    ~Panel() override;

    Knob&              knob(dsp::P p, const juce::String& label, bool small = false);
    VSlider&           slider(dsp::P p, const juce::String& label, int height);   // vertical fader
    juce::ComboBox&    choice(dsp::P p, const juce::String& label, int width = 96);
    juce::ToggleButton& toggle(dsp::P p, const juce::String& label, int width = 84);
    void               heading(const juce::String& text, int width = 0);  // sub-section label (0 = full row)
    void               setPlain(bool plain) { plain_ = plain; }       // no background/title: used inside tab pages
    void               custom(std::unique_ptr<juce::Component> c, int w, int h, bool fillRow = false);
    void               newRow();
    void               gap(int w);
    int                mark() const noexcept { return int(items_.size()); }   // index of the next item added
    void               setHiddenFrom(int mark, bool hidden);                     // show/hide every item added after mark()

    void paint(juce::Graphics&) override;
    void resized() override;
    static constexpr int kTitleH = 22, kPad = 8, kRowGap = 4;

    struct Item { juce::Component* comp = nullptr; int w = 0, h = 0; bool rowBreak = false, fillRow = false, hidden = false; };
    const std::vector<Item>& items() const noexcept { return items_; }
    const std::vector<juce::String>& parameterIds() const noexcept { return ids_; }   // every parameter attached here
    int preferredHeight() const;   // height needed to show every row (for vertical layouts)
private:
    juce::AudioProcessorValueTreeState& apvts_;
    juce::String title_;
    bool plain_ = false;
    int titleHeight() const noexcept { return plain_ || title_.isEmpty() ? 0 : kTitleH; }
    std::vector<std::unique_ptr<juce::Component>> owned_;
    std::vector<std::unique_ptr<juce::Label>> labels_;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment>> comboAtt_;
    std::vector<std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>> buttonAtt_;
    std::vector<Item> items_;
    std::vector<juce::String> ids_;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Panel)
};

// Labelled combo box (label above the box) used for Choice parameters.
class LabelledCombo : public juce::Component
{
public:
    explicit LabelledCombo(const juce::String& label);
    juce::ComboBox box;
    void resized() override;
    void paint(juce::Graphics&) override;
private:
    juce::String label_;
};

} // namespace additive::ui
