#pragma once
// Top-level engine. Owns voices, matrix, filters, FX and master chain.
// M0: silence. Later milestones fill this in.
#include "dsp/Common.h"
#include "dsp/MidiEvent.h"
#include <vector>

namespace additive::dsp {

class Synth
{
public:
    Synth();
    ~Synth();

    // Allocate everything here. process() must not allocate.
    void prepare(double sampleRate, int maxBlockSize);
    void reset();

    // Stereo out, optional stereo sidechain in (may be nullptr).
    // `events` sorted by sampleOffset.
    void process(float* outL, float* outR, int numSamples,
                 const float* scL, const float* scR,
                 const MidiEvent* events, int numEvents,
                 const Transport& transport);

    double sampleRate() const noexcept { return sampleRate_; }
    int    maxBlockSize() const noexcept { return maxBlock_; }

private:
    double sampleRate_ = 48000.0;
    int    maxBlock_   = 0;
};

} // namespace additive::dsp
