#!/usr/bin/env bash
# Render the listening pack for a milestone: scripts/render_pack.sh v0.N
# Each pack is a set of short WAVs + analysis JSON under renders/<tag>/. Add cases as milestones land.
set -euo pipefail
cd "$(dirname "$0")/.."
TAG="${1:?usage: render_pack.sh v0.N}"
R="build/bin/additive_render"
OUT="renders/$TAG"
mkdir -p "$OUT"
r() { # name, args...
  local name="$1"; shift
  "$R" --out "$OUT/$name.wav" --json "$OUT/$name.json" "$@" > /dev/null
  echo "  $name"
}
echo "Rendering pack $TAG -> $OUT"
# --- M1: oscillators / mixer / voices ---
for s in 0.00 0.25 0.50 0.75 1.00; do
  r "m1_shape_${s}_C3" --note 48:0:2 --dur 2.5 --param osc1_shape=$s --param env2_velocity=0
done
r m1_shape_sweep_A3 --note 57:0:4 --dur 4.5 --param env2_velocity=0 --sweep osc1_shape:0:1:0.5:3.5
r m1_sub_square_C2  --note 36:0:2 --dur 2.5 --param osc1_level=0.3 --param sub_level=0.6 --param sub_shape=1 --param env2_velocity=0
r m1_noise_pink     --note 60:0:2 --dur 2.5 --param osc1_level=0 --param noise_level=0.5 --param noise_type=1
r m1_poly_chord_saw --note 48:0:2 --note 55:0:2 --note 60:0.5:1.5 --note 64:1:1 --dur 3 --param osc1_shape=0.5 --param osc1_level=0.3
r m1_mono_glide     --note 48:0:1 --note 60:0.5:1 --note 55:1.2:1 --dur 3 --param voice_mode=1 --param glide_time=0.3 --param osc1_shape=0.5
r m1_two_osc_detune --note 48:0:3 --dur 3.5 --param osc1_shape=0.5 --param osc2_on=1 --param osc2_shape=0.5 --param osc2_fine=7 --param osc1_level=0.4 --param osc2_level=0.4
# --- M2: envelopes ---
r m2_env1_drive_depth --note 48:0:2 --dur 2.5 --param osc1_shape=0.5 --param env1_depth=1 --param env1_attack=0.001 --param env1_decay=0.6 --param env1_sustain=0.2 --param env2_velocity=0
r m2_amp_env_slow     --note 48:0:1.5 --dur 4 --param osc1_shape=0.25 --param env2_attack=0.8 --param env2_release=1.5 --param env2_velocity=0
r m2_level_sweep      --note 57:0:2 --dur 2.5 --param env2_velocity=0 --sweep osc1_level:0.05:0.9:0.5:2.0
# --- M3: distortion matrix (types 0-9), oversampling, routings ---
B="--note 45:0:2 --dur 2.5 --param osc1_shape=0.5 --param osc1_level=0.5 --param env2_velocity=0 --param mx1_bypass=0"
for t in 0:tape 1:hardclip 2:tube 5:wavefolder 6:rectifier 7:chebyshev 8:sineshaper 9:crush; do
  idx="${t%%:*}"; name="${t##*:}"
  r "m3_${name}_A2_drive18" $B --param mx1_type=$idx --param mx1_drive=18 --f0 110
done
r m3_tube_bias_sweep    $B --param mx1_type=2 --param mx1_drive=12 --sweep mx1_bias:-0.8:0.8:0.25:2.25 --f0 110
r m3_drive_sweep_tape   $B --param mx1_type=0 --sweep mx1_drive:0:48:0.25:2.25 --f0 110
r m3_series_tube_fold   $B --param mx1_type=2 --param mx1_drive=12 --param mx2_bypass=0 --param mx2_type=5 --param mx2_drive=9 --param mx_routing=0
r m3_parallel_tube_fold $B --param mx1_type=2 --param mx1_drive=12 --param mx2_bypass=0 --param mx2_type=5 --param mx2_drive=9 --param mx_routing=1 --param mx_dry=0.5
r m3_2plus2_balance     $B --param mx1_type=2 --param mx1_drive=12 --param mx3_bypass=0 --param mx3_type=7 --param mx3_drive=24 --param mx_routing=2 --sweep mx_balance:-1:1:0.25:2.25
for os in 0 1 2 3; do
  r "m3_hardclip_os${os}_C6" --note 96:0:1.5 --dur 2 --param osc1_shape=0 --param osc1_level=0.5 --param env2_velocity=0 --param mx1_bypass=0 --param mx1_type=1 --param mx1_drive=12 --param mx_oversample=$os --f0 2093.0
done
r m3_tone_tilt_tape     $B --param mx1_type=0 --param mx1_drive=12 --sweep mx1_tone:-1:1:0.25:2.25 --f0 110
r m3_bypass_null        $B --param mx1_bypass=1
echo "done: $(ls "$OUT"/*.wav | wc -l | tr -d ' ') files"
