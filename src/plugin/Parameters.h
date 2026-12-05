#pragma once
// Builds the APVTS layout from dsp::kParamDefs and copies raw values into dsp::ParamValues each block.
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Params.h"
#include <array>
#include <atomic>

namespace additive {

class Parameters
{
public:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void attach(juce::AudioProcessorValueTreeState& apvts);
    void read(dsp::ParamValues& out) const noexcept
    {
        for (size_t i = 0; i < dsp::kNumParams; ++i) out[i] = raw_[i] ? raw_[i]->load(std::memory_order_relaxed) : dsp::kParamDefs[i].def;
    }
private:
    std::array<std::atomic<float>*, dsp::kNumParams> raw_{};
};

} // namespace additive
