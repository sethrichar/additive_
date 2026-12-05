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

} // namespace additive::dsp
