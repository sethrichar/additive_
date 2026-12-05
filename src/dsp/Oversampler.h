#pragma once
// Halfband polyphase oversampling (SPEC §7.3). Own implementation, no framework code.
//
// One halfband stage = Kaiser-windowed sinc, odd length, every even tap (except the centre) zero.
// Decimator / Interpolator cascade log2(factor) stages. Design: passband to 0.9 x output Nyquist,
// stopband from 1.1 x output Nyquist, ~100 dB attenuation (K = 32 non-zero taps per side).
#include <vector>
#include <array>
#include <cstddef>
#include <cmath>

namespace additive::dsp {

class HalfbandFilter
{
public:
    static constexpr int kHalfTaps = 32;                 // non-zero taps per side (odd indices 1,3,..,63)
    static constexpr int kLength   = 4 * kHalfTaps - 1;  // 127 taps, centre = 0.5

    HalfbandFilter();
    // Full symmetric impulse response (for tests): h[n], n = 0..kLength-1, centre at kHalfTaps*2-1.
    std::vector<double> impulseResponse() const;
    const std::array<float, kHalfTaps>& oddTaps() const noexcept { return odd_; }
private:
    std::array<float, kHalfTaps> odd_{};                 // h[1], h[3], ..., h[2K-1]
};

// Decimate by 2 using the halfband filter. Stateful; call reset() on discontinuities.
class HalfbandDecimator
{
public:
    void reset() noexcept { hist_.fill(0.0f); pos_ = 0; }
    // in: 2*n samples -> out: n samples.
    void process(const float* in, float* out, int n) noexcept;
private:
    static constexpr int kHist = 256;     // ring buffer (power of two, >= 2 * kLength)
    std::array<float, kHist> hist_{};
    int pos_ = 0;
};

// Interpolate by 2 (zero-stuff + halfband, scaled by 2).
class HalfbandInterpolator
{
public:
    void reset() noexcept { hist_.fill(0.0f); pos_ = 0; }
    // in: n samples -> out: 2*n samples.
    void process(const float* in, float* out, int n) noexcept;
private:
    static constexpr int kHist = 256;
    std::array<float, kHist> hist_{};
    int pos_ = 0;
};

// Cascade for factor 1, 2, 4 or 8.
class Decimator
{
public:
    void prepare(int maxBaseBlock);
    void setFactor(int factor) noexcept { factor_ = factor; reset(); }
    int  factor() const noexcept { return factor_; }
    void reset() noexcept { for (auto& s : stages_) s.reset(); }
    // in: nBase*factor samples -> out: nBase samples. `in` may be modified (used as scratch).
    void process(float* in, float* out, int nBase) noexcept;
private:
    std::array<HalfbandDecimator, 3> stages_;
    std::vector<float> scratch_;
    int factor_ = 1;
};

class Interpolator
{
public:
    void prepare(int maxBaseBlock);
    void setFactor(int factor) noexcept { factor_ = factor; reset(); }
    int  factor() const noexcept { return factor_; }
    void reset() noexcept { for (auto& s : stages_) s.reset(); }
    // in: nBase samples -> out: nBase*factor samples.
    void process(const float* in, float* out, int nBase) noexcept;
private:
    std::array<HalfbandInterpolator, 3> stages_;
    std::vector<float> scratch_;
    int factor_ = 1;
};

// Group delay of a cascade in output (base-rate) samples, for latency reporting.
int oversamplingLatencyBase(int factor) noexcept;

} // namespace additive::dsp
