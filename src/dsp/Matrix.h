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
    inline float process(float x) noexcept
    {
        if (bypass_) return x;
        const float driveDb = drive_.next(), bias = bias_.next(), tone = tone_.next(), mix = mix_.next(), outG = out_.next();
        sp_.driveDb = driveDb; sp_.tone = tone; sp_.bias = bias;
        const float g = driveIsPreGain(type_) ? dbToGain(driveDb) : 1.0f;
        float y = shapeSample(type_, x * g + (biasIsOffset(type_) ? bias : 0.0f), sp_, state_);
        y = dcBlock(y);
        if (toneIsTilt(type_)) y = tilt(y, tone);
        if (autoGain_) y *= autoGainCompensation(type_, driveDb);
        return (x + mix * (y - x)) * outG;
    }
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
    void process(float* buf, int n) noexcept { for (int i = 0; i < n; ++i) buf[i] = processSample(buf[i]); }
    // One proc-rate sample (used by the voice's per-sample loop so the feedback path can be 1 sample).
    inline float processSample(float x0) noexcept
    {
        const float inG = inTrim_.next(), outG = outTrim_.next(), dry = dry_.next(), bal = balance_.next();
        const float x = x0 * inG;
        float y;
        if (allBypassed() && routing_ != 1)
            y = x;                                   // exact passthrough (bypass nulls)
        else switch (routing_)
        {
            default:
            case 0: // Series 1 -> 2 -> 3 -> 4
                y = slots_[3].process(slots_[2].process(slots_[1].process(slots_[0].process(x))));
                break;
            case 1: // Parallel: lanes summed (each slot's Output sets its lane level) + dry
            {
                float sum = dry * x;
                for (auto& s : slots_) if (!s.bypassed()) sum += s.process(x);
                y = sum;
                break;
            }
            case 2: // 2+2: lane A = 1 -> 2, lane B = 3 -> 4, balanced
            {
                const float a = slots_[1].process(slots_[0].process(x));
                const float b = slots_[3].process(slots_[2].process(x));
                y = a * std::min(1.0f, 1.0f - bal) + b * std::min(1.0f, 1.0f + bal);
                break;
            }
        }
        return y * outG;
    }
    int routing() const noexcept { return routing_; }

private:
    bool allBypassed() const noexcept { return slots_[0].bypassed() && slots_[1].bypassed() && slots_[2].bypassed() && slots_[3].bypassed(); }
    std::array<MatrixSlot, 4> slots_;
    int routing_ = 0;
    Smoother inTrim_, outTrim_, dry_, balance_;
};

} // namespace additive::dsp
