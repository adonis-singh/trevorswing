# port-camera log

## Handoff

Update 2026-10-01 12:45 (camera-port). Full 09:5x test set (20 sessions, 981c049): all 19 camera tests and
both camera_host passes 0 mismatches (counts in PENDING). Two more GTA-pass fixes: `HostCamera::foreignOverride`
(an override written by a caller the host does not run replaces the host's slot) and `CameraHero::targetTurn`
(CameraTargetManual +0xc4, the per-frame basis turn; identity in the GTA host, writer not found). Next: per-frame
host vs MSM2 camera once a GTA side-by-side run has the cam_* CSV columns; optional: camera shaker, cm+0x1ac
branch, the +0xc4 writer.

Update 2026-10-01 10:30 (camera-port). camera_host GTA pass at 0 mismatches on all 7 testset.new sessions
(ctrl 12,621, b_coll 90,579, b_mods 12,786, fx 110,817 checks; recorded-world pass still 0 everywhere). New GTA
world inputs (docs/re/swing-camera.md 5b): `CameraHero::timeScale` (img+0x9f97430, default 1),
`CameraHero::collision` (CameraCollisionBase +0x74, cleared by HeroStateSprintMount, default true) and the mode
1 target from the tracker charge (+0x2fc while +0x76e bit 0). camera_host replays the WebZip re-aim override
into the host slot and does not host other override callers, combat camera frames or frames whose blender
targets another object. Next: all camera tests on the full set after the swap; per-frame host vs MSM2 camera
(cam_final vs the sbs CSV cam_* columns).

Update 2026-10-01 08:45 (camera-port). Camera tests on the 07:06 re-record (data/recordings/testset.new, 7
sessions: abilities_ground, air_tricks, corners_turns, fall_rt100/130/150n/170): all 19 camera tests 0
mismatches (effects roll 51,735 / pitch 53,763 checks); camera_host recorded-world pass, every host checker 0
on all 7 (ctrl 17,962, b_coll 17,734, b_mods 19,306, fx 157,892 checks). Commit 8086002: (1) the tests take only
mover calls on the hero's FollowCameraMover (vtable 0x537ff18, `camtest::follow_mover_calls`); air_tricks also
runs a Camera2::CombatCameraMover (0x5380020) through the same hooks. (2) `HostCamera::resetInactive(snap, w)`:
camera reset 0x105f0e0 while another camera is active (the combat camera ends) runs FollowController::Update
(dt 0.01, snap when 0x29838f0 of the camera component is 0) before the normal reset. (3) `applyRoll` /
`applyPitch` take the spring gate (false while another camera is active: the springs snap); GTA passes true.
(4) FollowController_Update throws on a missing mode config (the GTA pass reached mode 6 with no config in
abilities_ground). camera_host's GTA pass still has adapter mismatches (air_tricks gta_ctrl 312 / 3482).
Next: all camera tests on the full set after the swap; per-frame host vs MSM2 camera from the sbs CSV columns
(16ca1cd).

Update 2026-10-01 07:55 (camera-port). Camera roll / pitch effects are hosted (9f41fb6): HostCamera owns
CameraRollEffect + CameraPitchEffect (from the tuning; data/gta/tuning/camera.tct regenerated from set7 + set8,
18032 bytes), sets their targets in its update as MSM2 does, and has applyRoll / applyPitch (after frameB) and
removeRoll / removePitch (start of the next frame, before the hero update). camera_host set8: host_fx 57,957
checks 0 mismatches, every other host checker 0 on set7 and set8. Not wired in ported.cpp yet (board 07:50: the
steps for whoever holds ported.cpp). Open: an unhooked writer (camera shake?) rotates the transform between frame
B and the roll apply in 2268 set8 frames (docs/re/swing-camera.md 5b).

Update 2026-10-01 07:50 (camera-port). Override cameras (docs/re/swing-camera.md 5c): port/camera/override.cpp
(8bf9ad0) has `FollowModifierTargetSettle_Create` (0x105fa00 + inits), the FollowController forced mode
0xf7df50 / 0xf7bfc0, SwingCam 0xf745f0 / 0xf745e0 and `WebZip_CameraReaim` (WebZip vf19's re-aim). HostCamera
(6be902e) hosts override slots (`settleSlot`, `clearSlot`) in the mover's modifier list and in follow_active;
`ZipCamera` (f37b0c2, camera_world.h) is what the zip host calls (entry / reaim / exit). Test camera_override:
174 checks, 0 mismatches on the 05:13 set's zip sessions with the ground DefaultPitch (10) from the set7 tuning;
the committed test reads cam_sel and fails on the 05:13 set for that reason only (it lacks the hook); expected to
pass on the re-record. Not wired: zip-port's EntryEffects / exit and ported.cpp's ZipFrame (proposal on the
board 07:45; the forced mode and its clear must land together). dev/camera-set8 is recorded (cm_ovr_ctx, fx_*):
its other override callers are SwingCam's wall-run aim (not hosted) and HeroStateZipJumpStartLocal (0x12f4dcc,
not ported). Next: camera_effects on set8 and the effects in HostCamera; camera tests on the re-recorded set.

Update 2026-10-01 07:00 (camera-port). The host camera drives GTA (b9d9e04): gta/plugin/src/msm2host/ported.cpp
runs `HostCamera` over `GtaCameraWorld` (sweeps: `WorldSweeps`, the nearest hit of `World::sweep`) in
`cameraFrame()` after the hero states; the STAND-IN followCamera and speed FOV are gone. `CameraTurn()` =
`HostCamera::turn()` (vf20); `CameraMatrix()` and the stick direction use last frame's ported camera, as in
MSM2. Swing entry: `enter()` with settingsSwing false, then `update()`. Output FOV: MSM2's lens FOV is
horizontal at 16:9 (test-set fov_set values 55 to 112.5 degrees; 112.5 vertical would be ~139 horizontal), so
the host converts it to GTA's vertical FOV. STAND-INs: the placement at a mode entry (tuning start state turned
to GTA's camera yaw / pitch, blender on the hero at rest, first update with snap), CameraHero.landing (the
host's grounded test), movement component +0x3c4 / +0x304 (zero). The camera world and HostCamera::reset throw
std::runtime_error instead of abort. Evidence: private mingw build of HEAD links TrevorSwingCore.dll; tse_game
swing_street.pad 816 frames without exceptions, camera 3.1 to 4.6 m behind the ped
(data/scratch/camera-port/game1/frames); camera_host set7 unchanged.

Update 2026-10-01 06:40 (camera-port). The GTA camera world is committed (8028320, b681c2f):
gta/plugin/src/msm2host/camera_world.{h,cpp} (`GtaCameraWorld`, `CameraHero`, `CameraTuning`), the tuning file
tool tests/camhost/camera_tuning (wrote data/gta/tuning/camera.tct from dev/camera-set7), and a second pass in
camera_host that drives the host camera from `CameraHero` built from recorded hero values only. Contract and
findings: docs/re/swing-camera.md section 5b. camera_host on dev/camera-set7: recorded-world pass 14 / 14
checkers 0 mismatches. GTA pass, 20713 calls hosted: out_fov 3322/0, a_mv / a_cam / a_fov 3310/0, camq 1711/0,
apply 3322/0, target 3310/0, stick 3310/0. Failing: ctrl 3322/807, follow_active 1711/62, b_mv / b_cam 151,
b_mods 302, b_coll 755.
- The ctrl failures are the effected camera matrix (cm_mat). CameraRollEffect / CameraPitchEffect are ported
  (port/camera/effects.cpp) but untested; hooks fx_* are committed.
- follow_active and frame B fail on the frames where an override camera (FollowModifierTargetFacing in
  cm+0x220) is live, 17 times in set7; the creator is unknown; hooks cm_ovr_tf / cm_ovr are committed.
- Queued: data/scratch/camera-port/rec8.sh records dev/camera-set8 (low_swings pad, specs frame, state,
  state-machine, swing, camera) once it gets the MSM2 lock (log rec8.log; it was 4th in the queue at 06:30).
  Then: test the effects (new tests/camera/camera_effects), host them in HostCamera, find the override camera
  creator and host it.
Until the effects are hosted the roll and pitch effects are missing from the matrix (small roll in swings).

Update 2026-10-01 05:50 (camera-port). Two more engine queries the tests used to replay are ported, so the GTA
host can compute them:
- Collision world query: CameraCollisionLine vf 0x58 0x334bcd0 and the sample pass 0x334c7d0
  (port/camera/collision.cpp, 8bd8a0f). CameraCollision_Update asks a `CollisionQuery`; the tests replay
  coll_query, the GTA host uses `msm2host::WorldCollisionQuery` over `CollisionSweeps`. camera_collquery:
  dev/camera-set6 43,179 checks, dev/camera-set7 46,599 checks (267 soft-geometry hits), 0 mismatches.
- Mode selection 0xf7cd10 and mode change 0xf7da10 (port/camera/modesel.cpp, 64e16c1), now called by
  FollowController_Update (af89bd5; inputs `ModeSelectGame` and `hold`). camera_modesel on set7 9,768 checks 0
  mismatches (54 mode changes). All 19 camera tests and camera_host (14 checks) 0 mismatches on set7; set6 all
  0 before the switch (it lacks the ms_* hooks).
camera.spec gained cq_* (6fa0b86) and ms_* (6ded0a3..323ec07) hooks; the 05:35 test-set re-record (swap ~08:10)
has them. Until then camera_ctrl / camera_chain / camera_host skip sessions without ms_*. dev/camera-set7 lacks
only ms_wpn (weapon vf 0x428; set7 never enters mode 0x14).
Next: the GTA CameraWorld (msm2host) with a camera snapshot tool (configs, assets, stick configs, blend table,
config holder, initial state), then the hookup in swing-host's ported.cpp.

Update 2026-10-01 05:20 (camera-port). HostCamera now also owns the camera's CameraTargetBlender (8d4740a,
7df103c: `targetUpdate()`, `CameraWorld::target`, the blender setters in port/camera/target_blender.cpp), the
mover stick config choice 0x1062c30 (`MoverConfig_Select`, `update()` runs it first; the host hands its
choice to the step, `CameraWorld::stickOverride` for override components) and the camera reset 0x105f0e0
(`reset()`, active-camera case) (073d0a7). camera_host on dev/camera-set3: all 13 checks 0 mismatches,
host_apply 3550/0 with the 23 resets replayed (Hero::HeroStateScaledAnimToLedge, ledge pull-up), host_target
3547/0. set1 all 0; set2 only the 8 cuts (recorded before cam_cut). camera_target on set3 21274/0. Headcheck
PASS 073d0a7. Queued: data/scratch/camera-port/set45.sh records dev/camera-set4 (zip_wall) and set5
(high_swings) with the ctb_s_* setter hooks and mv_sel / mv_cfgswap (log set45.log); then run camera_host
(host_stick check needs mv_sel) and every camera test on them. Build from a HEAD export
(data/scratch/camera-port/head) while the shared tree has others' broken uncommitted files.
Next: the GTA CameraWorld and camera_tuning.py snapshot; the hookup in swing-host's ported.cpp (update,
targetUpdate, frameA, frameB, CameraTurn = turn(), CameraBlendRange / SetCameraBlendRange / TargetBlender on
blender()); camera effects (roll / pitch); the remaining external writes (section 5a).

Update 2026-10-01 03:52 (camera-port). Host camera: gta/plugin/src/msm2host/camera.{h,cpp}, the contract is in
docs/re/swing-camera.md section 5a. HostCamera owns the Follower and the camera settings: the Follower API
(20741f4), and the FollowCameraUserConfig choice and apply (f7472f4: 0x1062ef0, 0x105def0, 0x9ab960; enter()
for CameraEnter). tests/camhost/camera_host on the 01:36 set: with the first version (e404a6b), 0 mismatches
on 18 sessions except zip_wall's 76 perch passes. With the settings version on high_swings + swing_dive, the
mover, matrix, FOV, modifiers and collision all match (8699 passes). 20 controller mismatches, 79 cam_q and the
follow_active failures remain. They are the asset switches (the cam_q differences are exactly
0.25 = the PostInputDelay difference between the swing and airborne assets), which need the new hooks
cam_settings / cam_sel / cam_slot (committed 03:37 and 03:43; in msm2-harness's NEXT re-record).
Queued: data/scratch/camera-port/set1.sh records dev/camera-set1 (high_swings pad) and dev/camera-set2
(zip_wall pad) with those hooks and the camera_api census; it took the MSM2 lock at 03:50 (log set1.log). Then run
`build/tests/camhost/camera_host data/recordings <list>` on them; host_apply checks every asset apply.
Next: camera reset 0x105f0e0; the remaining external writes (section 5a); camera effects; the GTA
CameraWorld; camera_tuning.py; hand-off of the hero-state calls to swing-host.

Update 2026-10-01 03:10 (swarm agent camera-port). Test set of 01:36 (17 sessions, every hook up to then):
every camera test 0 mismatches (cfg, chain, ctrl, follower, mover, mods, stick, step, swingcam, tfacing,
tsettle, turn, frame, position) except zip_wall, the only session with perch (mode 3). Its first perch frame
4502 failed because 0x33435d0 runs the FollowController late update 0xf7f6d0 (mode 3 perch module 0xf7ab40,
Blend, Output) inside the mover pass. Ported in port/camera/late.cpp (`FollowController_LateUpdate`,
`Mode3_LateUpdate`), wired into `FollowCameraMover_Position` (now with dt and lens FOV; `MoverPosGame.hero`
/ `.late`). Hooks fc_late / fc_late80 / fc_late120 / pl_ab / pl_comp / pl_anim / pl_stand (630cf67) are in
the 02:52 re-record; until it is swapped in, camera_position (76) and camera_frame (38 + 38) count zip_wall's
late calls as mismatches. A scratch replay from the post-module controller matched all 76 late calls. Mode 5
late module (+0xd00) aborts (not seen). Next: confirm on the 02:52 set; host camera
(gta/plugin/src/msm2host/camera.*) claimed on the board.

State (2026-09-30, 23:50). Per-frame camera pipeline and where each piece stands.

1. SwingCam::Update 0xf74650 (FollowController+0x8f0) fills the mode 8 camera block. Ported: update, FOV,
   X (incl. wingsuit glide 0xf763c8 branch, hook swx_glide), Y, Z, pitch, roll (incl. wingsuit glide branch),
   blend, BaseOffset (standard, wingsuit, airborne 0xf78a50 / 0xf785d0 / 0xf77ad0, StateValue actor clock).
   Not ported: active slipstream blend.
2. FollowController (HeroCameraManager+0x3a8) update 0xf7ee30, `FollowController_Update`. Ported: timers,
   mode change, override change, all modules' inactive paths, SwingCam (mode 8), mode 1 0xf72ea0, mode 2
   0xf7a640 (wall crawl), mode 3 0xf7b800 (perch), modes 6 / 7 0xf71640, mode 0xf 0xf71040 (AimMode block
   blend, UI clock dt), PivotVec 0xf7f790 modes 0 to 3 and 5, Blend (frozen blends skip their query), Output
   (pivot 0xf7c1c0 incl. mode 5). Host results: mode selection 0xf7cd10 and override selection 0xf7d710
   (`FollowModeSelect`, `FollowOverrideSelect`), world queries of the modules (Mode2Game, Mode3Game,
   Mode6Game), the AimMode config choice (ModeFGame). Aborting: modules 0xb, 0x18 to 0x1b while active; the
   AimMode 0x100000 path 0xf70d40; the override path of 0xf7fe80.
3. FollowCameraMover FrameA 0x9999c0 / FrameB 0x999a50, ported for the recorded paths: stick config curve
   refresh, recenter 0x3347250 (untested: no recorded request yet), collision distance with the probe line
   clamp (`CollisionLine_Clamp`, CameraCollisionLine vf 0x68 0x334c4c0), TargetFacing modifier types 0, 1 and 8 (entity bone target,
   direction 0x9ad8a0 with Wine asinf) and the ProfileStep end speed of types 3-5 / 8. Aborting: up change
   0x99ab50, gyro vf 0x90, the FOV component at mv+0x3d4, the rotation limiter, TargetFacing types 2-7, the
   component weight ramp, 0x9b0010.

Results (00:10):
- dev/camera-dev9 (peter_tower, peter_zip_wings.pad, 4009 frames, has every current hook incl. `line`):
  every camera test 0 mismatches, including camera_position (mover_pos 8018, coll 4009) and camera_frame
  (frame_b 4009, frame_b_coll 4009); 456 wall crawl (mode 2) frames, 94 beam frames, 499 glide calls.
- dev7 / dev8: every camera test 0 mismatches (dev7 lacks `line`: camera_position / camera_frame die).
- Test set run of 22:58 (data/recordings/testset.new, recorded before the line / clock_ui / aim_sel /
  tf8_pos / gdt hooks): corners_turns, fall_rt100 / 130 / 170, falls_landings, high_swings, hitches,
  low_swings (634 wall crawl frames), peter_zip_wings (670 glide calls), point_launch (75 pivot mode 5
  calls), swing_dive (hero ended in the water; harness did not accept it), swing_hang, swing_jump_chain and
  swing_walls pass every test except
  camera_position and camera_frame, which die on the missing `line` dump. abilities_ground had 75 mode 0xf
  mismatches (ctrl_update, chain_update), 46 collision-line mismatches (mover_pos, frame_b) and 23
  TargetFacing type 8 calls; all three are ported and wait for the next run.
- Never recorded yet: perch (mode 3), a recenter request.

Hooks committed after the 22:58 run started (go into the next run): m3_ok / m3_pos, coll_query `line`,
fc_load `clock_ui`, aim_sel, mod_tfacing `gdt`, tf8_pos. `record_testset.py --loop` re-records when the
committed spec differs from the one in testset/summary.json.

Lock: port-camera holds no lock and has nothing queued.

Next steps:
1. Run every camera test on the next test set run (default session list tests/testset.txt) and on dev9;
   fix mismatches; port whatever aborts there.
2. The math helpers still local to the camera port: crt_atan2f / crt_acosf / asinf (wine_*.c), MulMat3
   0x8a2460 (turn.cpp), AngleProfileStep 0x3112b60 / AngleSpringStep 0x3113380 (targetfacing.cpp).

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
  full right stick right gives -1.

## Files

- `port/include/msm2/camera_config.h`: HeroSwingCameraConfig (0x3f8) from reflection, static_asserted.
- `port/camera/gen_layout.py` generates `port/include/msm2/camera_layout.h` (SwingCam module 0x308,
  FollowCameraMover 0x3d8).
- `port/include/msm2/camera.h`, `port/camera/swingcam.cpp`, `port/camera/mover.cpp`: the port.
- `harness/hook/specs/testset/camera.spec`: recording spec (also merged into the test set union).
- `tests/camera/`: differential tests, `camera_stick.pad` (dev pad with partial right stick deflections).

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
