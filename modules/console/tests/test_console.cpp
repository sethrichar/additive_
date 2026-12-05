// console module acceptance (BUILD_PLAN M5). No synth dependencies.
#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>
#include "console/Console.h"
#include "analysis/Analysis.h"
#include <cmath>
#include <vector>

using namespace console;
using namespace additive::analysis;

namespace {

constexpr double kSr = 48000.0;

// Linear magnitude response of a ChannelEq from its impulse response (no window: the IR decays
// inside the FFT frame).
struct Response
{
    std::vector<double> mag; size_t N;
    double at(double hz) const
    {
        const double b = hz * double(N) / kSr;
        const size_t i = size_t(b); const double f = b - double(i);
        return mag[i] + f * (mag[std::min(i + 1, mag.size() - 1)] - mag[i]);
    }
    double dbAt(double hz) const { return toDb(at(hz)); }
};
Response response(ChannelEq& eq, size_t N = 1 << 17)
{
    std::vector<cfloat> buf(N, cfloat(0.0, 0.0));
    for (size_t i = 0; i < N; ++i) { const float x = i == 0 ? 1.0f : 0.0f; buf[i] = cfloat(double(eq.process(x)), 0.0); }
    fft(buf);
    Response r; r.N = N; r.mag.resize(N / 2 + 1);
    for (size_t k = 0; k <= N / 2; ++k) r.mag[k] = std::abs(buf[k]);
    return r;
}
// Frequency where the response crosses `targetDb`, searched over [lo, hi] (monotonic region).
double crossing(const Response& r, double lo, double hi, double targetDb)
{
    double best = lo, bestErr = 1e9;
    for (double f = lo; f <= hi; f *= 1.002) { const double e = std::fabs(r.dbAt(f) - targetDb); if (e < bestErr) { bestErr = e; best = f; } }
    return best;
}
double peakFreq(const Response& r, double lo, double hi, bool maximum)
{
    double best = lo, bestV = maximum ? -1e9 : 1e9;
    for (double f = lo; f <= hi; f *= 1.001) { const double v = r.dbAt(f); if (maximum ? v > bestV : v < bestV) { bestV = v; best = f; } }
    return best;
}

std::vector<float> sine(double f, double amp, double seconds)
{
    std::vector<float> x(size_t(kSr * seconds), 0.0f);
    for (size_t i = 0; i < x.size(); ++i) x[i] = float(amp * std::sin(2.0 * M_PI * f * double(i) / kSr));
    return x;
}
Harmonics measure(Console& c, double f, double amp)
{
    auto x = sine(f, amp, 1.0);
    c.process(x.data(), nullptr, int(x.size()));
    std::vector<float> seg(x.begin() + 24000, x.end());
    return harmonics(spectrum(seg, kSr, 1 << 16), f, 16);
}

} // namespace

TEST_CASE("console: low shelf steps are at the right frequency and gain")
{
    for (int step = 1; step < int(kLowHz.size()); ++step)
        for (double g : { 12.0, -12.0 })
        {
            ChannelEq eq; eq.prepare(kSr); eq.set(0, step, g, 0, 0.0, 0.0);
            auto r = response(eq, 1 << 18);
            const double f0 = kLowHz[size_t(step)];
            INFO("step " << step << " (" << f0 << " Hz) gain " << g << ": DC " << r.dbAt(5.0) << " dB, mid-point " << crossing(r, f0 / 4, f0 * 4, g / 2) << " Hz");
            CHECK_THAT(r.dbAt(5.0), Catch::Matchers::WithinAbs(g, 0.5));                         // shelf gain
            CHECK_THAT(crossing(r, f0 / 4, f0 * 4, g / 2), Catch::Matchers::WithinRel(f0, 0.05)); // half-gain point = step frequency
            CHECK_THAT(r.dbAt(10000.0), Catch::Matchers::WithinAbs(0.0, 0.5));                    // flat above
        }
}

TEST_CASE("console: mid bell steps are at the right frequency and gain")
{
    for (int step = 1; step < int(kMidHz.size()); ++step)
        for (double g : { 12.0, -12.0 })
        {
            ChannelEq eq; eq.prepare(kSr); eq.set(0, 0, 0.0, step, g, 0.0);
            auto r = response(eq);
            const double f0 = kMidHz[size_t(step)];
            const double fp = peakFreq(r, f0 / 3, f0 * 3, g > 0);
            INFO("step " << step << " (" << f0 << " Hz) gain " << g << ": peak at " << fp << " Hz, " << r.dbAt(fp) << " dB");
            CHECK_THAT(fp, Catch::Matchers::WithinRel(f0, 0.05));
            CHECK_THAT(r.dbAt(f0), Catch::Matchers::WithinAbs(g, 0.5));
        }
}

TEST_CASE("console: high shelf at 12 kHz")
{
    for (double g : { 12.0, -12.0 })
    {
        ChannelEq eq; eq.prepare(kSr); eq.set(0, 0, 0.0, 0, 0.0, g);
        auto r = response(eq);
        INFO("gain " << g << ": 20 kHz " << r.dbAt(20000.0) << " dB, mid-point " << crossing(r, 3000.0, 20000.0, g / 2) << " Hz");
        CHECK_THAT(r.dbAt(20000.0), Catch::Matchers::WithinAbs(g, 0.5));
        CHECK_THAT(crossing(r, 3000.0, 20000.0, g / 2), Catch::Matchers::WithinRel(kHighHz, 0.05));
        CHECK_THAT(r.dbAt(200.0), Catch::Matchers::WithinAbs(0.0, 0.5));
    }
}

TEST_CASE("console: HPF steps are at -3 dB and 18 dB/oct")
{
    for (int step = 1; step < int(kHpfHz.size()); ++step)
    {
        ChannelEq eq; eq.prepare(kSr); eq.set(step, 0, 0.0, 0, 0.0, 0.0);
        auto r = response(eq, 1 << 18);
        const double f0 = kHpfHz[size_t(step)];
        const double f3 = crossing(r, f0 / 4, f0 * 4, -3.0);
        const double slope = r.dbAt(f0 / 4) - r.dbAt(f0 / 8);
        INFO("step " << step << " (" << f0 << " Hz): -3 dB at " << f3 << " Hz, slope " << slope << " dB/oct");
        CHECK_THAT(f3, Catch::Matchers::WithinRel(f0, 0.05));
        CHECK_THAT(slope, Catch::Matchers::WithinAbs(18.0, 1.0));
        CHECK_THAT(r.dbAt(f0 * 20), Catch::Matchers::WithinAbs(0.0, 0.5));
    }
}

TEST_CASE("console: THD rises with Input and the character is even-order")
{
    Console c; c.prepare(kSr);
    Params p; p.input = 0.1f; c.setParams(p); c.reset();
    auto low = measure(c, 100.0, 0.5);
    p.input = 0.3f; c.setParams(p); c.reset();
    auto mid = measure(c, 100.0, 0.5);
    p.input = 0.8f; c.setParams(p); c.reset();
    auto high = measure(c, 100.0, 0.5);
    INFO("THD input 0.1: " << low.thdDb << " dB, 0.3: " << mid.thdDb << " dB, 0.8: " << high.thdDb << " dB; H2 at 0.3: " << mid.levelDbc[1] << " dBc, H3 " << mid.levelDbc[2] << " dBc");
    CHECK(mid.thdDb > low.thdDb + 3.0);
    CHECK(high.thdDb > mid.thdDb + 6.0);
    CHECK(mid.levelDbc[1] > -40.0);                  // H2 present (even-order character)
    // Drive is level-compensated: small-signal level stays put.
    CHECK_THAT(toDb(low.fundamentalMag), Catch::Matchers::WithinAbs(toDb(0.5), 1.0));
}

TEST_CASE("console: bypass nulls and defaults are subtle")
{
    Console c; c.prepare(kSr);
    Params p; p.bypass = true; p.input = 0.7f; p.lowFreq = 2; p.lowGainDb = 10.0f; c.setParams(p); c.reset();
    auto x = sine(220.0, 0.7, 0.5); auto y = x;
    c.process(y.data(), nullptr, int(y.size()));
    double maxDiff = 0.0; for (size_t i = 0; i < x.size(); ++i) maxDiff = std::max(maxDiff, double(std::fabs(x[i] - y[i])));
    CHECK(maxDiff == 0.0);
    // Defaults: engaged, low drive, flat EQ -> level within 0.5 dB, THD below -30 dB on a 0.5 sine.
    Console d; d.prepare(kSr); d.setParams(Params{}); d.reset();
    auto h = measure(d, 220.0, 0.5);
    INFO("default: level " << toDb(h.fundamentalMag) << " dB, THD " << h.thdDb << " dB");
    CHECK_THAT(toDb(h.fundamentalMag), Catch::Matchers::WithinAbs(toDb(0.5), 0.5));
    CHECK(h.thdDb < -30.0);
}

TEST_CASE("console: output is identical however the block is split")
{
    auto run = [](int block) {
        Console c; c.prepare(kSr); Params p; p.input = 0.5f; p.midFreq = 3; p.midGainDb = 6.0f; p.hpf = 2; c.setParams(p); c.reset();
        auto x = sine(330.0, 0.6, 0.3);
        for (size_t pos = 0; pos < x.size(); pos += size_t(block)) c.process(x.data() + pos, nullptr, int(std::min(size_t(block), x.size() - pos)));
        return x;
    };
    auto a = run(1), b = run(512), d = run(7);
    double maxDiff = 0.0;
    for (size_t i = 0; i < a.size(); ++i) maxDiff = std::max({ maxDiff, double(std::fabs(a[i] - b[i])), double(std::fabs(a[i] - d[i])) });
    CHECK(maxDiff == 0.0);
}
