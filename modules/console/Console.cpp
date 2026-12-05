#include "console/Console.h"
#include <algorithm>

namespace console {

namespace {
constexpr double kPi = 3.141592653589793;

inline float softTanh(float x) noexcept
{
    // Rational tanh approximation, monotonic, |y| < 1.
    const float x2 = x * x;
    return std::clamp(x * (27.0f + x2) / (27.0f + 9.0f * x2), -1.0f, 1.0f);
}

// Transformer core model: the band below `fc` runs into a soft limiter with its knee at `knee`
// (nominal level = 0.5) while the rest passes linearly, so saturation rises as frequency falls.
// A small direction-dependent offset on the LF band (coercivity) gives a light hysteresis loop.
inline float transformer(float x, float& low, float& prevLow, float a, float knee, float hyst) noexcept
{
    low += a * (x - low);
    const float dir = softTanh(50.0f * (low - prevLow));
    prevLow = low;
    const float lowH = low - hyst * dir;
    const float sat = knee * softTanh(lowH / knee);
    return (x - low) + sat;
}

inline double dbToGain(double db) noexcept { return std::pow(10.0, db / 20.0); }

// RBJ cookbook designs (normalised so a0 = 1).
void lowShelf(Biquad& q, double sr, double f0, double gainDb) noexcept
{
    const double A = std::pow(10.0, gainDb / 40.0), w = 2.0 * kPi * f0 / sr, c = std::cos(w);
    const double alpha = std::sin(w) / 2.0 * std::sqrt(2.0);                 // S = 1
    const double sA = 2.0 * std::sqrt(A) * alpha;
    const double a0 = (A + 1) + (A - 1) * c + sA;
    q.b0 = A * ((A + 1) - (A - 1) * c + sA) / a0;
    q.b1 = 2 * A * ((A - 1) - (A + 1) * c) / a0;
    q.b2 = A * ((A + 1) - (A - 1) * c - sA) / a0;
    q.a1 = -2 * ((A - 1) + (A + 1) * c) / a0;
    q.a2 = ((A + 1) + (A - 1) * c - sA) / a0;
}
void highShelf(Biquad& q, double sr, double f0, double gainDb) noexcept
{
    const double A = std::pow(10.0, gainDb / 40.0), w = 2.0 * kPi * f0 / sr, c = std::cos(w);
    const double alpha = std::sin(w) / 2.0 * std::sqrt(2.0);
    const double sA = 2.0 * std::sqrt(A) * alpha;
    const double a0 = (A + 1) - (A - 1) * c + sA;
    q.b0 = A * ((A + 1) + (A - 1) * c + sA) / a0;
    q.b1 = -2 * A * ((A - 1) + (A + 1) * c) / a0;
    q.b2 = A * ((A + 1) + (A - 1) * c - sA) / a0;
    q.a1 = 2 * ((A - 1) - (A + 1) * c) / a0;
    q.a2 = ((A + 1) - (A - 1) * c - sA) / a0;
}
void peaking(Biquad& q, double sr, double f0, double gainDb, double Q) noexcept
{
    const double A = std::pow(10.0, gainDb / 40.0), w = 2.0 * kPi * f0 / sr, c = std::cos(w);
    const double alpha = std::sin(w) / (2.0 * Q);
    const double a0 = 1 + alpha / A;
    q.b0 = (1 + alpha * A) / a0; q.b1 = -2 * c / a0; q.b2 = (1 - alpha * A) / a0;
    q.a1 = -2 * c / a0; q.a2 = (1 - alpha / A) / a0;
}
// 3rd-order Butterworth HPF = 1st-order section + 2nd-order section with Q = 1.
void butterworthHp3(Biquad& first, Biquad& second, double sr, double f0) noexcept
{
    const double K = std::tan(kPi * f0 / sr);
    first.b0 = 1.0 / (1.0 + K); first.b1 = -first.b0; first.b2 = 0.0;
    first.a1 = (K - 1.0) / (K + 1.0); first.a2 = 0.0;
    const double w = 2.0 * kPi * f0 / sr, c = std::cos(w), alpha = std::sin(w) / 2.0;   // Q = 1
    const double a0 = 1 + alpha;
    second.b0 = (1 + c) / 2 / a0; second.b1 = -(1 + c) / a0; second.b2 = (1 + c) / 2 / a0;
    second.a1 = -2 * c / a0; second.a2 = (1 - alpha) / a0;
}
} // namespace

// ---- preamp ----------------------------------------------------------------------------------

float preampSample(float x, PreampState& s, double sampleRate) noexcept
{
    const float aIn  = 1.0f - std::exp(-2.0f * float(kPi) * 120.0f / float(sampleRate));
    const float aOut = 1.0f - std::exp(-2.0f * float(kPi) * 60.0f  / float(sampleRate));
    // Levels: 0.5 = nominal. Knees sit above nominal so the default (low drive) is subtle (~-33 dB THD)
    // and the character arrives as Input drive pushes the stages: LF bloom first, then the class-A rails.
    // 1. input transformer: LF-heavy, light hysteresis
    float y = transformer(x, s.inLow, s.inPrevLow, aIn, 1.2f, 0.02f);
    // 2. class-A single-ended stage: asymmetric transfer (even harmonics), soft rails (knee 2.5)
    y = 2.5f * softTanh((y + 0.06f * y * y) * 0.4f);
    // 3. output transformer: gentler LF saturation, no hysteresis
    float dummy = s.outLow;
    y = transformer(y, s.outLow, dummy, aOut, 2.0f, 0.0f);
    return y;
}

// ---- EQ --------------------------------------------------------------------------------------

void ChannelEq::set(int hpfStep, int lowStep, double lowGainDb, int midStep, double midGainDb, double highGainDb) noexcept
{
    hpfStep = std::clamp(hpfStep, 0, int(kHpfHz.size()) - 1);
    lowStep = std::clamp(lowStep, 0, int(kLowHz.size()) - 1);
    midStep = std::clamp(midStep, 0, int(kMidHz.size()) - 1);
    hpOn_  = hpfStep > 0;  if (hpOn_)  butterworthHp3(hp1_, hp2_, sr_, kHpfHz[size_t(hpfStep)]);
    lowOn_ = lowStep > 0;  if (lowOn_) lowShelf(low_, sr_, kLowHz[size_t(lowStep)], lowGainDb);
    midOn_ = midStep > 0;  if (midOn_) peaking(mid_, sr_, kMidHz[size_t(midStep)], midGainDb, kMidQ);
    highOn_ = std::fabs(highGainDb) > 1.0e-6; if (highOn_) highShelf(high_, sr_, kHighHz, highGainDb);
    // Sections that are off keep processing nothing; clear their state so re-enabling is clean.
    if (!hpOn_) { hp1_.reset(); hp2_.reset(); }
    if (!lowOn_) low_.reset();
    if (!midOn_) mid_.reset();
    if (!highOn_) high_.reset();
}

// ---- channel ---------------------------------------------------------------------------------

void Console::prepare(double sampleRate) noexcept
{
    sr_ = sampleRate;
    for (auto& e : eq_) e.prepare(sampleRate);
    // ~10 ms smoothing in ticks of kControlInterval samples.
    smooth_ = 1.0f - std::exp(-float(kControlInterval) / float(0.010 * sampleRate));
    reset();
}

void Console::reset() noexcept
{
    for (auto& p : pre_) p.reset();
    for (auto& e : eq_) e.reset();
    counter_ = 0;
    // Snap smoothed values to the current targets.
    const float driveDb = 30.0f * std::clamp(params_.input, 0.0f, 1.0f);
    driveGain_ = float(dbToGain(driveDb)); driveComp_ = 1.0f / driveGain_;
    outGain_ = float(dbToGain(params_.outputDb));
    lowDb_ = params_.lowGainDb; midDb_ = params_.midGainDb; highDb_ = params_.highGainDb;
    eqDirty_ = true; applyEq();
}

void Console::setParams(const Params& p) noexcept
{
    const bool eqChanged = p.hpf != params_.hpf || p.lowFreq != params_.lowFreq || p.midFreq != params_.midFreq;
    params_ = p;
    if (eqChanged) eqDirty_ = true;
}

void Console::applyEq() noexcept
{
    for (auto& e : eq_) e.set(params_.hpf, params_.lowFreq, lowDb_, params_.midFreq, midDb_, highDb_);
    eqDirty_ = false;
}

void Console::tick() noexcept
{
    const float driveDb = 30.0f * std::clamp(params_.input, 0.0f, 1.0f);
    const float gTarget = float(dbToGain(driveDb)), oTarget = float(dbToGain(params_.outputDb));
    driveGain_ += smooth_ * (gTarget - driveGain_);
    driveComp_ = 1.0f / driveGain_;
    outGain_ += smooth_ * (oTarget - outGain_);
    bool gainMoved = false;
    for (auto [cur, tgt] : { std::pair<float*, float>{ &lowDb_, params_.lowGainDb }, { &midDb_, params_.midGainDb }, { &highDb_, params_.highGainDb } })
    {
        if (std::fabs(*cur - tgt) > 1.0e-4f) { *cur += smooth_ * (tgt - *cur); if (std::fabs(*cur - tgt) < 1.0e-4f) *cur = tgt; gainMoved = true; }
    }
    if (gainMoved || eqDirty_) applyEq();
}

float Console::processSample(int channel, float x) noexcept
{
    const size_t c = size_t(std::clamp(channel, 0, kChannels - 1));
    // Drive compensation keeps the small-signal level constant: Input changes colour, not loudness.
    float y = preampSample(x * driveGain_, pre_[c], sr_) * driveComp_;
    y = eq_[c].process(y);
    return y * outGain_;
}

void Console::process(float* L, float* R, int n) noexcept
{
    if (params_.bypass)
    {
        // Exact passthrough. Keep the smoothers current so un-bypassing doesn't jump.
        for (int i = 0; i < n; ++i) { if (counter_ == 0) tick(); counter_ = (counter_ + 1) % kControlInterval; }
        return;
    }
    for (int i = 0; i < n; ++i)
    {
        if (counter_ == 0) tick();
        counter_ = (counter_ + 1) % kControlInterval;
        L[i] = processSample(0, L[i]);
        if (R && R != L) R[i] = processSample(1, R[i]);
    }
}

} // namespace console
