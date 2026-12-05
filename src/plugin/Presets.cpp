#include "plugin/Presets.h"
#include "plugin/PluginProcessor.h"
#include "PresetData.h"
#include <cmath>

namespace additive {

namespace {
int categoryRank(const juce::String& c) { const int i = PresetLibrary::categories().indexOf(c); return i < 0 ? 99 : i; }
int paramIndexForId(const juce::String& id)
{
    for (size_t i = 0; i < dsp::kNumParams; ++i) if (id == dsp::kParamDefs[i].id) return int(i);
    return -1;
}
}

PresetLibrary::PresetLibrary(AdditiveProcessor& proc) : proc_(proc) { rescan(); }

juce::StringArray PresetLibrary::categories() { return { "Init", "Bass", "Lead", "Pad", "Keys", "Pluck", "Drone", "FX", "User" }; }

juce::File& PresetLibrary::userDirOverride() { static juce::File f; return f; }

juce::File PresetLibrary::userDir()
{
    if (userDirOverride() != juce::File()) return userDirOverride();
    return juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("Library/Audio/Presets/Richardson Media Solutions/additive_");
}

void PresetLibrary::rescan()
{
    const juce::String currentName = size() > 0 ? info(current_).name : juce::String();
    list_.clear();
    for (int i = 0; i < PresetData::namedResourceListSize; ++i)
    {
        int sz = 0; const char* data = PresetData::getNamedResource(PresetData::namedResourceList[i], sz);
        if (data == nullptr) continue;
        auto v = juce::JSON::parse(juce::String::fromUTF8(data, sz));
        if (!v.isObject()) continue;
        PresetInfo p; p.factory = true; p.binaryIndex = i;
        p.name = v.getProperty("name", juce::String(PresetData::getNamedResourceOriginalFilename(PresetData::namedResourceList[i]))).toString();
        p.category = v.getProperty("category", "FX").toString();
        list_.push_back(p);
    }
    // Init first, then SPEC category order, then name; factory order is also the host program order.
    std::stable_sort(list_.begin(), list_.end(), [](const PresetInfo& a, const PresetInfo& b)
    {
        if (a.name == kInitName) return b.name != kInitName;
        if (b.name == kInitName) return false;
        const int ra = categoryRank(a.category), rb = categoryRank(b.category);
        return ra != rb ? ra < rb : a.name.compareIgnoreCase(b.name) < 0;
    });
    numFactory_ = int(list_.size());
    auto dir = userDir();
    if (dir.isDirectory())
    {
        std::vector<PresetInfo> user;
        for (const auto& f : dir.findChildFiles(juce::File::findFiles, false, "*.json"))
        {
            auto v = juce::JSON::parse(f);
            PresetInfo p; p.factory = false; p.file = f;
            p.name = v.isObject() ? v.getProperty("name", f.getFileNameWithoutExtension()).toString() : f.getFileNameWithoutExtension();
            p.category = v.isObject() ? v.getProperty("category", "User").toString() : "User";
            user.push_back(p);
        }
        std::sort(user.begin(), user.end(), [](const PresetInfo& a, const PresetInfo& b) { return a.name.compareIgnoreCase(b.name) < 0; });
        list_.insert(list_.end(), user.begin(), user.end());
    }
    current_ = juce::jmax(0, indexOf(currentName));
}

int PresetLibrary::indexOf(const juce::String& name) const
{
    for (size_t i = 0; i < list_.size(); ++i) if (list_[i].name == name) return int(i);
    return -1;
}

bool PresetLibrary::load(int index)
{
    if (index < 0 || index >= size()) return false;
    const auto& p = list_[size_t(index)];
    bool ok = false;
    if (p.factory)
    {
        int sz = 0; const char* data = PresetData::getNamedResource(PresetData::namedResourceList[p.binaryIndex], sz);
        ok = data != nullptr && loadJson(juce::JSON::parse(juce::String::fromUTF8(data, sz)), p.name, p.category);
    }
    else ok = loadJsonFile(p.file);
    if (ok) { current_ = index; if (onChange) onChange(); }
    return ok;
}

bool PresetLibrary::loadJsonFile(const juce::File& f)
{
    auto v = juce::JSON::parse(f);
    return v.isObject() && loadJson(v, f.getFileNameWithoutExtension(), "User");
}

bool PresetLibrary::loadJson(const juce::var& preset, const juce::String& fallbackName, const juce::String& fallbackCategory)
{
    if (!preset.isObject()) return false;
    auto& apvts = proc_.apvts();
    const auto params = preset.getProperty("params", juce::var());
    auto* obj = params.getDynamicObject();
    for (size_t i = 0; i < dsp::kNumParams; ++i)
    {
        const auto& d = dsp::kParamDefs[i];
        float value = d.def;
        if (obj != nullptr && obj->hasProperty(d.id))
        {
            const auto v = obj->getProperty(d.id);
            if (v.isString())
            {
                // Mod destination (or any Int) given by parameter ID; Choice given by its name; Bool by on/off.
                const juce::String s = v.toString();
                const int idx = paramIndexForId(s);
                if (idx >= 0) value = float(idx);
                else if (d.choices != nullptr) { juce::StringArray c; c.addTokens(juce::String(d.choices), "|", ""); const int ci = c.indexOf(s); if (ci >= 0) value = float(ci); }
                else if (s.equalsIgnoreCase("on") || s.equalsIgnoreCase("true")) value = 1.0f;
                else if (s.equalsIgnoreCase("off") || s.equalsIgnoreCase("false")) value = 0.0f;
                else value = s.getFloatValue();
            }
            else value = float(double(v));
        }
        value = juce::jlimit(d.min, d.max, value);
        if (auto* rp = apvts.getParameter(d.id)) rp->setValueNotifyingHost(rp->convertTo0to1(value));
    }
    apvts.state.setProperty("presetName", preset.getProperty("name", fallbackName), nullptr);
    apvts.state.setProperty("presetCategory", preset.getProperty("category", fallbackCategory), nullptr);
    return true;
}

juce::var PresetLibrary::toJson(const juce::String& name, const juce::String& category) const
{
    auto* root = new juce::DynamicObject(); auto* params = new juce::DynamicObject();
    root->setProperty("name", name); root->setProperty("category", category); root->setProperty("format", 1);
    dsp::ParamValues v; proc_.readParams(v);
    for (size_t i = 0; i < dsp::kNumParams; ++i)
        if (std::fabs(v[i] - dsp::kParamDefs[i].def) > 1.0e-6f) params->setProperty(dsp::kParamDefs[i].id, double(v[i]));
    root->setProperty("params", juce::var(params));
    return juce::var(root);
}

bool PresetLibrary::saveUser(const juce::String& name, const juce::String& category)
{
    auto dir = userDir(); dir.createDirectory();
    const juce::String safe = juce::File::createLegalFileName(name.trim().isEmpty() ? "Preset" : name.trim());
    auto f = dir.getChildFile(safe + ".json");
    if (!f.replaceWithText(juce::JSON::toString(toJson(name, category)))) return false;
    proc_.apvts().state.setProperty("presetName", name, nullptr);
    proc_.apvts().state.setProperty("presetCategory", category, nullptr);
    rescan();
    current_ = juce::jmax(0, indexOf(name));
    if (onChange) onChange();
    return true;
}

} // namespace additive
