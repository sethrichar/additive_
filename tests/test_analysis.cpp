#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "analysis/Analysis.h"
#include <cmath>

using namespace additive::analysis;

TEST_CASE("FFT finds a pure sine and reports low THD")
{
    const double sr = 48000.0, f = 1000.0;
    std::vector<float> x(65536);
    for (size_t i = 0; i < x.size(); ++i) x[i] = float(0.5 * std::sin(2.0 * M_PI * f * double(i) / sr));
    auto s = spectrum(x, sr);
    REQUIRE_THAT(s.dominantFreq(), Catch::Matchers::WithinRel(f, 1e-4));
    auto h = harmonics(s, f, 16);
    CHECK(h.thdDb < -100.0);
    CHECK(h.levelDbc[0] == 0.0);
    auto st = stats(x);
    CHECK_THAT(st.peak, Catch::Matchers::WithinAbs(0.5, 1e-3));
    CHECK_THAT(st.rms, Catch::Matchers::WithinAbs(0.5 / std::sqrt(2.0), 1e-3));
    CHECK(std::fabs(st.dc) < 1e-4);
}

TEST_CASE("Harmonic measurement sees a square wave's odd harmonics")
{
    const double sr = 48000.0, f = 100.0;
    std::vector<float> x(1 << 17);
    for (size_t i = 0; i < x.size(); ++i)
    {
        double v = 0.0;
        for (int k = 1; k <= 31; k += 2) v += std::sin(2.0 * M_PI * f * k * double(i) / sr) / k;
        x[i] = float(v);
    }
    auto s = spectrum(x, sr, 1 << 17);
    auto h = harmonics(s, f, 10);
    CHECK_THAT(h.levelDbc[2], Catch::Matchers::WithinAbs(20.0 * std::log10(1.0 / 3.0), 0.2)); // H3
    CHECK(h.levelDbc[1] < -80.0);                                                              // H2 absent
}

TEST_CASE("Click detector flags a step")
{
    std::vector<float> x(1000, 0.0f);
    for (size_t i = 500; i < x.size(); ++i) x[i] = 1.0f;
    auto d = maxSampleDelta(x.data(), x.size());
    CHECK(d.index == 500);
    CHECK_THAT(d.maxDelta, Catch::Matchers::WithinAbs(1.0, 1e-9));
}
