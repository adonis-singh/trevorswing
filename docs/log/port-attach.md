# port-attach log (SwingPointHunter: attach-point query, scoring, selection)

Owns `port/attach/`, `port/include/msm2/attach*.h`, `tests/attach/`, `harness/hook/specs/testset/attach.spec`,
`docs/re/attach-points.md`, this log.

## Handoff

- Per-frame entry point for hosts: `init_hunter` (constructor 0xf40a30 on zeroed memory) and
  `hunter_frame(h, dt, InputHost&, VolumeDatabase&, LineTestService&)` = BatchSelect 0xf40890, BatchPre
  0xf40900, job 0xf44c60 in the game's order; plus `hunt_now` and `commit_history`. Contract and host
  interfaces: `docs/re/attach-points.md` section 2, `port/include/msm2/attach.h`.
- Ported and bit-exact (`port/attach/`, API `attach.h`, `attach_collider.h`): GatherVolumes 0xf423e0,
  GenerateCandidates 0xf43170 with all callees and the scorer, IssueLineTests 0xf49a60, SelectBest
  0xf4a540, UpdateInputState 0xf41830 (+ 0xf415c0, 0xf4a6d0), SlopeBounds 0xf4a9b0, CommitHistory 0xf4a070,
  HuntNow 0xf4a1f0, constructor, per-frame entry, SwingCollider (issue 0x14686c0 with 0x1467270 and
  0x1466cd0, update 0x14684c0, line check 0x1468470, WallHit 0x1467aa0).
- Tests: `attach_rec` (recorded stages: slope, gather, generate, issue, select, collider) and
  `attach_oracle` (original machine code in-process: gather, generate, input/slope/commit, collider, and
  the chained frame stage). Run `build/tests/attach/attach_rec data/recordings tests/testset.txt` (same
  arguments for `attach_oracle`; `ATTACH_SESSIONS=a,b` selects sessions). 0 mismatches on every stage of
  all 9 test set sessions and dev/attach-2 (entry 22:50).
- Difftests pass on the 18-session test set (recorded 00:50-01:36 with attach.spec incl. collider hooks): every
  recorded and oracle stage 0 mismatches, 274,118,732 checks (entry 10-01 01:55). Now works as swarm
  agent `attach-port` (swarm/board.md). PENDING row: ported (lead rule: no traversal row above ported before
  the MSM2-vs-host side-by-side). HuntNow (sph_hunt) is only reached by scripted swing starts; oracle covers it.
- The mover velocity and TimeInState behind the stuck timer can't be recorded at the non-VEX sites
  available; the recorded update stage derives them from the recorded outcome, and the oracle covers the
  condition fully.
- Lock: port-attach takes `data/locks/msm2` only through `record_testset.py` (owner msm2-harness) or
  `msm2.py`, per session.
- WallContourProbe (cache+0x290) and WallHunter (cache+0x288): `port/wallprobe/`, APIs `msm2/wallprobe.h`,
  `msm2/wallhunter.h`, notes `docs/re/wall-probe.md`. Oracle `wallprobe_oracle` 0 mismatches (probe 15.9 M checks,
  hunter 0.7 M, hunter per-frame 8.0 M). Replay test `wallprobe_rec` for the probe needs dev/wallprobe-1
  (`data/scratch/attach-port/rec-wallprobe.sh` waits on the MSM2 lock and records it; then run
  `WALLPROBE_SESSIONS=dev/wallprobe-1 build/tests/wallprobe/wallprobe_rec data/recordings tests/testset.txt`).
  WallHunter host order per frame: `collect_frame(h, w, HunterInput)` then `issue_frame(h, w, HunterPose)`;
  TransitionWallRun (swing-port, port/wallrun/entry.cpp) calls `attach_test`. WallHunter is fully ported
  (last piece 0xf5e050, 74ea9ef); GTA adapter `msm2host/wallprobe.{h,cpp}`. Replay `wallhunter_rec` needs a
  recording with wallprobe.spec at e7dddcd or later (dev/wallprobe-5, `rec-wallprobe.sh`). Unported in the
  probe: contour searches 0xf55ff0 / 0xf50320 / 0xf52650.
- DropoffHunter (hero +0xe8, source of the hunter's floor probes 0xf0bb50 and swing physics' 0xf0baa0):
  ported in `port/dropoff/`, API `msm2/dropoff.h`, notes `docs/re/dropoff-hunter.md`. Tests `dropoff_oracle`
  (original code, random + recorded states) and `dropoff_rec` (recorded engine answers + chain), 0 mismatches
  on dev/dropoff-1; `dropoff.spec` is in testset/ from the 02:52 re-record on, so run `dropoff_rec` on the new
  test set. GTA adapters: `msm2host/hunter.{h,cpp}` (HostHunter) and `msm2host/dropoff.{h,cpp}` (HostDropoff),
  both run every frame in `msm2host/ported.cpp` (a3ac13e): dropoff collect, hunter frame, move, dropoff issue.
  HostHunter's floor_probe and swing physics' FloorPoint read HostDropoff.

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

## 2026-09-30 22:50 — Per-frame entry point, constructor, HuntNow verified by chaining the original code

- Call order read from every session (`tests/attach/call_order.py`): SelectBest (batch B 0xf40890), then
  batch A 0xf40900 (log clear, UpdateInputState with dt times component +0x18, SlopeBounds), then the job
  0xf44c60 (gather, generate, issue), all in the same frame; all three gated on component byte +0x25
  (bit 0 set, bit 1 clear). Constructor 0xf40a30: header, `vol[i].id = 0`, 0xffff in the nine u32 slots at
  the start of the selected and queued records; fields nothing writes are 0 in every recording's first frame.
- Port: `port/attach/frame.cpp` (`init_hunter`, `hunter_frame`, shared job helper also used by
  `hunt_now`; the sphere query is skipped while disabled, as in GatherVolumes).
- `attach_oracle` frame stage: from the original constructor vs `init_hunter`, every recorded frame runs
  the original batch B, batch A and job on one hunter and `hunter_frame` on the other. Host values follow
  the recorded frame, the volumes are that frame's recorded query result, the config is the recorded
  one, and the time scale is 0.5 on every 5th frame. Line results are a hash of the handle. Every 40th
  frame also runs the original HuntNow vs `hunt_now` from a perturbed hero matrix. Compared per frame:
  all hunter bytes from +0x48 (grid as record indices), issued segments, handles read, query count and
  sphere.
- Mutation check: query while disabled (1063 mismatches), 8 instead of 9 handle slots (2), SelectBest after
  the job (5337) all detected; SelectBest after UpdateInputState is equivalent (disjoint fields), not
  detected.

| session | oracle frame checks | frames | HuntNow | line tests | selections |
|---|---|---|---|---|---|
| corners_turns | 306147 | 4791 | 120 | 4498 | 1447 |
| falls_landings | 780442 | 4590 | 114 | 15829 | 2730 |
| high_swings | 154762 | 3530 | 88 | 4242 | 959 |
| hitches | 276455 | 3181 | 80 | 4771 | 974 |
| low_swings | 814078 | 4820 | 121 | 12491 | 2361 |
| peter_zip_wings | 289519 | 4165 | 104 | 4972 | 1447 |
| point_launch | 392759 | 3501 | 87 | 6247 | 1158 |
| swing_jump_chain | 451991 | 3942 | 99 | 9525 | 1850 |
| web_zip | 338563 | 3266 | 82 | 2053 | 571 |
| dev/attach-2 | 867962 | 4760 | 119 | 8689 | 2018 |

All 0 mismatches. Every other stage (5 recorded, 4 oracle) also has 0 mismatches on all 9 sessions; the
recorded collider stage runs only on dev/attach-2 (0 mismatches) until the test set is re-recorded. Log
`data/scratch/port-attach/tests-frame.log`.

## 2026-10-01 01:55 — 18-session test set: all stages 0 mismatches, collider stage included

`build/tests/attach/attach_rec data/recordings tests/testset.txt` and `attach_oracle` with the same
arguments: both exit 0. Checks per stage (all 0 mismatches; o. = oracle):

| session | slope | gather | generate | issue | select | collider issue | collider update | collider checks | o.gather | o.generate | o.input/slope/commit | o.collider | o.frame |
|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
| abilities_ground | 5056 | 986518 | 236720 | 79640 | 10112 | 13044 | 452 | 904 | 2696086 | 5272020 | 60672 | 14126712 | 883257 |
| corners_turns | 4787 | 524736 | 219103 | 58372 | 9574 | 74523 | 2612 | 5211 | 1424726 | 4226040 | 57444 | 13380069 | 532273 |
| fall_rt100 | 630 | 88807 | 30918 | 10746 | 1260 | 1140 | 40 | 80 | 240256 | 682110 | 7560 | 1764075 | 74613 |
| fall_rt130 | 653 | 95489 | 32401 | 11434 | 1306 | 2223 | 78 | 156 | 259667 | 709020 | 7836 | 1828176 | 81165 |
| fall_rt170 | 650 | 70853 | 25413 | 6266 | 1300 | 5529 | 194 | 384 | 191128 | 644670 | 7800 | 1820675 | 67711 |
| falls_landings | 4574 | 926201 | 270542 | 128092 | 9148 | 16131 | 566 | 1132 | 2539801 | 5095350 | 54888 | 12784533 | 754391 |
| high_swings | 3485 | 293150 | 160028 | 51530 | 6970 | 76380 | 2680 | 5342 | 792123 | 3009240 | 41820 | 9743530 | 307867 |
| hitches | 3345 | 238206 | 119245 | 23478 | 6690 | 28377 | 990 | 1974 | 644657 | 3080610 | 40140 | 9355710 | 243788 |
| low_swings | 4786 | 996634 | 245498 | 90770 | 9572 | 53487 | 1872 | 3742 | 2735636 | 4959630 | 57432 | 13379362 | 843919 |
| peter_zip_wings | 4134 | 418964 | 217558 | 81234 | 8268 | 52839 | 1854 | 3698 | 1132809 | 3870360 | 49608 | 11558878 | 411231 |
| point_launch | 3476 | 445050 | 173972 | 47800 | 6952 | 16587 | 582 | 1158 | 1210922 | 3338010 | 41712 | 9719087 | 403475 |
| swing_dive | 5214 | 517107 | 223710 | 64998 | 10428 | 70821 | 2484 | 4952 | 1398289 | 4534920 | 62568 | 14571238 | 534231 |
| swing_hang | 4772 | 429582 | 196588 | 53518 | 9544 | 63267 | 2218 | 4422 | 1154634 | 4543110 | 57264 | 13342814 | 412958 |
| swing_jump_chain | 3935 | 448341 | 181811 | 57112 | 7870 | 70566 | 2476 | 4940 | 1215194 | 3436290 | 47220 | 11005510 | 460935 |
| swing_walls | 2187 | 403829 | 126287 | 52230 | 4374 | 40242 | 1412 | 2824 | 1095759 | 2155140 | 26244 | 6115754 | 347690 |
| web_zip | 3063 | 170730 | 125083 | 33450 | 6126 | 25104 | 878 | 1750 | 459283 | 2497950 | 36756 | 8564101 | 190024 |
| zip_fan | 3259 | 207095 | 130319 | 34628 | 6518 | 32889 | 1154 | 2304 | 558547 | 2800980 | 39108 | 9115433 | 216735 |
| zip_wall | 3687 | 784489 | 157915 | 46032 | 7374 | 7437 | 260 | 520 | 2144488 | 3942900 | 44244 | 10311209 | 678750 |

Total 274118732 checks, 0 mismatches.

Recorded collider coverage over the set: 11401 issues (27 with wall plant rays), 8 frames with the line blocked,
1 line broken (swing_walls), 1 wall normal (corners_turns), 0 stuck. Stuck and custom-anchor paths are
covered by the oracle only. Log `data/scratch/port-attach/tests-18.log`.

## 2026-10-01 02:30 (attach-port)

GTA host adapter for swing-host (board 01:51): `gta/plugin/src/msm2host/hunter.{h,cpp}` (HunterFrame,
HostHunter, HunterLines with the game's handle layout). Builds into TrevorSwingCore.dll (mingw).
`attach_host` (tests/attach/host_hunter.cpp, Linux build of hunter.cpp against a recorded World, against the
port called directly): line handles 4101 checks 0 mismatches; 18/18 sessions PASS, 7,879,045 checks,
0 mismatches. Adapter differences from MSM2 and their evidence: attach-points.md 2.1 (flag_c6 0 on all 65693
test set frames; idle stick unchanged on all 15315 idle frames; floor_probe 0xf0bb50 is the tracker's floor
point list, which the host does not have).

## 2026-10-01 03:00 (attach-port)

DropoffHunter (hero component +0xe8, the source of the hunter's floor probes 0xf0bb50 and of swing physics'
0xf0baa0) reverse-engineered and ported: `docs/re/dropoff-hunter.md`, `port/dropoff/dropoff.cpp`,
`port/include/msm2/dropoff.h` (host-agnostic: `DropoffHost` for macro state and velocity, `ProbeService` with
the same issue/ready/hit interface as the hunter's line tests). `dropoff_oracle` runs the original
0xf0af60/0xf0c700/0xf0bb50/0xf0b700 in the mapped exe against the port, with the engine calls stubbed by one
shared service: 200,000 random frames, 15,177,376 checks, 0 mismatches. Coverage: 15,981 suspended,
121,494/21,444/18,384 velocity/requested/override directions, 711,559 sweeps, 1,422,818 rays, 89,767 collects
with the forward sweep not ready, 99,983 drop-offs (58,126 without floor), 47,005 highest-point and 153,511
nearest-point finds. Two fixes found by the oracle: the issue arithmetic follows the game's operand order
(NaN sign of probe segments), and the nearest-point test is `d2 >= best -> skip` (a NaN distance is taken).
Mutation check: reference point from `point[i-1]` 5,553 mismatches, drop threshold 0.5 145 mismatches.
Spec `harness/hook/specs/testset/dropoff.spec` (10 hooks, merges with the test set specs); dev recording
`dev/dropoff-1` queued for the recorded stage.

## 2026-10-01 04:10 (attach-port)

DropoffHunter verified on recordings: `dropoff_rec` (recorded probe answers, issue/collect/highest/nearest and
the chain in call order) 0 mismatches on dev/dropoff-1 (476,354 checks; 3 issues where the job thread read the
hero matrix while the main thread moved it, replayed from the recorded start) and on the 9 re-recorded test-set
sessions finished by 04:00 (2,252,714 checks). Activation 0xf0a980 ported (`activate_dropoff`), in
`dropoff_oracle`. Wired into the GTA host (a3ac13e, edit to swing-host's ported.cpp announced on the board):
`attach_host` 18/18 PASS with floor probes found; offline tse_game from 170,-835,30.5 swings at frame 343 and
reaches 45.8 m/s, the same as the stand-in run. On the same 9 sessions every attach test is 0 mismatches:
attach_rec 72 stages, attach_oracle 45, attach_point_oracle 9, attach_host 10, dropoff_oracle 10.
demo4's swing held at street + 3 m is MSM2's floor rule (floor point + floor_offset 3.0) with RT released
before the hero passes under the anchor; the offline run holds there for 90 frames too (board 04:08).

## 2026-10-01 07:00 (attach-port)

WallHunter lifecycle (constructor 0xf5d640, activation 0xf5d140, getters 0xf5f140/0xf5f170), ledge point
0xf509c0 and wall normal input 0xf55f30 ported and in `wallprobe_oracle` (451053c, 279a969; 0 mismatches,
mutations caught). GTA adapter `gta/plugin/src/msm2host/wallprobe.{h,cpp}` (3c0cb9d): `WallProbeWorld` over
`msm2host::World`, `HostWallHunter` and `HostWallProbe`; builds in TrevorSwingCore.dll; Linux test
`wallprobe_host` on a box world 44 checks 0 mismatches. First replay on a recording with my spec
(dev/wallprobe-1): the clearance 0xf56700 reads the hero config once (fixed 8ef1a9e); `wallhunter_rec` needs
`sel_result` post h, now in wallprobe.spec. MSM2 sweep hits report the contact point (air_tricks: 23,002 of
25,427 hits one radius from the centre). Next: dev/wallprobe-2 (swing_walls) replay, then the test set.

## 2026-10-01 09:40 (attach-port)

WallHunter complete: clearance shape create / issue / collect (859823c) and the nearest crawl cylinder 0xf5e050
(74ea9ef, `nearest_crawl_cylinder`, `World::crawlCylinders`). `wallprobe_oracle` hunter frame 244,000 cases /
14,166,750 checks and a threshold test that bisects five parameters with the exe's result to where the choice
flips (78,252 checks), 0 mismatches; 0xf5e050 mutations 29/47 caught, the rest equivalent. dev/wallprobe-4
(09:15): `wallprobe_rec` 181,159 checks 0 mismatches; `wallhunter_rec` cannot replay its shape casts (spec read
the cast arguments one slot early, fixed e7dddcd), so dev/wallprobe-5 is queued. The wh_shape dump confirms
the host's cylinder (model radius 1, y 0..1).
dev/wallprobe-5 (spec e7dddcd): `wallhunter_rec` 468,290 checks 0 mismatches (2,270 frames, 1,570 shape casts,
1,589 attach tests), `wallprobe_rec` 68,897 checks 0 mismatches. testset.new (union spec 07:06) cannot replay
either test (no contour collect results, no wh_shape hooks); asked msm2-harness / testset-verify for a re-record
with wallprobe.spec >= e7dddcd. The contour searches went to swing-port (claimed 09:22).
SwingPointHunter and DropoffHunter on testset.new (18 sessions): attach_rec 11,840,458 checks, attach_oracle
250,195,803, attach_point_oracle 2,840,835, dropoff_rec 5,601,232, dropoff_oracle 22,427,286; every stage 0
mismatches.

## 2026-10-02 03:10 — free-run wiring into the live host (patch for swing-host)

Patch data/scratch/attach-port/freerun_wiring.patch (on main 0403d6ca): ported.cpp runs HostMount::frame after
tmInput (ground and air frames), HostFreeRun::frame after HostPerch's update (list 8), the air states' Tm308 ->
AirHooks::freeRun -> HostMount::transitionFreeRun(0, &fwd, 0.785398, 1, apex) -> AirDriver::Result::SprintMount
-> Move::SprintMount running HostSprintMount (enter on the request frame, frame() after). Exits: idle (declines
while !(0.02 >= TM +0x7d4), 0x1103080 a = 0; 0x144ec00 is true without a look component target), move, jumpLand
-> GTA ground; fall (a = 0 only when -0.07 > mover +0x6dc, 0x1103dc0) -> Fall; jump -> TransitionGroundJump
-> Jump; chained mount -> SprintMount again. Vault requests and variant lists throw: LS has no markup and every
hosted caller passes b = 1. STAND-INs: camera calls, feet locators, LedgeVault, Run, mover vf17, indoor.
Also Move::SprintMount on the graph (anim.cpp), ZipState::SprintMount (0xb24a1f0), tse_traversal sources.
Builds: tse_traversal, tse_game, all 23 *_host targets, TrevorSwingCore.dll (mingw), no new warnings.
Offline (tse_game, mount-pad/search.py: 62 LS roof edges within 150 m of the high_swings start, both sides,
`ground` 1.5 m out walk + ground jump, `air` 1.0 m out RT handover + jump taps): 248 runs, 19 reach
sprint_mount (ground jump at 33, mount at 45-48 for 35 frames, then GTA ground or fall), 3 abort on the jump off
a narrow roof (TransitionGroundJump type 2: no jump tuning for it), 18 abort on the known air-dodge stub
(same abort with main's tse_game). main vs wiring frames.csv byte-equal on launch_swing.pad, street.pad and
hold.pad. Contact sheet mount-pad/render/sheet.png (p1673_a_ground): jump at the wall, hands on the edge at 45,
climb over 50-75, standing on the roof at 80.

## 2026-10-02 05:00 — Jump type 2 (ParkourLaunch) in the air snapshot, TSAIR011

SprintMount's jump off a roof is TransitionGroundJump type 2. 0xf3c0d0's table (0xf3c440) sends type 2 to
HeroTraversalConfig +0x8f8 (JumpConfigs.ParkourLaunchConfig, motion fields +0x920), 0xf3c610's (0xf3c800/0xf3c7d4)
to +0x19a0 (ParkourLaunchJumpSpeed, +0x19b8 and +0x19d0); neither has a component override. Type 0x1c (abilities'
request): +0x14d8 / +0x1ae0 (PerchJumpConfig, PerchJumpSpeed), no override. Values: parkour 2.25 m, 0.5 s, 0.5 s,
speeds 10 / 14 / 30; perch 2, 0.35, 0.3, speeds 7 / 0 / -1.
The 02:56 test set has 49 type-2 Jump entries (driver 0x5446e00) in 20 of 26 sessions, also outside SprintMount.
TSAIR011 = TSAIR010 + kind type 2 + parkour/perch motion and speed. Today's TSAIR010 cannot be regenerated byte for
byte (dev/swingkick-1 is gone, its session list is not logged; testset.1001-1957 + dev/ground_jump gives 6,013
different bytes in the per-session images). New file from testset.1001-1957 high_swings, falls_landings,
point_launch, air_tricks + dev/ground_jump; named high_swings.tsair11 so main keeps reading the old file until merge.
Checks: air_host on the 02:56 set 90,948 checks, 0 mismatches (TSAIR010: 86,916, 0); per kind every "snapshot
differs" count is equal or lower (AirTrick 4,107 -> 3,658, Fall 8,309 -> 3,304: the 715 falls after a type-2 jump
now have their config), new Jump 2: 23 host answers differ, all moving platform (as Jump 0's 31). tse_game A/B
(same binary, old images + new parts vs all new): frames.csv byte-equal on launch_swing.pad and 5 mount runs; the
three runs that stopped on type 2 now go sprint_mount -> jump@80 -> fall / wall_crawl / gta.
Sheet data/scratch/attach-port/type2/render/sheet.png (p1940a): jump at a raised ledge, crouched on it at 64,
parkour launch up the glass wall 76-112, falls back along the wall 124-148, lands at 156.

## 2026-10-02 05:45 (attach-port)

WallHunter clearance 0xf5f1a0 (`hunter_clearance`, read by TransitionJumpDownFromLedge) ported, d5b76be6 merged
ceacf945: `wallprobe_oracle` hunter init 2000 clearance cases against the exe, 0 mismatches; `>=` in place of `>`
gives 234 mismatches. Ground free-run hosting is swing-host's (their worktree); answers given to them:
HeroStateJumpLandLocal vf12 0x12e61d0 calls, after the fn_115e000 gate and until one returns true, TM +0x1c0
0x110aa60, +0xf8 0x11064e0(0), +0x1f8 0x110af30, +0x170 0x1108b50(0.2), +0xc8 0x11048d0(0.2, 0, 0), +0x330
0x1114d00(0) (ground free run), +0x6f8 0x112eb90(0x85a6f299, 0), +0x700 0x112ede0 (swim), then more. vf102's
first gate [[tm+0x658]+0x128]+0x68 is the abilities component field that is nonzero only during a ground
slingshot aim (zip.h slingshotAim); the host has none, so 0. Open: ground() runs no dropoff collect/issue,
hunterFrame or wallHunterFrame, so those are stale on GTA ground frames (step() runs them).

## 2026-10-02 06:03 (attach-port)

SprintMount's TM +0x3e0 (TransitionWebZip) is hosted: `SprintMountHost::webZip` -> Ported's `webZipLaunch`
(the point launch +0x400, as the crawl host), exit MountNext::PointLaunch -> `launchEnter`. MSM2 binds A to
both kJump and kZip (docs/re/abilities/buttons.md), so an A press within 0.5 s of the exit check sets mask bit 0
(same target) and, with a perch target and its prompt slot held, launches without the LT+RT gate. tse_game
against the head build (same tuning): launch_swing and p1537b/p1940a byte-equal; p1756a/p1673a/p1731a now go
sprint_mount -> point_launch (~80) -> launch_jump. Sheet landmount/render/sheet.png (p1756a): crouched on the roof
64-72, launch windup 80-96, leap at 104, up the wall 112, launch jump 128-144, falls along a facade 176-208.
Recorded sessions never return true from +0x3e0 in SprintMount: 98 calls on 26 sessions, masks 2 and 6 only
(no zip press during a mount); state_sprint_mount 120,742 checks, 0 mismatches. freerun_replay
swing_kick: the 18 leftovers were the melee vault loop's dropped resolve 0x109e049; spec fixed b865ec1f.
SprintMount still not hosted: +0x310 (vf98 launch to the next roof) and +0x320 (vf100 jump down), which need
swing-host's FreeRunLaunchEnv.

## 2026-10-02 07:05 (attach-port)

HeroStateLedgeVault located and ported (docs/re/swing-state-machine.md "LedgeVault", port/state/ledge_vault.cpp):
processor 0xb2388e0 (vtable 0x5446188: OnEnter 0x1219650, OnExit 0x1219810, batch 0x12198d0) and driver
0xb2389e0 (vtable 0x5446260: OnEnter 0x121a030, batches 0x121a270 / 0x121a360, CheckTransitions 0x121a080,
OnExit 0x121a200), request 0x1219c50 (0x48). It is the most common ScaledAnimToLedge exit on LS (scaledledge_host:
LedgeVault 1,840, OverLedge 1,112 of 2,952; no BeamIdle or Fall). `state_ledge_vault_oracle` 1,000,000 cases,
32M checks, 0 mismatches; first run had 343 in batch A: the exit-time test is vucomiss + jne, so a NaN exit
re-reads the event (the vault-point zero test is the same). Mutations 16/17; the survivor swaps max(left, 0)
operands, which differ only for NaN left, where dt is NaN and both give NaN. The 0.001 boundary needed a
targeted case (zero root y, rest y = +-0.001). Host: HostLedgeVault (ledgevault.{h,cpp}) on the hero graph;
HostScaledLedge::ledgeVault() gives the request (head from the driver's ledge ref, vault point). The frame-root
helper is one function, Layer0FrameRoot (scaledledge_base.h).

## 2026-10-02 08:10 (attach-port)

Ledge grab wiring (patch for swing-host, ledgegrab_wiring.patch): air Tm2b0 -> AirHooks::ledgeGrab ->
HostLedgeGrab::transition -> ScaledLedge (or the mount's SprintMount) -> OverLedge (air_.enterOverLedge with the
tracker blends) / LedgeVault (HostLedgeVault) / ScaledLedge / Fall; BeamIdle throws (ScaledAnimToLedge requests
BeamIdle with its own data, which HostBeam has no entry for). tse_game, LS roof edges (radius 400 m around Legion
Square, 0.9-1.2 m out, 1.6-3.5 m below, air.pad / jump.pad): 35 of 460 runs grab; prop ledges (radius 300 m, 1.0-3.5 m
below): 236 of ~1,700. Every grab exits OverLedge. Why, from the port (both oracle-verified): prop_ledge paths are
flags 0x19 (bit 4, no bit 5), where TransitionLedgeGrab only offers the Jump clip 8753d1dc (> 3 m below, with the
button) or the mount, and the Jump driver always leaves over the ledge; roof_edge paths are 0xed (bit 5, no bit 4),
where the Local driver's CheckTransitions forces OverLedge (f5 && !f4). LedgeVault needs a bit 5 path with bit 4
indoors, a ledge without a path component, or request +0x61 ([cache+0x1c0]). So on the generated GTA ledge data
LedgeVault is not reached by a grab. scaledledge_host now runs HostLedgeVault after each of its 1,840 forced-clip
LedgeVault exits: all leave by frame 51 (Idle), hero raised up to 2.0 m and ending within 0.000 m of the vault height.
Host camera near the origin in fall / swing_jump on head 189dd2b7 (zip-port: CameraVf36 returns the forward vector,
air.cpp) makes tse_game renders of these runs show sky; the frames.csv path of p571_b_air16: swing jump at 19 m/s,
grab at frame 40, the clip carries the hero 1.8 m in and 0.8 m up to rest at 55, over-ledge jump at 62 (12.9 m/s up).

## 10-02 08:45 rt140 attach A1 -> A2 (sidebyside's question)

Not a hunter re-pick. The swing driver's `+0x510` (the export's ax/ay/az) is the world line end on the first Swing
frame (OnEnter) and World(+0x504) = the hunter's pivot from the first UpdateMotion on; tse_game does the same (debug
print of the driver: 303.28 117.31 62.07 at 141, pivot 308.65 117.31 59.38 from 142). frames.csv `ax` is the hand
(proc +0x1ac), so rope.py compared MSM2-to-pivot with tse_game-to-hand. Recorded rt140 swing_motion: line length
+0x590 47.70 for the whole swing, simulation pivot +0x51c (step 10 PivotShift) at line-end height, 44.2 -> 41.3 m from
Peter (142 -> 191); tse_game at 274.5,-49.5 h212.5: line length 48.20, simulation pivot 45.4 -> 46.3 m from Trevor.
MSM2's pivot is 4.46 m below its line end (hunter lift, RefineSide: the volume had no room above), tse_game's is level
(lift 0 on the GTA volume). Lowering the host pivot by 4.46 m moves Trevor 0.4 m at 310, so the attach is not the 8 m.
Scripts: data/scratch/attach-port/rt140/{msm2len.py, rope.py}.

## 10-02 09:45 mover flags in the ledge hosts (f07d3e4a)

0x119e8f0(state, a, b, c) on [[state+0xf0]+0xf8] (MoverStandard): +0x154 bit 0 = a, +0x77c bit 7 = b, bit 5 = c
(disassembly). ScaledAnimToLedge's base OnEnter 0x121bc90 calls it with (1, 1, 1) after SetProcFlags(1), 0x121d150
with (0, 0, 0); ScaledLedge OnExit clears +0x154 bit 0 and +0x77c 0xa0; LedgeVault's update clears +0x77c 0xa0.
The hosts write them through ScaledLedgeFrame/SprintMountFrame::moverImage and HostLedgeVault::motion(.., mover).
sprint_mount_host: 5,904 runs, flags set after every OnEnter and clear after every exit, PASS. scaledledge_host: flags
set by every OnEnter and clear after all 2,952 exits; its one failure is the served-clip bone check (8753d1dc sync bone
0.021 m from the recording, limit 1e-3), the anim bake, unchanged by this.

## 10-02 10:45 ledge grab on main, tracker standing ledge

d835bb1d: the ledge-grab wiring (air TransitionLedgeGrab hook, Move::ScaledLedge/LedgeVault) is in Ported; tse_game
rt140 (274.5,-49.5 h222.5) frames.csv byte-identical to head over 421 frames. e4441d03: the LedgePath processor
OnEnter 0x12182b0 calls 0xf32d30 (tracker standLedge = ref, standTime = now) after 0xfaa0a0; the ScaledLedge,
SprintMount and LedgeVault hosts do the same (frame tracker/now, HostLedgeVault::enter(.., tracker, now)). The per-frame
LedgePath update 0x1218f10 also calls it, but only the beam/perch batches call that (0x1203040..0x12126c0).
scaledledge_host on testset.1002-0256: tracker set by all 2,952 ScaledLedge and 1,840 LedgeVault OnEnters; the served
clip check now fails at 0.19 m on 8cc14d2c / 8fd9a45b (new in this set, sync bone at phase 0.2006), sent to anim-blend.

## 10-02 11:50 tracker target, free-run pointOverride

d67f9712 (merged adb9593f): SprintMount OnEnter/OnExit call 0xf2edb0 (tracker +0x50 = 0, Tracker::target);
TrackerTarget 0xf32bb0 needs the markup component 0xb1f0c00, which no LS entity has.
FreeRunTargeting +0x118 pointOverride: set by the ScaledLedge processor batch 0x121c300 and the SprintMount base update
0x121d320 through 0x10a4a60 (the ledge ref point [proc+0x100]+4), cleared by the processor OnExit's 0x109d720
(xor; +0x118 qword, +0x120 dword), which fieldrefs did not list (leaf without .pdata). testset.1002-1015/high_swings:
sal_proc_tick never passes zero (9 point runs, frames 5317..7748); the fr_inputs/fr_search dumps show +0x118 change only
between hunter calls, set on the first tick and back to 0 on the state change (Run, Jump, JumpDismount, SprintMount
re-enter). 22 of 26 sessions have it set (scan.py over the set). Hosted through ScaledLedgeFrame::targeting.
RangedEntry wiring: HostLedgeGrab::transition takes a LedgeWallRun (TM +0x610), Ported answers it with
HostWallRun::requestLedge and enters through enterLedge (GrabExit::WallRun). TransitionLedgeGrab calls it only for
paths with flag 9 (InteractType 4); no LS path kind sets it (gen_ledgepaths.py KIND flags), so LS never reaches it.
tse_game rt140 421 frames byte-identical to head; mingw builds.

## 10-02 12:45 ScaledLedge / SprintMount jump down

ScaledLedgeExits::jumpDown and SprintMount Tm320 (new SprintMountHost::jumpDown, {0, dir, 0, dist, 0, b19, b1a})
go through Ported::jumpDownFromLedge (TM +0x320 0x1113f00 over the one jumpDownWorld(), also used by the pivot and
the ground free run) to downEnter: pivot, dismount, or the dive-off (TransitionGroundJump from 0x1113f00 over 5 m,
which used to leave downEnter without a request). Offline search (data/scratch/attach-port/jumpdown/search.py, 90
roof-edge starts, RT held, head 430aabb2 vs branch): same results apart from p1593_b, where head aborts on the
missing jump type 9 and the branch's SprintMount leaves at 112 in a run jump (8.5 m/s forward, 5.8 up) and lands
at 145. Both builds abort on p1785_b/p2063_b (jump camera +0x368) and on four type 9 starts. Sheet
data/scratch/attach-port/jumpdown/sheet.jpg.

## 10-02 13:50 point launch -> ScaledAnimToLedge: unreachable on LS

TM_TransitionPointLaunch 0x111cb10 takes its ScaledLedge path (distXZ < 8.2, |dy| < 5) only inside the ledge branch,
which needs TM +0x7ff bit 2 (indoors, 0x11389b0; set by the TM update 0x1102720 at 0x1102a50) with bit 4 clear, or
LedgePath +0x78 bit 15. The host never sets +0x7ff (ported.cpp reads it and throws on bit 2) and no LS ledge path kind
has bit 15 (gen_ledgepaths.py KIND). point_launch (10-02 set): 2,986 tm_pointlaunch calls, +0x7ff 0x1 or 0x3, never bit
2. No recorded ScaledAnimToLedge OnEnter in the set has +0x60 set (the 80 non-LedgeGrab ones are free-run mount 0x8c
and SprintMount 0xa0 requests; scaledledge_host mislabelled them "point launch"). Offline (tse_game, 60 air starts
4 m from LS roof edges, LT held + RT): 53 point launches, all through the launch path, e.g. p1376 to a perch 4 m across
and 1.2 m up. Only this request sets ScaledLedgeData +0x60 (ledgeBasis), so ScaledLedge's BeamIdle exit is
unreachable too. I had ported both (request data 0x121c460 + 0x12189b0; BeamIdle data 0x1209010) and dropped them
unmerged; launch.cpp RequestLedge now fails fast instead of declining.

## 10-02 14:30 SprintMount -> BeamIdle (TM +0x6d8)

SprintMount's driver (sprint_mount.cpp CheckTransitions) rests onto a beam when the mounted path's kind is not 0,
3 or 6, RT is released and the stick is under 0.05: TransitionBeamIdle 0x112e540(ledge entity, t, anim, 0x10, 0).
The host answers through HostBeam, split (abilities OK 14:01) into idleRequest (TransitionBeamIdle alone) and
requestedEntry, so Ported runs SprintMount's OnExit between them (MountNext::Perch). sprint_mount_host now also
releases everything after the mount: 8,856 runs, 432 rest into BeamIdle, all on the mounted path (entity = path
index + 1). tse_game (data/scratch/attach-port/plreq/rail.py, LS kind 4 perches within 40 m of high_swings, 3 m
back, 0.3 m above): p10535_b sprint_mount 30, beam_idle 56-188 on the perch midpoint, 1 m above it; the other 41
starts fall, swing or wall run. Sheet data/scratch/attach-port/plreq/perch_render/sheet.png.

## 10-02 15:40 HeroStateVaultDismount: port, oracle, host

SprintMountToVault's exit 0xb24ba40 was named LedgeVault in sprintmount.h and declined (STAND-IN). It is
HeroStateVaultDismount (processor 0x138, driver 0x180; docs/re/abilities/sprint-mount.md "VaultDismount").
Port port/state/vault_dismount.cpp; oracle tests/state/vault_dismount_oracle.cpp runs the binary's eight functions
(OnEnter, OnExit, batch, UpdateCollision via the batch, driver OnEnter, CheckTransitions, OnExit, batch, camera
0x133e710) against the port with every callee stubbed: 200,000 cases, 824,846 checks, 0 mismatches.
AnimClip +0x3f0 is the previous phase (UpdateCollision and the camera read it).
Host: HostVaultDismount (vaultdismount.cpp) with Ported Move::VaultDismount; SprintMount's vault exit enters it
(MountNext::VaultDismount) and its exits reuse SprintMount's (ground, fall). The collision query store
(HostSweeps), the clip copies (HostClips) and the HeroParkourTransitionEvent read moved to scaledledge_base.h,
shared with HostSprintMount. sprint_mount_host runs it after its 4,428 ToVault exits over a floor 1 m below the
roof: all leave through JumpLandIdle (stick released, no move exit) on the floor, 0.000 m off.
The ToVault request: MountHostImpl::requestVault threw, assuming no hosted caller passes the mount's b = 0, but the
ground free run (TransitionGroundFreeRun -> TransitionFreeRun(a, null, 2pi, 0, 0)) does. Now hosted: Ported enters
SprintMount's vault variant (state name sprint_mount_vault, zip class 0xb24a4e0). Its variant counts are 0x32574a0:
per TSTUNE animVars[i] (table index 0x22 + i), 0x28d1f00 -> 0x28d7de0 = the class has tag 0x6db5aa73 with that value
in a clip node's group entry or a tag binding (Graph::HasTag; VaultVariants in mount.h). Peter's graph: sprint
0xb687045a 1, walk 0x51afbda8 0. A 174-start rail sweep (before this) entered SprintMount 3 times, never ToVault.
state_ledge_vault_oracle read its case count from argv[1], which ctest fills with the recordings path, so it ran
0 cases and failed; it now reads argv[3]: 3,200,000 checks, 0 mismatches.

## 10-02 16:20 jump-down mount, vault search
TransitionJumpDownFromLedge returns true when its env.Mount (mount_.freeRunLaunch) takes a SprintMount: no drop
request is made, so downNext_ stayed None and downEnter threw 'ledge drop entry without a request' (swing-port's
swing_launch repro, from a pivot dismount's jumpDown). jumpDownFromLedge now records DownNext::Mount and downEnter
enters the SprintMount. The repro with the old 1 row/frame pad: pivot_dismount 130-133, sprint_mount 134, no abort.
Vault search in tse_game: a 194-start sweep over prop ledges (PerchType 0) within 120 m of the start entered
SprintMount 10 times and never ToVault. The step-up vault needs land[3] (the forward ray clear over 7 m and the land
sweeps 0.5-1.5 m below the top) and land[0] cleared (a drop over 0.33 m within 1.6 m): rooftop HVAC units are too
deep and the street props start in a fall.
scaledledge_host's other clips: Sprint_Vault_LR/RL blend on Vault_Distance 0x76830dab, set by SprintMount after the
entry's reads and kept on the graph. The test replays the recorded SetVars (smp_var, smd_var) in record order, 0 at
each session start: length mismatches 26 -> 3 of 29 entries with a clip (frames 6735, 5420, 5950; root at most 4.4 m
there). The clip phase window (instance +0x3d0..+0x3e0, SprintMount's entry side) is copied by Clock 0x28db140 from
the phase sync 0x28dc900 -> 0x28b9c30, which the graph port does not have.
The 3 left: HeroStateJumpDismount's OnEnter 0x12dff40 also sets Vault_Distance (its travel). peter_swing_jump_chain
6735: SprintMount 6695 set 3.439, the host reads 3.438 m of root, MSM2 5.934; peter_zip_wings 5420: 1.114 set at
4965, MSM2 1.033. No test-set spec hooks the dismount's SetVar, so the test cannot replay it; the host runs it
(port/state/jump_dismount.cpp).
