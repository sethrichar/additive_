#include "ui/PresetBar.h"
#include "plugin/PluginProcessor.h"

namespace additive::ui {

PresetBar::PresetBar(AdditiveProcessor& proc) : proc_(proc)
{
    for (auto* b : { &prev_, &next_, &save_, &init_, &name_ }) addAndMakeVisible(*b);
    prev_.setTooltip("Previous preset"); next_.setTooltip("Next preset");
    save_.setTooltip("Save the current sound as a user preset"); init_.setTooltip("Reset to the Init preset");
    name_.setTooltip("Choose a preset");
    name_.setColour(juce::TextButton::buttonColourId, theme::well);
    auto& lib = proc_.presets();
    prev_.onClick = [this] { auto& l = proc_.presets(); if (l.size() > 0) l.load((l.current() + l.size() - 1) % l.size()); };
    next_.onClick = [this] { auto& l = proc_.presets(); if (l.size() > 0) l.load((l.current() + 1) % l.size()); };
    init_.onClick = [this] { auto& l = proc_.presets(); const int i = l.indexOf(PresetLibrary::kInitName); if (i >= 0) l.load(i); };
    save_.onClick = [this] { saveAs(); };
    name_.onClick = [this] { showMenu(); };
    lib.onChange = [this] { refresh(); };
    proc_.apvts().state.addListener(this);
    refresh();
}

PresetBar::~PresetBar()
{
    proc_.apvts().state.removeListener(this);
    proc_.presets().onChange = nullptr;
}

void PresetBar::refresh()
{
    name_.setButtonText(proc_.apvts().state.getProperty("presetName", PresetLibrary::kInitName).toString());
}

void PresetBar::showMenu()
{
    auto& lib = proc_.presets();
    juce::PopupMenu menu;
    const auto cats = PresetLibrary::categories();
    for (const auto& cat : cats)
    {
        juce::PopupMenu sub;
        for (int i = 0; i < lib.size(); ++i)
            if (lib.info(i).category == cat) sub.addItem(i + 1, lib.info(i).name, true, i == lib.current());
        if (sub.getNumItems() == 0) continue;
        if (cat == PresetLibrary::kInitName) menu.addItem(lib.indexOf(PresetLibrary::kInitName) + 1, "Init", true, lib.current() == lib.indexOf(PresetLibrary::kInitName));
        else menu.addSubMenu(cat, sub);
    }
    // User presets that carry a factory category name are listed under it above; anything else under "User".
    menu.addSeparator();
    menu.addItem(100000, juce::String::fromUTF8("Save as user preset\xE2\x80\xA6"));
    menu.addItem(100001, "Show user presets folder");
    menu.addItem(100002, "Rescan user presets");
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(name_).withMinimumWidth(180), [this](int r)
    {
        auto& l = proc_.presets();
        if (r == 100000) saveAs();
        else if (r == 100001) { auto d = PresetLibrary::userDir(); d.createDirectory(); d.revealToUser(); }
        else if (r == 100002) l.rescan();
        else if (r > 0 && r <= l.size()) l.load(r - 1);
    });
}

void PresetBar::saveAs()
{
    prompt_ = std::make_unique<juce::AlertWindow>("Save user preset", "Name and category for the user preset:", juce::MessageBoxIconType::NoIcon);
    prompt_->addTextEditor("name", proc_.apvts().state.getProperty("presetName", "My Preset").toString(), "Name");
    juce::StringArray cats = PresetLibrary::categories(); cats.removeString(PresetLibrary::kInitName);
    prompt_->addComboBox("category", cats, "Category");
    const auto cur = proc_.apvts().state.getProperty("presetCategory", "User").toString();
    if (auto* cb = prompt_->getComboBoxComponent("category")) cb->setSelectedItemIndex(juce::jmax(0, cats.indexOf(cur)), juce::dontSendNotification);
    prompt_->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
    prompt_->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
    prompt_->enterModalState(true, juce::ModalCallbackFunction::create([this](int result)
    {
        if (result == 1 && prompt_ != nullptr)
        {
            const auto name = prompt_->getTextEditorContents("name").trim();
            auto* cb = prompt_->getComboBoxComponent("category");
            const auto cat = cb != nullptr ? cb->getText() : juce::String("User");
            if (name.isNotEmpty()) proc_.presets().saveUser(name, cat);
        }
        prompt_.reset();
    }), false);
}

void PresetBar::resized()
{
    auto r = getLocalBounds().reduced(6, 4);
    r.removeFromLeft(110);                                   // plugin name (painted)
    init_.setBounds(r.removeFromRight(52)); r.removeFromRight(4);
    save_.setBounds(r.removeFromRight(64)); r.removeFromRight(12);
    auto mid = r.withSizeKeepingCentre(juce::jmin(360, r.getWidth()), r.getHeight());
    prev_.setBounds(mid.removeFromLeft(28)); next_.setBounds(mid.removeFromRight(28));
    name_.setBounds(mid.reduced(4, 0));
}

void PresetBar::paint(juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour(theme::panel); g.fillRoundedRectangle(r, 6.0f);
    g.setColour(theme::panelEdge); g.drawRoundedRectangle(r.reduced(0.5f), 6.0f, 1.0f);
    g.setColour(theme::accent); g.setFont(theme::font(15.0f, true));
    g.drawText("additive_", 12, 0, 100, getHeight(), juce::Justification::centredLeft, false);
}

} // namespace additive::ui
