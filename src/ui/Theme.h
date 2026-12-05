#pragma once
// Vector-drawn dark theme (SPEC §15): colours, fonts and the LookAndFeel shared by every UI component.
#include <juce_gui_basics/juce_gui_basics.h>

namespace additive::ui {

namespace theme {
inline const juce::Colour bg        { 0xff13151a };
inline const juce::Colour panel     { 0xff1b1e25 };
inline const juce::Colour panelEdge { 0xff2a2f3a };
inline const juce::Colour well      { 0xff0e1014 };
inline const juce::Colour text      { 0xffd9dce2 };
inline const juce::Colour dim       { 0xff8b919c };
inline const juce::Colour accent    { 0xff4ea1ff };   // values, arcs
inline const juce::Colour mod       { 0xffffa347 };   // modulation rings / matrix
inline const juce::Colour ok        { 0xff5cc98a };
inline const juce::Colour warn      { 0xffff6b6b };
inline juce::Font font(float size, bool bold = false) { return juce::Font(juce::FontOptions(size, bold ? juce::Font::bold : juce::Font::plain)); }
constexpr int   kDesignW = 1400, kDesignH = 860;      // design size; the editor scales 75–200 %
constexpr float kMinScale = 0.75f, kMaxScale = 2.0f;
}

class AdditiveLookAndFeel : public juce::LookAndFeel_V4
{
public:
    AdditiveLookAndFeel()
    {
        setColour(juce::ResizableWindow::backgroundColourId, theme::bg);
        setColour(juce::ComboBox::backgroundColourId, theme::well);
        setColour(juce::ComboBox::textColourId, theme::text);
        setColour(juce::ComboBox::outlineColourId, theme::panelEdge);
        setColour(juce::ComboBox::arrowColourId, theme::dim);
        setColour(juce::PopupMenu::backgroundColourId, theme::panel);
        setColour(juce::PopupMenu::textColourId, theme::text);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, theme::accent.withAlpha(0.35f));
        setColour(juce::PopupMenu::highlightedTextColourId, theme::text);
        setColour(juce::ToggleButton::textColourId, theme::text);
        setColour(juce::ToggleButton::tickColourId, theme::accent);
        setColour(juce::ToggleButton::tickDisabledColourId, theme::dim);
        setColour(juce::TextButton::buttonColourId, theme::well);
        setColour(juce::TextButton::buttonOnColourId, theme::accent.withAlpha(0.5f));
        setColour(juce::TextButton::textColourOffId, theme::text);
        setColour(juce::TextButton::textColourOnId, theme::text);
        setColour(juce::Label::textColourId, theme::text);
        setColour(juce::TabbedComponent::backgroundColourId, theme::bg);
        setColour(juce::TabbedComponent::outlineColourId, theme::panelEdge);
        setColour(juce::TabbedButtonBar::tabOutlineColourId, theme::panelEdge);
        setColour(juce::TabbedButtonBar::tabTextColourId, theme::dim);
        setColour(juce::TabbedButtonBar::frontTextColourId, theme::text);
        setColour(juce::TooltipWindow::backgroundColourId, theme::panel);
        setColour(juce::TooltipWindow::textColourId, theme::text);
        setColour(juce::TooltipWindow::outlineColourId, theme::panelEdge);
        setColour(juce::ScrollBar::thumbColourId, theme::panelEdge);
        setColour(juce::TextEditor::backgroundColourId, theme::well);
        setColour(juce::TextEditor::textColourId, theme::text);
        setColour(juce::TextEditor::outlineColourId, theme::panelEdge);
        setColour(juce::AlertWindow::backgroundColourId, theme::panel);
        setColour(juce::AlertWindow::textColourId, theme::text);
    }
    juce::Font getComboBoxFont(juce::ComboBox&) override { return theme::font(12.0f); }
    juce::Font getPopupMenuFont() override { return theme::font(13.0f); }
    juce::Font getTextButtonFont(juce::TextButton&, int) override { return theme::font(12.0f); }
    juce::Font getLabelFont(juce::Label&) override { return theme::font(12.0f); }
    int getTabButtonBestWidth(juce::TabBarButton& b, int) override
    {
        // Share the bar evenly so every tab is visible at the default size (no overflow menu).
        auto& bar = b.getTabbedButtonBar();
        return juce::jlimit(36, 150, bar.getWidth() / juce::jmax(1, bar.getNumTabs()));
    }
    void drawToggleButton(juce::Graphics& g, juce::ToggleButton& b, bool highlighted, bool) override
    {
        auto r = b.getLocalBounds().toFloat();
        const float h = juce::jmin(16.0f, r.getHeight() - 4.0f);
        juce::Rectangle<float> box(r.getX() + 2.0f, r.getCentreY() - h * 0.5f, h, h);
        g.setColour(theme::well); g.fillRoundedRectangle(box, 3.0f);
        g.setColour(highlighted ? theme::accent : theme::panelEdge); g.drawRoundedRectangle(box, 3.0f, 1.0f);
        if (b.getToggleState()) { g.setColour(theme::accent); g.fillRoundedRectangle(box.reduced(3.5f), 2.0f); }
        g.setColour(b.isEnabled() ? theme::text : theme::dim); g.setFont(theme::font(12.0f));
        g.drawText(b.getButtonText(), juce::Rectangle<float>(box.getRight() + 6.0f, r.getY(), r.getWidth() - h - 8.0f, r.getHeight()), juce::Justification::centredLeft, true);
    }
    void drawTabButton(juce::TabBarButton& b, juce::Graphics& g, bool, bool) override
    {
        auto r = b.getActiveArea().toFloat();
        const bool front = b.isFrontTab();
        g.setColour(front ? theme::panel : theme::bg); g.fillRect(r);
        if (front) { g.setColour(theme::accent); g.fillRect(r.removeFromTop(2.0f)); }
        g.setColour(front ? theme::text : theme::dim); g.setFont(theme::font(12.0f, front));
        g.drawText(b.getButtonText(), r, juce::Justification::centred, false);
    }
};

} // namespace additive::ui
