// additive_presetlevel <presets/factory> [--write] [--passes N]
// Prints C2 / C3 / C4 / chord loudness (dBFS; the chord column is shown minus its +4.8 dB three-note offset) and raw peak; --write adjusts output_gain so the mean
// lands on PresetLoudness::kReferenceDb and rewrites the file (used to level the factory bank).
#include "plugin/PluginProcessor.h"
#include "plugin/PresetMeter.h"
#include <cstdio>

int main(int argc, char** argv)
{
    if (argc < 2) { std::fprintf(stderr, "usage: additive_presetlevel <dir> [--write] [--passes N]\n"); return 2; }
    bool write = false; int passes = 1;
    for (int i = 2; i < argc; ++i) { juce::String a(argv[i]); if (a == "--write") write = true; else if (a == "--passes" && i + 1 < argc) passes = juce::String(argv[++i]).getIntValue(); }
    juce::ScopedJuceInitialiser_GUI juceInit;
    juce::File dir(juce::String(argv[1]).startsWith("/") ? juce::String(argv[1]) : juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]).getFullPathName());
    auto files = dir.findChildFiles(juce::File::findFiles, false, "*.json");
    files.sort();
    additive::AdditiveProcessor proc;
    int outOfTolerance = 0;
    for (int pass = 0; pass < (write ? passes : 1); ++pass)
    {
        outOfTolerance = 0;
        std::printf("%-26s %7s %7s %7s %7s %7s %6s %7s\n", pass == 0 ? "preset" : "(pass)", "C2", "C3", "C4", "chord", "mean", "peak", "gain");
        for (const auto& f : files)
        {
            auto v = juce::JSON::parse(f);
            if (!v.isObject()) { std::printf("%-26s  (bad JSON)\n", f.getFileName().toRawUTF8()); continue; }
            proc.presets().loadJson(v, f.getFileNameWithoutExtension(), "User");
            auto m = additive::measurePresetLoudness(proc);
            auto* params = v.getProperty("params", juce::var()).getDynamicObject();
            const float gain = params != nullptr && params->hasProperty("output_gain") ? float(double(params->getProperty("output_gain"))) : 0.0f;
            const bool bad = !m.withinTolerance();
            if (bad) ++outOfTolerance;
            std::printf("%-26s %7.1f %7.1f %7.1f %7.1f %7.1f %6.2f %+7.1f%s\n", v.getProperty("name", f.getFileName()).toString().toRawUTF8(),
                        m.relDb[0], m.relDb[1], m.relDb[2], m.relDb[3], m.meanDb, m.peak, gain, bad ? "  <-" : "");
            if (write && params != nullptr)
            {
                const float newGain = juce::jlimit(-24.0f, 24.0f, gain + (additive::PresetLoudness::kReferenceDb - m.meanDb));
                params->setProperty("output_gain", double(std::round(newGain * 10.0f) / 10.0f));
                f.replaceWithText(juce::JSON::toString(v));
            }
        }
    }
    std::printf("%d preset(s) outside +-%.0f dB or peaking >= 1.0\n", outOfTolerance, double(additive::PresetLoudness::kToleranceDb));
    return outOfTolerance == 0 ? 0 : 1;
}
