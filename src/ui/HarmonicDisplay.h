#pragma once
// Bars for partials 1–32 of a test cycle rendered through the current distortion-matrix settings
// (SPEC §15). Rendering happens on a background thread and refreshes as knobs move.
#include <juce_gui_basics/juce_gui_basics.h>
#include "dsp/Params.h"
#include <array>
#include <atomic>
#include <functional>

namespace additive::ui {

class HarmonicDisplay : public juce::Component, private juce::Thread, private juce::Timer
{
public:
    static constexpr int kPartials = 32;
    explicit HarmonicDisplay(std::function<void(dsp::ParamValues&)> readParams);
    ~HarmonicDisplay() override;
    void paint(juce::Graphics&) override;
    void renderNow();   // synchronous (screenshot harness, tests)
    std::array<float, kPartials> levelsDb() const;
    static std::array<float, kPartials> analyse(const dsp::ParamValues& p);   // pure: one cycle through a Matrix
private:
    void run() override;
    void timerCallback() override;
    uint64_t matrixHash(const dsp::ParamValues& p) const;
    std::function<void(dsp::ParamValues&)> readParams_;
    dsp::ParamValues pending_{};
    uint64_t lastHash_ = 0;
    std::atomic<bool> dirty_{ false };
    juce::CriticalSection lock_;
    std::array<float, kPartials> levels_{};
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(HarmonicDisplay)
};

} // namespace additive::ui
