#pragma once
// Morph oscillator, sub oscillator and noise generator (SPEC §5).
#include "dsp/Common.h"
#include "dsp/Wavetable.h"

namespace additive::dsp {

// Oscillator band-limiting always uses the BASE sample rate's Nyquist, so the oscillator
// output is identical whatever the matrix oversampling factor (see DECISIONS.md).
class MorphOsc
{
public:
    void reset(double phase = 0.0) noexcept { phase_ = phase; }
    void setRates(double procRate, double baseNyquist) noexcept { procRate_ = procRate; baseNyq_ = baseNyquist; }
    void setFreq(double hz) noexcept
    {
        inc_ = hz / procRate_;
        mip_ = WaveSet::mipForFreq(hz, baseNyq_ * 0.98);
    }
    // Render one sample at `shape` (0..1), advancing phase.
    inline float next(float shape) noexcept
    {
        const auto& t = MorphTable::instance();
        const float fpos = MorphTable::shapeToFramePos(shape);
        int f0 = int(fpos);
        if (f0 >= MorphTable::kFrames - 1) f0 = MorphTable::kFrames - 2;
        const float frac = fpos - float(f0);
        const float a = t.read(f0, mip_, phase_);
        const float b = t.read(f0 + 1, mip_, phase_);
        advance();
        return a + frac * (b - a);
    }
    double phase() const noexcept { return phase_; }

private:
    inline void advance() noexcept { phase_ += inc_; if (phase_ >= 1.0) phase_ -= 1.0; if (phase_ < 0.0) phase_ += 1.0; }
    double phase_ = 0.0, inc_ = 0.0, procRate_ = 48000.0, baseNyq_ = 24000.0;
    int mip_ = 0;
};

// Sub: follows Osc 1 pitch one or two octaves down; shape crossfades sine -> square.
class SubOsc
{
public:
    void reset(double phase = 0.0) noexcept { phase_ = phase; }
    void setRates(double procRate, double baseNyquist) noexcept { procRate_ = procRate; baseNyq_ = baseNyquist; }
    void setFreq(double hz) noexcept { inc_ = hz / procRate_; mip_ = WaveSet::mipForFreq(hz, baseNyq_ * 0.98); }
    inline float next(float shape) noexcept
    {
        const auto& t = MorphTable::instance();
        const float s = t.read(0, mip_, phase_);
        const float q = t.square().read(0, mip_, phase_);
        phase_ += inc_; if (phase_ >= 1.0) phase_ -= 1.0;
        return s + shape * (q - s);
    }
private:
    double phase_ = 0.0, inc_ = 0.0, procRate_ = 48000.0, baseNyq_ = 24000.0;
    int mip_ = 0;
};

// White / pink noise. Pink uses Paul Kellet's economy filter (±0.5 dB above ~10 Hz).
class NoiseGen
{
public:
    explicit NoiseGen(uint32_t seed = 12345u) noexcept : rng_(seed) {}
    void seed(uint32_t s) noexcept { rng_ = Rng(s); b0_ = b1_ = b2_ = 0.0f; }
    inline float white() noexcept { return rng_.nextBipolar(); }
    inline float pink() noexcept
    {
        const float w = white();
        b0_ = 0.99765f * b0_ + w * 0.0990460f;
        b1_ = 0.96300f * b1_ + w * 0.2965164f;
        b2_ = 0.57000f * b2_ + w * 1.0526913f;
        return (b0_ + b1_ + b2_ + w * 0.1848f) * 0.25f;
    }
    inline float next(bool pinkMode) noexcept { return pinkMode ? pink() : white(); }
private:
    Rng rng_;
    float b0_ = 0, b1_ = 0, b2_ = 0;
};

} // namespace additive::dsp
