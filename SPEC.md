# additive_ — Design Spec

Spec version: 1.0 (2026-12-05). Working title: **additive_**. Owner: Seth Richardson / Richardson Media Solutions LLC.

This is the source of truth for what gets built. If something here is ambiguous, pick the option most consistent with the concept below, record the choice in `DECISIONS.md`, and keep going.

---

## 0. Concept

A polyphonic **waveshaping (distortion) synthesizer**. Simple waves (starting from a pure sine) get their harmonics from a matrix of distortion stages, not from a complex oscillator. Think "saturator at 100% on a sine wave," made deliberate and playable.

Harmonics are *added* by distortion. This is not a classic additive (sine-partial bank) engine. Do not build a partial bank.

The one literally additive element is the **Chebyshev** distortion type, which lets the player dial in specific harmonics.

## 1. Platform, formats, identity

| Item | Value |
|---|---|
| Formats | VST3, AU (instrument, `aumu`), Standalone |
| Platform | macOS first, universal binary (arm64 + x86_64). Keep CMake Windows-ready but don't build Windows in v1. |
| Framework | JUCE 8 (pinned tag via CMake FetchContent) for the plugin wrapper and UI only. See §2. |
| Plugin name | `additive_` |
| Manufacturer | Richardson Media Solutions |
| Manufacturer code | `Rmsl` |
| Plugin code | `Adt1` |
| Bundle ID | `com.richardsonmediasolutions.additive` |
| Inputs | Optional stereo sidechain input bus (for External In, §6.4). Main output stereo. |

Manufacturer and plugin codes must never change after the first tagged build. Changing them breaks saved DAW sessions.

## 2. Architecture rules

- **DSP core is framework-independent.** Everything in `src/dsp/` and `modules/console/` is plain C++20 with zero JUCE includes. The JUCE layer (`src/plugin/`, `src/ui/`) wraps it. This keeps the plugin framework swappable later, because licensing is not final.
- **Console module is reusable.** `modules/console/` is a self-contained module with its own tests and README, so it can be dropped into other plugins.
- Real-time safety: no allocation, locks, file I/O, or logging on the audio thread. Flush denormals. Guard against NaN/Inf.
- Per-voice processing (oscillators through filters) runs at the oversampled rate. Global processing (chord drive, Squash, FX, master) runs at base rate, except stages that need their own oversampling.
- Modulation runs at control rate (every 16 base-rate samples) with per-parameter smoothing to audio rate.
- **Parameter IDs are permanent** once v0.2 is tagged. Never rename or remove a parameter ID. Add new ones instead, and keep a state version number for migrations.

## 3. Signal flow

```
PER VOICE (oversampled)
  Osc 1 (morph) ┐
  Osc 2 (morph) ┤
  Sub           ┼─► Mixer ─► [ENV1 Drive VCA] ─► Distortion Matrix ─► [ENV2 Amp VCA] ─► Filter section ─┐
  Noise         ┤                                                                                     │
  Ext In        ┤                                                                                     │
  Feedback ◄────┘◄─────────────── feedback tap (post-distortion or post-filter) ◄─────────────────────┘

GLOBAL (summed voices)
  Voice sum ─► Chord Drive ─► [Squash if Pre-FX] ─► Chorus ─► Delay ─► Reverb ─► [Squash if Post-FX]
           ─► Width ─► Output gain ─► CONSOLE (always the last tone stage) ─► Safety limiter ─► Out
```

The safety limiter after Console is protection only (§13), not a tone stage. **Console is always the last tone stage.**

## 4. Voices and pitch

- 8-voice polyphony. Voice modes: Poly, Mono, Legato.
- Voice stealing: oldest released voice first, then the quietest, then the oldest.
- Glide time 0–5 s. Glide mode: Always / Legato only.
- Pitch bend range 0–24 semitones (default 2). Global transpose ±24 semitones.

## 5. Oscillators (×2)

**Morph oscillator.** One continuous Shape control sweeps cleanly through:

| Shape | Wave |
|---|---|
| 0.00 | sine |
| 0.25 | triangle |
| 0.50 | saw |
| 0.75 | square |
| 1.00 | narrow pulse (~5% duty) |

Implementation:
- Precompute band-limited wavetables from harmonic specs, so the sine is a pure sine.
- 256 morph frames × 2048 samples per frame, with one mip level per octave.
- Interpolate between frames and between samples. The morph sweep must be smooth with no clicks or steps.

Per oscillator:
- Shape 0–1
- Coarse ±48 semitones
- Fine ±100 cents
- Phase mode: Free / Reset on note
- On/off
- Osc 1 default on, Osc 2 default off

**Sub:** follows Osc 1 pitch. Octave −1 / −2. Shape sine ↔ square (continuous).

**Noise:** White / Pink.

## 6. Mixer

### 6.1 Levels
Osc 1, Osc 2, Sub, Noise, Ext In, and Feedback each have a level control (0–1, Feedback scaled per §6.3).

### 6.2 Pre-distortion drive envelope (ENV1)
The mixer output is multiplied by ENV1 before entering the matrix. This envelope shapes *timbre* over the note: how hard the signal hits the distortion.

ENV1 Depth (0–100%): at 0% the drive into the matrix is constant at full level.

### 6.3 Feedback (the loop trick, done internally)
- Per-voice feedback path with a 1-sample delay at the oversampled rate.
- Tap point: Post-Distortion / Post-Filter.
- Amount 0–110%. Above 100% the loop runs away musically, held in check by a soft limiter in the loop.
- Feedback Tone: tilt filter in the loop.
- Polarity invert switch.
- DC blocker in the loop.
- Must stay bounded: no NaN, peaks contained.

### 6.4 External In
Source is the sidechain input bus. Modes:
- **Per-Voice:** external audio is fed into every active voice and shaped by that voice's envelopes. Notes gate it.
- **Thru:** external audio runs through a dedicated always-on voice. It has the full voice chain (matrix, filters) with ENV1/ENV2 bypassed, so the synth works as an effect on a bass guitar via sidechain.

## 7. Distortion matrix

### 7.1 Routing
Four slots. Routing modes:
- **Series:** 1 → 2 → 3 → 4
- **Parallel:** all four slots fed from the input, summed. Each slot's Output sets its lane level. A Dry level control is added.
- **2+2:** lane A = 1 → 2, lane B = 3 → 4, lanes summed with a balance control.

### 7.2 Per-slot parameters

| Parameter | Range / values |
|---|---|
| Type | see §7.4 |
| Drive | 0–48 dB |
| Bias | −1…+1 (DC offset before the shaper, which creates even harmonics; DC blocked after) |
| Tone | tilt, ±1 |
| Mix | 0–100% |
| Output | −24…+12 dB |
| Bypass | on/off |
| Chebyshev only | Harmonic levels H2–H8, each 0–1 (always present in state, only shown when Type = Chebyshev) |

### 7.3 Matrix globals
- Input trim, Output trim
- Oversampling 1× / 2× / 4× / 8× (default 4×). Oversampling covers distortion and filters per voice.
- Auto-gain (default on): compensates level so sweeping Drive changes tone more than loudness. Target ±3 dB across the Drive range.

### 7.4 Types

| # | Name | Behavior |
|---|---|---|
| 1 | Tape | Smooth symmetric saturation (tanh family) |
| 2 | Hard Clip | Brickwall clip |
| 3 | Tube | Asymmetric triode-style transfer. Even harmonics that respond to Bias. |
| 4 | Op-Amp | Rail clipping plus slew-rate limiting, so distortion rises with frequency and level. Tone sets slew rate. |
| 5 | Transformer | Core saturation that rises as frequency falls (low end saturates first), with a light hysteresis-style memory |
| 6 | Wavefolder | Multi-stage fold. Bias sets symmetry. |
| 7 | Rectifier | Continuous morph from half-wave to full-wave |
| 8 | Chebyshev | Harmonic shaper using H2–H8 sliders. Drive sets intensity; Tone sets odd/even balance. |
| 9 | Sine Shaper | sin(drive·x) style |
| 10 | Crush | Drive = bit depth reduction, Tone = sample-rate reduction (relative to base rate) |
| 11 | **Crossover** (signature) | Class-B crossover gap: a dead zone around zero. It gets *dirtier as the signal gets quieter*, so note tails and releases turn gritty. Drive = gap width, Tone = gap softness. |
| 12 | **Self-Warp** (signature) | The signal modulates its own read position in a tiny delay line (self phase modulation), producing FM-like sidebands from a plain wave. Drive = depth, Tone = pre-filter, Bias = asymmetry. |
| 13 | **Sag** (signature) | Power-supply sag: an envelope follower lowers the clip threshold under sustained input, so the drive "blooms" and breathes. Tone = recovery time. |
| 14 | Console | The Console module's preamp nonlinearity (§12) as a matrix type |

Types 11–13 are the "not commonly found in commercial plugins" set.

## 8. Envelopes

All envelopes have:
- Attack / Decay / Release: 0.5 ms – 20 s
- Sustain: 0–1
- Curve: linear ↔ exponential
- Velocity sensitivity: 0–100%

Dedicated envelopes:
- **ENV1 Drive:** pre-distortion VCA (§6.2)
- **ENV2 Amp:** post-distortion VCA, the main voice volume
- **ENV3 Filter:** hardwired to Filter 1 cutoff via bipolar Env Amount (±)

Assignable envelopes: **ENV4, ENV5, ENV6**, routed via the mod matrix.

Mono / Legato behavior: retrigger is selectable.

## 9. Filters

### 9.1 Filter 1 — "Scream"
Character target: as close as possible to the classic late-'70s Japanese semi-modular's 2-pole filter.
- Nonlinear (diode-limited) resonance feedback. It screams and distorts rather than ringing cleanly, and **self-oscillates** at high resonance.
- Zero-delay-feedback virtual-analog model, solved per sample.
- Modes: LP 12 dB, HP 12 dB, BP

| Parameter | Range |
|---|---|
| Cutoff | 20 Hz – 20 kHz |
| Resonance | 0–1.2 (self-oscillation above ~1.0) |
| Drive | 0–24 dB |
| Mode | LP / HP / BP |
| Env Amount (ENV3) | ±100% |
| Key Track | 0–100% |

Self-oscillation should track the keyboard at 100% Key Track within ±15 cents over C2–C6.

### 9.2 Filter 2 — "Shape"
Character target: tame but can get nasty. Classic 2-pole state-variable character.
- Modes: HP (default) / BP / LP / Notch
- Drive 0–24 dB
- Resonance capped so it **never self-oscillates**

| Parameter | Range |
|---|---|
| Cutoff | 20 Hz – 20 kHz |
| Resonance | 0–1 (capped) |
| Drive | 0–24 dB |
| Mode | HP / BP / LP / Notch |
| Key Track | 0–100% |

### 9.3 Routing
Series F1 → F2 (default) / Series F2 → F1 / Parallel with a balance control.

### 9.4 Married mode (switch)
- The F1 Cutoff knob sweeps both filters.
- The F2 Cutoff control becomes **Offset** (±48 semitones) relative to F1, so a fixed-interval window moves as one.
- F1 Key Track and ENV3 apply to both filters. F2's own Key Track is ignored while married.
- Mod matrix routings to F1 Cutoff move both filters. Routings to F2 Cutoff modulate the offset.

All cutoffs are clamped below 0.45 × the current processing rate.

## 10. Chord Drive (global)
- Single saturation stage on the summed voices, before FX.
- Type: a subset of matrix types (Tape, Tube, Op-Amp, Transformer, Hard Clip, Console)
- Drive, Tone, Mix, Output, Bypass (default bypassed)
- Own 4× oversampling
- This is the deliberate "distort the whole chord" intermodulation sound.

## 11. FX (fixed order: Chorus → Delay → Reverb)

Every FX unit has Bypass and Mix.

**Chorus — two-button bucket-brigade style**
- Modes I / II / I+II, stereo
- BBD-style high-frequency rolloff
- Optional hiss (default off)

**Delay**

| Parameter | Range / values |
|---|---|
| Mode | BBD (darker repeats; longer times get darker) / Tape (wow and flutter, loop saturation) |
| Time | 1 ms – 2 s, or tempo-synced |
| Feedback | 0–110%, saturated in the loop |
| Tone | ± |
| Wow/Flutter | 0–1 (Tape mode) |
| Ping-pong | on/off |

**Reverb**

| Mode | Parameters |
|---|---|
| Plate (classic plate-reverb topology from the published literature) | Size, Decay 0.2–20 s, Pre-delay 0–250 ms, Damping |
| Spring | Tension, Decay, Drip, using dispersive allpass chains for the chirp |

## 12. Master section

### 12.1 Squash (3-band upward + downward compressor)
- Linkwitz-Riley crossovers, default ~90 Hz and ~2.5 kHz, adjustable
- Depth 0–100% (default 0)
- Time (scales attack and release)
- Upward amount, Downward amount
- Per-band output gain
- Input / Output gain
- **Position: Pre-FX / Post-FX**

### 12.2 Width
Mid/side width, 0–200%.

### 12.3 Output gain
±24 dB.

### 12.4 Console (always the last tone stage)
Character target: a classic British class-A transformer-coupled preamp/EQ channel. Built in `modules/console/` as a reusable module.

| Control | Values |
|---|---|
| Input (drive) | Input transformer saturation (low-frequency heavy) → single-ended class-A stage (even harmonics) → output transformer |
| High-pass | Off / 50 / 80 / 160 / 300 Hz, 18 dB/oct |
| Low shelf | Off / 35 / 60 / 110 / 220 Hz, ±16 dB |
| Mid bell | Off / 360 / 700 / 1.6k / 3.2k / 4.8k / 7.2k Hz, ±18 dB, broad Q |
| High shelf | 12 kHz, ±16 dB |
| Output trim | |
| Bypass | |

Default: engaged, low drive, EQ flat. Subtle sauce.

## 13. Safety
- Transparent protection limiter at −0.3 dBFS after Console. Always on.
- NaN/Inf guard that resets the affected voice or module.
- All feedback loops (voice feedback, delay feedback, filter resonance) must stay bounded under any parameter combination.

## 14. Modulation

**Sources:**
- ENV4–6, LFO1–3
- Velocity, Key (note number), Random-per-note
- Mod wheel, Pitch bend
- Channel aftertouch, **Polyphonic aftertouch** (per voice)
- Macro 1–4

**LFO (×3):**

| Parameter | Values |
|---|---|
| Shape | sine, triangle, saw up, saw down, square, sample & hold, smooth random |
| Rate | 0.01–50 Hz, or tempo sync 1/64 – 8 bars (straight, dotted, triplet) |
| Poly | on/off. On = independent LFO per voice. Off = one global LFO. |
| Retrigger | on/off. Poly + retrigger: each voice resets phase at note-on. Global + retrigger: resets on the first note after all notes are released. |
| Start phase | 0–360° |
| Fade-in | 0–10 s |
| Polarity | Unipolar / Bipolar |

**Mod matrix:** 16 slots. Each slot has Source, Destination (any continuous automatable parameter), Amount (bipolar), and an optional Via source that scales the amount.
- Right-clicking any knob shows "Assign to…" and creates a slot.
- Knobs show modulation as an arc ring.
- When a per-voice source targets a global parameter, it uses the value from the most recently triggered voice.

Drag-and-drop modulation is v2. MPE is out of scope.

## 15. UI
- Custom vector-drawn look (no bitmap assets), dark theme. Resizable 75–200%, default about 1400 × 860.
- Panels laid out left → right in signal-flow order:
  Oscillators/Mixer → Matrix → Filters → Chord Drive/FX → Master.
- Bottom area holds tabs for Envelopes, LFOs, and Mod Matrix.
- **Harmonic display** next to the matrix: bars for partials 1–32. They are computed on a background thread by rendering a test cycle through the current matrix settings, and update as knobs move.
- Knobs:
  - Show the value while hovering or dragging
  - Double-click to reset
  - Cmd-drag for fine adjustment
  - Draw the modulation ring
- Preset bar along the top.
- UI labels use the generic names in this spec. No brand or model names anywhere (see CLAUDE.md).

## 16. Presets
- Factory presets in `presets/`. Categories: Init, Bass, Lead, Pad, Keys, Pluck, Drone, FX.
- About 30 factory presets plus **Init**: Osc 1 pure sine, matrix slots bypassed, filters open, FX off.
- User presets saved to `~/Library/Audio/Presets/Richardson Media Solutions/additive_/`.
- Presets should land within about ±3 dB of a common loudness reference.

## 17. Performance targets
- 8 voices, 4× oversampling, every module on: under 20% of one core at 48 kHz / 128 buffer on Apple Silicon.
- Works at 44.1, 48, 88.2, 96, and 192 kHz, and buffer sizes 1–4096, including variable buffer sizes.

## 18. Parking lot (not v1)
- Drag-and-drop modulation
- MPE
- Unison
- Oscillator hard sync / FM
- AAX
- Windows build
- Wavetable import
- A separate "additive_ FX" audio-effect build target
