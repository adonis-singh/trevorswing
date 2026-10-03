# Web lines: RopeManager / Hero::HeroRopeManager

The web line drawn from Spider-Man's hand to the attach point (swing, zip, point launch, corner sling, wall run)
is a rope of the hero's rope manager, the component at `[cache+0x2e8]`. Port: `port/webline/`, header
`port/include/msm2/webline.h`. Tests: `tests/webline/`. Recorded with `harness/hook/specs/testset/webline.spec`.

## Classes

- `RopeManager` (vt 0x5395880, a `Component`), derived `Hero::HeroRopeManager` (vt 0x5395950). `AllyRopeManager`
  (0x5395a20) and `WebSnatchRopeManager` (0x53ab080) share the base.
- Per-frame update: Hero vf10 0x10e9550 copies the slot points to the previous-frame block, calls the base vf10
  0xaaad00, runs the delayed release timer `+0x628` (release of the two handles `+0x620`/`+0x624`), then writes
  the slot point velocities `(cur - prev) / dt`.
- Base vf10 0xaaad00 (dt): global release timer `+0x4c0`/`+0x4bc`; if any rope is live (`+0x5c`) or `+0x504` bit 1:
  vf+0xb0 (refresh the slot points); the up vector `+0x498` from the object of handle `+0x4b4` (`+0x2ec`) and the
  rotation `+0x4a4` from the previous up to it (QuatFromTo, identity when unchanged); then per rope: a positive
  delay `+0x854` counts down and releases (0xaae910) at 0, else kind 7 runs 0xaaea70 and any other live kind runs
  the rope update 0xaafef0. Then each live rope's callback `+0xa00` (with the object of `+0x9f8`), 0xaaca50 (render
  submission), and the audio priority pass.

## Handles and the pool

A handle is `index | generation << 16`. Ropes are 0xa18 bytes at `[mgr+0x50]`, count `mgr+0x58` (16 for the hero,
from the component data `+0xfc`), live count `mgr+0x5c`. A handle is valid when `index < count`, rope `+0x8cc`
bit 0 (live) and rope `+0x8ca` (generation) equals the handle's high half and is not 0.

- Acquire 0xaac7a0(mgr, &handle, kind, slot, config, flags, f984): an existing valid handle is kept. Otherwise
  Create 0xaabd20(mgr, kind, slot, config) returns the new handle; on success `+0x8d0 = flags`, `+0x984 = f984`,
  then (when config is null: vf+0x80(kind)) the rope is reset to shoot: `+0x83c = 1` (point count), `+0x848`
  (age) = 0, `+0x84c` (release time) = 0, `+0x85c`/`+0x860` (wave phases) = 0, `+0x850` (travel) = 0, `+0x854`
  (delay) = -1, `+0x18` = config, `+0x864` = config `+0x38` (width).
- Create 0xaabd20: the first rope with kind 0, else the released rope (`+0x8cc` bit 1) with the largest release
  time `+0x84c`; an occupied one is killed first (0xaac940). Zeroes the 0xa18 bytes, `+0x8c8` = index,
  generation + 1, `+0x8c0` = kind, `+0x8c4` = slot, flags `+0x8cc`: live, shooting (bit 3), bit 6 set; bits 1, 2,
  4, 5, 7 and `+0x8cd` bits 0, 1 clear. Config copies `+0x87c..+0x89c` (config `+0x130..+0x150`), render data and
  instances (render, not ported). vf+0x70(index) (Hero 0x10eb190: hero record reset and its three strand
  instances).
- Far end on an entity 0xab5290(mgr, handle, entity, &point, world) -> 0xab2800(rope, entity, &point, world): with
  `world` 0 and a resolving entity the point is stored in the entity's frame (`Mat3_Inverse` of its rotation,
  translation removed); `+0x80c` = point, `+0x830` = entity, `+0x838` (joint) = 0.
- Far end point 0xab51d0(mgr, handle, &point): `+0x830 = +0x838 = 0`, `+0x80c` = point (world).
- 0xab5230(mgr, handle, entity, joint): far end on an entity's joint, `+0x80c` = 0.
- Slot change 0xab5170(mgr, handle, slot): `+0x8c4` = slot, vf+0x78 (Hero 0x10eb640 swaps hero record [0]).
- Release 0xab25e0(mgr, &handle, _, keep): 0xaae910(mgr, rope, 0) on a valid handle; the handle is cleared unless
  `keep`.
- 0xaae910(mgr, rope, now): sound fades; with `+0x8d0` bit 5 clear: when `+0x8cd` bit 0, config `+0x124` or `now`:
  kill 0xaac940; else if not yet released: `+0x84c = 0`, flags `= flags & 0x79 | 6` (released, bit 2 = capture
  the far end frame next update) and the release sound. With `+0x8d0` bit 5 (retract): `+0x84c = 0`, flags
  `& 0xfd | 0x24`.
- Kill 0xaac940: live count - 1, clear live, kind 0, render instances and handles freed, vf+0xa8 (Hero 0x10eb5e0
  frees the strand instances).

## Slots

`slot` (`+0x8c4`, < 11) picks the hand. Four arrays of 11 world points in the manager, refreshed by vf+0xb0 when
`mgr+0x4c4 + 1 < frame (img+0xc10e6f4)` (0xaab420 stamps `+0x4c4` and runs vf+0xb8 for slots 1, 0; Hero 0x10eb680
also slots 2..5 from `[[mgr+0x508]+0x1d8]+0x48`). vf+0xb8 0xaab480 (slot i): for each array with a joint hash, the
joint's world position (entity matrix x joint matrix):

| array | joint hashes | readers | hero joints (slot 0, 1) |
|---|---|---|---|
| `+0x288 + 12 i` | `+0x1d8 + 4 i` | 0xaad920 | igLoc_LF_webStart, igLoc_RT_webStart |
| `+0x30c + 12 i` | `+0x204 + 4 i` | 0xaad440 | igLoc_LF_gunAttach, igLoc_RT_gunAttach |
| `+0x390 + 12 i` | `+0x230 + 4 i` | 0xaad3c0 | 0xacceb951 (LF_webAttach), igLoc_RT_webAttach |
| `+0x414 + 12 i` | `+0x25c + 4 i` | 0xaad340 | igLoc_LF_webEnd, igLoc_RT_webEnd |

Slot 0 is the left hand, slot 1 the right. Hero vf10 keeps the previous `+0x288..+0x30b` at `+0x510` and the
velocities at `+0x594 + 12 i`.

## Calls seen (dev/webline-1, Peter, swing + point launch)

- Swing: Acquire(kind 2, slot 0), far end point on no entity (the attach point), released at the swing release.
- Point launch: two ropes kind 3, slots 1 and 0, far end on the target entity every frame (13 frames), released
  together.
- Kind 3 slot 0 with a world far end (0xab51d0).

## Rope update 0xaafef0(mgr, rope, dt)

Config `c = rope+0x18`. Near end `N` = slot `webStart` (`mgr+0x288`), or the spline of a moving parent entity;
the aim `A` = slot `gunAttach`. Far end `F` = 0xaad4c0 (`+0x80c` through the entity / joint of `+0x830`/`+0x838`,
or the captured frame `+0x8fc` after release), stored at `+0x8e4` while the rope is not detached (`+0x931 < 3`,
`+0x8cc` bit 4 clear).

1. Age `+0x848 += dt`; `young = age < c+0x74`, `old = c+0x54 <= age`.
2. Points `n = min(c+0x30, 128)`; wave amplitude factor from the age windows `c+0xc4..+0xd4`; released ropes
   (`+0x8cc` bit 1) add `+0x84c += dt` and die after `c+0x100`; their near end falls with gravity
   (`c+0x104 * dt` along `-up`) and is pulled to keep the rope length.
3. Vf+0x88 (Hero 0x10e9af0, swing ropes kind 2): the hand curve (8 extra points with config `+0x180`).
4. Direction `d = F - N`, length `L`; the rope frame `+0x824` follows the up rotation `+0x4a4`; the wobble basis
   from the camera (0x2985240) forward projected off up.
5. Phases `+0x85c += (old ? c+0x5c : c+0x58) dt`, `+0x860 += (young ? c+0x78 : c+0x7c) dt`.
6. Travel `+0x850` = MoveTowards(travel, retracting ? 0 : 1, speed from `c+0xb0..+0xc0` by age, dt); shooting bit 3
   while travel < 1; a retracting rope dies at 0.
7. Points (when `+0x840 == 0`): sway spring 0xaaf1f0 (offset `+0x9bc`, velocity `+0x9c8`), then for each point
   `t = i / (n-1)`: `p = lerp(N, F, travel-limited t) + sway * bump(t)` plus two sine waves (`c+0x48`/`c+0x4c` and
   `c+0x68`/`c+0x6c`, phases `+0x85c`/`+0x860`, window 0xaad260) along the wobble basis; the last point at
   `lerp(N, F, powf(travel, c+0x34 + 1))`. Count `+0x83c`.
8. Vf+0x90 (Hero 0x10ea3f0): width `+0x864`, noise 0x10eb920 on the main rope's points, three strands wound
   around it (hero record, 120 degrees apart).
9. End effects (0xab39a0: impact splat, sounds), render instance transforms; vf+0x98 (Hero 0x10ead90: strand
   visibility).

## End cone (0xab39a0)

Port: `port/webline/cone.cpp`, `msm2/webline_cone.h`. The runtime supplies the model/joint operations and
collision service through `ConeCalls`; the cone state and all query/frame/length/leg math are ported.

- State 2: sweep radius 0.1 from the far end toward the near end by 0.3 m (mode 0) or 2 m; user bit 1
  uses the full near/far distance in modes 0/2. The other endpoint is 2 m beyond the far end. User bit 6
  places the cone before the sweep. State becomes 3.
- State 3: take the sweep result when ready; mode 2 skips entities with component type `exe+0xad6ec60`.
  Capture its point, normal, entity, joint and shape, including the inverse entity/joint frame. On a miss,
  keep the target point. The original proceeds to the placement/ray pass even when readiness is false.
  Spread is interpolated between config +0x168/+0x16c with `(Xorshift128() >> 8) * 0x33800001`.
  Impact messages are `0xae47a594` and (with a far entity) `0x480fa649`.
- State 4: four rays, from the cone base, toward its tip with spread along local +/-up and +/-X; reach is
  1 m for kind 3, 3 m otherwise. Each leg is placed at its hit and scaled by config +0x170. Joint hits on
  the captured entity keep their joint/local point in rope +0x944/+0x954. A leg miss without an entity
  collapses the leg to the tip. State becomes 5.
- State 5: follow the target while shooting; once shooting ends, freeze the instance and enter 6.
- State 6: follow the target, update legs on captured entity joints, update the cone frame/length.
  Config +0x175 can bypass the leg rays (state 3 -> 5/6).

Frame helper 0xab3520 reads tip joint `0x0b11bab9`. Its length is capped at one quarter of the distance
from tip to near end and interpolated between config +0x178/+0x17c by saturated twice the spread.
Normally its direction follows the last two polyline points, then SlerpDir bends its far endpoint from
the captured normal toward that direction. User bit 3 takes the tip's forward; bit 7 leaves the base
joint alone; +0x175 with config +0x176 follows the rope directly. It writes base joints `0x5a9bd765`
and `0x21b6095e`. Config +0x177 uses the negative captured entity forward instead of the rope direction.

Leg hashes, in ray order, are the table at `exe+0x9939dd0`: `0xb3c90897`, `0x0a4e820a`, `0x5ed973bb`,
`0x7d25d4b2`. Leg scale 0x99edb0 normalizes each row independently; every degenerate row falls back to
`(requested_scale,0,0)`, including rows 1 and 2. Model publication/bounds (`0x292c210 -> 0x2cf6450`)
remains a runtime operation.

Joint placement `0x2b1aaa0` (`EndConeJointFrame`) keeps the selected joint's old model matrix,
computes `inverse(oldJoint) * requestedWorld * inverse(modelWorld)`, and right-multiplies the joint
and each following descendant matrix by this delta. The descriptor's u16 +4 counts descendants;
joint records are 16 bytes and matrices 64 bytes in the same depth-first order. Replacing only one
matrix by the requested frame loses the cone's inherited leg movement.
