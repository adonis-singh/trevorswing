# claude-perchcam

Workstream: the perched-start defects claude-sbs found on the side-by-sides (docs/log/claude-sbs.md, batch 1 and the
landing perch): camera pitch held in the air, the takeoff direction and stick latency from a perch, the camera at a
perched start, and the landing perch's early answer differences. Offline only (tse_game --enter-perch on
gta/harness/sbs/*_perch.json + answer_diff --tuning-source + sbs_diff's engine report). Scratch:
data/scratch/claude-perchcam/ (run.py plays one config from a build, all.sh the five, beamdir.py / camstate.py /
trk.py / macro.py read the recordings' perch, camera and tracker hooks).

## 2026-10-05

### Takeoff direction (defect 2)

Cause: the host's perched BeamIdle had processor mode -1, MSM2's every opening mode 4. BeamIdle OnEnter 0x1208350
takes the mode from the perch target ([cache+0x278] +0x7c, LedgePath component +0x87) only in charge mode; the host
answered `PerchTargetMode` with a stand-in false. [cache+0x278] +0x48 is the perch ref itself (base OnEnter 0x12182b0
sets [proc+0x100] from the request, Local +0x140 = [cache+0x278]+0x48, 0x1218fb0), so the mode is the perched path's
+0x87: LS point perches are type 4 as Peter's. With -1 the perch was not an "along" mode, so the host ran JumpDir
0x1203da0: the tangent turned 5 % toward the stick (Trevor faces the tangent), -0.53 deg from the forward. MSM2 (pc_next
false, no pc_dir call, TransitionGroundJump r9 = 0) jumps along the TM stick: -10.69 deg. Fix: beam.cpp
PerchTargetMode answers the ref's LS path perch_type. Slingshot: Jump +0x34 -0.53 -> -10.51 (MSM2 -10.69).

Stick latency: the host ran the hunter (MSM2's late update 0xf41830 of the frame before, as trackerFrame) after this
row's input update, so it saw the stick a row early (slingshot hunter stick 1.0 at 110, MSM2 at 111). The hunter now
runs before the row's input update (ground() and step()). Slingshot: hunter stick magnitude same on all 439 frames
(was 2 differing), stick yaw first difference 110 -> 122.

Harness: Peter's facing on the perch is 116.4 deg from his perch tangent on all four perch.spec recordings (same save),
not along it. sbs_host.start_facing now turns the spot heading by MSM2's recorded facing from his path
(msm2_perch_facing: the takeoff forward, which charge-mode BeamIdle never turns; it was perch_takeoff_deg, the jump's
angle, 0.02-0.08 deg off), and sbs_spot orients LS perches by Peter's recorded perch tangent from his path
(msm2_perch_tangent, pc_bil_check LedgeRef +0x1c) instead of tangent + perch_takeoff_deg. perch_takeoff_deg is gone
from the configs. dev/peter_fall_answer_1004 and dev/peter_fall_rt140 have no perch.spec: their tangent is not
recorded (needs pc_bil_check 0x120a530 pre 'ref'), so sbs_spot refuses them.

### Camera pitch in the air (defect 1)

MSM2 latches the airborne camera (FollowController +0xeb9 -> mode 8, SwingCam's pitch) from two inputs the host
answered with stand-ins:
- the state's procFlags bit 3 (0x119e2a0): the host used "jump state and grounded"; FallUpdate sets it for type 2,
  type 1 after 1.5 s and types 0xb / 0xc while the time to land exceeds 1 s. dev/peter_slingshot latches at 143 that
  way (MSM2's predictor: 0.52 s over a roof until 143, then 2.0). Now CameraHero::landing = jump state && the air
  driver processor's procFlags & 8 (AirDriver::procFlags).
- HeroStateJumpLocal OnEnter's 0xf3d150(actor, type, cm+0x1263) -> 0xf7dea0(cm+0x3a8, 1) (+0xebb = 1, +0xeb0 = -1):
  the host's env returned false and wrote a private copy of cm+0x1258. 0xf3d150 is true for types 6, 7, 0x13, for
  0x11 / 0x12 / 0x3a / 0x3b outside interiors (0x14543b0), else the held byte. dev/peter_jump_zips latches at 117 that
  way (zip 1 -> SwingJump type 0x12: +0xebb 1 with +0xeb0 -1 in the pre dump of 117's update). Ported as
  msm2::state::JumpCameraLatch (port/state/fall_enter.cpp, checked in state_fall_enter against every recorded
  fn_f3d150 call, outdoors); the host's CameraBytes are the controller's +0xeb0..+0xebf (CameraTargetCalls::
  controller()).

And the start state: the camera tuning snapshot holds a swing's SwingCam (pitch / target 5), MSM2's level start the
init's zeros, so a jump's target (MoveTowards at rate 0 for the first second) stayed 5 instead of 0. The perched start
now runs SwingCam's init 0xf74020 (msm2::camera::SwingCam_Init).

Rows (camera pitch, deg): jump_zips MSM2 / host 150 -8.88 / -8.83, 200 -7.43 / -7.49, 250 -5.56 / -5.53 (was -10.00
held to 222). Slingshot: the host latches at 132 (GTA's ground 2.3 s below), MSM2 at 143 (Manhattan roof 0.5 s below,
geometry); from there the pitch rises to MSM2's 0 (host -0.02 at 178, MSM2 -0.18 at 190), 11 rows early.

### Perched-start camera (defect 5)

Cause: the perched start placed the host camera from GTA's (place(), mode 0 blending from GTA's view and FOV): lens
79.3 at row 0, outer limits 17.38, eye offset 0.003 / -1.29. MSM2's openings start on the perch at the level load.
Fix: Ported::perchCamera: GtaCameraWorld::atHero (target at the perched hero), FollowController::Update with snap
(mode 6) and HostCamera::activateFirst, the camera-system activation with no previous camera (FollowCameraMover_Activate:
behind the hero's forward at the Follower's default pitch, then the snap). Slingshot row 0: override angle 62 (MSM2
61.999992) until 133, outer limits 14.35 until 142, eye offset 0.9814 / -1.0695 (MSM2 0.9843 / -1.0671). Landing
perch: override angle and outer limits MSM2's until 186 / 199 (were 0).

Residual at row 0: MSM2's perched camera turns slowly while its mover's yaw and pitch stay put (TM camera vs the hero
-0.039 deg at row 0 -> -0.107 at 112, pitch -10.035 -> -10.049, eye offset 0.9843 -> 0.9887), from before the
recording (the BeamIdle prehistory claude-perch lists: anim phase, fidget timer, look springs); the host stays at
the activation pose. It moves the takeoff direction 0.18 deg (slingshot -10.51 vs -10.69).

GTA side (untested, claude-sbs reruns): sbs_host puts GTA's camera at the port's perch camera before row 0 (perch_camera:
tse_game's row 0 on the same spot, plugin `cam`), checks the hand-over distance against MSM2's (0.1 m; host 4.4218 vs
4.4298 on slingshot), and the plugin destroys that camera when the perched start enters (main.cpp, 3 lines).

### Landing perch (defect 7)

- input slot 14 at row 3: the point-launch prompt slots (input +0xba80); the host's perch gather selects an LS target
  at row 2 (MSM2 none): geometry.
- tm7d4 at 114-118 (0.209 / 0.587 vs 0.148 / 0.644): the stick's first rows through the input axis average; equal on
  dev/peter_slingshot (frame-row pad), not on dev/peter_fall_answer_1004 (game-time pad rows switching inside MSM2's
  frames). That recording has no input hooks (37 hooks); needs the pad polls with their times (at_input 0x113d250 and
  the axis history 0x348aad0).
- takeoff 73.24 -> 73.28 vs 73.14: the camera residual above plus that ramp.

### Offline counts (tse_game --enter-perch, answer_diff --tuning-source, sbs_diff engine channels)

Base = published head b02c01c55 with its own harness; new = this branch. data/scratch/claude-perchcam/runs/<cfg>_{base,new3}.

| config | numerical base -> new | first differences (sbs_diff) base -> new |
|---|---|---|
| peter_slingshot_perch | 9168 -> 9438 | velocity 114 -> 136, position 150 -> 160, cam_yaw 154 -> 298, cam_pitch 164 -> 148 (latch 11 rows early: geometry), cam_dist 149 -> 141 |
| peter_jump_zips_perch | 8831 -> 7481 | velocity 196 -> 312, position 204 -> 316, height 331 -> 342, cam_yaw 232 -> 378, cam_pitch 314 -> none; cam_dist 93 both (the host's Follow query meets GTA's roof, claude-sbs) |
| peter_wallcrawl_perch | 11124 -> 10773 | velocity 157 -> 167, cam_dist 142 -> 196, cam_yaw 254 -> 211 |
| high_swings_perch | 13696 -> 13509 | (engine report: variable 14049a0b not in the host log, both) |
| peter_fall_landing_perch | 30917 -> 30663 | (engine report: incomplete window 117-874, both); lens / outer limits MSM2's to 186 / 199 (were 0) |

Slingshot's count rises with the earlier mode-8 switch (more camera / perch-target rows differ after 132) and a 1e-4
hspeed difference that now spans the second jump (7.000663 vs 6.999935 at 128, before it the first jump's direction).

After the rebase on main (cf2ee7575): slingshot 9226, jump_zips 7481 numerical (sbs_diff's engine report now stops on
the TSAG0004 graph files, a reader not yet on main).

Tests (worktree build): camera_host, camera_seed_oracle, camera_position / step / frame / ctrl / chain / collquery,
camera_blend_oracle, camera_activate_oracle, state_jump_camera_oracle, air_host, airdive_host, airtrick_host,
beam_host, ground_host, groundexit_host, perch_takeoff_host, perch_host, launch_host, wallcrawl_host, wallrun_host,
crest_host, attach_host, freerun_host, run_host, mover_host, surface_host, overledge_host, pivot_host,
sprint_mount_host, swingkick_host, webropes_host, wallprobe_host, predict_host, abilities_tminput_host,
abilities_wings_host, padscript_host, answer_words, state_beam_idle, state_perch_transition, state_fall_enter (27,057
checks on 34 sessions, 0 mismatches; JumpCameraLatch equal to all 1,473 recorded fn_f3d150 results, 705 true),
dodge_binding: PASS (45 of 47). scaledledge_host and zip_host fail on the published head too (zip_host_aim 0 checks).
mingw TrevorSwing / TrevorSwingCore build. Merged 3e10b5260.
