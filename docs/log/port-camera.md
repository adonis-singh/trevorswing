# port-camera log

## Handoff

State (2026-09-30, 22:20). Per-frame camera pipeline and where each piece stands. Results are on
`dev/camera-dev5` (camera_stick.pad, Miles, midtown) unless noted.

1. SwingCam::Update 0xf74650 (FollowController+0x8f0) fills the mode 8 camera block.
   - Ported and bit-exact: update 4661 checks, FOV / X / Y / Z / pitch / roll 1279 each, blend 2558,
     BaseOffset 2558 (standard, wingsuit and the StateValue actor clock 0x28a5340, hooks sv_clk_*).
   - Not ported: the airborne base offset 0xf78a50 / 0xf785d0 / 0xf77ad0 (not reached on dev5), wingsuit
     X / roll branches, active slipstream blend.
2. FollowController (HeroCameraManager+0x3a8) update 0xf7ee30, `FollowController_Update`.
   - Ported: timers, mode change (block 0x170, blend restart, blend spring constants from the mode
     selection), override change, the inactive paths of every module, SwingCam (mode 8), the mode 1
     module 0xf72ea0 (`Mode1_Update`, uses `CamBlock_FromConfig` 0xf7b8b0), PivotVec 0xf7f790 modes 0 to
     3, Blend 0xf7e8c0 + 0xf7fe80, Output 0xf7be60 + 0xf7c1c0.
   - The mode selection 0xf7cd10 and the override selection 0xf7d710 are host results
     (`FollowModeSelect`, `FollowOverrideSelect`).
   - Aborting: the mode 2 module 0xf7a640 (wall crawl), the mode 6 / 7 module 0xf71640 (spawn /
     standing), modules 3, 0xb, 0xf, 0x18 to 0x1b while active, pivot mode 5, the override path of
     0xf7fe80.
   - dev5: ctrl_blend 2103 / 0, ctrl_fov 2103 / 0, ctrl_mover 2097 / 0, ctrl_update 2103 / 916 and
     ctrl_pivot 2103 / 195. All mismatches are unported calls: 224 mode 1 and 87 pivot mode 1 calls without
     the hooks added after dev5, 282 mode 2, 323 mode 6. camera_chain (port state carried frame to frame)
     has the same 916; chain FOV 1187 / 0, chain mover 1182 / 0.
3. FollowCameraMover (vtable 0x537ff18), FrameA 0x9999c0 and FrameB 0x999a50, fully ported for the
   recorded paths; all mover tests 0 mismatches on dev4 / dev5 (stick, turn, integrate, rot, cfg, step,
   frame_a / frame_b, follower, mods, tfacing 2934, tsettle 870, position with collision replayed).
   Aborting: recenter 0x3347250 with a request, up change 0x99ab50, gyro vf 0x90, the FOV component at
   mv+0x3d4, the rotation limiter, TargetFacing target types other than 0 / 1.
4. HeroCameraManager copies the camera matrix to cm+0x1c0.

Recording: `dev/camera-dev6` started 22:10 (lock taken by port-camera, log /tmp/camrec-dev6.log). It adds
the hooks m1_comp, m1_cfg, fc_blockcfg, sv_clk_*, pv_cam1 / pv_cam2 / pv_comp / pv_xf_in / pv_xf. camrec.sh
stops the game and removes the lock itself.

Test set: data/recordings/testset.new is being recorded by the harness with an older camera.spec, so
ctrl tests there report the missing hooks as unported calls. The test set needs modes 1, 2, 6 and 8 and
pivot modes 0 to 3 and 5 (frame counts per mode are in the transcript of this workstream; mode 2 and 6
are about 10% of frames).

Next steps:
1. Run all tests on dev6; expect ctrl_update and ctrl_pivot to drop to the mode 2 / mode 6 counts.
2. Port the mode 2 module 0xf7a640: positions via 0x3533c10 / 0x3533ae0, async collision probe
   (Coll_GetResult, 0xf7a420 issues the next one), pitch of the vf 0x78 matrix via Atan2 / crt_acosf, two
   SpringSteps, CamBlock_FromConfig, and the controller position request 0xf7cac0.
3. Port the mode 6 / 7 module 0xf71640 (0xf71740 queries, 0xf71e50 springs, FromConfig with scaling).
4. Pivot mode 5 (0xf7fcb5, and FollowController_Pivot mode 5).
5. Run the test set once it is recorded with the current camera.spec.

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
