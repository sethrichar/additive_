# CLAUDE.md — OP-1-style Arpeggiator Plugin

Working name: **ARP-1** (rename before any public release — don't ship with "OP-1" or Teenage Engineering names/graphics).

## What this is
A MIDI arpeggiator plugin for macOS (VST3 / AU / Standalone) that recreates the Teenage Engineering OP-1 arpeggio sequencer. C++17, JUCE 8 via CMake. The behavior spec below is the source of truth.

## About me (the developer)
- Seth. Live/broadcast audio engineer and technical director. Deep Max/MSP, RNBO, gen~ experience; previously built a granular delay plugin in HISE/JUCE. Reads C++ fine, not a full-time C++ dev.
- I have ADHD. Keep reports short. **End every phase with exactly this block:**
  1. What changed (3–5 bullets)
  2. Build + test result (pass/fail counts)
  3. What I need to do / test by hand (numbered, specific)
  4. The exact next prompt to paste

## My setup (FILL IN)
- Main DAW for testing: `________`
- Local JUCE path (optional, leave blank to use FetchContent): `________`

---

## Hard rules
1. **Engine = pure C++17, zero JUCE includes**, in `/engine`. JUCE wrapper in `/plugin`. Tests in `/tests`. The engine must be unit-testable without a host.
2. **Never report a task done with a failing build or failing tests.** Always run the build and test commands below before reporting.
3. **Commit and push to GitHub (`origin main`) at the end of every phase** with a clear message. Never commit `build/`. The GitHub Actions CI (macOS runner) must be green before a phase counts as done.
4. **Update `PROGRESS.md` at the end of every phase**: Done / Next / Open questions / Ideas (parking lot).
5. **Real-time safe audio thread**: no allocation, locks, logging, or exceptions in `Engine::process` or `processBlock`. Preallocate everything in `prepare`.
6. **No stuck notes, ever.** Every emitted note-on gets a matching note-off, including on: param changes, hold turned off, arp disabled, transport stop, host loop/jump, bypass, sample-rate change, `releaseResources`, destruction.
7. Anything marked **[INTERPRETATION]** in the spec: implement as written, but isolate it (one function / enum / constant) so it's easy to change later.
8. **No scope creep.** Only build the current phase. Good ideas go in `PROGRESS.md → Ideas`.
9. If you need me (installs, permissions, a DAW test, a judgment call): **stop and ask**, with exact commands to run.
10. Prefer small, readable code over clever code. Comment the *why* on anything timing-related.

## Tech stack
- macOS, universal binary (`arm64;x86_64`)
- CMake ≥ 3.22, Ninja generator
- JUCE 8.x via `FetchContent`, **pinned to a specific release tag** (or local path if filled in above)
- Catch2 v3 via `FetchContent` for tests
- `pluginval` for plugin validation; `auval` for AU

## Commands
```
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Debug
cmake --build build
ctest --test-dir build --output-on-failure
```

## Directory layout
```
/engine     ArpEngine (pure C++): note stack, list builder, clock, patterns, swing
/tests      Catch2 tests for the engine
/plugin     JUCE AudioProcessor, parameters, monitor synth, editor/UI
CMakeLists.txt
CLAUDE.md   (this file)
PROGRESS.md
```

---

## Behavior spec
Source: Teenage Engineering OP-1 guide §7.13–7.14 (arpeggio sequencer), plus the OP-1 field's added Direction control. Where the manual is vague, our choice is marked [INTERPRETATION].

### Control map (mirrors OP-1's 4 encoders + SHIFT layer)
| Encoder | Normal | SHIFT |
|---|---|---|
| Blue | Note value | Note length (gate, 1–64 ticks) |
| Green | Trigger mode | Type |
| White | Trigger pattern | Pause / Skip |
| Orange | Hold | Swing |
| (extra) | Direction (OP-1 field) | — |

### Parameters
| ID | Values | Default |
|---|---|---|
| `enabled` | on/off (off = notes pass through untouched) | on |
| `noteValue` | 1/4, 1/4T, 1/8, 1/8T, 1/16, 1/16T, 1/32, 1/32T | 1/16 |
| `gateTicks` | 1–64 | 12 |
| `trigMode` | none, once, each, all, trig | none |
| `type` | 0–3 | 0 |
| `pattern` | 0–11 (11 = custom) | 0 |
| `dashMode` | pause, skip | pause |
| `hold` | on/off | off |
| `swing` | 50–75 % (50 = straight) | 50 |
| `direction` | up, down, up-down, random, as-played | up |
| `freeBpm` | 40–240 (used when host isn't playing) | 120 |
| `monitorSynth` | on/off | on |

- **Note value** list is [INTERPRETATION] — the manual only confirms "T gives triplets" and 1/16 default.
- **Gate ticks**: 1 tick = 1/64 of a quarter note (so 16 ticks = one 1/16 step; 64 ticks = one quarter). [INTERPRETATION] Gate may exceed the step length (overlap/legato). If an arp note would start on a pitch that is still sounding, send that pitch's note-off first (same timestamp, off before on).

### Type — semitone additions from the base note (straight from the manual)
- type 0: +12
- type 1: +12, −12
- type 2: +7, +9, −5
- type 3: +2, +4, +5, +7, +9

Additions outside MIDI 0–127 are dropped (not folded). Additions inherit their base note's velocity and channel.

### Trigger mode — building the arp list
Let **H** = held notes (ordered per Direction, see below) and **A** = the additions for the current Type.
- **none**: list = H. No additions.
- **once**: list = H, then A applied only to the **last note pressed** (by press time, not pitch). Example: held C E G, G pressed last, type 0 → `[C, E, G, G+12]`. [INTERPRETATION]
- **each**: every note followed by its own additions. Type 0 → `[C, C+12, E, E+12, G, G+12]`. [INTERPRETATION]
- **all**: H played whole, then H shifted by each addition in turn. Type 0 → `[C, E, G, C+12, E+12, G+12]`. Type 1 → `[C, E, G, C+12, E+12, G+12, C−12, E−12, G−12]`. [INTERPRETATION]
- **trig**: no additions. The **first-pressed note** (anchor) plays on every step that falls on a quarter-note beat; all other steps cycle through the remaining held notes (or the anchor again if it's the only note). Manual: "emphasis on the first note played, keeping it locked in a 4/4 pattern, good for drums." [INTERPRETATION]

### Direction (OP-1 field addition)
- **up**: H sorted by pitch ascending, list played forward.
- **down**: same list, played backward.
- **up-down**: forward then backward, endpoints not repeated (`C E G E C E G…`).
- **random**: random index each step, seeded (deterministic in tests), no immediate repeat when list size > 1.
- **as-played**: H in press order, played forward.

### Trigger pattern
A sequence of steps, each `x` (trigger) or `-` (dash). Pattern position advances every step and wraps at the pattern length. Pattern restarts whenever the arp restarts.

Preset bank [INTERPRETATION — OP-1's exact preset list isn't documented]:
```
0  x
1  xx-
2  x-
3  xx-x
4  x--
5  x-xx
6  xxxx-
7  x-x-x--
8  x--x--x-
9  xx-x-xx-
10 x---
11 custom (1–16 steps, editable in the UI, saved in plugin state)
```

### Pause / Skip (what dash steps do)
- **pause (‖)**: the dash step takes time and is silent; the arp list position does **not** advance (next trigger plays the note that would have played).
- **skip (→)**: the dash step takes time and is silent; the arp list position **does** advance (that note is skipped).
[INTERPRETATION]

### Hold (latch)
- Off: notes arpeggiate only while physically held.
- On: releasing keys keeps the set playing. Pressing a key after **all** keys were released replaces the latched set with a new chord. Keys pressed while others are still down add to the set.
- Turning hold off drops any latched notes not physically held (with note-offs).

### Swing
50 % = straight. Steps are grouped in pairs aligned to the **musical grid** (host PPQ / free-run grid), not to when the arp started. The second step of each pair is delayed by `((swing − 50) / 50) × stepDuration`. Gate length is unchanged by swing.

### Clock and timing
- **Host playing**: steps lock to the host PPQ grid. Step *k* starts at `k × stepLengthInPPQ` (+ swing).
- **Start quantization**: when the held set goes from empty to non-empty, the arp starts on the next step boundary — **except** if the key arrived within 25 % of a step *after* a boundary, fire immediately (humans play a little late).
- **Host stopped / Standalone**: free-run at `freeBpm`; the grid starts at the first key press, first note fires immediately.
- **Transport stop**: note-offs for everything sounding, then continue in free-run if keys are still held.
- **Host loop / jump** (PPQ discontinuity): note-offs, resync to the new position.
- **Sample-accurate**: every event gets an exact sample offset within the block. Output must be **identical regardless of block size** (1 sample to 4096, including variable sizes).
- At equal timestamps: note-offs before note-ons.
- **Changing the held set mid-arp**: rebuild the list, keep the current position modulo the new length (don't restart). Position resets to 0 only when the held set goes empty → non-empty.

### MIDI handling
- Output note uses the channel and velocity of its source held note.
- Non-note messages (CC, pitch bend, aftertouch, etc.) pass through unchanged, in order.
- Incoming notes are consumed when `enabled`; passed through when disabled (with note-offs for any arp notes sounding at the switch).

### Monitor synth
A deliberately simple built-in synth so the plugin is audible anywhere: 8-voice poly, saw → one-pole or SVF lowpass, AR envelope, stereo out. Driven by the arp's output. `monitorSynth` off = silent audio. It's a test tool, not a product feature — keep it small.

---

## Plugin config
- Product name "ARP-1", company "Richardson Media Solutions", manufacturer code `Rmsl`, plugin code `Arp1`.
- Formats: VST3, AU, Standalone. `COPY_PLUGIN_AFTER_BUILD TRUE`.
- `IS_SYNTH TRUE`, `NEEDS_MIDI_INPUT TRUE`, `NEEDS_MIDI_OUTPUT TRUE`, stereo output.
- Later (Phase 7, optional): a second target built as an AU MIDI FX (`IS_MIDI_EFFECT TRUE`) for Logic.
- Parameters via `AudioProcessorValueTreeState`. Custom pattern stored in the state tree. State must round-trip.

## Engine API (starting point — refine if needed, but keep it host-free)
```cpp
namespace arp {
enum class NoteValue { Quarter, QuarterT, Eighth, EighthT, Sixteenth, SixteenthT, ThirtySecond, ThirtySecondT };
enum class TrigMode  { None, Once, Each, All, Trig };
enum class Direction { Up, Down, UpDown, Random, AsPlayed };
enum class DashMode  { Pause, Skip };

struct Params {
    bool enabled = true;
    NoteValue noteValue = NoteValue::Sixteenth;
    int gateTicks = 12;                 // 1..64, 1 tick = 1/64 quarter note
    TrigMode trigMode = TrigMode::None;
    int type = 0;                       // 0..3
    int patternIndex = 0;               // 0..11, 11 = custom
    std::array<bool, 16> customPattern{};
    int customLength = 16;              // 1..16
    DashMode dashMode = DashMode::Pause;
    bool hold = false;
    float swing = 50.0f;                // 50..75
    Direction direction = Direction::Up;
    double freeBpm = 120.0;
    uint32_t randomSeed = 1;
};

struct Transport { bool hostPlaying; bool ppqValid; double ppqAtBlockStart; double bpm; };
struct InEvent   { int sampleOffset; bool noteOn; int channel, note, velocity; };
struct OutEvent  { int sampleOffset; bool noteOn; int channel, note, velocity; };

class Engine {
public:
    void prepare(double sampleRate, int maxBlockSize);
    void setParams(const Params&);      // called once at block start
    // `in` sorted by sampleOffset. Output sorted by sampleOffset, offs before ons at equal offsets.
    void process(int numSamples, const Transport&, const InEvent* in, int numIn,
                 OutEvent* out, int& numOut, int maxOut);
    void allNotesOff(int sampleOffset, OutEvent* out, int& numOut, int maxOut);
    void reset();
};
}
```

## UI direction (Phase 5)
OP-1-*inspired*, not copied: near-black background (#111), four large rotary encoders in blue (#2F6BDE), green (#2DB34A), white (#EDEDED), orange (#F26B1D). A SHIFT toggle swaps all four encoders to their shift function and relabels them. Top "screen" area: trigger pattern as dots/dashes with the current step highlighted, held notes, current trigger mode + type as text, direction selector. Custom pattern editable by clicking steps. Resizable. No TE logos, fonts, or artwork.
