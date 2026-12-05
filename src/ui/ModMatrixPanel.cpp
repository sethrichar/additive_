#include "ui/ModMatrixPanel.h"
#include <cmath>

namespace additive::ui {

ModMatrixPanel::ModMatrixPanel(juce::AudioProcessorValueTreeState& apvts) : apvts_(apvts)
{
    juce::StringArray sources; sources.addTokens(juce::String(ADDITIVE_MOD_SOURCES), "|", "");
    for (int m = 0; m < dsp::kNumModSlots; ++m)
    {
        auto row = std::make_unique<Row>();
        const auto base = dsp::offsetParam(dsp::P::mod1_src, m, dsp::kModStride);
        const auto& dSrc = dsp::def(base); const auto& dDst = dsp::def(dsp::P(uint16_t(base) + 1));
        const auto& dAmt = dsp::def(dsp::P(uint16_t(base) + 2)); const auto& dVia = dsp::def(dsp::P(uint16_t(base) + 3));
        row->num.setText(juce::String(m + 1), juce::dontSendNotification);
        row->num.setJustificationType(juce::Justification::centredRight); row->num.setColour(juce::Label::textColourId, theme::dim);
        for (int i = 0; i < sources.size(); ++i) { row->src.addItem(sources[i], i + 1); row->via.addItem(i == 0 ? juce::String::fromUTF8("\xE2\x80\x94") : sources[i], i + 1); }
        row->src.setName(dSrc.name); row->via.setName(dVia.name); row->dst.setName(dDst.name); row->amount.setName(dAmt.name);
        row->src.setTooltip(dSrc.name); row->via.setTooltip(juce::String(dVia.name) + " (scales the amount)"); row->dst.setTooltip(dDst.name);
        row->dst.addItem(juce::String::fromUTF8("\xE2\x80\x94"), 1);   // id 1 = index 0 (voice_mode is not modulatable, so 0 means "nothing")
        for (size_t i = 1; i < dsp::kNumParams; ++i) if (dsp::kParamDefs[i].modulatable) row->dst.addItem(dsp::kParamDefs[i].name, int(i) + 1);
        row->amount.setSliderStyle(juce::Slider::LinearHorizontal); row->amount.setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
        row->amount.setDoubleClickReturnValue(true, 0.0); row->amount.setTooltip(dAmt.name); row->amount.setPopupDisplayEnabled(true, false, this);
        row->srcAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts_, dSrc.id, row->src);
        row->viaAtt = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts_, dVia.id, row->via);
        row->amountAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts_, dAmt.id, row->amount);
        if (auto* dp = apvts_.getParameter(dDst.id))
        {
            auto* box = &row->dst;
            row->dstAtt = std::make_unique<juce::ParameterAttachment>(*dp, [box, dp](float v)
            {
                const int idx = int(std::lround(dp->convertFrom0to1(dp->convertTo0to1(v))));   // v arrives denormalised
                box->setSelectedId(box->indexOfItemId(idx + 1) >= 0 ? idx + 1 : 1, juce::dontSendNotification);
            });
            row->dstAtt->sendInitialUpdate();
            auto* att = row->dstAtt.get();
            row->dst.onChange = [box, att]() { att->setValueAsCompleteGesture(float(juce::jmax(0, box->getSelectedId() - 1))); };
        }
        addAndMakeVisible(row->num); addAndMakeVisible(row->src); addAndMakeVisible(row->dst); addAndMakeVisible(row->amount); addAndMakeVisible(row->via);
        rows_[size_t(m)] = std::move(row);
    }
}

ModMatrixPanel::~ModMatrixPanel() { for (auto& r : rows_) if (r) { r->dst.onChange = nullptr; r->dstAtt.reset(); r->srcAtt.reset(); r->viaAtt.reset(); r->amountAtt.reset(); } }

std::vector<juce::String> ModMatrixPanel::parameterIds() const
{
    std::vector<juce::String> ids;
    for (int m = 0; m < dsp::kNumModSlots; ++m)
        for (int k = 0; k < dsp::kModStride; ++k) ids.push_back(dsp::def(dsp::P(uint16_t(dsp::offsetParam(dsp::P::mod1_src, m, dsp::kModStride)) + uint16_t(k))).id);
    return ids;
}

void ModMatrixPanel::resized()
{
    // Two columns of eight rows: [#][Source][Destination][Amount][Via]
    const int cols = 2, perCol = dsp::kNumModSlots / cols;
    const int colW = (getWidth() - 12) / cols;
    for (int m = 0; m < dsp::kNumModSlots; ++m)
    {
        auto& r = *rows_[size_t(m)];
        const int c = m / perCol, i = m % perCol;
        juce::Rectangle<int> b(6 + c * (colW + 6), 20 + i * kRowH, colW, kRowH - 4);
        r.num.setBounds(b.removeFromLeft(22)); b.removeFromLeft(4);
        r.src.setBounds(b.removeFromLeft(juce::jmax(90, colW * 20 / 100))); b.removeFromLeft(4);
        r.via.setBounds(b.removeFromRight(juce::jmax(90, colW * 18 / 100))); b.removeFromRight(4);
        r.amount.setBounds(b.removeFromRight(juce::jmax(90, colW * 22 / 100))); b.removeFromRight(4);
        r.dst.setBounds(b);
    }
}

void ModMatrixPanel::paint(juce::Graphics& g)
{
    g.setColour(theme::dim); g.setFont(theme::font(11.0f, true));
    const int cols = 2; const int colW = (getWidth() - 12) / cols;
    for (int c = 0; c < cols; ++c)
    {
        juce::Rectangle<int> b(6 + c * (colW + 6), 2, colW, 16);
        b.removeFromLeft(26);
        g.drawText("Source", b.removeFromLeft(juce::jmax(90, colW * 20 / 100)), juce::Justification::centredLeft, false); b.removeFromLeft(4);
        g.drawText("Via", b.removeFromRight(juce::jmax(90, colW * 18 / 100)), juce::Justification::centredLeft, false); b.removeFromRight(4);
        g.drawText("Amount", b.removeFromRight(juce::jmax(90, colW * 22 / 100)), juce::Justification::centredLeft, false); b.removeFromRight(4);
        g.drawText("Destination", b, juce::Justification::centredLeft, false);
    }
}

} // namespace additive::ui
