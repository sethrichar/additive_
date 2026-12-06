# Changelog

All notable changes. Format: Keep a Changelog. Versions are milestone tags.

## [Unreleased]

## [v1.1.0] — 2026-12-06 — UI iteration from the first listening round
- Envelopes are vertical faders (Attack / Decay / Sustain / Release / Curve / Vel + Depth / Amount); same value-on-drag, double-click reset, ⌘ fine drag, mod span and right-click menu as the knobs. LFOs keep knobs.
- Output oscilloscope under the Master tabs (real post-limiter output, lock-free tap from the audio thread, zero-crossing trigger).
- Osc 1, Osc 2 and Sub pages show a one-cycle preview of the Shape being swept.
- Squash page simplified: Position, Depth, Time, Upward, Downward in view; **More** reveals crossovers, Input/Output and band gains.
- Plugin version 1.1.0. Tests 99 (new: scope tap carries the output and clears on release). Screenshots in `renders/v1.1/ui/`.

## [v1.0.0] — 2026-12-05 — M14 release candidate (tags v0.14 and v1)
- `MANUAL.md` (user manual, generic names only), `RELEASE_NOTES.md`.
- `scripts/release.sh`: Release universal build, ad-hoc signed and verified, zipped into `dist/` with the docs. Plugin version 1.0.0.
- Bypass outputs silence instead of asserting about latency (`processBlockBypassed` override).
- BLOCKERS: Developer ID signing, notarization, installer and a listening pass are the remaining human steps.

## [v0.13] — 2026-12-05 — M13 Presets
- Factory bank: Init + 30 presets (Bass 5, Lead 5, Pad 5, Keys 4, Pluck 4, Drone 3, FX 4) as JSON in `presets/factory/`, embedded in the plugin; user presets in `~/Library/Audio/Presets/Richardson Media Solutions/additive_/`.
- Preset bar: prev / next, click the name for a category menu (plus Save as user preset…, Show user presets folder, Rescan), Save…, Init. The old Save/Load-state-file buttons are gone.
- Loudness: every preset's C2 / C3 / C4 / chord sits within ±3 dB of the −20 dBFS momentary reference with raw peaks below 1.0 (`tools/presetlevel` measures and levels; the plugin tests assert it). A fresh instance now equals the Init preset.
- Render tool `--preset` accepts a preset JSON; `scripts/render_pack.sh` renders every factory preset (C3 + chord) into the pack.
- Tests 98 (4 new: preset load order / categories / fresh-instance-is-Init, JSON round-trip with named destinations, user preset save/reload, loudness).

## [v0.12] — 2026-12-05 — M12 UI
- Full vector-drawn dark editor: preset bar, Oscillators/Mixer → Distortion Matrix (with harmonic display) → Filters → Chord Drive/FX → Master, bottom tabs Envelopes / LFOs / Mod Matrix (+ Macros); resizable 75–200 % (scale remembered in the state).
- Knobs: value on hover/drag, double-click reset, Cmd-drag fine, modulation ring, right-click Assign to… / Clear modulation.
- Harmonic display: partials 1–32 of a test cycle through the current matrix, background-rendered, updates as knobs move.
- Mod matrix tab: 16 slots with Source / Destination (by name) / Amount / Via.
- `tools/uishot` screenshot harness → `renders/v0.12/ui/`; plugin tests: every parameter reachable from the UI, editor opens/closes 5× at both scales, harmonic analysis sanity; pluginval GUI tests enabled.

## [v0.11] — 2026-12-05 — M11 performance and robustness
- `tools/bench` + `scripts/bench.sh`: SPEC §17 load (8 voices, 4x, every module on, 48 kHz / 128) measures 17.7 % of one core in Release on Apple Silicon (target < 20 %).
- Tests: zero audio-thread allocations under parameter churn / notes / reset (global `operator new` hook); every SPEC §17 sample rate (44.1–192 kHz) bit-identical across fixed, 1-sample and variable block sizes; sample-rate change mid-note, blocks larger than prepared, reset-to-silence.
- Fuzz covers the FX; `ADDITIVE_FUZZ_SECONDS=600` runs the 10-minute acceptance fuzz (passed).
- Fixed: `Voice::reset()` left the decimator tail ringing after `releaseResources()`.
- pluginval strictness raised to 10 (CI), plus auval.

## [v0.10] — 2026-12-05 — M10 FX
- Chorus: two-button BBD style, modes I / II / I+II, stereo (inverted right LFO), BBD high-frequency rolloff, optional hiss, Mix, Bypass.
- Delay: BBD (darker repeats, longer = darker) / Tape (wow & flutter, loop saturation, HP/LP), 1 ms–2 s or tempo-synced (host bpm), feedback 0–110 % saturated in the loop, Tone tilt, ping-pong, glided time changes.
- Reverb: Plate (Dattorro topology; Size, Decay 0.2–20 s, Pre-delay, Damping) / Spring (dispersive allpass chains; Tension, Decay, Drip), stereo.
- FX sit Chorus → Delay → Reverb between Chord Drive / Squash-pre and Squash-post / Width; recursive state flushed so silence after a tail is exact zero.
- Tests: Mix-0 and bypass nulls for every unit, delay time ±1 sample (free + synced, host transport), 110 % feedback bounded in both modes with ping-pong, RT60 within ±20 % (Plate and Spring, 0.6–4 s), silence-after-tail cost and exact zero, chorus stereo/modes, FX chain block-size invariance and tails.

## [v0.9] — 2026-12-05 — M9 Global chain
- Master chain in SPEC §3 order: voice sum → Chord Drive → [Squash pre] → (FX, M10) → [Squash post] → Width → Output gain → Console → safety limiter.
- Chord Drive (`cd_*`): one saturation stage on the summed voices, types Tape / Tube / Op-Amp / Transformer / Hard Clip / Console, own 4× oversampling, Drive / Tone / Mix / Output, auto-gain, exact bypass (default).
- Squash (`sq_*`): 3-band Linkwitz-Riley (4th order) upward + downward compressor, adjustable crossovers, Depth / Time / Upward / Downward, per-band gains, in/out gain, Pre-FX / Post-FX position; Depth 0 is an exact bypass.
- Width: mid/side 0–200 %.
- Safety limiter: instant-attack peak limiter at −0.3 dBFS after Console, always on, bit-transparent below threshold. NaN/Inf guards reset the affected voice or master module.
- Tests: Squash depth-0 null + static curve, Pre/Post reorder proven with a test effect, Chord Drive intermodulation / exact bypass / all types finite, Width 0 and 200 %, limiter ceiling under a +24 dB render and transparency below it, chain-order tests (Console after Output gain and Chord Drive, limiter after Console); the fuzz now randomises the whole master section at hot output and asserts the −0.3 dBFS ceiling.

## [v0.8] — 2026-12-05 — M8 Modulation
- LFO1–3: sine / triangle / saw up / saw down / square / sample & hold / smooth random; rate 0.01–50 Hz or tempo sync 1/64–8 bars (straight, dotted, triplet) locked to the host position while playing; Poly (per voice) or global; Retrigger (poly: every note-on; global: first note after all released); start phase; fade-in; unipolar/bipolar.
- 16-slot mod matrix with Via: sources ENV4–6, LFO1–3, velocity, key, random-per-note, mod wheel, pitch bend, channel and polyphonic aftertouch, Macro 1–4; any modulatable Float parameter as destination, applied in the knob's normalised (skewed) space and clamped.
- Per-voice modulation on the 16-sample control grid; global stages (output gain, Console) follow the most recently triggered voice.
- Render CLI: `--bpm X` provides a playing host transport for tempo-sync renders.
- Tests: LFO rate ±0.5 % (all shapes, free and synced), engine-level LFO → cutoff rate, host-position lock and jump, poly + retrigger start phase, shared global phase, global retrigger rule, poly aftertouch per voice, Via scaling and clamping, most-recent-voice rule for global destinations, random-per-note, S&H / smooth random ranges, fade-in, block-size invariance with everything modulating, plugin playhead sync; fuzz now randomises LFOs and all 16 slots with a moving transport.

## [v0.7] — 2026-12-05 — M7 Feedback + External In
- Per-voice feedback loop with a true 1-sample delay at the oversampled rate: tap Post-Distortion / Post-Filter, 5 Hz DC blocker, ±6 dB tilt tone, soft limiter, polarity invert, Amount 0–110 %; a second soft limiter on the mixer sum (unity below 1.0) keeps the voice under +6 dBFS when the loop runs away.
- The voice chain now runs per sample (mixer → ENV1 VCA → matrix → filters → amp), `Matrix::processSample` added.
- Sidechain input bus wired into the engine (mono sum, upsampled to the processing rate once per block). External In **Per-Voice** feeds every active voice (gated by its envelopes); **Thru** runs the sidechain through a dedicated always-on voice with ENV1/ENV2 bypassed, no notes needed.
- Oversampling latency reported to the host (0/32/47/55 samples for 1/2/4/8×), updated off-thread when the factor changes.
- Render CLI: `--ext-sine Hz:level` feeds a sine into the sidechain bus.
- Tests: 110 % feedback bounded (< +6 dBFS, no DC, finite) across tap/tone/polarity and into a self-oscillating filter; 0 % nulls; Thru with no notes (level ±6 dB, 220 Hz dominant); Per-Voice gating; block-size invariance with feedback + ext; latency table; plugin sidechain bus + Thru + latency. Fuzz now randomises feedback/ext settings with a live sidechain.

## [v0.6] — 2026-12-05 — M6 Filters
- Filter 1 "Scream": zero-delay-feedback 2-pole SVF with a diode limiter in the resonance feedback (Newton-solved per sample), LP 12 dB / HP 12 dB / BP, Drive 0–24 dB, resonance 0–1.2 with self-oscillation above 1.0 (seeded by −114 dBFS noise), key track, ENV3 amount.
- Filter 2 "Shape": clean ZDF SVF, HP / BP / LP / Notch, resonance capped (Q ≤ 10, never self-oscillates), Drive, key track.
- Routing Series F1→F2 / F2→F1 / Parallel with balance; Married mode (F2 Cutoff → ±48 st offset, F1 key track and ENV3 drive both); cutoffs clamped below 0.45× the processing rate.
- Cutoffs smoothed in octaves at the control rate with per-sample coefficient interpolation: sweeps are zipper-free (test).
- Tests: slopes/modes, self-oscillation + keyboard tracking (±15 cents C2–C6), F2 decay at max resonance, key track doubling, Married offset across a sweep, routings, cutoff-sweep zipper; the 60 s fuzz now covers extreme filter settings.

## [v0.5] — 2026-12-05 — M5 Console module
- `modules/console/`: reusable class-A transformer-coupled channel — preamp (Input drive is level-compensated: colour, not loudness), HPF Off/50/80/160/300 Hz at 18 dB/oct (3rd-order Butterworth), low shelf Off/35/60/110/220 Hz ±16 dB, mid bell Off/360/700/1.6k/3.2k/4.8k/7.2k Hz ±18 dB (Q 0.75), high shelf 12 kHz ±16 dB, output trim ±24 dB, exact bypass. Gains smoothed / coefficients refreshed on a 16-sample grid; block-split invariant.
- Master Console section wired into the synth after output gain (always the last tone stage), driven by the `con_*` parameters; engaged by default with low drive and flat EQ.
- `console_tests`: EQ step frequencies ±5% and gains ±0.5 dB, HPF −3 dB point and 18 dB/oct slope, THD rising with Input, H2 present, bypass null, block-split invariance. README documents drop-in use.
- Matrix Console type and the master section share one preamp implementation.

## [v0.4] — 2026-12-05 — M4 Signature and analog types
- Op-Amp: slew-rate limiting + soft rails; Tone sets the slew rate (1–20 kHz unit-sine corner). Distortion rises with frequency and level.
- Transformer: low band (< 200 Hz) saturates 4x harder than the rest; light direction-dependent hysteresis.
- Crossover (signature): class-B dead zone; Drive = gap width, Tone = hard→soft gap. Gets dirtier as the signal gets quieter.
- Self-Warp (signature): self phase modulation through a short delay line; Drive = depth (≤ 400 µs), Tone = modulator pre-filter, Bias = asymmetry.
- Sag (signature): envelope follower lowers the clip threshold (20 ms attack); Tone = recovery 50 ms – 2 s.
- Console: the console module's preamp nonlinearity (input transformer → class-A → output transformer) as a matrix type; `console::preampSample` lives in `modules/console/`.
- Tests: frequency-dependent THD (Op-Amp, Transformer), level-dependent THD (Crossover), pitch-dependent sidebands + bias asymmetry (Self-Warp), sag/recovery timing (Sag), even harmonics (Console), 60 s random-parameter fuzz (no NaN / blow-up).

## [v0.3] — 2026-12-05 — M3 Oversampling + distortion matrix
- Own halfband polyphase oversampler (2x/4x/8x), 127-tap Kaiser design: passband ripple < 0.05 dB, stopband < -95 dB; voices render at the oversampled rate and are decimated per voice.
- 4-slot distortion matrix: Series / Parallel / 2+2 routing, per-slot Type / Drive / Bias / Tone / Mix / Output / Bypass and H2–H8 weights, 5 Hz DC blocker, ±6 dB tilt Tone, static auto-gain compensation, exact bypass null.
- Types: Tape, Hard Clip, Tube, Wavefolder, Rectifier (half→full on Tone), Chebyshev (H2–H8 weights, peak-normalised), Sine Shaper, Crush (bits + sample hold). Op-Amp / Transformer / Crossover / Self-Warp / Sag / Console are placeholders until M4.
- Voices flush the decimator tail before going idle, so output stays bit-identical across block sizes with oversampling on.
- Tests: halfband response, interpolate→decimate round trip, aliasing at 4x, even-harmonic suppression, Tube H2, Chebyshev H3 purity, DC after bias, bypass null, routing differences, auto-gain ±3 dB, block-size invariance with matrix.
- CI: validate step retries once (pluginval SIGKILL flake on shared runners); tag pushes no longer trigger a third run.

## [v0.2] — 2026-12-05 — M2 Parameters, envelopes, state
- Parameter IDs frozen (291). Missing parameters in saved state fall back to defaults; `stateVersion` + `migrateState()`.
- ENV1 drive VCA with Depth; ENV3 and ENV4–6 engines running per voice.
- Tests: ADSR timing ±1%, curve/velocity, zipper (level + gain sweep), full-state round trip, missing-param fallback.

## [v0.1] — 2026-12-05 — M1 Voice engine + oscillators + mixer
- Band-limited morph wavetables (256 frames x 2048, 10 mips) built from exact Fourier coefficients.
- Morph oscillators x2, sub (sine<->square), white/pink noise, per-source levels with smoothing.
- 8-voice allocator: Poly / Mono / Legato, stealing (released -> quietest -> oldest), glide, pitch bend, transpose.
- ADSR envelope engine (used as the amp envelope); full parameter table (`src/dsp/Params.h`) exposed through APVTS.
- Sample-accurate MIDI, 16-sample control grid; output bit-identical across block sizes.
- `tools/render --sweep` parameter automation; `scripts/render_pack.sh` listening packs.

## [v0.0] — 2026-12-05 — M0 Scaffold
- CMake project (JUCE 8.0.17-security, Catch2 v3.16.1 via FetchContent), universal binary, VST3/AU/Standalone.
- Pure C++ DSP core skeleton (`src/dsp`), analysis lib (`src/analysis`), console module stub (`modules/console`).
- `tools/render` offline CLI: notes/MIDI → WAV + analysis JSON.
- Scripts: build, test, validate (pluginval + auval), fetch_pluginval.
- GitHub Actions CI (macOS).
- Plugin outputs silence.
