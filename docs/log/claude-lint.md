# claude-lint: feel lint on MSM2's own behaviour, launch prompt slot 14, glide camera step on a roof (2026-10-06)

Branch claude-lint. Scripts in data/scratch/claude-lint (rerun.py: sbs_host.script_checks over a render's window;
cuts.py: class changes with their authored blend-in; fit.py / hostfit.py: slot 14 rule on MSM2 / host answers;
ctb2.py / upsim.py: the follow camera's target blender, recorded and simulated).

## 1a. Authored 0 s class cuts (feelcheck.authored_cuts)

- Graph::Insert 0x28cff60 (port/animgraph/graph.cpp): blend-in = the current layer-0 class's transition entry for the
  new class, else the new class's word 14, times the request's blend. feelcheck.class_blends reads both from
  peter.tsag (graph_trace.class_records); the host csv has the layer-0 class (graph_class) per row.
- authored_cuts(rows): row c where graph_class changes to a class whose blend-in from the class before is 0 s; GTA
  starts the clip on c or c + 1 (anim_time -1); the bones show the cut on the row after that. That one row is skipped by
  pose_snap and by the root step of checks(). Any other row, and a class change with a non-zero blend-in (0.05 s
  included), is still held to the clip rates. No clip start within c..c+1 raises.
- Cuts found tonight: slingshot 322, 566 (slingshot_jump_fromground), 651 (fastfall_land_roll); jump_zips 454;
  air_tricks 246 (sprint_mount_tovault_l), 446 (fastfall_land_roll), 467 (fall_land_roll_tohandspring), 664
  (stand_jump); wallcrawl 432 (crawl_towalljump); landfix-fall-landing-20261005-092422 558 (fastfall_land_roll).
- Still caught (real snaps): landfix-fall-landing-20261005-092422 pose_snap 416 (R_Thigh 5407 deg/s against 2546),
  418 (L_Calf 10707 / 4363), 419 (R_Calf 7980 / 4273): the swing_release leg glitch the user saw ("the animation bugs out
  at the start of the swing"); 533 (R_Clavicle) and hand_back_snap 646 stay too. Only 558 left the list.

## 1c. Foot slide at the feet

- foot_slide's speed (both "speed" and "legs") is the midpoint of SKEL_L_Foot / SKEL_R_Foot from the bones csv, not
  the ped origin (1 m along the actor's up, which swings when crawl_towalljump turns him upright with the actor
  position fixed). wallcrawl 432 (10.5 m/s at the origin) is gone; the wall_run "legs" findings of web_wings 407-450 and
  fall_landing 239-290 stay at the same rows (17-31 m/s, stride ratio 0.19-0.30).

## 1b. Limits from every current MSM2 reference (msm2limits.references)

- references(testset): every tests/testset.txt session in the given test set plus every MSM2 recording a
  gta/harness/sbs/*.json config names under data/recordings/dev (23 dev references: the *_ref_1005* perch refs,
  web_wings_hfr_1006, peter_air_dodge_ref, peter_wall_dodge_ref and the older dev recordings the non-perch configs use).
  A config naming a dev recording without rec.bin raises. Each limit is the largest over all 57, with its source.
  Configs pointing at testset.1002-1507 (peter_wallrun_side / _up) are not dev references; that set is deleted.
- `msm2limits.py lint data/recordings/testset.1005-0709` rerun (57 references): only the `lint` key of
  data/gta/msm2_limits.json is replaced (backup data/scratch/claude-lint/msm2_limits.before.json). Every lint limit is the
  old one or larger. Changed: SwingJump dist_m 7.06 -> 7.79 (dev/peter_slingshot_ref_1005), grow_m 3.47 -> 3.67;
  TraversalDodge dist 5.28 -> 5.86; WallGrasp dist 4.89 -> 5.42; WallRunAnimEntry dist 4.87 -> 5.37, ground_v 7.94 ->
  17.85; WallRunJump dist 2.96 -> 4.47, ground_v 6.31 -> 13.28; WallRunToLedge ground_v 2.08 -> 12.96; Idle ground_v
  1.89 -> 3.1; WallRunTopCrest dist 5.97 -> 6.21; WingsuitGlide dist 5.92 -> 5.99; smaller changes under 0.2.
- Not installed: the camera step / swing facing keys (`msm2limits.py <test set>`, main) still come from
  testset.1002-1507, which no longer exists. main() now uses the same references; its output
  (data/scratch/claude-lint/msm2_limits.json) drops HeroStateBeamIdleChargeJump, SprintMountToVault, VaultDismount and 8
  swing classes (camera_no_msm2_state / swing_facing_no_msm2 would fail on them) and lowers e.g. WallRunTopMount offset
  3.8 -> 0.19 m, WingsuitGlide 0.386 -> 0.285 m, BeamMove view 6.9 -> 0.5 deg. That needs a decision (and recordings of
  those states) before it replaces the camera limits.

## 1. Findings left on tonight's renders

rerun.py (sbs_host.script_checks over each render's window, new code and limits); before -> after:

- slingshot (hb2a): root step 92 deg at 650 -> gone (authored cut 651; max now 25 deg); pose_snap 566 and 651 -> gone
  (authored cuts); camera_lag 582-604 (7.14-7.55 m against 7.06) -> gone (limit 7.79). Left: pose_snap 393
  aim_mode_idle SKEL_Neck_1 1874 deg/s against 1170 (x1.5 = 1755), no class change there. Fails on that alone.
- jump_zips (hb2a): pose_snap 454 -> gone. Passes.
- corners_turns (hb2a): passed, passes.
- web_wings (hb2b): left: camera_over_msm2 738 glide 0.5 m against 0.4 (see 3); foot_slide "legs" wall_run 407-450
  (claude-feel: Wall_Run_Up_Intro / Out_2m on a GTA wall; MSM2 plays the intro while moving too).
- air_tricks (hb2b): root step 128 deg at 466 -> gone (authored cut 467, fall_land_roll_tohandspring); the max is now
  112 deg at 300 (zip -> swing_jump, webzip_jump_fastfall_rh, a 0.05 s blend: not authored 0 s, still a finding),
  with pose_snap 301 (Spine1 790 against 394). Left as before: camera_over_msm2 669.. (GTA rooftop wall, claude-feel),
  camera_lag grow 699 dodge_to_wall 1.34 against 1.31, penetration 694 / 697.
- fall_landing (hb2b): left: foot_slide "legs" wall_run 239-290, penetration 559 Spine1.
- wall crawl (crawl2): foot_slide 432 (10.5 m/s at the ped origin) -> gone (feet); pose_snap 432 -> gone (authored
  cut). Left: pose_snap 169 swing_jump SKEL_Neck_1 3508 deg/s, 5 bones (webzip_jump_airpose, 0.05 s blend).
- landfix-fall-landing-20261005-092422 (accepted earlier): swing_release 416 / 418 / 419 leg snaps, 533 clavicle and
  hand-back 646 still caught; only 558 (fastfall_land_roll, authored 0 s) left the list.

## 2. Launch input slot 14

- Writer on the host: Ported::promptFrame (gta/plugin/src/msm2host/ported.cpp), the STAND-IN for MSM2's button prompt
  manager, run before the state machine from the perch targeting of the frame before. It wrote slot 0xe (id, code 6,
  flags 0x0b) whenever the targeting's Target record had Type != 0x10 and Id != 0. The record keeps its Id after the
  targeting deselects it (Target +0x123 = targeting +0x18b goes 0), so the slot stayed set for hundreds of frames.
- What MSM2 does with it: TM_TransitionPointLaunch 0x111cb10 (port/launch/tm.cpp) launches only if slot 0xe's (or 4's)
  id is the TM target's id, or flags bit 10, or +0xba86; a pressed slot button (code 0x1e / 0x25) takes the trigger
  path. A stale slot lets the host's TM pass that gate on a target MSM2 would not prompt for.
- MSM2's rule, from its recordings (fit.py: tm_pointlaunch 'inp' against gt_gather post 'tgt' of the frame before):
  slot 14 == (selected ? target +0x9c : 0) on every frame of slingshot_ref_1005 (920), wallcrawl_ref_1005 (501),
  jump_zips_ref_1005b (605), swing_launch_ref_1005d (533), charge_jump_ref_1005 (1047), fall_answer_ref_1005d (903),
  wall_dodge_ref (340). Exceptions: while +0xba86 is 1 (WallRunMove, 28-69 frames per ref) MSM2 empties slot 14; the
  host never sets +0xba86 (a separate difference, 29 frames on air_tricks). And 33 SwingJump frames (air_tricks 474-483,
  swing_jump_chain_ref 18, air_dodge_ref 5) where the target is selected, nothing is pressed and MSM2 empties it: not
  explained.
- On the host (hostfit.py on the GTA answers): the slot matched its own previous selection on 240 of 770 frames
  (air_tricks), 67 of 414 (wallcrawl), 267 of 659 (slingshot), 258 of 636 (web_wings).
- Fix: promptFrame writes the slot only while Target.Selected. Offline tse_game answers (offans.py, same pad and start
  as the render; head build vs this branch), answer_diff "input slot 14" frames: air_tricks 329 -> 150 of 567,
  wallcrawl 321 -> 10 of 369, slingshot 231 -> 58 of 600. What is left follows "target selected" (the host's LS perch
  targeting selects where MSM2's does not: air_tricks 333 frames, wallcrawl 41, slingshot 29; GTA's geometry). State
  sequences and the "called" lines are unchanged on all three.

## 3. Glide camera step on the roof (web_wings 738-740)

Not a host difference. It is the follow camera's CameraTargetBlender (port/camera/target_blender.cpp, 0x3334c70) at
the host's frame rate.

- The step is vertical only: eye - ped z 2.426 (737) -> 1.969 (738) -> 1.877 (739), horizontal offset unchanged. The
  ped stops at 738 (z +0.009) while the eye goes on down 0.45 m, then 0.08.
- MSM2's glide feeds the camera the glide's own velocity, not the motion after collision: ctb_vel y -45.3 at
  peter_zip_wings 570 (actual -25), -22.7 / -24.7 at 572 / 573 while the hero does not move. The host does the same
  (vel_ = the state's displacement / dt). Same input.
- The follow blender (the ctb_update call with hold_req 0: gain -16, damp -30, unsigned axes, fall catch-up after 0.15
  s below -5 m/s) keeps whatever up lag it had when the fall catch-up starts and releases it when the descent stops.
  upsim.py (the up axis of Track and SpringStep) reproduces MSM2's recorded blender: zip_wings 540-576 (dt 0.041-0.066)
  pos - target equal to 1 mm on 540-573 (0.000 through the glide), 0.105 vs 0.112 at 574 (JumpLand); web_wings_hfr_1006
  747-766 (dt 0.012-0.015, MSM2 at ~80 fps): a constant 0.113 m lag through a 16-19 m/s fall, released at the landing
  760 (0.09 m then 0.023 m) in MSM2's own recording.
- Same sim on the host's path (web_wings rows 690-746, host_dt, the glide velocity held on the stopped rows): 0.402 m lag
  through 733-737, 0.377 m released at 738, 0.025 m at 739. Host measured 0.457 / 0.092 (the rest is the pitch, 0.15
  deg per row). Synthetic 34 m/s fall then stop: dt 0.018 -> 0.56 m lag, 0.51 m step; dt 0.034 -> 0.033 m; dt 0.065
  -> 0. MSM2 at 60 fps would step the same.
- The glide limit (0.386 m, testset.1002 peter_zip_wings 938; 0.285 m on 1005-0709) comes from 15 fps recordings where
  this lag is zero. The per-frame camera limit is frame-rate dependent for this mechanism; a 60 fps MSM2 glide ground
  hit (HFR take like web_wings_hfr_1006) would give the matching limit. Not changed here.
