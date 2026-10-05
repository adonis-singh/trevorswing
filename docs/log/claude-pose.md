# claude-pose

Workstream: R1 (slingshot charge pose regression) and pose fidelity / leg flips (W1 zip_wings wingsuit, L2 web_wings,
the swing-release leg turns feelcheck flags) from docs/feedback/2026-10-05-batch-perch.md parts 4-5. Worktree
data/worktrees/claude-pose, scratch data/scratch/claude-pose (tools below, outputs in out/).

## R1: the slingshot charge pulls toward the ground (Direction_Pitch held at the fall's 1.0)

animplay-e3 slingshot: slingshot_charge_ground played its x10000 grid clip (Direction_Pitch 1.0) at weight 1; c1 (before
990eb80c0 baked Direction_Pitch) played the class's centre clip. Slingshot_Charge_Ground / _Idle_Ground /
Slingshot_Jump_FromGround are 1-D blends on Direction_Pitch over web_slingshot_charge_{up, -, dwn}_ground (0 up, 0.5
level, 1 down). The host's graph held 1.0 from the fall before (AirDive's DivePitch 0x12d2800, straight down) through
the landing, AimModeIdle and the whole charge.

Who writes it in MSM2 during the charge: the processor's look-at. 0x1310950 (SlingshotLookAt, ported) calls
0x11618b0(ik [cache+0x1f8], dt, &anchors midpoint, 1), a jump to 0x11618c0 = webline::AimUpdate (ported for the zip,
exe-oracled in zip_oracle): it writes Direction_Yaw, Direction_Pitch, Aim_Horizontal, Aim_Vertical from the direction to
the target in the actor frame (spring 720/540). The hosted processor's env had LookAtReset / LookAtLimits / LookAt as
empty STAND-INs. Of the exe's 29 sites holding 0x9d1aea3d none is in the slingshot (0x130fab0..0x1312a00), and the
reference recording (dev/peter_slingshot_ref_1005) shows the fall's 1.0 as the last hooked write before the charge
(its anim_setvar filter does not cover 0x11618c0), so the look-at is the writer.

Fix (5848ecb1a, gta/plugin/src/msm2host/slingshot.{h,cpp}): LookAtReset = 0x1160dc0 (flags |= 1), LookAtLimits =
0x1160dd0 (yaw min / max), LookAt = webline::AimUpdate on the slingshot's own HeroWebShooterManager aim state (the
zip keeps its copy; both reset it on entry and set the yaw limits, nothing writes the pitch limits). Offline replay of
the animplay-e3 slingshot answers (tse_game): Direction_Pitch 0.467 from the entry (466) through the charge (474..561),
Aim_H 0.512 / Aim_V 0.467; Jump_FromGround then gets JumpOnEnter's 0.5 as before; state timeline unchanged (identical
to MSM2's: pivot 466, charge 474, charge idle 561, jump 565). aim_host, ground_host pass.
Not mine, still open in R1: the second strand (claude-webs), the hand-back snap after the landing (A, claude-airmelee).

## Pose fidelity: mirror nodes baked with the wrong mirror (W1, L2, the swing-release leg turns)

Tool: data/scratch/claude-pose/posecmp.py and predict.py compare, per row and bone, Trevor's parent-relative rotation
with the retarget (anim/retarget.py) of the port's native MSM2 pose of the same row (answers dir native_pose.csv of the
session's tse_game replay). On zip_wings, wingsuit_intro_fromair (the whole glide until wingsuit_fly takes over at 505)
had both thighs 170-180 deg off and the clavicles 180 deg off; web_swing_jump_high (mirror index 1) the same; once
wingsuit_fly (no mirror node) plays the thighs agree within 10 deg. That is the "legs backwards" of W1: the bake's thigh
twisted 180 deg about its own axis (the retarget's aim correction keeps the bone's direction), knees and feet turned
backwards.

Cause: anim/bake_swing.py evaluated the graph's mirror node (type 10, 261 of the 800 baked classes: every LH swing,
intro, flop and kick, Web_Swing_*_A's mirrored lean, the mirrored releases and jumps, Wingsuit_Intro_FromAir, Wall_Run*,
Sprint_Mount_RL, Beam_*, Fall_Cycle, ...) as an LF_/RT_ name swap with the YZ reflection on every joint. MSM2's mirror
op 0x2924080 (lifted in port/pose/vm.inc) swaps the pairs of the model's mirror table (DAT1 section 0xC5354B60: u32
per pair, joint A bits 0-11, variant bits 12-15, joint B bits 16-31; Peter: 133 entries, every joint listed) through
the variant's vpshufb shuffle and xor sign masks (kMirrorMasks 0x149efcc70, 0x30 bytes per variant):
- pose (table half 0): variant 0 (arms, legs below the hip, feet, IK joints) same local rotation, translation negated;
  2 (upleg, clavicle, pelvis and chest helpers) (w, -z, y, -x), translation x negated; 3 (centre joints) the YZ
  reflection; 1 (3 attach joints) (w, z, -y, -x).
- additive pose (the op's last argument, half 1): variant 0 as above, 1-3 the YZ reflection (identity deltas stay identity).
Checked against the port's native pose (the same row of the replay, best clip time): Web_Swing_Release_High mirrored
(landfix 425/430/440) every joint within 0.5 deg (old bake: upleg 178, clavicle 175, loleg 23-57, uparm 65 deg);
Web_Swing_Kick_2RH_A's mirrored lean (additive) 0.0-0.1 deg with half 1, 175-177 deg on upleg / clavicle with half 0;
Web_Swing_Intro_Flop_LH, Web_Swing_Kick_LH_A, Wall_Run_Out_2m, WebZip_Jump_AirPose_LH within 0.5 deg. Web_Swing_LH_A
8 deg and Web_Swing_Kick_LH_Spin 23 deg (spine): their time-driven wiggle layer, which the bake runs on the class clock.

Fix (20a3d5f4f, c5c4d2dc7): assets/msm2lib/model.py reads the mirror table (skeleton JSON key "mirror", regenerated with
assets/extract_skeleton.py), anim/retarget.py keeps it on the MSM2 Skel, anim/bake_swing.py's mirror applies it
(MIRROR_VARIANTS) and Pose carries whether it is additive.

### The one-row leg turns at swing release (landfix-fall-landing-092422 rows 416-419)

Rows 414-421: the graph cuts web_swing_kick_2rh_a for web_swing_release_high (mirror index 1, word 14 0.15 s); this
session (before 63fbc53e5) let GTA's task blend do the crossfade. Fitting the displayed calves and thighs to
nlerp(kick, release, w): GTA's blend is sign-aligned (errors 0.1-0.5 deg aligned against 26-68 deg raw), so no
hemisphere defect in GTA's interpolation and no need to align signs across grid neighbours in the bake. The turns
came from the release being the wrongly mirrored pose: the old bake put the release's thighs 165-170 deg from the
kick's (native MSM2: 23 / 38 deg), so the sign-aligned blend passed the 180 deg point mid-crossfade and the short
way flipped (L_Calf 178 deg in row 417, R_Calf 133 in 418). With the mirror fixed the two poses are as close as MSM2's.

## Grid steps (L2 wall run)

Wall_Run_Out_2m (and the other WallRun_Angle classes) is a 1-D blend whose children below 0.5 are the clips and from
0.5 on their mirrors: 0x28dc4e0 at 0.487 lerps r45 / up, at 0.5 takes mirror(up). The bake's grid (0, 0.25, 0.5, ...)
let the plugin interpolate between 0.25 and the mirrored 0.5 point, so a straight-up wall run (WallRun_Angle 0.487 in
web_wings) showed 95 % of the mirrored pose (legs 100-134 deg off the native pose). Fix (48577d597): grid_of adds
e - 1e-4 (STEP_SIDE) for every grid value e where a 1-D blend bound to the variable changes its children's weights
(steps()); Flop's hand-made 0.49 is replaced by it. 87 more clips: Twist 0.4999 on the kicks, Flop, WallRun_Angle,
Swing_Angle (Trick_ReSwing_From_Fastfall_Down), Aim_Horizontal (Move_Plant_ToSling_2H), Direction_Pitch
(Slingshot_Charge_Perch), Vault_Distance 5.9999.

## Clip time (swing_anim_graph.cpp, 8d35ec220)

The plugin played every clip at the instance phase; MSM2 samples a clip node at its own clip time (0x28dddf0: ClipTime,
which leaves the instance phase once the node has phase-synced to the previous instance's window). The host now plays
the first unbound clip node's ClipTime / duration (Graph::ClipTime made public). Correction to that commit's message: the
landing roll it names is not such a case. MSM2's recording (dev/peter_slingshot_ref_1005, anim_binding_ready instance
dumps of Fastfall_Land_Roll at 320 / 322 / 332 / 376: flags 0x80200, node +0x08 equal to the instance phase, +0x5c /
+0x60 zero) shows the roll at the instance phase, as the host plays it. The roll the replay's native pose shows (held at
clip time 0 for ~12 rows after the landing, then behind by 0.1-0.2) is the standalone's native pose, not MSM2: a
finding for its owner. For nodes that do sync the host now follows MSM2.

## GTA (main e3134311c plugin, the bake installed 17:26)

Sessions data/gta/sessions/pose-sling-20261005-172642, pose-zipwings-20261005-172957, pose-webwings-20261005-173206,
pose-falllanding-20261005-173415 (msm2 held the msm2 lock during the last one: my mistake; its capture and checks are
normal). Videos rendered --diagnostic; still pairs (before above, after below, same MSM2 video frame) and fidelity
tables in data/scratch/claude-pose/out/.

- R1: the charge plays slingshot_charge_ground x5000 0.935 / x0 0.065 (Direction_Pitch 0.467) from 474 to 561; Trevor
  sits back holding both strands toward the anchors, as Peter does (r1_slingshot_charge_v500.png).
- GTA's displayed bones against the retargeted native pose (posesum.py; rows on the replay's path, no native
  crossfade), median / p95 deg, before -> after:
  zip_wings thighs 175 / 180 -> 4 / 12, clavicles 179 / 180 -> 1.4 / 8, calves 48 / 158 -> 3 / 23;
  web_wings thighs 6 / 179 -> 3 / 23, calves 2 / 149 -> 0.4 / 16, clavicles 2.4 / 180 -> 0.8 / 17 (rows with a bone
  over 45 deg 239 -> 25, the rest the glide intro's upper arms, 139);
  fall_landing thighs 4 / 180 -> 1.6 / 7, clavicles 1.4 / 180 -> 0.7 / 5 (106 -> 1 rows over 45 deg).
- feelcheck lint pose_snap before -> after: fall_landing 416, 418, 419 (swing release), 533, 558 -> 559 only;
  zip_wings 135 -> none; web_wings 16 findings (284 swing intro, 374-379 / 418 wall run) -> none; slingshot 651 ->
  566 (Spine3 at the charge -> Slingshot_Jump_FromGround cut: that class's word 14 is 0, MSM2 cuts too; the old down-pull
  pose happened to be nearer the jump's) and 651. Unchanged and not mine: hand_back_snap (A), slingshot camera_lag in
  swing_jump 582.., web_wings wall_run foot_slide 397-412 (the stride check: wall run at 16-18 m/s with the legs 0.24-0.3
  of the pelvis travel, before and after).

## Tools (data/scratch/claude-pose)

posecmp.py / posesum.py (GTA bones against the retargeted native pose), predict.py (the pose a session's rows give with
a given bake, its pose_snap and fidelity), mc2 / mc3 / mc4.py (the bake evaluator on a frame's class and graph variables
against the native pose), instvars / instroll / setvars.py (MSM2 recording: instance blobs and graph writes),
mirrortab.py (the model's mirror table), bakeclip.py (round-tripped baked tracks).
