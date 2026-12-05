#pragma once
// One synth voice: (oscillators + ext in + feedback) -> mixer -> ENV1 drive VCA -> matrix -> filters
// -> amp env -> decimate. The whole chain runs per sample so the feedback path is a true 1-sample loop.
// Renders mono at the processing (oversampled) rate.
#include "dsp/Common.h"
#include "dsp/Params.h"
#include "dsp/Oscillator.h"
#include "dsp/Envelope.h"
#include "dsp/Matrix.h"
#include "dsp/Filters.h"
#include "dsp/Modulation.h"
#include "dsp/Oversampler.h"
#include <array>
#include <vector>

namespace additive::dsp {

struct VoiceShared
{
    double baseRate = 48000.0;
    double procRate = 48000.0;
    float  pitchBend = 0.0f;      // -1..1
    float  modWheel = 0.0f;
    float  channelPressure = 0.0f;
    // Modulation context for the current control tick (SPEC §14).
    std::array<float, kNumLfos> globalLfo{};   // values of the global (non-poly) LFOs
    double bpm = 120.0;
    double ppq = 0.0;             // host position at this tick (quarter notes)
    bool   playing = false, ppqValid = false;
};

class Voice
{
public:
    void prepare(double baseRate, int maxBaseBlock, uint32_t seed);
    void setOversampling(int factor);        // 1, 2, 4, 8; re-rates the voice chain
    int  oversampling() const noexcept { return osFactor_; }
    void reset();

    // glideFromSemis < 0 means "no glide, start at target".
    void noteOn(int note, float velocity, int channel, const ParamValues& p, const VoiceShared& g, bool retrigger, double glideFromSemis, uint64_t order);
    void changeNote(int note, const ParamValues& p, const VoiceShared& g, bool retrigger, float velocity);   // mono/legato pitch change
    void noteOff();
    void kill();

    // Control tick (every kControlInterval base samples): advance the per-voice LFOs, rebuild the source
    // vector, apply the mod matrix to `base` (-> params()) and update every control-rate consumer.
    void controlTick(const ParamValues& base, const VoiceShared& g);
    // Control-rate consumers (called by controlTick / noteOn with the already-modulated values).
    void updateControl(const ParamValues& p, const VoiceShared& g);
    // Modulated parameter values this voice is currently using.
    const ParamValues& params() const noexcept { return modP_; }
    const ModSources& sources() const noexcept { return src_; }
    float lfo(int i) const noexcept { return lfos_[size_t(i)].value(); }
    float randomPerNote() const noexcept { return random_; }
    // Render `nBase` base-rate samples (internally at the oversampled rate), ADDING into out.
    // `extOs` = external (sidechain) input at the proc rate, nBase * oversampling samples, or nullptr.
    void render(float* out, int nBase, const ParamValues& p, const float* extOs);
    // Thru voice (SPEC §6.4): always on, no oscillators, ENV1/ENV2 bypassed; ext in drives the chain.
    void startThru(const ParamValues& p, const VoiceShared& g);
    bool isThru() const noexcept { return thru_; }

    // A voice stays active for kTailBase base samples after its amp envelope goes idle so the
    // oversampling decimator's filter tail is flushed (otherwise the tail would be cut at a
    // chunk boundary, making the output depend on block size). 128 > 112 (8x worst case: 16+32+64).
    static constexpr int kTailBase = 128;
    bool isActive() const noexcept { return thru_ || amp_.isActive() || tailOs_ > 0; }
    bool isReleased() const noexcept { return released_; }
    int  note() const noexcept { return note_; }
    int  channel() const noexcept { return channel_; }
    float velocity() const noexcept { return velocity_; }
    uint64_t order() const noexcept { return order_; }
    float ampLevel() const noexcept { return amp_.level(); }
    // Envelope outputs sampled at the last control tick (for the mod matrix / tests).
    float env1() const noexcept { return envOut_[0]; }
    float env3() const noexcept { return envOut_[2]; }
    float envOut(int i) const noexcept { return envOut_[size_t(i)]; }   // 0..5 = ENV1..ENV6
    const ADSR& envelope(int i) const noexcept { return i == 1 ? amp_ : envs_[size_t(i)]; }
    double currentPitchSemis() const noexcept { return pitchCur_; }
    // Effective filter cutoffs (Hz) as of the last control tick (after key track / ENV3 / Married).
    double filter1Hz() const noexcept { return f1_.cutoffHz(); }
    double filter2Hz() const noexcept { return f2_.cutoffHz(); }
    double targetPitchSemis() const noexcept { return pitchTarget_; }
    float polyPressure() const noexcept { return polyPressure_; }
    void  setPolyPressure(float v) noexcept { polyPressure_ = v; }

private:
    void computeModulation(const ParamValues& base, const VoiceShared& g, bool advanceLfos);
    void startGlide(double fromSemis, double toSemis, const ParamValues& p);
    void updateFilters(const ParamValues& p, bool snap);
    ADSR::Settings envSettings(const ParamValues& p, P first) const noexcept;

    MorphOsc osc1_, osc2_;
    SubOsc   sub_;
    NoiseGen noise_;
    ADSR     amp_;                       // ENV2
    std::array<ADSR, 6> envs_;           // [0]=ENV1 drive, [2]=ENV3 filter, [3..5]=ENV4-6 ([1] unused; amp_ is ENV2)
    std::array<float, 6> envOut_{};
    Smoother driveDepth_;
    Matrix   matrix_;
    ScreamFilter f1_;
    ShapeFilter  f2_;
    Smoother f1Oct_, f2Oct_;           // smoothed cutoffs in octaves (log2 Hz), stepped per control tick
    Smoother fltBal_;
    int fltRouting_ = 0;
    Decimator decim_;
    int tailOs_ = 0;      // remaining proc-rate samples of post-release tail to render
    bool thru_ = false;
    // Feedback loop (SPEC §6.3): tap -> DC blocker -> tilt -> soft limiter -> polarity -> 1-sample delay -> mixer
    float fbZ_ = 0.0f, fbDcX1_ = 0.0f, fbDcY1_ = 0.0f, fbDcR_ = 0.999f, fbLp_ = 0.0f, fbLpCoeff_ = 0.03f, fbSign_ = 1.0f;
    int fbTap_ = 0;
    Smoother fbAmt_, fbTone_, extLvl_;
    // Modulation (SPEC §14)
    std::array<LFO, kNumLfos> lfos_;
    ModSources src_;
    ParamValues modP_{};
    Rng noteRng_{ 99u };
    float random_ = 0.0f;
    std::vector<float> osBuf_, ampBuf_, baseBuf_;
    int osFactor_ = 1, maxBaseBlock_ = 0;
    uint32_t seed_ = 1;

    Smoother lvl1_, lvl2_, lvlSub_, lvlNoise_, shape1_, shape2_, shapeSub_;

    double baseRate_ = 48000.0, procRate_ = 48000.0;
    int note_ = 60, channel_ = 1;
    float velocity_ = 0.0f, polyPressure_ = 0.0f;
    bool released_ = true;
    uint64_t order_ = 0;

    // Glide state: pitch in semitones, linear ramp over glide time (constant time).
    double pitchCur_ = 60.0, pitchTarget_ = 60.0, pitchStep_ = 0.0;
    int glideSamplesLeft_ = 0;         // base-rate samples remaining, consumed kControlInterval per control tick
};

} // namespace additive::dsp
