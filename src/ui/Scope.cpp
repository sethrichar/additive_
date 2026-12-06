#include "ui/Scope.h"
#include <cmath>

namespace additive::ui {

Scope::Scope(const ScopeTap& tap) : tap_(tap), buf_(size_t(kWindow * 2), 0.0f)
{
    setInterceptsMouseClicks(false, false);
    startTimerHz(30);
}

void Scope::paint(juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour(theme::well); g.fillRoundedRectangle(r, 4.0f);
    g.setColour(theme::panelEdge); g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);
    auto plot = r.reduced(6.0f, 5.0f);
    const float midY = plot.getCentreY(), half = plot.getHeight() * 0.5f;
    g.setColour(theme::panelEdge.withAlpha(0.8f));
    g.drawHorizontalLine(int(midY), plot.getX(), plot.getRight());
    g.setColour(theme::panelEdge.withAlpha(0.4f));
    g.drawHorizontalLine(int(midY - half * 0.5f), plot.getX(), plot.getRight());
    g.drawHorizontalLine(int(midY + half * 0.5f), plot.getX(), plot.getRight());

    const int total = int(buf_.size());
    tap_.snapshot(buf_.data(), total);
    // Trigger: first rising zero crossing in the first half, so the window that follows is stable for periodic signals.
    int start = total - kWindow;
    float peak = 0.0f;
    for (float v : buf_) peak = std::max(peak, std::fabs(v));
    if (peak > 1.0e-4f)
    {
        const float thr = peak * 0.02f;
        for (int i = 1; i < total - kWindow; ++i)
            if (buf_[size_t(i - 1)] < -thr && buf_[size_t(i)] >= thr) { start = i; break; }
    }
    const int cols = juce::jmax(8, int(plot.getWidth()));
    juce::Path p;
    const float yScale = half * 0.92f;   // ±1 fills 92 % of the box; the safety limiter keeps |x| < 1
    for (int c = 0; c < cols; ++c)
    {
        const int i0 = start + c * kWindow / cols, i1 = juce::jmax(i0 + 1, start + (c + 1) * kWindow / cols);
        float lo = 1.0f, hi = -1.0f;
        for (int i = i0; i < i1 && i < total; ++i) { const float v = juce::jlimit(-1.0f, 1.0f, buf_[size_t(i)]); lo = std::min(lo, v); hi = std::max(hi, v); }
        const float x = plot.getX() + (float(c) + 0.5f) / float(cols) * plot.getWidth();
        p.addLineSegment({ x, midY - hi * yScale, x, midY - lo * yScale + 0.01f }, 1.2f);
    }
    g.setColour(theme::ok); g.fillPath(p);
    g.setColour(theme::dim); g.setFont(theme::font(10.0f));
    g.drawText("out", r.reduced(6.0f, 2.0f), juce::Justification::topRight, false);
}

} // namespace additive::ui
