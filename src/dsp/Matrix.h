#pragma once
// Distortion matrix (SPEC §7): four slots, Series / Parallel / 2+2 routing, per-slot DC blocking,
// tilt Tone, auto-gain, mix and output. Runs per voice at the processing (oversampled) rate.
#include "dsp/Common.h"
#include "dsp/Params.h"
#include "dsp/Shapers.h"
#include <array>

namespace additive::dsp {

class MatrixSlot
{
public:
    void prepare(double procRate, double baseRate);
    void reset();
    // Read this slot's parameters (base = P::mxN_type) and set smoother targets.
    void setParams(const ParamValues& v, P base, bool autoGain);
    void snapParams();                       // jump smoothers to targets (voice start)
    inline float process(float x) noexcept;
    bool bypassed() const noexcept { return bypass_; }

private:
    inline float dcBlock(float x) noexcept
    {
        const float y = x - dcX1_ + dcR_ * dcY1_; dcX1_ = x; dcY1_ = y; return y;
    }
    inline float tilt(float x, float tone) noexcept
    {
        // First-order tilt around ~1 kHz: +-6 dB at tone = +-1 (low shelf down / high shelf up and vice versa).
        tiltLp_ += tiltCoeff_ * (x - tiltLp_);
        const float hp = x - tiltLp_;
        const float gHi = std::exp2(tone), gLo = 1.0f / gHi;    // 2^(+-1) = +-6 dB
        return tiltLp_ * gLo + hp * gHi;
    }

    DistType type_ = DistType::Tape;
    bool bypass_ = true, autoGain_ = true;
    Smoother drive_, bias_, tone_, mix_, out_;
    ShaperParams sp_;
    ShaperState state_;
    float dcX1_ = 0, dcY1_ = 0, dcR_ = 0.999f;
    float tiltLp_ = 0, tiltCoeff_ = 0.03f;
};

class Matrix
{
public:
    void prepare(double procRate, double baseRate);
    void reset();
    void setParams(const ParamValues& v);
    void snapParams();
    // In-place on a proc-rate buffer.
    void process(float* buf, int n) noexcept;
    int routing() const noexcept { return routing_; }

private:
    std::array<MatrixSlot, 4> slots_;
    int routing_ = 0;
    Smoother inTrim_, outTrim_, dry_, balance_;
};

} // namespace additive::dsp
