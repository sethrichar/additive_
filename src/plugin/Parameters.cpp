#include "plugin/Parameters.h"

namespace additive {

juce::AudioProcessorValueTreeState::ParameterLayout Parameters::createLayout()
{
    using namespace dsp;
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (size_t i = 0; i < kNumParams; ++i)
    {
        const ParamDef& d = kParamDefs[i];
        const juce::ParameterID pid{ d.id, 1 };
        switch (d.kind)
        {
            case PKind::Float:
            {
                juce::NormalisableRange<float> range(d.min, d.max, 0.0f, d.skew);
                layout.add(std::make_unique<juce::AudioParameterFloat>(pid, d.name, range, d.def,
                    juce::AudioParameterFloatAttributes().withLabel(d.unit)));
                break;
            }
            case PKind::Int:
                layout.add(std::make_unique<juce::AudioParameterInt>(pid, d.name, int(d.min), int(d.max), int(d.def),
                    juce::AudioParameterIntAttributes().withLabel(d.unit)));
                break;
            case PKind::Bool:
                layout.add(std::make_unique<juce::AudioParameterBool>(pid, d.name, d.def >= 0.5f));
                break;
            case PKind::Choice:
            {
                juce::StringArray choices = juce::StringArray::fromTokens(d.choices, "|", "");
                layout.add(std::make_unique<juce::AudioParameterChoice>(pid, d.name, choices, int(d.def)));
                break;
            }
        }
    }
    return layout;
}

void Parameters::attach(juce::AudioProcessorValueTreeState& apvts)
{
    for (size_t i = 0; i < dsp::kNumParams; ++i)
        raw_[i] = apvts.getRawParameterValue(dsp::kParamDefs[i].id);
}

} // namespace additive
