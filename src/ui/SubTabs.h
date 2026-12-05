#pragma once
// Tabs inside a panel: each page is a plain Panel. Keeps dense sections (matrix slots, FX units, master
// sections) readable at the default size while every parameter stays one click away.
#include "ui/Panel.h"

namespace additive::ui {

class SubTabs : public juce::TabbedComponent
{
public:
    explicit SubTabs(juce::AudioProcessorValueTreeState& apvts) : juce::TabbedComponent(juce::TabbedButtonBar::TabsAtTop), apvts_(apvts)
    {
        setTabBarDepth(24); setOutline(0); setIndent(0);
    }
    Panel& page(const juce::String& title)
    {
        auto* p = new Panel(apvts_, juce::String());
        p->setPlain(true);
        addTab(title, theme::panel, p, true);
        pages_.push_back(p);
        return *p;
    }
    const std::vector<Panel*>& pages() const noexcept { return pages_; }
private:
    juce::AudioProcessorValueTreeState& apvts_;
    std::vector<Panel*> pages_;
};

} // namespace additive::ui
