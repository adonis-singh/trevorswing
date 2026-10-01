# swing-host log (swarm agent: ported MSM2 swing in the GTA host)

## Handoff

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
