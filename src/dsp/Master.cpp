#include "dsp/Master.h"
#include <algorithm>
#include <cmath>

namespace additive::dsp {

// ---------------------------------------------------------------- Chord Drive
DistType ChordDrive::typeFor(int cdType) noexcept
{
    // "Tape|Tube|Op-Amp|Transformer|Hard Clip|Console"
    switch (cdType)
    {
        default:
        case 0: return DistType::Tape;
        case 1: return DistType::Tube;
        case 2: return DistType::OpAmp;
        case 3: return DistType::Transformer;
        case 4: return DistType::HardClip;
        case 5: return DistType::Console;
    }
}

void ChordDrive::prepare(double sampleRate, int maxBlock)
{
    sr_ = sampleRate; maxBlock_ = maxBlock;
    for (int ch = 0; ch < 2; ++ch)
    {
        up_[ch].prepare(maxBlock); up_[ch].setFactor(kOs);
        down_[ch].prepare(maxBlock); down_[ch].setFactor(kOs);
        os_[ch].assign(size_t(maxBlock) * kOs + 64, 0.0f);
        base_[ch].assign(size_t(maxBlock) + 64, 0.0f);
    }
    const double procRate = sampleRate * kOs;
    sp_.sampleRate = procRate; sp_.baseRate = sampleRate;
    for (auto* s : { &drive_, &tone_, &mix_, &out_ }) s->setTimeMs(5.0f, procRate);
    dcR_ = 1.0f - float(2.0 * kPiD * 5.0 / procRate);
    tiltCoeff_ = 1.0f - std::exp(-float(2.0 * kPiD * 1000.0 / procRate));
    reset();
}

void ChordDrive::reset() noexcept
{
    for (int ch = 0; ch < 2; ++ch) { up_[ch].reset(); down_[ch].reset(); st_[ch] = ShaperState{}; dcX1_[ch] = dcY1_[ch] = tiltLp_[ch] = 0.0f; }
    drive_.snap(drive_.target); tone_.snap(tone_.target); mix_.snap(mix_.target); out_.snap(out_.target);
}

void ChordDrive::setParams(const ParamValues& p) noexcept
{
    const bool wasBypassed = bypass_;
    bypass_ = pb(p, P::cd_bypass);
    type_ = typeFor(pi(p, P::cd_type));
    drive_.setTarget(pf(p, P::cd_drive)); tone_.setTarget(pf(p, P::cd_tone)); mix_.setTarget(pf(p, P::cd_mix)); out_.setTarget(dbToGain(pf(p, P::cd_output)));
    if (wasBypassed && !bypass_) reset();   // engaging: start from clean state and the current targets
}

float ChordDrive::shape(int ch, float x, float driveDb, float tone) noexcept
{
    sp_.driveDb = driveDb; sp_.tone = tone; sp_.bias = 0.0f;
    float y = shapeSample(type_, x * dbToGain(driveDb), sp_, st_[size_t(ch)]);
    const float dc = y - dcX1_[ch] + dcR_ * dcY1_[ch]; dcX1_[ch] = y; dcY1_[ch] = dc; y = dc;
    if (toneIsTilt(type_))
    {
        tiltLp_[ch] += tiltCoeff_ * (y - tiltLp_[ch]);
        const float gHi = std::exp2(tone);
        y = tiltLp_[ch] / gHi + (y - tiltLp_[ch]) * gHi;
    }
    return y * autoGainCompensation(type_, driveDb);   // level stays put as Drive goes up (DECISIONS #47)
}

void ChordDrive::process(float* L, float* R, int n) noexcept
{
    if (bypass_ || n <= 0 || n > maxBlock_) return;
    float* chans[2] = { L, R };
    for (int ch = 0; ch < 2; ++ch) up_[ch].process(chans[ch], os_[ch].data(), n);
    const int m = n * kOs;
    for (int i = 0; i < m; ++i)
    {
        const float driveDb = drive_.next(), tone = tone_.next(), mix = mix_.next(), outG = out_.next();
        for (int ch = 0; ch < 2; ++ch)
        {
            const float x = os_[ch][size_t(i)];
            const float y = shape(ch, x, driveDb, tone);
            os_[ch][size_t(i)] = (x + mix * (y - x)) * outG;
        }
    }
    for (int ch = 0; ch < 2; ++ch) down_[ch].process(os_[ch].data(), chans[ch], n);
}

// ---------------------------------------------------------------- Squash
void Squash::butterworth(Biquad& b, double sr, double hz, bool highpass) noexcept
{
    const double w0 = 2.0 * kPiD * std::clamp(hz, 10.0, 0.45 * sr) / sr;
    const double cw = std::cos(w0), sw = std::sin(w0), alpha = sw / (2.0 * 0.70710678118654752);
    const double a0 = 1.0 + alpha;
    double b0, b1, b2;
    if (highpass) { b0 = (1.0 + cw) * 0.5; b1 = -(1.0 + cw); b2 = (1.0 + cw) * 0.5; }
    else          { b0 = (1.0 - cw) * 0.5; b1 =  (1.0 - cw);  b2 = (1.0 - cw) * 0.5; }
    b.b0 = float(b0 / a0); b.b1 = float(b1 / a0); b.b2 = float(b2 / a0); b.a1 = float(-2.0 * cw / a0); b.a2 = float((1.0 - alpha) / a0);
}

void Squash::updateCrossovers(float lowHz, float highHz) noexcept
{
    if (lowHz == xLow_ && highHz == xHigh_) return;
    xLow_ = lowHz; xHigh_ = highHz;
    butterworth(lp1a_, sr_, lowHz, false); lp1b_ = lp1a_; butterworth(hp1a_, sr_, lowHz, true); hp1b_ = hp1a_;
    butterworth(lp2a_, sr_, highHz, false); lp2b_ = lp2a_; butterworth(hp2a_, sr_, highHz, true); hp2b_ = hp2a_;
}

void Squash::prepare(double sampleRate) noexcept
{
    sr_ = sampleRate;
    for (auto* s : { &depth_, &inG_, &outG_, &up_, &down_ }) s->setTimeMs(10.0f, sampleRate);
    for (auto& b : bands_) b.trim.setTimeMs(10.0f, sampleRate);
    xLow_ = xHigh_ = 0.0f;
    updateCrossovers(90.0f, 2500.0f);
    reset();
}

void Squash::reset() noexcept
{
    for (auto* b : { &lp1a_, &lp1b_, &hp1a_, &hp1b_, &lp2a_, &lp2b_, &hp2a_, &hp2b_ }) b->reset();
    for (auto& b : bands_) { b.env = 0.0f; b.trim.snap(b.trim.target); }
    depth_.snap(depth_.target); inG_.snap(inG_.target); outG_.snap(outG_.target); up_.snap(up_.target); down_.snap(down_.target);
}

void Squash::setParams(const ParamValues& p) noexcept
{
    updateCrossovers(pf(p, P::sq_low_x), pf(p, P::sq_high_x));
    depth_.setTarget(pf(p, P::sq_depth)); up_.setTarget(pf(p, P::sq_up)); down_.setTarget(pf(p, P::sq_down));
    inG_.setTarget(dbToGain(pf(p, P::sq_in))); outG_.setTarget(dbToGain(pf(p, P::sq_out)));
    bands_[0].trim.setTarget(dbToGain(pf(p, P::sq_gain_lo))); bands_[1].trim.setTarget(dbToGain(pf(p, P::sq_gain_mid))); bands_[2].trim.setTarget(dbToGain(pf(p, P::sq_gain_hi)));
    // Time 0..1: attack 0.5 -> 50 ms, release 30 -> 1000 ms (log), shared by the three bands.
    const float t = std::clamp(pf(p, P::sq_time), 0.0f, 1.0f);
    const float atkMs = 0.5f * std::pow(100.0f, t), relMs = 30.0f * std::pow(1000.0f / 30.0f, t);
    atk_ = 1.0f - std::exp(-1.0f / (atkMs * 0.001f * float(sr_)));
    rel_ = 1.0f - std::exp(-1.0f / (relMs * 0.001f * float(sr_)));
    post_ = pi(p, P::sq_position) == 1;
}

// Threshold -20 dBFS per band. Downward: up to 4:1 above it. Upward: half the deficit below it, at most
// +18 dB, nothing below -60 dBFS (so silence is not pumped up). Depth scales both.
float Squash::staticGainDb(float levelDb, float depth, float up, float down) noexcept
{
    constexpr float kThr = -20.0f;
    const float over = std::max(0.0f, levelDb - kThr);
    const float under = levelDb > -60.0f ? std::max(0.0f, kThr - levelDb) : 0.0f;
    return -over * 0.75f * down * depth + std::min(18.0f, under * 0.5f * up * depth);
}

void Squash::process(float* L, float* R, int n) noexcept
{
    if (depth_.target <= 0.0f && depth_.value <= 0.0f) return;   // Depth 0: exact bypass
    for (int i = 0; i < n; ++i)
    {
        const float depth = depth_.next(), up = up_.next(), down = down_.next(), inG = inG_.next(), outG = outG_.next();
        const float wet = std::min(1.0f, depth * 20.0f);
        const float xl = L[i], xr = R[i];
        float in[2] = { xl * inG, xr * inG }, band[3][2];
        for (int ch = 0; ch < 2; ++ch)
        {
            const float low = lp1b_.process(ch, lp1a_.process(ch, in[ch]));
            const float rest = hp1b_.process(ch, hp1a_.process(ch, in[ch]));
            band[0][ch] = low;
            band[1][ch] = lp2b_.process(ch, lp2a_.process(ch, rest));
            band[2][ch] = hp2b_.process(ch, hp2a_.process(ch, rest));
        }
        float yl = 0.0f, yr = 0.0f;
        for (int b = 0; b < 3; ++b)
        {
            Band& bd = bands_[size_t(b)];
            const float peak = std::max(std::fabs(band[b][0]), std::fabs(band[b][1]));
            bd.env += (peak > bd.env ? atk_ : rel_) * (peak - bd.env);
            const float levelDb = 20.0f * std::log10(bd.env + 1.0e-9f);
            const float g = dbToGain(staticGainDb(levelDb, depth, up, down)) * bd.trim.next();
            yl += band[b][0] * g; yr += band[b][1] * g;
        }
        yl *= outG; yr *= outG;
        L[i] = xl + wet * (yl - xl); R[i] = xr + wet * (yr - xr);
    }
}

// ---------------------------------------------------------------- Safety limiter
void SafetyLimiter::prepare(double sampleRate) noexcept
{
    rel_ = 1.0f - std::exp(-1.0f / (0.080f * float(sampleRate)));
    gain_ = 1.0f;
}

void SafetyLimiter::process(float* L, float* R, int n) noexcept
{
    const float thr = threshold();
    for (int i = 0; i < n; ++i)
    {
        const float peak = std::max(std::fabs(L[i]), std::fabs(R[i]));
        const float target = peak > thr ? thr / peak : 1.0f;
        if (target < gain_) gain_ = target;                  // instant attack: this sample is already in bounds
        else gain_ += rel_ * (1.0f - gain_);
        L[i] = std::clamp(L[i] * gain_, -thr, thr);
        R[i] = std::clamp(R[i] * gain_, -thr, thr);
    }
}

} // namespace additive::dsp
