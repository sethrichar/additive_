#pragma once
// The editor (SPEC §15): preset bar, five panels in signal-flow order, bottom tabs (Envelopes / LFOs / Mod Matrix).
// Designed at 1400 x 860 and scaled 75–200 % as one transformed content component.
#include <juce_audio_processors/juce_audio_processors.h>
#include "plugin/PluginProcessor.h"
#include "ui/Theme.h"
#include "ui/Panel.h"
#include "ui/SubTabs.h"
#include "ui/HarmonicDisplay.h"
#include "ui/ModMatrixPanel.h"
#include "ui/PresetBar.h"
#include "ui/WavePreview.h"
#include "ui/Scope.h"

namespace additive {

class AdditiveEditor : public juce::AudioProcessorEditor
{
public:
    explicit AdditiveEditor(AdditiveProcessor&);
    ~AdditiveEditor() override;
    void paint(juce::Graphics&) override;
    void resized() override;

    // Screenshot harness / tests
    void showVariant(int v);        // bottom tab v % 3, every inner tab set v % 4
    void prepareForSnapshot();      // renders the harmonic display synchronously
    int  numControls() const;       // attached parameter controls reachable in the UI
    std::vector<juce::String> attachedParameterIds() const;

private:
    void buildOsc(); void buildMatrix(); void buildFilters(); void buildFx(); void buildMaster(); void buildBottom();
    AdditiveProcessor& processor_;
    ui::AdditiveLookAndFeel laf_;
    juce::TooltipWindow tooltips_;
    juce::Component content_;
    ui::PresetBar presetBar_;
    ui::Panel osc_, matrix_, filters_, fx_, master_;
    ui::SubTabs* oscTabs_ = nullptr; ui::SubTabs* slotTabs_ = nullptr; ui::SubTabs* filterTabs_ = nullptr; ui::SubTabs* fxTabs_ = nullptr; ui::SubTabs* masterTabs_ = nullptr;
    ui::HarmonicDisplay* harmonics_ = nullptr;
    juce::TabbedComponent bottom_;
    std::vector<std::unique_ptr<ui::Panel>> envPanels_, lfoPanels_;
    juce::Component envPage_, lfoPage_, modPage_;
    ui::ModMatrixPanel modMatrix_;
    std::unique_ptr<ui::Panel> macros_;
    juce::TextButton* squashMore_ = nullptr;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(AdditiveEditor)
};

} // namespace additive
