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
# --- M4: signature and analog types ---
for t in 3:opamp 4:transformer 10:crossover 11:selfwarp 12:sag 13:console; do
  idx="${t%%:*}"; name="${t##*:}"
  r "m4_${name}_A2_drive12" $B --param mx1_type=$idx --param mx1_drive=12 --f0 110
done
r m4_opamp_slew_C6       --note 96:0:2 --dur 2.5 --param osc1_shape=0 --param osc1_level=0.5 --param env2_velocity=0 --param mx1_bypass=0 --param mx1_type=3 --param mx1_drive=6 --sweep mx1_tone:1:-1:0.25:2.25 --f0 2093.0
r m4_transformer_E1      --note 28:0:2 --dur 2.5 --param osc1_shape=0 --param osc1_level=0.5 --param env2_velocity=0 --param mx1_bypass=0 --param mx1_type=4 --param mx1_drive=12 --f0 41.2
r m4_crossover_tail      --note 45:0:0.5 --dur 3 --param osc1_shape=0 --param osc1_level=0.5 --param env2_velocity=0 --param env2_release=2.0 --param mx1_bypass=0 --param mx1_type=10 --param mx1_drive=12 --param mx1_tone=0.5
r m4_selfwarp_pitch      --note 45:0:1 --note 57:1:1 --note 69:2:1 --dur 3.5 --param osc1_shape=0 --param osc1_level=0.5 --param env2_velocity=0 --param mx1_bypass=0 --param mx1_type=11 --param mx1_drive=24 --param mx1_tone=1
r m4_selfwarp_bias_sweep $B --param mx1_type=11 --param mx1_drive=24 --param mx1_tone=1 --sweep mx1_bias:-1:1:0.25:2.25 --f0 110
r m4_sag_bloom           --note 45:0:1.5 --note 45:1.8:0.5 --dur 3 --param osc1_shape=0.5 --param osc1_level=0.5 --param env2_velocity=0 --param env2_attack=0.001 --param mx1_bypass=0 --param mx1_type=12 --param mx1_drive=18 --param mx1_tone=-0.5
r m4_console_chord       --note 48:0:2 --note 55:0:2 --note 60:0:2 --dur 2.5 --param osc1_shape=0.5 --param osc1_level=0.3 --param mx1_bypass=0 --param mx1_type=13 --param mx1_drive=9
# --- M5: master Console (engaged by default; these isolate it) ---
C="--note 48:0:2 --note 55:0:2 --note 60:0:2 --dur 2.5 --param osc1_shape=0.5 --param osc1_level=0.3 --param env2_velocity=0"
r m5_console_bypass     $C --param con_bypass=1
r m5_console_default    $C
r m5_console_drive_sweep $C --sweep con_input:0:1:0.25:2.25
r m5_console_eq_low_boost $C --param con_low_freq=3 --param con_low_gain=10
r m5_console_eq_mid_cut   $C --param con_mid_freq=4 --param con_mid_gain=-12
r m5_console_eq_high_air  $C --param con_high_gain=8
r m5_console_hpf_160      $C --param con_hpf=3
# --- M6: filters ---
F="--note 45:0:2 --dur 2.5 --param osc1_shape=0.5 --param osc1_level=0.5 --param env2_velocity=0"
r m6_f1_lp_sweep        $F --param f1_res=0.6 --sweep f1_cutoff:150:12000:0.25:2.25
r m6_f1_scream_res      $F --param f1_cutoff=800 --param f1_res=1.05 --param f1_drive=12
r m6_f1_selfosc_track   --note 36:0:0.5 --note 48:0.5:0.5 --note 60:1:0.5 --note 72:1.5:0.5 --dur 2.5 --param osc1_level=0 --param f1_cutoff=261.63 --param f1_res=1.2 --param f1_keytrack=1 --param f1_mode=2 --param env2_velocity=0
r m6_f1_hp_sweep        $F --param f1_mode=1 --param f1_res=0.5 --sweep f1_cutoff:100:8000:0.25:2.25
r m6_f2_notch_sweep     $F --param f2_mode=3 --param f2_res=0.8 --sweep f2_cutoff:200:8000:0.25:2.25
r m6_f2_bp_res          $F --param f2_mode=1 --param f2_cutoff=1200 --param f2_res=1.0 --param f2_drive=12
r m6_married_fifth      $F --param flt_married=1 --param flt_offset=7 --param f1_res=0.9 --param f2_mode=1 --param f2_res=0.9 --param flt_routing=2 --sweep f1_cutoff:100:6000:0.25:2.25
r m6_env3_pluck         --note 45:0:0.3 --note 45:0.6:0.3 --note 45:1.2:0.3 --dur 2 --param osc1_shape=0.5 --param osc1_level=0.5 --param env2_velocity=0 --param f1_cutoff=150 --param f1_res=0.7 --param env3_amount=0.5 --param env3_attack=0.001 --param env3_decay=0.25 --param env3_sustain=0
r m6_keytrack_chord     --note 36:0:2 --note 48:0:2 --note 60:0:2 --note 72:0:2 --dur 2.5 --param osc1_shape=0.5 --param osc1_level=0.3 --param env2_velocity=0 --param f1_cutoff=400 --param f1_res=0.8 --param f1_keytrack=1
echo "done: $(ls "$OUT"/*.wav | wc -l | tr -d ' ') files"
# --- M7: feedback + external in ---
r m7_fb_off          --note 48:0:2 --dur 2.5 --param osc1_shape=0.5 --param mx1_type=1 --param mx1_drive=12 --param mx1_bypass=0 --param env2_velocity=0
r m7_fb_50_postdist  --note 48:0:2 --dur 2.5 --param osc1_shape=0.5 --param mx1_type=1 --param mx1_drive=12 --param mx1_bypass=0 --param env2_velocity=0 --param fb_amount=0.5 --param fb_tap=0
r m7_fb_90_postfilt  --note 48:0:2 --dur 2.5 --param osc1_shape=0.5 --param mx1_type=1 --param mx1_drive=12 --param mx1_bypass=0 --param env2_velocity=0 --param fb_amount=0.9 --param fb_tap=1 --param f1_cutoff=2000 --param f1_res=0.6
r m7_fb_110_runaway  --note 48:0:2 --dur 2.5 --param osc1_shape=0.5 --param env2_velocity=0 --param fb_amount=1.1 --param fb_tap=1
r m7_fb_110_inverted --note 48:0:2 --dur 2.5 --param osc1_shape=0.5 --param env2_velocity=0 --param fb_amount=1.1 --param fb_tap=1 --param fb_invert=1
r m7_fb_tone_sweep   --note 48:0:3 --dur 3.5 --param osc1_shape=0.5 --param env2_velocity=0 --param fb_amount=0.95 --param fb_tap=1 --sweep fb_tone:-1:1:0.5:3
r m7_fb_amount_sweep --note 36:0:3 --dur 3.5 --param osc1_shape=0.5 --param env2_velocity=0 --param fb_tap=1 --sweep fb_amount:0:1.1:0.2:3
r m7_ext_thru_sine   --dur 2 --ext-sine 110:0.5 --param ext_mode=1 --param ext_level=1 --param mx1_type=2 --param mx1_drive=24 --param mx1_bypass=0 --param f1_cutoff=1500 --param f1_res=0.5 --f0 110
r m7_ext_pervoice    --note 60:0.3:1 --dur 2 --ext-sine 110:0.5 --param ext_mode=0 --param ext_level=1 --param osc1_level=0 --param env2_attack=0.2 --param env2_release=0.3 --f0 110
r m7_ext_pervoice_mix --note 48:0.2:1.5 --dur 2.2 --ext-sine 110:0.4 --param ext_mode=0 --param ext_level=0.7 --param osc1_shape=0.5 --param osc1_level=0.5 --param fb_amount=0.6 --param fb_tap=1
# --- M8: modulation ---
M8="--param osc1_shape=0.5 --param env2_velocity=0 --param f1_cutoff=600 --param f1_res=0.5"
r m8_lfo_sine_cutoff_2hz   --note 48:0:3 --dur 3.5 $M8 --param lfo1_rate=2 --param mod1_src=4 --param mod1_dst=130 --param mod1_amount=0.4
r m8_lfo_square_level      --note 48:0:3 --dur 3.5 $M8 --param lfo1_shape=4 --param lfo1_rate=4 --param mod1_src=4 --param mod1_dst=11 --param mod1_amount=-0.5
r m8_lfo_sync_quarter_120  --note 48:0:4 --dur 4.5 $M8 --bpm 120 --param lfo1_sync=1 --param lfo1_div=10 --param mod1_src=4 --param mod1_dst=130 --param mod1_amount=0.4
r m8_lfo_sh_random_cutoff  --note 48:0:4 --dur 4.5 $M8 --param lfo1_shape=5 --param lfo1_rate=6 --param mod1_src=4 --param mod1_dst=130 --param mod1_amount=0.4
r m8_lfo_smooth_random     --note 48:0:4 --dur 4.5 $M8 --param lfo1_shape=6 --param lfo1_rate=1.5 --param mod1_src=4 --param mod1_dst=130 --param mod1_amount=0.4
r m8_lfo_fade_in           --note 48:0:4 --dur 4.5 $M8 --param lfo1_rate=5 --param lfo1_fade=2.5 --param mod1_src=4 --param mod1_dst=130 --param mod1_amount=0.4
r m8_poly_retrig_chord     --note 48:0:3 --note 55:0.5:2.5 --note 60:1:2 --dur 3.5 $M8 --param lfo1_rate=1 --param lfo1_poly=1 --param lfo1_retrig=1 --param lfo1_phase=90 --param mod1_src=4 --param mod1_dst=130 --param mod1_amount=0.4
r m8_velocity_to_drive     --note 48:0:0.8:0.2 --note 48:1:0.8:0.6 --note 48:2:0.8:1.0 --dur 3.2 --param osc1_shape=0.5 --param env2_velocity=0 --param mx1_type=1 --param mx1_bypass=0 --param mod1_src=7 --param mod1_dst=75 --param mod1_amount=0.8
r m8_env4_to_shape         --note 48:0:3 --dur 3.5 --param osc1_shape=0 --param env2_velocity=0 --param env4_attack=1.5 --param env4_decay=1 --param env4_sustain=0.2 --param mod1_src=1 --param mod1_dst=7 --param mod1_amount=0.75
r m8_macro_via_wheel       --note 48:0:3 --dur 3.5 $M8 --param macro1=1 --param mod1_src=14 --param mod1_dst=130 --param mod1_amount=0.5 --param mod1_via=10 --sweep macro2:0:1:0.5:3 --param mod2_src=15 --param mod2_dst=130 --param mod2_amount=0
# --- M9: master chain ---
CH="--note 48:0:2 --note 52:0:2 --note 55:0:2 --dur 2.5 --param osc1_shape=0.5 --param env2_velocity=0"
r m9_chord_dry            $CH
for t in 0 1 2 3 4 5; do r m9_chord_drive_type$t $CH --param cd_bypass=0 --param cd_type=$t --param cd_drive=24; done
r m9_chord_drive_sweep    --note 48:0:4 --note 52:0:4 --note 55:0:4 --dur 4.5 --param osc1_shape=0.5 --param env2_velocity=0 --param cd_bypass=0 --param cd_type=1 --sweep cd_drive:0:48:0.5:4
r m9_squash_pre_deep      $CH --param sq_depth=1 --param sq_up=1 --param sq_down=1 --param sq_time=0.3 --param sq_position=0
r m9_squash_post_deep     $CH --param sq_depth=1 --param sq_up=1 --param sq_down=1 --param sq_time=0.3 --param sq_position=1
r m9_squash_tilt_bands    $CH --param sq_depth=0.5 --param sq_gain_lo=6 --param sq_gain_hi=-6
r m9_limiter_hot_plus24   $CH --param output_gain=24 --param cd_bypass=0 --param cd_type=4 --param cd_drive=36
r m9_console_last_eq      --note 36:0:2 --dur 2.5 --param osc1_shape=0 --param env2_velocity=0 --param cd_bypass=0 --param cd_type=4 --param cd_drive=36 --param con_high_gain=16 --param output_gain=-12
# --- M10: FX ---
FX="--param osc1_shape=0.5 --param env2_velocity=0"
r m10_chorus_I        --note 48:0:2 --note 55:0:2 --dur 3 $FX --param ch_bypass=0 --param ch_mix=1
r m10_chorus_II       --note 48:0:2 --note 55:0:2 --dur 3 $FX --param ch_bypass=0 --param ch_mix=1 --param ch_mode=1
r m10_chorus_I_II     --note 48:0:2 --note 55:0:2 --dur 3 $FX --param ch_bypass=0 --param ch_mix=1 --param ch_mode=2
r m10_delay_bbd_375   --note 60:0:0.3 --dur 4 $FX --param dl_bypass=0 --param dl_mix=0.6 --param dl_feedback=0.6
r m10_delay_tape_pp   --note 60:0:0.3 --dur 4 $FX --param dl_bypass=0 --param dl_mode=1 --param dl_wow=0.6 --param dl_pingpong=1 --param dl_mix=0.6 --param dl_feedback=0.7
r m10_delay_sync_120  --note 60:0:0.2 --note 64:1:0.2 --dur 4 $FX --bpm 120 --param dl_bypass=0 --param dl_sync=1 --param dl_div=7 --param dl_mix=0.6 --param dl_feedback=0.5
r m10_delay_fb_110    --note 60:0:0.2 --dur 6 $FX --param dl_bypass=0 --param dl_time=200 --param dl_feedback=1.1 --param dl_mix=0.5
r m10_plate_2s        --note 60:0:0.3 --dur 4 $FX --param rv_bypass=0 --param rv_mix=0.5 --param rv_decay=2
r m10_plate_8s_dark   --note 48:0:0.3 --dur 9 $FX --param rv_bypass=0 --param rv_mix=0.6 --param rv_decay=8 --param rv_damping=0.8 --param rv_size=0.8
r m10_spring_boing    --note 60:0:0.1 --dur 3 $FX --param rv_bypass=0 --param rv_mode=1 --param rv_mix=0.7 --param rv_decay=1.5 --param rv_drip=1 --param rv_tension=0.3
r m10_everything_on   --note 48:0:1 --note 55:0.5:1 --dur 5 $FX --param ch_bypass=0 --param dl_bypass=0 --param dl_mix=0.4 --param rv_bypass=0 --param rv_mix=0.3
# --- M13: every factory preset (C3 held 2 s, then a C-major chord), loaded from presets/factory/*.json ---
for f in presets/factory/*.json; do
  n="$(basename "$f" .json)"
  r "m13_${n}_C3"    --preset "$f" --note 48:0:2 --dur 3.5
  r "m13_${n}_chord" --preset "$f" --note 48:0:2 --note 52:0:2 --note 55:0:2 --dur 3.5
done
