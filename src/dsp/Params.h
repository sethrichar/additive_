#pragma once
// Single source of truth for every parameter (SPEC §4–§14).
// The X-macro generates the enum (P::xxx) and the definition table used by both
// the pure engine (indexing ParamValues) and the JUCE layer (building APVTS).
//
// IDs become PERMANENT once v0.2 is tagged. Add new parameters at the END of the list.
#include <array>
#include <cstddef>
#include <cstdint>

namespace additive::dsp {

enum class PKind : uint8_t { Float, Int, Bool, Choice };

struct ParamDef
{
    const char* id;        // permanent string ID
    const char* name;      // UI name (generic, no brand names)
    PKind kind;
    float min, max, def;
    float skew;            // NormalisableRange skew (1 = linear); for Float only
    const char* unit;      // "dB", "Hz", "s", "%", "st", "ct", "" 
    const char* choices;   // '|' separated for Choice, else nullptr
    bool modulatable;      // may be a mod-matrix destination
};

// clang-format off
#define ADDITIVE_ENV_PARAMS(X, p, label, defA, defD, defS, defR, defVel) \
  X(p##_attack,   label " Attack",   Float, 0.0005f, 20.0f, defA,  0.25f, "s",  nullptr, true)  \
  X(p##_decay,    label " Decay",    Float, 0.0005f, 20.0f, defD,  0.25f, "s",  nullptr, true)  \
  X(p##_sustain,  label " Sustain",  Float, 0.0f,    1.0f,  defS,  1.0f,  "",   nullptr, true)  \
  X(p##_release,  label " Release",  Float, 0.0005f, 20.0f, defR,  0.25f, "s",  nullptr, true)  \
  X(p##_curve,    label " Curve",    Float, 0.0f,    1.0f,  0.5f,  1.0f,  "",   nullptr, false) \
  X(p##_velocity, label " Velocity", Float, 0.0f,    1.0f,  defVel,1.0f,  "",   nullptr, false)

#define ADDITIVE_SLOT_PARAMS(X, p, label) \
  X(p##_type,   label " Type",   Choice, 0, 13, 0, 1, "", ADDITIVE_DIST_TYPES, false) \
  X(p##_drive,  label " Drive",  Float, 0.0f, 48.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(p##_bias,   label " Bias",   Float, -1.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(p##_tone,   label " Tone",   Float, -1.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(p##_mix,    label " Mix",    Float, 0.0f, 1.0f, 1.0f, 1.0f, "", nullptr, true) \
  X(p##_output, label " Output", Float, -24.0f, 12.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(p##_bypass, label " Bypass", Bool, 0, 1, 1, 1, "", nullptr, false) \
  X(p##_h2, label " H2", Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(p##_h3, label " H3", Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(p##_h4, label " H4", Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(p##_h5, label " H5", Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(p##_h6, label " H6", Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(p##_h7, label " H7", Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(p##_h8, label " H8", Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true)

#define ADDITIVE_LFO_PARAMS(X, p, label) \
  X(p##_shape,   label " Shape",   Choice, 0, 6, 0, 1, "", "Sine|Triangle|Saw Up|Saw Down|Square|Sample & Hold|Smooth Random", false) \
  X(p##_rate,    label " Rate",    Float, 0.01f, 50.0f, 1.0f, 0.3f, "Hz", nullptr, true) \
  X(p##_sync,    label " Sync",    Bool, 0, 1, 0, 1, "", nullptr, false) \
  X(p##_div,     label " Division", Choice, 0, 23, 12, 1, "", ADDITIVE_SYNC_DIVS, false) \
  X(p##_poly,    label " Poly",    Bool, 0, 1, 0, 1, "", nullptr, false) \
  X(p##_retrig,  label " Retrigger", Bool, 0, 1, 0, 1, "", nullptr, false) \
  X(p##_phase,   label " Start Phase", Float, 0.0f, 360.0f, 0.0f, 1.0f, "deg", nullptr, false) \
  X(p##_fade,    label " Fade In", Float, 0.0f, 10.0f, 0.0f, 0.5f, "s", nullptr, false) \
  X(p##_bipolar, label " Bipolar", Bool, 0, 1, 1, 1, "", nullptr, false)

#define ADDITIVE_MOD_PARAMS(X, p, label) \
  X(p##_src,    label " Source",      Choice, 0, 17, 0, 1, "", ADDITIVE_MOD_SOURCES, false) \
  X(p##_dst,    label " Destination", Int, 0, 1023, 0, 1, "", nullptr, false) \
  X(p##_amount, label " Amount",      Float, -1.0f, 1.0f, 0.0f, 1.0f, "", nullptr, false) \
  X(p##_via,    label " Via",         Choice, 0, 17, 0, 1, "", ADDITIVE_MOD_SOURCES, false)

#define ADDITIVE_DIST_TYPES "Tape|Hard Clip|Tube|Op-Amp|Transformer|Wavefolder|Rectifier|Chebyshev|Sine Shaper|Crush|Crossover|Self-Warp|Sag|Console"
#define ADDITIVE_CHORD_TYPES "Tape|Tube|Op-Amp|Transformer|Hard Clip|Console"
#define ADDITIVE_SYNC_DIVS "1/64|1/64T|1/32|1/32T|1/16|1/16T|1/16D|1/8|1/8T|1/8D|1/4|1/4T|1/4D|1/2|1/2T|1/2D|1 bar|1 barT|1 barD|2 bars|3 bars|4 bars|6 bars|8 bars"
#define ADDITIVE_MOD_SOURCES "None|ENV4|ENV5|ENV6|LFO1|LFO2|LFO3|Velocity|Key|Random|Mod Wheel|Pitch Bend|Aftertouch|Poly Aftertouch|Macro 1|Macro 2|Macro 3|Macro 4"

#define ADDITIVE_PARAMS(X) \
  /* --- voice (§4) --- */ \
  X(voice_mode,     "Voice Mode",     Choice, 0, 2, 0, 1, "", "Poly|Mono|Legato", false) \
  X(glide_time,     "Glide Time",     Float, 0.0f, 5.0f, 0.0f, 0.4f, "s", nullptr, true) \
  X(glide_mode,     "Glide Mode",     Choice, 0, 1, 0, 1, "", "Always|Legato Only", false) \
  X(bend_range,     "Bend Range",     Int, 0, 24, 2, 1, "st", nullptr, false) \
  X(transpose,      "Transpose",      Int, -24, 24, 0, 1, "st", nullptr, false) \
  X(mono_retrigger, "Mono Retrigger", Bool, 0, 1, 1, 1, "", nullptr, false) \
  /* --- oscillators (§5) --- */ \
  X(osc1_on,     "Osc 1 On",     Bool, 0, 1, 1, 1, "", nullptr, false) \
  X(osc1_shape,  "Osc 1 Shape",  Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(osc1_coarse, "Osc 1 Coarse", Int, -48, 48, 0, 1, "st", nullptr, true) \
  X(osc1_fine,   "Osc 1 Fine",   Float, -100.0f, 100.0f, 0.0f, 1.0f, "ct", nullptr, true) \
  X(osc1_reset,  "Osc 1 Phase Reset", Bool, 0, 1, 0, 1, "", nullptr, false) \
  X(osc1_level,  "Osc 1 Level",  Float, 0.0f, 1.0f, 0.8f, 1.0f, "", nullptr, true) \
  X(osc2_on,     "Osc 2 On",     Bool, 0, 1, 0, 1, "", nullptr, false) \
  X(osc2_shape,  "Osc 2 Shape",  Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(osc2_coarse, "Osc 2 Coarse", Int, -48, 48, 0, 1, "st", nullptr, true) \
  X(osc2_fine,   "Osc 2 Fine",   Float, -100.0f, 100.0f, 0.0f, 1.0f, "ct", nullptr, true) \
  X(osc2_reset,  "Osc 2 Phase Reset", Bool, 0, 1, 0, 1, "", nullptr, false) \
  X(osc2_level,  "Osc 2 Level",  Float, 0.0f, 1.0f, 0.8f, 1.0f, "", nullptr, true) \
  X(sub_octave,  "Sub Octave",   Choice, 0, 1, 0, 1, "", "-1|-2", false) \
  X(sub_shape,   "Sub Shape",    Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(sub_level,   "Sub Level",    Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(noise_type,  "Noise Type",   Choice, 0, 1, 0, 1, "", "White|Pink", false) \
  X(noise_level, "Noise Level",  Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(ext_mode,    "Ext In Mode",  Choice, 0, 1, 0, 1, "", "Per-Voice|Thru", false) \
  X(ext_level,   "Ext In Level", Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  /* --- feedback (§6.3) --- */ \
  X(fb_amount, "Feedback Amount",   Float, 0.0f, 1.1f, 0.0f, 1.0f, "", nullptr, true) \
  X(fb_tap,    "Feedback Tap",      Choice, 0, 1, 0, 1, "", "Post-Distortion|Post-Filter", false) \
  X(fb_tone,   "Feedback Tone",     Float, -1.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(fb_invert, "Feedback Invert",   Bool, 0, 1, 0, 1, "", nullptr, false) \
  /* --- envelopes (§8) --- */ \
  ADDITIVE_ENV_PARAMS(X, env1, "Drive Env", 0.001f, 0.3f, 1.0f, 0.1f, 0.0f) \
  X(env1_depth, "Drive Env Depth", Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  ADDITIVE_ENV_PARAMS(X, env2, "Amp Env", 0.002f, 0.3f, 1.0f, 0.1f, 0.5f) \
  ADDITIVE_ENV_PARAMS(X, env3, "Filter Env", 0.001f, 0.3f, 0.0f, 0.1f, 0.0f) \
  X(env3_amount, "Filter Env Amount", Float, -1.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  ADDITIVE_ENV_PARAMS(X, env4, "Env 4", 0.001f, 0.3f, 1.0f, 0.1f, 0.0f) \
  ADDITIVE_ENV_PARAMS(X, env5, "Env 5", 0.001f, 0.3f, 1.0f, 0.1f, 0.0f) \
  ADDITIVE_ENV_PARAMS(X, env6, "Env 6", 0.001f, 0.3f, 1.0f, 0.1f, 0.0f) \
  /* --- distortion matrix (§7) --- */ \
  X(mx_routing,    "Matrix Routing",   Choice, 0, 2, 0, 1, "", "Series|Parallel|2+2", false) \
  X(mx_in_trim,    "Matrix Input",     Float, -24.0f, 24.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(mx_out_trim,   "Matrix Output",    Float, -24.0f, 24.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(mx_oversample, "Oversampling",     Choice, 0, 3, 2, 1, "", "1x|2x|4x|8x", false) \
  X(mx_autogain,   "Auto-Gain",        Bool, 0, 1, 1, 1, "", nullptr, false) \
  X(mx_dry,        "Matrix Dry",       Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(mx_balance,    "Matrix Balance",   Float, -1.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  ADDITIVE_SLOT_PARAMS(X, mx1, "Slot 1") \
  ADDITIVE_SLOT_PARAMS(X, mx2, "Slot 2") \
  ADDITIVE_SLOT_PARAMS(X, mx3, "Slot 3") \
  ADDITIVE_SLOT_PARAMS(X, mx4, "Slot 4") \
  /* --- filters (§9) --- */ \
  X(f1_cutoff,   "Filter 1 Cutoff",    Float, 20.0f, 20000.0f, 20000.0f, 0.2f, "Hz", nullptr, true) \
  X(f1_res,      "Filter 1 Resonance", Float, 0.0f, 1.2f, 0.0f, 1.0f, "", nullptr, true) \
  X(f1_drive,    "Filter 1 Drive",     Float, 0.0f, 24.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(f1_mode,     "Filter 1 Mode",      Choice, 0, 2, 0, 1, "", "LP|HP|BP", false) \
  X(f1_keytrack, "Filter 1 Key Track", Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(f2_cutoff,   "Filter 2 Cutoff",    Float, 20.0f, 20000.0f, 20.0f, 0.2f, "Hz", nullptr, true) \
  X(f2_res,      "Filter 2 Resonance", Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(f2_drive,    "Filter 2 Drive",     Float, 0.0f, 24.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(f2_mode,     "Filter 2 Mode",      Choice, 0, 3, 0, 1, "", "HP|BP|LP|Notch", false) \
  X(f2_keytrack, "Filter 2 Key Track", Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(flt_routing, "Filter Routing",     Choice, 0, 2, 0, 1, "", "F1 > F2|F2 > F1|Parallel", false) \
  X(flt_balance, "Filter Balance",     Float, -1.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(flt_married, "Married",            Bool, 0, 1, 0, 1, "", nullptr, false) \
  X(flt_offset,  "Filter 2 Offset",    Float, -48.0f, 48.0f, 0.0f, 1.0f, "st", nullptr, true) \
  /* --- chord drive (§10) --- */ \
  X(cd_type,   "Chord Drive Type",   Choice, 0, 5, 0, 1, "", ADDITIVE_CHORD_TYPES, false) \
  X(cd_drive,  "Chord Drive",        Float, 0.0f, 48.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(cd_tone,   "Chord Drive Tone",   Float, -1.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(cd_mix,    "Chord Drive Mix",    Float, 0.0f, 1.0f, 1.0f, 1.0f, "", nullptr, true) \
  X(cd_output, "Chord Drive Output", Float, -24.0f, 12.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(cd_bypass, "Chord Drive Bypass", Bool, 0, 1, 1, 1, "", nullptr, false) \
  /* --- FX (§11) --- */ \
  X(ch_bypass, "Chorus Bypass", Bool, 0, 1, 1, 1, "", nullptr, false) \
  X(ch_mix,    "Chorus Mix",    Float, 0.0f, 1.0f, 0.5f, 1.0f, "", nullptr, true) \
  X(ch_mode,   "Chorus Mode",   Choice, 0, 2, 0, 1, "", "I|II|I+II", false) \
  X(ch_hiss,   "Chorus Hiss",   Bool, 0, 1, 0, 1, "", nullptr, false) \
  X(dl_bypass,   "Delay Bypass",     Bool, 0, 1, 1, 1, "", nullptr, false) \
  X(dl_mix,      "Delay Mix",        Float, 0.0f, 1.0f, 0.3f, 1.0f, "", nullptr, true) \
  X(dl_mode,     "Delay Mode",       Choice, 0, 1, 0, 1, "", "BBD|Tape", false) \
  X(dl_time,     "Delay Time",       Float, 1.0f, 2000.0f, 375.0f, 0.3f, "ms", nullptr, true) \
  X(dl_sync,     "Delay Sync",       Bool, 0, 1, 0, 1, "", nullptr, false) \
  X(dl_div,      "Delay Division",   Choice, 0, 23, 7, 1, "", ADDITIVE_SYNC_DIVS, false) \
  X(dl_feedback, "Delay Feedback",   Float, 0.0f, 1.1f, 0.4f, 1.0f, "", nullptr, true) \
  X(dl_tone,     "Delay Tone",       Float, -1.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(dl_wow,      "Delay Wow/Flutter", Float, 0.0f, 1.0f, 0.2f, 1.0f, "", nullptr, true) \
  X(dl_pingpong, "Delay Ping-Pong",  Bool, 0, 1, 0, 1, "", nullptr, false) \
  X(rv_bypass,   "Reverb Bypass",    Bool, 0, 1, 1, 1, "", nullptr, false) \
  X(rv_mix,      "Reverb Mix",       Float, 0.0f, 1.0f, 0.3f, 1.0f, "", nullptr, true) \
  X(rv_mode,     "Reverb Mode",      Choice, 0, 1, 0, 1, "", "Plate|Spring", false) \
  X(rv_size,     "Reverb Size",      Float, 0.0f, 1.0f, 0.5f, 1.0f, "", nullptr, true) \
  X(rv_decay,    "Reverb Decay",     Float, 0.2f, 20.0f, 2.0f, 0.4f, "s", nullptr, true) \
  X(rv_predelay, "Reverb Pre-Delay", Float, 0.0f, 250.0f, 10.0f, 1.0f, "ms", nullptr, true) \
  X(rv_damping,  "Reverb Damping",   Float, 0.0f, 1.0f, 0.5f, 1.0f, "", nullptr, true) \
  X(rv_tension,  "Spring Tension",   Float, 0.0f, 1.0f, 0.5f, 1.0f, "", nullptr, true) \
  X(rv_drip,     "Spring Drip",      Float, 0.0f, 1.0f, 0.5f, 1.0f, "", nullptr, true) \
  /* --- master (§12) --- */ \
  X(sq_low_x,    "Squash Low Crossover",  Float, 40.0f, 400.0f, 90.0f, 0.5f, "Hz", nullptr, false) \
  X(sq_high_x,   "Squash High Crossover", Float, 1000.0f, 8000.0f, 2500.0f, 0.5f, "Hz", nullptr, false) \
  X(sq_depth,    "Squash Depth",     Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, true) \
  X(sq_time,     "Squash Time",      Float, 0.0f, 1.0f, 0.5f, 1.0f, "", nullptr, true) \
  X(sq_up,       "Squash Upward",    Float, 0.0f, 1.0f, 0.5f, 1.0f, "", nullptr, true) \
  X(sq_down,     "Squash Downward",  Float, 0.0f, 1.0f, 0.5f, 1.0f, "", nullptr, true) \
  X(sq_gain_lo,  "Squash Low Gain",  Float, -12.0f, 12.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(sq_gain_mid, "Squash Mid Gain",  Float, -12.0f, 12.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(sq_gain_hi,  "Squash High Gain", Float, -12.0f, 12.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(sq_in,       "Squash Input",     Float, -12.0f, 12.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(sq_out,      "Squash Output",    Float, -12.0f, 12.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(sq_position, "Squash Position",  Choice, 0, 1, 0, 1, "", "Pre-FX|Post-FX", false) \
  X(width,       "Width",            Float, 0.0f, 2.0f, 1.0f, 1.0f, "", nullptr, true) \
  X(output_gain, "Output Gain",      Float, -24.0f, 24.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  /* --- console (§12.4) --- */ \
  X(con_input,     "Console Input",      Float, 0.0f, 1.0f, 0.1f, 1.0f, "", nullptr, true) \
  X(con_hpf,       "Console High-Pass",  Choice, 0, 4, 0, 1, "", "Off|50|80|160|300", false) \
  X(con_low_freq,  "Console Low Freq",   Choice, 0, 4, 0, 1, "", "Off|35|60|110|220", false) \
  X(con_low_gain,  "Console Low Gain",   Float, -16.0f, 16.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(con_mid_freq,  "Console Mid Freq",   Choice, 0, 6, 0, 1, "", "Off|360|700|1.6k|3.2k|4.8k|7.2k", false) \
  X(con_mid_gain,  "Console Mid Gain",   Float, -18.0f, 18.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(con_high_gain, "Console High Gain",  Float, -16.0f, 16.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(con_output,    "Console Output",     Float, -24.0f, 24.0f, 0.0f, 1.0f, "dB", nullptr, true) \
  X(con_bypass,    "Console Bypass",     Bool, 0, 1, 0, 1, "", nullptr, false) \
  /* --- modulation (§14) --- */ \
  ADDITIVE_LFO_PARAMS(X, lfo1, "LFO 1") \
  ADDITIVE_LFO_PARAMS(X, lfo2, "LFO 2") \
  ADDITIVE_LFO_PARAMS(X, lfo3, "LFO 3") \
  ADDITIVE_MOD_PARAMS(X, mod1,  "Mod 1")  ADDITIVE_MOD_PARAMS(X, mod2,  "Mod 2") \
  ADDITIVE_MOD_PARAMS(X, mod3,  "Mod 3")  ADDITIVE_MOD_PARAMS(X, mod4,  "Mod 4") \
  ADDITIVE_MOD_PARAMS(X, mod5,  "Mod 5")  ADDITIVE_MOD_PARAMS(X, mod6,  "Mod 6") \
  ADDITIVE_MOD_PARAMS(X, mod7,  "Mod 7")  ADDITIVE_MOD_PARAMS(X, mod8,  "Mod 8") \
  ADDITIVE_MOD_PARAMS(X, mod9,  "Mod 9")  ADDITIVE_MOD_PARAMS(X, mod10, "Mod 10") \
  ADDITIVE_MOD_PARAMS(X, mod11, "Mod 11") ADDITIVE_MOD_PARAMS(X, mod12, "Mod 12") \
  ADDITIVE_MOD_PARAMS(X, mod13, "Mod 13") ADDITIVE_MOD_PARAMS(X, mod14, "Mod 14") \
  ADDITIVE_MOD_PARAMS(X, mod15, "Mod 15") ADDITIVE_MOD_PARAMS(X, mod16, "Mod 16") \
  X(macro1, "Macro 1", Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, false) \
  X(macro2, "Macro 2", Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, false) \
  X(macro3, "Macro 3", Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, false) \
  X(macro4, "Macro 4", Float, 0.0f, 1.0f, 0.0f, 1.0f, "", nullptr, false)
// clang-format on

enum class P : uint16_t
{
#define ADDITIVE_X_ENUM(id, ...) id,
    ADDITIVE_PARAMS(ADDITIVE_X_ENUM)
#undef ADDITIVE_X_ENUM
    count
};

inline constexpr size_t kNumParams = size_t(P::count);

inline constexpr std::array<ParamDef, kNumParams> kParamDefs = { {
#define ADDITIVE_X_DEF(id, name, kind, mn, mx, df, skew, unit, choices, mod) \
    ParamDef{ #id, name, PKind::kind, float(mn), float(mx), float(df), float(skew), unit, choices, mod },
    ADDITIVE_PARAMS(ADDITIVE_X_DEF)
#undef ADDITIVE_X_DEF
} };

inline constexpr const ParamDef& def(P p) noexcept { return kParamDefs[size_t(p)]; }

// Plain value array the JUCE layer fills once per block (real values, not normalised).
using ParamValues = std::array<float, kNumParams>;

inline ParamValues defaultParams() noexcept
{
    ParamValues v{};
    for (size_t i = 0; i < kNumParams; ++i) v[i] = kParamDefs[i].def;
    return v;
}

// Convenience accessors.
inline float  pf(const ParamValues& v, P p) noexcept { return v[size_t(p)]; }
inline int    pi(const ParamValues& v, P p) noexcept { return int(v[size_t(p)] + (v[size_t(p)] >= 0 ? 0.5f : -0.5f)); }
inline bool   pb(const ParamValues& v, P p) noexcept { return v[size_t(p)] >= 0.5f; }

// Index of the n-th parameter of a repeated group, e.g. slotParam(2, P::mx1_drive) -> P::mx3_drive.
inline P offsetParam(P base, int index, int stride) noexcept { return P(uint16_t(base) + uint16_t(index * stride)); }

inline constexpr int kSlotStride = 14;   // params per matrix slot
inline constexpr int kEnvStride  = 6;    // A D S R curve velocity (depth/amount are separate)
inline constexpr int kLfoStride  = 9;
inline constexpr int kModStride  = 4;

} // namespace additive::dsp
