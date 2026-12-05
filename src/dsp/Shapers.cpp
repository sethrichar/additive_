#include "dsp/Shapers.h"
#include <cmath>
#include <vector>

namespace additive::dsp {

namespace {

inline float fold(float x) noexcept
{
    // Triangle fold: identity on [-1,1], reflects beyond, repeatedly.
    const float t = (x + 1.0f) * 0.25f;                 // period 4 -> [-1,1] maps to [0,0.5]
    const float f = t - std::floor(t);
    return 4.0f * std::fabs(f - 0.5f) - 1.0f;
}

inline float chebT(int n, float x) noexcept
{
    // Chebyshev polynomials by recurrence, |x| <= 1.
    float t0 = 1.0f, t1 = x;
    if (n == 0) return t0;
    for (int k = 2; k <= n; ++k) { const float t2 = 2.0f * x * t1 - t0; t0 = t1; t1 = t2; }
    return t1;
}

} // namespace

float shapeSample(DistType type, float x, const ShaperParams& p, ShaperState& s) noexcept
{
    switch (type)
    {
        case DistType::Tape:
            return fastTanh(x);

        case DistType::HardClip:
            return std::clamp(x, -1.0f, 1.0f);

        case DistType::Tube:
        {
            // Asymmetric triode-style curve: a 2nd-order term before a soft limiter gives even harmonics;
            // Bias (added upstream) shifts the operating point and so the even/odd balance.
            const float pre = x + 0.3f * x * x;
            return fastTanh(pre);
        }

        case DistType::Wavefolder:
            return fold(x);

        case DistType::Rectifier:
        {
            // Tone: -1 = half-wave, +1 = full-wave. Soft-limited so the level stays sane at high drive.
            const float k = clamp01(0.5f * (p.tone + 1.0f));
            const float r = x >= 0.0f ? x : -x * k;
            return fastTanh(r);
        }

        case DistType::Chebyshev:
        {
            // Normalise to the tracked peak so T_n produces exact harmonics regardless of input level,
            // then restore the level. Drive = intensity (dry -> shaped), Tone = even/odd balance.
            // Peak detector with a 50 ms hold then a slow release: a steady tone keeps a constant peak
            // (every cycle refreshes the hold), so the normalised input is an exact scaled copy.
            const float ax = std::fabs(x);
            if (ax >= s.chebPeak) { s.chebPeak = ax; s.chebHold = int(0.05 * p.sampleRate); }
            else if (s.chebHold > 0) --s.chebHold;
            else s.chebPeak *= 1.0f - float(1.0 / (0.2 * p.sampleRate));
            const float pk = std::max(s.chebPeak, 1.0e-4f);
            const float xn = std::clamp(x / pk, -1.0f, 1.0f);
            const float wEven = std::min(1.0f, 1.0f - p.tone), wOdd = std::min(1.0f, 1.0f + p.tone);
            float sum = 0.0f;
            for (int n = 2; n <= 8; ++n)
            {
                const float h = p.cheb[size_t(n - 2)];
                if (h <= 0.0f) continue;
                sum += h * ((n & 1) ? wOdd : wEven) * chebT(n, xn);
            }
            const float k = clamp01(p.driveDb / 48.0f);
            return ((1.0f - k) * xn + k * sum) * pk;
        }

        case DistType::SineShaper:
            return std::sin(1.5707963f * x);

        case DistType::Crush:
        {
            // Drive -> bit depth 16..2; Tone -> sample-rate reduction factor (relative to the base rate).
            const float bits = 16.0f - 14.0f * clamp01(p.driveDb / 48.0f);
            const float steps = std::exp2(bits - 1.0f);
            const float u = clamp01(0.5f * (p.tone + 1.0f));
            const int factor = std::max(1, int((1.0f + 63.0f * u * u) * float(p.sampleRate / p.baseRate) + 0.5f));
            if (++s.crushCount >= factor)
            {
                s.crushCount = 0;
                s.crushHold = std::round(std::clamp(x, -1.0f, 1.0f) * steps) / steps;
            }
            return s.crushHold;
        }

        case DistType::OpAmp:
        {
            // Slew-rate limiting then soft rails. Tone sets the slew rate as the frequency of a
            // unit-amplitude sine that just starts to slew: 1 kHz (Tone -1) .. 20 kHz (Tone +1).
            // Distortion therefore rises with both frequency and level.
            const float fc = 1000.0f * std::pow(20.0f, clamp01(0.5f * (p.tone + 1.0f)));
            const float maxStep = float(2.0 * kPiD * fc / p.sampleRate);
            s.slewY += std::clamp(x - s.slewY, -maxStep, maxStep);
            s.slewY = std::clamp(s.slewY, -1.5f, 1.5f);       // rails (state is the output node)
            return fastTanh(s.slewY);
        }

        case DistType::Transformer:
        {
            // Core saturation: the band below ~200 Hz is driven 4x harder into the limiter than the
            // rest, so low end saturates first. A small direction-dependent offset on the LF band
            // (coercivity) gives a light hysteresis loop. Output stage: gentle soft clip.
            const float a = 1.0f - std::exp(-float(2.0 * kPiD * 200.0 / p.sampleRate));
            s.xfLow += a * (x - s.xfLow);
            const float dir = fastTanh(50.0f * (s.xfLow - s.xfPrevLow));
            s.xfPrevLow = s.xfLow;
            const float lowH = s.xfLow - 0.03f * dir;
            const float sat = 0.25f * fastTanh(4.0f * lowH);
            return fastTanh((x - s.xfLow) + sat);
        }

        case DistType::Crossover:
        {
            // Class-B crossover gap: Drive = gap half-width (0 .. 0.25), Tone = softness
            // (-1 hard dead zone .. +1 smooth cubic-like gap). Quieter signals spend proportionally
            // more time in the gap, so distortion rises as level falls.
            const float w = 0.25f * clamp01(p.driveDb / 48.0f);
            if (w < 1.0e-4f) return x;
            const float ax = std::fabs(x), sg = x >= 0.0f ? 1.0f : -1.0f;
            const float hard = sg * std::max(ax - w, 0.0f);
            const float soft = x - w * fastTanh(x / w);
            const float u = clamp01(0.5f * (p.tone + 1.0f));
            return hard + u * (soft - hard);
        }

        case DistType::SelfWarp:
        {
            // Self phase modulation: the (pre-filtered) signal modulates the read position of a short
            // delay line holding itself. Drive = depth (0 .. 400 us), Tone = modulator pre-filter
            // (100 Hz .. 10 kHz one-pole LP), Bias = asymmetry (even-order term on the modulator).
            const float fc = 100.0f * std::pow(100.0f, clamp01(0.5f * (p.tone + 1.0f)));
            const float a = 1.0f - std::exp(-float(2.0 * kPiD * fc / p.sampleRate));
            s.warpLp += a * (x - s.warpLp);
            float m = std::clamp(s.warpLp, -2.0f, 2.0f);
            m += p.bias * m * std::fabs(m);
            const float depth = clamp01(p.driveDb / 48.0f) * float(400.0e-6 * p.sampleRate);   // samples
            const float d0 = float(40.0e-6 * p.sampleRate) + depth;                              // always >= depth
            constexpr int N = ShaperState::kWarp;
            const float d = std::clamp(d0 + depth * m, 1.0f, float(N - 3));
            s.warpBuf[size_t(s.warpPos)] = x;
            const float rp = float(s.warpPos) - d;
            const int i0 = int(std::floor(rp));
            const float frac = rp - float(i0);
            const int j0 = (i0 + N) & (N - 1), j1 = (i0 + 1 + N) & (N - 1);
            const float y = s.warpBuf[size_t(j0)] + frac * (s.warpBuf[size_t(j1)] - s.warpBuf[size_t(j0)]);
            s.warpPos = (s.warpPos + 1) & (N - 1);
            return y;
        }

        case DistType::Sag:
        {
            // Power-supply sag: an envelope follower (20 ms attack, Tone = recovery 50 ms .. 2 s) on
            // the post-drive input lowers the clip threshold, so sustained notes bloom and breathe.
            const float ax = std::fabs(x);
            const float aAtk = 1.0f - std::exp(-float(1.0 / (0.020 * p.sampleRate)));
            const float relS = 0.05f * std::pow(40.0f, clamp01(0.5f * (p.tone + 1.0f)));
            const float aRel = 1.0f - std::exp(-float(1.0 / (double(relS) * p.sampleRate)));
            s.sagEnv += (ax > s.sagEnv ? aAtk : aRel) * (ax - s.sagEnv);
            const float thr = 1.0f / (1.0f + 0.75f * s.sagEnv);
            return thr * fastTanh(x / thr);
        }

        case DistType::Console:
            return console::preampSample(x, s.consoleSt, p.sampleRate);

        default:
            return fastTanh(x);
    }
}

// ---- auto-gain -----------------------------------------------------------------

namespace {

struct AutoGainTable
{
    static constexpr int kSteps = 49;        // 0..48 dB, 1 dB apart
    std::array<std::array<float, kSteps>, size_t(DistType::Count)> comp{};

    AutoGainTable()
    {
        // Measure the RMS gain of each type for a 0.5-peak, 110 Hz sine at 192 kHz, several cycles in
        // so stateful types settle. Compensation = inputRMS / outputRMS, clamped to +-24 dB.
        const double sr = 192000.0, f0 = 110.0;
        const int cycles = 8, n = int(sr / f0 * cycles);
        const int measureFrom = int(sr / f0 * (cycles - 2));
        for (int t = 0; t < int(DistType::Count); ++t)
        {
            for (int d = 0; d < kSteps; ++d)
            {
                ShaperParams p; p.sampleRate = sr; p.baseRate = 48000.0; p.driveDb = float(d);
                p.cheb.fill(0.0f); p.cheb[1] = 1.0f;          // a representative Chebyshev setting (H3)
                ShaperState st;
                const float g = driveIsPreGain(DistType(t)) ? dbToGain(float(d)) : 1.0f;
                double inSq = 0.0, outSq = 0.0; int cnt = 0;
                float dc1 = 0.0f, dcY = 0.0f;
                for (int i = 0; i < n; ++i)
                {
                    const float x = 0.5f * std::sin(float(2.0 * kPiD * f0 * i / sr));
                    float y = shapeSample(DistType(t), x * g, p, st);
                    // DC block like the slot does, so asymmetric types are measured as heard.
                    const float hp = y - dc1 + 0.9995f * dcY; dc1 = y; dcY = hp; y = hp;
                    if (i >= measureFrom) { inSq += double(x) * x; outSq += double(y) * y; ++cnt; }
                }
                const double inRms = std::sqrt(inSq / cnt), outRms = std::sqrt(outSq / cnt);
                float c = outRms > 1e-9 ? float(inRms / outRms) : 1.0f;
                c = std::clamp(c, dbToGain(-24.0f), dbToGain(24.0f));
                comp[size_t(t)][size_t(d)] = c;
            }
        }
    }
};

const AutoGainTable& autoGainTable() { static const AutoGainTable t; return t; }

} // namespace

float autoGainCompensation(DistType type, float driveDb) noexcept
{
    const auto& tab = autoGainTable().comp[size_t(std::clamp(int(type), 0, int(DistType::Count) - 1))];
    const float d = std::clamp(driveDb, 0.0f, 48.0f);
    const int i = std::min(int(d), AutoGainTable::kSteps - 2);
    const float f = d - float(i);
    return tab[size_t(i)] + f * (tab[size_t(i + 1)] - tab[size_t(i)]);
}

} // namespace additive::dsp
