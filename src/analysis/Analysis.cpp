#include "analysis/Analysis.h"
#include <cmath>
#include <algorithm>
#include <sstream>
#include <iomanip>

namespace additive::analysis {

void fft(std::vector<cfloat>& a, bool inverse)
{
    const size_t n = a.size();
    if (n < 2) return;
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = 2.0 * M_PI / double(len) * (inverse ? 1.0 : -1.0);
        const cfloat wlen(std::cos(ang), std::sin(ang));
        for (size_t i = 0; i < n; i += len)
        {
            cfloat w(1.0, 0.0);
            for (size_t j = 0; j < len / 2; ++j)
            {
                const cfloat u = a[i + j], v = a[i + j + len / 2] * w;
                a[i + j] = u + v;
                a[i + j + len / 2] = u - v;
                w *= wlen;
            }
        }
    }
    if (inverse)
        for (auto& x : a) x /= double(n);
}

std::vector<double> blackmanHarris(size_t n)
{
    std::vector<double> w(n);
    const double a0 = 0.35875, a1 = 0.48829, a2 = 0.14128, a3 = 0.01168;
    for (size_t i = 0; i < n; ++i)
    {
        const double t = 2.0 * M_PI * double(i) / double(n - 1);
        w[i] = a0 - a1 * std::cos(t) + a2 * std::cos(2 * t) - a3 * std::cos(3 * t);
    }
    return w;
}

static size_t nextPow2(size_t n) { size_t p = 1; while (p < n) p <<= 1; return p; }

Spectrum spectrum(const float* x, size_t n, double sampleRate, size_t fftSizeMin)
{
    Spectrum s;
    s.sampleRate = sampleRate;
    const size_t N = std::max(nextPow2(n), fftSizeMin);
    s.fftSize = N;
    s.numSamples = n;
    std::vector<cfloat> buf(N, cfloat(0.0, 0.0));
    auto w = blackmanHarris(n);
    double wsum = 0.0;
    for (size_t i = 0; i < n; ++i) { buf[i] = cfloat(double(x[i]) * w[i], 0.0); wsum += w[i]; }
    fft(buf);
    s.magnitude.resize(N / 2 + 1);
    const double norm = 2.0 / (wsum > 0 ? wsum : 1.0);   // so a full-scale sine reads ~1.0
    for (size_t k = 0; k <= N / 2; ++k) s.magnitude[k] = std::abs(buf[k]) * norm;
    s.magnitude[0] *= 0.5;
    return s;
}

Spectrum spectrum(const std::vector<float>& x, double sampleRate, size_t fftSizeMin)
{
    return spectrum(x.data(), x.size(), sampleRate, fftSizeMin);
}

double Spectrum::peakNear(double hz, size_t hw) const
{
    if (magnitude.empty()) return 0.0;
    hw = std::max(hw, lobeBins() / 2);
    const size_t c = hzToBin(hz);
    const size_t lo = c > hw ? c - hw : 0, hi = std::min(c + hw, magnitude.size() - 1);
    size_t best = lo;
    for (size_t k = lo; k <= hi; ++k) if (magnitude[k] > magnitude[best]) best = k;
    // Parabolic interpolation on log magnitude removes the bin-centring (scalloping) loss, which
    // for a Blackman-Harris window can be several tenths of a dB.
    if (best == 0 || best + 1 >= magnitude.size() || magnitude[best] <= 0.0) return magnitude[best];
    const double a = std::log(magnitude[best - 1] + 1e-30), b = std::log(magnitude[best] + 1e-30), cc = std::log(magnitude[best + 1] + 1e-30);
    const double denom = a - 2 * b + cc;
    if (!(std::fabs(denom) > 1e-12) || denom > 0.0) return magnitude[best];
    const double p = 0.5 * (a - cc) / denom;
    if (std::fabs(p) > 1.0) return magnitude[best];
    return std::exp(b - 0.25 * (a - cc) * p);
}

double Spectrum::peakFreqNear(double hz, size_t hw) const
{
    if (magnitude.size() < 3) return hz;
    const size_t c = hzToBin(hz);
    const size_t lo = c > hw ? c - hw : 1, hi = std::min(c + hw, magnitude.size() - 2);
    size_t best = lo;
    for (size_t k = lo; k <= hi; ++k) if (magnitude[k] > magnitude[best]) best = k;
    const double a = std::log(magnitude[best - 1] + 1e-30), b = std::log(magnitude[best] + 1e-30), cc = std::log(magnitude[best + 1] + 1e-30);
    const double denom = a - 2 * b + cc;
    const double p = std::fabs(denom) > 1e-12 ? 0.5 * (a - cc) / denom : 0.0;
    return (double(best) + p) * sampleRate / double(fftSize);
}

double Spectrum::maxExcluding(const std::vector<double>& freqs, size_t exclude, double minHz, double maxHz) const
{
    if (exclude == 0) exclude = lobeBins() + 2;
    if (maxHz < 0) maxHz = sampleRate * 0.5;
    const size_t kLo = hzToBin(minHz), kHi = std::min(hzToBin(maxHz), magnitude.size() - 1);
    double m = 0.0;
    for (size_t k = kLo; k <= kHi; ++k)
    {
        bool skip = false;
        for (double f : freqs)
        {
            const size_t c = hzToBin(f);
            if (k + exclude >= c && k <= c + exclude) { skip = true; break; }
        }
        if (!skip) m = std::max(m, magnitude[k]);
    }
    return m;
}

double Spectrum::dominantFreq(double minHz) const
{
    size_t best = hzToBin(minHz);
    for (size_t k = best; k < magnitude.size(); ++k) if (magnitude[k] > magnitude[best]) best = k;
    return peakFreqNear(binHz(best), 2);
}

Stats stats(const float* x, size_t n)
{
    Stats s;
    double sum = 0.0, sq = 0.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double v = x[i];
        if (!std::isfinite(v)) { s.hasNaN = true; continue; }
        s.peak = std::max(s.peak, std::fabs(v));
        sum += v; sq += v * v;
    }
    if (n) { s.dc = sum / double(n); s.rms = std::sqrt(sq / double(n)); }
    return s;
}
Stats stats(const std::vector<float>& x) { return stats(x.data(), x.size()); }

Harmonics harmonics(const Spectrum& s, double f0, int numHarmonics, bool refine)
{
    Harmonics h;
    h.fundamentalHz = refine ? s.peakFreqNear(f0, 4) : f0;
    h.fundamentalMag = s.peakNear(h.fundamentalHz, 3);
    h.levelDbc.assign(size_t(numHarmonics), -600.0);
    std::vector<double> freqs;
    double sumSq = 0.0;
    const double nyq = s.sampleRate * 0.5;
    for (int k = 1; k <= numHarmonics; ++k)
    {
        const double f = h.fundamentalHz * k;
        if (f >= nyq) break;
        freqs.push_back(f);
        const double m = s.peakNear(f, 3);
        h.levelDbc[size_t(k - 1)] = toDb(m / (h.fundamentalMag + 1e-30));
        if (k > 1) sumSq += m * m;
    }
    h.thdDb = toDb(std::sqrt(sumSq) / (h.fundamentalMag + 1e-30));
    // Non-harmonic: exclude every harmonic up to Nyquist (not just the measured ones).
    std::vector<double> all;
    for (double f = h.fundamentalHz; f < nyq; f += h.fundamentalHz) all.push_back(f);
    h.nonHarmonicDbc = toDb(s.maxExcluding(all, 0, 20.0) / (h.fundamentalMag + 1e-30));
    return h;
}

Delta maxSampleDelta(const float* x, size_t n)
{
    Delta d;
    for (size_t i = 1; i < n; ++i)
    {
        const double dd = std::fabs(double(x[i]) - double(x[i - 1]));
        if (dd > d.maxDelta) { d.maxDelta = dd; d.index = i; }
    }
    return d;
}

double maxSpectralFlux(const float* x, size_t n, size_t frame)
{
    if (n < frame * 2) return 0.0;
    const size_t hop = frame / 2;
    auto w = blackmanHarris(frame);
    std::vector<double> prev, cur(frame / 2 + 1);
    double maxFlux = 0.0;
    for (size_t pos = 0; pos + frame <= n; pos += hop)
    {
        std::vector<cfloat> buf(frame);
        for (size_t i = 0; i < frame; ++i) buf[i] = cfloat(double(x[pos + i]) * w[i], 0.0);
        fft(buf);
        double e = 0.0;
        for (size_t k = 0; k <= frame / 2; ++k) { cur[k] = std::abs(buf[k]); e += cur[k] * cur[k]; }
        const double norm = std::sqrt(e) + 1e-12;
        for (auto& v : cur) v /= norm;
        if (!prev.empty())
        {
            double flux = 0.0;
            for (size_t k = 0; k < cur.size(); ++k) { const double d = cur[k] - prev[k]; if (d > 0) flux += d * d; }
            maxFlux = std::max(maxFlux, std::sqrt(flux));
        }
        prev = cur;
    }
    return maxFlux;
}

std::string toJson(const Stats& st, const Spectrum* spec, const Harmonics* h, int topPeaks)
{
    std::ostringstream o;
    o << std::setprecision(8);
    o << "{\n";
    o << "  \"peak\": " << st.peak << ",\n  \"peak_dbfs\": " << toDb(st.peak) << ",\n";
    o << "  \"rms\": " << st.rms << ",\n  \"rms_dbfs\": " << toDb(st.rms) << ",\n";
    o << "  \"dc\": " << st.dc << ",\n  \"dc_dbfs\": " << toDb(std::fabs(st.dc)) << ",\n";
    o << "  \"has_nan\": " << (st.hasNaN ? "true" : "false");
    if (h)
    {
        o << ",\n  \"fundamental_hz\": " << h->fundamentalHz << ",\n  \"thd_db\": " << h->thdDb
          << ",\n  \"non_harmonic_dbc\": " << h->nonHarmonicDbc << ",\n  \"harmonics_dbc\": [";
        for (size_t i = 0; i < h->levelDbc.size(); ++i) o << (i ? ", " : "") << h->levelDbc[i];
        o << "]";
    }
    if (spec && !spec->magnitude.empty())
    {
        // top peaks: local maxima sorted by magnitude
        std::vector<std::pair<double, size_t>> peaks;
        for (size_t k = 1; k + 1 < spec->magnitude.size(); ++k)
            if (spec->magnitude[k] > spec->magnitude[k - 1] && spec->magnitude[k] >= spec->magnitude[k + 1])
                peaks.emplace_back(spec->magnitude[k], k);
        std::sort(peaks.begin(), peaks.end(), [](auto& a, auto& b) { return a.first > b.first; });
        o << ",\n  \"spectrum_peaks\": [";
        for (int i = 0; i < topPeaks && size_t(i) < peaks.size(); ++i)
            o << (i ? ", " : "") << "{\"hz\": " << spec->peakFreqNear(spec->binHz(peaks[size_t(i)].second), 1)
              << ", \"db\": " << toDb(peaks[size_t(i)].first) << "}";
        o << "]";
    }
    o << "\n}\n";
    return o.str();
}

} // namespace additive::analysis
