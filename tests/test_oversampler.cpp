#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "dsp/Oversampler.h"
#include "analysis/Analysis.h"
#include <cmath>
#include <complex>

using namespace additive::dsp;
using namespace additive::analysis;

static double responseDb(const std::vector<double>& h, double normFreq)   // normFreq in cycles/sample of the filter's rate
{
    std::complex<double> acc(0.0, 0.0);
    for (size_t n = 0; n < h.size(); ++n) acc += h[n] * std::exp(std::complex<double>(0.0, -2.0 * M_PI * normFreq * double(n)));
    return 20.0 * std::log10(std::abs(acc) + 1e-30);
}

TEST_CASE("M3: halfband filter has a flat passband and >95 dB stopband")
{
    HalfbandFilter f;
    auto h = f.impulseResponse();
    REQUIRE(h.size() == size_t(HalfbandFilter::kLength));
    double maxRipple = 0.0, worstStop = -300.0;
    for (double nf = 0.0; nf <= 0.225; nf += 0.0025) maxRipple = std::max(maxRipple, std::fabs(responseDb(h, nf)));
    for (double nf = 0.275; nf <= 0.5; nf += 0.0025) worstStop = std::max(worstStop, responseDb(h, nf));
    INFO("ripple " << maxRipple << " dB, stopband " << worstStop << " dB");
    CHECK(maxRipple < 0.05);
    CHECK(worstStop < -95.0);
    CHECK_THAT(responseDb(h, 0.25), Catch::Matchers::WithinAbs(-6.02, 0.1));   // halfband symmetry point
}

TEST_CASE("M3: interpolate -> decimate round trip is transparent at 2x, 4x and 8x")
{
    for (int factor : { 2, 4, 8 })
    {
        const double sr = 48000.0; const int nBase = 65536, block = 256;
        Interpolator up; Decimator down; up.prepare(block); down.prepare(block);
        up.setFactor(factor); down.setFactor(factor);
        std::vector<float> in(size_t(nBase), 0.0f), out(size_t(nBase), 0.0f), os(size_t(block * factor), 0.0f);
        for (int i = 0; i < nBase; ++i) in[size_t(i)] = float(0.5 * std::sin(2.0 * M_PI * 1000.0 * i / sr) + 0.25 * std::sin(2.0 * M_PI * 9500.0 * i / sr));
        for (int pos = 0; pos < nBase; pos += block)
        {
            up.process(in.data() + pos, os.data(), block);
            down.process(os.data(), out.data() + pos, block);
        }
        auto seg = std::vector<float>(out.begin() + 8192, out.end());
        auto s = spectrum(seg, sr);
        auto h = harmonics(s, 1000.0, 8);
        INFO("factor " << factor << ": fundamental " << toDb(h.fundamentalMag) << " dB, THD " << h.thdDb << ", non-harmonic " << h.nonHarmonicDbc);
        CHECK_THAT(toDb(h.fundamentalMag), Catch::Matchers::WithinAbs(toDb(0.5), 0.02));
        CHECK_THAT(toDb(s.peakNear(9500.0)), Catch::Matchers::WithinAbs(toDb(0.25), 0.02));
        CHECK(h.thdDb < -95.0);
        for (float v : out) REQUIRE(std::isfinite(v));
    }
}

TEST_CASE("M3: decimator rejects content above the base Nyquist")
{
    const double sr = 48000.0; const int factor = 4, nBase = 32768, block = 256;
    Decimator down; down.prepare(block); down.setFactor(factor);
    std::vector<float> os(size_t(block * factor), 0.0f), out(size_t(nBase), 0.0f);
    int k = 0;
    for (int pos = 0; pos < nBase; pos += block)
    {
        for (int i = 0; i < block * factor; ++i, ++k) os[size_t(i)] = float(std::sin(2.0 * M_PI * 30000.0 * k / (sr * factor)));   // 30 kHz tone
        down.process(os.data(), out.data() + pos, block);
    }
    auto seg = std::vector<float>(out.begin() + 4096, out.end());
    const auto st = stats(seg);
    INFO("leak peak " << toDb(st.peak) << " dBFS");
    CHECK(toDb(st.peak) < -95.0);
}
