#include "ui/Knob.h"
#include <cmath>

namespace additive::ui {

juce::String formatValue(const dsp::ParamDef& d, float v)
{
    using dsp::PKind;
    if (d.kind == PKind::Bool) return v >= 0.5f ? "On" : "Off";
    if (d.kind == PKind::Choice)
    {
        juce::StringArray c; c.addTokens(juce::String(d.choices), "|", "");
        const int i = juce::jlimit(0, c.size() - 1, int(std::lround(v)));
        return c[i];
    }
    const juce::String unit(d.unit);
    if (d.kind == PKind::Int) return juce::String(int(std::lround(v))) + (unit.isEmpty() ? "" : " " + unit);
    if (unit == "Hz") return v >= 1000.0f ? juce::String(v / 1000.0f, 2) + " kHz" : juce::String(v, v < 100.0f ? 1 : 0) + " Hz";
    if (unit == "s")  return v < 1.0f ? juce::String(v * 1000.0f, 0) + " ms" : juce::String(v, 2) + " s";
    if (unit == "ms") return juce::String(v, v < 10.0f ? 1 : 0) + " ms";
    if (unit == "dB") return juce::String(v, 1) + " dB";
    if (unit == "ct" || unit == "st" || unit == "deg") return juce::String(v, 0) + " " + unit;
    if (d.max - d.min <= 2.5f) return juce::String(v, 2);
    return juce::String(v, 1);
}

juce::String shortLabel(const dsp::ParamDef& d, const char* groupPrefix)
{
    juce::String n(d.name);
    if (groupPrefix != nullptr && n.startsWith(groupPrefix)) n = n.substring(int(std::strlen(groupPrefix))).trim();
    return n;
}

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
    modDepth_ = readModDepth();
    startTimerHz(8);   // mod ring follows matrix edits made anywhere (matrix tab, host automation)
}

Knob::~Knob() { stopTimer(); attachment_.reset(); }

void Knob::timerCallback()
{
    const float d = readModDepth();
    if (std::fabs(d - modDepth_) > 1.0e-4f) { modDepth_ = d; repaint(); }
}

float Knob::readModDepth() const
{
    // Depth = sum of |amount| over slots whose destination is this parameter and whose source is not None.
    float depth = 0.0f;
    for (int m = 0; m < dsp::kNumModSlots; ++m)
    {
        const auto base = dsp::offsetParam(dsp::P::mod1_src, m, dsp::kModStride);
        const auto* src = apvts_.getRawParameterValue(dsp::def(base).id);
        const auto* dst = apvts_.getRawParameterValue(dsp::def(dsp::P(uint16_t(base) + 1)).id);
        const auto* amt = apvts_.getRawParameterValue(dsp::def(dsp::P(uint16_t(base) + 2)).id);
        if (src == nullptr || dst == nullptr || amt == nullptr) continue;
        if (int(std::lround(src->load())) == 0) continue;
        if (int(std::lround(dst->load())) != int(param_)) continue;
        depth += std::fabs(amt->load());
    }
    return juce::jlimit(0.0f, 1.0f, depth);
}

void Knob::mouseDown(const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu()) { showAssignMenu(); return; }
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

void Knob::showAssignMenu()
{
    juce::PopupMenu menu, assign;
    juce::StringArray sources; sources.addTokens(juce::String(ADDITIVE_MOD_SOURCES), "|", "");
    for (int i = 1; i < sources.size(); ++i) assign.addItem(100 + i, sources[i]);
    menu.addSubMenu(juce::String::fromUTF8("Assign to\xE2\x80\xA6"), assign, def_.modulatable);
    menu.addItem(1, "Clear modulation", modDepth_ > 0.0f);
    menu.addSeparator();
    menu.addItem(2, "Reset to default");
    juce::Component::SafePointer<Knob> self(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this), [self](int r)
    {
        if (self == nullptr) return;
        if (r >= 100) self->assign(r - 100);
        else if (r == 1) self->clearAssignments();
        else if (r == 2) self->setValue(self->def_.def, juce::sendNotificationSync);
    });
}

void Knob::assign(int source)
{
    // First slot already aimed at this parameter, else the first empty slot (source None).
    int slot = -1;
    for (int pass = 0; pass < 2 && slot < 0; ++pass)
        for (int m = 0; m < dsp::kNumModSlots && slot < 0; ++m)
        {
            const auto base = dsp::offsetParam(dsp::P::mod1_src, m, dsp::kModStride);
            const int src = int(std::lround(apvts_.getRawParameterValue(dsp::def(base).id)->load()));
            const int dst = int(std::lround(apvts_.getRawParameterValue(dsp::def(dsp::P(uint16_t(base) + 1)).id)->load()));
            if (pass == 0 ? (src != 0 && dst == int(param_)) : (src == 0)) slot = m;
        }
    if (slot < 0) return;   // matrix full
    const auto base = dsp::offsetParam(dsp::P::mod1_src, slot, dsp::kModStride);
    auto set = [&](int offset, float value)
    {
        if (auto* p = apvts_.getParameter(dsp::def(dsp::P(uint16_t(base) + uint16_t(offset))).id))
        {
            p->beginChangeGesture(); p->setValueNotifyingHost(p->convertTo0to1(value)); p->endChangeGesture();
        }
    };
    set(0, float(source)); set(1, float(int(param_)));
    const float amt = apvts_.getRawParameterValue(dsp::def(dsp::P(uint16_t(base) + 2)).id)->load();
    if (std::fabs(amt) < 1.0e-6f) set(2, 0.5f);
    modDepth_ = readModDepth(); repaint();
}

void Knob::clearAssignments()
{
    for (int m = 0; m < dsp::kNumModSlots; ++m)
    {
        const auto base = dsp::offsetParam(dsp::P::mod1_src, m, dsp::kModStride);
        const int dst = int(std::lround(apvts_.getRawParameterValue(dsp::def(dsp::P(uint16_t(base) + 1)).id)->load()));
        if (dst != int(param_)) continue;
        if (auto* p = apvts_.getParameter(dsp::def(base).id)) { p->beginChangeGesture(); p->setValueNotifyingHost(0.0f); p->endChangeGesture(); }
    }
    modDepth_ = readModDepth(); repaint();
}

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
