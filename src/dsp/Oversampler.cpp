#include "dsp/Oversampler.h"
#include "dsp/Common.h"
#include <algorithm>
#include <cstring>

namespace additive::dsp {

namespace {
double besselI0(double x)
{
    double sum = 1.0, term = 1.0;
    const double y = x * x / 4.0;
    for (int k = 1; k < 60; ++k) { term *= y / double(k * k); sum += term; if (term < 1e-14 * sum) break; }
    return sum;
}
}

HalfbandFilter::HalfbandFilter()
{
    // Ideal halfband: h[n] = sin(pi n / 2) / (pi n) for odd n; Kaiser beta ~ 9.5 (~100 dB).
    const double beta = 9.5;
    const int N = kLength;                       // 127
    const int M = (N - 1) / 2;                   // 63 = centre index
    const double i0b = besselI0(beta);
    for (int k = 0; k < kHalfTaps; ++k)
    {
        const int n = 2 * k + 1;                 // odd offsets from centre
        const double sinc = std::sin(kPiD * 0.5 * n) / (kPiD * n);
        const double r = double(n) / double(M);
        const double w = besselI0(beta * std::sqrt(std::max(0.0, 1.0 - r * r))) / i0b;
        odd_[size_t(k)] = float(sinc * w);
    }
    // Normalise so DC gain is exactly 1: centre tap 0.5 + 2 * sum(odd) = 1  =>  sum(odd) = 0.25.
    double s = 0.0; for (float v : odd_) s += v;
    const float norm = float(0.25 / s);
    for (auto& v : odd_) v *= norm;
}

std::vector<double> HalfbandFilter::impulseResponse() const
{
    std::vector<double> h(size_t(kLength), 0.0);
    const int M = (kLength - 1) / 2;
    h[size_t(M)] = 0.5;
    for (int k = 0; k < kHalfTaps; ++k) { const int n = 2 * k + 1; h[size_t(M + n)] = odd_[size_t(k)]; h[size_t(M - n)] = odd_[size_t(k)]; }
    return h;
}

static const HalfbandFilter& filterInstance() { static const HalfbandFilter f; return f; }

// y[m] = 0.5*x[2m - M] + sum_k h[2k+1] * (x[2m - M - (2k+1)] + x[2m - M + (2k+1)])  (M = group delay)
void HalfbandDecimator::process(const float* in, float* out, int n) noexcept
{
    const auto& taps = filterInstance().oddTaps();
    constexpr int K = HalfbandFilter::kHalfTaps;
    constexpr int M = 2 * K - 1;                 // centre offset (63)
    constexpr int mask = kHist - 1;
    static_assert((kHist & (kHist - 1)) == 0, "ring buffer must be a power of two");
    for (int m = 0; m < n; ++m)
    {
        hist_[size_t(pos_)] = in[2 * m];
        hist_[size_t((pos_ + 1) & mask)] = in[2 * m + 1];
        pos_ = (pos_ + 2) & mask;
        // newest sample index = pos_-1. Centre sample is M behind the newest.
        const int c = (pos_ - 1 - M) & mask;
        float acc = 0.5f * hist_[size_t(c)];
        for (int k = 0; k < K; ++k)
        {
            const int d = 2 * k + 1;
            acc += taps[size_t(k)] * (hist_[size_t((c - d) & mask)] + hist_[size_t((c + d) & mask)]);
        }
        out[m] = acc;
    }
}

// Zero-stuffed input u[2i]=x[i], u[2i+1]=0 through 2*h. With the output aligned to x delayed by K:
//   y[2i]   = x[i-K]
//   y[2i+1] = 2 * sum_k h[2k+1] * (x[i-K-k] + x[i-K+k+1])
void HalfbandInterpolator::process(const float* in, float* out, int n) noexcept
{
    const auto& taps = filterInstance().oddTaps();
    constexpr int K = HalfbandFilter::kHalfTaps;
    constexpr int mask = kHist - 1;
    for (int i = 0; i < n; ++i)
    {
        hist_[size_t(pos_)] = in[i];
        pos_ = (pos_ + 1) & mask;
        const int b = (pos_ - 1 - K) & mask;          // x[i-K]
        out[2 * i] = hist_[size_t(b)];
        float acc = 0.0f;
        for (int k = 0; k < K; ++k)
            acc += taps[size_t(k)] * (hist_[size_t((b - k) & mask)] + hist_[size_t((b + k + 1) & mask)]);
        out[2 * i + 1] = 2.0f * acc;
    }
}

void Decimator::prepare(int maxBaseBlock) { scratch_.assign(size_t(maxBaseBlock) * 8 + 16, 0.0f); reset(); }

void Decimator::process(float* in, float* out, int nBase) noexcept
{
    if (factor_ <= 1) { std::memcpy(out, in, sizeof(float) * size_t(nBase)); return; }
    // Cascade from the highest rate down: 8x -> 4x -> 2x -> 1x
    float* src = in; float* dst = scratch_.data();
    int f = factor_, stage = 0;
    while (f > 1)
    {
        const int nOut = nBase * (f / 2);
        float* target = (f / 2 == 1) ? out : dst;
        stages_[size_t(stage++)].process(src, target, nOut);
        src = target; dst = (dst == scratch_.data()) ? in : scratch_.data();
        f /= 2;
    }
}

void Interpolator::prepare(int maxBaseBlock) { scratch_.assign(size_t(maxBaseBlock) * 8 + 16, 0.0f); reset(); }

void Interpolator::process(const float* in, float* out, int nBase) noexcept
{
    if (factor_ <= 1) { std::memcpy(out, in, sizeof(float) * size_t(nBase)); return; }
    const float* src = in; float* dst = (factor_ == 2) ? out : scratch_.data();
    int f = 1, stage = 0;
    while (f < factor_)
    {
        stages_[size_t(stage++)].process(src, dst, nBase * f);
        f *= 2;
        src = dst;
        dst = (f * 2 == factor_) ? out : (dst == scratch_.data() ? scratch_.data() + size_t(nBase) * 4 : scratch_.data());
    }
}

int oversamplingLatencyBase(int factor) noexcept
{
    // Each halfband stage delays by (kLength-1)/2 samples at its input rate; summed in base-rate samples.
    const double M = double((HalfbandFilter::kLength - 1) / 2);   // 63
    double latency = 0.0; int f = factor;
    while (f > 1) { latency += M / double(f); f /= 2; }
    return int(latency + 0.5);
}

} // namespace additive::dsp
