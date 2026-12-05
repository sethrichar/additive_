#include "dsp/Voice.h"

namespace additive::dsp {

void Voice::prepare(double baseRate, int maxBaseBlock, uint32_t seed)
{
    baseRate_ = baseRate; maxBaseBlock_ = maxBaseBlock; seed_ = seed;
    osBuf_.assign(size_t(maxBaseBlock) * 8 + 64, 0.0f);
    ampBuf_.assign(size_t(maxBaseBlock) * 8 + 64, 0.0f);
    baseBuf_.assign(size_t(maxBaseBlock) + 64, 0.0f);
    decim_.prepare(maxBaseBlock);
    noise_.seed(seed);
    setOversampling(osFactor_);
    reset();
}

void Voice::setOversampling(int factor)
{
    osFactor_ = std::clamp(factor, 1, 8);
    procRate_ = baseRate_ * osFactor_;
    osc1_.setRates(procRate_, baseRate_ * 0.5);
    osc2_.setRates(procRate_, baseRate_ * 0.5);
    sub_.setRates(procRate_, baseRate_ * 0.5);
    amp_.setSampleRate(procRate_);
    for (auto& e : envs_) e.setSampleRate(procRate_);
    for (auto* s : { &lvl1_, &lvl2_, &lvlSub_, &lvlNoise_, &shape1_, &shape2_, &shapeSub_, &driveDepth_, &fbAmt_, &fbTone_, &extLvl_ }) s->setTimeMs(5.0f, procRate_);
    for (int i = 0; i < kNumLfos; ++i) lfos_[size_t(i)].prepare(baseRate_ / double(kControlInterval), seed_ * 31u + uint32_t(i) * 101u + 1u);
    noteRng_ = Rng(seed_ * 7u + 3u);
    fbDcR_ = 1.0f - float(2.0 * kPiD * 5.0 / procRate_);                     // 5 Hz DC blocker in the loop
    fbLpCoeff_ = 1.0f - std::exp(-float(2.0 * kPiD * 1000.0 / procRate_));  // tilt pivot ~1 kHz
    matrix_.prepare(procRate_, baseRate_);
    f1_.prepare(procRate_); f2_.prepare(procRate_);
    // Cutoff smoothing runs at the control-tick rate (one step per kControlInterval base samples).
    f1Oct_.setTimeMs(5.0f, baseRate_ / double(kControlInterval));
    f2Oct_.setTimeMs(5.0f, baseRate_ / double(kControlInterval));
    fltBal_.setTimeMs(5.0f, procRate_);
    decim_.setFactor(osFactor_);
}

void Voice::reset()
{
    amp_.kill();
    for (auto& e : envs_) e.kill();
    envOut_.fill(0.0f);
    released_ = true;
    osc1_.reset(); osc2_.reset(); sub_.reset();
    f1_.reset(); f2_.reset();
    fbZ_ = fbDcX1_ = fbDcY1_ = fbLp_ = 0.0f;
    thru_ = false;
    polyPressure_ = 0.0f; src_ = ModSources{};
    // M11: a reset must leave the voice silent at once — drop the post-release tail and clear the
    // distortion / decimator histories, which otherwise ring out the old signal on the next block.
    tailOs_ = 0;
    matrix_.reset();
    decim_.reset();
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

void Voice::noteOn(int note, float velocity, int channel, const ParamValues& base, const VoiceShared& g, bool retrigger, double glideFromSemis, uint64_t order)
{
    note_ = note; velocity_ = velocity; channel_ = channel; order_ = order; released_ = false;
    const bool wasActive = amp_.isActive();
    random_ = noteRng_.nextFloat();
    polyPressure_ = 0.0f;
    // Poly LFOs with Retrigger restart at their start phase on every note-on (SPEC §14).
    for (int i = 0; i < kNumLfos; ++i)
    {
        const LfoSettings ls = lfoSettings(base, i);
        lfos_[size_t(i)].setSettings(ls, g.bpm);
        if (ls.poly && (ls.retrigger || !wasActive)) lfos_[size_t(i)].reset();
    }
    computeModulation(base, g, false);
    const ParamValues& p = modP_;
    startGlide(glideFromSemis, double(note), p);
    amp_.set(envSettings(p, P::env2_attack));
    for (int i = 0; i < 6; ++i) if (i != 1) envs_[size_t(i)].set(envSettings(p, kEnvBase[i]));
    if (!amp_.isActive()) decim_.reset();   // starting from silence: drop any leftover tail history
    tailOs_ = kTailBase * osFactor_;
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
        matrix_.reset();
        matrix_.setParams(p);
        matrix_.snapParams();
        f1_.reset(); f2_.reset();
        fltBal_.snap(pf(p, P::flt_balance));
        fbZ_ = fbDcX1_ = fbDcY1_ = fbLp_ = 0.0f;
        fbAmt_.snap(pf(p, P::fb_amount)); fbTone_.snap(pf(p, P::fb_tone)); extLvl_.snap(pf(p, P::ext_level));
    }
    updateControl(p, g);
    if (fresh) updateFilters(p, true);     // snap cutoffs/coefficients: no ramp from the previous note
}

void Voice::changeNote(int note, const ParamValues& base, const VoiceShared& g, bool retrigger, float velocity)
{
    note_ = note; released_ = false;
    if (retrigger) { random_ = noteRng_.nextFloat(); for (int i = 0; i < kNumLfos; ++i) if (lfoSettings(base, i).poly) lfos_[size_t(i)].reset(); }
    computeModulation(base, g, false);
    const ParamValues& p = modP_;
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
    tailOs_ = 0;
}

void Voice::controlTick(const ParamValues& base, const VoiceShared& g)
{
    computeModulation(base, g, true);
    updateControl(modP_, g);
}

// Build the source vector (SPEC §14) and apply the mod matrix. Per-voice sources: ENV4-6, poly LFOs,
// velocity, key, random-per-note, poly aftertouch. Global ones come from the shared state / parameters.
void Voice::computeModulation(const ParamValues& base, const VoiceShared& g, bool advanceLfos)
{
    for (int i = 0; i < kNumLfos; ++i)
    {
        const LfoSettings ls = lfoSettings(base, i);
        LFO& l = lfos_[size_t(i)];
        l.setSettings(ls, g.bpm);
        float v;
        if (ls.poly)
        {
            if (advanceLfos)
            {
                // Sync without Retrigger locks to the host grid; with Retrigger the phase belongs to the note.
                const double hostPhase = (ls.sync && g.playing && g.ppqValid && !ls.retrigger)
                    ? (g.ppq / syncDivisionBeats(ls.division)) - std::floor(g.ppq / syncDivisionBeats(ls.division)) : -1.0;
                l.tick(hostPhase);
            }
            v = l.value();
        }
        else v = g.globalLfo[size_t(i)];
        src_[ModSrc(int(ModSrc::Lfo1) + i)] = v;
    }
    src_[ModSrc::Env4] = envOut_[3]; src_[ModSrc::Env5] = envOut_[4]; src_[ModSrc::Env6] = envOut_[5];
    src_[ModSrc::Velocity] = velocity_;
    src_[ModSrc::Key] = float(note_) / 127.0f;
    src_[ModSrc::Random] = random_;
    src_[ModSrc::ModWheel] = g.modWheel;
    src_[ModSrc::PitchBend] = g.pitchBend;
    src_[ModSrc::Aftertouch] = g.channelPressure;
    src_[ModSrc::PolyAftertouch] = polyPressure_;
    src_[ModSrc::Macro1] = pf(base, P::macro1); src_[ModSrc::Macro2] = pf(base, P::macro2);
    src_[ModSrc::Macro3] = pf(base, P::macro3); src_[ModSrc::Macro4] = pf(base, P::macro4);
    applyModMatrix(base, src_, modP_);
}

void Voice::updateControl(const ParamValues& p, const VoiceShared& g)
{
    amp_.set(envSettings(p, P::env2_attack));
    for (int i = 0; i < 6; ++i) if (i != 1) envs_[size_t(i)].set(envSettings(p, kEnvBase[i]));
    driveDepth_.setTarget(pf(p, P::env1_depth));
    matrix_.setParams(p);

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
    fbAmt_.setTarget(pf(p, P::fb_amount)); fbTone_.setTarget(pf(p, P::fb_tone)); extLvl_.setTarget(pf(p, P::ext_level));
    fbTap_ = pi(p, P::fb_tap); fbSign_ = pb(p, P::fb_invert) ? -1.0f : 1.0f;
    updateFilters(p, false);
}

void Voice::startThru(const ParamValues& p, const VoiceShared& g)
{
    noteOn(60, 1.0f, 1, p, g, true, -1.0, 0);   // fresh state: smoothers snapped, filters/matrix reset
    amp_.kill(); for (auto& e : envs_) e.kill();
    thru_ = true; released_ = false; tailOs_ = 0;
}

// ENV3 at +-100% sweeps up to this many octaves (the full 20 Hz .. 20 kHz range is ~10).
static constexpr double kEnv3Octaves = 10.0;

void Voice::updateFilters(const ParamValues& p, bool snap)
{
    // Key track is relative to C4 (MIDI 60) and follows the glided pitch (no bend).
    const double keyOct = (pitchCur_ - 60.0) / 12.0;
    const bool married = pb(p, P::flt_married);
    double f1Oct = std::log2(double(pf(p, P::f1_cutoff)))
                 + double(pf(p, P::f1_keytrack)) * keyOct
                 + double(envOut_[2]) * double(pf(p, P::env3_amount)) * kEnv3Octaves;
    // Married: F1's knob, key track and ENV3 drive both filters; F2 Cutoff becomes a semitone offset.
    double f2Oct = married ? f1Oct + double(pf(p, P::flt_offset)) / 12.0
                           : std::log2(double(pf(p, P::f2_cutoff))) + double(pf(p, P::f2_keytrack)) * keyOct;
    if (snap) { f1Oct_.snap(float(f1Oct)); f2Oct_.snap(float(f2Oct)); }
    else      { f1Oct_.setTarget(float(f1Oct)); f2Oct_.setTarget(float(f2Oct)); f1Oct_.next(); f2Oct_.next(); }
    const int ramp = snap ? 0 : kControlInterval * osFactor_;
    f1_.setControl(std::exp2(double(f1Oct_.value)), pf(p, P::f1_res), pf(p, P::f1_drive), F1Mode(pi(p, P::f1_mode)), ramp);
    f2_.setControl(std::exp2(double(f2Oct_.value)), pf(p, P::f2_res), pf(p, P::f2_drive), F2Mode(pi(p, P::f2_mode)), ramp);
    fltRouting_ = pi(p, P::flt_routing);
    fltBal_.setTarget(pf(p, P::flt_balance));
}

// Loop limiter at the mixer sum (SPEC §6.3 "held in check by a soft limiter in the loop"). Exact unity below
// the knee (1.0) so the oscillators pass untouched; above it a soft knee that asymptotes at 1.2. The
// headroom matters: a runaway loop makes hard-edged waveforms, and the 20 Hz high-pass of Filter 2 plus
// the decimator add ~55 % overshoot on those edges at C3, so 1.2 at the mixer is what keeps the voice
// under +6 dBFS (DECISIONS #41).
constexpr float kLoopKnee = 1.0f, kLoopRange = 0.2f;
static inline float loopLimit(float x) noexcept
{
    const float a = std::fabs(x);
    if (a <= kLoopKnee) return x;
    const float y = kLoopKnee + kLoopRange * (1.0f - std::exp(-(a - kLoopKnee) * (1.0f / kLoopRange)));
    return x < 0.0f ? -y : y;
}

void Voice::render(float* out, int nBase, const ParamValues& p, const float* extOs)
{
    const bool pinkNoise = pi(p, P::noise_type) == 1;
    const bool osc2On = pb(p, P::osc2_on), osc1On = pb(p, P::osc1_on);
    const bool subOn = pf(p, P::sub_level) > 0.0f || !lvlSub_.isSettled();
    const bool noiseOn = pf(p, P::noise_level) > 0.0f || !lvlNoise_.isSettled();
    const int n = nBase * osFactor_;
    float* buf = osBuf_.data();
    // Noise is generated at the oversampled rate and decimated; scale so its in-band level is OS-independent.
    const float noiseScale = std::sqrt(float(osFactor_));

    // One pass per proc-rate sample through the whole chain. The amp envelope decides, before anything
    // else advances, the exact sample at which the voice dies (envelope idle + tail flushed): nothing
    // after `alive` runs, so the voice's state at death is identical whatever the chunking.
    int alive = n;
    for (int i = 0; i < n; ++i)
    {
        if (!thru_ && !amp_.isActive() && tailOs_ == 0) { alive = i; break; }
        // 1. sources -> mixer
        float s = 0.0f;
        const float l1 = lvl1_.next(), l2 = lvl2_.next(), ls = lvlSub_.next(), ln = lvlNoise_.next();
        const float sh1 = shape1_.next(), sh2 = shape2_.next(), shs = shapeSub_.next();
        if (!thru_)
        {
            if (osc1On || l1 > 0.0f) s += l1 * osc1_.next(sh1);
            if (osc2On || l2 > 0.0f) s += l2 * osc2_.next(sh2);
            if (subOn)   s += ls * sub_.next(shs);
            if (noiseOn) s += ln * noiseScale * noise_.next(pinkNoise);
        }
        const float el = extLvl_.next();
        if (extOs) s += el * extOs[i];
        const float fbA = fbAmt_.next();
        const bool fbOn = fbA > 1.0e-7f || fbZ_ != 0.0f;
        if (fbOn) s = loopLimit(s + fbA * fbZ_);            // feedback, delayed by exactly one proc-rate sample
        // 2. ENV1 drive VCA (bypassed on the thru voice)
        const float e1 = envs_[0].next();
        const float depth = driveDepth_.next();
        float x = thru_ ? s : s * ((1.0f - depth) + depth * e1);
        envOut_[0] = e1;
        // 3. distortion matrix
        x = matrix_.processSample(x);
        const float postDist = x;
        // 4. filters: Series F1 -> F2 / Series F2 -> F1 / Parallel with balance
        const float bal = fltBal_.next();
        switch (fltRouting_)
        {
            default:
            case 0: x = f2_.process(f1_.process(x)); break;
            case 1: x = f1_.process(f2_.process(x)); break;
            case 2:
            {
                const float a = f1_.process(x), b = f2_.process(x);
                x = a * std::min(1.0f, 1.0f - bal) + b * std::min(1.0f, 1.0f + bal);
                break;
            }
        }
        // 5. feedback path: tap -> DC blocker -> tilt tone -> soft limiter -> polarity (read next sample)
        const float tone = fbTone_.next();
        if (fbOn)
        {
            const float tap = fbTap_ == 0 ? postDist : x;
            const float dc = tap - fbDcX1_ + fbDcR_ * fbDcY1_; fbDcX1_ = tap; fbDcY1_ = dc;
            fbLp_ += fbLpCoeff_ * (dc - fbLp_);
            const float gHi = std::exp2(tone);
            const float tilted = fbLp_ / gHi + (dc - fbLp_) * gHi;      // +-6 dB tilt around 1 kHz
            fbZ_ = fbSign_ * fastTanh(tilted);
        }
        // 6. ENV2 amp VCA (bypassed on the thru voice) + the remaining envelopes
        const float a = thru_ ? 1.0f : amp_.next();
        buf[i] = x * a;
        envOut_[2] = envs_[2].next(); envOut_[3] = envs_[3].next(); envOut_[4] = envs_[4].next(); envOut_[5] = envs_[5].next();
        // Tail: while the amp envelope sounds keep the tail armed; once idle, count it down so the
        // decimator flushes to exact zeros before the voice is reported inactive.
        if (thru_) {}
        else if (amp_.isActive()) tailOs_ = kTailBase * osFactor_;
        else if (tailOs_ > 0) --tailOs_;
    }
    envOut_[1] = thru_ ? 1.0f : amp_.output();
    for (int i = alive; i < n; ++i) buf[i] = 0.0f;       // dead region is exact silence
    // 7. Decimate to base rate and accumulate
    float* base = baseBuf_.data();
    decim_.process(buf, base, nBase);
    // NaN/Inf guard (SPEC §13): a voice that produced a non-finite sample is killed and contributes nothing.
    for (int i = 0; i < nBase; ++i)
        if (!std::isfinite(base[i])) { kill(); matrix_.reset(); f1_.reset(); f2_.reset(); decim_.reset(); fbZ_ = fbDcX1_ = fbDcY1_ = fbLp_ = 0.0f; tailOs_ = 0; return; }
    for (int i = 0; i < nBase; ++i) out[i] += base[i];
}

} // namespace additive::dsp
