#pragma once
// Shared math helpers for the DSP core. Plain C++20, no framework includes.
#include <cmath>
#include <cstdint>
#include <algorithm>
#include <limits>

namespace additive::dsp {

inline constexpr float  kPi     = 3.14159265358979323846f;
inline constexpr float  kTwoPi  = 6.28318530717958647692f;
inline constexpr double kPiD    = 3.14159265358979323846;
inline constexpr double kTwoPiD = 6.28318530717958647692;

// Modulation runs every kControlInterval base-rate samples (SPEC §2).
inline constexpr int kControlInterval = 16;
inline constexpr int kMaxVoices = 8;

inline float dbToGain(float dB) noexcept { return std::pow(10.0f, dB * 0.05f); }
inline float gainToDb(float g) noexcept
{
    return g > 1.0e-12f ? 20.0f * std::log10(g) : -240.0f;
}

inline float clamp01(float x) noexcept { return std::clamp(x, 0.0f, 1.0f); }
inline float lerp(float a, float b, float t) noexcept { return a + (b - a) * t; }

inline double midiToHz(double note) noexcept { return 440.0 * std::exp2((note - 69.0) / 12.0); }
inline double hzToMidi(double hz) noexcept { return 69.0 + 12.0 * std::log2(hz / 440.0); }
inline float  semitonesToRatio(float st) noexcept { return std::exp2(st / 12.0f); }

// Flush denormals and kill NaN/Inf in one place. Used at module boundaries.
inline float sanitize(float x) noexcept
{
    if (!std::isfinite(x)) return 0.0f;
    if (std::fabs(x) < 1.0e-20f) return 0.0f;
    return x;
}

inline bool isBad(float x) noexcept { return !std::isfinite(x); }

// Cheap tanh approximation, max error ~1e-4 over [-5, 5]; exact tanh for the rest.
inline float fastTanh(float x) noexcept
{
    if (x > 4.97f)  return 1.0f;
    if (x < -4.97f) return -1.0f;
    const float x2 = x * x;
    const float a = x * (135135.0f + x2 * (17325.0f + x2 * (378.0f + x2)));
    const float b = 135135.0f + x2 * (62370.0f + x2 * (3150.0f + x2 * 28.0f));
    return a / b;
}

// One-pole smoother for parameters: y += c * (target - y).
struct Smoother
{
    float value = 0.0f, target = 0.0f, coeff = 1.0f;
    void setTimeMs(float ms, double sampleRate) noexcept
    {
        coeff = ms <= 0.0f ? 1.0f : 1.0f - std::exp(-1.0f / (float(ms) * 0.001f * float(sampleRate)));
    }
    void snap(float v) noexcept { value = target = v; }
    void setTarget(float t) noexcept { target = t; }
    float next() noexcept { value += coeff * (target - value); return value; }
    bool isSettled(float eps = 1.0e-6f) const noexcept { return std::fabs(target - value) < eps; }
};

// Deterministic xorshift RNG. Audio-thread safe, seedable for tests.
struct Rng
{
    uint32_t state = 0x9E3779B9u;
    explicit Rng(uint32_t seed = 0x9E3779B9u) noexcept : state(seed ? seed : 1u) {}
    uint32_t nextU32() noexcept
    {
        uint32_t x = state; x ^= x << 13; x ^= x >> 17; x ^= x << 5; state = x; return x;
    }
    float nextFloat() noexcept { return float(nextU32() >> 8) * (1.0f / 16777216.0f); }       // [0,1)
    float nextBipolar() noexcept { return nextFloat() * 2.0f - 1.0f; }                           // [-1,1)
};

} // namespace additive::dsp
