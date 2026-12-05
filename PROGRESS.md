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
| M6 Filters | in progress |
| M7–M14 | not started |

## Done
- M0: scaffold, CMake/JUCE 8/Catch2, render CLI, analysis lib, scripts, CI, docs. pluginval 5 + auval pass. Tag v0.0.

- M1: wavetables, oscillators, sub, noise, mixer, voice allocator, glide, ADSR, param table. 18 tests pass; pack in renders/v0.1. Tag v0.1.

- M2: parameter IDs frozen (291), ENV1 drive VCA + ENV3-6 engines, state version/migration/default fallback. 25 tests pass; pack renders/v0.2. Tag v0.2.

- M3: own halfband oversampler (2/4/8x, 127-tap Kaiser, stopband < -95 dB), 4-slot distortion matrix (Series / Parallel / 2+2), per-slot drive/bias/tone/mix/output/bypass + H2-H8, DC blocker, tilt tone, static auto-gain table, types Tape / Hard Clip / Tube / Wavefolder / Rectifier / Chebyshev / Sine Shaper / Crush (Op-Amp + Transformer are M4 and currently tanh placeholders). Voice tail flush keeps output block-size invariant with oversampling. 38 tests pass; pack renders/v0.3 (33 files). Tag v0.3.

- M4: Op-Amp (slew-rate limit, Tone = slew), Transformer (LF-first saturation + light hysteresis), Crossover (dead zone, Drive = gap, Tone = softness), Self-Warp (self phase modulation in a short delay line; Drive = depth, Tone = modulator LP, Bias = asymmetry), Sag (envelope-lowered clip threshold, Tone = recovery), Console type (console module preamp nonlinearity). 60 s random-parameter fuzz passes. 44 tests pass; pack renders/v0.4 (46 files). Tag v0.4.

- M5: console module (`modules/console/`): preamp (input transformer → class-A → output transformer, gain-compensated Input), 18 dB/oct stepped HPF, stepped low shelf / mid bell / 12 kHz high shelf, output trim, exact bypass, own 16-sample smoothing grid; `console_tests` (7 cases, links only the module + analysis helpers); README for drop-in use. Master Console wired into Synth after output gain (engaged by default, `con_*` params). 51 tests pass; pack renders/v0.5 (53 files). Tag v0.5.

## Next
- M6: Filter 1 "Scream" (nonlinear ZDF ladder-style LP/HP/BP, self-oscillating, key tracking, ENV3), Filter 2 "Shape" (SVF HP/BP/LP/Notch, resonance capped), routing modes + Married mode; acceptance per BUILD_PLAN M6. Filters run per voice at the oversampled rate after the matrix (Voice::render step 3 placeholder).

## Open questions
- See BLOCKERS.md.
- Zipper test currently sweeps level + output gain; extend to Filter 1 cutoff at M6 (SPEC M2 acceptance names Cutoff).

## Ideas (parking lot)
- Report oversampling latency to the host (`setLatencySamples`) once the feedback path (M7) fixes the final signal topology; currently 0 is reported.
- Chebyshev normalisation: peak-hold (50 ms) + slow release. An RMS-based variant may track dynamic material better; revisit after listening.
- Voice-bus headroom: default levels sum hot (4-note saw chord peaks at -0.2 dBFS before any limiter). Decide a voice-sum trim at M9.
- JUCE 9 is released (9.0.6, 2026-11). SPEC pins JUCE 8; revisit after v1.
