# port-camera log

## Handoff

State (2026-09-30, 23:20). Per-frame camera pipeline and where each piece stands.

1. SwingCam::Update 0xf74650 (FollowController+0x8f0) fills the mode 8 camera block. Ported: update, FOV,
   X (incl. wingsuit glide 0xf763c8 branch, hook swx_glide), Y, Z, pitch, roll (incl. wingsuit glide branch),
   blend, BaseOffset (standard, wingsuit, airborne 0xf78a50 / 0xf785d0 / 0xf77ad0, StateValue actor clock).
   Not ported: active slipstream blend.
2. FollowController (HeroCameraManager+0x3a8) update 0xf7ee30, `FollowController_Update`. Ported: timers,
   mode change, override change, all modules' inactive paths, SwingCam (mode 8), mode 1 0xf72ea0, mode 2
   0xf7a640 (wall crawl), mode 3 0xf7b800 (perch), modes 6 / 7 0xf71640, PivotVec 0xf7f790 modes 0 to 3 and 5, Blend, Output (pivot
   0xf7c1c0 incl. mode 5). Host results: mode selection 0xf7cd10 and override selection 0xf7d710
   (`FollowModeSelect`, `FollowOverrideSelect`), world queries of the modules (Mode2Game, Mode3Game, Mode6Game).
   Aborting: modules 0xb, 0xf, 0x18 to 0x1b while active; the override path of 0xf7fe80.
3. FollowCameraMover FrameA 0x9999c0 / FrameB 0x999a50, ported for the recorded paths, incl. the recenter
   0x3347250 (untested: no recorded request yet). Aborting: up change 0x99ab50, gyro vf 0x90, the FOV component at mv+0x3d4, the rotation
   limiter, TargetFacing target types other than 0 / 1.

Results, `dev/camera-dev7` (1976 frames, Miles, midtown, camera_stick.pad): every camera test 0
mismatches: ctrl_update 1982, ctrl_pivot 1982, ctrl_blend / fov 1982, ctrl_mover 1976, ctrl_blockcfg 690,
chain_update 1982 (port state carried over the whole session), chain_fov 1982, chain_mover 1976, all
swingcam / mover / frame / modifier tests. dev7 has 324 mode 6 calls and no wall crawl; mode 2 is only
checked on dev6 without its hooks, so it is untested until the test set arrives. Pivot mode 5, mode 3 and the
wingsuit glide branches are untested for the same reason.

Old test set (data/recordings/testset, 19:54 spec, lacks most camera hooks): camera_swingcam no longer
aborts; all its mismatches are calls counted as unported for missing hooks (4657 airborne base calls,
566 glide X / roll calls). The other tests report "no ... hooks in this session" there.

Test set: the run of 22:34 failed (abilities_ground, another workstream's session); the harness loop
(`record_testset.py --loop`) started a new run at 22:58 (data/recordings/testset.new) with every camera hook
except m3_ok / m3_pos, which were committed to camera.spec at 23:20 and go into the next run. When it is
done, run every camera test on it (default session list tests/testset.txt).
dev8 (peter_tower, high_swings.pad, 3483 frames): every camera test 0 mismatches, no wall crawl / perch.
Queued: dev/camera-dev9 (peter_tower, peter_zip_wings.pad) with camera_dev.spec, to check modes 2 / 3,
pivot 5 and the glide branches (log /tmp/camrec-dev9.log).

Lock: port-camera is queued for dev9 (data/tools/camrec.sh).

Next steps:
1. Run all camera tests on the new test set; fix mismatches; port whatever aborts there.
2. The math helpers still local to the camera port: crt_atan2f / crt_acosf (wine_*.c), MulMat3 0x8a2460
   (turn.cpp), AngleProfileStep 0x3112b60 / AngleSpringStep 0x3113380 (targetfacing.cpp).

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
