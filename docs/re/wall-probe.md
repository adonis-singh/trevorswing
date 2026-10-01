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
| 0xf56700 | UpdatePillSpaceTest: clearance, MoveTowards 3/s after 0.1 s | `update_clearance` |
| 0xf62af0 | WallHunter::IssueSingleTest: 2 sweeps + 8 side rays (the fan) | `issue_fan` |
| 0xf63af0 | fan ray collect | `collect_fan_ray` |
| 0xf5e8c0 | fan collect: okA (bit 7) / okB (bit 9), mean normals, point | `collect_fan` |
| 0xf51b20 | lane fan B along the wall-run lane direction 0x1423c00 | `issue_lane_fan` |
| 0xf51da0 | IssueJumpHuntTest: 3 rays up 30 m, ray/sweep ladder into the wall above | `issue_jump_hunt` |
| 0xf547e0 | its collect: range, ledge point +0x19d8, ok +0x1a14 | `collect_jump_hunt` |
| 0xf56370 | phase 3 body after 0xf56fe0 | `issue_frame` |
| 0xf4fd90 | collect-all (without the contour collects) | `collect_all` |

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

## Test

`tests/wallprobe/wallprobe_oracle`: maps the exe, binds ucrtbase, patches every call leaving the probe code
(`sites.inc`, generated by `gen_sites.py`) to stubs over one deterministic world, runs original and port on
copies of a random component and compares bytes 0x48..0x1ca8 plus every collision request. 20,000 iterations,
14 functions: 280,000 cases, 12.8 M checks, 0 mismatches. The world has a coherent mode (hits along the
recorded request at a set distance, mostly wall-flagged, normals near the wall) so the fan, ladder and fan-A
tap checks are reached; each threshold was mutated and the test failed.
