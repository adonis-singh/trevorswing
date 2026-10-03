# port-camera log

## Handoff

State 2026-10-03 11:12 (camera-port, Codex resumed). Worktree camera-port; no game lock or live game owned.
Current claim: traversal camera (row 62) and standalone camera (Phase 2 row 7).

- Preserved launch-camera hosting 32ce96e0 was rebased as 4e04b1bb and merged in e402d3f3. LaunchHost::Camera
  answers vf20 at entry and the driver's callback before targetFrame; OnExit releases the pivot and slot 0 settle.
  Published e402d3f3: launch_camera_oracle 9,909,334 checks / 0; launch_host 1294/1294; perch_host and
  wallcrawl_host pass. Log data/scratch/camera-port/resumed_checks.log.
- The saved run11 air_tricks controller mismatch at 5439 does not recur on published e402d3f3: all 36
  camera_host counters pass (host_ctrl 3118, gta_ctrl 2306); data/scratch/camera-port/air_tricks.log.
  Existing cut-activation replay sync is in that build; no new arithmetic fix was needed.
- Old sbs swing_launch row142 and wallrun_side row150 camera steps are roof collisions, reproduced from the
  original pad/dt and JumpEnter request on e402d3f3. Debugger camera-collision ablation drops their offset steps
  1.668 -> 0.024 m and 1.039 -> 0.116 m. Production collision stays on. See the dated entry below.
- Next: validate the GTA director held call data/recordings/gta/cam_step, resume its traced update-chain lift
  (docs/re-gta/camera.md, engine/tests/camera_replay.cpp). Trace job is detached as camera-port-gta-replay;
  inspect its PID/log before resuming. data/scratch/camera-port/gta-camera.{log,trace,missing}.
- Sidebyside owns seeded attach renders/acceptance. The local resumed_launch render is diagnostic and fails
  the matching-segment requirement; do not show it as READY. Its inspected contact sheet is in that directory.
- Port: port/camera and port/include/msm2/camera*. Host: gta/plugin/src/msm2host/camera{,_world}.*;
  integration changes are posted to swing-host. Harness/spec writes go to msm2-harness.

## Build and test

```
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=clang++ && cmake --build build
build/tests/camera/camera_swingcam data/recordings tests/testset.txt          # test set sessions
build/tests/camera/camera_mover data/recordings tests/testset.txt
CAMERA_SESSIONS=dev/camera-stick1 build/tests/camera/camera_swingcam data/recordings tests/testset.txt
```

`camera_swingcam` covers the SwingCam sub-updates (`swingcam_fov`, `_x`, `_y`, `_z`, `_pitch`, `_roll`,
`_blend`, `_base`). For each call it loads:
- the module (0x308 bytes) before the call, dt (xmm1) and active (r8b)
- the config dumped by `swingcam_base` in the same SwingCam::Update call
- the engine query results nested in the call: swing component turn rate, follow-active, pitch clamp,
  clocks, and the StateValue actor clock

It runs the port and compares the whole module after the call word by word.

`camera_mover` checks the stick input 0x3345800. Its inputs are:
- the mover before the call
- the gate, action values and invert results, from the mid-function hooks `mover_gate`, `mover_act_x`,
  `mover_act_y` and `mover_inv`
- the globals (`g` dump)

It compares the whole mover (0x3d8 bytes) after the call.

## Interface for other workstreams

- Camera output per frame: `FollowCameraMover_FrameA` then `FollowCameraMover_FrameB` update the camera
  matrix (`Mat4`, row-major, rows 0-2 rotation, row 3 position) and the lens FOV (radians);
  `FollowController_Output` sets the FOV and the mover offsets from the controller block before them.

- `msm2::camera::HeroCameraManager_vf20(const FollowCameraMover&)`: the value Swing_Steering 0x1331c40 reads
  through HeroCameraManager vf20. The host calls `FollowCameraMover_Input(mover, CameraStickInput{...})`
  once per frame with the right stick action values. The input is `act_x` = right stick X after the
  input system's deadzones, and `act_y` likewise for Y. vf20 of that mover is then the steering value;
  full right stick right gives -1. In the GTA host it is `HostCamera::turn()`.
- `msm2host::HostCamera` (camera.h): the camera for hosts; `CameraHero` (camera_world.h) is what it reads of the
  hero each frame; `ZipCamera` is what the zip host calls (entry, re-aim, exit).

## Files

- `port/include/msm2/camera_config.h`: HeroSwingCameraConfig (0x3f8) from reflection, static_asserted.
- `port/camera/gen_layout.py` generates `port/include/msm2/camera_layout.h` (SwingCam module 0x308,
  FollowCameraMover 0x3d8).
- `port/include/msm2/camera.h`, `port/camera/swingcam.cpp`, `port/camera/mover.cpp`: the port.
- `harness/hook/specs/testset/camera.spec`: recording spec (also merged into the test set union).
- `tests/camera/`: differential tests; `tests/camhost/`: camera_host and camera_tuning.
- `gta/plugin/src/msm2host/camera.{h,cpp}`, `camera_world.{h,cpp}`: host camera and GTA camera world.

## Log

### 2026-09-30

- Wrote `camera.spec`:
  - HeroCameraManager::Update (cm 0x1430 pre/post)
  - SwingCam::Update and each sub-update (module pre/post, regs)
  - config, swing component, hero state getters
  - FollowCameraMover input/updates
  - final camera matrix
- First own recording (`dev/camera-pl1`) failed: the game died after boot (another workstream's
  `stop` hit this game, see docs/log/port-swing.md). The union spec used by `port-swing` included
  camera.spec, so `dev/port-swing-miles1` (low_swings.pad, 4770 frames) has the camera hooks of that
  time.
- Results on `dev/port-swing-miles1` (checks = calls, each compares the whole 0x308-byte module):

  | function | checks | mismatches |
  |---|---|---|
  | swingcam_fov 0xf75120 | 2728 | 0 |
  | swingcam_x 0xf76160 | 2728 | 0 |
  | swingcam_y 0xf76630 | 2728 | 0 |
  | swingcam_z 0xf76cf0 | 2728 | 0 |
  | swingcam_roll 0xf75c60 | 2728 | 0 |
  | swingcam_pitch 0xf75470 | 2728 | 291 (follow-active query not recorded; all match with the right value) |
  | swingcam_blend 0xf73510 | 5456 | 0 |
  | swingcam_base 0xf77810 | 2728 | 216 (all airborne sub-state, not ported) |

- Constants are taken from the binary's bits (several decimal renderings in the disassembly listing
  round to a different float).
- Added hooks: `cam_follow_active` 0x105e120, `swingcam_pclamp` 0xf739a0, `statevalue_set` 0x3676910,
  clock dump `time` on `swingcam`. Also mid-function hooks inside 0x3345800 (`mover_gate`, `mover_act_x`,
  `mover_act_y`, `mover_inv`) and the `g` globals dump on `mover_input`.
- Recorded `dev/camera-stick1` (camera_stick.pad, Miles, midtown; 1975 frames). Results:

  | function | checks | mismatches |
  |---|---|---|
  | swingcam_fov / x / y / z / pitch / roll | 1310 each | 0 |
  | swingcam_blend | 2620 | 0 |
  | swingcam_base | 1310 | 339 (all airborne, not ported) |
  | mover_input 0x3345800 | 1976 | 0 (snap global taken as set; `g` dump not in this session) |

- Pad to action value on `dev/camera-stick1`, from the same frame's pad record:

  | right stick | action value |
  |---|---|
  | 4000 to 12000 | 0 |
  | 16000 | 0.0994347 |
  | 20000 | 0.359008 |
  | 24000 | 0.618581 |
  | 32767 | 1 |
  | (20000, 20000) | 0.577029 each |

  X is negated. The single-axis values fit the radial deadzone 8689/32767 followed by (v - 0.24) / 0.64.

- 21:10: ported the mover step 0x3345550 (`FollowCameraMover_Step`), the concrete mover passes 0x9999c0 /
  0x999a50 (`FollowCameraMover_FrameA/B`, camera matrix and lens FOV), the FollowController blends
  0xf7e8c0 / 0xf7fe80 and output 0xf7be60 / 0xf7c1c0. Tests camera_step, camera_frame and camera_ctrl
  written; shared input builders in tests/camera/inputs.h. Spec hooks added for the mover passes, the basis
  quaternion, the gyro gate, the FOV setter, the FollowController and the camera queries 0x105e270 /
  0x105e100; all go into dev4.
- 21:25: ported SwingCam::Update 0xf74650 (`SwingCam_Update`) and FollowController::Update 0xf7ee30
  (`FollowController_Update`, mode / override selection as host results). Tests `swingcam_update`
  (camera_swingcam) and `ctrl_update` (camera_ctrl). Hooks added for their engine reads: swingcam_states,
  swingcam_vel, swingcam_h120, swingcam_camq, fc_load, fc_pos, fc_b170, fc_dc8.
- 22:40: ported mode 1 / 2 / 6-7 modules, pivot modes 1, 2, 5, blend spring constants from the mode
  selection, wingsuit glide X / roll. dev6 (1998 frames): all tests 0 mismatches except the calls without
  hooks recorded later. dev7 (1976 frames): every camera test 0 mismatches (see Handoff). Tests fail fast
  with the hook name when a nested call that the ported path needs is missing (`Hook::need`).
- 23:20: ported mode 3 0xf7b800 and the mover recenter 0x3347250 (ForceLookSettings rates). dev8
  (peter_tower, high_swings.pad, 3483 frames, Peter): every camera test 0 mismatches (113 mode 6 calls; no
  wall crawl or perch happened). Recenter hook in the dev spec: returned false on all 7457 frames of
  dev6-dev8, so the recenter port is untested. m3_ok / m3_pos moved into camera.spec (ab51ad4). The test
  set run of 22:34 failed (abilities_ground: no SwingCorner); the harness loop restarted it at 22:58 with
  the camera hooks except m3_*. Queued dev9 (peter_zip_wings.pad: wall crawl, perch, beams, wingsuit).
- 23:10-23:40: abilities_ground (test set 22:58) fixes: stick config curve refresh copies the curve string
  pointers (host input `curve_str`); ForceLookSettings rates as a struct; frozen blends skip their query;
  pre-state ctrl.src / module normalized in the ctrl tests; plain FollowModifierTargetFacing components
  (vtable 0x5380c48) in the modifier list; mode 0xf ported (0xf71040 block blend with the AimMode config,
  dt from the UI clock 0xc10e700); collision probe line clamp ported (coll_query `line` dump, 0x210 bytes).
- 23:45: TargetFacing type 8 (0x9ae260 case 0x9aedc1, 0x9ad8a0) and the end speed of 0x9af8d0 ported;
  Wine/musl asinf in port/camera/wine_asinf.c. Hooks tf8_pos (0x9aedf6: bone position, object matrix) and
  mod_tfacing `gdt`. No regressions on dev8 / corners_turns (tfacing 9381 / 8370 checks, 0 mismatches).
- 23:55: end speed of 0x9af8d0 checked on the 23 type 8 calls of abilities_ground (mod_tf_move pre / post,
  dt from the `coll` hook's gdt of the same frame, frame counter from mover_mods): 69 checks (modifier,
  context, result), 0 mismatches, nonzero end speeds. In that session every type 8 offset, ramp, align and
  keep_up is off, so the target point is the bone position; the type 8 target step itself needs the object
  matrix (all modifiers of the mover share the holder `+0x10`, the Follower's target object) from tf8_pos.
  TargetFacing types in testset.new so far: Follower 0, TargetSettle 1, plain 8 (abilities_ground only).
- 00:10: dev9 recorded (4009 frames): every camera test 0 mismatches (see Handoff). testset.new low_swings
  and peter_zip_wings: all tests pass except the two that need `line`.
- 00:30: testset.new point_launch (pivot mode 5 now verified: 75 calls, ctrl_pivot 3506 checks), swing_dive,
  swing_hang, swing_jump_chain, swing_walls: every test 0 mismatches except camera_position / camera_frame
  (no `line` dump in this run).

### 2026-10-02

- 04:05: ported the hero camera target (HeroCameraManager 0x1064220 with 0x1064e60 / 0x1063c60 / 0x105d2e0, and
  the setter 0x1061090) in port/camera/hero_target.cpp; RE in swing-camera.md 5d. camera_target_oracle runs the
  exe's functions on random states: 1,000,000 updates and 250,000 setter calls, 0 mismatches over cm and the
  component (NaN sign included; the arithmetic uses sf in the original's operand order). Not yet in HostCamera.
- 04:50: the target producer on the host: HostCamera owns cm+0x80..+0x18c (managerBytes(), where the hero states
  write the velocity override), the yaw and the CameraTargetManual; targetFrame() runs before update() (0x10665a0
  order), targetAt() is 0x1061090, targetEnd() is BatchC. GtaCameraWorld reads the hero mover image; CameraHero
  xform / targetTurn removed (ported.cpp's stand-in `h.xform = h.actor`). Camera tuning TCT3 (+ target start;
  data/scratch/camera-port/camera.tct, same sources as TCT2 plus point_launch, only the magic differs in the shared
  part). camera_host on web_wings, high_swings, corners_turns: 0 mismatches in both passes (the test injects the
  recorded component, as before). Hook ct_update (camera.spec) for a recorded check. Survey of cam_update
  post-states and the fc_pivot_m check in swing-camera.md 5d / 5b.
- 06:10: writers of the target mode cm+0x80 from a hardware watch (dev/camwatch-mode, corners_turns, 223 writes):
  HeroCameraManager vf34 0x1058d10 at every hero state change before the OnEnter (mode 0 / 1 by mover +0x45c), the
  Jump OnEnter (3), CameraEnter (1), WallRunBase (1), the zip entry effects (3), the zip exit vf21 (1),
  ScaledAnimToPoint (3). Hosted through CameraTargetCalls: vf34 before the air / swing / zip / sling / crest /
  launch / wall run / kick / glide OnEnters, the Jump OnEnter's mode and 0x1061090, the crest CameraHold, the zip
  mode 3 (the zip's cm+0xd4 / mode reads now come from the target) and exit mode 1, CameraEnter's mode 1.
- 07:20: camera_host GTA pass on air_tricks (35 frames from 11896, follow_active 0 vs 1): the wall-run aim at 11873
  is made while the combat camera runs (mover 0x5380020), so MSM2 puts its TargetSettle on cm+0x1ac and SwingCam
  holds that handle until 11931 while the main camera has no override. The host has no combat camera; at 11896,
  the first frame without one, its SwingCam makes its own aim on the main camera. The GTA pass now leaves out
  frames while SwingCam's recorded handle (h_120) is one taken in a combat frame (was: up to a precomputed handle
  change that ended too early). air_tricks: both passes 0 mismatches. peter_zip_wings 7809 ctrl+0x4b8 (mode 2
  pitch spring velocity, -2.6e-08 vs 0): the camera cut 0x105c0ba runs before the frame's update, and MSM2's cut
  runs the camera-system blend (0x29873f0, 0x35df670) after its snapped update, which moves the matrix the second
  update's mode 2 pitch reads; HostCamera::cut has no blend.
- 08:55: the jump/fall camera held still in tse_game and GTA (sidebyside rt140: 9.9 m from Trevor at 126, 26 m at
  410) because MSM2's per-frame jump camera callback 0x12ec730 / 0x12ec760 was not ported. Ported
  (port/state/jump_camera.cpp; RE in swing-camera.md 5d) with SpringStepV 0x31137f0 and the target offset
  0x105cee0. state_jump_camera_oracle: 1,000,000 calls, 6,942,492 checks, 0 mismatches; 4 of 6 one-line mutations
  fail it (the two that pass are a float equality and a length guard under 3e-8). Hosted as
  AirDriver::cameraCallback before targetFrame; CameraTargetCalls gives the vf36 matrix and cm+0x3e4. tse_game on
  the sidebyside rt140 session (sbs-20261002-083821 start and pad): camera 2.6-4.9 m from Trevor through jump,
  fall, swing, release and fall (2.65 m at 130, 3.83 m at 410); sheet data/scratch/camera-port/vf36/sheet_jc2.png.
  camera_host full test set (main of 06:4x + mine): both passes 0 mismatches except gta_ctrl peter_zip_wings
  4b8 (the cut blend above) and gta_upcheck swing_kick 6062 (up-check ray hit, open).
- 09:55: swing_kick gta_upcheck 6062 fixed. Mode 2 resumed there after 633 frames; MSM2's handle from 5429 was no
  longer live (0x2beead0: the handle's word +2 is the issue frame 0xc10e6f4, compared with the slot in the pool
  .data 0xbea84d0; slot +0xa == 3 is done), so it cast a new ray at this frame's A, while the host read the old
  query at 5429's A. Test set (18 sessions with mode 2): every read 1 frame after its issue uses the query (150),
  the one at 633 frames a new ray, none in between. GtaCameraWorld keeps a query for the next frame only (STAND-IN
  for the pool's slot lifetime). camera_host swing_kick + peter_zip_wings: gta_upcheck 151/0.
- 09:55: hand-over placement on testset/peter_fall_rt140 (place 4308: first hosted frame 9910): gap 1.12 m at the
  placement, 5 cm by 9950, then 0.59 m at 10170 and the maximum 2.4 m / 4.0 deg at 10265-10280 in the jump after
  the release, 350 frames later. Placed vs recorded at 9910: mover +0x2c8, yaw/pitch (< 0.002 rad), pivot_off,
  off_level/off_neg/off_pos (start values vs MSM2's blended ones), blender lag (0.45 m) and up_vel 2.43;
  controller blend block (65 / 1.35 / offsets 0 vs 62.2 / 1.26 / -0.92,-0.18,-4.04). The late gap is state the
  placement leaves different that a later state reads; not located.
- 10:40: hand-over without the cut (user FEEL 09:57). place() puts the controller's blend on a block at GTA's pose
  (GTA's FOV made horizontal, its offset from the pivot in GTA's frame as all three offsets), mode 0 and inited,
  and the first update no longer snaps: mode selection runs 0xf7da10 and the mode's own gain/damp/speed carry the
  camera to the swing block. tse_game on sbs-20261002-093906 rt140 (vf36/ho): camera-to-hero distance 4.12 (GTA)
  -> 4.22 4.34 4.44 4.53 at 93-96, 4.85 by 114 (before: 4.12 -> 4.63 in one frame, FOV 50 -> 39.4 in one frame;
  now 50 -> 39.7 over 22 frames); hero direction turn at 93 3.6 deg (before 9.4). The 2.1 m pull-in at 130 is on
  both builds. camera_host place 4308: gap at 9910 0.10 m (before 1.12), 0.25 m at 9920, late 2.4 m at 10270
  unchanged. Sheet vf36/sheet_ho.png.
- 11:55: the host swing camera never turned (its rotation stayed at the hand-over's on every frame; sidebyside
  10:09 pitch -3 on every row). Two causes. (1) The Follower from the tuning held the recording's mover reset
  0x999f60 time (+0x4fc = time + 0.001 = 48.508) as its block time, so on the host clock every frame counted as
  stick input; a Follower made by the settings apply 0x9884b0 has the constructor 0x9aa400's zeros there.
  (2) The tuning's controller is the first update of dev/camera-set7, where the swing module had never run
  (swing_state_time +0xd4 and half of +0x5c..+0x104 NaN); MSM2 clears them on its first activation in a jump
  (camera-set7 3472), the host activates it first in a swing, so `st` stayed NaN and the module never saw the
  swing. camera_tuning now takes the module from its first deactivation. tse_game 093906 rt140 (vf36/ho2):
  pitch in the swing host/MSM2 -15.2/-13.8 at 165, 11.7/10.6 at 210, 23.7/21.3 at 240, 26.0/27.9 at 270,
  1.3/2.6 at 300, fall -4.9/-4.9 at 375; yaw follows the path. Before the swing the host keeps GTA's -3 (MSM2
  -10, the hand-over pose). Sheet vf36/sheet_follow.png. camera_host test set with the new tuning: the same
  failures as head with the old one (falls_landings, zip_back gta_ctrl 4b8; peter_zip_wings, web_wings
  host_camq: recorded Followers made at the apply, input time 0).
- 12:40: camera sweeps on the host were rays on the map (World::sweep ignores the radius). Recorded 0x2c00950 hits
  lie up to the radius off the line (r 0.25: 0.234, r 0.15: 0.141; points on the obstacles), so WorldSweeps now
  returns World::capsuleCast's sphere contact plus World::sweep's hit (vehicles). tse_game on 113101 rt140 (GTA
  hand-over pitch -10 like MSM2): jump and fall within 0.1-0.26 m of MSM2's distance, pitch equal. The pull-in at
  131-132 (4.94 -> 2.58 m) is the take-off roof's edge crossing mid-line while he falls 0.4 m per frame (sphere
  and ray hit within 5 cm, frame 39 of the host); Peter's roof edge enters from the camera end (5.23 -> 1.94 over
  135-141). Geometry, not the camera.
- 12:55: attach-port's SprintMount abort (jump camera View, driver +0x368 clear): the exit was MountNext::Ground
  (JumpLand into GTA's ground states), which sets move_ Fall without entering the air driver, and the camera
  block ran the jump callback on the driver image. MSM2's state is JumpLand by the camera update, so no jump
  callback runs on a landing frame; the callback now skips grounded_ frames, as batchFrame does. tse_game
  102.058,-839.029 and 158.174,-768.629 (attach-port run.pad): mount, GTA, jump, fall, no abort (were frame 73/94).
- 13:10: host_camq on web_wings / peter_zip_wings (host's time since input 2.6 s, MSM2 134.6 s): the recorded
  world replayed the Follower API's input-now and enable calls but not the input clear 0x1061950
  (cam_api_inputclear). Its caller is the glide's deploy leveling in 0x143fbe0, 0.2 s after the deploy: TargetSettle
  0x105fce0 slot 0 from the HeroCameraManager vf16 matrix, then 0x1061950, then the deploy shake 0x143dec0. camera_host
  replays the clear: both sessions pass every check in both passes (host_camq 4416/0, gta_camq 3488/0).
  WingsLevelingSettle (port/abilities/web_wings.cpp): the flattened camera forward pitched 8 deg about the camera's
  right row, rates 1200/225/400 scaled by min(max(angle to the forward * 2/pi, 0.1), 1), tolerance 1, flags 0xc.
  abilities_wings_leveling: the 3 recorded requests (web_wings 2, peter_zip_wings 1) byte-equal; a 1201 mutant fails.
  Hosted: HostWings DeployLeveling -> WingsHost::cameraLeveling -> HostCamera settleSlot(0) + followerInputClear;
  camera_host's GTA pass hosts the call from the host camera's matrix. The deploy shake stays a STAND-IN.

## 10-02 13:55 hand-back ease and the launch exit camera (user 13:05 items 5 and 11)

- Hand-back (Host::exit, 30aa1d63): demo30 cut 2.1 m at 4079 and 1.9 m at 4964 because exit switched
  RENDER_SCRIPT_CAMS off without an ease and set the gameplay pitch to 0. Now the gameplay camera gets the
  traversal camera's heading and pitch and RENDER_SCRIPT_CAMS(false, true, 1000) eases from the script camera
  (kept alive 1 s, then destroyed; a re-entry ends it first). Host::seed and enter read
  GET_FINAL_RENDERED_CAM_* so an entry during the ease starts from the camera on screen.
- Launch OnExit 0x13a6ba0 (625b096a): ExitFxQ::CameraManager was false, so the whole camera block was skipped:
  the flight shake (F37c[0]) was never stopped and forced mode slot 1 (cm+0x790 = ctrl+0x3e8) never cleared.
  Disassembled: 0xf73880 SwingCam +0x108 &= ~0xc; 0xf73920 SwingCam +0x220..+0x22c = 0; 0xf714b0 / 0xf71630
  module 0x4c0 +0xe7 / +0xeb = 0; +0x830..+0x83b is ctrl+0x488 m2_b_local. All on HostCamera through LaunchHost.
  0xf7e040 (+0x3a8 bit 2, the zip-to-wall driver's) throws; TrackerPerch (0xf329e0, 0xf32d20) is a STAND-IN.
- falls_landings gta_ctrl 4b8 at 6637 / 6780 (mode 2 pitch spring velocity): the host camera matrix the mode 2
  module copies (vf 0x78 0x1058fd0 = vf16 rows) differs from MSM2's by 1-3 ulps in 6-9 words on those frames (and
  at 5835, where the spring does not show it). Open; the source of MSM2's last-ulp difference is not found.

## 10-02 14:35 air dive camera (user 13:05 item 11, "falls off screen, the camera catches up at the web fire")

- demo30 5102-5139: the camera stopped at z 78.04 while the hero dived 17 m (pitch frozen, 21.8 m, hero 55 deg
  off the view axis), then cut 16.8 -> 5.2 m at the swing. FallOnEnter sets target mode 3 / release 2 and the jump
  callback moves its point; HeroStateAirDiveLocal (vf10 0x119f2a0, HeroSimpleMotion) registers no callback, and the
  host's dive entry skipped the HTM state change 0x11396f0 that turns release 2 into mode 0 (follow the mover).
  10f31dad calls it at both dive entries. AirTrick2 (vf10 0x12c3b60 -> 0x12e7c20) and MeleeAir (0x12e7c20) share
  the jump callback (vf43/vf44 0x12ec730/0x12ec760), so the host now runs it for them too.
- tse_game from demo30's spot (data/scratch/camera-port/dive/run_air.py: rt140 takeoff request at row 5, RT held):
  head airdive 41-69 camera z 83.1 fixed, 18.4 m, 48 deg off axis, 16.4 -> 4.5 m at the swing (89); 10f31dad 5.2 m,
  6-7 deg throughout. No-dive rt140 run: same camera as head within 3 cm.

## 10-02 15:00 wall-run camera calls on HostCamera (for swing-port's msm2host/wallrun_*.cpp)

cm = [cache+0x108]. Hosted, with the HostCamera call:
- +0x80 / +0x84 (TopMount, RangedEntry CameraEnter, AnimTo CameraFollow 3/2, CameraHold 1/2): targetMode(mode, release).
- +0xd0 |= 0xa0 / &= 0x5f: targetState().src.flags.
- +0x3a8 0xf7bfc0(1) (RangedEntry CameraExit): clearMode(1).
- 0x1061090(cm, 0, &p, flags) (CameraFollow 0x18, CameraMove 0): targetAt(0, p, flags, world).
- 0x105f0e0(cm, -1, 0) after AnimTo CameraMove (host camera active): reset(world).
- 0x105fce0(cm, &out, 0, &hint) (CornerHook / CornerSling CameraHint): WallRunCornerCameraHint is a
  cam::CameraSettleDesc (dir, acc 180, dec 90, vmax 120, tolerance 3, ..., flags 0xc, mode 0): settleSlot(0, desc, time).
- AnimTo CameraEnter's SwingCam calls: 0xf74590(sc, 0) is controller().swingcam.aim_height_on = 0, 0xf745a0(sc, 40)
  is air_dist_ovr = clamp(40, 2, 90) (-1 when negative).
- cm+0x1f0 (AnimTo CameraPosition): targetLastPos(). cm+0x130 (CameraPivot), +0x13c Vec3 and u16 +0x148
  (CameraBack, CameraHintClear +0x13c..+0x147): managerBytes() at those offsets.
- vf+0x120 0x1059a40 -> +0x30 (AnimEntry CameraPoint): row 3 of target().mat (the CameraTargetManual matrix).
- vf+0x80 0x1059030 HeroCameraManager_GetCurrentMatrix (CornerHook CameraMatrix): matrix().
- cm+0xe64 (CornerHook / CornerSling CameraCorner) is SwingCam +0x1cc (cm+0xc98): controller().swingcam.aim_off = on
  (SwingCam's update skips the aim context with it).
[cache+0x180] is a segmented meter 0x10ece70 (swing-port 17:30), not a camera. The AnimTo camera curve
(0x2cf5d60 / 0x2cf5f70) is hosted by swing-port since 3423d8eb. CornerSling's CameraFov is the traversal config
+0x1fb4, not a camera read.

## 10-02 15:30 MSM2's frame clock on the host (user 13:05 item 5, in-traversal camera steps)

- land4-20261002-143108: the 30 large camera-to-hero offset steps sit on GTA frame-time hitches (dt 0.018 ->
  0.0667 -> 0.020). The hero moves v * 0.0667 that frame; the camera's vertical follow in the fall
  (JumpCamera_Update: the mover's frame displacement actorDelta - pub178, which the host's mover step at the start
  of the frame wrote with the last frame's dt, then a spring for the rest) moves by the last frame's, and catches
  up the next frame. tse_game with 66.7 ms rows at 60/100/140 (dive/run_hitch.py): offset steps 0.84 / 1.67 m.
- MSM2 never feeds that: its game dt (0xc10e6e8) is its frame clock 0x315af50, the mean of the last 6 QPC frame
  intervals capped at 1/15 s (testset/high_swings: a 424 ms stall moves dt 0.0342 -> 0.0385; largest dt change
  0.008 per frame; n = 6 fits to 0.1 ms). frameclock.h ports it and Host::tick steps the traversal with it
  (pad scripts keep MSM2's recorded dt). Same tse_game run with the clock's dts: 0.14 / 0.30 m.
- demo.csv's cam_* (GET_FINAL_RENDERED_CAM_*, read in logTick after the host step) are the last rendered frame's
  camera, one row behind x/y/z: rt140 sbs cam_dist error vs MSM2 0.31 m with the same row, 0.15 m with the next.

## 10-02 16:05 camera_host on testset.1002-1507, the shake on the camera actor matrix

- zip_back and falls_landings (the 4b8 failures on the 10:15 set) pass every check on the 15:07 set (host_ctrl
  4,305 / gta_ctrl 3,893 in zip_back). Full-set run: data/scratch/camera-port/full.out.
- camera_host's fx_moved (effect calls whose transform changed outside the hooked camera): on swing_launch 232
  frames, rotation only, mean 0.04 deg, max 0.19 deg, no translation, before fx_roll. The effects' m is the camera
  actor's transform ([[c+0x10]]), so in MSM2 the camera-system shake (manager 0x2987820, Envelope on camera node
  +0xc) rotates the actor matrix itself before the roll / pitch effects; the host shakes a copy after them
  (Ported::cameraFrame, shakes_.update on cam_). Both passes sync the matrix there, so no check sees it; it is the
  likely source of the take-dependent 1-3 ulp mode 2 reads (4b8).

## 10-02 15:50 wall run camera calls on HostCamera (766511c8)

- wallrun.cpp: CameraEnterFlags (base, ToLedge, Idle) = +0xd0 |= 0x80, mode 1, release 2; CameraPush = +0x13c back,
  u16 +0x148 0; CameraSetE64 / CameraClearE64 = SwingCam aim_off 1 / 0; CameraJumpEnter = aim_height_on 0, +0x13c =
  0x105cee0 (HeroCameraTarget_Offset with the target matrix), +0x148 1; CameraJumpExit = aim_height_on 1, +0x13c..+0x147
  0; CameraExit = flags &= 0x5f, +0x13c..+0x147 0; ToLedge CameraHint = target at(target, 0) + back; CameraHintClear;
  CameraPoint = row 3 of the target matrix (vf36), was the camera's position.
- 0x1060790(cm, &v) writes the camera mover (FollowCameraMover of the actor cm+0x1a8) +0x240..+0x248. Only mover vf12
  0x999960 -> 0x3344360 reads and clears it; vf12 takes a previous camera and an activation desc (+0x70 flags), the
  camera-system activation, which the host never runs. So CameraEnter's request has no effect while the hero camera
  stays active, and CameraExit's zero request clears it: hosted as nothing.
- LaneCamera / CameraEnter stay on WallRunFrame::camera (= HostCamera::matrix() in Ported; wallrun_host's HeroCamera
  matrix is the tuning's start camera, not the frame's kCamera, so reading it there turns the runs sideways).
- wallrun_host 104 checks, 0 mismatches (same output as main).
- Full camera_host on testset.1002-1507 (head 1b2cc83e), 13 sessions so far: every host_* pass; gta_ctrl fails 1 frame
  in air_tricks (5439: the mode 2 block heights 0.75 vs 0.7514 and m2_w2 / m2_w2_vel). Mode 2's down weight needs
  the camera pitch > 0 from HostCamera::matrix(). Cause (found later, not the shake): HeroStateWallCrawlEnter's
  camera cut 0x105bf70 queues a camera-system activation (0x35df670); the mover's vf12 0x3344360 then levels the
  camera matrix before the next FollowController update. camera_host gives that update the next mover pass's
  matrix (bc274f1a); air_tricks and falls_landings then pass.

## 10-02 16:30 the host camera's Follower at the start (abilities 16:03, dev/peter_slingshot jump/fall yaw)

- tse_game's camera had no Follower all run: HostCamera creates it only in apply() (0x9884b0 with
  VelocityFollowData.Enabled), and the start asset (camera.tct4 asset 0, Enabled 1) is never applied on the host.
  GtaCameraWorld::start now creates it as that apply does (constructor input / block time 0, ApplySettings).
- With it the Follower waited 4 s (post_input_delay) from the traversal start. MSM2's last camera input there is
  at 122.40 s, the session starts at 148.48 s (26.08 s idle). Seed::cameraIdle (s since the right stick, the 1e-4
  threshold of 0x9aa660) dates the Follower's input / block time at place(): GTA host from its pad, tse_game from
  --camera-idle S plus its pad script.
- Trial with --camera-idle 26.08: host camera yaw turns -23.9 deg over frames 108-216 (was 0); MSM2's turns -19.3
  (120.03 -> 100.73), same shape. The host lands 2.1 m off MSM2, and camera_host's free run of the same code on
  MSM2's inputs matches to 0.05 deg, so the rest is the trajectory. wallrun_host unchanged (104 checks, 0 mismatches).

## 10-02 17:35 wall crawl camera calls (perch-issue 16:25), FollowController pivot setters

- Ported the pivot block setters (+0xdfc..+0xe3b): 0xf7de20 PivotUp, 0xf7e5f0 PivotPoint, 0xf7dfa0 / 0xf7e040
  PivotRelease, 0xf7e220 PivotFromWorld (the world matrix is vf36 0x1059a40 with flag 1: the target matrix with the
  camera actor's blender position as translation, 0x3333780); 0xf7dee0 freeze = +0xec1. Blender 0x33341a0 Hold /
  0x33336a0 HoldRelease. camera_host check `pivot` replays each recorded call on the host camera and compares the
  0x40 bytes from +0xdfc (+0xe40..+0xe50 are not written by the setters).
- Wall crawl states call them as the exe does: Enter (pivot up, target mode 3/2, target at 0x24, force mode 2/1;
  exit: follower on, pitch limits), Move/Base and CrawlExit (pivot release), ToStand, ToFall (pivot point, hold 0.33,
  callback 0x1400480: snap, camera point capped at hero + config +0x34, pivot point; exit: hold release, catchup
  0.1/1.0), ToJump (pivot point, freeze, snap, callback 0x14021a0 snap; exit: pivot from world, catchup 0.05/0.45),
  ToWallRun (+0xd0 |= 0x80, mode 1/2, pivot from world), FromWallRun, Corner exit (release -1/-30/1.5, inside:
  next blend 0.1 s). Callbacks run from Ported's camera frame before the target update (0x10665a0 order).
- STAND-IN: 0x105c2e0 (camera-system reactivation), Corner's callback 0x13e0010 -> 0x13e0020. (Enter's cut is
  hosted since the cut blend entry below.)
- 0x1060f20 (ToJump exit) only delays the camera choice 0x1065590, which the host does not run: hosted as nothing.
- tse_game street pad (perch-issue overhang.pad, start 125.5,-887.5,48.5 h160, --camera 10.8 143.4), head vs this:
  same states and hero positions; in the crawl the eye sits 2.85-3.0 m from the hero (head 2.5); MSM2
  corners_turns 4231-4260 crawl from a wall run: 3.0 m. Entry frame eye step 0.36 m (head 0.18). Sheet
  data/scratch/camera-port/crawl_cam_sheet.jpg. wallcrawl_host 46/0 (now with a hero camera), wallrun_host pass.

## 10-02 Wall crawl Corner camera callback 0x13e0010 -> 0x13e0020

- Port `port/wallcrawl/corner_camera.cpp` (msm2/wallcrawl_corner_camera.h). First call (driver +0x204 bit 1
  clear): up0 = row 1 of the follow mover's basis (0x13dc6a0 -> 0x3346a40, mover +0x21c), up = (0,1,0) unless a
  camera-up volume (0x13dfdd0, [cache+0x2f8]) at the target pose replaces it; inside: cm +0xcc = 0.05, mode (3, 2);
  bit 3 when up0.up < 0.99; +0x1e8 = row 2 of the current camera matrix (cm vf 0x78 0x1058fd0 = 3x3 of vf16
  0x1059030), so perch-issue's `camUp` is the first-call camera forward; bit 4 = 0x144eba0(target row 1, up);
  +0x1f4 = the target row 2 or -row 1 flattened onto up (bit 6 for row 2); roof: 0xf7df50(ctrl, 1, 1).
- Every call: bit 2 |= camera stick (cm vf 0xb0 0x1059910 = 0x348a6b0 on 0x5404c1eb / 0x2303f17d) >= 0.04, sticky;
  both directions carried by the mover's rider (0x3533ae0); t = time / min(len, end +0x28c), eased 4t^3 / mirror;
  inside: point A (0x1061090 flags 0) moves from the start to the target position, the part along the start up by
  t^2; pivot up (0xf7de20) = SlerpDir(start row 1, target row 1); recenter request (0x1060da0 -> mover +0x24c) =
  SlerpDir(+0x1e8, +0x1f4) when bit 3, or not bit 4, or (no stick and the hero camera not current).
- NaN: five projection sites order their products, sums and k*u differently; the oracle compares bytes, so the
  port spells each through `sf` (`Flat` flags) and two compares use !(x >= c) (vcomiss + jb / cmovb).
- Oracle `wallcrawl_corner_camera_oracle` (0x13e0010 from the exe, callees stubbed, vf 0x78 / 0xb0 fake vtable):
  1,000,000 cases (2,000,046 calls, 800,030 first calls, 1,000,533 CameraAt, 1,505,396 Recenter), 18,292,558
  checks, 0 mismatches; ctest runs 200,000.
- Host (`wallcrawl.cpp` CornerCameraW): current camera true, up0 from HostCamera's mover basis, no camera-up
  volumes in GTA, stick = HostTmInput::cameraStick (shared with TmEnv), rider through HostSurfaces::dir.

## Crawl camera following the climb (perch-issue 18:25, sbs/peter_wallcrawl)

- The crawl host never ran HeroCameraManager vf34 0x1058d10 (HTM 0x11396f0, before each new state's OnEnter):
  release 2 kept Enter's mode 3 point A at the entry point. `Core::enter()` now calls `cameraTarget->stateChange()`.
- `CameraHero::pivotUp` and `crawlNormal` were never set (always world up), so pivot mode 0 / 2 turned the pivot
  to world up on the wall (0.83 m up). The camera frame now reads them from the mover: Norm(+0x60c), +0x600.
- tse_game on peter_wallcrawl, crawl frames: pivot_vec (0, 0.75, 0), pivot - hero 0.75 along the wall normal,
  |offset| 2.52, eye - hero 3.22 m (MSM2 perch-crawl3: 0.75 / 2.51 / 3.2). The csv's 2.29 m is from the ped
  position, not the MSM2 hero. Sheet data/scratch/camera-port/wc_pivot_sheet.jpg.

## 10-02 21:30 crawl Enter camera cut (0x105bf70 push, blend node, mover activation)

- Ported: blend node update 0x2987f60 and MatBlend4 0x311b520 (port/camera/blend.cpp, camera_blend_oracle
  1,000,000 cases / 0), the follow mover activation 0x999960 -> 0x3344360 (port/camera/activate.cpp,
  camera_activate_oracle 300,000 cases / 0; the reset vf 0xf0 and the snap are the caller's).
- Host: HostCamera::cut (controller snap, in the hero update) and cutPush (queues the desc); systemUpdate at the
  end of the camera frame runs the push (activation with the camera's own mover as the previous one, reset
  0x999f60: mod_w, Follower block time and vf 0x98, every TargetFacing-class modifier's vf 0x98; snap through
  GtaCameraWorld::activation), then the blend update with dt. ported.cpp renders view() / viewFov().
- dev/camera-cut1 decides the order: the from node is the previous frame's view, the to node the camera after the
  activation (1.6 m apart), the view does not move on the push frame. Pushing after this frame's camera update
  instead showed a 1.62 m jump at the push frame on tse_game.
- tse_game peter_wallcrawl (sbs config, frames every 3): Enter at 150, eye step 0.012 m at 150, then the view eases
  4.50 -> 2.31 m from the hero over 15 frames (the Enter length), largest step 0.172 m, FOV 39.5 -> 54.5 deg. Before:
  0.82 m jump at 150 and FOV 39.4 -> 40.9 in one frame. Sheet data/scratch/camera-port/wc_cut_sheet.jpg.

## 10-02 22:05 SprintMount / VaultDismount camera calls (06a91537)

The STAND-INs in ported.cpp are replaced by the HeroCameraManager calls on the host camera: enter sets target
source flags |= 0xa0 and target mode 1,2 (no motion) or 3,2 with the target at its last point (flags 0x19); blend is
forceMode(6,1) and controller +0xe4c = rate; exit clears flags to & 0x5f and mode 1; move sets the target and runs
reset 0x105f0e0, whose mover reset 0x99a5c0 (vf 0xf0) is now hosted instead of throwing; collision drives
CameraHero::collision; facing creates slot 0's settle with the desc of 0x131c7d6 / 0x133e961 and updates its vel_dir.
tse_game, attach-port's rooftop AC unit start (49.492 -805.873 89.7 340, rail.pad): sprint_mount 30-59 in head and
branch, same hero path. Eye step during the mount: branch max 0.122 m (frame 45), head 0.448 m (frames 42-46).
Both cut 0.8 m at the handback to tse_game's on-foot camera (frame 61; tse_game's followCamera, not the hero
camera). Sheet data/scratch/camera-port/sm_mine_sheet.jpg: Trevor runs at the unit, climbs, the camera rises with
him, crouches and stands on top. wallcrawl_host segfaulted on head since 695f0162 (the crawl cut's controller update
read a null tracker in the test's HeroCamera); the helper now holds a zero tracker image.

## 2026-10-02 22:40 Slingshot plant camera (e2daef08)

HeroStateSlingshotPlant's camera calls on the host (swing-camera.md 5e): blend-in of the aim-context block
(camera_slingshotplant_aimcontext.config, TCT5 `sling_cfg`), aim view slot 0, release, blend-out after 0.01 s, the
target blender lead; CameraHold is a no-op (cm+0x310 handle 0 on all 1011 cam_hold calls of dev/camera-sling1).
New hooks in camera.spec: cam_hold, cam_aimblock, cam_e40, cam_aimpush, cam_e40out. tse_game sbs/peter_slingshot,
branch vs head, same state sequence: during the plant the branch FOV holds 50.0-50.4 deg vertical (80 horizontal,
the asset's FieldOfView) and the eye eases 4.11 -> 3.83 m with steps <= 0.013 m; head drops to its ground block
(39.4 vertical) with steps up to 0.10 m. The FOV hardly moves because the GTA handover FOV is already ~79 deg
horizontal; MSM2 starts from its aim camera at 61. Sheet data/scratch/camera-port/sl_mine_sheet.jpg: Trevor stands,
crouches and pulls back with the camera steady behind, launches to the facade and drops down it.

## 2026-10-02 23:25 Impact shakes (29ef56eb)

WallGrasp OnEnter 0x1340f70's camera request is cm vf+0xc0 0x1059ff0 with HeroCameraConfig +0x1b8
(ShakeWebRushLandWall, 0xa37eda1d1357005d; reflect.py HeroCameraConfig) and stopPrev 1, flag 1; PerchEnter's impact
0x134eaa0 is the same call with +0x1a0 ShakeWebRushLandPerch (0xb39ed90b49495a13). Both on HostShakes through a
HostShakes* in WallCrawlFrame / BeamFrame. wallcrawl_host 48/48: the grasp run's camera shakes from its entry frame
(7), the six other runs never. beam_host passes; no PerchEnter scenario shakes because TransitionPerch leaves the
request's impact byte 0 (the shake waits for a hosted caller that sets it).

## 2026-10-03 00:30 Wall crawl exit camera point (7d1ae7e1)

ExitLocalOnEnter 0x1401e30's camera point is CamMatrix x CamOffset: CamOffset = 0xf7c1c0(cam+0x3a8), the
FollowController pivot of the target matrix; CamMatrix = cam vf+0x120 0x1059a40, the CameraTargetManual matrix. ExitW
returned {0,0,0} and the frame camera, so ToJump's pivotPoint/freeze put the camera at the hero. tse_game sbs
peter_wallcrawl: head 2.607 m offset step at 442 (crawl -> jump); branch none above 0.5 m, the camera holds 442-449
(MSM2 also 442-449) and then follows at ~0.12 m/frame (MSM2 0.153). Same state sequence. Still in both: a 2.26 m
pull-in at 151 (fall, 3 frames before the zip). camera_host free on dev/perch-crawl6 has no gap there (0.000 m), so it
comes from the GTA world, most likely camera collision. Sheet data/scratch/camera-port/tj_sheet2.jpg.

## 2026-10-03 02:14 Web zip camera point

The web-zip driver OnEnter 0x1394260 (zip and AutoLaunchSling) registers 0x1396a10 -> vf20 0x1395320, which with
+0x314 (set by the entry effects with camera mode 3) puts the target point on the actor every frame
(0x1061090(cm, 0, actor, 0)). The host left the point where the entry put it, so the camera stayed behind while
Trevor zipped away. tse_game sbs peter_wallcrawl: during the second zip the flat camera distance is 4.89-5.05 m (head
4.96 -> 9.30 m; MSM2 ~5.2 m), max step 0.37 m. Sheet data/scratch/camera-port/zc_sheet.jpg.

## 2026-10-03 02:14 ZipTo point launch camera port

HeroStateZipToPointLaunchLocal / ZipToGroundLocal vf20 0x13a9650, vf21 0x13a7290, vf22 0x13a74c0 (follow), vf23
0x13a8280 (re-aim settle "PointLaunchWindow"), vf24 0x13a8670 / vf25 0x13a87b0 (pivot), vf27 0x13a8a20 (forced mode)
and processor vf+0xa8 0x139b110 in port/camera/launch_camera.cpp. Driver +0x338..+0x36b laid out (CamPoint,
CamOffset, CamVel[2], CamWeight); the constructor 0x1399ae0 and OnEnter leave +0x344..+0x36b alone, so they carry
over between launches. launch_camera_oracle: 100k cases (vf20 30k, vf21 70k, 28k flying, 5.5k re-aims, 13k floor
sweeps) + 25k vf+0xa8, 0 mismatches; mutations of the 3.75 limit, a settle constant and the lag exponent caught.
vf20 runs after OnEnter, before the camera update (testset/point_launch 185; the callback 0x13a9610 runs inside
that frame's camera update, before the target update).

## 2026-10-03 02:31 charge_jump hand-over camera step

sbs-20261003-004239 row 223 (GTA idle -> hosted HeroStateJump at 58 m/s): feelcheck cut_excess 1.78 m. MSM2's own
camera does the same: dev/peter_charge_jump takeoff frame 4389, eye y +1.37, +3.24, +3.55 m (host hcam z +1.32,
+3.18, +3.49) while the hero moves +2.96, +3.04. The export hero position (sbs_host.msm2_export) is the position before
the frame's move: over the whole recording eye[f] - hero[f+1] has offset steps p99 0.49 m / mean 0.039 against
0.93 / 0.065 for eye[f] - hero[f], and at the takeoff the eye rises a frame before the exported hero. msm2_limits.json
pairs eye[f] with hero[f]. Handed to gta-host (msm2limits.py) and sidebyside.

## 2026-10-03 11:12 Codex resume: launch camera hosting and roof collision diagnosis

Preserved Cursor WIP 32ce96e0 was clean. Queued through tools/merge.sh after reviewing the patch; rebase
4e04b1bb merged at e402d3f3. Tests used that exact published build, not the interrupted private build.
launch_camera_oracle: 9,909,334 checks / 0; launch_host: 1294 scenarios, all end in the requested launch jump,
state bytes equal over two runs, 54,794 frames drawing ropes; perch_host and wallcrawl_host pass. The camera
host's existing air_tricks regression on testset.1002-1507 now passes all 36 counters (host_ctrl 3118,
gta_ctrl 2306; the saved run11 failure at 5439 is absent). Logs resumed_checks.log and air_tricks.log under
 data/scratch/camera-port.

For the old failing side-by-sides, collision_run.py reconstructs the engine start from each saved session,
uses its original play pad (including dt), and reads the first JumpEnter request/forward from its answers.bin
(these records already use script rows; entry is the snapshot's takeoff_seed_row). GDB traces
CameraCollisionLine_Query and WorldSweeps::sweep on the published binary. In a second run only, GDB sets
the camera query config's enabled byte to zero; no source or production configuration changes.

- sbs-20261002-215521/peter_swing_launch: row142 offset step 1.668 m (GTA 1.659), 0.024 m without camera
  collision. At row141 the 0.25 m sweep hits the roof, but the 0.15 m limit sweep misses: limit 4.017 m.
  At row142 the limit sweep hits (MSM2 axes 489.463,38.084,917.564), limit 1.975 m. The port's hard
  collision limit pulls the eye inward when the roof enters that narrower sweep.
- sbs-20261003-002051/peter_wallrun_side: row150 offset step 1.039 m (GTA 1.040), 0.116 m without camera
  collision. The same transition from a missing 0.15 m limit sweep at149 to a roof hit at150
  (134.592,89.531,832.280) changes limit 4.290 -> 2.782 m.

Traces/output: data/scratch/camera-port/{peter_swing_launch,peter_wallrun_side}_{normal,no_collision}/.
The handoff to sidebyside/gta-host asks that seeded spot searches retain the camera geometry check. Do not
change the exact collision response to make these city spots pass.

Diagnostic resumed_launch on the current unseeded config: inspected 9-frame contact.jpg (rows0,60,80,
100,120,140,160,180,200). Trevor stands on the roof, jumps, falls to the street, then starts a point launch.
It has no matched swing segment and an on-foot camera stand-in; no READY or user-facing demo is claimed.

## 10-03 11:26 GTA camera capture boundary

- Old cam_step original replay stops at 1d119f (an array grow's 18b0 allocation). Its missing page is
  .data RVA 29b1000, not another module's allocator code as the first board diagnosis said.
- Fresh cam_step_1003, gta5b gamescope 397797, stopped correctly and unlocked after capture failed at
  701cc6 (external input object's vf2). Input recording and six shots exist, no post.bin. Inspected
  data/scratch/camera-port/gta-camera-sheet.jpg: Trevor stands in underwear, camera yaws/pitches, then walks.
  This is capture evidence, not a render or a READY candidate. Log gta-camera-take.log beside the sheet.
- Cause: camera_replay resolved vf2 once in Call.setup against an empty pre.bin. Lazy fetch subsequently added
  object/vtable pages, but the patch was never installed. Call.placed now walks the mapped chain as pages arrive
  and changes vf2's slot to the recorded-answer host function, without modifying external module code. A successful
  heap fetch now marks g_prePages and runs Call.placed, like the existing .data fetch path.
- gta_camera_session accepts --name, refuses to overwrite an existing rec.bin, saves six shots, and accepts a lock
  already held by camera-port. py_compile and diff-check pass. Shared-head build and fresh capture follow.
