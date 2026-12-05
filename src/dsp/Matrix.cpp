#include "dsp/Matrix.h"

namespace additive::dsp {

// ---- slot ---------------------------------------------------------------------

void MatrixSlot::prepare(double procRate, double baseRate)
{
    sp_.sampleRate = procRate; sp_.baseRate = baseRate;
    // DC blocker ~5 Hz; tilt pivot ~1 kHz.
    dcR_ = 1.0f - float(2.0 * kPiD * 5.0 / procRate);
    tiltCoeff_ = 1.0f - std::exp(-float(2.0 * kPiD * 1000.0 / procRate));
    for (auto* s : { &drive_, &bias_, &tone_, &mix_, &out_ }) s->setTimeMs(5.0f, procRate);
    reset();
}

void MatrixSlot::reset()
{
    state_.reset();
    dcX1_ = dcY1_ = 0.0f; tiltLp_ = 0.0f;
}

void MatrixSlot::setParams(const ParamValues& v, P base, bool autoGain)
{
    const size_t b = size_t(base);
    const DistType newType = DistType(std::clamp(int(v[b] + 0.5f), 0, int(DistType::Count) - 1));
    if (newType != type_) { type_ = newType; state_.reset(); }
    drive_.setTarget(v[b + 1]);
    bias_.setTarget(v[b + 2]);
    tone_.setTarget(v[b + 3]);
    mix_.setTarget(v[b + 4]);
    out_.setTarget(dbToGain(v[b + 5]));
    bypass_ = v[b + 6] >= 0.5f;
    for (int i = 0; i < 7; ++i) sp_.cheb[size_t(i)] = v[b + 7 + size_t(i)];
    autoGain_ = autoGain;
}

void MatrixSlot::snapParams()
{
    for (auto* s : { &drive_, &bias_, &tone_, &mix_, &out_ }) s->snap(s->target);
}

inline float MatrixSlot::process(float x) noexcept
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

// ---- matrix -------------------------------------------------------------------

void Matrix::prepare(double procRate, double baseRate)
{
    for (auto& s : slots_) s.prepare(procRate, baseRate);
    for (auto* s : { &inTrim_, &outTrim_, &dry_, &balance_ }) s->setTimeMs(5.0f, procRate);
    reset();
}

void Matrix::reset() { for (auto& s : slots_) s.reset(); }

void Matrix::setParams(const ParamValues& v)
{
    routing_ = pi(v, P::mx_routing);
    inTrim_.setTarget(dbToGain(pf(v, P::mx_in_trim)));
    outTrim_.setTarget(dbToGain(pf(v, P::mx_out_trim)));
    dry_.setTarget(pf(v, P::mx_dry));
    balance_.setTarget(pf(v, P::mx_balance));
    const bool ag = pb(v, P::mx_autogain);
    for (int i = 0; i < 4; ++i) slots_[size_t(i)].setParams(v, offsetParam(P::mx1_type, i, kSlotStride), ag);
}

void Matrix::snapParams()
{
    for (auto* s : { &inTrim_, &outTrim_, &dry_, &balance_ }) s->snap(s->target);
    for (auto& s : slots_) s.snapParams();
}

void Matrix::process(float* buf, int n) noexcept
{
    const bool allBypassed = slots_[0].bypassed() && slots_[1].bypassed() && slots_[2].bypassed() && slots_[3].bypassed();
    for (int i = 0; i < n; ++i)
    {
        const float inG = inTrim_.next(), outG = outTrim_.next(), dry = dry_.next(), bal = balance_.next();
        const float x = buf[i] * inG;
        float y;
        if (allBypassed && routing_ != 1)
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
        buf[i] = y * outG;
    }
}

} // namespace additive::dsp
