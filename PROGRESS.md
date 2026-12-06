# PROGRESS.md — additive_

**Resume here.** Source of truth for the product: `SPEC.md`. Order of work: `BUILD_PLAN.md`.
Process rules come from the generic parts of `CLAUDE.md` (see BLOCKERS.md: that file's behaviour spec is for a different project).

Branches: work on `dev`, merge to `main` + tag `v0.N` at each milestone. Build: `scripts/build.sh`, tests: `scripts/test.sh`, validation: `scripts/validate.sh`.

## Status
| Milestone | State |
|---|---|
| M0 Scaffold | done (v0.0) |
| M1 Voice engine | done (v0.1) |
| M2 Params/envelopes/state | done (v0.2) |
| M3 Oversampling + matrix 1–10 | done (v0.3) |
| M4 Signature/analog types 11–14 | done (v0.4) |
| M5 Console module | done (v0.5) |
| M6 Filters | done (v0.6) |
| M7 Feedback + External In | done (v0.7) |
| M8 Modulation | done (v0.8) |
| M9 Global chain | done (v0.9) |
| M10 FX | done (v0.10) |
| M11 Performance | done (v0.11) |
| M12 UI | done (v0.12) |
| M13 Presets | done (v0.13) |
| M14 Release candidate | done (v0.14 = v1) |
| v1.1 UI iteration (Seth's first feedback) | done (v1.1) |

## Done
- M0: scaffold, CMake/JUCE 8/Catch2, render CLI, analysis lib, scripts, CI, docs. pluginval 5 + auval pass. Tag v0.0.

- M1: wavetables, oscillators, sub, noise, mixer, voice allocator, glide, ADSR, param table. 18 tests pass; pack in renders/v0.1. Tag v0.1.

- M2: parameter IDs frozen (291), ENV1 drive VCA + ENV3-6 engines, state version/migration/default fallback. 25 tests pass; pack renders/v0.2. Tag v0.2.

- M3: own halfband oversampler (2/4/8x, 127-tap Kaiser, stopband < -95 dB), 4-slot distortion matrix (Series / Parallel / 2+2), per-slot drive/bias/tone/mix/output/bypass + H2-H8, DC blocker, tilt tone, static auto-gain table, types Tape / Hard Clip / Tube / Wavefolder / Rectifier / Chebyshev / Sine Shaper / Crush (Op-Amp + Transformer are M4 and currently tanh placeholders). Voice tail flush keeps output block-size invariant with oversampling. 38 tests pass; pack renders/v0.3 (33 files). Tag v0.3.

- M4: Op-Amp (slew-rate limit, Tone = slew), Transformer (LF-first saturation + light hysteresis), Crossover (dead zone, Drive = gap, Tone = softness), Self-Warp (self phase modulation in a short delay line; Drive = depth, Tone = modulator LP, Bias = asymmetry), Sag (envelope-lowered clip threshold, Tone = recovery), Console type (console module preamp nonlinearity). 60 s random-parameter fuzz passes. 44 tests pass; pack renders/v0.4 (46 files). Tag v0.4.

- M5: console module (`modules/console/`): preamp (input transformer → class-A → output transformer, gain-compensated Input), 18 dB/oct stepped HPF, stepped low shelf / mid bell / 12 kHz high shelf, output trim, exact bypass, own 16-sample smoothing grid; `console_tests` (7 cases, links only the module + analysis helpers); README for drop-in use. Master Console wired into Synth after output gain (engaged by default, `con_*` params). 51 tests pass; pack renders/v0.5 (53 files). Tag v0.5.

- M6: Filter 1 "Scream" (ZDF SVF with diode-limited feedback solved by Newton per sample, LP/HP/BP, self-oscillates above res 1.0, tracks C2–C6 within ±15 cents), Filter 2 "Shape" (ZDF SVF HP/BP/LP/Notch, damping capped at 0.1), per-sample coefficient interpolation between control ticks, routing F1>F2 / F2>F1 / Parallel+balance, Married (offset ±48 st, F1 key track + ENV3 drive both), key track (ref C4), ENV3 ±10 octaves. 59 tests pass (incl. cutoff-sweep zipper check, fuzz extended to filters); pack renders/v0.6 (62 files). Tag v0.6.

- M7: per-sample voice loop with a 1-sample feedback path (tap post-distortion / post-filter, DC blocker, tilt, tanh limiter, invert, 0–110 %) plus a mixer-sum soft limiter; sidechain bus → mono → upsampled into the engine; External In Per-Voice (gated by the note's envelopes) and Thru (dedicated always-on voice, ENV1/ENV2 bypassed); oversampling latency reported to the host. 67 tests pass (fuzz covers feedback + ext with a live sidechain); pack renders/v0.7 (72 files). Tag v0.7.

- M8: `Modulation.h/.cpp` (LFO class, source vector, 16-slot matrix in normalised space), per-voice modulated parameter copies at the control tick, global LFOs + most-recent-voice global copy in Synth, host-locked tempo sync, render `--bpm`. 77 tests pass; pack renders/v0.8 (82 files). Tag v0.8.

- M9: `Master.h/.cpp` — Chord Drive (6 types, own 4×, auto-gain, exact bypass), Squash (LR4 3-band up/down compressor, Pre/Post-FX, Depth 0 exact bypass), Width (M/S), safety limiter (−0.3 dBFS instant attack, bit-transparent below), NaN guards per voice and master; Synth global chain in SPEC §3 order with a test-only FX hook where M10's effects go. 83 tests pass; pack renders/v0.9 (95 files). Tag v0.9.

- M10: `Effects.h/.cpp` — Chorus (I/II/I+II BBD), Delay (BBD/Tape, sync, ping-pong, saturated feedback), Reverb (Dattorro plate / dispersive spring), inserted Chorus → Delay → Reverb in the master chain, flush-to-zero tails. 89 tests pass; pack renders/v0.10 (106 files). Tag v0.10.

- M11: `tools/bench` + `scripts/bench.sh` (SPEC §17 load: 17.7 % of one core, Release, Apple Silicon); robustness tests (zero audio-thread allocations via a global `operator new` hook, all SPEC §17 sample rates bit-identical across fixed / 1-sample / variable blocks, rate change mid-note, oversize blocks, reset-to-silence); fuzz covers the FX and the 10-minute acceptance run passed; `Voice::reset` tail fix; pluginval strictness 10 + auval pass (CI now runs 10). 92 tests pass. Tag v0.11.

- M12: `src/ui/` — Theme/LookAndFeel, Knob (mod ring, assign menu), Panel builder, SubTabs, HarmonicDisplay (background thread), ModMatrixPanel, PresetBar, editor at 1400 × 860 scaled 75–200 %; `tools/uishot` screenshots in renders/v0.12/ui reviewed (nothing clipped after two layout passes); 94 tests pass; pluginval 10 with GUI tests. Tag v0.12.

- M13: `src/plugin/Presets.*` (PresetLibrary: embedded factory JSON + user folder), `PresetMeter.h` + `tools/presetlevel` (loudness reference −20 dBFS momentary, ±3 dB, no clipping — all 31 pass), preset bar browser (prev/next, category menu, Save…, Init), render `--preset x.json`, pack renders/v0.13 covers every preset, fresh instance = Init. 98 tests pass; pluginval 10 + auval. Tag v0.13.

- M14: `MANUAL.md`, `RELEASE_NOTES.md`, `scripts/release.sh` (Release universal, ad-hoc signed, zip in `dist/`), version 1.0.0, silent bypass; 98 tests, pluginval 10 + auval, CI green. Tags v0.14 and v1.

- v1.1 (2026-12-06): envelope faders (`VSlider`), output scope (`ScopeTap` + `Scope`), oscillator Shape previews (`WavePreview`), Squash page with a **More** toggle for the advanced knobs, shared right-click/mod helpers (`ModAssign`). 99 tests pass; pluginval 10 + auval; screenshots `renders/v1.1/ui/`. Tag v1.1, version 1.1.0.

## Next
- Seth is listening for a possible "cycle looping" artefact in the oscillators (may be the patches). If it is real: check the morph-table frame interpolation and mip crossfade in `MorphOsc::next`, render a long single note per Shape value with `tools/render` and look for periodicity above the fundamental.
- Nothing else scheduled by BUILD_PLAN. Waiting on BLOCKERS.md items 1–6 (CLAUDE.md replacement, DAW choice, Developer ID signing, notarization, installer, a human listening pass). After the listening pass: re-voice any preset that needs it and re-run `tools/presetlevel presets/factory --write` (then `cmake -B build` to re-embed) so the bank stays within ±3 dB.

## Open questions
- See BLOCKERS.md.

## Ideas (parking lot)
- Stereo Thru (two thru voices, L/R) if the mono sum proves limiting on wide sources.
- Chord Drive bypass path with a matching ~47-sample delay so engaging it does not shift time (then report the delay as latency).
- Squash static curve (−20 dBFS threshold, 4:1 max, +18 dB max upward) is a first guess; tune by ear in M11/M13.
- Feedback loop limiter asymptote (1.2) could be raised once the M9 safety limiter exists; the loop then has more bite above 100 %.
- Chebyshev normalisation: peak-hold (50 ms) + slow release. An RMS-based variant may track dynamic material better; revisit after listening.
- Voice-bus headroom: default levels sum hot (a 3-note chord at vel 0.9 already rides the safety limiter). The limiter makes it safe (M9); decide default voice-sum trim / preset levels in M13.
- JUCE 9 is released (9.0.6, 2026-11). SPEC pins JUCE 8; revisit after v1.
- Preset A/B compare and "modified" marker in the preset bar (M13 shipped load/save/browse only).
- Loudness reference could move from momentary RMS to K-weighted LUFS once there is a listening pass to calibrate against.
- Host program list for the factory bank was tried and removed (DECISIONS #66); revisit only if a DAW workflow needs it, with the VST3 program-change parameter handled explicitly.
- Voice-bus headroom item above is now moot in practice: Init and every preset sit at −20 dBFS momentary via `output_gain`; a default voice-sum trim would let Init keep 0 dB output gain.
