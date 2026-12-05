#pragma once
// Console module — a classic British class-A transformer-coupled preamp/EQ channel (SPEC §12).
// Plain C++20, no synth or JUCE dependencies. M4 ships the preamp nonlinearity (used by the
// distortion matrix's Console type); M5 adds the EQ, HPF and the full channel.
#include <cmath>

namespace console {

// Per-instance state of the preamp nonlinearity (one per matrix slot / channel).
struct PreampState
{
    float inLow = 0.0f, inPrevLow = 0.0f;   // input transformer: LF band + hysteresis memory
    float outLow = 0.0f;                    // output transformer LF band
    void reset() noexcept { *this = PreampState{}; }
};

// Preamp transfer, one sample. `x` is the post-drive input (unity = nominal operating level),
// `sampleRate` is the rate at which samples arrive (may be oversampled).
//   input transformer (LF-heavy saturation, light hysteresis)
//   -> single-ended class-A stage (soft, asymmetric: even harmonics)
//   -> output transformer (gentle LF saturation)
float preampSample(float x, PreampState& s, double sampleRate) noexcept;

class Console
{
public:
    void prepare(double sampleRate) { sampleRate_ = sampleRate; state_.reset(); }
    double sampleRate() const { return sampleRate_; }
    float processSample(float x) noexcept { return preampSample(x, state_, sampleRate_); }
private:
    double sampleRate_ = 48000.0;
    PreampState state_;
};

} // namespace console
