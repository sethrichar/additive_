#include "ui/Knob.h"
#include <cmath>
#include <cstring>

namespace additive::ui {

Knob::Knob(juce::AudioProcessorValueTreeState& apvts, dsp::P param, const juce::String& label, bool small)
    : apvts_(apvts), param_(param), def_(dsp::def(param)), label_(label), small_(small)
{
    setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    setTextBoxStyle(juce::Slider::NoTextBox, true, 0, 0);
    setRotaryParameters(juce::MathConstants<float>::pi * 1.25f, juce::MathConstants<float>::pi * 2.75f, true);
    setPopupDisplayEnabled(false, false, nullptr);
    setDoubleClickReturnValue(true, def_.def);
    setMouseDragSensitivity(220);
    setName(def_.name);
    setTooltip(def_.name);
    attachment_ = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts_, def_.id, *this);
    modDepth_ = readModDepth(apvts_, param_);
    startTimerHz(8);   // mod ring follows matrix edits made anywhere (matrix tab, host automation)
}

Knob::~Knob() { stopTimer(); attachment_.reset(); }

void Knob::timerCallback()
{
    const float d = readModDepth(apvts_, param_);
    if (std::fabs(d - modDepth_) > 1.0e-4f) { modDepth_ = d; repaint(); }
}

void Knob::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu())
    {
        juce::Component::SafePointer<Knob> self(this);
        showParamMenu(*this, apvts_, param_, modDepth_,
                      [self] { if (self != nullptr) self->setValue(self->def_.def, juce::sendNotificationSync); },
                      [self] { if (self != nullptr) { self->modDepth_ = readModDepth(self->apvts_, self->param_); self->repaint(); } });
        return;
    }
    setMouseDragSensitivity(e.mods.isCommandDown() ? 1800 : 220);   // Cmd = fine adjustment
    juce::Slider::mouseDown(e);
}

void Knob::mouseDrag(const juce::MouseEvent& e)
{
    setMouseDragSensitivity(e.mods.isCommandDown() ? 1800 : 220);
    juce::Slider::mouseDrag(e);
}

void Knob::mouseEnter(const juce::MouseEvent& e) { hover_ = true; repaint(); juce::Slider::mouseEnter(e); }
void Knob::mouseExit(const juce::MouseEvent& e)  { hover_ = false; repaint(); juce::Slider::mouseExit(e); }

void Knob::paint(juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    const float labelH = small_ ? 12.0f : 14.0f;
    auto knobArea = r.withTrimmedBottom(labelH).reduced(2.0f);
    const float size = juce::jmin(knobArea.getWidth(), knobArea.getHeight());
    const auto circle = juce::Rectangle<float>(size, size).withCentre(knobArea.getCentre());
    const float cx = circle.getCentreX(), cy = circle.getCentreY(), radius = size * 0.5f;
    const float a0 = juce::MathConstants<float>::pi * 1.25f, a1 = juce::MathConstants<float>::pi * 2.75f;
    const double norm = valueToProportionOfLength(getValue());
    const float aV = a0 + float(norm) * (a1 - a0);
    const bool bipolar = def_.min < 0.0f && def_.max > 0.0f;
    const float aZero = bipolar ? a0 + float(valueToProportionOfLength(0.0)) * (a1 - a0) : a0;

    // Track
    juce::Path track; track.addCentredArc(cx, cy, radius - 3.0f, radius - 3.0f, 0.0f, a0, a1, true);
    g.setColour(theme::panelEdge); g.strokePath(track, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    // Value arc
    juce::Path arc; arc.addCentredArc(cx, cy, radius - 3.0f, radius - 3.0f, 0.0f, juce::jmin(aZero, aV), juce::jmax(aZero, aV), true);
    g.setColour(isEnabled() ? theme::accent : theme::dim); g.strokePath(arc, juce::PathStrokeType(3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    // Modulation ring: the span the matrix can push this value over (bipolar around the current value), outside the track.
    if (modDepth_ > 0.0f && def_.modulatable)
    {
        const float lo = juce::jlimit(0.0f, 1.0f, float(norm) - modDepth_), hi = juce::jlimit(0.0f, 1.0f, float(norm) + modDepth_);
        juce::Path ring; ring.addCentredArc(cx, cy, radius + 0.5f, radius + 0.5f, 0.0f, a0 + lo * (a1 - a0), a0 + hi * (a1 - a0), true);
        g.setColour(theme::mod); g.strokePath(ring, juce::PathStrokeType(2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }
    // Body + pointer
    const float bodyR = radius - (small_ ? 7.0f : 8.0f);
    g.setColour(theme::well); g.fillEllipse(cx - bodyR, cy - bodyR, bodyR * 2.0f, bodyR * 2.0f);
    g.setColour(theme::panelEdge); g.drawEllipse(cx - bodyR, cy - bodyR, bodyR * 2.0f, bodyR * 2.0f, 1.0f);
    const float px = cx + std::sin(aV) * (bodyR - 3.0f), py = cy - std::cos(aV) * (bodyR - 3.0f);
    const float qx = cx + std::sin(aV) * (bodyR * 0.35f), qy = cy - std::cos(aV) * (bodyR * 0.35f);
    g.setColour(theme::text); g.drawLine(qx, qy, px, py, 2.0f);
    // Label or value
    const bool showValue = hover_ || isMouseButtonDown();
    g.setColour(showValue ? theme::accent : theme::dim); g.setFont(theme::font(small_ ? 10.0f : 11.0f));
    g.drawText(showValue ? formatValue(def_, float(getValue())) : label_, r.removeFromBottom(labelH), juce::Justification::centred, true);
}

} // namespace additive::ui
