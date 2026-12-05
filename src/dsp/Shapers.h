#pragma once
// Distortion types (SPEC §7.4). Each type is a per-sample function with a small per-slot state.
// Types 11-13 (signature) and 14 (Console) are stubs until M4/M5; they must still be bounded.
#include "dsp/Common.h"
#include <array>

namespace additive::dsp {

enum class DistType : int
{
    Tape = 0, HardClip, Tube, OpAmp, Transformer, Wavefolder, Rectifier, Chebyshev, SineShaper, Crush,
    Crossover, SelfWarp, Sag, Console, Count
};

// Per-slot state for the stateful types. Reset on voice start.
struct ShaperState
{
    // Chebyshev peak follower
    float chebPeak = 0.0f; int chebHold = 0;
    // Crush sample-hold
    float crushHold = 0.0f; int crushCount = 0;
    // Op-Amp slew limiter
    float slewY = 0.0f;
    // Transformer memory
    float xfLow = 0.0f, xfHyst = 0.0f;
    // Sag envelope follower
    float sagEnv = 0.0f;
    // Self-Warp delay line (short)
    std::array<float, 64> warpBuf{}; int warpPos = 0; float warpLp = 0.0f;
    void reset() noexcept { *this = ShaperState{}; }
};

struct ShaperParams
{
    float tone = 0.0f;                 // -1..1, meaning depends on type
    float bias = 0.0f;                 // -1..1 (already added before the shaper for most types)
    float driveDb = 0.0f;              // raw drive in dB (Chebyshev / Crush interpret it directly)
    std::array<float, 7> cheb{};       // H2..H8
    double sampleRate = 192000.0;      // processing rate
    double baseRate = 48000.0;
};

// Core transfer. `x` already has drive gain and bias applied (except for types that interpret drive directly).
float shapeSample(DistType type, float x, const ShaperParams& p, ShaperState& s) noexcept;

// Whether the type uses the slot's Tone as a post tilt filter (true) or for its own meaning (false).
constexpr bool toneIsTilt(DistType t) noexcept
{
    switch (t)
    {
        case DistType::OpAmp: case DistType::Chebyshev: case DistType::Crush: case DistType::Rectifier:
        case DistType::Crossover: case DistType::SelfWarp: case DistType::Sag: return false;
        default: return true;
    }
}
// Whether drive is applied as pre-gain (false for Chebyshev, which uses it as intensity).
constexpr bool driveIsPreGain(DistType t) noexcept { return t != DistType::Chebyshev; }

// Auto-gain compensation (linear) for `type` at `driveDb`, measured once per process with a 0.5-peak sine.
float autoGainCompensation(DistType type, float driveDb) noexcept;

} // namespace additive::dsp
