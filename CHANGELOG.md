# Changelog

All notable changes. Format: Keep a Changelog. Versions are milestone tags.

## [Unreleased]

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
