# additive_ — Release notes

## 1.1 · 2026-12-06
UI iteration after the first listening round: envelopes as faders, an output scope under Master, a Shape preview on each oscillator page, and a simplified Squash page (advanced knobs behind **More**). No DSP changes; presets and saved states load unchanged.

# additive_ 1.0 — Release notes

2026-12-05 · Richardson Media Solutions

additive_ is a polyphonic waveshaping synthesizer for macOS: simple waves gain their harmonics from a four-slot distortion matrix, two character filters, a global Chord Drive, bucket-brigade chorus, BBD/tape delay, plate/spring reverb, a three-band Squash compressor and a console-style preamp/EQ as the last tone stage.

## Package

| Item | Notes |
|---|---|
| `additive_.vst3` | VST3 instrument, universal (arm64 + x86_64) |
| `additive_.component` | Audio Unit instrument (`aumu`, `Rmsl` / `Adt1`) |
| `additive_.app` | Standalone |
| `MANUAL.md` | User manual |
| Requirements | macOS 11 or later |

The 1.0 build is **ad-hoc signed and not notarized**: see the manual's install section for the one-time Gatekeeper step. A Developer ID signed and notarized build will follow.

## What is in 1.0

- 8-voice engine with morphing band-limited oscillators (sine → triangle → saw → square → pulse), sub, noise, external input (per-voice or thru), per-voice feedback loop, Poly / Mono / Legato with glide.
- Distortion matrix: four slots, Series / Parallel / 2+2 routing, 1×–8× oversampling, auto-gain, 14 types including the signature Crossover, Self-Warp and Sag, and a Chebyshev harmonic shaper (H2–H8).
- Filters: "Scream" (nonlinear, self-oscillating 2-pole, LP/HP/BP) and "Shape" (state-variable HP/BP/LP/Notch), three routings, Married mode with offset.
- Six envelopes (Drive, Amp, Filter, three assignable), three LFOs (tempo sync, poly, retrigger, fade), a 16-slot modulation matrix with Via, four macros, right-click Assign to… and modulation rings on every knob.
- Chord Drive, Chorus (I / II / I+II), Delay (BBD / Tape, sync, ping-pong, 110 % feedback), Reverb (plate / spring), Squash (3-band up/down, pre or post FX), Width, Output, Console (preamp drive, stepped HPF, low shelf, mid bell, high shelf), −0.3 dBFS safety limiter.
- Harmonic display of partials 1–32 rendered through the live matrix settings.
- Resizable vector UI (75–200 %), preset bar with category browser, Init plus 30 factory presets levelled to a common loudness, user presets as JSON in `~/Library/Audio/Presets/Richardson Media Solutions/additive_/`.
- Sample rates 44.1–192 kHz; buffers 1–4096 including variable sizes; output bit-identical regardless of block size.
- Validated with pluginval at strictness 10 and `auval`; 98 automated tests cover the engine, the console module and the plugin.

## Known limitations

- Not notarized (see above).
- No Windows build, AAX, MPE, unison, oscillator sync/FM or wavetable import in 1.0 (planned areas, see the project roadmap).
- Factory presets are not exposed as host programs; use the plugin's own preset bar.

## Version history

See `CHANGELOG.md` for the milestone-by-milestone record (v0.0 – v0.13 → 1.0).
