# claude-bake

Workstream: GTA host plugin aborts with "class X has no baked clip" (swing_anim_graph.cpp `current()`): AimModeIdle
a75c7bf0 (slingshot aim) and Combo_Air_1 a8703c07 (air melee windup), found on the claude-sbs side-by-side runs
(docs/log/claude-sbs.md). Scratch data/scratch/claude-bake.

## 2026-10-05 baked

Why they were missing:
- Both classes live in `spiderman_combat.animset`; `assets/extract_anims.py` exported only the traversal and base
  animsets' clips (no `aimmode_idle_*`, `aggro_idle_aim_rapidfire_*`, `aggro_melee_combo_air_1_v2` npz).
- AimModeIdle's hex constant (port/state/aim_mode_idle.cpp) arrived after the last bake (Oct 3 16:44), so
  `ported_classes` had never seen it.
- Combo_Air_1 is not a constant anywhere: HeroStateMeleeAir's entry class is a word of the air tuning snapshot
  (data/gta/tuning/high_swings.tsair15, `AirTuning::meleeAir` jump data, entered by `AirDriver::enterWindup`).

Changes:
- `assets/extract_anims.py`: EXTRA_ANIMSETS for peter adds spiderman_combat, miles_spiderman_combat (Peter's actor
  stack lists it), spiderman_swim, spiderman_vehicle; takes an optional hero argument; a clip whose codec feature
  msm2lib.animclip does not port (frame remap table / second pass) is listed and skipped instead of aborting the
  export (2 such clips, vehicle_car_crash_fos_idle_low and kickdoorcrash_hi_mash, in no baked class).
- `anim/bake_classes.py`: `TUNING` source, every layer-0 playable class whose crc32 is a 4-aligned word of a
  data/gta/tuning/* snapshot (`tuned_classes`), baked like every other class (same retarget, same grid rules,
  `trevorswing@class`).

Result (794 classes, 3303 clips, was 768 classes): 26 new classes, all in `trevorswing@class` with phase / X / Lean /
fall mode columns as the bake derives them.
- From the tuning snapshots: Combo_Air_1, Fastfall_to_Fastfall_Trick_Mode (trick config's fast-fall pose entry),
  SwingKick, Wingsuit_Intro_FromLeft.
- From constants in port/ and msm2host added since Oct 3: AimModeIdle, Aggro_Crouch_ToAggroStand,
  Aggro_Crouch_ToStand, AimMode_ToStand, Alerted_Idle, Dodge_Air, Dodge_FromWall_Land, Dodge_Train,
  Dual_Aim_Beam_Outro, Dual_Aim_Full, Dual_Aim_Perch_Outro, Fall_Land_ToWater, Float_Idle_ToWallRun, React_Knockdown,
  Stand_ToAggro, Stand_ToAggroCrouch, Stand_ToAimMode, Vehicle_Car_knockedOff_Fail, WallPerch_Idle, Water_Jump,
  Water_Sling, WebSling.
- AimModeIdle: one clip, `aimmodeidle` (157 frames): Aim_Horizontal / Aim_Vertical are not grid variables of the bake
  (no X_GRID entry, as in the zip classes that bind them), so it plays the centre rapid-fire aim pose with
  Aim_Horizontal 0.5, Aim_Vertical 0.5. Combo_Air_1: one clip `combo_air_1` (40 frames).

Not baked (reachable by ported code, no clip in the engine either): Dodge_Jump / Dodge_Jump_Land (clip groups keyed by
the kDirection tag), Trick_Fail_Fall / Trick_Fail_Ground (groups keyed by kAirTrickDirection; the air trick's landing
request names them as defaults, port/abilities/air_tricks.cpp:342). `bake_classes.py` excludes them since their clip
nodes have missing lookup keys; baking them needs the plugin to set and re-resolve those tags (as for kFallMode).
Layer 1/2 classes the tuning names (Air_Lean, Air_HeadAim) are not layer 0 and not played as clips.

Regenerate (outputs under data/ are gitignored: data/anim/ycd/trevorswing@class.ycd, data/anim/graph/peter_clips.tsv,
data/engine/cache/clips.tsc; the plugin build's dlc rpf picks the ycd up at boot via gta/harness/boot.py):
```
data/venv/bin/python assets/extract_anims.py peter     # ~10 min, 6193 clips
data/venv/bin/python anim/bake_classes.py              # ~8 min, rewrites the ycd, peter_clips.tsv, clips.tsc
```

Test: `aim_host` now also checks `anim.current()` on AimModeIdle (a75c7bf0) and a new `melee_air` scenario (X held in
a fall: `fall@0 melee_air@7; class a8703c07`, current() on the baked clip). With the pre-bake peter_clips.tsv aim_host
aborts with `class a75c7bf0 has no baked clip`.
```
aim_slingshot: fall@0 jump_land_idle@51 aim_mode_idle@56 slingshot@72; AimModeIdle class a75c7bf0
aim_release: fall@0 jump_land_idle@51 aim_mode_idle@56 idle@87; AimModeIdle class a75c7bf0
melee_air: fall@0 melee_air@7; class a8703c07
```

Regressions (worktree build on main 8180b8b64 + these changes), PASS: padscript_host, camera_seed_oracle, air_host,
airdive_host, overledge_host, airtrick_host, surface_host, mover_host, beam_host, run_host, melee_land_host, ground_host,
dodge_binding, aim_host, perch_takeoff_host, groundexit_world, groundexit_host, webropes_host, abilities_wings_host,
abilities_tminput_host, clip_events_test, attach_host, camera_host, freerun_host, perch_host, launch_host,
predict_host, pivot_host, sprint_mount_host, swingkick_host, wallcrawl_host, wallprobe_host, wallrun_host,
wallrun_box_ledge, crest_host. Plugin (mingw, build-mingw): TrevorSwing.asi and TrevorSwingCore.dll build, exit 0.
Failing as before (not this change): scaledledge_host (1 failure, identical with the pre-bake peter_clips.tsv) and
zip_host (zip_host_aim 0 checks on sessions without aim records, noted in claude-aim.md).
