# console

A reusable **class-A transformer-coupled preamp + stepped EQ channel** in plain C++20. No synth,
no JUCE, no allocations on the audio thread. This is the `additive_` master Console section and the
matrix's *Console* distortion type, but nothing in here knows about either.

## Signal path
```
in -> Input drive -> preamp (input transformer -> class-A stage -> output transformer)
   -> HPF 18 dB/oct (Off/50/80/160/300 Hz)
   -> low shelf (Off/35/60/110/220 Hz, ±16 dB)
   -> mid bell  (Off/360/700/1.6k/3.2k/4.8k/7.2k Hz, ±18 dB, broad Q)
   -> high shelf (12 kHz, ±16 dB)
   -> Output trim (±24 dB) -> out
```
`Input` is gain-compensated: it changes colour (saturation, even harmonics, LF bloom) at constant
small-signal level. `Bypass` is an exact passthrough.

## Drop-in use
1. Copy `modules/console/` into your project and add it: `add_subdirectory(modules/console)` then
   `target_link_libraries(your_target PRIVATE console)`. Or just compile `Console.cpp` and add the
   folder *above* `console/` to your include path.
2. ```cpp
   #include "console/Console.h"
   console::Console strip;
   strip.prepare(sampleRate);            // once, before processing
   console::Params p; p.input = 0.3f; p.lowFreq = 2; p.lowGainDb = 3.0f;
   strip.setParams(p);                   // whenever controls change (cheap)
   strip.process(left, right, numSamples);   // audio thread, in place (right may be nullptr)
   ```
3. Per-sample use: `strip.processSample(channel, x)`; the preamp alone: `console::preampSample()`
   with a `console::PreampState` per channel (works at any rate, including oversampled).

Gains are smoothed and EQ coefficients refreshed every 16 samples (`Console::kControlInterval`);
output is bit-identical regardless of how the block is split.

## Tests
`console_tests` (Catch2) covers the EQ steps (frequency ±5%, gain ±0.5 dB), the HPF slope,
THD rising with Input, even-harmonic character and the bypass null. It links only this module and
the repo's small analysis helpers.
