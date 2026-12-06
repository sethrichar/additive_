#include "ui/Panel.h"
#include <cmath>

namespace additive::ui {

LabelledCombo::LabelledCombo(const juce::String& label) : label_(label) { addAndMakeVisible(box); }
void LabelledCombo::resized() { box.setBounds(getLocalBounds().withTrimmedTop(14)); }
void LabelledCombo::paint(juce::Graphics& g)
{
    g.setColour(theme::dim); g.setFont(theme::font(11.0f));
    g.drawText(label_, getLocalBounds().removeFromTop(14), juce::Justification::centredLeft, true);
}

Panel::Panel(juce::AudioProcessorValueTreeState& apvts, const juce::String& title) : apvts_(apvts), title_(title) { setName(title); }
Panel::~Panel() { comboAtt_.clear(); buttonAtt_.clear(); owned_.clear(); }

Knob& Panel::knob(dsp::P p, const juce::String& label, bool small)
{
    ids_.push_back(dsp::def(p).id);
    auto k = std::make_unique<Knob>(apvts_, p, label, small);
    auto* raw = k.get();
    addAndMakeVisible(*raw);
    items_.push_back({ raw, small ? Knob::kSmallWidth : Knob::kWidth, small ? Knob::kSmallHeight : Knob::kHeight, false, false });
    owned_.push_back(std::move(k));
    return *raw;
}

VSlider& Panel::slider(dsp::P p, const juce::String& label, int height)
{
    ids_.push_back(dsp::def(p).id);
    auto s = std::make_unique<VSlider>(apvts_, p, label);
    auto* raw = s.get();
    addAndMakeVisible(*raw);
    items_.push_back({ raw, VSlider::kWidth, height, false, false });
    owned_.push_back(std::move(s));
    return *raw;
}

void Panel::setHiddenFrom(int mark, bool hidden)
{
    for (size_t i = size_t(juce::jmax(0, mark)); i < items_.size(); ++i)
    {
        items_[i].hidden = hidden;
        items_[i].comp->setVisible(!hidden && items_[i].h > 1);   // keep gap spacers invisible
    }
    resized(); repaint();
}

juce::ComboBox& Panel::choice(dsp::P p, const juce::String& label, int width)
{
    const auto& d = dsp::def(p); ids_.push_back(d.id);
    auto c = std::make_unique<LabelledCombo>(label);
    juce::StringArray names; names.addTokens(juce::String(d.choices), "|", "");
    for (int i = 0; i < names.size(); ++i) c->box.addItem(names[i], i + 1);
    c->box.setName(d.name); c->box.setTooltip(d.name);
    comboAtt_.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(apvts_, d.id, c->box));
    auto* raw = c.get();
    addAndMakeVisible(*raw);
    items_.push_back({ raw, width, 38, false, false });
    owned_.push_back(std::move(c));
    return raw->box;
}

juce::ToggleButton& Panel::toggle(dsp::P p, const juce::String& label, int width)
{
    const auto& d = dsp::def(p); ids_.push_back(d.id);
    auto b = std::make_unique<juce::ToggleButton>(label);
    b->setName(d.name); b->setTooltip(d.name);
    buttonAtt_.push_back(std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts_, d.id, *b));
    auto* raw = b.get();
    addAndMakeVisible(*raw);
    items_.push_back({ raw, width, 22, false, false });
    owned_.push_back(std::move(b));
    return *raw;
}

void Panel::heading(const juce::String& text, int width)
{
    auto l = std::make_unique<juce::Label>(juce::String(), text);
    l->setFont(theme::font(11.0f, true)); l->setColour(juce::Label::textColourId, theme::accent.withAlpha(0.85f));
    l->setJustificationType(juce::Justification::centredLeft);
    auto* raw = l.get();
    addAndMakeVisible(*raw);
    if (!items_.empty()) items_.back().rowBreak = true;
    items_.push_back({ raw, width, 16, width == 0, width == 0 });
    labels_.push_back(std::move(l));
}

void Panel::custom(std::unique_ptr<juce::Component> c, int w, int h, bool fillRow)
{
    auto* raw = c.get();
    addAndMakeVisible(*raw);
    items_.push_back({ raw, w, h, false, fillRow });
    owned_.push_back(std::move(c));
}

void Panel::newRow() { if (!items_.empty()) items_.back().rowBreak = true; }

void Panel::gap(int w)
{
    auto c = std::make_unique<juce::Component>();
    auto* raw = c.get(); addChildComponent(*raw);
    items_.push_back({ raw, w, 1, false, false });
    owned_.push_back(std::move(c));
}

int Panel::preferredHeight() const
{
    const int w = juce::jmax(1, getWidth() - 2 * kPad);
    int y = titleHeight() + kPad, x = 0, rowH = 0;
    for (const auto& it : items_)
    {
        if (it.hidden) continue;
        const int iw = it.fillRow ? w : it.w;
        if (x > 0 && x + iw > w) { y += rowH + kRowGap; x = 0; rowH = 0; }
        x += iw + 6; rowH = juce::jmax(rowH, it.h);
        if (it.rowBreak) { y += rowH + kRowGap; x = 0; rowH = 0; }
    }
    return y + rowH + kPad;
}

void Panel::resized()
{
    const int w = juce::jmax(1, getWidth() - 2 * kPad);
    int y = titleHeight() + kPad, x = 0, rowH = 0;
    std::vector<Item*> row;
    auto flush = [&]()
    {
        for (auto* it : row) it->comp->setBounds(kPad + it->comp->getX(), y, it->comp->getWidth(), it->h);
        y += rowH + kRowGap; x = 0; rowH = 0; row.clear();
    };
    for (auto& it : items_)
    {
        if (it.hidden) continue;
        const int iw = it.fillRow ? w : it.w;
        if (x > 0 && x + iw > w) flush();
        it.comp->setBounds(x, 0, iw, it.h);   // x stored temporarily, fixed up in flush()
        x += iw + 6; rowH = juce::jmax(rowH, it.h);
        row.push_back(&it);
        if (it.rowBreak) flush();
    }
    if (!row.empty()) flush();
}

void Panel::paint(juce::Graphics& g)
{
    if (plain_) return;
    auto r = getLocalBounds().toFloat();
    if (title_.isEmpty()) { g.setColour(theme::panel); g.fillRoundedRectangle(r, 6.0f); g.setColour(theme::panelEdge); g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f); return; }
    g.setColour(theme::panel); g.fillRoundedRectangle(r, 6.0f);
    g.setColour(theme::panelEdge); g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);
    g.setColour(theme::text); g.setFont(theme::font(13.0f, true));
    g.drawText(title_, int(r.getX()) + kPad, 2, int(r.getWidth()) - 2 * kPad, kTitleH, juce::Justification::centredLeft, true);
    g.setColour(theme::panelEdge); g.drawLine(float(kPad), float(kTitleH) + 1.0f, r.getWidth() - float(kPad), float(kTitleH) + 1.0f, 1.0f);
}

} // namespace additive::ui
