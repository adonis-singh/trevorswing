# port-attach log (SwingPointHunter: attach-point query, scoring, selection)

Owns `port/attach/`, `port/include/msm2/attach*.h`, `tests/attach/`, `harness/hook/specs/testset/attach.spec`,
`docs/re/attach-points.md`, this log.

## Handoff

- Ported and bit-exact (`port/attach/`, API `port/include/msm2/attach.h`, `attach_collider.h`):
  GatherVolumes 0xf423e0, GenerateCandidates 0xf43170 with all callees and the scorer, IssueLineTests
  0xf49a60, SelectBest 0xf4a540, UpdateInputState 0xf41830 (+ 0xf415c0, 0xf4a6d0), SlopeBounds 0xf4a9b0,
  CommitHistory 0xf4a070, HuntNow 0xf4a1f0, and the SwingCollider (issue 0x14686c0 with wall plant
  0x1467270 and IssueLookAheadTests 0x1466cd0, update 0x14684c0, line check 0x1468470, WallHit 0x1467aa0).
- Tests: `attach_rec` (recorded stages: slope, gather, generate, issue, select, collider) and
  `attach_oracle` (original code in-process on recorded and mutated inputs: gather, generate,
  input/slope/commit, collider). Run: `build/tests/attach/attach_rec <recordings dir> tests/testset.txt`,
  optionally `ATTACH_SESSIONS=a,b`; same arguments for `attach_oracle`. 0 mismatches on all 7
  `testset.new` sessions and dev/attach-1 (entry 21:00).
- On the current test set (`tests/testset.txt`, 9 sessions, recorded 21:03): every recorded and oracle
  stage 0 mismatches; `attach_rec` still exits 1 because those sessions predate the collider hooks
  (committed f85b892) and print "no collider hooks". The harness `record_testset.py --loop` will record
  them; at 22:13 its run stopped on a hook conflict between launch.spec and anim.spec (ent_to_local vs
  anim_tolocal at 0x3535fd0), not attach.spec. The union spec it built before that has all 9 collider
  hooks. After the swap, run `build/tests/attach/attach_rec data/recordings tests/testset.txt`. The
  recorded collider stage already passes on dev/attach-2 (0 mismatches, entry 21:10).
- Not recordable at non-VEX sites: the mover velocity and TimeInState behind the stuck timer; the recorded
  update stage derives them from the recorded outcome, and the oracle covers the condition fully.
- Lock: port-attach holds `data/locks/msm2` only while recording; released after each session.

## 2026-09-30 19:30 — Start, flag bits confirmed in code, recording spec

- SwingVolume flag bits, from the code that builds volumes from `SwingHintVolumePrius`
  (`0x42ee3c0`, called by the SwingHintVolume component's init `0x1007460`; the component embeds the
  116-byte volume at +0x48 and registers it in the same sphere database 0x1499e9dc0 the hunter queries):
  Prius+0x08 AttachToBottom -> 0x01, Prius+0x09 AttachToInterior -> 0x10, Prius+0x0a ZFaceAttachOnly -> 0x02.
  `0x1007460` then ORs 0x04 into every component-owned volume, and when the CustomLineAttach actor reference
  (Prius+0x10) is set, `0x42ee450` stores that actor's position in volume-local coordinates at +0x60 and
  ORs 0x08. DynamicMotion (Prius+0x0b) is not stored in the flags. The declaration-order guess in
  `assets/ATTACH_DATA.md` was wrong for 0x02, 0x04, 0x08 and 0x10.
- The hunter's sphere query `0x3159a10` is a flat SoA sphere list: returns payload pointers in storage order
  for `(dy*dy + dx*dx) + dz*dz <= (R + r)^2` and `r >= 0`.
- `IssuePotentialValidationTests` is `0xf49a60` (profiler string at 0xf49b52).

## 2026-09-30 20:20 — Hunter pipeline ported, 0 mismatches

- Port: `port/attach/{faces,generate,refine,checks,volumes,score,pipeline}.cpp`. Shared math from
  `msm2/math.h` (SinCosF, Len, Norm, SetLen, AngleBetween, Atan2, Ramp, InverseRigid, AxisAngle, Rotate,
  crt_powf/cosf/tanf) and `port/swing/arc.h` `Swing_ArcAngles` (0x132a410, used by SwingClearsFloor).
- Findings from testing: SelectBest's result getter (0x2beea10 -> 0x2bf3110) always overwrites the handle
  with 0xffff; GatherVolumes transforms the anchor with the source matrix (not the sign-flipped copy),
  skips (does not stop at) volumes past 128, never writes record bytes +0xb1..+0xb3.
- `tests/attach/attach_rec.cpp` stages, each from its own recorded input: gather (query result -> volume
  records, grid, planes, fbc4), generate (gathered state -> log with all six score terms and facingIdx,
  working fields, queue), issue (ray from/to per record, handles), select (recorded clear bytes -> selected
  and queue). Calls are paired by record position in the file (seq counts per hook).
- `tests/attach/attach_oracle.cpp`: original 0xf423e0 (sphere query and profiler calls patched to stubs)
  and 0xf43170 run in-process (tests/math/pe.cpp loader, Wine ucrtbase from the msm2 prefix) against the
  port on recorded frames plus mutated copies: random flags/anchors/ids, degenerate extents, negated and
  scaled Y rows, random minDy (gather); bottom, interior, z-face-only, anchor, dive/reverse flags and a
  random mix with hero height, vy and floor changes (generate).

| session | gather | generate | issue | select | oracle gather | oracle generate |
|---|---|---|---|---|---|---|
| dev/attach-1 | 241564 / 0 | 138390 / 0 | 36400 / 0 | 6892 / 0 | 649228 / 0 | 3223350 / 0 |
| testset.new/corners_turns | 314434 / 0 | 171795 / 0 | 35760 / 0 | 9584 / 0 | 848399 / 0 | 4407390 / 0 |
| testset.new/falls_landings | 885596 / 0 | 248918 / 0 | 100662 / 0 | 9180 / 0 | 2426193 / 0 | 4836780 / 0 |
| testset.new/high_swings | 151529 / 0 | 137866 / 0 | 33946 / 0 | 7062 / 0 | 408337 / 0 | 3292380 / 0 |

(checks / mismatches). Recorded coverage, dev/attach-1: 75330 volumes, 1225 frames with candidates, 4807
log records (1075 blocked), 38 full queues, 4918 rays, 1160 selections; falls_landings adds 7462
bottom-face volumes. Oracle variants on dev/attach-1 produce 1589..9445 log records each (anchor variant:
1648 anchored queue entries, interior: 9445 records).

## 2026-09-30 21:00 — Input state, slope bounds, commit, HuntNow and SwingCollider ported, 0 mismatches

- Port: `port/attach/input.cpp` (UpdateInputState with StickTurnDirection and VelocityDirections,
  SlopeBounds, CommitHistory, HuntNow; engine calls behind `InputHost`) and `port/attach/collider.cpp`
  (SwingCollider; collision calls behind `CollisionQueries`, handle consumed on read). Documented in
  `docs/re/attach-points.md` sections 3.1 and 13, with corrections to the old outline (w4 uses camera
  forward against the stick; `fbc5` skips the camera, stick, hero and mover reads; floor probe rule).
- `attach_oracle` new stages. input/slope/commit: original f41830 + f4a9b0 on the recorded pre state and
  3 randomized variants (engine calls patched to a shared test host), then f4a070 on randomized
  log/history bytes. collider: original issue/update/line check/wall hit against the port on 4 inputs per
  frame from the recorded hero position and velocity, random collider state, and a deterministic test
  collision service (hits placed on the issued segment, all-hit mode for the wall normal); compares return
  values, all 0x258 collider bytes and the issued ray/sweep log.
- Mutation check: input 4/4 injected bugs detected; collider 5/6 (the undetected one swaps the arguments
  of a symmetric 2D length, which is equivalent).
- `attach_rec` new stages: slope (recorded pre/post), and collider issue/update/line check/wall hit from
  the new attach.spec hooks (fn_14686c0, swing_collider, fn_1468470, fn_1466b70 and the mid-function
  col_wallray, col_ahead, col_sidea, col_sideb, col_wallhit submission hooks).
- Handedness: 66 of 840830 gathered records in the recordings are left-handed (all in hitches), the rest
  right-handed; the code rebuilds degenerate axes right-handed.

| session | recorded slope / gather / generate / issue / select | oracle gather / generate / input / collider |
|---|---|---|
| testset.new/corners_turns | 4791 / 314434 / 171795 / 35760 / 9584 | 848399 / 4407390 / 57492 / 13392672 |
| testset.new/falls_landings | 4590 / 885596 / 248918 / 100662 / 9180 | 2426193 / 4836780 / 55080 / 12832005 |
| testset.new/high_swings | 3530 / 151529 / 137866 / 33946 / 7062 | 408337 / 3292380 / 42360 / 9872385 |
| testset.new/hitches | 3181 / 288239 / 133233 / 36860 / 6362 | 779920 / 2839590 / 38172 / 8894637 |
| testset.new/low_swings | 4820 / 968369 / 234532 / 84430 / 9640 | 2653778 / 5006430 / 57840 / 13471100 |
| testset.new/peter_zip_wings | 4165 / 330718 / 161753 / 39254 / 8330 | 899844 / 4309110 / 49980 / 11646165 |
| testset.new/point_launch | 3501 / 456845 / 148529 / 42648 / 7002 | 1243636 / 3466710 / 42012 / 9789252 |
| dev/attach-1 | 3446 / 241564 / 138390 / 36400 / 6892 | 649228 / 3223350 / 41352 / 9635802 |

All checks, 0 mismatches everywhere. Collider oracle coverage per session (point_launch): 77508 rays,
210060 sweeps, 81565 look-ahead hits, 2060 stuck, 8295 blocked, 6780 line broken, 3617 wall normals.
Log: `data/scratch/port-attach/tests-all.log`.

## 2026-09-30 21:10 — Recorded collider stage verified on dev/attach-2

- dev/attach-2: `msm2.py record` with the low_swings pad (Miles, midtown save) and frame + state + the
  new attach.spec; 4760 frames. Hook calls: fn_14686c0 733, swing_collider 733, fn_1468470 733,
  fn_1466b70 732, col_wallray 279, col_ahead 5131, col_sidea/b 2932 each, col_wallhit 18.
- `attach_rec` on it, all 0 mismatches: slope 4760, gather 988711, generate 206187, issue 62192, select
  9520, collider issue 42618, collider update 1466, collider checks 2932. Coverage: 31 wall plant issues,
  10995 sweeps, 8065 sweep hits, 733 line results read (162 hits), 5 frames blocked, 0 stuck, 0 broken,
  2 wall normals. Stuck and broken lines are only reached by the oracle so far.
- Test-set re-record with the collider hooks queued behind the harness run in progress
  (`harness/record_testset.py`, log `data/scratch/port-attach/testset-rerecord.log`).

## 2026-09-30 22:20 — Current 9-session test set: 0 mismatches, collider hooks still missing

- My re-record (started 21:15 after the harness run swapped) recorded 2 sessions and then failed when the
  harness started `record_testset.py --loop` and cleared `testset.new`. The loop now owns re-recording.
- `attach_rec` + `attach_oracle` on `tests/testset.txt` (corners_turns, falls_landings, high_swings,
  hitches, low_swings, peter_zip_wings, point_launch, swing_jump_chain, web_zip): 81 stage results, all
  0 mismatches. The recorded collider stage is not run because the sessions have no collider hooks
  (`attach_rec` exit 1). New sessions: swing_jump_chain slope 3942, gather 423209, generate 193409,
  issue 66676, select 7884, oracle gather 1146589, generate 3178890, input 47304, collider 11021984;
  web_zip slope 3266, gather 269991, generate 112258, issue 19828, select 6532, oracle gather 725392,
  generate 2611440, input 39192, collider 9132947. Log `data/scratch/port-attach/tests-testset-2103.log`.
