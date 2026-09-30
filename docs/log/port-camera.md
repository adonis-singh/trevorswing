# port-camera log

## Handoff

State (2026-09-30, 20:10):
- Ported and bit-exact (see the results tables below):
  - SwingCam FOV 0xf75120, X 0xf76160, Y 0xf76630, Z 0xf76cf0, Pitch 0xf75470, Roll 0xf75c60.
  - Blend 0xf73510 (inactive slipstream case only).
  - BaseOffset 0xf77810 with 0xf77400 and the StateValue setter 0x3676910, for the standard and wingsuit
    sub-states. The airborne sub-state aborts.
  - FollowCameraMover stick input 0x3345800, including the angle snap 0x3489b70.
  - HeroCameraManager vf20 as `HeroCameraManager_vf20(mover)` in `port/include/msm2/camera.h`.
- Aborting (not ported, fail fast):
  - wingsuit branches of X (0xf76160) and Roll (glide component 0x143cd00)
  - the easing curve 0x3114970 (Z bump and wingsuit pitch)
  - airborne base offset 0xf78a50 / 0xf785d0 / 0xf77ad0
  - active slipstream blend
  - 0x3345800's invert path through 0x3489aa0 and its vf 0x88 call
  - the pitch clamp 0xf739a0, which is replayed from the `swingcam_pclamp` hook (its world query 0x145e410
    is not ported)
- Not started:
  - top-level SwingCam::Update 0xf74650 (state gather)
  - HeroCameraManager pitch/roll 0x10611f0 / 0x1061260 / 0x9be2c0
  - FollowController 0xf7ee30
  - FollowCameraMover rotation: 0x3345320 / 0x33454b0 and their virtual functions. The chain is
    0x3345550 (stick to yaw/pitch rates through the CameraStickConfig at mover+0x70, 0x3361230, 0x33611f0),
    then vf 0xe8, vf 0x98, 0x3345fc0, vf 0xa8, and 0x33433e0 (builds the rotation from the axis angles
    +0x2cc / +0x2d0).
  - final transform (cm+0x1c0) and FOV
  - pad to action value. The device stage is 0x321fbd0 for the right stick of this pad type. It applies a
    radial deadzone of 0.265175 (8689/32767), rescales by 1.36087 and writes to +0xc8/+0xcc. A second stage
    matches InnerDeadZone 0.24 / OuterDeadZone 0.88 of the CameraStickConfig on single axes to about 1e-7,
    but not on the diagonal. Where that stage is applied has not been found.
- Lock: none held by port-camera. `data/tools/camrec.sh SESSION SAVE HERO PAD` waits for the lock (5 s
  poll), records with frame/state/swing/camera specs, stops the game and unlocks. Run it with the Shell
  tool in the background. A plain `nohup ... &` is killed when the shell call returns.

Next steps:
1. Re-record a stick session so it has the `g` dump (globals 0xbb50cf8/cf9) of `mover_input`.
2. FollowCameraMover rotation chain (above). It gives camera yaw/pitch from the stick.
3. Top-level gather 0xf74650, HeroCameraManager pitch/roll, final transform and FOV.
4. Airborne base offset, wingsuit branches, easing 0x3114970.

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
