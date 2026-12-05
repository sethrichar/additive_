#include "ui/HarmonicDisplay.h"
#include "ui/Theme.h"
#include "dsp/Matrix.h"
#include <cmath>
#include <complex>
#include <vector>

namespace additive::ui {

HarmonicDisplay::HarmonicDisplay(std::function<void(dsp::ParamValues&)> readParams)
    : juce::Thread("HarmonicDisplay"), readParams_(std::move(readParams))
{
    levels_.fill(-60.0f);
    startThread(juce::Thread::Priority::low);
    startTimerHz(15);
    timerCallback();
}

HarmonicDisplay::~HarmonicDisplay()
{
    stopTimer();
    signalThreadShouldExit(); notify();
    stopThread(2000);
}

uint64_t HarmonicDisplay::matrixHash(const dsp::ParamValues& p) const
{
    // Only the parameters the test cycle depends on: matrix globals + the four slots.
    uint64_t h = 1469598103934665603ull;
    auto mixIn = [&](float v) { uint32_t u; std::memcpy(&u, &v, 4); h ^= u; h *= 1099511628211ull; };
    for (auto id = size_t(dsp::P::mx_routing); id <= size_t(dsp::offsetParam(dsp::P::mx1_type, 3, dsp::kSlotStride)) + size_t(dsp::kSlotStride) - 1; ++id) mixIn(p[id]);
    return h;
}

void HarmonicDisplay::timerCallback()
{
    dsp::ParamValues p; readParams_(p);
    const uint64_t h = matrixHash(p);
    if (h != lastHash_)
    {
        lastHash_ = h;
        { const juce::ScopedLock sl(lock_); pending_ = p; }
        dirty_ = true; notify();
    }
    repaint();
}

std::array<float, HarmonicDisplay::kPartials> HarmonicDisplay::analyse(const dsp::ParamValues& p)
{
    // 48 kHz base rate, a sine whose period is exactly 256 base samples (187.5 Hz), through the matrix at its
    // oversampled rate; 8 warm-up cycles, then one cycle analysed with a DFT at the partial bins.
    const int os = 1 << juce::jlimit(0, 3, int(std::lround(p[size_t(dsp::P::mx_oversample)])));
    const double base = 48000.0, proc = base * os;
    const int N = 256 * os;
    dsp::Matrix m; m.prepare(proc, base); m.setParams(p); m.snapParams();
    std::vector<float> cyc(size_t(N), 0.0f);
    for (int c = 0; c < 9; ++c)
        for (int n = 0; n < N; ++n)
        {
            const float x = 0.5f * float(std::sin(2.0 * juce::MathConstants<double>::pi * double(n) / double(N)));
            const float y = m.processSample(x);
            if (c == 8) cyc[size_t(n)] = y;
        }
    std::array<float, kPartials> out{};
    for (int k = 1; k <= kPartials; ++k)
    {
        std::complex<double> acc(0.0, 0.0);
        for (int n = 0; n < N; ++n) acc += double(cyc[size_t(n)]) * std::polar(1.0, -2.0 * juce::MathConstants<double>::pi * double(k) * double(n) / double(N));
        const double mag = 2.0 * std::abs(acc) / double(N) / 0.5;   // relative to the input sine's amplitude
        out[size_t(k - 1)] = float(juce::jlimit(-60.0, 24.0, 20.0 * std::log10(mag + 1.0e-9)));
    }
    return out;
}

void HarmonicDisplay::run()
{
    while (!threadShouldExit())
    {
        if (!dirty_.exchange(false)) { wait(-1); continue; }
        dsp::ParamValues p; { const juce::ScopedLock sl(lock_); p = pending_; }
        const auto lv = analyse(p);
        { const juce::ScopedLock sl(lock_); levels_ = lv; }
    }
}

void HarmonicDisplay::renderNow()
{
    dsp::ParamValues p; readParams_(p);
    const auto lv = analyse(p);
    { const juce::ScopedLock sl(lock_); levels_ = lv; pending_ = p; }
    lastHash_ = matrixHash(p); dirty_ = false;
    repaint();
}

std::array<float, HarmonicDisplay::kPartials> HarmonicDisplay::levelsDb() const { const juce::ScopedLock sl(lock_); return levels_; }

void HarmonicDisplay::paint(juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour(theme::well); g.fillRoundedRectangle(r, 4.0f);
    g.setColour(theme::panelEdge); g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);
    auto plot = r.reduced(6.0f, 4.0f).withTrimmedBottom(12.0f).withTrimmedTop(12.0f);
    const auto lv = levelsDb();
    const float bw = plot.getWidth() / float(kPartials);
    // dB grid at -12/-24/-36/-48
    g.setColour(theme::panelEdge.withAlpha(0.6f));
    for (int d = -12; d >= -48; d -= 12) { const float y = plot.getY() + plot.getHeight() * float(-d) / 60.0f; g.drawHorizontalLine(int(y), plot.getX(), plot.getRight()); }
    for (int k = 0; k < kPartials; ++k)
    {
        const float norm = juce::jlimit(0.0f, 1.0f, (lv[size_t(k)] + 60.0f) / 60.0f);
        const float h = norm * plot.getHeight();
        juce::Rectangle<float> bar(plot.getX() + k * bw + 1.0f, plot.getBottom() - h, bw - 2.0f, h);
        g.setColour(k == 0 ? theme::accent : (k % 2 == 0 ? theme::accent.withAlpha(0.75f) : theme::mod.withAlpha(0.8f)));
        g.fillRect(bar);
    }
    g.setColour(theme::dim); g.setFont(theme::font(10.0f));
    g.drawText(juce::String::fromUTF8("harmonics 1\xE2\x80\x93" "32 (odd blue / even orange)   0 to \xE2\x88\x92" "60 dB"), r.reduced(6.0f, 2.0f), juce::Justification::topLeft, false);
    for (int k : { 1, 8, 16, 24, 32 }) g.drawText(juce::String(k), int(plot.getX() + (k - 1) * bw - 6.0f), int(plot.getBottom()), int(bw + 12.0f), 12, juce::Justification::centred, false);
}

} // namespace additive::ui
