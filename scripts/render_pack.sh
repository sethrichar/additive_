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
echo "done: $(ls "$OUT"/*.wav | wc -l | tr -d ' ') files"
