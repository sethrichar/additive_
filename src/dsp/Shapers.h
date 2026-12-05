#pragma once
// Distortion types (SPEC §7.4). Each type is a per-sample function with a small per-slot state.
// Type 14 (Console) uses the console module's preamp nonlinearity (full channel lands at M5).
#include "dsp/Common.h"
#include "console/Console.h"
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
    // Op-Amp slew limiter output
    float slewY = 0.0f;
    // Transformer: LF band and previous LF value (hysteresis direction)
    float xfLow = 0.0f, xfPrevLow = 0.0f;
    // Sag envelope follower
    float sagEnv = 0.0f;
    // Self-Warp: short delay line (proc-rate samples), modulator pre-filter
    static constexpr int kWarp = 512;
    std::array<float, kWarp> warpBuf{}; int warpPos = 0; float warpLp = 0.0f;
    // Console preamp
    console::PreampState consoleSt;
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
        case DistType::Crossover: case DistType::SelfWarp: case DistType::Sag:
            return false;
        case DistType::Tape: case DistType::HardClip: case DistType::Tube: case DistType::Transformer:
        case DistType::Wavefolder: case DistType::SineShaper: case DistType::Console: case DistType::Count:
        default:
            return true;
    }
}
// Whether drive is applied as pre-gain. False where Drive has its own meaning:
// Chebyshev = intensity, Crossover = gap width, Self-Warp = modulation depth.
constexpr bool driveIsPreGain(DistType t) noexcept
{
    return t != DistType::Chebyshev && t != DistType::Crossover && t != DistType::SelfWarp;
}
// Whether Bias is added to the input as a DC offset (false for Self-Warp, where Bias = asymmetry
// of the self-modulation and is read from ShaperParams instead).
constexpr bool biasIsOffset(DistType t) noexcept { return t != DistType::SelfWarp; }

// Auto-gain compensation (linear) for `type` at `driveDb`, measured once per process with a 0.5-peak sine.
float autoGainCompensation(DistType type, float driveDb) noexcept;

} // namespace additive::dsp
