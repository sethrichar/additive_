# PROGRESS.md — additive_

**Resume here.** Source of truth for the product: `SPEC.md`. Order of work: `BUILD_PLAN.md`.
Process rules come from the generic parts of `CLAUDE.md` (see BLOCKERS.md: that file's behaviour spec is for a different project).

Branches: work on `dev`, merge to `main` + tag `v0.N` at each milestone. Build: `scripts/build.sh`, tests: `scripts/test.sh`, validation: `scripts/validate.sh`.

## Status
| Milestone | State |
|---|---|
| M0 Scaffold | done (v0.0) |
| M1 Voice engine | done (v0.1) |
| M2 Params/envelopes/state | in progress |
| M3–M14 | not started |

## Done
- M0: scaffold, CMake/JUCE 8/Catch2, render CLI, analysis lib, scripts, CI, docs. pluginval 5 + auval pass. Tag v0.0.

- M1: wavetables, oscillators, sub, noise, mixer, voice allocator, glide, ADSR, param table. 18 tests pass; pack in renders/v0.1. Tag v0.1.

## Next
- M2: finalize parameter IDs, smoothing audit, ENV1/ENV3/ENV4-6 engines wired, state version + migration, zipper test, missing-param fallback test.

## Open questions
- See BLOCKERS.md.

## Ideas (parking lot)
- Voice-bus headroom: default levels sum hot (4-note saw chord peaks at -0.2 dBFS before any limiter). Decide a voice-sum trim at M9.
- JUCE 9 is released (9.0.6, 2026-11). SPEC pins JUCE 8; revisit after v1.
