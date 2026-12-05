#pragma once
// Top-level engine. Owns voices, (later) matrix, filters, FX and master chain.
#include "dsp/Common.h"
#include "dsp/MidiEvent.h"
#include "dsp/Params.h"
#include "dsp/Voice.h"
#include "dsp/Master.h"
#include "dsp/Effects.h"
#include "console/Console.h"
#include <vector>
#include <array>

namespace additive::dsp {

class Synth
{
public:
    Synth();
    ~Synth();

    // Allocate everything here. process() must not allocate.
    void prepare(double sampleRate, int maxBlockSize);
    void reset();

    // Called once per block before process (values are real units, see Params.h).
    void setParams(const ParamValues& p) noexcept { params_ = p; }
    const ParamValues& params() const noexcept { return params_; }

    // Stereo out, optional stereo sidechain in (may be nullptr). `events` sorted by sampleOffset.
    void process(float* outL, float* outR, int numSamples,
                 const float* scL, const float* scR,
                 const MidiEvent* events, int numEvents,
                 const Transport& transport);

    double sampleRate() const noexcept { return sampleRate_; }
    int    maxBlockSize() const noexcept { return maxBlock_; }

    // Introspection for tests.
    const Voice& voice(int i) const noexcept { return voices_[size_t(i)]; }
    int numActiveVoices() const noexcept;
    int numHeldNotes() const noexcept { return int(heldCount_); }
    int oversampling() const noexcept { return osFactor_; }
    // Modulation introspection (tests / UI): global LFO values, the modulated values the global stages use,
    // and the modulated values a voice uses.
    float globalLfo(int i) const noexcept { return globalLfos_[size_t(i)].value(); }
    const ParamValues& globalParams() const noexcept { return globalP_; }
    const ParamValues& voiceParams(int i) const noexcept { return voices_[size_t(i)].params(); }
    // Test hooks. The FX hook runs where the FX chain sits (SPEC §3: between Chord Drive / Squash-pre and
    // Squash-post / Width) until M10 provides the real effects; the limiter switch lets raw-path tests
    // measure pre-limiter levels. Neither is reachable from the plugin.
    using FxHook = void (*)(void* ctx, float* L, float* R, int n);
    void setFxHookForTests(FxHook fn, void* ctx) noexcept { fxHook_ = fn; fxCtx_ = ctx; }
    void setSafetyLimiter(bool on) noexcept { limiterOn_ = on; }
    float limiterGain() const noexcept { return limiter_.gain(); }
    const Delay& delay() const noexcept { return delay_; }

private:
    void modulationTick();
    void handleEvent(const MidiEvent& e);
    void noteOn(int note, float vel, int channel);
    void noteOff(int note);
    void allNotesOff();
    int  findFreeVoice() const noexcept;
    int  stealVoice() const noexcept;
    bool glideApplies(bool legato) const noexcept;
    void renderChunk(float* outL, float* outR, int n, const float* scL, const float* scR);
    console::Params consoleParams() const noexcept;

    double sampleRate_ = 48000.0, procRate_ = 48000.0;
    int    maxBlock_ = 0, osFactor_ = 1;
    uint64_t sampleCounter_ = 0;      // absolute base-rate sample position (control-rate alignment)
    uint64_t orderCounter_ = 0;

    ParamValues params_{};
    ParamValues globalP_{};            // params_ with the mod matrix applied for global destinations (most recent voice's sources)
    VoiceShared shared_;
    Transport transport_;
    int blockPos_ = 0;                 // base samples since the block start (for the host position at a tick)
    std::array<LFO, kNumLfos> globalLfos_;
    int lastVoice_ = -1;               // most recently triggered voice: its per-voice sources drive global destinations
    std::array<Voice, kMaxVoices> voices_;
    Voice thruVoice_;                  // External In "Thru" (SPEC §6.4): always on, outside the allocator
    bool thruStarted_ = false;

    // Mono/legato note stack (most recent last).
    std::array<uint8_t, 128> heldNotes_{};
    std::array<float, 128>   heldVel_{};
    size_t heldCount_ = 0;
    double lastNoteSemis_ = -1.0;     // for glide "from"

    std::vector<float> mixBuf_;        // base-rate mono mix
    std::vector<float> extMono_, extOs_;   // sidechain: base-rate mono, then upsampled to the proc rate
    Interpolator extUp_;
    Smoother outGain_;
    std::vector<float> rBuf_;          // right channel scratch when the host gives us mono
    ChordDrive chord_;
    Squash squash_;
    Width width_;
    Chorus chorus_; Delay delay_; Reverb reverb_;   // FX (SPEC §11), fixed order
    FxHook fxHook_ = nullptr; void* fxCtx_ = nullptr;
    console::Console console_;         // master Console: always the last tone stage (SPEC §12.4)
    SafetyLimiter limiter_;            // protection only (SPEC §13), after Console
    bool limiterOn_ = true;
};

} // namespace additive::dsp
