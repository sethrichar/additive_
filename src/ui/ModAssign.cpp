#include "ui/ModAssign.h"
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

namespace {
std::atomic<float>* raw(juce::AudioProcessorValueTreeState& apvts, dsp::P p) { return apvts.getRawParameterValue(dsp::def(p).id); }
dsp::P slotParam(int slot, int offset) { return dsp::P(uint16_t(dsp::offsetParam(dsp::P::mod1_src, slot, dsp::kModStride)) + uint16_t(offset)); }
void setParam(juce::AudioProcessorValueTreeState& apvts, dsp::P p, float value)
{
    if (auto* rp = apvts.getParameter(dsp::def(p).id))
    {
        rp->beginChangeGesture(); rp->setValueNotifyingHost(rp->convertTo0to1(value)); rp->endChangeGesture();
    }
}
}

float readModDepth(juce::AudioProcessorValueTreeState& apvts, dsp::P p)
{
    float depth = 0.0f;
    for (int m = 0; m < dsp::kNumModSlots; ++m)
    {
        auto* src = raw(apvts, slotParam(m, 0)); auto* dst = raw(apvts, slotParam(m, 1)); auto* amt = raw(apvts, slotParam(m, 2));
        if (src == nullptr || dst == nullptr || amt == nullptr) continue;
        if (int(std::lround(src->load())) == 0) continue;
        if (int(std::lround(dst->load())) != int(p)) continue;
        depth += std::fabs(amt->load());
    }
    return juce::jlimit(0.0f, 1.0f, depth);
}

void assignMod(juce::AudioProcessorValueTreeState& apvts, dsp::P p, int source)
{
    int slot = -1;
    for (int pass = 0; pass < 2 && slot < 0; ++pass)
        for (int m = 0; m < dsp::kNumModSlots && slot < 0; ++m)
        {
            const int src = int(std::lround(raw(apvts, slotParam(m, 0))->load()));
            const int dst = int(std::lround(raw(apvts, slotParam(m, 1))->load()));
            if (pass == 0 ? (src != 0 && dst == int(p)) : (src == 0)) slot = m;
        }
    if (slot < 0) return;   // matrix full
    setParam(apvts, slotParam(slot, 0), float(source));
    setParam(apvts, slotParam(slot, 1), float(int(p)));
    if (std::fabs(raw(apvts, slotParam(slot, 2))->load()) < 1.0e-6f) setParam(apvts, slotParam(slot, 2), 0.5f);
}

void clearMod(juce::AudioProcessorValueTreeState& apvts, dsp::P p)
{
    for (int m = 0; m < dsp::kNumModSlots; ++m)
        if (int(std::lround(raw(apvts, slotParam(m, 1))->load())) == int(p)) setParam(apvts, slotParam(m, 0), 0.0f);
}

void showParamMenu(juce::Component& target, juce::AudioProcessorValueTreeState& apvts, dsp::P p, float modDepth,
                   std::function<void()> onReset, std::function<void()> onChanged)
{
    const auto& def = dsp::def(p);
    juce::PopupMenu menu, assign;
    juce::StringArray sources; sources.addTokens(juce::String(ADDITIVE_MOD_SOURCES), "|", "");
    for (int i = 1; i < sources.size(); ++i) assign.addItem(100 + i, sources[i]);
    menu.addSubMenu(juce::String::fromUTF8("Assign to\xE2\x80\xA6"), assign, def.modulatable);
    menu.addItem(1, "Clear modulation", modDepth > 0.0f);
    menu.addSeparator();
    menu.addItem(2, "Reset to default");
    juce::Component::SafePointer<juce::Component> self(&target);
    auto* ap = &apvts;
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&target), [self, ap, p, onReset, onChanged](int r)
    {
        if (self == nullptr) return;
        if (r >= 100) assignMod(*ap, p, r - 100);
        else if (r == 1) clearMod(*ap, p);
        else if (r == 2) { if (onReset) onReset(); }
        if (onChanged) onChanged();
    });
}

} // namespace additive::ui
