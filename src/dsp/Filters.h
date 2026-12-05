#pragma once
// Per-voice filters (SPEC §9). Both are zero-delay-feedback (TPT) 2-pole state-variable cores
// running at the processing (oversampled) rate, with coefficients interpolated per sample between
// control ticks so cutoff sweeps are zipper-free.
//   Filter 1 "Scream": diode-limited resonance feedback, self-oscillates above res ~1.0 (LP/HP/BP).
//   Filter 2 "Shape":  clean SVF, resonance capped so it never self-oscillates (HP/BP/LP/Notch).
#include "dsp/Common.h"
#include <cstdint>

namespace additive::dsp {

enum class F1Mode : int { LP = 0, HP, BP };
enum class F2Mode : int { HP = 0, BP, LP, Notch };

// Cutoff clamp (SPEC: below 0.45 x the processing rate).
inline double clampCutoff(double hz, double procRate) noexcept { return std::clamp(hz, 20.0, 0.45 * procRate); }

// Shared TPT core state with linear per-sample interpolation of g (tan(pi fc/fs)) and k (damping).
struct SvfCore
{
    float g = 0.01f, k = 2.0f;
    float gStep = 0.0f, kStep = 0.0f;
    int   rampLeft = 0;
    float s1 = 0.0f, s2 = 0.0f;          // integrator states (bp, lp)
    void reset() noexcept { s1 = s2 = 0.0f; }
    void snap(float gT, float kT) noexcept { g = gT; k = kT; gStep = kStep = 0.0f; rampLeft = 0; }
    void ramp(float gT, float kT, int samples) noexcept
    {
        if (samples <= 0) { snap(gT, kT); return; }
        gStep = (gT - g) / float(samples); kStep = (kT - k) / float(samples); rampLeft = samples;
    }
    inline void advance() noexcept
    {
        if (rampLeft > 0) { g += gStep; k += kStep; if (--rampLeft == 0) gStep = kStep = 0.0f; }
    }
};

// Input drive stage shared by both filters: 0 dB is exactly linear; the soft clip blends in over
// the first 3 dB of Drive so the control is continuous.
struct DriveStage
{
    float gain = 1.0f, blend = 0.0f;
    void set(float driveDb) noexcept { gain = dbToGain(driveDb); blend = clamp01(driveDb / 3.0f); }
    inline float process(float x) const noexcept
    {
        if (blend <= 0.0f) return x;
        const float xd = x * gain;
        return xd - blend * (xd - fastTanh(xd));
    }
};

class ScreamFilter
{
public:
    static constexpr float kDiode = 1.0f;     // strength of the diode limiter in the feedback path
    void prepare(double procRate) noexcept { sr_ = procRate; reset(); }
    void reset() noexcept { core_.reset(); rng_ = 0x9E3779B9u; }
    // Control-rate update. `rampSamples` = proc-rate samples until the next tick (0 = snap).
    void setControl(double cutoffHz, float res, float driveDb, F1Mode mode, int rampSamples) noexcept;
    float process(float x) noexcept;
    double cutoffHz() const noexcept { return fc_; }
private:
    double sr_ = 48000.0, fc_ = 20000.0;
    SvfCore core_;
    DriveStage drive_;
    F1Mode mode_ = F1Mode::LP;
    bool excite_ = false;                     // res > 1: inject -114 dB noise so self-oscillation can start
    uint32_t rng_ = 0x9E3779B9u;
};

class ShapeFilter
{
public:
    static constexpr float kMinDamping = 0.1f;   // resonance cap: Q <= 10, never self-oscillates
    void prepare(double procRate) noexcept { sr_ = procRate; reset(); }
    void reset() noexcept { core_.reset(); }
    void setControl(double cutoffHz, float res, float driveDb, F2Mode mode, int rampSamples) noexcept;
    float process(float x) noexcept;
    double cutoffHz() const noexcept { return fc_; }
private:
    double sr_ = 48000.0, fc_ = 20.0;
    SvfCore core_;
    DriveStage drive_;
    F2Mode mode_ = F2Mode::HP;
};

} // namespace additive::dsp
