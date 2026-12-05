#include "console/Console.h"
#include <algorithm>

namespace console {

namespace {
constexpr float kPi = 3.14159265358979f;

inline float softTanh(float x) noexcept
{
    // Rational tanh approximation, monotonic, |y| < 1.
    const float x2 = x * x;
    return std::clamp(x * (27.0f + x2) / (27.0f + 9.0f * x2), -1.0f, 1.0f);
}

// Transformer core model: the band below `fc` is driven `lfGain` times harder into a soft limiter
// than the rest, so saturation rises as frequency falls. A small direction-dependent offset on the
// LF band gives a light hysteresis loop.
inline float transformer(float x, float& low, float& prevLow, float a, float lfGain, float hyst) noexcept
{
    low += a * (x - low);
    const float dir = softTanh(50.0f * (low - prevLow));
    prevLow = low;
    const float lowH = low - hyst * dir;
    const float sat = softTanh(lfGain * lowH) / lfGain;
    return (x - low) + sat;
}
} // namespace

float preampSample(float x, PreampState& s, double sampleRate) noexcept
{
    const float aIn  = 1.0f - std::exp(-2.0f * kPi * 120.0f / float(sampleRate));
    const float aOut = 1.0f - std::exp(-2.0f * kPi * 60.0f  / float(sampleRate));
    // 1. input transformer: LF-heavy, light hysteresis
    float y = transformer(x, s.inLow, s.inPrevLow, aIn, 3.0f, 0.02f);
    // 2. class-A single-ended stage: asymmetric transfer (even harmonics), soft rails
    y = softTanh(y + 0.18f * y * y);
    // 3. output transformer: gentler LF saturation, no hysteresis
    float dummy = s.outLow;
    y = transformer(y, s.outLow, dummy, aOut, 1.5f, 0.0f);
    return y;
}

} // namespace console
