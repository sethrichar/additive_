#include "ui/PluginEditor.h"

namespace additive {

AdditiveEditor::AdditiveEditor(AdditiveProcessor& p)
    : AudioProcessorEditor(&p), processor_(p), generic_(p)
{
    addAndMakeVisible(generic_);
    setResizable(true, true);
    setSize(600, 400);
}

AdditiveEditor::~AdditiveEditor() = default;

void AdditiveEditor::paint(juce::Graphics& g)
{
    g.fillAll(juce::Colour(0xff111111));
}

void AdditiveEditor::resized()
{
    generic_.setBounds(getLocalBounds());
}

} // namespace additive
