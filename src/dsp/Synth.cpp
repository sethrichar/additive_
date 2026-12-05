#include "dsp/Synth.h"
#include <cstring>

namespace additive::dsp {

Synth::Synth() = default;
Synth::~Synth() = default;

void Synth::prepare(double sampleRate, int maxBlockSize)
{
    sampleRate_ = sampleRate;
    maxBlock_   = maxBlockSize;
    reset();
}

void Synth::reset()
{
}

void Synth::process(float* outL, float* outR, int numSamples,
                    const float* /*scL*/, const float* /*scR*/,
                    const MidiEvent* /*events*/, int /*numEvents*/,
                    const Transport& /*transport*/)
{
    // M0: the plugin outputs silence.
    if (outL) std::memset(outL, 0, sizeof(float) * size_t(numSamples));
    if (outR) std::memset(outR, 0, sizeof(float) * size_t(numSamples));
}

} // namespace additive::dsp
