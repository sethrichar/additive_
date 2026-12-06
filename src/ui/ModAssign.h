#pragma once
// Shared parameter-control behaviour for knobs and sliders: modulation depth read from the mod matrix,
// right-click menu (Assign to… / Clear modulation / Reset to default) and the assign/clear edits themselves.
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Params.h"
#include "dsp/Modulation.h"
#include <functional>

namespace additive::ui {

juce::String formatValue(const dsp::ParamDef& d, float value);
juce::String shortLabel(const dsp::ParamDef& d, const char* groupPrefix);

// Sum of |Amount| over matrix slots aimed at `p` whose source is not None, clamped to 0..1.
float readModDepth(juce::AudioProcessorValueTreeState& apvts, dsp::P p);
// First slot already aimed at `p`, else the first empty slot; sets Source (Amount +0.5 if it was 0).
void assignMod(juce::AudioProcessorValueTreeState& apvts, dsp::P p, int source);
// Source = None on every slot aimed at `p`.
void clearMod(juce::AudioProcessorValueTreeState& apvts, dsp::P p);
// The right-click menu. `onReset` runs for "Reset to default"; assign/clear are applied here and `onChanged` follows.
void showParamMenu(juce::Component& target, juce::AudioProcessorValueTreeState& apvts, dsp::P p, float modDepth,
                   std::function<void()> onReset, std::function<void()> onChanged);

} // namespace additive::ui
