# port-attach log (SwingPointHunter: attach-point query, scoring, selection)

Owns `port/attach/`, `port/include/msm2/attach*.h`, `tests/attach/`, `harness/hook/specs/testset/attach.spec`,
`docs/re/attach-points.md`, this log.

## Handoff

- Ported and bit-exact: GatherVolumes 0xf423e0, GenerateCandidates 0xf43170 with all callees and the
  scorer, IssueLineTests 0xf49a60, SelectBest 0xf4a540 (`port/attach/`, API `port/include/msm2/attach.h`).
- Tests: `attach_rec` (recorded, four stages) and `attach_oracle` (original code in-process, recorded and
  mutated inputs). Run: `build/tests/attach/attach_rec data/recordings tests/testset.txt`, or with
  `ATTACH_SESSIONS=a,b`. 0 mismatches on every session run so far (entry below).
- The test set re-recording started 19:54 by the harness uses the union spec that includes attach.spec;
  `tests/testset.txt` still lists only the old `swing_from_midtown_save` (no attach hooks) until it swaps.
- Not ported: UpdateInputState 0xf41830 (+ 0xf415c0, 0xf4a6d0), SlopeBounds 0xf4a9b0, HuntNow 0xf4a1f0,
  CommitHistory 0xf4a070, SwingCollider (0x14684c0 update, IssueSwingLineTest, IssueLookAheadTests).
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
