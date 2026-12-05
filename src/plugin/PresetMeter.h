#pragma once
// Loudness meter for presets (M13 acceptance): renders C2 / C3 / C4 and a C-major chord through the processor
// with the safety limiter off and reports loudness per case plus the raw peak. A three-note chord is expected to
// sit 10*log10(3) = 4.8 dB above a single note (incoherent sum), so the tolerance test compares each case against
// the reference plus that offset. Used by tools/presetlevel and tests.
#include "plugin/PluginProcessor.h"
#include <cmath>
#include <vector>

namespace additive {

struct PresetLoudness
{
    float caseDb[4] { 0, 0, 0, 0 };   // measured: C2, C3, C4, chord (dBFS)
    float relDb[4]  { 0, 0, 0, 0 };   // measured minus the case's expected offset (chord: +10 log10(3) for three notes)
    float meanDb = 0.0f;              // mean of relDb (power average); the levelling target is kReferenceDb
    float peak = 0.0f;                // raw peak with the safety limiter off
    static constexpr float kReferenceDb = -20.0f;   // common loudness reference (momentary-max RMS, dBFS, single note)
    static constexpr float kToleranceDb = 3.0f;
    static constexpr float kCaseOffsetDb[4] { 0.0f, 0.0f, 0.0f, 4.77f };
    bool withinTolerance() const noexcept
    {
        for (float d : relDb) if (std::fabs(d - kReferenceDb) > kToleranceDb) return false;
        return peak < 1.0f;
    }
};

// Loudness per case = the loudest 200 ms RMS window (50 ms hop) over the whole render, a short "momentary max"
// without K-weighting. This treats plucks (all energy in the first 300 ms) and pads alike,
// where a plain long-window RMS would call every pluck 20 dB quiet.
inline PresetLoudness measurePresetLoudness(AdditiveProcessor& proc, double sr = 48000.0, double noteLen = 1.5, double total = 2.0)
{
    PresetLoudness r;
    const int block = 512;
    // Mono / legato voices play one note of the chord, so the three-note offset only applies to polyphonic presets.
    float caseOffset[4]; for (int c = 0; c < 4; ++c) caseOffset[c] = PresetLoudness::kCaseOffsetDb[c];
    if (auto* vm = proc.apvts().getRawParameterValue("voice_mode"); vm != nullptr && vm->load() >= 0.5f) caseOffset[3] = 0.0f;
    const int cases[4][3] = { { 36, -1, -1 }, { 48, -1, -1 }, { 60, -1, -1 }, { 48, 52, 55 } };
    double meanPow = 0.0;
    std::vector<double> mono;
    for (int c = 0; c < 4; ++c)
    {
        proc.releaseResources();
        proc.prepareToPlay(sr, block);
        proc.synth().setSafetyLimiter(false);
        juce::AudioBuffer<float> buf(2, block); juce::MidiBuffer midi;
        const int totalSamples = int(total * sr), offSample = int(noteLen * sr);
        mono.assign(size_t(totalSamples), 0.0);
        for (int pos = 0; pos < totalSamples; pos += block)
        {
            midi.clear();
            if (pos == 0) for (int n : cases[c]) if (n >= 0) midi.addEvent(juce::MidiMessage::noteOn(1, n, 0.8f), 0);
            if (offSample >= pos && offSample < pos + block) for (int n : cases[c]) if (n >= 0) midi.addEvent(juce::MidiMessage::noteOff(1, n), offSample - pos);
            buf.clear();
            proc.processBlock(buf, midi);
            for (int i = 0; i < block && pos + i < totalSamples; ++i)
            {
                const float l = buf.getSample(0, i), rr = buf.getSample(1, i);
                r.peak = std::max(r.peak, std::max(std::fabs(l), std::fabs(rr)));
                mono[size_t(pos + i)] = 0.5 * (double(l) * l + double(rr) * rr);
            }
        }
        const int win = int(0.2 * sr), hop = int(0.05 * sr);
        double best = 0.0;
        for (int start = 0; start + win <= totalSamples; start += hop)
        {
            double acc = 0.0;
            for (int i = start; i < start + win; ++i) acc += mono[size_t(i)];
            best = std::max(best, acc / double(win));
        }
        r.caseDb[c] = float(10.0 * std::log10(best + 1.0e-18));
        r.relDb[c] = r.caseDb[c] - caseOffset[c];
        meanPow += std::pow(10.0, r.relDb[c] / 10.0);
    }
    r.meanDb = float(10.0 * std::log10(meanPow / 4.0 + 1.0e-18));
    proc.releaseResources();
    proc.synth().setSafetyLimiter(true);
    return r;
}

} // namespace additive
