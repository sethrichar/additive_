#include "dsp/Voice.h"

namespace additive::dsp {

void Voice::prepare(double baseRate, double procRate, uint32_t seed)
{
    baseRate_ = baseRate; procRate_ = procRate;
    osc1_.setRates(procRate, baseRate * 0.5);
    osc2_.setRates(procRate, baseRate * 0.5);
    sub_.setRates(procRate, baseRate * 0.5);
    noise_.seed(seed);
    amp_.setSampleRate(procRate);
    for (auto& e : envs_) e.setSampleRate(procRate);
    for (auto* s : { &lvl1_, &lvl2_, &lvlSub_, &lvlNoise_, &shape1_, &shape2_, &shapeSub_, &driveDepth_ }) s->setTimeMs(5.0f, procRate);
    reset();
}

void Voice::reset()
{
    amp_.kill();
    for (auto& e : envs_) e.kill();
    envOut_.fill(0.0f);
    released_ = true;
    osc1_.reset(); osc2_.reset(); sub_.reset();
}

namespace {
constexpr P kEnvBase[6] = { P::env1_attack, P::env2_attack, P::env3_attack, P::env4_attack, P::env5_attack, P::env6_attack };
}

ADSR::Settings Voice::envSettings(const ParamValues& p, P first) const noexcept
{
    ADSR::Settings s;
    const auto b = size_t(first);
    s.attack = p[b]; s.decay = p[b + 1]; s.sustain = p[b + 2]; s.release = p[b + 3]; s.curve = p[b + 4]; s.velocity = p[b + 5];
    return s;
}

void Voice::startGlide(double fromSemis, double toSemis, const ParamValues& p)
{
    pitchTarget_ = toSemis;
    const double glideSec = pf(p, P::glide_time);
    if (fromSemis < 0.0 || glideSec <= 0.0)
    {
        pitchCur_ = toSemis; glideSamplesLeft_ = 0; pitchStep_ = 0.0;
        return;
    }
    pitchCur_ = fromSemis;
    glideSamplesLeft_ = std::max(1, int(glideSec * baseRate_ + 0.5));
    pitchStep_ = (toSemis - pitchCur_) / double(glideSamplesLeft_);
}

void Voice::noteOn(int note, float velocity, int channel, const ParamValues& p, const VoiceShared& g, bool retrigger, double glideFromSemis, uint64_t order)
{
    note_ = note; velocity_ = velocity; channel_ = channel; order_ = order; released_ = false;
    startGlide(glideFromSemis, double(note), p);
    amp_.set(envSettings(p, P::env2_attack));
    for (int i = 0; i < 6; ++i) if (i != 1) envs_[size_t(i)].set(envSettings(p, kEnvBase[i]));
    if (retrigger || !amp_.isActive())
    {
        amp_.noteOn(velocity);
        for (int i = 0; i < 6; ++i) if (i != 1) envs_[size_t(i)].noteOn(velocity);
    }
    if (pb(p, P::osc1_reset)) osc1_.reset();
    if (pb(p, P::osc2_reset)) osc2_.reset();
    const bool fresh = retrigger || !amp_.isActive();
    if (fresh)
    {
        lvl1_.snap(pf(p, P::osc1_level) * (pb(p, P::osc1_on) ? 1.0f : 0.0f));
        lvl2_.snap(pf(p, P::osc2_level) * (pb(p, P::osc2_on) ? 1.0f : 0.0f));
        lvlSub_.snap(pf(p, P::sub_level));
        lvlNoise_.snap(pf(p, P::noise_level));
        shape1_.snap(pf(p, P::osc1_shape)); shape2_.snap(pf(p, P::osc2_shape)); shapeSub_.snap(pf(p, P::sub_shape));
        driveDepth_.snap(pf(p, P::env1_depth));
    }
    updateControl(p, g);
}

void Voice::changeNote(int note, const ParamValues& p, const VoiceShared& g, bool retrigger, float velocity)
{
    note_ = note; released_ = false;
    startGlide(pitchCur_, double(note), p);
    if (retrigger)
    {
        velocity_ = velocity;
        amp_.set(envSettings(p, P::env2_attack)); amp_.noteOn(velocity);
        for (int i = 0; i < 6; ++i) if (i != 1) { envs_[size_t(i)].set(envSettings(p, kEnvBase[i])); envs_[size_t(i)].noteOn(velocity); }
    }
    updateControl(p, g);
}

void Voice::noteOff()
{
    released_ = true;
    amp_.noteOff();
    for (auto& e : envs_) e.noteOff();
}

void Voice::kill()
{
    amp_.kill();
    for (auto& e : envs_) e.kill();
    released_ = true;
}

void Voice::updateControl(const ParamValues& p, const VoiceShared& g)
{
    amp_.set(envSettings(p, P::env2_attack));
    for (int i = 0; i < 6; ++i) if (i != 1) envs_[size_t(i)].set(envSettings(p, kEnvBase[i]));
    driveDepth_.setTarget(pf(p, P::env1_depth));

    // Glide: linear in semitones, one control interval per tick, exact arrival at the target.
    if (glideSamplesLeft_ > 0)
    {
        const int step = std::min(glideSamplesLeft_, kControlInterval);
        pitchCur_ += pitchStep_ * step;
        glideSamplesLeft_ -= step;
        if (glideSamplesLeft_ <= 0) { pitchCur_ = pitchTarget_; glideSamplesLeft_ = 0; }
    }

    // Pitch: glide (linear in semitones, exact arrival), bend, transpose.
    const double bend = double(g.pitchBend) * pf(p, P::bend_range);
    const double tr = pf(p, P::transpose);
    const double base = pitchCur_ + bend + tr;
    const double f1 = midiToHz(base + pf(p, P::osc1_coarse) + pf(p, P::osc1_fine) / 100.0);
    const double f2 = midiToHz(base + pf(p, P::osc2_coarse) + pf(p, P::osc2_fine) / 100.0);
    const double fsub = midiToHz(base - (pi(p, P::sub_octave) == 0 ? 12.0 : 24.0));
    osc1_.setFreq(f1); osc2_.setFreq(f2); sub_.setFreq(fsub);

    lvl1_.setTarget(pf(p, P::osc1_level) * (pb(p, P::osc1_on) ? 1.0f : 0.0f));
    lvl2_.setTarget(pf(p, P::osc2_level) * (pb(p, P::osc2_on) ? 1.0f : 0.0f));
    lvlSub_.setTarget(pf(p, P::sub_level));
    lvlNoise_.setTarget(pf(p, P::noise_level));
    shape1_.setTarget(pf(p, P::osc1_shape)); shape2_.setTarget(pf(p, P::osc2_shape)); shapeSub_.setTarget(pf(p, P::sub_shape));
}

void Voice::render(float* out, int n, const ParamValues& p)
{
    const bool pinkNoise = pi(p, P::noise_type) == 1;
    const bool osc2On = pb(p, P::osc2_on), osc1On = pb(p, P::osc1_on);
    const bool subOn = pf(p, P::sub_level) > 0.0f || !lvlSub_.isSettled();
    const bool noiseOn = pf(p, P::noise_level) > 0.0f || !lvlNoise_.isSettled();

    for (int i = 0; i < n; ++i)
    {
        float s = 0.0f;
        const float l1 = lvl1_.next(), l2 = lvl2_.next(), ls = lvlSub_.next(), ln = lvlNoise_.next();
        const float sh1 = shape1_.next(), sh2 = shape2_.next(), shs = shapeSub_.next();
        if (osc1On || l1 > 0.0f) s += l1 * osc1_.next(sh1);
        if (osc2On || l2 > 0.0f) s += l2 * osc2_.next(sh2);
        if (subOn)   s += ls * sub_.next(shs);
        if (noiseOn) s += ln * noise_.next(pinkNoise);
        // ENV1 drive VCA (SPEC §6.2): depth 0 -> constant full level into the matrix.
        const float e1 = envs_[0].next();
        const float depth = driveDepth_.next();
        s *= (1.0f - depth) + depth * e1;
        // M3 inserts the distortion matrix here.
        s *= amp_.next();
        out[i] += s;
        envOut_[2] = envs_[2].next(); envOut_[3] = envs_[3].next(); envOut_[4] = envs_[4].next(); envOut_[5] = envs_[5].next();
        envOut_[0] = e1;
    }
    envOut_[1] = amp_.output();
}

} // namespace additive::dsp
