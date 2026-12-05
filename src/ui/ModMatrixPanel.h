#pragma once
// 16 modulation slots: Source, Destination (every modulatable parameter by name), Amount, Via.
#include <juce_audio_processors/juce_audio_processors.h>
#include "ui/Theme.h"
#include "dsp/Params.h"
#include "dsp/Modulation.h"

namespace additive::ui {

class ModMatrixPanel : public juce::Component
{
public:
    explicit ModMatrixPanel(juce::AudioProcessorValueTreeState& apvts);
    ~ModMatrixPanel() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    static constexpr int kRowH = 26;
    std::vector<juce::String> parameterIds() const;
private:
    struct Row
    {
        juce::Label num;
        juce::ComboBox src, dst, via;
        juce::Slider amount;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> srcAtt, viaAtt;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> amountAtt;
        std::unique_ptr<juce::ParameterAttachment> dstAtt;
    };
    juce::AudioProcessorValueTreeState& apvts_;
    std::array<std::unique_ptr<Row>, dsp::kNumModSlots> rows_;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(ModMatrixPanel)
};

} // namespace additive::ui
