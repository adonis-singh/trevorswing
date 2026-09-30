# port-camera log

## Handoff

State (2026-09-30 evening):
- Ported and bit-exact on `dev/port-swing-miles1` (2728 calls each): SwingCam FOV 0xf75120, X offset
  0xf76160, Y offset 0xf76630, Z offset 0xf76cf0, Roll 0xf75c60. Pitch 0xf75470: 2437/2728 match; the
  other 291 are frames where HeroCameraManager 0x105e120 (follow camera active) returned false. That
  session has no hook for it; with `follow_active=false` on those frames all 2728 match. The hook
  `cam_follow_active` is now in `camera.spec`, so the next recording tests it.
- Aborting (not ported, fail fast): wingsuit branches of X (0xf76160) and Roll (glide component
  0x143cd00), the easing curve 0x3114970 used by the Z bump and the wingsuit pitch, and the pitch clamp
  0xf739a0 (replayed from the `swingcam_pclamp` hook; its world query 0x145e410 is not ported).
- Not started: BaseOffset 0xf77810 (+0xf77400, 0xf78a50, 0xf785d0, 0xf77ad0, 0xf73890), Blend 0xf73510,
  top-level SwingCam::Update 0xf74650 (state gather), FollowController 0xf7ee30 / FollowCameraMover
  (stick input 0x3345800, updates 0x3345320 / 0x33454b0), final transform (cm+0x1c0) and FOV.
- Lock: none held by port-camera. A background recorder (`data/tools/camrec.sh camera-stick1 midtown miles
  tests/camera/camera_stick.pad`, log /tmp/camrec-stick1.log) waits for the MSM2 lock, records
  `dev/camera-stick1` with frame/state/swing/camera specs, stops the game and unlocks. If the session was
  interrupted, check `data/locks/msm2/owner`; if it names port-camera with no game running, remove it.

Next steps:
1. When `dev/camera-stick1` exists: `CAMERA_SESSIONS=dev/camera-stick1 build/tests/camera/camera_swingcam
   data/recordings tests/testset.txt`; pitch should reach 0 mismatches with the follow-active hook.
2. Port Blend 0xf73510 and BaseOffset 0xf77810 (standard substates first), add them to the test.
3. Port the top-level gather 0xf74650 (engine queries via SwingCamWorld; hero state classes from the
   `state_proc`/`state_drv` hooks).
4. Stick input path: FollowCameraMover 0x3345800 (+0x284 = right stick X action 0x5404c1eb after invert,
   +0x288 = -stick Y action 0x2303f17d). HeroCameraManager vf20 0x10595b0 returns +0x284 of the active
   follow camera mover; port-swing reads it in Swing_Steering.
5. Final transform/FOV: HeroCameraManager batches 0x105a660 / 0x105a9b0 / 0x105a760.

## Build and test

```
cmake -S . -B build -G Ninja -DCMAKE_CXX_COMPILER=clang++ && cmake --build build
build/tests/camera/camera_swingcam data/recordings tests/testset.txt          # test set sessions
CAMERA_SESSIONS=dev/port-swing-miles1 build/tests/camera/camera_swingcam data/recordings tests/testset.txt
```

The test loads, for every sub-update hook (`swingcam_fov`, `_x`, `_y`, `_z`, `_pitch`, `_roll`), the
module (0x308 bytes) before the call, dt (xmm1), active (r8b), the config dumped by `swingcam_base` in the
same SwingCam::Update call, and the engine query results nested in the call (swing component turn rate,
follow-active, pitch clamp). It runs the port and compares the whole module after the call word by word.

## Files

- `port/include/msm2/camera_config.h`: HeroSwingCameraConfig (0x3f8) from reflection, static_asserted.
- `port/camera/gen_layout.py` generates `port/include/msm2/camera_layout.h` (SwingCam module, 0x308).
- `port/include/msm2/camera.h`, `port/camera/swingcam.cpp`: the port.
- `harness/hook/specs/testset/camera.spec`: recording spec (also merged into the test set union).
- `tests/camera/`: differential test, `camera_stick.pad` (dev pad with partial right stick deflections).

## Log

### 2026-09-30

- Wrote `camera.spec`: HeroCameraManager::Update (cm 0x1430 pre/post), SwingCam::Update and each
  sub-update (module pre/post, regs), config, swing component, hero state getters, FollowCameraMover
  input/updates, final camera matrix.
- First own recording (`dev/camera-pl1`) failed: the game died after boot (another workstream's
  `stop` hit this game, see docs/log/port-swing.md). The union spec used by `port-swing` included
  camera.spec, so `dev/port-swing-miles1` (low_swings.pad, 4770 frames) has all camera hooks.
- Results on `dev/port-swing-miles1` (checks = calls, each compares the whole 0x308-byte module):

  | function | checks | mismatches |
  |---|---|---|
  | swingcam_fov 0xf75120 | 2728 | 0 |
  | swingcam_x 0xf76160 | 2728 | 0 |
  | swingcam_y 0xf76630 | 2728 | 0 |
  | swingcam_z 0xf76cf0 | 2728 | 0 |
  | swingcam_roll 0xf75c60 | 2728 | 0 |
  | swingcam_pitch 0xf75470 | 2728 | 291 (follow-active query not recorded; all match with the right value) |

- Constants are taken from the binary's bits (several decimal renderings in the disassembly listing
  round to a different float).
