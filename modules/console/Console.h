#pragma once
// console — a classic British class-A transformer-coupled preamp/EQ channel (SPEC §12.4).
// Plain C++20, no synth or JUCE dependencies: drop the folder into any project (see README.md).
//
//   Input drive -> preamp nonlinearity -> HPF (18 dB/oct) -> low shelf -> mid bell -> high shelf -> output trim
//
// Real-time safe: no allocation after prepare(), no locks, no exceptions.
#include <array>
#include <cmath>

namespace console {

// ---- preamp nonlinearity ---------------------------------------------------------------------

// Per-instance state of the preamp nonlinearity (one per channel / matrix slot).
struct PreampState
{
    float inLow = 0.0f, inPrevLow = 0.0f;   // input transformer: LF band + hysteresis memory
    float outLow = 0.0f;                    // output transformer LF band
    void reset() noexcept { *this = PreampState{}; }
};

// Preamp transfer, one sample. `x` is the post-drive input (unity = nominal operating level),
// `sampleRate` is the rate at which samples arrive (may be oversampled).
//   input transformer (LF-heavy saturation, light hysteresis)
//   -> single-ended class-A stage (soft, asymmetric: even harmonics)
//   -> output transformer (gentle LF saturation)
float preampSample(float x, PreampState& s, double sampleRate) noexcept;

// ---- stepped EQ ------------------------------------------------------------------------------

// Step tables (index 0 = Off where the control has an Off position).
constexpr std::array<double, 5> kHpfHz     { 0.0, 50.0, 80.0, 160.0, 300.0 };
constexpr std::array<double, 5> kLowHz     { 0.0, 35.0, 60.0, 110.0, 220.0 };
constexpr std::array<double, 7> kMidHz     { 0.0, 360.0, 700.0, 1600.0, 3200.0, 4800.0, 7200.0 };
constexpr double kHighHz = 12000.0;
constexpr double kMidQ   = 0.75;          // broad bell

struct Biquad
{
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;   // normalised (a0 = 1)
    double z1 = 0, z2 = 0;                             // transposed direct form II
    void reset() noexcept { z1 = z2 = 0; }
    void identity() noexcept { b0 = 1; b1 = b2 = a1 = a2 = 0; }
    float process(float x) noexcept
    {
        const double y = b0 * x + z1;
        z1 = b1 * x - a1 * y + z2;
        z2 = b2 * x - a2 * y;
        return float(y);
    }
};

// One channel of the linear EQ: 3rd-order Butterworth HPF + low shelf + mid bell + high shelf.
class ChannelEq
{
public:
    void prepare(double sampleRate) noexcept { sr_ = sampleRate; reset(); }
    void reset() noexcept { for (auto* b : { &hp1_, &hp2_, &low_, &mid_, &high_ }) b->reset(); }
    // Step indices into the tables above (0 = Off); gains in dB.
    void set(int hpfStep, int lowStep, double lowGainDb, int midStep, double midGainDb, double highGainDb) noexcept;
    float process(float x) noexcept
    {
        if (hpOn_)  x = hp2_.process(hp1_.process(x));
        if (lowOn_) x = low_.process(x);
        if (midOn_) x = mid_.process(x);
        if (highOn_) x = high_.process(x);
        return x;
    }
private:
    double sr_ = 48000.0;
    Biquad hp1_, hp2_, low_, mid_, high_;
    bool hpOn_ = false, lowOn_ = false, midOn_ = false, highOn_ = false;
};

// ---- channel ---------------------------------------------------------------------------------

struct Params
{
    float input = 0.1f;        // 0..1 drive into the preamp (0 = clean, 1 = +30 dB)
    int   hpf = 0;             // index into kHpfHz
    int   lowFreq = 0;         // index into kLowHz
    float lowGainDb = 0.0f;    // ±16
    int   midFreq = 0;         // index into kMidHz
    float midGainDb = 0.0f;    // ±18
    float highGainDb = 0.0f;   // ±16 at 12 kHz
    float outputDb = 0.0f;     // ±24
    bool  bypass = false;      // true = exact passthrough
};

// Stereo console channel strip. Call prepare(), then setParams() whenever controls change
// (any thread timing; cheap), and process() from the audio thread.
class Console
{
public:
    static constexpr int kChannels = 2;
    static constexpr int kControlInterval = 16;   // gain smoothing / coefficient updates every 16 samples

    void prepare(double sampleRate) noexcept;
    void reset() noexcept;
    void setParams(const Params& p) noexcept;
    // In place. L and R may be the same buffer for mono use (pass R = nullptr).
    void process(float* L, float* R, int n) noexcept;
    float processSample(int channel, float x) noexcept;   // single channel, no smoothing tick
    double sampleRate() const noexcept { return sr_; }
    const Params& params() const noexcept { return params_; }

private:
    void tick() noexcept;        // smooth gains, refresh EQ coefficients
    void applyEq() noexcept;

    double sr_ = 48000.0;
    Params params_{};
    std::array<PreampState, kChannels> pre_{};
    std::array<ChannelEq, kChannels> eq_{};
    // Smoothed values (updated every kControlInterval samples)
    float driveGain_ = 1.0f, driveComp_ = 1.0f, outGain_ = 1.0f;
    float lowDb_ = 0.0f, midDb_ = 0.0f, highDb_ = 0.0f;
    float smooth_ = 0.0f;        // per-tick smoothing coefficient
    int   counter_ = 0;
    bool  eqDirty_ = true;
};

} // namespace console
