# BUILD_PLAN.md — additive_

Work these milestones in order. Each milestone ends with:
1. All acceptance tests pass, plus `scripts/validate.sh`
2. A listening pack in `renders/v0.N/`
3. Tag `v0.N`, merge `dev` → `main`, push, CHANGELOG entry
4. PROGRESS.md updated

The thresholds below are the bar. Don't lower them without logging the reason in DECISIONS.md.

---

## M0 — Scaffold
**Build:**
- CMake project with JUCE 8 at a pinned tag (FetchContent)
- Targets: VST3, AU, Standalone; universal binary
- Catch2 tests (pinned)
- `tools/render`: an offline CLI that loads the processor, plays a note list or MIDI file, writes WAV, and writes analysis JSON (spectrum, THD, peak, RMS, DC)
- `scripts/build.sh`, `scripts/test.sh`, `scripts/validate.sh`
- Fetch pluginval into `tools/`
- Create PROGRESS.md, DECISIONS.md, BLOCKERS.md, FEEDBACK.md (empty, with instructions at the top for Seth), CHANGELOG.md, THIRD_PARTY.md, docs/references.md
- `.gitignore` covering build/ and renders/
- Plugin outputs silence

**Accept:** clean build of all three formats; pluginval passes (strictness 5); auval passes; `tools/render` produces a valid WAV.

## M1 — Voice engine + oscillators + mixer
**Build:**
- `src/dsp` core
- 8-voice allocator: Poly / Mono / Legato, stealing rules, glide, pitch bend
- Morph wavetable oscillators (SPEC §5)
- Sub, Noise, mixer
- Temporary simple amp gate

**Accept:**
- Sine (Shape 0) THD < −90 dB
- Saw (Shape 0.5) at 110 Hz: harmonics 1–32 follow 1/n within ±0.5 dB
- Saw at 4 kHz / 48 kHz: no non-harmonic component above −70 dBc
- Sweeping Shape 0→1 over 2 s produces no clicks (sample-delta and spectral-flux checks)
- Voice-allocation tests pass for all modes
- Glide reaches the target pitch within ±1 cent

## M2 — Parameters, envelopes, state
**Build:**
- Full parameter layout for the **entire SPEC** (IDs final from here on; unbuilt features exist as inert parameters)
- Smoothing
- ENV1 / ENV2 / ENV3 and ENV4–6 engines
- State save/load with version field

**Accept:**
- ADSR stage timings within ±1%
- Zipper test: an automated Cutoff/level sweep shows no stepping artifacts
- State round-trips every parameter exactly
- Loading a state with a missing parameter falls back to defaults

## M3 — Oversampling + distortion matrix (types 1–10)
**Build:**
- Halfband oversampler (own implementation, no JUCE)
- Matrix routing: Series / Parallel / 2+2
- Per-slot parameters, auto-gain, DC blocking
- ENV1 drive VCA
- Types 1–10

**Accept (110 Hz sine input unless noted):**
- Bias 0 on symmetric types (Tape, Hard Clip, Sine Shaper): even harmonics < −80 dBc
- Tube at moderate drive: H2 > −40 dBc
- Chebyshev with only H3 = 1: H3 dominant, all other harmonics < −60 dBc
- Hard Clip on a 3 kHz sine at 4×: non-harmonic (aliased) energy < −60 dBc
- DC < −60 dBFS after any type with Bias ≠ 0
- Bypassed slot nulls with input (< −120 dB)
- Series, Parallel, and 2+2 produce measurably different results
- Auto-gain holds RMS within ±3 dB across the full Drive sweep

## M4 — Signature and analog types (11–14)
**Build:** Op-Amp, Transformer, Crossover, Self-Warp, Sag, Console-type.

**Accept:**
- Op-Amp: THD at 5 kHz > THD at 200 Hz at equal level
- Transformer: THD at 50 Hz > THD at 1 kHz at equal level
- Crossover: THD rises as input level falls (−6 dB vs −30 dB input)
- Self-Warp: produces sidebands not present in a static waveshaper of equal drive
- Sag: clip threshold measurably lowers under sustained input and recovers per Tone
- No type produces NaN or blow-up under a 60 s random-parameter fuzz render

## M5 — Console module (reusable)
**Build:**
- `modules/console/`: preamp nonlinearity chain plus stepped EQ (SPEC §12.4)
- Its own tests and a README explaining how to drop it into any project

**Accept:**
- Every EQ step frequency within ±5%, gains within ±0.5 dB
- HPF slope 18 dB/oct ±1 dB
- THD rises with Input
- H2 present (even-order character)
- Bypass nulls
- Module builds and tests with zero synth dependencies

## M6 — Filters
**Build:**
- Filter 1 "Scream" (nonlinear zero-delay-feedback, LP / HP / BP)
- Filter 2 "Shape" (state-variable, HP / BP / LP / Notch, resonance capped)
- Routing modes, Married mode, key tracking, ENV3

**Accept:**
- F1 LP slope ~12 dB/oct
- F1 self-oscillates with no input at max resonance
- F1 self-oscillation tracks the keyboard at 100% Key Track within ±15 cents over C2–C6
- F2 impulse response decays at max resonance (never self-oscillates)
- F2 mode responses correct
- Married mode holds the semitone offset across a full cutoff sweep
- Key Track 100% doubles cutoff per octave (±3%)
- 60 s extreme-settings fuzz produces no NaN or blow-up

## M7 — Feedback path + External In
**Build:**
- Per-voice feedback (tap points, tone, polarity, limiter)
- Sidechain input bus
- External In Per-Voice and Thru modes

**Accept:**
- Feedback at 110% stays bounded (peak < +6 dBFS before the safety limiter; no DC; no NaN)
- Thru mode processes sidechain audio with no notes held
- Sidechain bus validates in pluginval and auval

## M8 — Modulation
**Build:**
- LFO1–3 (all SPEC §14 options)
- Mod matrix (16 slots, Via)
- All sources, including poly aftertouch and macros
- Control-rate engine with smoothing

**Accept:**
- LFO rate within ±0.5%
- Tempo sync locks to host BPM in the render harness
- Poly + Retrigger: each voice's LFO starts at its Start phase on note-on
- Poly off: all voices share one phase
- Poly aftertouch on one note modulates only that voice
- Via scaling is correct
- Per-voice source → global destination follows the most recent voice

## M9 — Global chain: Chord Drive, Squash, Width, Console, safety
**Build:**
- Master chain in SPEC §3 order
- Squash with a Pre/Post-FX switch
- Console placed last
- Protection limiter

**Accept:**
- Squash at Depth 0 nulls
- The Pre/Post switch provably reorders the chain (test signal through FX)
- Output peak never exceeds −0.3 dBFS under a hot fuzz render
- Console is the final tone stage, confirmed by a chain-order test

## M10 — FX
**Build:** Chorus (I / II / I+II), Delay (BBD / Tape, sync, ping-pong), Reverb (Plate / Spring).

**Accept:**
- Each FX unit nulls at Mix 0
- Delay time within ±1 sample, sync correct
- Delay feedback at 110% stays bounded
- Reverb RT60 within ±20% of the Decay setting
- Processing 30 s of silence after a tail shows no CPU spike (denormals handled)

## M11 — Performance and robustness
**Accept:**
- CPU target in SPEC §17 met (benchmark in `tools/`)
- 10-minute random-MIDI + random-parameter fuzz: no NaN, no blow-up
- Debug allocation hook confirms zero audio-thread allocations
- All sample rates and buffer sizes in SPEC §17 pass, including variable buffers
- pluginval at **strictness 10**, plus auval

## M12 — UI
**Build:**
- Full editor per SPEC §15: all panels, knobs with mod rings, mod matrix tab, right-click "Assign to…"
- Harmonic display
- Preset bar
- Resizing

**Accept:**
- Editor opens and closes repeatedly without leaks (pluginval)
- A harness saves editor screenshots at 100% and 200% to `renders/v0.12/ui/`
- Review those screenshots yourself: nothing clipped, overlapping, or unlabeled, and fix anything that is
- Every parameter is reachable from the UI

## M13 — Presets
**Build:** Init plus about 30 factory presets across SPEC §16 categories, plus the browser.

**Accept:**
- Every preset loads
- Rendered C2 / C3 / C4 notes and a chord sit within ±3 dB of a common loudness reference
- No clipping
- A listening pack covers every preset

## M14 — Release candidate v1
**Build:**
- `MANUAL.md` (user-facing, generic names only)
- Release build, ad-hoc signed
- `RELEASE_NOTES.md`
- Steps Seth must do himself in BLOCKERS.md: Developer ID signing, notarization, installer

**Accept:** everything from M0–M13 still passes. Tag **v1**.
