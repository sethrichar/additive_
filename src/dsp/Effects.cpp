#include "dsp/Effects.h"
#include "dsp/Modulation.h"   // syncDivisionBeats
#include <algorithm>
#include <cmath>

namespace additive::dsp {

// Denormal / tiny-value flush for recursive state (SPEC M10 acceptance: silence must stay cheap).
// Threshold -180 dBFS: far below anything audible or representable in 24-bit, but it lets a decaying loop reach
// exact zero in seconds rather than drifting around 1e-15 for minutes (DECISIONS #55).
static inline float flush(float x) noexcept { return std::fabs(x) < 1.0e-9f ? 0.0f : x; }
static inline float onePoleCoeff(double hz, double sr) noexcept { return 1.0f - std::exp(-float(2.0 * kPiD * hz / sr)); }

void DelayLine::prepare(int maxSamples) { size_ = std::max(4, maxSamples + 2); buf_.assign(size_t(size_), 0.0f); pos_ = 0; }

// ---------------------------------------------------------------- Chorus
void Chorus::prepare(double sampleRate, int /*maxBlock*/)
{
    sr_ = sampleRate;
    for (auto& d : dl_) d.prepare(int(0.012 * sampleRate) + 8);
    mix_.setTimeMs(10.0f, sampleRate); rate_.setTimeMs(200.0f, sampleRate); depth_.setTimeMs(200.0f, sampleRate);
    lpCoeff_ = onePoleCoeff(6500.0, sampleRate);     // BBD anti-alias / reconstruction rolloff
    reset();
}

void Chorus::reset() noexcept
{
    for (auto& d : dl_) d.reset();
    lp_[0] = lp_[1] = 0.0f; phase_ = 0.0f;
    mix_.snap(mix_.target); rate_.snap(rate_.target); depth_.snap(depth_.target);
}

void Chorus::setParams(const ParamValues& p) noexcept
{
    const bool was = bypass_;
    bypass_ = pb(p, P::ch_bypass); hiss_ = pb(p, P::ch_hiss);
    mix_.setTarget(pf(p, P::ch_mix));
    // Two-button voicing: I slow/shallow, II a bit faster/deeper, I+II fast and shallow (vibrato-like).
    switch (pi(p, P::ch_mode))
    {
        default:
        case 0: rate_.setTarget(0.513f); depth_.setTarget(0.0010f * float(sr_)); break;
        case 1: rate_.setTarget(0.863f); depth_.setTarget(0.0014f * float(sr_)); break;
        case 2: rate_.setTarget(9.75f);  depth_.setTarget(0.00025f * float(sr_)); break;
    }
    if (was && !bypass_) reset();
}

void Chorus::process(float* L, float* R, int n) noexcept
{
    if (bypass_) return;
    const float centre = 0.0035f * float(sr_);
    for (int i = 0; i < n; ++i)
    {
        const float mix = mix_.next(), rate = rate_.next(), depth = depth_.next();
        phase_ += rate / float(sr_); if (phase_ >= 1.0f) phase_ -= 1.0f;
        const float tri = phase_ < 0.5f ? 4.0f * phase_ - 1.0f : 3.0f - 4.0f * phase_;   // -1..1
        const float dL = centre + depth * tri, dR = centre - depth * tri;                 // right inverted: stereo
        const float xl = L[i], xr = R[i];
        const float inMono = 0.5f * (xl + xr);
        dl_[0].write(inMono); dl_[1].write(inMono);
        float wl = dl_[0].read(dL), wr = dl_[1].read(dR);
        lp_[0] = flush(lp_[0] + lpCoeff_ * (wl - lp_[0])); lp_[1] = flush(lp_[1] + lpCoeff_ * (wr - lp_[1]));
        wl = lp_[0]; wr = lp_[1];
        if (hiss_) { const float h = 3.0e-4f * rng_.nextBipolar(); wl += h; wr += 3.0e-4f * rng_.nextBipolar() - h * 0.0f; }
        L[i] = xl + mix * wl; R[i] = xr + mix * wr;
    }
}

// ---------------------------------------------------------------- Delay
double Delay::timeMsFor(const ParamValues& p, double bpm) noexcept
{
    double ms = double(pf(p, P::dl_time));
    if (pb(p, P::dl_sync)) ms = syncDivisionBeats(pi(p, P::dl_div)) * 60.0 / std::max(1.0, bpm) * 1000.0;
    return std::clamp(ms, 1.0, 2000.0);
}

void Delay::prepare(double sampleRate, int /*maxBlock*/)
{
    sr_ = sampleRate;
    for (auto& d : dl_) d.prepare(int(2.05 * sampleRate) + 64);
    mix_.setTimeMs(10.0f, sampleRate); fb_.setTimeMs(10.0f, sampleRate); tone_.setTimeMs(10.0f, sampleRate);
    timeSlew_ = onePoleCoeff(1.0 / (2.0 * kPiD * 0.060), sampleRate);   // ~60 ms time constant: BBD-style pitch glide on time changes
    tiltCoeff_ = onePoleCoeff(1000.0, sampleRate);
    hpCoeff_ = onePoleCoeff(60.0, sampleRate);
    snapTime_ = true;
    reset();
}

void Delay::reset() noexcept
{
    for (auto& d : dl_) d.reset();
    lp_[0] = lp_[1] = tiltLp_[0] = tiltLp_[1] = hp_[0] = hp_[1] = 0.0f;
    wowPhase_ = flutterPhase_ = 0.0f; timeCur_ = timeTarget_; snapTime_ = true;
    mix_.snap(mix_.target); fb_.snap(fb_.target); tone_.snap(tone_.target);
}

void Delay::setParams(const ParamValues& p, double bpm) noexcept
{
    const bool was = bypass_;
    bypass_ = pb(p, P::dl_bypass); tape_ = pi(p, P::dl_mode) == 1; pingpong_ = pb(p, P::dl_pingpong);
    mix_.setTarget(pf(p, P::dl_mix)); fb_.setTarget(pf(p, P::dl_feedback)); tone_.setTarget(pf(p, P::dl_tone));
    const double ms = timeMsFor(p, bpm);
    timeTarget_ = float(ms * 0.001 * sr_);
    wowDepth_ = tape_ ? pf(p, P::dl_wow) : 0.0f;
    // BBD: the loop low-pass follows the clock — longer times are darker (12 kHz at <= 50 ms down to ~1.9 kHz at 2 s).
    const double bbdHz = std::clamp(12000.0 * std::sqrt(50.0 / ms), 1500.0, 12000.0);
    lpCoeff_ = onePoleCoeff(tape_ ? 8000.0 : bbdHz, sr_);
    if (snapTime_ || (was && !bypass_)) { timeCur_ = timeTarget_; snapTime_ = false; }
    if (was && !bypass_) reset();
}

void Delay::process(float* L, float* R, int n) noexcept
{
    if (bypass_) return;
    for (int i = 0; i < n; ++i)
    {
        const float mix = mix_.next(), fb = fb_.next(), tone = tone_.next();
        timeCur_ += timeSlew_ * (timeTarget_ - timeCur_);
        if (std::fabs(timeTarget_ - timeCur_) < 1.0e-3f) timeCur_ = timeTarget_;
        float t = timeCur_;
        if (wowDepth_ > 0.0f)
        {
            // Tape: slow wow (0.6 Hz) + flutter (6.3 Hz), up to 0.3 % of the delay time at depth 1.
            wowPhase_ += 0.6f / float(sr_); if (wowPhase_ >= 1.0f) wowPhase_ -= 1.0f;
            flutterPhase_ += 6.3f / float(sr_); if (flutterPhase_ >= 1.0f) flutterPhase_ -= 1.0f;
            const float m = 0.7f * std::sin(2.0f * kPi * wowPhase_) + 0.3f * std::sin(2.0f * kPi * flutterPhase_);
            t *= 1.0f + 0.003f * wowDepth_ * m;
        }
        const float xl = L[i], xr = R[i];
        const float wl = dl_[0].read(t), wr = dl_[1].read(t);
        // Feedback path: tone tilt -> mode colouring (BBD LP / tape LP + HP + saturation) -> soft limit.
        float fl = pingpong_ ? wr : wl, fr = pingpong_ ? wl : wr;
        float* fbv[2] = { &fl, &fr };
        for (int ch = 0; ch < 2; ++ch)
        {
            float v = *fbv[ch] * fb;
            tiltLp_[ch] = flush(tiltLp_[ch] + tiltCoeff_ * (v - tiltLp_[ch]));
            const float gHi = std::exp2(tone);
            v = tiltLp_[ch] / gHi + (v - tiltLp_[ch]) * gHi;
            lp_[ch] = flush(lp_[ch] + lpCoeff_ * (v - lp_[ch])); v = lp_[ch];
            if (tape_) { hp_[ch] = flush(hp_[ch] + hpCoeff_ * (v - hp_[ch])); v -= hp_[ch]; v = 1.25f * fastTanh(v * 0.8f); }
            else v = fastTanh(v);
            *fbv[ch] = v;
        }
        const float inL = pingpong_ ? 0.5f * (xl + xr) : xl, inR = pingpong_ ? 0.0f : xr;
        dl_[0].write(flush(inL + fl)); dl_[1].write(flush(inR + fr));
        L[i] = xl + mix * wl; R[i] = xr + mix * wr;
    }
}

// ---------------------------------------------------------------- Reverb
// Dattorro plate constants at 29761 Hz (J. Dattorro, "Effect Design Part 1", JAES 1997).
namespace {
constexpr double kDattorroRate = 29761.0;
constexpr int kInAp[4] = { 142, 107, 379, 277 };
constexpr float kInApG[4] = { 0.75f, 0.75f, 0.625f, 0.625f };
constexpr int kTankAp[4] = { 672, 1800, 908, 2656 };
constexpr float kTankApG[4] = { 0.70f, 0.50f, 0.70f, 0.50f };
constexpr int kTankDl[4] = { 4453, 3720, 4217, 3163 };
constexpr int kExcursion = 16;
}

void Reverb::prepare(double sampleRate, int /*maxBlock*/)
{
    sr_ = sampleRate; scale_ = float(sampleRate / kDattorroRate);
    pre_.prepare(int(0.26 * sampleRate) + 8);
    for (int i = 0; i < 4; ++i) { inAp_[i].dl.prepare(int(kInAp[i] * scale_) + 4); inAp_[i].g = kInApG[i]; inAp_[i].len = int(kInAp[i] * scale_); }
    for (int i = 0; i < 4; ++i) { tankAp_[i].dl.prepare(int(kTankAp[i] * scale_ * 1.6f) + kExcursion * 2 + 8); tankAp_[i].g = kTankApG[i]; }
    for (int i = 0; i < 4; ++i) tankDl_[i].prepare(int(kTankDl[i] * scale_ * 1.6f) + 8);
    for (auto& s : spring_s_) s.loop.prepare(int(0.08 * sampleRate) + 8);
    mix_.setTimeMs(10.0f, sampleRate); damp_.setTimeMs(50.0f, sampleRate); decayG_.setTimeMs(50.0f, sampleRate); drip_.setTimeMs(50.0f, sampleRate);
    sizeCur_ = -1.0f;
    reset();
}

void Reverb::plateLengths() noexcept
{
    // Size 0..1 -> 0.6 .. 1.5 x the published lengths.
    const float s = (0.6f + 0.9f * size_) * scale_;
    for (int i = 0; i < 4; ++i) { tankAp_[i].len = std::max(2, int(kTankAp[i] * s)); lenScaled_[i] = std::max(2, int(kTankDl[i] * s)); }
    sizeCur_ = size_;
}

void Reverb::reset() noexcept
{
    pre_.reset();
    for (auto& a : inAp_) a.dl.reset();
    for (auto& a : tankAp_) a.dl.reset();
    for (auto& d : tankDl_) d.reset();
    tankLp_[0] = tankLp_[1] = bwLp_ = 0.0f; ySt_[0] = ySt_[1] = 0.0f; modPhase_ = 0.0f;
    for (auto& s : spring_s_) { s.loop.reset(); std::fill(std::begin(s.ap), std::end(s.ap), 0.0f); s.lp = 0.0f; s.state = 0.0f; }
    mix_.snap(mix_.target); damp_.snap(damp_.target); decayG_.snap(decayG_.target); drip_.snap(drip_.target);
}

void Reverb::setParams(const ParamValues& p) noexcept
{
    const bool was = bypass_;
    bypass_ = pb(p, P::rv_bypass); spring_ = pi(p, P::rv_mode) == 1;
    mix_.setTarget(pf(p, P::rv_mix));
    size_ = std::clamp(pf(p, P::rv_size), 0.0f, 1.0f);
    if (size_ != sizeCur_) plateLengths();
    rt60_ = std::max(0.2f, pf(p, P::rv_decay));
    predelaySamples_ = std::max(1.0f, pf(p, P::rv_predelay) * 0.001f * float(sr_));
    damp_.setTarget(std::clamp(pf(p, P::rv_damping), 0.0f, 1.0f));
    tension_ = std::clamp(pf(p, P::rv_tension), 0.0f, 1.0f);
    drip_.setTarget(std::clamp(pf(p, P::rv_drip), 0.0f, 1.0f));
    // Decay gain per pass so the loop loses 60 dB in rt60 seconds.
    if (!spring_)
    {
        // One tank half: mod allpass + delay + allpass + delay. The decay gain is applied twice per half
        // (after the damping LP and at the half's output, as in the published figure), hence the /2.
        const double halfSamples = 0.5 * double(tankAp_[0].len + lenScaled_[0] + tankAp_[1].len + lenScaled_[1] + tankAp_[2].len + lenScaled_[2] + tankAp_[3].len + lenScaled_[3]);
        decayG_.setTarget(float(std::pow(10.0, -3.0 * (halfSamples / sr_) / rt60_ / 2.0)));
        // The tank's diffusion allpasses ring on their own (0.7 at 672 samples ~ 0.45 s RT60, 0.5 at 1800 ~ 0.6 s),
        // which would floor short decays; ease them off below 1.5 s so Decay stays honest down to ~0.5 s.
        const float dif = std::clamp(rt60_ / 1.5f, 0.3f, 1.0f);
        tankAp_[0].g = tankAp_[2].g = 0.70f * dif; tankAp_[1].g = tankAp_[3].g = 0.50f * dif;
    }
    else
    {
        // Loop delay 55 -> 22 ms with tension; dispersive chain adds its DC group delay (1+a)/(1-a) per stage.
        const float a = 0.35f + 0.4f * tension_;
        for (int ch = 0; ch < 2; ++ch)
        {
            Spring& s = spring_s_[ch];
            s.apCoeff = a;
            s.lenSamples = (0.055f - 0.033f * tension_) * float(sr_) * (ch == 0 ? 1.0f : 1.07f);
        }
        const float chainDelay = float(kChain) * (1.0f + a) / (1.0f - a);
        const double loopSamples = double(spring_s_[0].lenSamples) + chainDelay;
        // The ~3 kHz transducer low-pass in the loop makes the broadband decay ~25 % faster than the DC gain
        // alone predicts (measured); compensate so Decay reads as the broadband RT60.
        decayG_.setTarget(float(std::pow(10.0, -3.0 * (loopSamples / sr_) / (rt60_ / 0.75f))));
    }
    if (was && !bypass_) reset();
}

float Reverb::plateHalf(int half, float in, float decayG) noexcept
{
    const int a0 = half == 0 ? 0 : 2, a1 = a0 + 1, d0 = half == 0 ? 0 : 2, d1 = d0 + 1;
    // Modulated decay-diffusion allpass (excursion ~16 samples at 29.8 kHz, slow sine, halves in quadrature).
    const float mod = float(kExcursion) * scale_ * std::sin(2.0f * kPi * (modPhase_ + (half == 0 ? 0.0f : 0.25f)));
    float v = tankAp_[a0].process(in, float(tankAp_[a0].len) + mod);
    tankDl_[d0].write(v); v = tankDl_[d0].readInt(lenScaled_[d0]);
    const float damp = damp_.value;
    tankLp_[half] = flush(tankLp_[half] + (1.0f - 0.9995f * damp) * (v - tankLp_[half]));   // damping 0: ~no LP, 1: heavy
    v = tankLp_[half] * decayG;
    v = tankAp_[a1].process(v, float(tankAp_[a1].len));
    tankDl_[d1].write(v);
    return flush(tankDl_[d1].readInt(lenScaled_[d1]) * decayG);
}

void Reverb::process(float* L, float* R, int n) noexcept
{
    if (bypass_) return;
    for (int i = 0; i < n; ++i)
    {
        const float mix = mix_.next(), decayG = decayG_.next(), drip = drip_.next(); damp_.next();
        const float xl = L[i], xr = R[i];
        pre_.write(0.5f * (xl + xr));
        const float x = pre_.read(predelaySamples_);
        float wl, wr;
        if (!spring_)
        {
            bwLp_ = flush(bwLp_ + 0.9995f * (x - bwLp_));
            float v = bwLp_;
            for (int k = 0; k < 4; ++k) v = inAp_[k].process(v, float(inAp_[k].len));
            // Figure-eight tank: each half is fed by the input plus the other half's output.
            const float inL = v + ySt_[1], inR = v + ySt_[0];
            const float outL = plateHalf(0, inL, decayG), outR = plateHalf(1, inR, decayG);
            ySt_[0] = outL; ySt_[1] = outR;
            modPhase_ += 1.0f / float(sr_); if (modPhase_ >= 1.0f) modPhase_ -= 1.0f;   // 1 Hz
            // Output taps (Dattorro, scaled). Left listens mostly to the right half and vice versa.
            auto tap = [&](int dl, int at) { return tankDl_[dl].readInt(std::max(1, int(at * (float(lenScaled_[dl]) / float(kTankDl[dl]))))); };
            auto apTap = [&](int ap, int at) { return tankAp_[ap].dl.readInt(std::max(1, int(at * (float(tankAp_[ap].len) / float(kTankAp[ap]))))); };
            wl = 0.6f * (tap(2, 266) + tap(2, 2974) - apTap(3, 1913) + tap(3, 1996) - tap(0, 1990) - apTap(1, 187) - tap(1, 1066));
            wr = 0.6f * (tap(0, 353) + tap(0, 3627) - apTap(1, 1228) + tap(1, 2673) - tap(2, 2111) - apTap(3, 335) - tap(3, 121));
        }
        else
        {
            float outs[2];
            for (int ch = 0; ch < 2; ++ch)
            {
                Spring& s = spring_s_[ch];
                float v = s.loop.read(s.lenSamples);
                // Dispersive chain: first-order allpasses (low frequencies lag), blended by Drip against the plain path.
                float c = v;
                for (int k = 0; k < kChain; ++k)
                {
                    const float y = -s.apCoeff * c + s.ap[k];
                    s.ap[k] = flush(c + s.apCoeff * y);
                    c = y;
                }
                v = v + drip * (c - v);
                s.lp = flush(s.lp + 0.35f * (v - s.lp)); v = s.lp;   // spring transducer rolloff (~3 kHz)
                v = fastTanh(v * decayG);                              // bounded loop
                s.loop.write(flush(x * 0.5f + v));
                outs[ch] = v;
            }
            wl = 1.5f * outs[0]; wr = 1.5f * outs[1];
        }
        L[i] = xl + mix * wl; R[i] = xr + mix * wr;
    }
}

} // namespace additive::dsp
