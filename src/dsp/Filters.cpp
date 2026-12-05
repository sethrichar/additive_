#include "dsp/Filters.h"

namespace additive::dsp {

namespace {
inline float gFor(double fc, double sr) noexcept { return float(std::tan(kPiD * fc / sr)); }
}

// ---- Filter 1 "Scream" ---------------------------------------------------------------------

void ScreamFilter::setControl(double cutoffHz, float res, float driveDb, F1Mode mode, int rampSamples) noexcept
{
    fc_ = clampCutoff(cutoffHz, sr_);
    // Damping k = 2(1 - res): res 1.0 -> k 0 (undamped), res 1.2 -> k -0.4 (negative damping: the
    // diode limiter in the feedback path bounds the growth, so it self-oscillates).
    const float k = 2.0f * (1.0f - std::clamp(res, 0.0f, 1.2f));
    core_.ramp(gFor(fc_, sr_), k, rampSamples);
    drive_.set(driveDb);
    mode_ = mode;
    excite_ = res > 1.0f;
}

float ScreamFilter::process(float x) noexcept
{
    core_.advance();
    x = drive_.process(x);
    if (excite_)
    {
        // Tiny white noise (-114 dBFS) stands in for the thermal noise that starts a real filter
        // oscillating; without it zero state + zero input would stay at exactly zero forever.
        rng_ = rng_ * 1664525u + 1013904223u;
        x += (float(rng_ >> 8) * (1.0f / 16777216.0f) - 0.5f) * 4.0e-6f;
    }
    const float g = core_.g, k = core_.k, d = kDiode;
    float& s1 = core_.s1; float& s2 = core_.s2;
    // ZDF: hp = x - F(bp) - lp, bp = g*hp + s1, lp = g*bp + s2, F(bp) = k*bp + d*(bp - tanh(bp)).
    // => bp*A - g*d*tanh(bp) = g*x - g*s2 + s1,  A = 1 + g^2 + g*k + g*d.  Newton, 3 iterations.
    const float A = 1.0f + g * g + g * k + g * d;
    const float rhs = g * x - g * s2 + s1;
    float bp = rhs / (A - g * d);                       // linear guess (tanh(bp) ~ bp)
    for (int it = 0; it < 3; ++it)
    {
        const float t = fastTanh(bp);
        const float h = bp * A - g * d * t - rhs;
        const float dh = A - g * d * (1.0f - t * t);
        bp -= h / dh;
    }
    const float hp = (bp - s1) / g;
    const float lp = g * bp + s2;
    s1 = 2.0f * bp - s1;
    s2 = 2.0f * lp - s2;
    switch (mode_)
    {
        case F1Mode::HP: return hp;
        case F1Mode::BP: return bp;
        case F1Mode::LP: default: return lp;
    }
}

// ---- Filter 2 "Shape" ----------------------------------------------------------------------

void ShapeFilter::setControl(double cutoffHz, float res, float driveDb, F2Mode mode, int rampSamples) noexcept
{
    fc_ = clampCutoff(cutoffHz, sr_);
    // Resonance capped: k from 2 (res 0) down to kMinDamping (res 1). Always decays.
    const float k = std::max(kMinDamping, 2.0f * (1.0f - 0.95f * clamp01(res)));
    core_.ramp(gFor(fc_, sr_), k, rampSamples);
    drive_.set(driveDb);
    mode_ = mode;
}

float ShapeFilter::process(float x) noexcept
{
    core_.advance();
    x = drive_.process(x);
    const float g = core_.g, k = core_.k;
    float& s1 = core_.s1; float& s2 = core_.s2;
    const float hp = (x - (k + g) * s1 - s2) / (1.0f + g * k + g * g);
    const float bp = g * hp + s1;
    const float lp = g * bp + s2;
    s1 = 2.0f * bp - s1;
    s2 = 2.0f * lp - s2;
    switch (mode_)
    {
        case F2Mode::BP: return bp;
        case F2Mode::LP: return lp;
        case F2Mode::Notch: return hp + lp;
        case F2Mode::HP: default: return hp;
    }
}

} // namespace additive::dsp
