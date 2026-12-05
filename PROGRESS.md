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
| M3 Oversampling + matrix 1–10 | in progress |
| M4–M14 | not started |

## Done
- M0: scaffold, CMake/JUCE 8/Catch2, render CLI, analysis lib, scripts, CI, docs. pluginval 5 + auval pass. Tag v0.0.

- M1: wavetables, oscillators, sub, noise, mixer, voice allocator, glide, ADSR, param table. 18 tests pass; pack in renders/v0.1. Tag v0.1.

- M2: parameter IDs frozen (291), ENV1 drive VCA + ENV3-6 engines, state version/migration/default fallback. 25 tests pass; pack renders/v0.2. Tag v0.2.

## Next
- M3: halfband oversampler (own), matrix routing Series/Parallel/2+2, per-slot params, auto-gain, DC blocking, types 1-10.

## Open questions
- See BLOCKERS.md.
- Zipper test currently sweeps level + output gain; extend to Filter 1 cutoff at M6 (SPEC M2 acceptance names Cutoff).

## Ideas (parking lot)
- Voice-bus headroom: default levels sum hot (4-note saw chord peaks at -0.2 dBFS before any limiter). Decide a voice-sum trim at M9.
- JUCE 9 is released (9.0.6, 2026-11). SPEC pins JUCE 8; revisit after v1.
