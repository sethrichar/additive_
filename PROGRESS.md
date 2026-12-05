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
| M9 Global chain | in progress |
| M10–M14 | not started |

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

## Next
- M9: master chain in SPEC §3 order — Chord Drive (`cd_*`, types per ADDITIVE_CHORD_TYPES), Squash (`sq_*`, Pre/Post-FX switch), Width, Console last, protection limiter at −0.3 dBFS (SPEC §13) + NaN guard; acceptance per BUILD_PLAN M9 (Squash depth 0 nulls, Pre/Post reorders provably, hot fuzz never exceeds −0.3 dBFS, Console last by chain-order test).

## Open questions
- See BLOCKERS.md.

## Ideas (parking lot)
- Stereo Thru (two thru voices, L/R) if the mono sum proves limiting on wide sources.
- Feedback loop limiter asymptote (1.2) could be raised once the M9 safety limiter exists; the loop then has more bite above 100 %.
- Chebyshev normalisation: peak-hold (50 ms) + slow release. An RMS-based variant may track dynamic material better; revisit after listening.
- Voice-bus headroom: default levels sum hot (4-note saw chord peaks at -0.2 dBFS before any limiter). Decide a voice-sum trim at M9.
- JUCE 9 is released (9.0.6, 2026-11). SPEC pins JUCE 8; revisit after v1.
