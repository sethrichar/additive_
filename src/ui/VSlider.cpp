#include "ui/VSlider.h"
#include <cmath>

namespace additive::ui {

VSlider::VSlider(juce::AudioProcessorValueTreeState& apvts, dsp::P param, const juce::String& label)
    : apvts_(apvts), param_(param), def_(dsp::def(param)), label_(label)
{
    setSliderStyle(juce::Slider::LinearVertical);
    setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    setSliderSnapsToMousePosition(false);     // relative drag: grabbing the fader never jumps the value
    setPopupDisplayEnabled(false, false, nullptr);
    setDoubleClickReturnValue(true, def_.def);
    setName(def_.name); setTooltip(def_.name);
    attachment_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts_, def_.id, *this);
    modDepth_ = readModDepth(apvts_, param_);
    startTimerHz(8);
}

VSlider::~VSlider() { stopTimer(); attachment_.reset(); }

void VSlider::timerCallback()
{
    const float d = readModDepth(apvts_, param_);
    if (std::fabs(d - modDepth_) > 1.0e-4f) { modDepth_ = d; repaint(); }
}

void VSlider::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        juce::Component::SafePointer<VSlider> self(this);
        showParamMenu(*this, apvts_, param_, modDepth_,
                      [self] { if (self != nullptr) self->setValue(self->def_.def, juce::sendNotificationSync); },
                      [self] { if (self != nullptr) { self->modDepth_ = readModDepth(self->apvts_, self->param_); self->repaint(); } });
        return;
    }
    // Cmd = fine: velocity mode with a low sensitivity, so a full-height drag moves ~10 % of the range.
    setVelocityBasedMode(e.mods.isCommandDown());
    setVelocityModeParameters(0.08, 1, 0.0, false);
    juce::Slider::mouseDown(e);
}

void VSlider::mouseEnter(const juce::MouseEvent& e) { hover_ = true; repaint(); juce::Slider::mouseEnter(e); }
void VSlider::mouseExit(const juce::MouseEvent& e)  { hover_ = false; repaint(); juce::Slider::mouseExit(e); }

void VSlider::paint(juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    auto area = r.withTrimmedBottom(float(kLabelH)).reduced(0.0f, 6.0f);
    const float cx = area.getCentreX(), top = area.getY(), bottom = area.getBottom(), len = bottom - top;
    const float norm = float(valueToProportionOfLength(getValue()));
    const bool bipolar = def_.min < 0.0f && def_.max > 0.0f;
    const float zero = bipolar ? float(valueToProportionOfLength(0.0)) : 0.0f;
    auto yOf = [&](float p) { return bottom - p * len; };

    // Track + fill (from zero for bipolar parameters)
    g.setColour(theme::well); g.fillRoundedRectangle(cx - 4.0f, top, 8.0f, len, 4.0f);
    g.setColour(theme::panelEdge); g.drawRoundedRectangle(cx - 4.0f, top, 8.0f, len, 4.0f, 1.0f);
    const float y0 = yOf(juce::jmin(zero, norm)), y1 = yOf(juce::jmax(zero, norm));
    g.setColour(isEnabled() ? theme::accent : theme::dim); g.fillRoundedRectangle(cx - 2.5f, y1, 5.0f, juce::jmax(2.0f, y0 - y1), 2.5f);
    // Modulation span beside the track
    if (modDepth_ > 0.0f && def_.modulatable)
    {
        const float lo = juce::jlimit(0.0f, 1.0f, norm - modDepth_), hi = juce::jlimit(0.0f, 1.0f, norm + modDepth_);
        g.setColour(theme::mod); g.fillRoundedRectangle(cx + 7.0f, yOf(hi), 2.5f, juce::jmax(2.0f, yOf(lo) - yOf(hi)), 1.25f);
    }
    // Fader cap
    const float cy = yOf(norm);
    juce::Rectangle<float> cap(cx - 10.0f, cy - 4.0f, 20.0f, 8.0f);
    g.setColour(theme::panel); g.fillRoundedRectangle(cap, 2.5f);
    g.setColour(hover_ || isMouseButtonDown() ? theme::accent : theme::text); g.drawRoundedRectangle(cap, 2.5f, 1.0f);
    g.drawLine(cx - 5.0f, cy, cx + 5.0f, cy, 1.0f);
    // Label or value
    const bool showValue = hover_ || isMouseButtonDown();
    g.setColour(showValue ? theme::accent : theme::dim); g.setFont(theme::font(10.0f));
    auto lab = r.removeFromBottom(float(kLabelH));
    if (showValue) lab = lab.withSizeKeepingCentre(lab.getWidth() + 40.0f, lab.getHeight());   // values may be wider than the fader
    g.drawText(showValue ? formatValue(def_, float(getValue())) : label_, lab, juce::Justification::centred, false);
}

} // namespace additive::ui
