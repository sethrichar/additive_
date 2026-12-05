// FX section (SPEC §11): Chorus -> Delay -> Reverb, stereo at the base rate. Every unit has Bypass (exact
// passthrough) and Mix (out = dry + mix * wet, so Mix 0 nulls bit-exactly). Pure C++, no allocation in process.
#pragma once
#include "dsp/Common.h"
#include "dsp/Params.h"
#include <array>
#include <vector>

namespace additive::dsp {

// Fractional delay line (linear interpolation). Length fixed at prepare().
class DelayLine
{
public:
    void prepare(int maxSamples);
    void reset() noexcept { std::fill(buf_.begin(), buf_.end(), 0.0f); pos_ = 0; }
    inline void write(float x) noexcept { buf_[size_t(pos_)] = x; pos_ = (pos_ + 1) % size_; }
    // Sample `delay` samples ago (delay >= 1, fractional), relative to the sample about to be written.
    inline float read(float delay) const noexcept
    {
        const float d = std::min(std::max(delay, 1.0f), float(size_ - 2));
        const int di = int(d); const float fr = d - float(di);
        int i0 = pos_ - di; if (i0 < 0) i0 += size_;
        int i1 = i0 - 1; if (i1 < 0) i1 += size_;
        return buf_[size_t(i0)] + fr * (buf_[size_t(i1)] - buf_[size_t(i0)]);
    }
    inline float readInt(int delay) const noexcept { int i = pos_ - std::min(std::max(delay, 1), size_ - 1); if (i < 0) i += size_; return buf_[size_t(i)]; }
    int size() const noexcept { return size_; }
private:
    std::vector<float> buf_; int size_ = 1, pos_ = 0;
};

// Two-button bucket-brigade style chorus (SPEC §11): modes I / II / I+II, stereo (right LFO inverted),
// BBD high-frequency rolloff, optional hiss.
class Chorus
{
public:
    void prepare(double sampleRate, int maxBlock);
    void reset() noexcept;
    void setParams(const ParamValues& p) noexcept;
    void process(float* L, float* R, int n) noexcept;
    bool bypassed() const noexcept { return bypass_; }
private:
    DelayLine dl_[2];
    Smoother mix_, rate_, depth_;
    float phase_ = 0.0f, lp_[2]{}, lpCoeff_ = 0.5f;
    Rng rng_{ 4242u };
    bool bypass_ = true, hiss_ = false;
    double sr_ = 48000.0;
};

// Delay (SPEC §11): BBD (darker repeats, longer = darker) / Tape (wow & flutter, loop saturation), time
// 1 ms - 2 s or tempo-synced, feedback 0-110 % saturated in the loop, tone, ping-pong.
class Delay
{
public:
    void prepare(double sampleRate, int maxBlock);
    void reset() noexcept;
    void setParams(const ParamValues& p, double bpm) noexcept;
    void process(float* L, float* R, int n) noexcept;
    bool bypassed() const noexcept { return bypass_; }
    float currentTimeSamples() const noexcept { return timeCur_; }
    static double timeMsFor(const ParamValues& p, double bpm) noexcept;
private:
    DelayLine dl_[2];
    Smoother mix_, fb_, tone_;
    float timeTarget_ = 1.0f, timeCur_ = 1.0f, timeSlew_ = 0.001f;
    float lpCoeff_ = 0.5f, lp_[2]{}, tiltLp_[2]{}, tiltCoeff_ = 0.1f, hp_[2]{}, hpCoeff_ = 0.01f;
    float wowPhase_ = 0.0f, flutterPhase_ = 0.0f, wowDepth_ = 0.0f;
    bool bypass_ = true, tape_ = false, pingpong_ = false, snapTime_ = true;
    double sr_ = 48000.0;
};

// Reverb (SPEC §11): Plate (Dattorro 1997 topology) / Spring (dispersive allpass chains).
class Reverb
{
public:
    void prepare(double sampleRate, int maxBlock);
    void reset() noexcept;
    void setParams(const ParamValues& p) noexcept;
    void process(float* L, float* R, int n) noexcept;
    bool bypassed() const noexcept { return bypass_; }
    bool spring() const noexcept { return spring_; }

private:
    // --- plate ---
    struct Allpass
    {
        DelayLine dl; float g = 0.5f; int len = 1;
        inline float process(float x, float modDelay) noexcept
        {
            const float d = dl.read(modDelay); const float v = x - g * d; dl.write(v); return d + g * v;
        }
    };
    float plateHalf(int half, float in, float decayG) noexcept;
    void plateLengths() noexcept;
    DelayLine pre_;
    Allpass inAp_[4], tankAp_[4];   // tank: [0] mod L, [1] L, [2] mod R, [3] R
    DelayLine tankDl_[4];           // 4453, 3720 (L) / 4217, 3163 (R) scaled
    float tankLp_[2]{}, bwLp_ = 0.0f, modPhase_ = 0.0f;
    float ySt_[2]{};                // cross-coupled tank state
    int lenScaled_[4]{};            // tank delay lengths after size scaling
    float sizeCur_ = -1.0f;
    // --- spring ---
    static constexpr int kChain = 60;
    struct Spring { DelayLine loop; float ap[kChain]{}; float lp = 0.0f, lenSamples = 1000.0f, apCoeff = 0.5f, state = 0.0f; };
    Spring spring_s_[2];
    // --- common ---
    Smoother mix_, damp_, decayG_, drip_;
    float tension_ = 0.5f;
    bool bypass_ = true, spring_ = false;
    double sr_ = 48000.0; float scale_ = 1.0f;
    float predelaySamples_ = 1.0f, rt60_ = 2.0f, size_ = 0.5f;
};

} // namespace additive::dsp
