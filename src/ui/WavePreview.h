#pragma once
// One cycle of the wave an oscillator's Shape knob currently selects, drawn from the same morph table the
// voices read (Osc 1/2), or the sub's sine-square blend. Polls the parameter at 15 Hz and repaints on change.
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Params.h"
#include "ui/Theme.h"

namespace additive::ui {

class WavePreview : public juce::Component, private juce::Timer
{
public:
    WavePreview(juce::AudioProcessorValueTreeState& apvts, dsp::P shapeParam, bool sub = false);
    ~WavePreview() override { stopTimer(); }
    void paint(juce::Graphics&) override;
    static juce::String shapeName(float shape);   // "sine", "sine > triangle", … for the caption
private:
    void timerCallback() override;
    std::atomic<float>* shape_;
    bool sub_;
    float last_ = -1.0f;
};

} // namespace additive::ui
