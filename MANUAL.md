# additive_ — User Manual

additive_ is a polyphonic **waveshaping synthesizer**. Simple waves, starting from a pure sine, get their harmonics from a four-slot matrix of distortion stages rather than from a complex oscillator. Think of a saturator at 100 % on a sine wave, made deliberate and playable.

Version 1.0 · macOS 11 or later · Apple Silicon and Intel · VST3, AU (instrument) and Standalone.

---

## 1. Installing

| Format | Copy to |
|---|---|
| `additive_.vst3` | `~/Library/Audio/Plug-Ins/VST3/` |
| `additive_.component` | `~/Library/Audio/Plug-Ins/Components/` |
| `additive_.app` | `/Applications` (or anywhere) |

Restart your DAW after copying. In Logic Pro, open the Plug-in Manager if the AU does not appear and press *Reset & Rescan Selection*.

The 1.0 build is ad-hoc signed and not notarized. If macOS refuses to open it, right-click the Standalone app and choose *Open* once, or for plug-ins remove the quarantine flag:

```bash
xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/additive_.vst3 ~/Library/Audio/Plug-Ins/Components/additive_.component
```

User presets are stored in `~/Library/Audio/Presets/Richardson Media Solutions/additive_/`.

## 2. Signal flow

```
PER VOICE (oversampled)
  Osc 1 ┐
  Osc 2 ┤
  Sub   ┼─► Mixer ─► Drive Env ─► Distortion Matrix ─► Amp Env ─► Filters ─┐
  Noise ┤                                                                  │
  Ext In┤                                                                  │
  Feedback ◄──────────── tap: post-distortion or post-filter ◄─────────────┘

GLOBAL
  Voices ─► Chord Drive ─► [Squash pre] ─► Chorus ─► Delay ─► Reverb ─► [Squash post]
         ─► Width ─► Output ─► Console ─► safety limiter ─► out
```

The panels in the window follow this order left to right. Everything before the filters runs at the oversampled rate (1×–8×, default 4×).

## 3. The window

The editor is a single 1400 × 860 layout that scales from 75 % to 200 %: drag the corner. The size is remembered with the session.

- **Preset bar** (top): `<` / `>` step through presets. Click the name for a menu by category (Init, Bass, Lead, Pad, Keys, Pluck, Drone, FX, User), *Save as user preset…*, *Show user presets folder*, *Rescan*. **Save…** stores the current sound as a user preset; **Init** returns to the starting patch.
- **Knobs**: hover or drag to see the value; double-click resets; hold ⌘ while dragging for fine control; right-click for *Assign to…* (creates a mod-matrix slot aimed at this knob), *Clear modulation* and *Reset to default*. The outer ring shows how far modulation can move the knob.
- **Faders** (Envelopes tab) behave like the knobs: value while dragging, double-click reset, ⌘ fine drag, right-click menu; the thin bar beside the track shows the modulation span.
- **Scope** (bottom of the Master panel): the actual output after Console and the limiter, triggered on a rising zero crossing.
- **Bottom tabs**: Envelopes, LFOs, Mod Matrix (with Macros).

## 4. Voices and pitch

- 8 voices. **Mode** Poly / Mono / Legato. **Retrig** decides whether a new note in Mono/Legato restarts the envelopes.
- **Glide** 0–5 s; **Glide mode** Always / Legato only.
- **Bend** range 0–24 semitones (default 2). **Transpose** ±24 semitones.

## 5. Oscillators and mixer

Two identical morph oscillators. **Shape** sweeps continuously through sine (0) → triangle (0.25) → saw (0.5) → square (0.75) → narrow pulse (1). The tables are band-limited, so the sine really is a sine and the sweep has no steps.

Per oscillator: **On**, **Shape**, **Coarse** ±48 st, **Fine** ±100 ct, **Phase Reset** (restart the wave on every note), **Level**. Osc 1 is on by default, Osc 2 off. The strip above the knobs draws one cycle of the current Shape (the raw table, before the matrix and filters) and names the segment you are in.

- **Sub** follows Osc 1 one or two octaves down; its Shape morphs sine ↔ square.
- **Noise**: White or Pink, with a level.
- **Ext In** (the sidechain input). *Per-Voice*: the external signal is fed into every playing voice and shaped by its envelopes. *Thru*: a dedicated always-on voice with the full matrix and filter chain and the Drive/Amp envelopes bypassed, so the synth works as an effect on, say, a bass guitar.
- **Feedback** (the "FB" tab): a per-voice one-sample loop. **Amount** 0–110 % (above 100 % it runs away musically, held by a soft limiter), **Tap** post-distortion or post-filter, **Tone** tilt in the loop, **Invert** polarity.

## 6. Envelopes

Every envelope is a row of faders: Attack, Decay and Release (0.5 ms – 20 s), Sustain, **Curve** (linear ↔ exponential) and **Vel** (velocity sensitivity).

| Envelope | Job |
|---|---|
| **Drive Env** | Scales the signal going *into* the matrix. **Depth** 0 % = constant full drive; higher = timbre moves over the note. |
| **Amp Env** | The voice's volume after the matrix. |
| **Filter Env** | Hard-wired to Filter 1 cutoff through the bipolar **Amount**. |
| **Env 4–6** | Free; route them in the Mod Matrix. |

## 7. Distortion matrix

Four slots. **Routing**: *Series* (1→2→3→4), *Parallel* (all four fed from the input and summed, with a **Dry** level) or *2+2* (lane A = 1→2, lane B = 3→4, mixed with **Balance**). **Input** / **Output** trims. **Oversampling** 1×–8× covers the distortion and the filters. **Auto-Gain** (default on) keeps the level roughly steady while you sweep Drive, so Drive changes tone more than loudness.

Each slot: **Type**, **Drive** 0–48 dB, **Bias** (DC offset before the shaper, which creates even harmonics; the DC is removed afterwards), **Tone** (tilt), **Mix**, **Output** −24…+12 dB, **Bypass**. The Chebyshev type adds **H2–H8** harmonic levels.

| Type | What it does | Try |
|---|---|---|
| Tape | Smooth symmetric saturation | Everything; the safe choice |
| Hard Clip | Brickwall clip | Buzzy, square-like tones |
| Tube | Asymmetric triode-style curve; Bias controls the even harmonics | Warm basses and keys |
| Op-Amp | Rail clipping plus slew-rate limiting, so it distorts more as frequency and level rise; Tone sets the slew rate | Screaming leads |
| Transformer | Core saturation that rises as frequency falls, with a light memory | Fat low end |
| Wavefolder | Multi-stage fold; Bias sets symmetry | Glassy, bell-like partials |
| Rectifier | Continuous morph from half-wave to full-wave | Octave-up and hollow tones |
| Chebyshev | Dial in harmonics 2–8 directly; Drive sets intensity, Tone the odd/even balance | Organ and brass partials |
| Sine Shaper | sin(drive · x) | FM-like timbres from a sine |
| Crush | Drive = bit depth, Tone = sample-rate reduction | Lo-fi |
| Crossover | A dead zone around zero that gets *dirtier as the signal gets quieter*; Drive = gap width, Tone = softness | Gritty tails and releases |
| Self-Warp | The signal modulates its own read position in a tiny delay line, producing FM-like sidebands; Drive = depth, Tone = pre-filter, Bias = asymmetry | Vowels, metallic sweeps |
| Sag | A power-supply sag: an envelope follower lowers the clip threshold under sustained input so the drive blooms and breathes; Tone = recovery time | Plucks and swells |
| Console | The Console module's preamp nonlinearity as a matrix type | Gentle thickening |

**Harmonic display** (above the matrix): bars for partials 1–32 of a test cycle through the current matrix settings, odd harmonics in blue and even in orange, computed in the background and updated as you turn knobs.

## 8. Filters

**Filter 1 — "Scream"**: a nonlinear 2-pole filter with diode-limited resonance. It distorts rather than rings and self-oscillates above about 1.0 resonance (tracking the keyboard at 100 % Key Track). Modes LP / HP / BP. Cutoff 20 Hz – 20 kHz, **Resonance** 0–1.2, **Drive** 0–24 dB, **Key Track** 0–100 %, **Env Amount** ±100 % from the Filter Env.

**Filter 2 — "Shape"**: a tamer 2-pole state-variable filter. Modes HP (default) / BP / LP / Notch. Its resonance is capped so it never self-oscillates.

**Routing**: F1 > F2, F2 > F1 or Parallel with **Balance**. **Married** links the two: the Filter 1 cutoff sweeps both, Filter 2's cutoff becomes an **Offset** (±48 semitones) and Filter 1's key tracking and envelope apply to both.

## 9. Chord Drive

One saturation stage on the *summed* voices, before the effects, with its own 4× oversampling: Type (Tape, Tube, Op-Amp, Transformer, Hard Clip, Console), Drive, Tone, Mix, Output, Bypass (default bypassed). This is the deliberate "distort the whole chord" intermodulation sound.

## 10. Effects (Chorus → Delay → Reverb)

Each unit has **Bypass** and **Mix**.

- **Chorus**: two-button bucket-brigade style, modes I / II / I+II, stereo, with the brigade's high-frequency roll-off and optional **Hiss**.
- **Delay**: **Mode** BBD (darker repeats, longer times get darker) or Tape (wow and flutter, loop saturation). **Time** 1 ms – 2 s or **Sync** to the host tempo in divisions from 1/64 to 8 bars (straight, dotted, triplet). **Feedback** 0–110 % (saturated in the loop, so it stays bounded). **Tone**, **Wow/Flutter**, **Ping-Pong**.
- **Reverb**: **Plate** (Size, Decay 0.2–20 s, Pre-Delay 0–250 ms, Damping) or **Spring** (Tension, Decay, Drip for the characteristic chirp).

## 11. Master

- **Squash**: a three-band upward + downward compressor. In view: **Position** Pre-FX or Post-FX, **Depth** 0–100 % (0 = off), **Time** scales attack and release, **Upward** / **Downward** amounts. **More** reveals the **Low X** / **High X** crossovers (default about 90 Hz and 2.5 kHz), **Input** / **Output** and the per-band **Low / Mid / High** gains.
- **Width**: mid/side width 0–200 %.
- **Output**: ±24 dB.
- **Console**: always the last tone stage. A class-A, transformer-coupled preamp and EQ channel: **Input** drive, **High-Pass** Off / 50 / 80 / 160 / 300 Hz (18 dB/oct), **Low** shelf Off / 35 / 60 / 110 / 220 Hz ±16 dB, **Mid** bell Off / 360 / 700 / 1.6k / 3.2k / 4.8k / 7.2k Hz ±18 dB, **High** shelf 12 kHz ±16 dB, **Output** trim, **Bypass**. Default: engaged, low drive, EQ flat.
- A transparent protection limiter at −0.3 dBFS sits after Console. It is always on and is not a tone stage.

## 12. Modulation

**Sources**: Env 4–6, LFO 1–3, Velocity, Key, Random (per note), Mod Wheel, Pitch Bend, Aftertouch, Poly Aftertouch, Macro 1–4.

**LFOs** (×3): Shape sine / triangle / saw up / saw down / square / sample & hold / smooth random; **Rate** 0.01–50 Hz or **Sync** with a **Division**; **Poly** (one LFO per voice) or global; **Retrigger** (poly: each voice resets at note-on; global: resets on the first note after all notes are released); **Start Phase**; **Fade In** 0–10 s; **Bipolar** / unipolar.

**Mod Matrix**: 16 slots of Source → Destination (any continuous parameter) × Amount (bipolar), optionally scaled by a **Via** source. The quickest way to fill a slot is to right-click a knob and choose *Assign to…*. When a per-voice source targets a global parameter (an effect, say), the most recently played voice drives it. **Macros 1–4** are plain knobs meant as sources: assign one to several destinations and map it to a controller in your DAW.

## 13. Presets

Factory bank: Init plus 30 presets across Bass, Lead, Pad, Keys, Pluck, Drone and FX. Init is a pure sine through a bypassed matrix with open filters and no effects: the place to start a sound. All presets are levelled to a common loudness, so browsing does not jump.

Your own presets are JSON files in `~/Library/Audio/Presets/Richardson Media Solutions/additive_/`. They appear after the factory bank, under their saved category. Copy the files between machines or share them freely.

## 14. Tips

- Start from Init, raise Slot 1's Drive on a sine, and watch the harmonic display: that is the whole idea of the instrument.
- Drive Env Depth is the fastest route to a plucky or evolving timbre: the same patch goes from dull to bright over the note.
- Crossover and Sag react to *level*: put them after an envelope-shaped stage and listen to the tails.
- Married filters with a BP Filter 2 at a fixed offset give formant-like sweeps from one knob.
- Chord Drive is where chords stop being three separate notes.
- The safety limiter means you cannot clip the output, but you can still overload Console and Squash on purpose.

## 15. Specifications

- 8 voices · oversampling 1×–8× per voice · 44.1–192 kHz · buffer sizes 1–4096 (including variable).
- CPU: 8 voices, 4×, everything on, 48 kHz / 128 samples: under 20 % of one core on Apple Silicon (measured 17.7 %).
- Latency: reported to the host (the oversampling filters only).
- Sidechain input: stereo, used by Ext In.
- State: all parameters plus the preset name and the window size; parameter IDs are permanent, so sessions keep loading across versions.
