// Master section (SPEC §10, §12, §13): Chord Drive, Squash (3-band up/down compressor), Width and the
// protection limiter. Stereo, base rate (Chord Drive oversamples internally). Pure C++.
#pragma once
#include "dsp/Common.h"
#include "dsp/Params.h"
#include "dsp/Shapers.h"
#include "dsp/Oversampler.h"
#include <array>
#include <vector>

namespace additive::dsp {

// Chord Drive: one saturation stage on the voice sum with its own 4x oversampling (SPEC §10).
class ChordDrive
{
public:
    static constexpr int kOs = 4;
    void prepare(double sampleRate, int maxBlock);
    void reset() noexcept;
    void setParams(const ParamValues& p) noexcept;     // control tick
    void process(float* L, float* R, int n) noexcept;  // exact passthrough when bypassed
    bool bypassed() const noexcept { return bypass_; }
    static DistType typeFor(int cdType) noexcept;      // ADDITIVE_CHORD_TYPES index -> matrix type

private:
    float shape(int ch, float x, float driveDb, float tone) noexcept;
    Interpolator up_[2]; Decimator down_[2];
    std::vector<float> os_[2], base_[2];
    std::array<ShaperState, 2> st_{};
    ShaperParams sp_;
    Smoother drive_, tone_, mix_, out_;
    DistType type_ = DistType::Tape;
    bool bypass_ = true;
    float dcR_ = 0.999f, tiltCoeff_ = 0.03f;
    float dcX1_[2]{}, dcY1_[2]{}, tiltLp_[2]{};
    double sr_ = 48000.0;
    int maxBlock_ = 0;
};

// Squash: 3-band (Linkwitz-Riley 4th order) upward + downward compressor (SPEC §12.1).
// Depth 0 is an exact bypass (DECISIONS #48); above that the wet path fades in over the first 5 %.
class Squash
{
public:
    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    void setParams(const ParamValues& p) noexcept;     // control tick
    void process(float* L, float* R, int n) noexcept;
    bool isPostFx() const noexcept { return post_; }
    // Static curve for tests: gain in dB applied to a band sitting at `levelDb` (steady state).
    static float staticGainDb(float levelDb, float depth, float up, float down) noexcept;

private:
    struct Biquad
    {
        float b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; float z1[2]{}, z2[2]{};
        inline float process(int ch, float x) noexcept { const float y = b0 * x + z1[ch]; z1[ch] = b1 * x - a1 * y + z2[ch]; z2[ch] = b2 * x - a2 * y; return y; }
        void reset() noexcept { z1[0] = z1[1] = z2[0] = z2[1] = 0.0f; }
    };
    static void butterworth(Biquad& b, double sr, double hz, bool highpass) noexcept;
    void updateCrossovers(float lowHz, float highHz) noexcept;
    Biquad lp1a_, lp1b_, hp1a_, hp1b_, lp2a_, lp2b_, hp2a_, hp2b_;
    float xLow_ = 0.0f, xHigh_ = 0.0f;
    struct Band { float env = 0.0f; Smoother trim; };
    std::array<Band, 3> bands_;
    Smoother depth_, inG_, outG_, up_, down_;
    float atk_ = 0.01f, rel_ = 0.001f;
    bool post_ = false;
    double sr_ = 48000.0;
};

// Mid/side width 0..200 % (SPEC §12.2).
class Width
{
public:
    void prepare(double sampleRate) noexcept { w_.setTimeMs(10.0f, sampleRate); w_.snap(1.0f); }
    void setTarget(float width) noexcept { w_.setTarget(width); }
    void snap(float width) noexcept { w_.snap(width); }
    void process(float* L, float* R, int n) noexcept
    {
        for (int i = 0; i < n; ++i)
        {
            const float w = w_.next();
            const float m = 0.5f * (L[i] + R[i]), s = 0.5f * (L[i] - R[i]) * w;
            L[i] = m + s; R[i] = m - s;
        }
    }
private:
    Smoother w_;
};

// Protection limiter (SPEC §13): instant-attack peak limiter at -0.3 dBFS, stereo-linked, 80 ms release,
// plus a hard ceiling so the output can never exceed the threshold. Unity gain below the threshold.
class SafetyLimiter
{
public:
    static constexpr float kThresholdDb = -0.3f;
    void prepare(double sampleRate) noexcept;
    void reset() noexcept { gain_ = 1.0f; }
    void process(float* L, float* R, int n) noexcept;
    float gain() const noexcept { return gain_; }
    static float threshold() noexcept { return dbToGain(kThresholdDb); }
private:
    float gain_ = 1.0f, rel_ = 0.001f;
};

} // namespace additive::dsp
