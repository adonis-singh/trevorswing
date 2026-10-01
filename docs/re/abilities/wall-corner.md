# Wall corner hunter (WallCornerHunter)

Owner: perch-issue. Port: `port/wallcorner/`, API `msm2/wallcorner.h`, oracle `tests/wallcorner/`. RVAs are
Spider-Man2.exe v1.131 (base 0x140000000).

Hero component at HeroPointerCache +0x298, class info 0xb1f49c0 'WallCornerHunter', 0x2358 bytes, ctor 0xf58880,
registration 0x108ef0. While the hero is on a wall (HeroMacroState bit 0x4000) it probes in 8 directions around the
hero, in the plane of the surface, for the edge where the surface meets the next one (the top of a wall, an outside
corner). Per direction it keeps the edge point, the next surface's normal and direction, and the walkable length on
the next surface in three poses; from those it decides whether there is room to stand there. Readers: the wall
crawl's ToStand and edge checks (`CornerRecord` in `msm2/wallcrawl_transitions.h`) and 0xf58ba0 (max angle).

## Phases

Phase table (8 bytes per phase). A phase runs when the component's +0x25 has bit 0 set and bit 1 clear.

| phase | thunk | body |
|---|---|---|
| 0 | 0xf57a60 | 0xf597c0(this, dt * +0x18) |
| 1 | 0xf57ad0 | 0xf59fe0 |
| 2 | 0xf57d10 | 0xf5a340 |
| 3 | 0xf57b40 | for each write-bank record i with +0x227: 0xf5ab70(this, rec, i in {0, 1, 7}) |

Phases 1 to 3 are scheduled by phase 0 (0x29ba9f0(this, 2 / 4 / 8)) when the macro bit turns on and unscheduled
(0x29ba130) when it turns off.

## Layout

| offset | meaning |
|---|---|
| +0x10 | actor |
| +0x1c | component id (the batch callback finds the hunter by it, 0x29bd7b0) |
| +0x48 | HeroPointerCache |
| +0x50 | two banks of 8 records, 0x228 bytes each (bank stride 0x1140) |
| +0x22d0 | actor matrix (rows side, up, forward, position), copied in phase 0 from [actor+0] or 0xa019980 |
| +0x2310, +0x231c | hero position and up (copies of the matrix rows) |
| +0x2328, +0x232c | MoverStandard ([cache+0xf8]) +0x70 radius and +0x74 height |
| +0x2330 | frame of the last bank flip ([0xc10e6f4]) |
| +0x2334, +0x2335 | write bank, read bank |
| +0x2336 | 0x14541f0(actor) |
| +0x2337 | macro bit seen last |
| +0x2338, +0x2344 | position and up at the last flip |
| +0x2350 | max angle in degrees: 0xf59700(this, mode) sets [0x99c1878] 90 for mode 1 (OnEnter of the spline crawl states) and [0x99c1874] 40 for mode 0 (their OnExit) |

Record (ctor 0xf57d80 sets every handle to 0xffff and +0x118 to 0):

| offset | meaning |
|---|---|
| +0x000 | 3 handles: rays along the probe direction |
| +0x00c, +0x02c | 8 handles each: follow-up rays from the hits of ray 1 and ray 2 |
| +0x04c | 3 x 16 handles: clearance ray batches, one per pose k |
| +0x10c, +0x110 | clearance sweeps or capsules (pose 0) |
| +0x114 | stand sweep (pose 0) |
| +0x118 | entity of the edge hit |
| +0x11c | probe direction; +0x128 surface normal at the hero |
| +0x134 | edge point; +0x140 edge point + 0.75 * forward |
| +0x14c, +0x158 | forward on the next surface, next surface normal |
| +0x164, +0x170 | copies used by poses 1 and 2 (normal, forward) |
| +0x17c, +0x188 | last ground normal and point within reach (pose 0) |
| +0x194 | first hit of ray 0 |
| +0x1a0, +0x1c4, +0x1e8 | per pose: last ground point, reference normal, reference point |
| +0x20c | edge distance from the hero; +0x210 angle between the surfaces |
| +0x214 | 3 floats: walkable length per pose |
| +0x220 | edge hit surface flags |
| +0x224 room to stand, +0x225 edge came from ray 0, +0x226 ray 0 hit, +0x227 valid |

Getter 0xf58b20(this, i): flip (0xf59760), then the read-bank record i. Flip: when [0xc10e6f4] differs from +0x2330,
both bank bytes are xored with 1, +0x2338 = +0x2310, +0x2344 = +0x231c, +0x2330 = frame.

## Collision requests

Every phase builds the same request: 0x2bcdee0(&req, 3), mask +6 (0xffff becomes 0) | 0x200, the hero's collision
handle excluded (0x2bd6cd0(&req, 0x2be4170(actor)), 0x2bd6bc0(&req, actor)), +0x14 &= ~1, destroyed by 0x2bd6b90.
Ray 0x2c006d0(world, &h, req, from, to, 0, 1, name), sweep 0x2c00900(world, &h, req, from, to, radius, 1, name),
capsule 0x2c007d0(world, &h, req, a, b, radius, move, 1, name). Results: peek 0x2beea90(&h) keeps the handle, take
0x2beea10(&h) sets it to 0xffff, release 0x2bff6f0(world, &h) (0x2bf3110) sets it to 0xffff.

Ray batch 0x2c00740(world, req, from[16], to[16], 0, out[16], 16, callback 0xf57fe0, user, 1, name) (to 0x2bf4bc0 on
mgr+0x90): one group of rays j = from[j]..to[j] (stride 0xc) with one handle each; the engine calls the callback per
ray with its first hit. The group's ray j is read back by 0x2bf3400(group, j, &from, &to) (to = from + delta) and
replaced by 0x2bf3e90(group, j, &from, &to).

## Phase 0 (0xf597c0)

- on = [cache+0xa8] vf+0x60(0x4000). If on differs from +0x2337: store it, zero +0x50..+0x22d0, schedule or
  unschedule phases 1 to 3, return.
- Flip. mover = FindComponent(actor, 0xb6a8850) (0x29bd860 on actor+0x80 when the u16 at actor+0x88 is above 0,
  else 0x29bea20 on actor+0x58). Copy the actor matrix, radius, height, 0x14541f0(actor), position and up. Return
  when off.
- Per write-bank record i: angle = float(i) * 0.785398. Normal = hero up; with a mover, the first valid of three
  surface samples 0x152db40(mover, &out, row, col) (valid: out+0x24, normal: out+0x0c) replaces it. (row, col) per
  i: 0 (1,0)(1,1)(1,2); 1 (0,0)(0,1)(0,2); 2 (0,3)(0,2)(0,4); 3 (0,7)(0,6)(0,5); 4 (1,7)(1,6)(1,5); 5 (2,5) and then
  the two entries direction 4 left on the stack, (1,6)(1,5); 6 (2,3)(2,2)(2,4); 7 (2,0)(2,0)(2,2).
- f = Normalize(fwd - ((fwd.x n.x + fwd.y n.y) + fwd.z n.z) n). Zero the record's +0x118..+0x128, +0x134..+0x1a0 and
  +0x20c..+0x228, direction = RotateAxisAngle(f, n, angle), valid = 1.
- 0xf5a550 per valid record: with h = radius, n the record normal, d its direction, p the hero position:
  ray 0 (limit 1) from a = h n + p to 3d + a; ray 1 (limit 8) from c + 3d to c with c = p - 0.05 n; ray 2 (limit 8)
  from e + 3d to e with e = p - h n. Rays 1 and 2 run back toward the hero under the surface.

## Phase 1 (0xf59fe0, 0xf5a7f0 per valid record)

Peek rays 0, 1, 2. None hit: take all three, valid = 0. For each hit P of ray 1: ray from P + (2h n + 0.05 d) to
P + (0.05 d - (h - 0.05) n). For each hit P of ray 2: ray from P + (2h n + 0.05 d) to P + 0.05 d. Limit 1.

## Phase 2 (0xf5a340, 0xf5af70 per valid record)

- Take rays 0, 1, 2. Plane distance L(q) = |(q - p) - ((q - p) . n) n|. Ray 0 hit: +0x226 = 1, +0x194 = its point,
  best = L. Each hit j of ray 1, then of ray 2, becomes the best when best - L > 0.05 and its follow-up ray (taken
  then) has no hit. No best: valid = 0.
- +0x225 = best came from ray 0; flags, entity. N0 = n when +0x225, else -n. t = Normalize(N0 projected off the hit
  normal hn); all components within 1e-4: valid = 0.
- off = 0.05 for a ray 1 hit, else h. Q = P - off N0. u = Normalize(-hn projected off n); c = u . t; |c| > 1e-4:
  k = off / tanf(Acos(c)) when that tangent is at least 1e-4, else 0; Q -= k u.
- a = AngleBetween(n, hn). When hn is across from up (0x144eba0) or hn.y < 0, a below +0x2350 degrees makes the
  record invalid.
- R = RotateAxisAngle(d, n x hn, a). Edge point Q, ahead Q + 0.75 R, forward R, normal hn, copies for poses 1 and 2
  and for the reach point, distance |Q - p|, angle AngleBetween(hn, n).
- Records 0, 1 and 7: B = BasisFromDirection(Normalize(N0 projected off hn), hn); 0xf58bf0 for poses 0, 1, 2.

Clearance pose 0xf588f0(k): pose 0 starts at (h hn + Q) + 0.1 B.r2 along B.r2 for 0.75 * 3; poses 1 and 2 start at
(h hn2 + Q) + 0.75 B.r2 along B.r0 and -B.r0 for 0.75 * 1.5.

0xf58bf0 (k): r = height; without +0x2336, r = 1.8 unless the pose-1 normal is across from up. Pose 0 also issues:
from the other side (+0x225 clear) a stand sweep up from the edge (0.4 radius, only without +0x2336, normal not
across from up and normal.y > 0), then two sweeps (with +0x2336) or two swept capsules from the hero to the pose
start and on along the pose direction; from the same side one sweep from the raised pose start 0.8 forward. Every
pose then issues a batch of 8 steps of len / 8: ray 2i forward along the pose direction at height r - h above the
next surface, ray 2i+1 from its end 4 m down along -hn2. Reference normal and point for the pose are reset to the
next surface normal and the ahead point. user = (id << 32) + i32(k << 16) + record index.

## Batch callback (0xf57fe0)

Per ray j of a batch, with the first hit (position +0, normal +0x10 of the hit; accessors 0x2bf95a0, 0x2bf9530) and
the hit count. The record is looked up in the write bank at call time.

- Pose recomputed from the record (B from N0 and the pose normal). seg = len * 0.125.
- j = 0: walkable length = 0.01. Even j (forward ray): returns count <= 0, so a hit ends the walk.
- Odd j (down ray): no hit, a normal more than +0x2350 degrees from the reference normal, or a point farther than h
  from the reference plane: returns false. Otherwise the walkable length grows by seg; in pose 0 while it is at most
  1.1 the forward and normal are re-derived from the edge point to the hit; reference normal and point become the
  hit's; in pose 0 within 1.35 the reach normal and point too; forward-on-surface = BasisFromDirY(hm, fwd).r2.
- Unless j = 15, the remaining rays are re-aimed along the new surface: f = direction of ray j+1 projected off hm,
  steps of seg from hm r + hp, forward rays and 4 m down rays alternating. Returns true.

## Phase 3 (0xf57b40, 0xf5ab70 per valid record)

For each pose: records 0, 1, 7 release their 16 batch handles. Pose 0: from the other side, a hit of the stand sweep
(taken only when its handle is live) or of either clearance test zeroes the walkable length; from the same side a hit
of the one sweep does. When the next surface is across from up or faces down: an angle above 90 + 15 degrees or a
no-crawl volume (0x146ad80) at the ahead point or at the reach point zeroes the pose's length, and an angle below
+0x2350 degrees makes the record invalid. A valid record has room to stand when pose 0 has at least 1.5 - 0.05 and
poses 1 and 2 at least 0.75 - 0.05.

The function also builds a basis and calls the pose function with outputs nobody reads; the port leaves it out.
0xf595d0 is a copy of the pose-0 part of phase 3 with no callers; 0xf59540 zeroes a record's results.

## Verification

`tests/wallcorner/wallcorner_oracle` runs the original functions in-process against the port: the record
constructor and getter, the callback from random states, each phase from random states, and chained frames
(phases 0 to 3 with every batch callback in order). Open: the callback's return value as the engine uses it
(inferred: false stops the batch), and the initial +0x2350 before any spline crawl state has run; both need a
recording.
