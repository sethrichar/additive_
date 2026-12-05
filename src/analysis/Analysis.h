#pragma once
// Offline audio measurements used by tests and tools/render. Not real-time code.
#include <vector>
#include <complex>
#include <cstddef>
#include <string>

namespace additive::analysis {

using cfloat = std::complex<double>;

// In-place radix-2 FFT. Size must be a power of two.
void fft(std::vector<cfloat>& data, bool inverse = false);

// 4-term Blackman-Harris window (sidelobes < -92 dB) so harmonic measurements aren't masked by leakage.
std::vector<double> blackmanHarris(size_t n);

struct Spectrum
{
    double sampleRate = 0.0;
    size_t fftSize = 0;
    std::vector<double> magnitude;   // linear, bins 0..N/2, window-gain corrected
    size_t numSamples = 0;           // analysed length before zero padding
    // Main-lobe half width in bins (Blackman-Harris: 4 bins of the unpadded length).
    size_t lobeBins() const { return numSamples ? size_t(4.0 * double(fftSize) / double(numSamples) + 1.0) : 4; }
    double binHz(size_t bin) const { return double(bin) * sampleRate / double(fftSize); }
    size_t hzToBin(double hz) const { return size_t(hz * double(fftSize) / sampleRate + 0.5); }
    // Peak magnitude within ±halfWidthBins of the bin nearest `hz`.
    double peakNear(double hz, size_t halfWidthBins = 3) const;
    // Interpolated peak frequency near `hz` (parabolic on log magnitude).
    double peakFreqNear(double hz, size_t halfWidthBins = 3) const;
    // Highest magnitude bin excluding ±exclude bins around each listed frequency.
    double maxExcluding(const std::vector<double>& freqs, size_t exclude = 0, double minHz = 10.0, double maxHz = -1.0) const;   // exclude 0 = auto (main lobe + 2)
    // Largest peak overall (returns Hz).
    double dominantFreq(double minHz = 10.0) const;
};

// Analyze `n` samples starting at `start` (zero-padded to next pow2 if needed, min size fftSizeMin).
Spectrum spectrum(const float* x, size_t n, double sampleRate, size_t fftSizeMin = 65536);
Spectrum spectrum(const std::vector<float>& x, double sampleRate, size_t fftSizeMin = 65536);

struct Stats
{
    double peak = 0.0;      // linear
    double rms  = 0.0;      // linear
    double dc   = 0.0;      // mean
    bool   hasNaN = false;
};
Stats stats(const float* x, size_t n);
Stats stats(const std::vector<float>& x);

struct Harmonics
{
    double fundamentalHz = 0.0;
    double fundamentalMag = 0.0;           // linear
    std::vector<double> levelDbc;          // index k => harmonic k+1 relative to fundamental (dBc); [0] = 0
    double thdDb = -200.0;                 // sqrt(sum h2..hN ^2) / h1 in dB
    double nonHarmonicDbc = -200.0;        // max bin excluding harmonics, relative to fundamental
};
// Measures harmonics 1..numHarmonics of `f0` (f0 may be refined by peak search when refine=true).
Harmonics harmonics(const Spectrum& s, double f0, int numHarmonics = 32, bool refine = true);

// Click / discontinuity detector: max |x[n]-x[n-1]| and the index where it happens.
struct Delta { double maxDelta = 0.0; size_t index = 0; };
Delta maxSampleDelta(const float* x, size_t n);

// Spectral flux across consecutive frames (hop = frame/2). Returns max frame-to-frame flux (normalised).
double maxSpectralFlux(const float* x, size_t n, size_t frame = 2048);

inline double toDb(double lin) { return lin > 1.0e-30 ? 20.0 * std::log10(lin) : -600.0; }

// Minimal JSON writer for the analysis results (keeps tools free of extra deps).
std::string toJson(const Stats& st, const Spectrum* spec, const Harmonics* h, int topPeaks = 16);

} // namespace additive::analysis
