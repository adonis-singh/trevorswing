# swing-host log (swarm agent: ported MSM2 swing in the GTA host)

## Handoff

(2026-10-01 04:20)
- Web zip hosted (a8a391f): one HostZip (zip-port's `msm2host/zip.{h,cpp}`) per mode in `ported.cpp`, tuning
  `<dir of .tst>/zip.tzt`; air vf36 and the swing's WebZipEarly slot call `zipStart`, zip frames `zipFrame`, the
  exit goes through TransitionSwingJump type 0x12 into the ported SwingJump (TSAIR003 has that kind),
  `zipTarget` runs last every frame. SpeedStacks = HostZip::speedStacks (0x1161fd0).
- ported.cpp / air.cpp / traversal.h handed to abilities for HostWings (board 04:2x); wait for their post.
- Isolated commits: `data/scratch/swing-host/icommit.sh "msg" paths... [path=/tmp/blob]` commits from a private
  index (for shared files where only my hunk should go in).
- Offline runs must use the same heading as the earlier run they are compared with (run5/run12: 170 -835 80 200).

(2026-10-01 04:00)
- Air states hosted on the ported code (7d10cca): `msm2host/air.{h,cpp}` runs the ported Jump/SwingJump/Fall
  OnEnter, air motion vf41 and Update on one 0x3c0 driver image + 0x4e8 processor per state, from
  `gta/plugin/tools/airtuning.py` (TSAIR002 `.tsair`, must sit next to the `.tst`: `makePorted` derives the path).
  Regenerate: `python3 gta/plugin/tools/airtuning.py data/gta/tuning/high_swings.tsair testset/high_swings
  testset/falls_landings`.
- Tracker fall speed 0xf34660 ported (dcdc3a7, `port/tracker/fall_speed.cpp`), run once per host frame after the
  mover with the previous frame's mover dt.
- Tests: `tests/host/air_host` (host answers + driver post-state vs recordings, 38536 checks 0 mismatches, 18
  sessions), `tests/tracker/tracker_fall_speed` (20742 checks 0 mismatches). airtest.{cpp,sh} removed.
- STAND-INs left in the air host: anim answers (AnimDuration/Time/Rot), Root, Entity, TrackerSpeedScale,
  MoverMode, SpeedStacks = 0 (no web-zip yet), fall assist 0xf14c70 (Target367) no-op, no platforms, Jump entered
  from a template (no TransitionGroundJump). Fall is only entered with +0x358 = 0x3e (own config); other
  values call `unhosted`.
- Next: GTA session, HostZip wiring (zip-port), tracker fall mode/momentum (zip-port offered), the side-by-side
  gaps from sidebyside 03:49.

(2026-10-01 02:25)
- Claim: replace the stand-in swing in the GTA plugin with the ported MSM2 swing states.
- Done: `gta/plugin/src/msm2host/ported.{h,cpp}` (PortedTraversal, commit 42c732a), plugin uses it
  (`host.cpp init`: `makePorted(TREVORSWING_TUNING, *makeSwingAnimStandIn())`). Tuning snapshot
  `gta/plugin/tools/tuning.py testset/high_swings` -> `data/gta/tuning/high_swings.tst`.
- Offline run: `data/scratch/swing-host/tsegame` (private copy of engine-world's tse_game with makePorted; build
  with cmake there, run with `TREVORSWING_TUNING=data/gta/tuning/high_swings.tst build/tse_game_ported
  data/engine/cache data/engine/ipl_active.txt data/gta/volumes/gta_swing_volumes_v1.tsvol
  harness/pads/swing_street.pad <out> 195 -933 30.6973 150`, summary `summary.py <out>/frames.csv`).
- Next: GTA session (fall_rt170 entry compare, high_swings side by side), HostCamera from lead/camera-port,
  swap in ports as they land (StickWorldDirection, AutoRelease, ReleaseMomentum, collider init, AirMotion,
  DropoffHunter floor point), tracker momentum updates.

## 2026-10-01 02:00: attach point read 0xf475b0

- TransitionSwing reads the attach point through 0xf47550 -> 0xf475b0 (docs/re/attach-points.md had it as debug
  draw only). It moves the selected point toward the hero by up to 1 + 5 x setting 0x5b and picks the arc pivot
  (anchor or point). Section "Attach point read 0xf475b0" in docs/re/attach-points.md.
- `data/build-swinghost/tests/attach/attach_point_oracle data/recordings tests/testset.txt`: 18/18 sessions PASS,
  0 mismatches (e.g. abilities_ground 241080 checks, swing_dive 247244), recorded states 1877 per session max and
  8 mutations each (flat faces, anchor mode, reject, stick, W, setting 0x5b, H).

## 2026-10-01 02:25: PortedTraversal in the plugin

- Frame order from testset/fall_rt170 call order: swing frame CheckTransitions -> UpdateMotion (Physics inside)
  -> processor anim update -> Update (collider issue inside); entry frame air CT -> TransitionSwing -> driver
  OnEnter -> processor OnEnter -> UpdateMotion -> anim -> Update; exit frame CheckTransitions -> OnExit, no motion.
- UpdateMotion reads the processor's handLocal, which the anim update blends (SwingHand), so the anim update
  is part of the physics loop; the swing anim side is an interface (`SwingAnim`), stand-in until port/animgraph.
- MSM2's 0x145eda0 ground height returned -1e30 on all 26,193 swing Physics calls in 6 test-set sessions: the
  host answers none too.
- Collision tests are answered at issue time (`SyncCollisions`, ring of 1024 slots; invalid, read or reused
  handles read as no hit like MSM2's getter).
- Offline run over LS (swing_street.pad): jump at frame 30, swings at 43, 225, 426, 695 with anchors on
  buildings, releases at 212, 404, 596, landing on a roof at 750.

## 2026-10-01 04:00: air states on the ported motion

- One 0x3c0 driver image serves the JumpLocal/AirDriver/AirMotionDriver/FallDriver port views; frame order
  CT -> Motion (Fall: FallFrameA) -> Update; release frame Swing CT -> TransitionSwingJump -> OnExit ->
  JumpOnEnter -> Motion -> vf41 -> Update.
- Terminal speed (0xf2fd50 reads tracker +0x154) is written by the tracker update 0xf34660 from HeroTraversalConfig
  +0x68..+0x77 (fall gravity 27, terminal 55, terminal max 100, accel 10) and the mover velocity. Its dt is the
  mover's +0x44c (previous frame): with the frame clock dt ~280 checks failed.
- Fall config (vf20 0x12e99e0 / vf21 0x12e9a80): tracker override first, else for types 0xb/0x38 the config of the
  jump type in driver +0x358 unless 0xf3c920(+0x358) or +0x358 == 0x3e. The host enters Fall only by a default
  TransitionFall request (+0x358 = 0x3e).
- Offline tse_game (rt_forward.pad, high_swings.tst): from 170 -835 30.5 jump 11.2 m/s -> swing at frame 343 ->
  swing_jump 45.9 m/s; from 170 -835 80 fall at 27 m/s^2 -> swing 84 -> swing_jump 227 -> swing 460 -> swing_jump
  491 (76.6 m/s) -> swing 504 -> swing_jump 583.
