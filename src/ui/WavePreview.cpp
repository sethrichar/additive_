#include "ui/WavePreview.h"
#include "dsp/Wavetable.h"
#include <cmath>

namespace additive::ui {

WavePreview::WavePreview(juce::AudioProcessorValueTreeState& apvts, dsp::P shapeParam, bool sub)
    : shape_(apvts.getRawParameterValue(dsp::def(shapeParam).id)), sub_(sub)
{
    setInterceptsMouseClicks(false, false);
    startTimerHz(15);
}

void WavePreview::timerCallback()
{
    const float s = shape_ != nullptr ? shape_->load() : 0.0f;
    if (std::fabs(s - last_) > 1.0e-4f) { last_ = s; repaint(); }
}

juce::String WavePreview::shapeName(float s)
{
    static const char* names[5] = { "sine", "triangle", "saw", "square", "pulse" };
    const float pos = s / 0.25f;
    const int i = juce::jlimit(0, 4, int(std::floor(pos + 1.0e-3f)));
    const float frac = pos - float(i);
    if (frac < 0.02f || i >= 4) return names[i];
    return juce::String(names[i]) + " > " + names[juce::jmin(4, i + 1)];
}

void WavePreview::paint(juce::Graphics& g)
{
    const float s = shape_ != nullptr ? shape_->load() : 0.0f;
    last_ = s;
    auto r = getLocalBounds().toFloat();
    g.setColour(theme::well); g.fillRoundedRectangle(r, 4.0f);
    g.setColour(theme::panelEdge); g.drawRoundedRectangle(r.reduced(0.5f), 4.0f, 1.0f);
    auto plot = r.reduced(6.0f, 5.0f);
    g.setColour(theme::panelEdge.withAlpha(0.8f)); g.drawHorizontalLine(int(plot.getCentreY()), plot.getX(), plot.getRight());

    const auto& t = dsp::MorphTable::instance();
    const int n = juce::jmax(32, int(plot.getWidth()));
    juce::Path p;
    for (int i = 0; i <= n; ++i)
    {
        const double phase = double(i) / double(n);
        float y;
        if (sub_)
        {
            const float a = t.read(0, 0, phase), q = t.square().read(0, 0, phase);
            y = a + s * (q - a);
        }
        else
        {
            const float fpos = dsp::MorphTable::shapeToFramePos(s);
            int f0 = int(fpos); if (f0 >= dsp::MorphTable::kFrames - 1) f0 = dsp::MorphTable::kFrames - 2;
            const float frac = fpos - float(f0);
            const float a = t.read(f0, 0, phase), b = t.read(f0 + 1, 0, phase);
            y = a + frac * (b - a);
        }
        y = juce::jlimit(-1.0f, 1.0f, y);
        const float px = plot.getX() + float(i) / float(n) * plot.getWidth();
        const float py = plot.getCentreY() - y * plot.getHeight() * 0.48f;
        if (i == 0) p.startNewSubPath(px, py); else p.lineTo(px, py);
    }
    g.setColour(theme::accent); g.strokePath(p, juce::PathStrokeType(1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour(theme::dim); g.setFont(theme::font(10.0f));
    g.drawText(sub_ ? (s < 0.02f ? "sine" : s > 0.98f ? "square" : "sine > square") : shapeName(s), r.reduced(6.0f, 2.0f), juce::Justification::topRight, false);
}

} // namespace additive::ui
