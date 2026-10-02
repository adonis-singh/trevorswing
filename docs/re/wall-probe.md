# WallContourProbe

Hero component at HeroPointerCache +0x290 (0x1ca8 bytes, registered by 0x108d70 under the name
`WallContourProbe`). While the hero is in a wall state (HeroMacroState vf 0x60(4)) it casts rays, sweeps and a
swept capsule at the wall in front of the hero every frame and keeps what they hit: the wall point and normal,
two columns of tap rays up the wall, the clearance in front of the hero, how far the wall goes up, a ceiling
sweep, two WallHunter fans and three contour searches.

Readers: the wall run (`docs/re/wallrun.md`, port/wallrun: `WallRunProbe` in `msm2/wallrun_layout.h`) reads the
tap records +0x38c, capsule +0x1160/+0x1164, wall point/normal/flags/valid +0x11b0..+0x11fe, ceiling
+0x1224/+0x1240, range +0x19c8 and clearance +0x1c84 (0x1414020). CheckTransitions reads +0x11bc..

Port: `port/wallprobe/wallprobe.cpp`, API `port/include/msm2/wallprobe.h`. Test:
`tests/wallprobe/wallprobe_oracle.cpp` (original code vs port, in-process). Owner attach-port.

## Frame order

0x108d70 registers three batches in the component's phase table (0xb1f48c0, 8 bytes per phase):

| phase | batch | per active probe | when inactive |
|---|---|---|---|
| 0 | 0xf4f570 | UpdatePillSpaceTest 0xf56700(dt), then collect-all 0xf4fd90 | 0x29ba130(this, 1): unschedule phase 0 |
| 3 | 0xf4f620 | 0xf56370(dt): wall state 0xf56fe0, then the issues | reset 0xf535b0 + 0x29ba130(this, 8) |
| 5 | 0xf4f4f0 | contour issue 0xf55ff0 | 0x29ba130(this, 0x20) |

dt is the frame dt times the component time scale +0x18. Phase 0 collects what phase 3 issued the frame before.
The unschedule masks (1, 8, 0x20) are the phase bits, so phase 0 runs before phase 3 in a frame. Host entry:
`msm2::wallprobe::frame(p, world, basis, dt)` does phase 0 then phase 3 (no phase 5).

## Functions — high (every instruction read; oracle test 0 mismatches, branch mutations caught)

| RVA | name | port |
|---|---|---|
| 0xf4f3f0 | vtable slot 0 after the cache link: defaults, reset | `activate` |
| 0xf535b0 | Reset | `reset` |
| 0xf53160 | IssueProbeTapTest: column 1 along up at 0.33 m, column 2 straight up at 1.25 m, 24 rays each | `issue_taps` |
| 0xf55ae0 | tap collect (column 1 sorted hits, bit 0x80 from a further hit within 0.5 m) | `collect_taps` |
| 0xf51430 | IssueGroundTest: 3 sweeps + 7 rays 10 m along -normal | `issue_ground` |
| 0xf53b60 | its collect: wall point, side points, wall normal (0.9 facing gate), valid1/2 | `collect_ground` |
| 0xf50f40 | IssueBodyTest: capsule moved 30 m up the wall | `issue_body` |
| 0xf56700 | UpdatePillSpaceTest: clearance, MoveTowards 3/s after 0.1 s (one 0x107dd60 call, +0xb4 then +0xb0) | `update_clearance` |
| 0xf62af0 | WallHunter::IssueSingleTest: 2 sweeps + 8 side rays (the fan) | `issue_fan` |
| 0xf63af0 | fan ray collect | `collect_fan_ray` |
| 0xf5e8c0 | fan collect: okA (bit 7) / okB (bit 9), mean normals, point | `collect_fan` |
| 0xf51b20 | lane fan B along the wall-run lane direction 0x1423c00 | `issue_lane_fan` |
| 0xf51da0 | IssueJumpHuntTest: 3 rays up 30 m, ray/sweep ladder into the wall above | `issue_jump_hunt` |
| 0xf547e0 | its collect: range, ledge point +0x19d8, ok +0x1a14 | `collect_jump_hunt` |
| 0xf56370 | phase 3 body after 0xf56fe0 | `issue_frame` |
| 0xf4fd90 | collect-all (without the contour collects) | `collect_all` |
| 0xf55f30 | wall normal input (p, unused, &normal, &offset, timed): rawNormal, flattened normal, offset, wallTime | `set_wall_normal` |
| 0xf509c0 | ledge point: collect-all, then walks tap column 1 upward while hits are crawlable (0x200) and continuous | `ledge_point` |

0xf56fe0 is host input (`WallBasis`, `set_wall`): offset := 0; laneAngle +0x80 and +0x84 from 0x144db50(actor,
.., 0x4453c00, 0x73420c96); active := vf 0x60(4); then the first present wall state component sets up/normal/
offset: 0xb25eed0 (up +0x24c, normal +0x35c, offset +0x468), 0xb25cea0 (+0x1d8, +0x1f0), 0xb25cda0 (offset
0x140c060, runs wallTime +0x1ca0), 0xb25f3c0 / 0xb25d0a0 (normal, up = actor up minus its normal part, (0,1,0)
when |up.normal| > 0.8), 0xb25e260 (normal = -(+0x434), up 0x141a4a0), 0xb24c240 (0x13452c0 normal, up (0,1,0)).
`normal` is always rawNormal flattened to (x, 0, z) and normalized (max-abs scaling, then 1/sqrt(z^2 + x^2)).

## Not ported

- Contour searches +0x1a18 (3 x {search 0x94, result 0x34}): issue 0xf55ff0 -> 0xf50320 (281 lines) /
  0xf52650 (498 lines), collect 0xf55640 (also 0x29bd7b0 on search +4, bit 19 of the object's +0x78). The
  port keeps only collect-all's final check on them (+0x1c6c). The oracle stubs the three 0xf55640 calls.

## Constants that are not the nearest float

0.55 = 0x3f0ccccc and 5.0 = 0x409fffff in 0xf56700. The reach test (0xf53160, 0xf51da0, 0xf547e0) is
`sinf(cfg+0xc0 * 0.0174532924) > up.y ? cfg+0xbc : cfg+0xb8` with sinf 0x506fc95 (not cosf).

## Globals

No code writes these; the port uses the shipped values: 0x99e7860 = 1 (fan collect early-out not taken),
0xb1f48b3 = 0 (fan A single), 0xb1f48b4 = 0 (debug hit reads), 0xb1f48b5..b7 = 0 (contour args),
0xb1f48b8 = 0 (fan B single).

## World interface (`msm2::wallprobe::World`)

actorPosition 0x29ba760, heroConfig 0x107dd60 (+0xb0 heightBase, +0xb4 height, +0xb8/+0xbc reach, +0xc0 reach
angle), ray 0x2c006d0, sweep 0x2c00900, capsule 0x2c007d0, sweepNow 0x2c00950 (answered in the call), result
0x2beea10 (sets the handle to 0xffff; null when unfinished or no hit), live 0x2beead0, entity 0x2bf17e0, lane
0x1423c00, moverRadius [cache+0xf8]+0x78. Filter = 0x2bcdee0 preset + nonzero addMask ORed in (0xffff counts as
0) + hit limit; requests always exclude the hero (0x2be4170/0x2bd6cd0/0x2bd6bc0, flags +0x14 &= 0xfe).
Hit accessors (0x2bf1a40 pos, 0x2bf1960 normal, 0x2bf1880 flags, 0x2bf1920 part, 0x2bf18b0 count) read hit 0
without sorting unless the code calls 0x2bf1b90 first (tap column 1 and the ground collect do).
platformPoint (WallHunter only): 0x29bd7b0 resolves the platform handle, 0x3525f20 maps the point through it.

# WallHunter

Hero component at HeroPointerCache +0x288 (0x2550 bytes, class info 0xb1f4cd0). It tests for walls around the
hero every frame so that TransitionWallRun 0x1127070 (port/wallrun/entry.cpp, swing-port) can decide a wall run
with ImmediateWallRunAttachTest 0xf60490 without waiting a frame. Port: `port/wallprobe/wallhunter.cpp`, API
`port/include/msm2/wallhunter.h` (shares the fan code and `World` with WallContourProbe).

## Frame order

Two batches, each for every active component (+0x25 bit 0 set, bit 1 clear):

| batch | body | port |
|---|---|---|
| A (class info +0x10, 0xf5d5d0) | 0xf64410: shape create (when +0x23dc does not resolve), collect fans 0xf63a60, clear 0xf639a0, fan 7 (0xf5e8c0, limit 0), side rays 0xf63da0, shape 0xf63450; while useDir +0x2548 rotate the actor forward about +y by +0x252c degrees into +0x2530 and by +0x2524 degrees (times +0x2528) into +0x253c; input update 0xf5d900 (ends with the crawl surface test 0xf5fd80); tail 0xf5e050 nearest crawl cylinder | `collect_frame(h, world, input)` |
| B (class info +0x20, 0xf5d3c0) | if `on` +0x24cd (0xf61050 returns 1 always): fan issue 0xf61e90; side issue 0xf625f0 unless crawl or (state4 and not fallReact) (else sideDone = 0); +0x23c4 = 0; shape issue 0xf61460 unless crawl; fan 7 when +0x24ce: from the position (through the platform) along frame row 1 (up). Without `on`: sideDone = 0 | `issue_frame(h, world, pose)` |

A runs before B in a frame, so A collects what B issued the frame before. The attach test re-runs the three
collects itself (they are no-ops once collected).

## Input update 0xf5d900 (`update_inputs`, `HunterInput`)

- platform +0x23d4 = mover +0x75c; frame +0x23ec (rows right, up, forward, position) = frameOverride +0x24e0
  when useOverride +0x2520, else the actor transform; anim +0x242c = [cache+0x108] vf 0x80, or frame.
- wanted +0x246c: dirOverride while useDir; else wantedOverride +0x24d4 when any component compares unequal to 0
  (ucomiss, NaN counts as 0); else StickWorldDirection 0x144e060 (realign 1, window 0.02, deadzone 0, up
  (0,1,0), move axes, snap 1) when its magnitude >= 0.0001, else frame forward.
  wantedOverride is written by 0xf640c0(hunter, dir), called from HeroStateWallGraspLocal OnEnter 0x1340f70 with
  -normal (docs/re/abilities/wall-crawl.md, Wall grasp); the reset is 0xf5d140. It runs on another thread and can
  land inside batch B (testset.new/low_swings frame 8703, 0 -> (-1e-6, -0, -1)).
- vel +0x2478 / vel1 +0x2484 = MoverStandard vf 0x80(0) / (1); velDir +0x2490 = vel1 (x, 0, z) normalized when
  its flat length >= 0.001, else wanted.
- tracker104 +0x249c / tracker110 +0x24a8 = [cache+0x250] +0x104 / +0x110; sideOn +0x24cf = its +0x76f bit 5.
- 0xf61050 mode flags from HeroMacroState vf 0x60 and state components: crawl +0x2549 = bit 0x4000, cleared by
  HeroStateVentTransitionWall or HeroStateZipToVent, then set by HeroStateWallCrawlEnter; state10000 +0x254a,
  state4 +0x254b, state40000 +0x254d; fallReact +0x254c = state4 and HeroStateWallRunFallReact.
- fan 7: with fan7Standing +0x254e and the mover standing (+0x716 == 0) the range is 15 (fan7 +0x38c) and the
  height limit 15, else range 0 (6.5 at issue) and limit 4; fan7On +0x24ce = (fan7Standing or not standing) and
  mover +0x461 and limit >= mover +0x448 (NaN: false) and mover +0x2a0 & 0x280.
- +0x24d0 / +0x24d1 = 0x1098170 / 0x10981e0 on [cache+0x2c8] (no reader on the wall run path).
- Last: shapeOn +0x24cc = 0xf5fd80(H, &crawlPoint +0x24b4, &crawlNormal +0x24c0, &crawlEntity +0x23e8,
  needShape 0, range 2) (`crawl_surface_test`, below), with the actor transform row 1 as up.

## Crawl surface test 0xf5fd80, fan 7 test 0xf5ddb0 (`crawl_surface_test`, `fan7_crawl_test`)

0xf5fd80(H, &point, &normal, &entity, needShape, range), also called by the wall crawl transitions with
needShape 1: runs the collects (fans, clear, fan 7 only when pending else fan7Done = 0, side, shape); false with
needShape and no shapeHits. up = frameOverride row 1 / position row 3 with useOverride, else actor row 1 /
Driver_ActorPosition; c = up + position. A point q is near when its distance from the line through c along up
is not >= range. Candidates: fan 5 (`wanted`) when okB and its point is near: crawl attach test 0xf60c40 from c
along its dir, 5 m, and the hit near (normal = fan normal2), else 0xf5ddb0(2); then fans 0..6 but 5 whose dir
dots fan 5's >= 0.1, okB and point near (same attach test); then 0xf5ddb0(2). True when the final point is near.
0xf5ddb0(H, &point, &normal, &entity, range): fan7Done, fan7Standing or moveMode (mover +0x716) nonzero, fan 7
okB and range > its dist: crawl attach test from position + (0, 1, 0) along fan 7's dir, max(range + 0.25, 5)
long; normal = fan 7 normal2.

## Clearance shape (create in 0xf64410, issue 0xf61460, collect 0xf63450)

Create (start of batch A, while +0x23dc has no generation byte or 0x2cf5d60 does not find it, and [cache+0x80]
and its config record 0x107c610(_, 6) exist): shapeRadius +0x23e0 = record +8 (0.3 in every recorded frame);
shape +0x23dc = 0x2ce6290 instance of `\objects\test\jnb\ross_cylinder.model` (static resource 0xb1f4cc0) with
the transform diag(0.75, 0.8 - r, 0.75), then 0x2cf61a0 / 0x2cf47d0 and 0x2c0c780(world +0x1ead8, h, 9, ...).
Port: `World::createShape(scale)`; `HunterInput::hasShapeConfig` / `shapeConfig`.

IssueCrawlCollisionClearanceTest 0xf61460 (batch B unless crawl): shapeIssued +0x23c5 = 1; then only with
shapeOn, the shape found and 0x144eba0(crawlNormal, (0, 1, 0)) (|n.y| under 0.75, 0.85 for negative n.y):
u = normalize(-n.z, 0, n.x), r = shapeRadius, s = crawlPoint + r n - 0.75 u; placement = 0x311dec0 (BasisFromDirY
(n, 0x3127690 perpendicular of n) rows, s), so the cylinder axis is n. For k = 0..4: castPoint[k] = position,
shapeCast[k] = 0x2c00760 overlap cast of the shape (from and to the placement position, preset 3 | 0x200),
rays 2k / 2k+1 (+0x1ff0, stride 0x54) from position - r n -+ 0.73 u + 0.25 n to 0.5 m along -n; position
moves 0.375 u. Collect 0xf63450 (`collect_shape`): a pair counts when both rays hit with flag bit 9 and flat
normals that dot crawlNormal above 0.8; each live cast without hits whose pair counts adds castPoint[k] to
shapeHit +0x2388 (count +0x23c4). The wall crawl transitions read shapeHits through 0xf5fd80(needShape 1).

## Nearest crawl cylinder 0xf5e050 (`nearest_crawl_cylinder`, tail of batch A)

nearCylinder +0x23e4 = 0; p = frame row 3, up = frame row 1; with state40000 p.y + 2 and up = (-0, -1, -0).
Walks the hero's ledge path list ([cache+0x270] 0xfa1840(_, 5, &n), records of 0x44 bytes, actor handle at
+0x34), skipping entries whose actor does not resolve (EntityHandle_Resolve 0x34d2d20), whose [actor] path object
is null or has +0x5f != 4, or without the crawl cylinder component (0x29becd0(actor + 0x58, class 0xb1f8d50):
radius +0xa0, flags +0xb0). Per entry: closest = 0x29e7250(path, &closest, &p, &t, 0, 8), dir =
0x310f410(path + 0x80, &dir, t) (a normalized tangent in path space), D = dir through the path rows (+0, +0x10,
+0x20), d = p - closest, k = D.d, q = d - kD, u = d normalized (d when |d| is 0 or NaN), s = up.u, negated with
flags bit 1. Lengths use the max-abs method (0 when the max is not > 0, so a NaN length is 0). With flags bit 6:
radius > |q| and s > 0.5. Without: |q - (up.q) up| and |(up.q) up| not >= radius and 0.3 (no facing test).
Both: |kD| not >= 0.2 and |d| not >= the best so far (from 1e30, so equal distances keep the first). The winner's
key is (u16 actor+8 & 0x7ff) << 20 | (u32 actor+0xc & 0xfffff). Port: `World::crawlCylinders(p, out)` returns the
entries that pass the checks, with radius, flags, rows, closest and dir; the GTA host has none.

## Issues

- Fans 0xf61e90 (fansPending = 1): crawl -> 0xf61a20. state4 without fallReact -> fan 0 only, from position +
  tracker104 along -tracker104. Otherwise 7 fans from the position mapped through the platform, along forward,
  right, -right, normalize(forward + right), normalize(forward - right), wanted, velDir; all `single` (one 0.35
  sweep) when the anim graph [cache+0x50] variable 0x6341694 is 0x248b72be (0x28cc260). Filter preset 3, mask
  |0x280, exclude actor +0x23d8.
- Crawl fan 0xf61a20: v = state10000 ? forward : up; fan 0 raised from position + v (+0.5 y unless state10000)
  along -v; with HeroStateWallCrawlEnter, from its 0x13e21d0 matrix row 3 + row 1 along -row 1. Unless |up.y| >=
  0.8 (NaN passes), two clear sweeps (radius 0.25, 1.25 m up) at position + 0.6 up +- 0.25 normalize(up.z, 0,
  -up.x): clearHandle +0x23c8/+0x23cc, clearPending = 1, clear = 0.
- Side 0xf625f0 (sideDone = 0 first): with sideOn and the flat speed of vel >= 2 (NaN: no), a ray 8 m along the
  flat velocity direction from the position raised 1.25 m (+0x1cf8), then for d = 2, 4, 6, 8 rays from d along it
  to 8 m on either side of it (sideA[i] +0x1d4c toward (z, 0, -x), sideB[i] +0x1e9c the other way), each with
  `along` +0x48 = d. Filter preset 3 (no added mask). sidePending = 1.

## Attach test 0xf60490 (`attach_test`)

See the header comment: collects, fan scoring by angle to the flat velocity and to `dir` (weights move from dir
to velocity between 8 and 16 m/s), side check 0xf64790 and lateral check, the forward-reference rejection (fan 6
more than 4 m further than the chosen fan when travelling along `dir`, unless force, crawl or state4), then an
immediate 0.25 m sweep from 0.2 m behind to 5 m along the chosen fan. Getters used by TransitionWallRun:
0xf5f140 (useDir, dirOverride), 0xf5f170 (dir2).

## Lifecycle 0xf5d640, 0xf5d140 (`init_hunter`, `activate_hunter`, `hunter_dir`, `hunter_dir2`)

Constructor 0xf5d640: every request handle 0xffff with entity 0 (7 fans x 10 rays, fan 7, side, sideA/B, the
10 shape rays at +0x1ff0, the 5 shape casts at +0x2338, clearHandle); platform, exclude, shape, nearCylinder,
+0x23e8 = 0. Activation vf0 0xf5d140: zeroes fans, fan 7, side rays, 0x1ff0..0x23c8, clear request, flags,
useOverride, useDir/crawl; fan[k].sweepsOnly = 1; dir2Angle, dir2Scale, dirAngle, shape, shapeRadius = 0;
dirOverride = dir2 = (0, 0, 1); wantedOverride, nearCylinder = 0. Its cache link at +0x48 is the host's. vf7
0xf5d2c0: exclude = component 0xbe27550 +0x1c. 0xf5f140/0xf5f170 are getters: with useDir they write
dirOverride (+0x2530) / dir2 (+0x253c) and return true, else return false.

## Wall crawl tests 0xf60c40, 0xf64b70 (`crawl_attach_test`, `validate_crawl_point`)

ImmediateWallCrawlAttachTest 0xf60c40(H, &point, &entity, &origin, &dir, range): one immediate 0.25 m sweep
(preset 3 with 0x200 added, hero and +0x23d8 excluded) from origin - 0.2 dir to origin + range dir. True when the
first hit has flag 0x200; then `point` = its position and `entity` = 0x2bf1720's record packed as
(u16 rec+8 & 0x7ff) << 20 | (u32 rec+0xc & 0xfffff) (`World::entityKey`), else the outputs are untouched.
ValidatePointForWallCrawl 0xf64b70(H, &pos, &off): b = pos + off; immediate 0.2 m sweeps (preset 1) from b,
b + 0.47 up, b - 0.47 up, each to its start - (off + off); false at the first without a 0x200 first hit.

## Test

`wallprobe_oracle` hunter part (WALLPROBE_HUNTER_ONLY=1 skips the probe part): collects, side check and attach
test on random components, 200,000 cases, 707,390 checks; per-frame part runs the exe's 0xf64410 and 0xf5d3c0
with the engine stubbed (component lookups, macro state and mover/anim vtables, stick, graph variable, crawl
frame, platform map, 0x2c8 getters, shape resolve / config / create / cast, the ledge path list with fake
entities, path objects and components; 0x311dec0, 0x3127690 and 0x144eba0 run natively) on random hero inputs
(upright and wall frames, -0 and NaN components, speeds at 2 m/s +- 2e-6), plus 0xf61460 called directly with
axis, tied, vertical, NaN and -0 crawl normals, 0xf5e050 called directly (0..8 cylinders, NaN radius, NaN and
infinite offsets and directions, distances near 1e30), and 0xf64410 with shapes that do not resolve: 244,000
cases, 14,166,750 checks (47,995 frame shape casts, 53,395 direct, 2,096 creates; a cylinder chosen in 5,504
frames and 47,620 direct calls), 0 mismatches. Threshold part for 0xf5e050: radius, the offset along the path,
along up, the facing angle and a second cylinder's distance bisected (with the exe's result) to the adjacent
floats where the choice changes, both compared: 15,042 boundaries, 78,252 checks, 0 mismatches. Mutations on
0xf5e050: 29 of 47 caught, the 18 others equivalent (10 swap the operands of one add or multiply; 5 reorder the
max-abs fmax, which only matters with a 0 component next to a NaN one, which these vectors cannot have; the sign
of up's zero components; the d = 0 branch, where both versions fail the facing test). Crawl surface part: 0xf5fd80 called directly (random okB, fan 7 pending,
coherent hits for fan 7 and the shape rays, needShape, range incl. NaN): 40,000 cases, 331,388 checks, 0
mismatches. Mutations: 41 on the attach test all caught; 56 on the per-frame code, 47 caught, 9 equivalent
(NaN orderings that the speed blend or a NaN coordinate hides, -0 in an offset that cannot be -0, a bool
rewrite); shape collect 15/15; crawl surface and fan 7 all caught but equivalents (range is always 2 for the
fan 7 reach); shape create and issue 25/34, the 9 misses equivalent (commutative adds, bit-identical constants
0.75 - 0.02 = 0.73f and 0.75 * 2 * 0.25 = 0.375, NaN branches of the perpendicular unreachable behind
0x144eba0).
Wall crawl part: the exe's 0xf60c40 and 0xf64b70 (0x2bf1720 stubbed with fake entity records) on random
origins, directions (NaN components), ranges (-1, 0, NaN) and offsets (0, -0, NaN y), coherent and random hit
worlds: 80,000 cases (23,066 attachments, 17,702 valid points), 922,640 checks, 0 mismatches; 21/21 mutations
caught.

Lifecycle part: constructor, activation and getters on random memory, 2,000 cases each, 12,000 checks, 0
mismatches; 8/8 mutations caught. Probe part additions: ledge point 0xf509c0 (random tap columns with NaN
and the exact lim - 0.01 / lim - 0.4 boundaries; 2,500 true, 13,837 moved up the taps) and 0xf55f30; 18/18
mutations caught.

Recorded: `wallhunter_rec` replays wh_a (batch A), wh_b (batch B, single instance), tw_attach, wh_crawl and
wh_valid from `testset/wallprobe.spec` with every engine call answered from the recording (`rec_world.h`).
The replay needs `sel_result` post `h @rcx 4` (in the spec since 8ef1a9e). dev/wallprobe-1 (zip_wall, before
that line) found the clearance's single hero config read (fixed in 8ef1a9e).

# GTA host (`gta/plugin/src/msm2host/wallprobe.{h,cpp}`)

`WallProbeWorld` answers `msm2::wallprobe::World` from `msm2host::World`: requests are answered when issued
(0x1000 slots with generation handles; `sweepNow` uses an 8-entry ring), one hit per request, `t` = hit distance /
segment length, flags 0x6bf for map hits (0x80 wall-runnable, 0x200 crawlable) and 0x43f for vehicle boxes,
entity = 1 << 24 | GTA handle (0 for the map), `entityKey`/`entity` = the handle's low 24 bits, capsule = the
nearest of three spheres (ends and middle) swept by `move`, heroConfig = the recorded floats at +0xa0..+0xcc,
`laneDir` bound by the host to `msm2::wallrun::Lane(n, angle, 0, wall run world)`, platformPoint = identity,
one clearance shape (handle 0x01000001) whose cast is 7 line probes inside the cylinder (axis, 4 rim lines along
it, 2 diameters at mid height; the model is a radius 1 cylinder from y 0 to 1: the wh_shape object in
dev/wallprobe-4 holds the scale diag(0.75, 0.5, 0.75) at +0, model bounds centre (0, 0.5, 0) and sphere radius
1.118 at +0x40, half extents (1, 0.5, 1) at +0x50). Pass `kCrawlShapeRadius` (0.3) as `HunterInput::shapeConfig`.
MSM2 sweep hits report the contact point (deferred sweeps in testset.new/air_tricks: 23,002 of 25,427 hits are
one radius from the sphere centre along the normal), so the host's sweep must return the surface point.
`HostWallHunter`: reset (constructor + activation), frame (collect then issue, MSM2 order), attach, crawlAttach,
validCrawlPoint, dir/dir2. `HostWallProbe`: reset, setWall, frame, collect, ledgePoint.
Test `wallprobe_host` (Linux, box world: 30 m face at z = 0, hero running at it at 6 m/s): first attach at
3.0 m (range 3), point on the face, normal -z; crawl attach and validate accept the face and reject away/off;
probe valid 9 of 10 frames on the face, ledge point on the face; 44 checks, 0 mismatches.

## Test

`tests/wallprobe/wallprobe_oracle`: maps the exe, binds ucrtbase, patches every call leaving the probe code
(`sites.inc`, generated by `gen_sites.py`) to stubs over one deterministic world, runs original and port on
copies of a random component and compares bytes 0x48..0x1ca8 plus every collision request. 20,000 iterations,
14 functions: 280,000 cases, 12.8 M checks, 0 mismatches. The world has a coherent mode (hits along the
recorded request at a set distance, mostly wall-flagged, normals near the wall) so the fan, ladder and fan-A
tap checks are reached; each threshold was mutated and the test failed.
