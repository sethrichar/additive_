#include "dsp/Synth.h"
#include <cstring>

namespace additive::dsp {

Synth::Synth()
{
    params_ = defaultParams();
    (void) MorphTable::instance();   // build tables off the audio thread
}

Synth::~Synth() = default;

void Synth::prepare(double sampleRate, int maxBlockSize)
{
    sampleRate_ = sampleRate;
    maxBlock_   = maxBlockSize;
    osFactor_   = 1 << std::clamp(pi(params_, P::mx_oversample), 0, 3);
    procRate_   = sampleRate * osFactor_;
    mixBuf_.assign(size_t(maxBlockSize + 64), 0.0f);
    extMono_.assign(size_t(maxBlockSize + 64), 0.0f);
    extOs_.assign(size_t(maxBlockSize) * 8 + 64, 0.0f);
    extUp_.prepare(maxBlockSize); extUp_.setFactor(osFactor_);
    for (size_t i = 0; i < voices_.size(); ++i)
    {
        voices_[i].setOversampling(osFactor_);
        voices_[i].prepare(sampleRate, maxBlockSize, 1000u + uint32_t(i) * 7919u);
    }
    thruVoice_.setOversampling(osFactor_);
    thruVoice_.prepare(sampleRate, maxBlockSize, 99991u);
    thruStarted_ = false;
    for (int i = 0; i < kNumLfos; ++i) { globalLfos_[size_t(i)].prepare(sampleRate / double(kControlInterval), 5000u + uint32_t(i) * 77u); globalLfos_[size_t(i)].setSettings(lfoSettings(params_, i), 120.0); globalLfos_[size_t(i)].reset(); }
    globalP_ = params_; lastVoice_ = -1; blockPos_ = 0;
    rBuf_.assign(size_t(maxBlockSize + 64), 0.0f);
    chord_.prepare(sampleRate, maxBlockSize); chord_.setParams(params_); chord_.reset();
    squash_.prepare(sampleRate); squash_.setParams(params_); squash_.reset();
    width_.prepare(sampleRate); width_.snap(pf(params_, P::width));
    chorus_.prepare(sampleRate, maxBlockSize); chorus_.setParams(params_); chorus_.reset();
    delay_.prepare(sampleRate, maxBlockSize); delay_.setParams(params_, 120.0); delay_.reset();
    reverb_.prepare(sampleRate, maxBlockSize); reverb_.setParams(params_); reverb_.reset();
    limiter_.prepare(sampleRate);
    outGain_.setTimeMs(10.0f, sampleRate);
    outGain_.snap(dbToGain(pf(params_, P::output_gain)));
    console_.prepare(sampleRate);
    console_.setParams(consoleParams());
    reset();
}

console::Params Synth::consoleParams() const noexcept
{
    console::Params c;
    c.input      = pf(globalP_, P::con_input);
    c.hpf        = pi(globalP_, P::con_hpf);
    c.lowFreq    = pi(globalP_, P::con_low_freq);
    c.lowGainDb  = pf(globalP_, P::con_low_gain);
    c.midFreq    = pi(globalP_, P::con_mid_freq);
    c.midGainDb  = pf(globalP_, P::con_mid_gain);
    c.highGainDb = pf(globalP_, P::con_high_gain);
    c.outputDb   = pf(globalP_, P::con_output);
    c.bypass     = pb(globalP_, P::con_bypass);
    return c;
}

void Synth::reset()
{
    for (auto& v : voices_) v.reset();
    for (auto& l : globalLfos_) l.reset();
    lastVoice_ = -1; globalP_ = params_;
    chord_.reset(); squash_.reset(); limiter_.reset(); width_.snap(pf(params_, P::width));
    chorus_.reset(); delay_.reset(); reverb_.reset();
    thruVoice_.reset(); thruStarted_ = false; extUp_.reset();
    console_.reset();
    heldCount_ = 0;
    lastNoteSemis_ = -1.0;
    sampleCounter_ = 0;
    shared_.pitchBend = 0.0f; shared_.modWheel = 0.0f; shared_.channelPressure = 0.0f;
}

int Synth::numActiveVoices() const noexcept
{
    int n = 0;
    for (auto& v : voices_) n += v.isActive() ? 1 : 0;
    return n;
}

// ---- voice allocation (SPEC §4) --------------------------------------------

int Synth::findFreeVoice() const noexcept
{
    for (size_t i = 0; i < voices_.size(); ++i) if (!voices_[i].isActive()) return int(i);
    return -1;
}

// Steal: oldest released first, then the quietest, then the oldest.
int Synth::stealVoice() const noexcept
{
    int best = -1; uint64_t bestOrder = ~0ull;
    for (size_t i = 0; i < voices_.size(); ++i)
        if (voices_[i].isReleased() && voices_[i].order() < bestOrder) { best = int(i); bestOrder = voices_[i].order(); }
    if (best >= 0) return best;
    float quietest = 2.0f; int qi = -1; int ties = 0;
    for (size_t i = 0; i < voices_.size(); ++i)
    {
        const float l = voices_[i].ampLevel();
        if (l < quietest - 1e-6f) { quietest = l; qi = int(i); ties = 1; }
        else if (std::fabs(l - quietest) <= 1e-6f) ++ties;
    }
    if (qi >= 0 && ties == 1) return qi;
    best = 0; bestOrder = voices_[0].order();
    for (size_t i = 1; i < voices_.size(); ++i)
        if (voices_[i].order() < bestOrder) { best = int(i); bestOrder = voices_[i].order(); }
    return best;
}

bool Synth::glideApplies(bool legato) const noexcept
{
    const int mode = pi(params_, P::glide_mode);
    return pf(params_, P::glide_time) > 0.0f && (mode == 0 || legato);
}

void Synth::noteOn(int note, float vel, int channel)
{
    const int mode = pi(params_, P::voice_mode);
    const bool legato = heldCount_ > 0;
    // Maintain the held-note stack (all modes; poly uses it for legato detection).
    for (size_t i = 0; i < heldCount_; ++i)
        if (heldNotes_[i] == note) { for (size_t j = i; j + 1 < heldCount_; ++j) { heldNotes_[j] = heldNotes_[j + 1]; heldVel_[j] = heldVel_[j + 1]; } --heldCount_; break; }
    if (heldCount_ < heldNotes_.size()) { heldNotes_[heldCount_] = uint8_t(note); heldVel_[heldCount_] = vel; ++heldCount_; }

    const double glideFrom = glideApplies(legato) ? lastNoteSemis_ : -1.0;
    // Global LFO + Retrigger: reset on the first note after all notes were released (SPEC §14).
    if (!legato)
        for (int i = 0; i < kNumLfos; ++i)
        {
            const LfoSettings ls = lfoSettings(params_, i);
            if (!ls.poly && ls.retrigger) { globalLfos_[size_t(i)].setSettings(ls, shared_.bpm); globalLfos_[size_t(i)].reset(); shared_.globalLfo[size_t(i)] = globalLfos_[size_t(i)].value(); }
        }

    if (mode == 0) // Poly
    {
        int vi = findFreeVoice();
        if (vi < 0) vi = stealVoice();
        voices_[size_t(vi)].noteOn(note, vel, channel, params_, shared_, true, glideFrom, ++orderCounter_);
        lastVoice_ = vi;
    }
    else // Mono / Legato: voice 0 only
    {
        Voice& v = voices_[0];
        lastVoice_ = 0;
        if (v.isActive() && !v.isReleased() && legato)
        {
            // Overlapping note. Mono retriggers; Legato does not.
            const bool retrig = (mode == 1);
            v.changeNote(note, params_, shared_, retrig, vel);
        }
        else
        {
            v.noteOn(note, vel, channel, params_, shared_, true, glideFrom, ++orderCounter_);
        }
    }
    lastNoteSemis_ = double(note);
}

void Synth::noteOff(int note)
{
    const int mode = pi(params_, P::voice_mode);
    bool wasTop = heldCount_ > 0 && heldNotes_[heldCount_ - 1] == note;
    for (size_t i = 0; i < heldCount_; ++i)
        if (heldNotes_[i] == note) { for (size_t j = i; j + 1 < heldCount_; ++j) { heldNotes_[j] = heldNotes_[j + 1]; heldVel_[j] = heldVel_[j + 1]; } --heldCount_; break; }

    if (mode == 0)
    {
        for (auto& v : voices_) if (v.isActive() && !v.isReleased() && v.note() == note) v.noteOff();
        return;
    }
    Voice& v = voices_[0];
    if (!v.isActive() || v.isReleased()) return;
    if (v.note() != note) return;                 // released a note that isn't sounding
    if (heldCount_ > 0 && wasTop)
    {
        // Return to the most recent still-held note.
        const int back = heldNotes_[heldCount_ - 1];
        const bool retrig = pb(params_, P::mono_retrigger);
        v.changeNote(back, params_, shared_, retrig, heldVel_[heldCount_ - 1]);
        lastNoteSemis_ = double(back);
    }
    else if (heldCount_ == 0)
        v.noteOff();
}

void Synth::allNotesOff()
{
    heldCount_ = 0;
    for (auto& v : voices_) if (v.isActive()) v.noteOff();
}

void Synth::handleEvent(const MidiEvent& e)
{
    switch (e.type)
    {
        case MidiType::NoteOn:
            if (e.value <= 0.0f) noteOff(e.note); else noteOn(e.note, e.value, e.channel);
            break;
        case MidiType::NoteOff:       noteOff(e.note); break;
        case MidiType::PitchBend:     shared_.pitchBend = std::clamp(e.value, -1.0f, 1.0f); break;
        case MidiType::ModWheel:      shared_.modWheel = e.value; break;
        case MidiType::ChannelPressure: shared_.channelPressure = e.value; break;
        case MidiType::PolyPressure:
            for (auto& v : voices_) if (v.isActive() && v.note() == e.note) v.setPolyPressure(e.value);
            break;
        case MidiType::AllNotesOff:   allNotesOff(); break;
        case MidiType::Controller:    break;
    }
}

// ---- rendering ---------------------------------------------------------------

// Global LFOs advance once per control tick; tempo-synced ones lock to the host position while playing.
void Synth::modulationTick()
{
    shared_.bpm = transport_.bpm > 0.0 ? transport_.bpm : 120.0;
    shared_.playing = transport_.playing; shared_.ppqValid = transport_.ppqValid;
    shared_.ppq = transport_.ppq + double(blockPos_) / sampleRate_ * shared_.bpm / 60.0;
    for (int i = 0; i < kNumLfos; ++i)
    {
        const LfoSettings ls = lfoSettings(params_, i);
        LFO& l = globalLfos_[size_t(i)];
        l.setSettings(ls, shared_.bpm);
        double hostPhase = -1.0;
        if (ls.sync && shared_.playing && shared_.ppqValid)
        {
            const double cyc = shared_.ppq / syncDivisionBeats(ls.division);
            hostPhase = cyc - std::floor(cyc);
        }
        shared_.globalLfo[size_t(i)] = l.tick(hostPhase);
    }
}

void Synth::renderChunk(float* outL, float* outR, int n, const float* scL, const float* scR)
{
    // Control-rate update, then per-voice render at proc rate, decimate (M3), sum.
    const bool tick = (sampleCounter_ % uint64_t(kControlInterval)) == 0;   // chunk starts on the control grid
    float* mix = mixBuf_.data();
    std::memset(mix, 0, sizeof(float) * size_t(n));
    // External In: sidechain -> mono -> upsampled to the proc rate once per chunk, shared by all voices.
    const float* ext = nullptr;
    if (scL != nullptr)
    {
        const float* r = scR ? scR : scL;
        for (int i = 0; i < n; ++i) extMono_[size_t(i)] = 0.5f * (scL[i] + r[i]);
        extUp_.process(extMono_.data(), extOs_.data(), n);
        ext = extOs_.data();
    }
    const bool thru = pi(params_, P::ext_mode) == 1 && ext != nullptr;
    const float* extVoices = thru ? nullptr : ext;      // Per-Voice: every note gets the sidechain; Thru: only the thru voice
    if (tick) modulationTick();
    for (auto& v : voices_)
    {
        if (!v.isActive()) continue;
        if (tick) v.controlTick(params_, shared_);
        v.render(mix, n, v.params(), extVoices);
    }
    if (tick)
    {
        // Global destinations follow the most recently triggered voice's per-voice sources (SPEC §14).
        if (lastVoice_ >= 0) applyModMatrix(params_, voices_[size_t(lastVoice_)].sources(), globalP_);
        else
        {
            ModSources g; g[ModSrc::ModWheel] = shared_.modWheel; g[ModSrc::PitchBend] = shared_.pitchBend; g[ModSrc::Aftertouch] = shared_.channelPressure;
            for (int i = 0; i < kNumLfos; ++i) g[ModSrc(int(ModSrc::Lfo1) + i)] = shared_.globalLfo[size_t(i)];
            g[ModSrc::Macro1] = pf(params_, P::macro1); g[ModSrc::Macro2] = pf(params_, P::macro2); g[ModSrc::Macro3] = pf(params_, P::macro3); g[ModSrc::Macro4] = pf(params_, P::macro4);
            applyModMatrix(params_, g, globalP_);
        }
    }
    // Thru mode: a dedicated always-on voice runs the sidechain through the full chain, no notes needed.
    if (thru)
    {
        if (!thruStarted_) { thruVoice_.startThru(params_, shared_); thruStarted_ = true; }
        if (tick) thruVoice_.controlTick(params_, shared_);
        thruVoice_.render(mix, n, thruVoice_.params(), ext);
    }
    else if (thruStarted_) { thruVoice_.reset(); thruStarted_ = false; }
    // ---- Global chain (SPEC §3): voice sum -> Chord Drive -> [Squash pre] -> FX -> [Squash post] -> Width
    //      -> Output gain -> Console (last tone stage) -> safety limiter.
    float* R = outR ? outR : rBuf_.data();
    for (int i = 0; i < n; ++i) { const float s = sanitize(mix[i]); outL[i] = s; R[i] = s; }
    if (tick) { chord_.setParams(globalP_); squash_.setParams(globalP_); width_.setTarget(pf(globalP_, P::width)); console_.setParams(consoleParams());
                chorus_.setParams(globalP_); delay_.setParams(globalP_, shared_.bpm); reverb_.setParams(globalP_); }
    chord_.process(outL, R, n);
    const bool squashPost = squash_.isPostFx();
    if (!squashPost) squash_.process(outL, R, n);
    chorus_.process(outL, R, n);
    delay_.process(outL, R, n);
    reverb_.process(outL, R, n);
    if (fxHook_) fxHook_(fxCtx_, outL, R, n);
    if (squashPost) squash_.process(outL, R, n);
    width_.process(outL, R, n);
    outGain_.setTarget(dbToGain(pf(globalP_, P::output_gain)));
    for (int i = 0; i < n; ++i) { const float g = outGain_.next(); outL[i] *= g; R[i] *= g; }
    // Master Console (M5): last tone stage. Its own 16-sample control grid stays aligned with ours
    // because every sample passes through here exactly once.
    console_.process(outL, R, n);
    if (limiterOn_) limiter_.process(outL, R, n);
    // NaN/Inf guard (SPEC §13): a non-finite master sample resets the master modules and mutes the chunk.
    bool finite = true;
    for (int i = 0; i < n && finite; ++i) finite = std::isfinite(outL[i]) && std::isfinite(R[i]);
    if (!finite)
    {
        chord_.reset(); squash_.reset(); chorus_.reset(); delay_.reset(); reverb_.reset(); console_.reset(); limiter_.reset();
        for (int i = 0; i < n; ++i) { outL[i] = 0.0f; R[i] = 0.0f; }
    }
}

void Synth::process(float* outL, float* outR, int numSamples,
                    const float* scL, const float* scR,
                    const MidiEvent* events, int numEvents,
                    const Transport& transport)
{
    transport_ = transport; blockPos_ = 0;
    // Oversampling factor changes re-rate every voice (rare; happens between blocks).
    const int wantOs = 1 << std::clamp(pi(params_, P::mx_oversample), 0, 3);
    if (wantOs != osFactor_)
    {
        osFactor_ = wantOs; procRate_ = sampleRate_ * osFactor_;
        for (auto& v : voices_) v.setOversampling(osFactor_);
        thruVoice_.setOversampling(osFactor_); thruStarted_ = false;
        extUp_.setFactor(osFactor_);
    }
    int pos = 0, ev = 0;
    while (pos < numSamples)
    {
        // Fire every event at this position.
        while (ev < numEvents && events[ev].sampleOffset <= pos) handleEvent(events[ev++]);
        // Chunk ends at the next event, the next control tick, or the block end.
        int end = numSamples;
        if (ev < numEvents) end = std::min(end, std::max(pos + 1, events[ev].sampleOffset));
        const int toTick = kControlInterval - int(sampleCounter_ % uint64_t(kControlInterval));
        end = std::min(end, pos + toTick);
        const int n = end - pos;
        renderChunk(outL + pos, outR ? outR + pos : nullptr, n, scL ? scL + pos : nullptr, scR ? scR + pos : nullptr);
        pos += n; blockPos_ = pos;
        sampleCounter_ += uint64_t(n);
    }
}

} // namespace additive::dsp
