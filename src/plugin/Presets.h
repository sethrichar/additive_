#pragma once
// Preset library (SPEC §16): factory presets embedded from presets/factory/*.json, user presets in
// ~/Library/Audio/Presets/Richardson Media Solutions/additive_/. A preset is JSON: {name, category, params{id: value}};
// any parameter missing from `params` takes its table default, and mod destinations may be given by parameter ID.
#include <juce_audio_processors/juce_audio_processors.h>
#include "dsp/Params.h"
#include <functional>
#include <vector>

namespace additive {

class AdditiveProcessor;

struct PresetInfo
{
    juce::String name, category;
    bool factory = true;
    int binaryIndex = -1;     // factory: index into the embedded resources
    juce::File file;          // user: file on disk
};

class PresetLibrary
{
public:
    explicit PresetLibrary(AdditiveProcessor& proc);
    void rescan();
    int size() const noexcept { return int(list_.size()); }
    int numFactory() const noexcept { return numFactory_; }
    const PresetInfo& info(int i) const { return list_[size_t(juce::jlimit(0, size() - 1, i))]; }
    int current() const noexcept { return current_; }
    int indexOf(const juce::String& name) const;

    bool load(int index);                                   // apply preset i (factory or user) and remember it
    bool loadJson(const juce::var& preset, const juce::String& fallbackName, const juce::String& fallbackCategory);
    bool loadJsonFile(const juce::File& f);
    juce::var toJson(const juce::String& name, const juce::String& category) const;   // current parameter values
    bool saveUser(const juce::String& name, const juce::String& category);           // write to the user folder and select it

    static juce::File userDir();
    static juce::File& userDirOverride();            // tests point this at a scratch folder; empty = real location
    static juce::StringArray categories();                  // SPEC §16 order
    static constexpr const char* kInitName = "Init";
    std::function<void()> onChange;                          // fired after load/save (message thread)

private:
    AdditiveProcessor& proc_;
    std::vector<PresetInfo> list_;
    int numFactory_ = 0, current_ = 0;
};

} // namespace additive
