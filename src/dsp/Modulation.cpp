#include "dsp/Modulation.h"
#include <algorithm>
#include <cmath>

namespace additive::dsp {

float toNorm(const ParamDef& d, float value) noexcept
{
    const float span = d.max - d.min;
    if (span <= 0.0f) return 0.0f;
    const float p = std::clamp((value - d.min) / span, 0.0f, 1.0f);
    return (d.skew != 1.0f && p > 0.0f) ? std::pow(p, d.skew) : p;
}

float fromNorm(const ParamDef& d, float norm) noexcept
{
    const float p = std::clamp(norm, 0.0f, 1.0f);
    const float q = (d.skew != 1.0f && p > 0.0f) ? std::pow(p, 1.0f / d.skew) : p;
    return d.min + (d.max - d.min) * q;
}

void applyModMatrix(const ParamValues& base, const ModSources& src, ParamValues& out) noexcept
{
    if (&out != &base) out = base;
    // Offsets accumulate in normalised space per destination, then each touched destination is mapped once.
    std::array<float, kNumModSlots> delta{}; std::array<uint16_t, kNumModSlots> dst{}; int touched = 0;
    for (int slot = 0; slot < kNumModSlots; ++slot)
    {
        const size_t b = size_t(offsetParam(P::mod1_src, slot, kModStride));
        const int s = int(base[b] + 0.5f), via = int(base[b + 3] + 0.5f);
        const float amount = base[b + 2];
        const int d = int(base[b + 1] + 0.5f);
        if (s <= 0 || s >= kNumModSources || amount == 0.0f || d < 0 || d >= int(kNumParams)) continue;
        const ParamDef& def_ = kParamDefs[size_t(d)];
        if (!def_.modulatable || def_.kind != PKind::Float) continue;
        const float viaV = (via > 0 && via < kNumModSources) ? src.v[size_t(via)] : 1.0f;
        const float x = amount * src.v[size_t(s)] * viaV;
        int k = 0; while (k < touched && dst[size_t(k)] != uint16_t(d)) ++k;
        if (k == touched) { dst[size_t(k)] = uint16_t(d); delta[size_t(k)] = 0.0f; ++touched; }
        delta[size_t(k)] += x;
    }
    for (int k = 0; k < touched; ++k)
    {
        const ParamDef& def_ = kParamDefs[dst[size_t(k)]];
        out[dst[size_t(k)]] = fromNorm(def_, toNorm(def_, base[dst[size_t(k)]]) + delta[size_t(k)]);
    }
}

LfoSettings lfoSettings(const ParamValues& p, int index) noexcept
{
    LfoSettings s;
    const size_t b = size_t(offsetParam(P::lfo1_shape, index, kLfoStride));
    s.shape = LfoShape(std::clamp(int(p[b] + 0.5f), 0, 6));
    s.rateHz = double(p[b + 1]);
    s.sync = p[b + 2] >= 0.5f;
    s.division = std::clamp(int(p[b + 3] + 0.5f), 0, 23);
    s.poly = p[b + 4] >= 0.5f;
    s.retrigger = p[b + 5] >= 0.5f;
    s.startPhase = std::clamp(p[b + 6] / 360.0f, 0.0f, 1.0f);
    s.fadeSeconds = std::max(0.0f, p[b + 7]);
    s.bipolar = p[b + 8] >= 0.5f;
    return s;
}

double syncDivisionBeats(int division) noexcept
{
    // "1/64|1/64T|1/32|1/32T|1/16|1/16T|1/16D|1/8|1/8T|1/8D|1/4|1/4T|1/4D|1/2|1/2T|1/2D|1 bar|1 barT|1 barD|2 bars|3 bars|4 bars|6 bars|8 bars"
    static constexpr double beats[24] = {
        0.0625, 0.0625 * 2.0 / 3.0, 0.125, 0.125 * 2.0 / 3.0, 0.25, 0.25 * 2.0 / 3.0, 0.375,
        0.5, 0.5 * 2.0 / 3.0, 0.75, 1.0, 2.0 / 3.0, 1.5, 2.0, 4.0 / 3.0, 3.0,
        4.0, 8.0 / 3.0, 6.0, 8.0, 12.0, 16.0, 24.0, 32.0 };
    return beats[std::clamp(division, 0, 23)];
}

double lfoRateHz(const LfoSettings& s, double bpm) noexcept
{
    if (!s.sync) return s.rateHz;
    return (std::max(1.0, bpm) / 60.0) / syncDivisionBeats(s.division);
}

void LFO::prepare(double tickRateHz, uint32_t seed) noexcept
{
    tickRate_ = tickRateHz; rng_ = Rng(seed);
    phase_ = s_.startPhase; fadeT_ = 0.0f; value_ = 0.0f;
    rndPrev_ = rng_.nextBipolar(); rndNext_ = rng_.nextBipolar();
}

void LFO::setSettings(const LfoSettings& s, double bpm) noexcept
{
    s_ = s;
    inc_ = lfoRateHz(s, bpm) / tickRate_;
}

void LFO::reset() noexcept
{
    phase_ = s_.startPhase; fadeT_ = 0.0f;
    rndPrev_ = rng_.nextBipolar(); rndNext_ = rng_.nextBipolar();
    value_ = shapeAt(phase_) * (s_.fadeSeconds > 0.0f ? 0.0f : 1.0f);
    if (!s_.bipolar) value_ = 0.5f * (value_ + 1.0f) * (s_.fadeSeconds > 0.0f ? 0.0f : 1.0f);
}

void LFO::wrapRandom() noexcept { rndPrev_ = rndNext_; rndNext_ = rng_.nextBipolar(); }

float LFO::shapeAt(double ph) const noexcept
{
    const float p = float(ph - std::floor(ph));
    switch (s_.shape)
    {
        default:
        case LfoShape::Sine:     return std::sin(2.0f * kPi * p);
        case LfoShape::Triangle: return p < 0.25f ? 4.0f * p : (p < 0.75f ? 2.0f - 4.0f * p : 4.0f * p - 4.0f);
        case LfoShape::SawUp:    return 2.0f * p - 1.0f;
        case LfoShape::SawDown:  return 1.0f - 2.0f * p;
        case LfoShape::Square:   return p < 0.5f ? 1.0f : -1.0f;
        case LfoShape::SampleHold:   return rndPrev_;
        case LfoShape::SmoothRandom: return rndPrev_ + (rndNext_ - rndPrev_) * (0.5f - 0.5f * std::cos(kPi * p));
    }
}

float LFO::tick(double hostPhase) noexcept
{
    double next;
    if (hostPhase >= 0.0) next = hostPhase + double(s_.startPhase);   // locked to the host grid
    else next = phase_ + inc_;
    // Random shapes draw a new value every time the phase wraps (host-locked or free-running).
    if (std::floor(next) != std::floor(phase_) || (hostPhase >= 0.0 && next - std::floor(next) < phase_ - std::floor(phase_) && inc_ > 0.0 && std::fabs(next - phase_) > 0.5))
        wrapRandom();
    phase_ = next - std::floor(next);
    float v = shapeAt(phase_);
    if (s_.fadeSeconds > 0.0f)
    {
        fadeT_ = std::min(fadeT_ + 1.0f / float(tickRate_), s_.fadeSeconds);
        v *= fadeT_ / s_.fadeSeconds;
    }
    value_ = s_.bipolar ? v : 0.5f * (v + 1.0f);
    if (!s_.bipolar && s_.fadeSeconds > 0.0f) value_ = 0.5f * (shapeAt(phase_) + 1.0f) * (fadeT_ / s_.fadeSeconds);
    return value_;
}

} // namespace additive::dsp
