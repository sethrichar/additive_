#include "ui/PresetBar.h"

namespace additive::ui {

PresetBar::PresetBar(juce::AudioProcessor& proc, juce::AudioProcessorValueTreeState& apvts) : proc_(proc), apvts_(apvts)
{
    for (auto* b : { &prev_, &next_, &save_, &load_ }) addAndMakeVisible(*b);
    prev_.setEnabled(false); next_.setEnabled(false);   // preset library arrives in M13
    prev_.setTooltip("Previous preset"); next_.setTooltip("Next preset");
    save_.setTooltip("Save the current state to a file"); load_.setTooltip("Load a state file");
    name_.setJustificationType(juce::Justification::centred);
    name_.setFont(theme::font(13.0f, true));
    name_.setText(apvts_.state.getProperty("presetName", "Init").toString(), juce::dontSendNotification);
    addAndMakeVisible(name_);
    save_.onClick = [this] { save(); };
    load_.onClick = [this] { load(); };
}

void PresetBar::save()
{
    chooser_ = std::make_unique<juce::FileChooser>("Save state", juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.additive");
    chooser_->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
        [this](const juce::FileChooser& fc)
        {
            auto f = fc.getResult(); if (f == juce::File()) return;
            f = f.withFileExtension("additive");
            apvts_.state.setProperty("presetName", f.getFileNameWithoutExtension(), nullptr);
            juce::MemoryBlock mb; proc_.getStateInformation(mb);
            f.replaceWithData(mb.getData(), mb.getSize());
            name_.setText(f.getFileNameWithoutExtension(), juce::dontSendNotification);
        });
}

void PresetBar::load()
{
    chooser_ = std::make_unique<juce::FileChooser>("Load state", juce::File::getSpecialLocation(juce::File::userDocumentsDirectory), "*.additive");
    chooser_->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
        [this](const juce::FileChooser& fc)
        {
            auto f = fc.getResult(); if (!f.existsAsFile()) return;
            juce::MemoryBlock mb; if (!f.loadFileAsData(mb)) return;
            proc_.setStateInformation(mb.getData(), int(mb.getSize()));
            name_.setText(apvts_.state.getProperty("presetName", f.getFileNameWithoutExtension()).toString(), juce::dontSendNotification);
        });
}

void PresetBar::resized()
{
    auto r = getLocalBounds().reduced(6, 4);
    r.removeFromLeft(110);                                   // plugin name (painted)
    load_.setBounds(r.removeFromRight(64)); r.removeFromRight(4);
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
    g.setColour(theme::well); g.fillRoundedRectangle(name_.getBounds().toFloat(), 4.0f);
}

} // namespace additive::ui
