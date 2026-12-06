#pragma once
// Vertical fader bound to one parameter (used for the envelopes): same behaviour as Knob — value while hovering or
// dragging, double-click resets, Cmd-drag is fine, modulation span drawn beside the track, right-click menu.
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Params.h"
#include "ui/Theme.h"
#include "ui/ModAssign.h"

namespace additive::ui {

class VSlider : public juce::Slider, private juce::Timer
{
public:
    VSlider(juce::AudioProcessorValueTreeState& apvts, dsp::P param, const juce::String& label);
    ~VSlider() override;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    dsp::P param() const noexcept { return param_; }
    static constexpr int kWidth = 40, kLabelH = 13;
private:
    void timerCallback() override;
    juce::AudioProcessorValueTreeState& apvts_;
    dsp::P param_;
    const dsp::ParamDef& def_;
    juce::String label_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment_;
    float modDepth_ = 0.0f;
    bool hover_ = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VSlider)
};

} // namespace additive::ui
