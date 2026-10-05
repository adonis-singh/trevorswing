# claude-sbs

Workstream: Phase 1 side-by-sides with perched starts (GOAL Feel), configs gta/harness/sbs/*_perch.json, scratch
data/scratch/claude-sbs/ (spot_follow.py, pipeline.py, rerank.py, checks.py, kind9.py, dv.py, out/).

## 2026-10-05 perched starts, batch 1

Tools: sbs_spot.py treats BeamIdle as ground and knows the wall-run ledge/entry/mount, corner sling, crawl corner,
trick, wings and dodge states; sbs_diff maps the host's slingshot (SlingshotPlant) and scaled_ledge.
`spot_follow.py` plays sbs_spot's spots with tse_game as sbs_spot does and reports how long the path follows Peter's
(first row > 0.5 m / 2 m) and, through `sbs_diff.engine_report`, the first row any diagnostic channel fails.
perch_takeoff_deg per recording = Jump OnEnter +0x34 direction from Peter's forward at the takeoff
(takeoff_deg.py): fall_answer_1004 73.14, high_swings 118.69, corners_turns 52.85, jump_zips 35.11, swing_jump_chain
(dev) 67.18, charge_jump (dev) -10.59, slingshot (dev) -10.69, swing_launch 72.3, air_tricks -76.19, zip_wings
-44.53, wallcrawl 133.02. The older peter_charge_jump.json / peter_slingshot.json use rt140's 72.9.

**peter_fall_landing_perch** (dev/peter_fall_answer_1004, perch 100.44,-702.54 h 163.1; 41 perches played, this one
follows longest: 0.5 m to 192, 2 m to 203). GTA sbs-landing-perch-20261005-041130 (main aa03effe0 + configs).
Rows 0..168 equal: position offsets 0.00 m through 150, camera Follow request length equal to native on every row
(the seed_takeoff run's 4.479 vs 4.10 hand-over difference is gone). Split 169 (tracked config): the Fall landing
predictor requests fall_land at 169 (host timeToLand 0.4315 at 169, 0.448 at 168, gdb on the standalone replay,
frames.csv byte-identical) over dt1_05_0.ybn concrete 11.10 m below the perch; Peter's request at 173 needs a
surface 12.68-13.19 m below his (claude-landing). Camera: no host query compressed; native compressed 176-195
(Manhattan) -> cam_dist 178. Swing attach 186 rope 48.63 vs 48.06. scratch/claude-sbs/split-169-evidence.json.
sbs_diff with the split: diagnostic channels PASS; answer checks FAIL (host 30547 numerical, see defects).
Feel checks FAIL: root_step_max 118.7 deg at 549 (after the split): at 548 the host's baked fall_land clip switches
from the fall-mode variant f46a67755 to f2236b6d6 (anim_playing 0 on 548) while still falling at 45 m/s, and the root
bone pitches -26 -> -64 -> 53 deg. render refuses (checks failed): no video.

Batch 1 (sbs-perch-b1-20261005-042506, main 1856ba6d6 + configs): jump_zips, slingshot, wallcrawl, high_swings perched.
None can render: their MSM2 references have no video_present_map.json and video holes inside the window
(jump_zips 27, slingshot 16, wallcrawl 48, high_swings 12; render refuses missing paired rows). Every Peter
recording except dev/peter_fall_answer_1004 and dev/peter_fall_present_remap_1004 has such holes (survey.log).
Raw-Follow camera check at row 0 fails on all four (cut gta>beam_idle 0.94-1.0 m vs 0.2): the perched start hands
GTA's camera to the port's Follow with a cut; with a present-mapped reference the displayed-stage check is used
and passes (landing perch).
- jump_zips_perch: class/clip/rope within to the end; state 375 (hand-back vs JumpLand); cam_dist 70 = host Follow
  query meets dt1_12_0.ybn ROOF_FELT around the perch (map-query-witness, 0 differences), Peter's clear (4.43);
  velocity 196 (|dv| 0.69), stepping up at 147 before zip 2; zip points differ from zip 1 (host right point up
  -19.3 m = GTA hit, Peter's 0.9 default) and zip 2's hand (host R, no left point; Peter L). landing_falls 375-380.
- slingshot_perch: takeoff 113 velocity: Jump +0x34 host -0.53 deg from forward, Peter -10.69; hunter stick yaw at
  110 host -13.58 vs -0.11. State 255: Peter AimModeIdle, host stays JumpLandIdle, hands back 297, slingshot 306 vs
  plant 287. Root step 101.8 at 350, landing_falls 297-327.
- wallcrawl_perch: zip 1 (104) left point 25.69,6.67 vs 25.39,6.60 (LS building), swing-jump gravity 22.35 vs 21.67
  at 114, velocity 134, state 168 (no wall where Peter grasps). Root step 90.9 at 286.
- high_swings_perch: class/clip 87 (Peter fall_land, host still ledgeperch_leap_toair), rope 91 (host attaches a row
  later), best of 40 perches holds the path only to 101.

## 2026-10-05 re-pick after claude-perchcam / groundexit / aim / lens (main c4ae71a11)

Spots re-picked (pipeline.py: sbs_spot.py with Peter's recorded perch tangent, then spot_follow.py on its 40, rerank.py:
the longest of path within 0.5 m and no host camera compression, then 2 m). dev/peter_swing_jump_chain has no
pc_bil_check: swing_jump_chain_perch uses testset.1004-0159/peter_swing_jump_chain. swing_launch (wall run row): sbs_spot
finds no LS LedgePath of the kind Peter's point launch targets (ledge_keys empty). Three first-ranked perches let GTA move
Trevor before row 0 (corners 0.114 m, high_swings 0.010 m, swing_jump_chain 0.404 m; limit 0.01): the second one is used.
sbs_diff maps the host's launch_jump (LaunchAir) to ZipToPointLaunch.

Captures (GTA, main c4ae71a11 + configs): b2 jump_zips; b4 charge_jump; b5 landing; b6 zip_wings, peter_swing_launch;
b7 high_swings, corners_turns; b8 swing_jump_chain, web_wings (data/gta/sessions/sbs-perch-b*-20261005-*).
Plugin fatals: slingshot (AimModeIdle a75c7bf0 has no baked clip), air_tricks (Combo_Air_1 a8703c07 no baked clip),
wallcrawl (zip 2: the host zips a third time at 304 where Peter crawls; zip_hands has two).

- landing_perch (b5): channels PASS before split 169, feel checks PASS, answers FAIL -> DIAGNOSTIC render
  (out/peter_fall_landing_perch_DIAGNOSTIC.mp4, sheet viewed: both perched, jump, swing over different towers, release,
  roll landing, Trevor runs on after the hand-back).
- jump_zips (b2): every channel within to 312 (class/clip/rope/cam to the end of the window), feel PASS; velocity 312:
  Peter's horizontal velocity steps (-12.17,-10.34) -> (-13.20,-8.81) in one Fall row (dive clip, stick held), the host
  stays smooth; same row on all 5 top perches (spot-independent). 27 reference images missing: no render.
- charge_jump (b4): class/clip 153 (Peter fall_land), air steering from 134 (stick yaw -7.93 vs -8.50 at 140), root
  step 107.6 at 276.
- zip_wings / peter_swing_launch (b6): the host attaches at 107 (Peter 110 / 112): hunter selected valid from 51 on LS
  volumes where Peter's had none (geometry). zip_wings camera step at 21 on the perch over MSM2's max.
- high_swings (b7): class/clip 87 (Peter fall_land), rope 91; camera step 2.4 at 393 (jump; MSM2 max 2.1).
- corners_turns (b7): within to 222 (cam_dist) / 232 (landing surface); camera cut 0.48 m at 500 (gta>jump re-entry).
- swing_jump_chain (b8): takeoff a row late (host and standalone 120, Peter 119; A and stick both at 117).
- web_wings (b8): velocity 191 / rope 191 (swing anchor); state 223 swing vs wall run (no wall); swing facing 7 rows over.

## 2026-10-05 rerun on main f1dcf8cf1 (landfix, zipkick, bake)

Captures sbs-perch-c1..c5 and sbs-perch-landing-20261005-103122 (data/gta/sessions). Load was 17-50 from other
agents' tests for c1-c5 (wallcrawl in c2 dropped video frames: 345 for 380 rows; rerun in c3); only the landing,
the one renderable reference, was captured at load 13 (no dropped frames). sbs_diff maps aim_mode_idle, melee_air,
melee_land(_idle), swing_kick, pivot_dismount, traversal_dodge. air_tricks: second-ranked perch (first moved Trevor
0.029 m before row 0); then plugin fatal "swing kick: HeroStateDodgeToWall is not hosted" (claude-airfix).
- landing_perch: channels PASS before split 169, feel PASS (camera follows the landing, jump_land_tojog 563-653,
  hand-back 653), answers FAIL -> out/peter_fall_landing_perch_DIAGNOSTIC_v2.mp4 (sheet viewed).
- jump_zips: unchanged, velocity 312 first (Peter's one-row steer step in the dive), cam_dist now within; feel PASS.
- slingshot: host enters AimModeIdle 264 (Peter 255), plant 287 = Peter 287; velocity 136 / cam_pitch 148 (camera
  latch over GTA's ground, geometry per claude-perchcam); root step 101.1 at 385 (slingshot_jump_fromground ->
  fastfall_land_roll, no blend).
- wallcrawl: velocity 135 / position 161 after zip 1's LS point; Fall at 263 where Peter crawls (no wall); camera step
  2.1 at 195 in wall_crawl (MSM2 max 1.9).
- charge_jump: class 153 fall_land (Peter), root step 69.5 at 236 (fall_cycle -> fall_land, no blend),
  landing_falls 278-391.
- zip_wings / peter_swing_launch: host attaches at 107 on LS volumes (geometry). zip_wings camera check flags the
  perch turn 17-30, which equals MSM2's own camera to 0.1 deg (msm2_limits beam_idle max below this recording's).
- high_swings: class 87 fall_land (Peter), rope 91; root step 152.3 at 369 (land -> stand_jump, no blend).
- corners_turns: within to 222 (cam_dist) / 232 (landing); camera cut 0.49 m at 500 (gta>jump re-entry).
- swing_jump_chain: takeoff 120 vs Peter 119; root step 167.6 at 173 (land -> sprint_jump, no blend).
- web_wings: velocity/rope 191 (swing anchor), wall at 223 missing; swing facing over MSM2 at 366.
