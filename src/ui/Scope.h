#pragma once
// Output waveform display: reads the processor's ScopeTap, triggers on a rising zero crossing so a steady tone
// stands still, draws min/max per pixel column. Repaints at 30 Hz while visible.
#include <juce_gui_basics/juce_gui_basics.h>
#include "plugin/ScopeTap.h"
#include "ui/Theme.h"
#include <vector>

namespace additive::ui {

class Scope : public juce::Component, private juce::Timer
{
public:
    explicit Scope(const ScopeTap& tap);
    ~Scope() override { stopTimer(); }
    void paint(juce::Graphics&) override;
    static constexpr int kWindow = 2048;   // samples drawn (~43 ms at 48 kHz)
private:
    void timerCallback() override { if (isShowing()) repaint(); }
    const ScopeTap& tap_;
    std::vector<float> buf_;
};

} // namespace additive::ui
