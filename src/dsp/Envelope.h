#pragma once
// ADSR envelope (SPEC §8): A/D/R 0.5 ms – 20 s, sustain 0–1, curve linear <-> exponential, velocity 0–100%.
// Stage timings are exact: attack reaches 1.0 at exactly attackTime, decay reaches sustain at decayTime,
// release reaches 0 at releaseTime (measured from the stage start).
#include "dsp/Common.h"

namespace additive::dsp {

class ADSR
{
public:
    enum class Stage : uint8_t { Idle, Attack, Decay, Sustain, Release };

    struct Settings { float attack = 0.001f, decay = 0.3f, sustain = 1.0f, release = 0.1f, curve = 0.5f, velocity = 0.0f; };

    void setSampleRate(double sr) noexcept { sr_ = sr; }
    void set(const Settings& s) noexcept { s_ = s; }
    const Settings& settings() const noexcept { return s_; }

    void noteOn(float vel) noexcept
    {
        velGain_ = lerp(1.0f, vel, s_.velocity);
        startLevel_ = level_;
        stage_ = Stage::Attack;
        pos_ = 0.0;
        stageLen_ = secondsToSamples(s_.attack);
    }
    void noteOff() noexcept
    {
        if (stage_ == Stage::Idle || stage_ == Stage::Release) return;
        startLevel_ = level_;
        stage_ = Stage::Release;
        pos_ = 0.0;
        stageLen_ = secondsToSamples(s_.release);
    }
    void kill() noexcept { stage_ = Stage::Idle; level_ = 0.0f; startLevel_ = 0.0f; }

    bool isActive() const noexcept { return stage_ != Stage::Idle; }
    bool isReleasing() const noexcept { return stage_ == Stage::Release; }
    Stage stage() const noexcept { return stage_; }
    float level() const noexcept { return level_; }          // unscaled 0..1
    float output() const noexcept { return level_ * velGain_; }

    // Advance one sample, return velocity-scaled output.
    inline float next() noexcept
    {
        switch (stage_)
        {
            case Stage::Idle: return 0.0f;
            case Stage::Attack:
            {
                pos_ += 1.0;
                const float p = float(pos_ / stageLen_);
                if (p >= 1.0f) { level_ = 1.0f; stage_ = Stage::Decay; pos_ = 0.0; stageLen_ = secondsToSamples(s_.decay); startLevel_ = 1.0f; }
                else level_ = startLevel_ + (1.0f - startLevel_) * riseShape(p);
                break;
            }
            case Stage::Decay:
            {
                pos_ += 1.0;
                const float p = float(pos_ / stageLen_);
                if (p >= 1.0f) { level_ = s_.sustain; stage_ = Stage::Sustain; }
                else level_ = startLevel_ + (s_.sustain - startLevel_) * fallShape(p);
                break;
            }
            case Stage::Sustain:
                level_ = s_.sustain;   // follows the knob while held
                break;
            case Stage::Release:
            {
                pos_ += 1.0;
                const float p = float(pos_ / stageLen_);
                if (p >= 1.0f) { level_ = 0.0f; stage_ = Stage::Idle; }
                else level_ = startLevel_ * (1.0f - fallShape(p));
                break;
            }
        }
        return level_ * velGain_;
    }

private:
    double secondsToSamples(float s) const noexcept { return std::max(1.0, double(s) * sr_); }
    // curve 0 = linear, 1 = exponential (analog-style: convex attack, concave decay/release).
    inline float riseShape(float p) const noexcept
    {
        const float e = (1.0f - std::exp(-5.0f * p)) * (1.0f / (1.0f - std::exp(-5.0f)));
        return lerp(p, e, s_.curve);
    }
    inline float fallShape(float p) const noexcept { return riseShape(p); }   // same normalised shape, applied to the drop

    Settings s_;
    double sr_ = 48000.0, pos_ = 0.0, stageLen_ = 1.0;
    float level_ = 0.0f, startLevel_ = 0.0f, velGain_ = 1.0f;
    Stage stage_ = Stage::Idle;
};

} // namespace additive::dsp
