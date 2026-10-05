# Hero mover: MoverStandard and its ground processors

Owner: perch-issue. Ground probe (issue, aim, collect), movement mode, ground state, placement, orientation, move
submit (with the mover's own gravity vf22), move end and publish ported (port/mover). Host:
gta/plugin/src/msm2host/mover.{h,cpp} HostMover runs the frame below over World::ray/sweep/capsuleCast/overlap, with
the host states' motion (gravity included) as the queued position, in MoveSubmit's order (vf25, vf27, the body
processor's vf10 and vf13 through HostBody, then the ground processor and the job), starting from the hero mover snapshot
(gta/plugin/tools/movertuning.py, data/gta/tuning/hero_mover.tmv, the first fn_1455380 dump of falls_landings); tests/host/mover_host.cpp checks it on the recorded landing dumps;
`ported.cpp` moverFrame() runs it and the traversal takes the placed position. During the crawl HostWallCrawl's crawlMove
(displacement, RotToward to the surface normal, feet on a ray hit) stands in.

## Classes

| Class | ClassInfo | size | vtable | parent |
|---|---|---|---|---|
| MoverBase | 0xc22ae20 | 0x638 | 0x83cb4f8 | |
| MoverStandard | 0xc22b320 | 0x780 | 0x83cb718 | MoverBase |
| MoveProcessorGroundStandard | 0xc22c670 | 0x150 | 0x534b310 | 0xc22c470 |
| MoveProcessorGroundWallCrawl | 0xb6a8850 | 0x780 | 0x5484538 | MoveProcessorGroundStandard |

MoverStandard is the hero's [cache+0xf8]. Its processors are components found by handle: the active one at +0x760
(+0x764 when +0x77c bit 23), a second at +0x768, and one at +0x48 that runs after the move.

## Frame

ClassInfo +0x10 batch 0x3510fb0 (MoverBase 0x3509170 is the same code): job 0x3509870 over the movers (parallel
from 8), then vf12 on each.

Job 0x3509870, per mover with +0x25 bit 0 (dt' = dt * time scale +0x18):
1. vf10 0x350e8b0(dt'): the active processor's vf11 (+0x58)(dt'), then the +0x768 processor's vf11; +0x154 &= ~0x80;
   +0x2b8 = +0x150 (a move was queued); +0x150 = 0.
2. When +0x2b8: vf11 0x350e940, apply the move (below).
3. +0x464 = +0x158 (0x164 bytes, +0x158..+0x2bc: the state of the previous frame).
4. The +0x48 processor's vf10 (+0x50)(dt'). For MoveProcessorGroundStandard that is 0x3529830 (issue probes).

The probes the collect in step 1 reads are issued when the move is queued, from its target: the ground processor's
vf13 0x35296e0 (below) is the only writer of the probe base proc +0x50 in 0x3509000..0x3540000, and in every grounded
landing.spec frame of the test set the recorded ground point lies under that frame's own target (falls_landings:
868 of 868), not under the previous position.

vf12 0x350ebe0 -> 0x3514f20: surface material / audio messages (+0x1b0 ground entity, +0x15c contact entity,
+0x6dc > 0.001), the 0xedc4b61e message when +0x1a8 and the material changes, the material id +0x63c/+0x638. No
motion.

## Apply the move: vf11 0x350e940

- Platform: with the 0xc22b980 component, 0x3521bc0(component, &rot, &target +0x2ac, &delta, +0x77c bit 25, &out,
  +0x1ac); +0x600 = component +0xb8 (12 bytes); the delta (+0x11c..+0x124 minus +0x110..+0x118) is rotated by it and
  written back.
- +0x3b8/+0x3bc/+0x3c0 = target +0x2ac - (+0x128 + +0x134 + +0x11c) per axis. +0x11c is the queued position: the
  teleport 0x35130e0 sets it with +0x110, +0x2ac and +0x6a0; vf22 0x350f230 adds the vertical speed +0x718 (gravity
  +0x61c, floor +0x620) times dt along +0x600 (mode 1: along the ground plane) unless +0x77c & 0x30; vf27 0x3510e30
  adds the +0x740 rider's motion.
- vf26 0x350ff60, 0x3515440, vf24 0x350f4c0, vf23 0x350f490, 0x3513d10; then with the 0xc22b770 component
  0x3518880(component, +0x400); +0x77c &= ~3; +0x745 = 0.

## MoveProcessorGroundStandard

The processor's mover comes from 0x3522da0(proc) (handle); m below. Fields used: m +0x8c offset (actor space unless
m +0xb8), m +0x98 second offset (actor space, when m +0xb9), m +0xa4 sweep radius, m +0xa8 second offset along up, m +0xac probe length, m +0xb0 / +0xb4
request filters, m +0x104 up axis, m +0x154 flags (0x8000 no ray, 0x10000 long probe, 0x20000 eight side rays,
0x200000 offset added to hits), m +0x190..+0x1a4 a box (min, max) that caps the probe start.

### Issue: vf10 0x3529830(proc, immediate)

- Base P = proc +0x50 (proc +0x110 when +0x124 set: +0x50 = +0x110 first). Actor position A (0x3967b0). When
  (A - P) . up > 0 and not +0x124, P moves up to A's height along up.
- +0x121 = 0x35357e0(actor) != 0.
- Start S = (P + offset (world)) + 0x352b260(proc, &out, m +0x4c, m +0x8c), the second offset: m +0x98 rotated by the
  actor matrix (0x3967b0 again) when m +0xb9, else m +0xa8 * up. With a box (a min component nonzero; the test is
  vucomiss + jne, so NaN counts as zero): if the box centre's height along up is below S's (relative to proc +0x50)
  and not +0x124, S drops to it. S is then rebuilt as (S - base) + base either way.
- End E = P + offset - L up with L = m +0xac, or with flag 0x10000 L = |offset.y| + (+0x121 ? 5 : 2).
- proc +0x5c = S. Side vector s = actor row 2 without its up part, scaled to m +0xa4 (x = m +0xa4, others 0 when
  shorter than 1e-15 squared).
- Request proc +0x128: 0x2bce260(req, m +0xb0, 1), 0x2bd72c0, exclusions 0x2bd6cd0(req, 0x3522d10(proc)) and
  0x2bd6bc0(req, actor), +0x13c &= ~1, 0x2bce040(req, m +0xb4, 1), proc vf14 (+0x70)(req).
- Not while .data 0xc10e6f0 is set (then +0x70 = +0x78 = 0xffff, +0xc0 = +0xc8 = 0):
  - immediate: +0xc0 = sphere sweep 0x2c00950(world, req, S, E, m +0xa4); unless 0x8000, +0xc8 = ray 0x2c00720(S,
    E); with 0x20000, +0xd0.. = 8 rays from S + s_i to (E - S) + from, s_i = s_{i-1} turned i * 45 deg about up (RotateAxisAngle).
    Each result goes through proc vf12 (+0x60).
  - else, when +0x120, +0x121, +0x123 are clear: +0x122 toggles and 0x352b550(proc, req, S, E, s, m +0x4c, +0x122).
  - else: +0x70 = Coll_IssueSweep(S, E, m +0xa4), unless 0x8000 +0x78 = Coll_IssueRay(S, E) and with 0x20000 the
    8 side rays into +0x80..; then with +0x123 and not +0x120, 0x352b550(.., 1) and +0x122 = 1.
- +0x123 = +0x124 = 0.

Ported: port/mover/ground.cpp GroundIssue; tests/mover/mover_oracle.cpp runs the exe function against it.

### Aim: vf13 0x35296e0

With the mover's move queued (m +0x150): +0xc0 = +0xc8 = 0, base proc +0x50 = target m +0x2ac - m +0x128 - s up with
s = (up . m +0x134) / (up . up), 0 when |up . up| <= 1e-15; then vf10 (+0x50)(proc, 1). The parent class has the same
code at 0x3527b30 with its own offsets.

Ported: port/mover/ground.cpp GroundAim; tests/mover/mover_oracle.cpp.

### Collect: vf11 0x352a330

Slot set k = 0 when +0x120 or +0x121, else (+0x122 ? 0 : 1). +0xa1 later = 0x2beead0 of the sweep or ray handle.
Results +0xc0.. = Coll_GetResult of the 10 handles of set k (sweep, ray, 8 side rays; each through vf12). The first
sweep hit with nonzero flags is used (the loop runs on over the rest without looking at them): its position is
moved along the mover axis m +0x104 onto the line through proc +0x50 + the second offset (0x352b260), plus the
offset (world) with 0x200000, and written back into the result (0x2bf1f90). Then per ray result (the down ray, then
with 0x20000 the 8 side rays, whose unit normals go into an 8-entry table), with the first ray hit with nonzero
flags: its unit normal n_r, the sweep's unit normal n_s, d = the robust length of the up part of (sweep hit - ray
hit), and a = AngleBetween(n_s, up):
- !(d >= 0.25) (so NaN too) adds the ray hit's flags to the sweep hit's.
- m +0x5e0 < a (too steep): when !(d > 0.95 max(m +0x5dc, m +0x5d4)) and up.n_r >= n_s.up, the sweep normal becomes
  n_r (0x2bf1f60). Then, with m +0x154 bit 19 (the code also accepts a <= m +0x5e0, which cannot hold here),
  !(move direction (proc +0x50 - m +0x110, normalised) . up >= -0.1), !(height of proc +0x50 above the sweep hit
  along up >= 0) and m +0x154 & 7 == 0: the move target m +0x2ac = proc +0x50 - (that height) up.
- else !(d > 0.15) and up.n_r >= n_s.up: the sweep normal becomes n_r.
Then 0x2bf1f40 sets the merged flags and vf16 (+0x80) fills the ground record m +0x1ac from that hit.

Ground record m +0x1ac (0xa4 bytes; filled by vf16 0x3528cf0(proc, rec, result, side normals, i)):
+0x00 0x2bf1a00 value, +0x04 entity id (0x2bf1720: ((+0x8 & 0x7ff) << 20) | (+0xc & 0xfffff)), +0x08 point = hit +
up * proc +0x6c (so m +0x1b8 is the ground point's y), +0x14 hit position, +0x20 normal, +0x2c the 8 side normals
(when present, +0xa2 = 1), +0x8c material (0x2bf1920; on change the 0x68 component's +0x24c gets the material table
entry), +0x90 0x2bf1900(result, &out, 0), +0x98 hit flags, +0x9c 0x2bf18c0, +0xa0 = 1 found (m +0x24c). No hit:
0x350a890(rec) clears it.
After the hits: with m +0x154 bit 28 the path/platform lookups for proc +0x148/+0x14c (rec +0x8c), before the clear;
with m +0x154 bit 2 the record gets m +0x11c as point and hit, and the actor's row 1 / scale as normal ((0,1,0)
without the actor object), and vf17 is forced; bit 27 puts proc +0x11c in rec +0x8c; then vf17 (+0x88)(proc, force).
vf17 0x3528f10(proc, force): when m +0x24c or force, the point gets m +0x128 added and then the up part of
m +0x134 (projection on m +0x104).

Ported: port/mover/ground.cpp GroundCollect (with vf16, vf17, 0x350a890); tests/mover/mover_oracle.cpp.

## Ground state: vf26 0x350ff60 (from apply move)

dt = 0x29ba820(). mode = vf18 (+0x90) 0x350ec00: 0 standing, 1 unstandable contact, 2 airborne. +0x154 &= ~bit 24.
- Early out (mode 1, +0x716 == 0, +0x154 & 0x40007 == 0x40000, +0x77c & 0xc0 == 0): when the move (target +0x2ac -
  +0x110) is longer than 1e-4 and its direction has (+0x1cc minus its +0x104 part) . dir < 0.01, the state is rolled
  back to +0x464 (the snapshot, 0x164 bytes into +0x158), +0x1a8 = 0, the target, +0x6a0..+0x6a8 and the ground point
  +0x1b4 are shifted by +0x128, and +0x6dc = max(+0x6dc, 0) + dt. Return.
- Messages when the mode changes between 0 and not 0 (0xcba7688f leaving the ground, 0x16df9b41 landing with
  +0x238). +0x716 = mode.
- Contact time +0x6dc: mode 0: max(+0x6dc, 0) + dt; else min(+0x6dc, 0) - dt, and with +0x745 at most +0x5e4 - 0.05.
- Height above ground +0x6e0: with +0x24c, max(0, (target - ground point +0x1b4) . up +0x104); without it and with
  +0x24d, +0x6e0 = +0xac.
- +0x154 bit 2: +0x6a0 = target, +0x6b8 = its change since +0x6ac, +0x6ac = target.
- With +0x24d: mode 1 adds dt to +0x6e4, else +0x6e4 = 0; mode 2 clears +0x70c/+0x714 and, unless +0x77c bit 18 with
  ground (then +0x6a0 = ground point, return), moves +0x6a0 by the target's change without its +0x60c part and
  keeps it above the ground plane. Any other mode value goes on:
- hgt = robust length of (ground point - target) projected on Norm(+0x60c) (1/m by division here); it goes into
  the two-entry ring +0x70c[+0x714] and the ground normal into +0x6c4[+0x715]. avg = mean of the ring; |avg| < 1e-4
  resets +0x6f4 to 0.25.
- Rate +0x6f4: speed = |+0x110 - +0x11c| / max(dt, 0.01) (at least 10 with +0x77c bit 19), u = Ramp 0x424bc0(speed,
  +0x6f8, +0x6fc), w = sat((avg - 0.07) * 2.857143); goal = lerp(+0x700, +0x704, u) + w^1.35 (+0x708 - that), rate =
  (u 59.75 + 0.25) + w^1.8 (50 - that) (ucrtbase powf); +0x6f4 = MoveTowards(+0x6f4, goal, rate, dt).
- settle = MoveTowards(hgt, 0, (Norm(+0x60c) . +0x3b8 < -0.01) ? 250 : +0x6f4, dt); mv = hgt - settle, plus
  min(settle, |+0x14c|) when |+0x14c| > 1e-4 and !((up * +0x14c) . projection >= 0). Then +0x77c & 0x40000c0: mv =
  hgt (bit 26 cleared); else bit 17: mv = the ground's height above the target along Norm(+0x60c) when >= 0; else
  bit 28: when the position is above the ground plane less 1e-4 and the target below it, mv = the target's depth.
- +0x6a0 = target + mv * (the projection's direction, or Norm(+0x60c) when |hgt| < 1e-4); +0x6b8 = its change since
  +0x6ac, +0x6ac = +0x6a0.

Ported: port/mover/standard.cpp GroundState; tests/mover/mover_oracle.cpp.

## Placement: 0x3515440 (apply move, after vf26)

The actor position P of the frame, written by 0x2cf6a30 (entity +0x30, [[m +0x10]]):
- P = smoothed target +0x6a0 when vf19 0x350f070 (+0x716 != 2 and no +0x77c 0xc0).
- Else with +0x77c bit 17: the ground point +0x1b4 when +0x24c and (ground point - target) . refUp +0x60c > 0.
- Else with bit 28 (Jump/Fall batch A 0x12df410 sets it while not rising): the ground point when +0x24c, up . +0x110
  > up . ground point - 1e-4 and !(up . target >= up . ground point), up = +0x104: the frame crossed the ground.
- Else the target +0x2ac.
- Then the +0x774 component (vf11 with position + ground offset) and the +0x634 component (vf10 maps P); both handles
  are 0 in every hero dump of the test set (falls_landings, zip_wall, air_tricks: 2667 frames).

Ported: port/mover/standard.cpp Placement (the handles abort); tests/mover/mover_oracle.cpp.

## Orientation: vf24 0x350f4c0 (apply move, after the placement)

The reference up +0x60c turns toward a goal and the actor's up axis follows. +0x71c (turn) and +0x72c (yaw turn) start
as identity; with +0x77c & 0x1000 nothing else happens. A = actor transform (0x3967b0).
- +0x624 (unsigned) selects the goal: 4 no turn; 3 world up; 2 refUp itself; else +0x600. With 0 or 1, when the
  +0x740 rider and its surface resolve and the surface's +0x21b (MovingSurfacePrius UpdateRiderGravity, copied in
  0x352e24c) is set or the mode is 1, refUp and +0x600 are first rotated by the rider's turn 0x35342e0 =
  QuatMul(rider +0x70, rider +0x54).
- When any component of refUp - goal exceeds 1e-4: ang = AngleBetween; axis = Norm(refUp x goal), or Norm(A row 2)
  at 175 deg and over. snap = dt * 2 deg > ang; else ang = AngleSpringStep(0, ang, &+0x618, +0x5e8, +0x5ec, +0x5f0,
  dt). With |axis . refUp| > 0.95: turn = QuatFromTo(refUp, goal), yaw turn = 0x3512c80(refUp, goal), refUp =
  Norm(goal). Else turn = AxisAngle(axis, ang), refUp = Norm(snap ? goal : Rotate(refUp, turn)), yaw turn =
  0x3512c80(old refUp, refUp).
- 0x3512c80(a, b): identity when |a.y| or |b.y| > 0.995, else QuatFromTo of both flattened to y = 0 and normalised.
- +0x628 selects the actor's goal g the same way (4 none, 3 world up, 2 refUp, else +0x600). When A row 1 differs
  from g by more than 1e-4 and g is not zero: 0x2cf6900 sets the entity rotation Orthonormalize(BasisFromDirY(g,
  Norm(A row 2))), rows scaled by the entity's +0x70.

The hero has +0x624 0, +0x628 2, rates (-5, -15, 3.2) in every dump of falls_landings and zip_wall (1568 frames).
MSM2's traffic vehicles have UpdateRiderGravity 0 (dev/surface-street-2, 3070 updates), so on cars the rider turn does
not reach refUp. Ported: port/mover/standard.cpp Orient; tests/mover/mover_oracle.cpp.

## MoveSubmit component 0xc22b410 and the processors

The mover's processors sit in three slots, each also stored in the actor's MoveSubmit component: body +0x75c
(MoveSubmit +0x50, setter 0x3514bc0), ground +0x760 (+0x60, 0x3514cd0), ceiling +0x76c (+0x58, 0x3514c20).
HeroMoverManager 0x10bb120 (crawl mode, when HMM +0xe9d) disables MoveProcessorBodyBase 0xc22bc80,
MoveProcessorGroundBase 0xc22c470 and MoveProcessorCeilingBase 0xc22c080, then sets body = MoveProcessorBodyWallCrawl
0xb6a8a60, ground = MoveProcessorGroundWallCrawl 0xb6a8850, ceiling = the 0xc22c080 component.

MoveSubmit's update 0x3515f60, per mover (+0x48): vf20 0x350f1a0 (vf25 MoveSubmit, vf27, then the +0x774 component
with +0x154 bit 10 / 11), vf14 0x3509060, then with a queued move (+0x150) the body processor's vf10(1).
MoveProcessorBodyStandard vf10 0x35235b0: body +0x6c = position, +0x78 = queued, +0x60 = queued - position,
+0x84 = mover +0x4c, +0x95 = mover +0x89; with +0x154 & 0x2000003 == 0x2000000, not bit 26 and not 0x3513c10:
0x3526940 (3.8 KB, collision requests 0x2bcdee0 / 0x2c006c0, helpers 0x3522bb0..0x3526400); +0x154 bit 26 cleared;
vf16 (+0x80)(mover +0x4c, mover +0x4c, arg). The hero's +0x154 is 0x03060010, so 0x3526940 runs.
MoveProcessorBodyWallCrawl vf10 0x1530b40: 0x15317d0 (1.6 KB), then 0x35235b0.
0x3526940 is a capsule depenetration: the capsule's two end points (0x3526300 / 0x3526400 from mover +0x4c, plus
body +0x6c, each mapped by 0x3522bb0) are compared with last frame's ([body+0xb8] +0x6c.., +0x90 radius); when they
moved (0.001 / 1e-4), up to mover +0x88 rounds of the overlap query 0x2c006c0(world, request, segment, radius
mover +0x78) per end; each contact's closest point (0x2bf1a40(contact, 0)) pushes the end out along (closest point
on the segment 0x30d4560 -> contact) by radius - distance + 0.001 (0x3525b30), and the pushes are summed. The host's
overlap is World::overlap (tse::CollisionWorld::overlap: each primitive's closest point within the radius).
- Capsule ends: 0x3526300 (low) / 0x3526400 (high) = up +0x104 times mover +0x70 / +0x74 (hero 0.86 / 1.3, radius
  0.4, 5 rounds), or with +0x8a the local points +0x58 / +0x64 rotated by the actor (0x3967b0). Ported:
  port/mover/body.cpp BodyBegin (vf10 with 0x3526940) / BodyIssue / BodySlide / BodyCollect (vf16, vf11, vf13),
  each also for the crawl body (below), tests/mover/body_oracle. 0x3522bb0 / 0x3522e10 add / remove the body offset (body
  +0x84 = mover +0x4c..+0x54, or [body+0xb8] +0x6c) in world space with flag +0x95, else rotated by the actor.
- Order: (1) when the capsule's radius changed (mover +0x78 vs [body+0xb8] +0x90, 0.001) or either end moved since
  last frame (1e-4 squared): depenetrate both ends of last frame's capsule (sphere query 0x2c006c0 at each end, the
  pushes summed into both). (2) When the up changed (+0x104 vs [body+0xb8] +0x60, 0.001): depenetrate the centre
  sphere (radius half-length + mover +0x78) and rotate the ends about it by AngleBetween(old up, up) on old x new.
  (3) Capsule cast 0x2c00830(old ends, radius, move = new - old): the ends advance by max(fraction 0x2bf1a80, 0)
  of the move. (4) Body +0x6c = bottom end - offset; mover +0x110 (position) = it, body +0xc4 = its change.
- vf16 0x3524b30(body, mover, mover, async) issues the next cast; it returns early with +0x154 bit 20 when the
  target end +0x78 equals the start +0x6c. With +0x154 & 3 == 0 it first bends the move d = +0x78 - +0x6c: with
  bit 18 and |d| > 1e-4, steep ground (cos of +0x5e0) ahead (the ground processor's side hit +0x2bc row chosen by
  the move's octant, with bit 17 and +0x45e) or a ray 0x2c00720 from +-0.35 up whose normal (0x2bf1980) is steeper
  than +0x5e0 removes the part of d into that face; with +0x45f and +0x461 the step-up limit along the ground
  normals +0x370 / +0x3a0 (heights +0x37c / +0x3ac, mover +0x28 / +0x2c) caps the rise. Then the capsule ends at
  start and target (0x3526400 / 0x3526300, offset by 0x3522bb0 with +0x96), a reuse of last frame's async result
  when both ends are within 0.15 radius (+0xb4, 0x2beead0 / 0x2beeac0), else a capsule cast 0x2c00830 (sync) or
  0x2c007d0 (async, handle in +0x50), or with +0x154 bit 9 a sphere sweep 0x2c00950 / 0x2c00900; a zero move is
  nudged by 0.001 along the actor body's direction. Result in +0x58.
- vf11 0x3523740(body, dt), one slide step: the result is the async one (0x2bff6f0) when +0x50 is ready, else +0x58;
  vf15 0x3524b00 = hit 0 when it has hits, vf12 moves the lowest fraction to index 0 (0x2bf1b90). Without a hit, with
  +0x154 & 3, or with bit 22 and -(up . normal) > .data 0xc22c070 (0, never written) the move ends at the target.
  Else, from the start ends: f = fraction (0 below 1e-4); with f * |move| >= 0.002 the capsule advances by
  f * |move| - skin (0.003, 0.002 with +0x154 & 0xe0; .data 0xa1911ac..b4, never written), else it is pushed out of
  the hit position by the skin (with +0x4000 from the low end across up, the radius shrunk by the height above the
  hit) and f = 0. Without 0xe0, the rest of the move (1 - f) slides along the normal (move over 0.05 at more than 0.4
  to up, or bit 4) or its part across up (over 0.05); a slide against +0x60 stops. Capsule +0x7c * dt pushes away
  from the hit across up. After `rounds` steps (+0x88, +0x90 counts) the history's +0x48 / +0x54 and the target take
  the new start and the contact has no push; else start / target move, the contact (0x3523060: mover +0x158 value,
  entity, position, normal, +0x178 summed push, flags, the two s16s, +0x1a8 = 1) is written, and the move ends when
  stopped, at `rounds`, or when the +0x770 CVCResolver (0x351e160, MSM2 characters; not in GTA) has a push; else
  vf16 (sync) issues the next cast and vf11 returns 1. The ends at the target go to mover +0x190 / +0x19c
  (0x3526510). Its inline copy of 0x3525b30 orders operands differently (NaN payloads only).
- MoveSubmit's collect batch 0x3515d40 -> job 0x3516170 runs, per component, vf13 of the body (+0x50), ground (+0x60),
  ceiling (+0x58) and +0x68 processors; it runs after the submit and before the mover job (the ground's vf13 is the
  probe issue). Body vf13 0x3524970 (when +0x94): vf11 while it returns true (+0x90 counts the steps), 0x3522fa0
  (unless +0x154 bit 8, the target and with +0x1a8 the contact point += ground offset +0x128), the target +0x2ac
  mapped by the platform 0x3509670 vf10 when +0x154 & 3 == 0 (+0x634, 0 for the hero; the port aborts on a nonzero
  one), then the capsule saved in [body+0xb8]
  (up +0x60, offset +0x6c, ends +0x78 / +0x84, radius +0x90, +0x95 at +0x94); +0x94 = 0, +0x58 = 0.
  vf14 0x152ebc0 is empty; 0x3513c10 = +0x67c or +0x77c bit 29.

MoveProcessorBodyWallCrawl (vtable 0x5484968, 0x178 bytes: the standard body plus +0xd0..+0x178) overrides vf10
0x1530b40, vf11 0x1530b70, vf12 0x1531240 (`ret`: no sort), vf14 0x1531170, vf15 0x15311a0 and vf16 0x1530cd0; vf13
is the standard one. The standard steps call the overrides virtually: vf10's and vf11's vf16, vf11's vf15 / vf12, the
requests' vf14, the ray pick in vf16 and vf13's vf11.
- Shapes {low, high, radius, offset along the actor's forward} at +0xd0 + 0x10 i. 0x15315b0 picks one: +0x170 bit 2
  +0x110, bit 1 +0x100, 0x14541f0(actor) +0xd0, up +0x104 across (0, 1, 0) (0x144eba0) +0xe0, else +0xf0. 0x15314d0
  blends it: with timer +0x160 != 0 (vucomiss + je: a NaN timer counts as 0), +0x130..+0x138 = from + (shape -
  from) * (1 - clamp(2 timer, 0, 1)) with from at +0x120 (z first, then x, y; +0x13c not written), returns +0x130.
- vf15: the hit of the lowest fraction, starting from 1e30 (`!(f > best)`: the later one on ties, NaN taken); -1
  for a null result or no hits. vf14: request u16 +6 (0xffff as 0) | 0x200, then 0x2bce250(req, 0x40) (+4 = 0x40).
- vf16(body, mover +0x4c, mover +0x4c, async): async saves capsule highHeight / lowHeight / radius to +0x164 /
  +0x168 / +0x16c, sync restores them. Own request 0x2bcdee0(req, +0x80 filter), owner 0x2be4170(actor), actor, +0x14
  &= ~1, vf14 (no filter2). Move = target - start; low = 0x35260a0 (low end + start); forward = [actor] row +0x20 /
  scale +0x78 (0 when scale <= 0), zero without the object (.data 0xa0199a0, only read). Picked shape: from low +
  offset * forward to that + (high - low) * up, its radius, along the move: 0x2c00890 async (handle +0x140, +0x148 =
  0) or 0x2c008f0 sync (+0x140 = 0xffff, result +0x148), profiling label 0x5484a10 (a string). The query takes its
  filter word from the request (0x2bf69e0: u16 +6 & 0x7ff | layer bits), so vf14's +6 | 0x200 is a collision layer
  bit, and +4 the hit count (1 by default, 0x40 for the crawl). The blended shape the same into +0x144 /
  +0x150, unless 0x15314d0 returned the picked one (then 0xffff / 0). Then the standard vf16 0x3524b30, request end.
- vf11(body, dt): r1 / r2 = +0x148 / +0x150, or both from Coll_GetResult when +0x140 is ready. Timer > 0 (or NaN):
  r = r2 when r1, else timer = 0 and none; else r = r1. None: +0x50 = 0xffff, +0x58 = 0 (0x3526500). With r and a
  vf15 hit: +0x50 = 0xffff, +0x58 = r, capsule highHeight += radius, lowHeight -= radius, radius = blended shape's.
  Then the standard vf11, and the capsule is restored from +0x164..+0x16c on every path.
- vf10: 0x15317d0, then the standard vf10. 0x15317d0, with +0x170 bit 0, +0x154 & 3 == 0 and |queued - position|
  over 0.001 on an axis: lim = 0.75 (.data 0x99c187c, only read) * 0.9 / Cos(22.5 deg), dt = the double at
  0xc10e6e8. For each WallCornerHunter record 0xf58b20([[body +0x158] +0x298], i < 8) with +0x227 and not +0x225:
  when |point - queued| < lim and angle +0x210 > hunter +0x2350 degrees, d = unit (point - position); a queued move
  toward the point loses min(lim - |point - queued|, its part along d) along d, and the queued position moves back
  along d by dt *
  clamp(Approach(|v|, 0.5, 2, 2, dt) - back, 0, (lim - |point - position|) / dt), where v is (actorDelta +0x2d4 -
  +0x3c4 - velocity +0x304) / +0x44c along d (only when |point - position| < lim and v . d <= 0) and back = -(move
  along d) / dt when the move does not head toward the point. Lengths by the largest component.

## Move submit: vf25 0x350fb60 (after the states, before the job)

MoveSubmit 0x3515f60 -> vf20 runs it after the states and before the mover job (dev/vf25-order-1).
- +0x77c bit 31: +0x2b8 = 0, return. Without a queued move (+0x150) the position is taken from the actor (0x29ba760,
  0x3509a00); the port aborts there.
- +0x77c bit 24: target +0x2ac = position. +0x744 = the rider step (0x352e1c0 on the +0x740 rider with the ground
  found or an attach entity).
- +0x77c bit 2: cleared; else up +0x104 = refUp +0x60c. +0x2ec = up, +0x450 = Dt, +0x2e0 = +0x2f8 = +0x600, move
  +0x2bc = queued - position.
- 0x3511840 when +0x77c & 0xc000 != 0xc000 and +0x73c is neither 0 nor NaN (not ported; +0x73c is 0 for the hero).
- vf22 0x350f230, the mover's own fall: with +0x77c & 0x30, +0x718 = 0. Else (dt = vf21 0x29ba820) when 0 >= +0x6dc
  (off the ground): n = max(dt * +0x61c + v, +0x620), v = (v + n) * 0.5, +0x718 = n (v = old +0x718). In mode 1
  without +0x77c 0xc0 and +0x154 & 3: dir = Normalize 0x38a3d0(+0x2f8 - +0x370 (+0x2f8 . +0x370)), v = max(v, -5)
  unless +0x77c bit 21; else dir = +0x600. queued += dir * v * dt. The hero has -10 and -60. On the ground v is 0
  (vf23 clears it), so the queued position moves only off the ground and while sliding in mode 1.
- 0x3511140, the standing move bent onto the ground: see port/mover/standard.cpp ShapeMove (+0x6e8, +0x14c).
- +0x770 CVCResolver vf10/vf11 (MSM2 characters, not hosted).

+0x77c 0x20/0x80 belong to the states: SwingProcOnEnter and the fall processor's OnEnter set 0xa0, their OnExit
clear it (0xffffff5f), FallUpdateA clears 0x80 and sets bit 28; the dumps show 0x8000 between states, also around
Idle and Run, so on the ground vf22 runs (testset/abilities_ground, GetHeroPointerCache). The jump states' processors
(HeroStateJumpBase OnEnter / vf13) do the same. On the host the order matters: the old state's OnExit before the new
one's OnEnter, or the swing runs with 0x8000 and vf22 drops the queued position each air frame.

Ported: port/mover/standard.cpp Submit, Gravity, ShapeMove; tests/mover/mover_oracle.cpp (8 of 8 Gravity mutations
caught).

## Move end: vf23 0x350f490

+0x718 = 0 unless 0 > +0x6dc (comiss + jbe: NaN clears too) and +0x77c & 0x30 == 0.

Ported: port/mover/standard.cpp EndMove; tests/mover/mover_oracle.cpp.

## Publish: 0x3513d10 (end of apply move)

Copies the working state into the frame record the states, the hunters and the camera read. A = actor position
(0x378800), up = +0x104.
- +0x2c8 = target - +0x110 (the frame's move), +0x2d4 = A - +0x110 (with +0x154 bit 29, +0x140 when A - +0x110 is
  within 0.002 of it per axis; the bit is cleared). +0x2ec = up, +0x2f8 = +0x600 (surface normal), +0x43c = +0x718.
- +0x440 = (A - ground point +0x1b4) . up with +0x24c, else 9999999. +0x444 = A.y - +0x25c with +0x278, else
  9999999. +0x448 = |(+0x284 - target) projected on up| with +0x2a8, else 9999999.
- +0x45c = mode +0x716, +0x45d = +0x1a8, +0x45e = +0x24e, +0x45f = +0x24c, +0x460 = +0x278, +0x461 = +0x2a8,
  +0x462 = ground normal . +0x60c < +0x6f0 (with ground).
- Ground copies: +0x370 normal, +0x37c point, +0x400/+0x410 rec +0x04/+0x00, +0x420 material, +0x430 rec +0x90,
  +0x458 rec +0x98; while standing also +0x3d0 normal and +0x3dc point. The +0x250 record to +0x388/+0x394/+0x404/
  +0x414/+0x424, the +0x27c record to +0x3a0/+0x3ac/+0x408/+0x418/+0x428, +0x158 block to +0x3e8..+0x41c/+0x42c.
- +0x304 = velocity of the +0x740 component (0x3534250) or 0; +0x454 = frame id .data 0xc10e6f4.
- The +0x250 record has its valid byte at +0x278, the +0x27c record at +0x2a8 (8 bytes after its material).

Ported: port/mover/standard.cpp Publish; tests/mover/mover_oracle.cpp.

## Movement mode: vf18 0x350ec00

- +0x154 bit 24 set: 2. Bit 2 set: 0. No +0x24d: the stored +0x716. No ground (+0x24c): 2.
- h = (target +0x2ac - ground point +0x1b4) . reference up +0x60c. v = the +0x2bc velocity (/ +0x450 when > 0)
  projected on +0x2ec; vu = |v| when v . up +0x104 > 0, else 0. s = (+0x600 . up) * +0x718. When +0x5e0 changed,
  +0x6ec = +0x5e0 and +0x6f0 = cos of it (0x506fc9b).
- Ground candidate when: contact time +0x6dc >= 0 and not (+0x77c bit 13 with s + vu >= 0.005), and
  +0x5dc <= h' <= +0x5d4 where h' = h - (the +0x3b8 move . +0x60c) when that is below -0.05, else h; or when
  +0x6dc < 0 / the bit-13 case, h <= 1e-4 or h <= +0x5d8, and not (bit 13 with s + vu > 0.005).
- Candidate: request with filter +0xb0, the +0x760 processor's vf14 (+0x70)(req); 1 (unstandable) when the request's
  material mask misses +0x244, or +0x77c bit 22, or the ground normal . +0x60c < +0x6f0 (too steep), or +0x717 ==
  material +0x238 (and not -1); else 0. Not a candidate: 2.
- The steepness test reads +0x6f0 before the cosine update, so a +0x5e0 change applies from the next call.

Ported: port/mover/standard.cpp MovementMode; tests/mover/mover_oracle.cpp.

## HeroMoverManager history: push 0x350e240, speed vf26 0x350bac0

- HeroMoverManager (vtable 0x542c658, the hero cache +0xf0) keeps a ring of the last 60 mover frames: pointer
  +0xd00 (inline storage +0xd0, constructor 0x350a950), capacity +0xd08 = 60, newest index +0xd0c and highest
  index written +0xd10, both -1 when empty.
- Entry (0x34 bytes): actor position, Normalize(delta), delta = MoverStandard +0x2d4 - +0x3c4 (0 when +0x2b8, a
  move was queued, is clear), delta - +0x304, dt.
- Push 0x350e240 runs from the manager's frame update 0x350abc0 (vf10, shared with BotMoverManager). It also
  sets +0xd14 = max(+0xd14, vf27(10 s, horizontal)); no reader of +0xd14 is hosted, so it is not ported.
- vf26 0x350bac0(this, float, u8 window, bool offPlatform) -> vf27 0x350b910 -> vf23 0x350b700 -> vf29
  0x350bb20: sum the newest entries' delta (or delta - +0x304) and dt, including the entry whose dt takes the sum
  past the window, divide by the time when it is above 1e-4, return the length. vf26 converts its u8 argument
  to the window (vcvtsi2ss of r8b) and does not read its float argument, so the point launch's (0.2, 1, 0) and
  HeroTraversalCameraShaker's (3.0, 1, 0) both average the last 1.0 s.
- vf22 0x350b810(this, &out, float window, bool offPlatform) returns vf29's velocity (vf23 also builds its
  direction, which vf22 drops). The crawl's ToFall reads it with (0.1, 1).

Ported: port/mover/history.cpp; tests/mover/history_oracle.cpp (1M speed, 1M velocity and 250k push cases against the exe).

## MoverManager lift block: +0xd18..+0xdb3 (the states' "feet")

- Four offset channels, each a current value moving toward a target at a rate per second, written into the
  MoverStandard with a world flag (actor space otherwise): capsule +0xd18 target / +0xd24 current / +0xd30 rate /
  +0xd34 world / +0xd36 ceiling -> capsule offset +0x4c, +0x89; probe +0xd38.. -> +0x8c, +0xb8; +0xd58.. -> +0xbc,
  +0xdc; +0xd78.. -> +0xe0, +0x100. Radius block +0xd98 target, +0xd9c from, +0xda0 current, +0xda4 rate, +0xda8
  scale, +0xdac t; +0xdb0 is copied to capsule.pushSpeed.
- Setters 0x350d190 (capsule; also a ceiling flag), 0x350d2f0 (probe), 0x350d4b0, 0x350d030 `(m, &v, world, rate,
  b1)`: a rate under 1e-4 snaps the channel and writes the mover now; the rate is kept when neither v nor world
  changed. Zero-target forms 0x350c8e0 / 0x350cab0 / 0x350cbb0 / 0x350c7e0 `(m, rate)`. Radius 0x899210 `(m, r,
  time)`. Body size vf16 0x350b270 `(m, &MoverBodySize, scale, deferred, _)`: without the deferral it stores the size
  at +0xdd0 scaled by the actor's y / z scales (0x350c760), blends the radius to it over 0.25 s (0x899210) and
  writes capsule bottom / top (times scale) / radius, 5 rounds, the filters +0xdb4 / +0xdb8 / +0xdbc and the probe
  sizes (+0xa4 / +0xc8 = min(radius / 2, cap), +0xa8, +0xac, +0xcc = max(up, 2), +0xd0, +0xd4 = 0x11). The hero's
  callers first store it at +0xe48 (0x10bb290, +0xe9f = 1). The crawl settings are one such call (0.3, 0.775, 0.025).
- Update 0x350daf0 (batch A of ClassInfo 0xc22b210; the hero's from its batch 0x10bbd60, after the joint lift):
  radius blend, then each channel stepped with StepTowardV 0x3114020 and written; with the ceiling flag and recordC
  valid the capsule offset is shortened so the capsule's top stays under recordC (actor rows over their scales,
  .data 0xa019980 without an actor). +0xec = max(radius / 2, 0), +0xf4 = -highHeight.
- Constructor 0x350a950: every channel zero in actor space, radius 0.4 (0x899210(0.4, 0)), scale 1, push 0.
- Hero batch 0x10bbd60: while HeroAnimMovePillTracksJoint (handler 0x10bad20, registered by the constructor
  0x10b9980) has put a joint hash in +0xf40, the joint's actor-space position within 0.2 of the ground plane sets the
  probe and capsule lifts to its x, z at rate 2. Then 0x10bc630 (a +0xef8 capsule-ends blend), UpdateAltMoveActivation
  0x10bb420 (collision filters 0x350d2c0 / 0x350d150 at speed), the base update, 0x1453880.
- Wall states' feet: 0x350d190, 0x350d2f0, 0x350d030 with world 1, rate 0 (msm2::mover::WallFeet). Every crawl
  frame of falls_landings has +0x89, +0xb8 and +0x100 set, as that call leaves them.

Ported: port/mover/lift.cpp; tests/mover/lift_oracle.cpp (300k chains of setters, radius, body size and update
against the exe), tests/mover/lift_replay.cpp (mover_lift.spec). Hosted (claude-groundexit 10-05): HostMover::lifts with the
non-crawl callers (wall run, air, run, launch); PENDING "Hero mover lift block" lists what stays a STAND-IN.

### Hero lift reset and capsule blend

- HeroMoverManager +0xe8c..+0xf43 is `HeroLifts` in `msm2/mover_lift.h` (other hero fields in the gaps are
  preserved). Settle 0x10bcb40 uses +0xe98 as the blend, +0xe9c to restart it and +0xe8c as the saved actor
  position: approach 1 at 12.5/s on restart; approach 0 when grounded (+0x6dc > 1e-4), over 1 m from that
  position or without a saved position. Radius scale +0xda8 = 1 + blend/2; probe radius +0xa4 approaches
  `0.92 * radius * scale` by the blend. The absent-actor position from 0x378800 is {-1048580, -1048580, -1048580}.
- Capsule blend 0x10bc630 advances +0xef4 by 2*dt, capped at 1. Saved world up +0xed0 and saved capsule
  low/high/probe heights +0xee8/+0xeec/+0xef0 blend toward the mover's refUp * current heights. Inverse of
  the actor's 3x3 puts the capsule ends (+0x58/+0x64) and probe offset (+0x98) in actor space; the probe
  starts at phase 0.4 (factor 1.6666666269302368). Local flags +0x8a/+0xb9 remain on until phase 1. Cancel
  0x10ba850 clears those flags only when +0xef8 is active.
- Reset 0x10bae50 dispatches 0x350cfe0 with +0xf38 when nonnegative, otherwise 1, then sets +0xf38=-1.
  An active joint +0xf40 clears capsule/probe targets at rate 1; settle runs with dt 0; mover flag 6,
  hero mode +0xf20 and flags +0xf12/+0xf30 clear. The manager dispatch is vf11 (down), vf12 (ground),
  vf14 (body selection, offset clears and ground settings), vf13 (facing), in that order. `LiftResetWorld`
  exposes these four engine calls; their implementations are not part of this numeric helper port.
- Oracle on shared head de41d92b: 300,000 random/special-value chains across all 16 call kinds, 0
  mismatches; compares lift, body, hero blocks, the whole MoverStandard and reset call order/arguments.
  Recording replay on repaired post0005-wallcrawl/-wallrun: 1,769 batches, 19,459 checks, 4 differences
  in crawl frame 5292 where batch vf15 selects a new body size. `hmm_size` input requested from the harness;
  the replay does not mask these differences. No lift hosting until that input and caller coverage pass.

Body-size selection vf15 0x10b9ff0 is `SelectHeroBodySize` (shared 56dad6ad). No cache config means no writes.
The override flag +0xe9f selects +0xe48. Otherwise macro 0x4000 without 0x10000 selects config mode 6;
without actor-height mode its top is `0.8 - radius`, and +0xebd raises its bottom by 0.2. Default modes are
2 for macro 0x100, 3 for current class IsA(.data 0xb23f8f0), 1 for targeting kind 0x248b72be, otherwise 0.
A missing macro selects mode 0 directly. Every selected size calls vf16 with config scale, no deferral,
request 1. A change of +0xebc completes the radius blend (rate 0, phase 1). `BodySelectionWorld` exposes
the original config, macro, class, targeting and actor-height queries. Shared oracle: 300,000 chains,
2,629,181 calls across 17 kinds, 154,967 selector calls, 0 mismatches. Real config/query recording coverage
is still pending; the random oracle checks their order/arguments and the original vf16 numeric effects.
