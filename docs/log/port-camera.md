# port-camera log

## Handoff

State (2026-09-30, 21:25). Per-frame camera pipeline and where each piece stands:

1. SwingCam::Update 0xf74650 (FollowController+0x8f0) fills the mode 8 camera block (ctrl+0x1d8).
   - Ported and bit-exact on dev3: FOV 0xf75120, X 0xf76160, Y 0xf76630, Z 0xf76cf0, Pitch 0xf75470,
     Roll 0xf75c60, blend 0xf73510 (inactive slipstream only), BaseOffset 0xf77810 (standard and wingsuit).
   - Ported, test `swingcam_update` needs dev4: the update itself (`SwingCam_Update`: hero state flags and
     timers, wingsuit deploy ramp, block assembly, pitch response values, deactivation). The HeroCameraManager
     calls it makes (pitch 0x10611f0 / 0x1061260, roll 0x9be2c0, dive start 0x1061950, deactivation
     0x105c440 / 0x105f7f0) are returned in `SwingCamUpdateOut` for the host.
   - Not ported: the airborne base offset 0xf78a50 / 0xf785d0 / 0xf77ad0 (the 67 swingcam_base mismatches
     on dev3), wingsuit X / roll branches, active slipstream blend, pitch clamp world query 0xf739a0
     (replayed).
2. FollowController (HeroCameraManager+0x3a8) update 0xf7ee30.
   - Ported, test `ctrl_update` needs dev4: `FollowController_Update` (timers e58 / e7c, mode change with
     block 0x170 and blend restart, override change, module pointer, SwingCam module, PivotVec, Blend,
     tail 0xf80600). The mode selection 0xf7cd10 and the override selection 0xf7d710 are host results
     (`FollowModeSelect`, `FollowOverrideSelect`); both are hero-state / component query code.
   - Ported: `FollowController_Blend` (0xf7e8c0 + 0xf7fe80), `FollowController_PivotVec` (0xf7f790 mode
     0), `FollowController_Output` (0xf7be60 + pivot 0xf7c1c0). Tests in `camera_ctrl`, need dev4.
   - Aborting: modules other than SwingCam while their mode is active (modes 1, 2, 3, 6, 7, 0xb, 0xf,
     0x18 to 0x1b), need_handles, the override path of 0xf7fe80, pivot modes 1 / 2 / 5. The test counts
     such calls as mismatches without running them. It also compares the other modules' memory, so an
     inactive module that changes its state shows up as a mismatch.
3. FollowCameraMover (concrete vtable 0x537ff18), two passes per frame, both ported:
   - `FollowCameraMover_FrameA` (vf 0x68 0x9999c0): clock, basis update, stick input 0x3345800,
     rotation 0x33433e0, position chain without collision, lens FOV += mv.fov_add.
   - `FollowCameraMover_FrameB` (vf 0x70 0x999a50): `FollowCameraMover_Step` (vf 0x78 0x3345550:
     stick config refresh, stick speed, FOV scaling, FollowModifiers, mix, TurnVel, Integrate,
     rotation), then the position chain with collision (0x3349f90, world query replayed).
   - Output: camera transform [[mv+0x10]] (rows 0-2 rotation, row 3 position) and lens FOV.
   - FollowModifiers ported: driver 0x999ae0, Follower vf50, TargetFacing, TargetSettle.
   - Aborting (fail fast): recenter 0x3347250 with a nonzero request, up change 0x99ab50, gyro vf 0x90,
     the FOV component at mv+0x3d4, the rotation limiter, TargetFacing target types other than 0/1.
4. HeroCameraManager copies the camera matrix to cm+0x1c0 (batch 0x105a760).

Tests on dev/camera-dev3 (1969 frames): swingcam (all sub-updates 0 mismatches except base 67 airborne),
mover_input, mover_stick, mover_turn, mover_integrate + mover_rot, mover_cfg, follower: all 0 mismatches.
camera_mods, tfacing, position, step, frame, ctrl and swingcam_update need hooks first recorded in
dev/camera-dev4.

- Lock: none held by port-camera. dev4 is queued (restarted 21:19 detached with setsid, first in the
  queue): `EXTRA_SPEC=data/tools/camera_dev.spec data/tools/camrec.sh camera-dev4 midtown miles
  tests/camera/camera_stick.pad` (log /tmp/camrec-dev4.log). camrec.sh waits for the lock, records with
  frame/state/swing/camera specs, stops the game and unlocks.

Next steps:
1. When dev4 exists: run all tests with `CAMERA_SESSIONS=dev/camera-dev4`, fix mismatches.
2. A chained per-frame test: SwingCam -> FollowController_Update -> Output -> mover passes, carrying the
   port's state from frame to frame over whole sessions.
3. The airborne base offset; the mode selection 0xf7cd10 if the host cannot pick the mode itself.
4. Test-set run (python3 harness/record_testset.py records camera.spec as part of the union).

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
