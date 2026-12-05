# DECISIONS.md — additive_

Decisions made autonomously where SPEC/BUILD_PLAN were ambiguous. Newest at the bottom.

| # | Date | Decision | Why |
|---|---|---|---|
| 1 | 2026-12-05 | `CLAUDE.md` in the repo describes a different product (an arpeggiator). Its **generic** rules apply (pure-C++ core, never report done with failing build/tests, commit+push per phase, PROGRESS.md, RT safety, no scope creep, short reports). Its behaviour spec, control map, and plugin identity are ignored; `SPEC.md` governs. | The user asked to build additive_ per SPEC/BUILD_PLAN "following CLAUDE.md exactly"; only the process rules can apply to this product. Logged in BLOCKERS.md for Seth to replace the file. |
| 2 | 2026-12-05 | JUCE pinned to `8.0.17-security` (latest JUCE 8 tag). JUCE 9 exists but SPEC says JUCE 8. | Security fixes on the 8.0 line; avoids a major-version migration mid-build. |
| 3 | 2026-12-05 | Catch2 pinned to `v3.16.1`; pluginval pinned to `v1.0.4` (latest stable; 2.0 is beta). | Stability. |
| 4 | 2026-12-05 | `ADDITIVE_UNIVERSAL` CMake option (default ON). Local iteration builds may turn it off; milestone validation and CI build universal. | Universal builds double compile time. The shipped/validated artifact is always universal. |
| 5 | 2026-12-05 | Sidechain input bus declared from M0 (disabled by default) rather than added at M7. | Bus layout affects pluginval/auval; surface validation issues early. |
| 6 | 2026-12-05 | Analysis helpers (FFT, THD, peak/RMS/DC) live in `src/analysis/` as a pure C++ lib shared by tests and `tools/render`. | One implementation of the measurements, testable without JUCE. |
| 7 | 2026-12-05 | GitHub Actions CI (macOS) added at M0 per CLAUDE.md rule 3. | Required for a phase to count as done. |
| 8 | 2026-12-05 | Git pushes use `git -c credential.helper='!gh auth git-credential' push ...` per command; the stored osxkeychain helper blocks on a GUI prompt in this environment. | Unblocks autonomous pushes without changing Seth's global git config. |
| 9 | 2026-12-05 | Oscillator band-limiting always uses the **base** sample rate's Nyquist, independent of the matrix oversampling factor. | Oscillator output is then identical at 1x/2x/4x/8x; oversampling serves only the nonlinear stages. |
| 10 | 2026-12-05 | Morph frame map: frames 0/64/128/192/255 = sine/triangle/saw/square/5% pulse. Sine->triangle and saw->square are crossfades; triangle->saw is a continuous skew of the rise fraction; square->pulse is a continuous duty-cycle sweep (AC-normalised to peak 1). | Crossfades alone would make the square->pulse section sound like a mix instead of PWM. Keys land on exact frames so Shape 0.5 is an exact saw. |
| 11 | 2026-12-05 | Envelope retrigger restarts the attack from the **current level** (analog behaviour), not from zero. | No click on retrigger; matches hardware ADSRs. |
| 12 | 2026-12-05 | Mono: every note-on retriggers envelopes. Legato: overlapping notes change pitch without retrigger. `mono_retrigger` controls whether dropping back to a still-held note (after releasing the top note) retriggers, in both modes. | SPEC §8 says "retrigger is selectable" without defining the two modes further. |
| 13 | 2026-12-05 | Glide is linear in semitones (constant time), advanced on the 16-sample control grid; the voice snaps exactly to the target at the end. | Exact arrival (±0 cents); time error < 0.33 ms. |
| 14 | 2026-12-05 | Control-rate updates happen only on the absolute 16-sample grid (plus at note events), never at block boundaries. | Required for output to be bit-identical across block sizes (SPEC §17 / M11). Verified by test. |
| 15 | 2026-12-05 | **Parameter IDs frozen at v0.2** (291 parameters, `src/dsp/Params.h`). New parameters append to the end of the X-macro list; nothing is renamed, removed or reordered. Loading a state that lacks a parameter fills in the table default. `stateVersion` lives on the state tree (currently 1) and `migrateState()` is the single place for translations. | SPEC §2. |
| 16 | 2026-12-05 | Mod-matrix destinations (`modN_dst`) store the parameter's **index in the table** (0..1023, Int), not a choice list. | Stable under the append-only rule; the UI maps index <-> name. Non-modulatable targets are ignored by the engine. |
| 17 | 2026-12-05 | ENV1/ENV3/ENV4-6 run per voice from M2 even though their consumers (matrix, filter, mod matrix) arrive later; ENV1 already drives the pre-matrix VCA. | Lets the envelope engines be tested at M2 as the plan requires, with no rewiring later. |
