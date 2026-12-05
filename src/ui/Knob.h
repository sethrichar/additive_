#pragma once
// Rotary knob bound to one parameter: value while hovering or dragging, double-click resets, Cmd-drag is fine,
// draws the modulation ring (sum of the mod-matrix amounts aimed at this parameter) and offers right-click "Assign to…".
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Params.h"
#include "dsp/Modulation.h"
#include "ui/Theme.h"

namespace additive::ui {

juce::String formatValue(const dsp::ParamDef& d, float value);
juce::String shortLabel(const dsp::ParamDef& d, const char* groupPrefix);

class Knob : public juce::Slider, private juce::Timer
{
public:
    Knob(juce::AudioProcessorValueTreeState& apvts, dsp::P param, const juce::String& label, bool small = false);
    ~Knob() override;
    void paint(juce::Graphics&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseEnter(const juce::MouseEvent&) override;
    void mouseExit(const juce::MouseEvent&) override;
    dsp::P param() const noexcept { return param_; }
    float modDepth() const noexcept { return modDepth_; }   // 0..1, normalised span of the modulation ring
    static constexpr int kWidth = 60, kHeight = 68, kSmallWidth = 48, kSmallHeight = 58;
    bool isSmall() const noexcept { return small_; }
private:
    void timerCallback() override;
    void showAssignMenu();
    void assign(int source);
    void clearAssignments();
    float readModDepth() const;
    juce::AudioProcessorValueTreeState& apvts_;
    dsp::P param_;
    const dsp::ParamDef& def_;
    juce::String label_;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment_;
    float modDepth_ = 0.0f;
    bool hover_ = false, small_ = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Knob)
};

} // namespace additive::ui
