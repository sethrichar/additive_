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
