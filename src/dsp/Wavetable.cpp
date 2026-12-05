#include "dsp/Wavetable.h"
#include "dsp/FFT.h"
#include <complex>
#include <vector>
#include <algorithm>

namespace additive::dsp {

namespace {

using cd = std::complex<double>;
constexpr int kMaxH = 1023;
constexpr double kTau = 6.283185307179586476925;

struct Vertex { double theta, x; };

// Exact Fourier coefficients c_k (k = 1..kMaxH) of a piecewise-linear waveform given by
// vertices with non-decreasing theta in [0, 2pi]; equal thetas form a jump. x(θ) = Σ c_k e^{ikθ} (+ conj).
std::vector<cd> coeffsPiecewiseLinear(const std::vector<Vertex>& v)
{
    std::vector<cd> c(kMaxH + 1, cd(0.0, 0.0));
    for (int k = 1; k <= kMaxH; ++k)
    {
        const double kk = double(k);
        cd sum(0.0, 0.0);
        for (size_t j = 0; j + 1 < v.size(); ++j)
        {
            const double a = v[j].theta, b = v[j + 1].theta;
            if (b <= a) continue;                                   // jump: no area
            const double q = (v[j + 1].x - v[j].x) / (b - a);       // slope
            const double p = v[j].x - q * a;                        // intercept: x = p + qθ
            // ∫ (p + qθ) e^{-ikθ} dθ = e^{-ikθ} [ i(p+qθ)/k + q/k² ]
            auto F = [&](double th) {
                return std::exp(cd(0.0, -kk * th)) * cd(q / (kk * kk), (p + q * th) / kk);
            };
            sum += F(b) - F(a);
        }
        c[size_t(k)] = sum / kTau;
    }
    return c;
}

std::vector<cd> coeffsSine()
{
    std::vector<cd> c(kMaxH + 1, cd(0.0, 0.0));
    c[1] = cd(0.0, -0.5);        // sin θ = (e^{iθ} - e^{-iθ}) / 2i  -> c_1 = -i/2
    return c;
}

// Triangle rising through 0 at θ=0 with rise fraction d (0.5 = symmetric, 1.0 = saw).
std::vector<cd> coeffsSkewTriangle(double d)
{
    d = std::clamp(d, 0.5, 1.0);
    const double r = 3.14159265358979323846 * d;     // half rise length
    std::vector<Vertex> v = { {0.0, 0.0}, {r, 1.0}, {kTau - r, -1.0}, {kTau, 0.0} };
    return coeffsPiecewiseLinear(v);
}

// Pulse: +1 on [0, 2πd), -1 after. AC-normalised so the peak of the DC-free waveform is 1.
std::vector<cd> coeffsPulse(double d)
{
    std::vector<Vertex> v = { {0.0, 1.0}, {kTau * d, 1.0}, {kTau * d, -1.0}, {kTau, -1.0} };
    auto c = coeffsPiecewiseLinear(v);
    const double scale = 1.0 / (2.0 - 2.0 * d);       // DC-free peak = 2(1-d)
    for (auto& x : c) x *= scale;
    return c;
}

std::vector<cd> mix(const std::vector<cd>& a, const std::vector<cd>& b, double t)
{
    std::vector<cd> r(a.size());
    for (size_t i = 0; i < a.size(); ++i) r[i] = a[i] * (1.0 - t) + b[i] * t;
    return r;
}

std::vector<cd> coeffsForFrame(int f)
{
    if (f <= 64)       return mix(coeffsSine(), coeffsSkewTriangle(0.5), f / 64.0);
    if (f <= 128)      return coeffsSkewTriangle(0.5 + 0.5 * (f - 64) / 64.0);
    if (f <= 192)      return mix(coeffsSkewTriangle(1.0), coeffsPulse(0.5), (f - 128) / 64.0);
    const double t = (f - 192) / 63.0;
    return coeffsPulse(0.5 - 0.45 * t);
}

} // namespace

void WaveSet::fillFrame(int frame, const std::vector<std::complex<double>>& coeffs)
{
    std::vector<cd> spec(static_cast<size_t>(kSize), cd(0.0, 0.0));
    for (int m = 0; m < kMips; ++m)
    {
        const int maxH = maxHarmonic(m);
        std::fill(spec.begin(), spec.end(), cd(0.0, 0.0));
        for (int k = 1; k <= maxH && k < kSize / 2; ++k)
        {
            spec[size_t(k)] = coeffs[size_t(k)];
            spec[size_t(kSize - k)] = std::conj(coeffs[size_t(k)]);
        }
        fftInPlace(spec, true);   // inverse: x[n] = (1/N) Σ X[k] e^{+i2πkn/N}; scale back by N
        float* dst = data_.data() + (size_t(frame) * kMips + size_t(m)) * kStride;
        for (int n = 0; n < kSize; ++n) dst[n] = float(spec[size_t(n)].real() * double(kSize));
        dst[kSize] = dst[0];
    }
}

MorphTable::MorphTable()
{
    allocate(kFrames);
    for (int f = 0; f < kFrames; ++f) fillFrame(f, coeffsForFrame(f));
    square_.build();
}

void MorphTable::SquareSet::build()
{
    allocate(1);
    fillFrame(0, coeffsPulse(0.5));
}

const MorphTable& MorphTable::instance()
{
    static const MorphTable table;
    return table;
}

} // namespace additive::dsp
