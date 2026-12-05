# Changelog

All notable changes. Format: Keep a Changelog. Versions are milestone tags.

## [Unreleased]

## [v0.0] — 2026-12-05 — M0 Scaffold
- CMake project (JUCE 8.0.17-security, Catch2 v3.16.1 via FetchContent), universal binary, VST3/AU/Standalone.
- Pure C++ DSP core skeleton (`src/dsp`), analysis lib (`src/analysis`), console module stub (`modules/console`).
- `tools/render` offline CLI: notes/MIDI → WAV + analysis JSON.
- Scripts: build, test, validate (pluginval + auval), fetch_pluginval.
- GitHub Actions CI (macOS).
- Plugin outputs silence.
