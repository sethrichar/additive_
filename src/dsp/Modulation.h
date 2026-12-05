// Modulation (SPEC §14): LFOs, the modulation source vector and the 16-slot mod matrix.
// Pure C++: everything here runs on the 16-sample control grid (kControlInterval), never per sample.
#pragma once
#include "dsp/Common.h"
#include "dsp/Params.h"
#include <array>
#include <cstdint>

namespace additive::dsp {

// Order matches ADDITIVE_MOD_SOURCES in Params.h.
enum class ModSrc : uint8_t
{
    None, Env4, Env5, Env6, Lfo1, Lfo2, Lfo3, Velocity, Key, Random,
    ModWheel, PitchBend, Aftertouch, PolyAftertouch, Macro1, Macro2, Macro3, Macro4, Count
};
inline constexpr int kNumModSources = int(ModSrc::Count);
inline constexpr int kNumModSlots = 16;
inline constexpr int kNumLfos = 3;

// Current value of every source for one voice (per-voice and global sources mixed, see Voice::computeModulation).
struct ModSources
{
    std::array<float, size_t(ModSrc::Count)> v{};   // [None] is always 1 (so a "None" Via scales by 1)
    ModSources() noexcept { v[0] = 1.0f; }
    float operator[](ModSrc s) const noexcept { return v[size_t(s)]; }
    float& operator[](ModSrc s) noexcept { return v[size_t(s)]; }
};

// Normalised <-> real value mapping, identical to the plugin's NormalisableRange (JUCE skew convention:
// to0to1 = proportion^skew, from0to1 = proportion^(1/skew)). Modulation is applied in this space so a
// +0.1 offset means "a tenth of the knob" for every destination, log-scaled ones included.
float toNorm(const ParamDef& d, float value) noexcept;
float fromNorm(const ParamDef& d, float norm) noexcept;

// out = base with the 16 slots (read from `base`) applied using `src`. Only modulatable Float
// parameters move; the result is clamped to the parameter's range. out may alias base.
void applyModMatrix(const ParamValues& base, const ModSources& src, ParamValues& out) noexcept;

enum class LfoShape : uint8_t { Sine, Triangle, SawUp, SawDown, Square, SampleHold, SmoothRandom };

struct LfoSettings
{
    LfoShape shape = LfoShape::Sine;
    double rateHz = 1.0;      // free rate
    bool sync = false;
    int division = 10;        // index into ADDITIVE_SYNC_DIVS
    bool poly = false;
    bool retrigger = false;
    float startPhase = 0.0f;  // 0..1 (parameter is degrees)
    float fadeSeconds = 0.0f;
    bool bipolar = true;
};
LfoSettings lfoSettings(const ParamValues& p, int index) noexcept;   // index 0..2
double syncDivisionBeats(int division) noexcept;                     // quarter notes per LFO cycle (4/4)
// Effective cycle rate in Hz for the settings at a tempo.
double lfoRateHz(const LfoSettings& s, double bpm) noexcept;

class LFO
{
public:
    void prepare(double tickRateHz, uint32_t seed) noexcept;
    void setSettings(const LfoSettings& s, double bpm) noexcept;
    // Retrigger: phase to the start phase, fade restarts, random shapes draw fresh values.
    void reset() noexcept;
    // One control tick. hostPhase >= 0 locks the phase to the host's position (tempo sync while playing).
    float tick(double hostPhase = -1.0) noexcept;
    float value() const noexcept { return value_; }
    double phase() const noexcept { return phase_; }
    float shapeAt(double phase) const noexcept;

private:
    void wrapRandom() noexcept;
    LfoSettings s_;
    double tickRate_ = 3000.0, inc_ = 0.0, phase_ = 0.0;
    float value_ = 0.0f, fadeT_ = 0.0f;
    Rng rng_{ 7u };
    float rndPrev_ = 0.0f, rndNext_ = 0.0f;   // S&H / smooth random
};

} // namespace additive::dsp
