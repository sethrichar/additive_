#pragma once
// Framework-independent MIDI event representation handed to the Synth each block.
#include <cstdint>

namespace additive::dsp {

enum class MidiType : uint8_t
{
    NoteOn, NoteOff, PitchBend, ModWheel, ChannelPressure, PolyPressure, AllNotesOff, Controller
};

struct MidiEvent
{
    int      sampleOffset = 0;        // position within the current block
    MidiType type         = MidiType::NoteOn;
    uint8_t  channel      = 1;        // 1..16
    uint8_t  note         = 60;       // note number (NoteOn/Off/PolyPressure)
    uint8_t  controller   = 0;        // CC number for Controller
    float    value        = 0.0f;     // velocity 0..1, pitch bend -1..1, pressure/CC 0..1
};

struct Transport
{
    bool   playing = false;
    double bpm     = 120.0;
    double ppq     = 0.0;             // quarter-note position at block start
    bool   ppqValid = false;
};

} // namespace additive::dsp
