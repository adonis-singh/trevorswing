# Landing predictor (PredictTrajectory 0x1455380)

Port: `port/predict/landing.cpp`, `port/include/msm2/landing_predictor.h` (block layout with offsets).
Tests: `tests/predict/landing_oracle.cpp` (original exe functions in-process, random states),
`tests/predict/landing_test.cpp` (replay of `harness/hook/specs/testset/landing.spec`).

## Functions

| RVA | Name (assert strings) | What |
|---|---|---|
| 0x1455380 | `PredictTrajectory(Actor*, TrajectoryResult*, const Vec3& pos, const Vec3& vel, float accel, float maxTime, float radius, const Vec3* up, float offset, uint flags)` | reads last frame's casts, writes the landing fields, then calls the issue |
| 0x1454d00 | `IssueTrajectory` (same arguments) | arc points, segment midpoints, issues the casts |
| 0x1456130 | reset `(TrajectoryResult*, bool full)` | initial field values; `full` also zeroes midpoints, arc and the 48 handles (to 0, not 0xffff) |
| 0x46bbf0 | quadratic `(float* r0, float* r1, a, b, c)` | r0 = q/a, r1 = c/q; a == 0 (or NaN): linear (-1/b)·c, both FLT_MAX when b == 0 (or NaN); disc < 0: FLT_MAX |
| 0x28a5b60 | `(Actor*)` | whether the midpoint casts are issued (probe permission of the actor's record) |

Callers of 0x1455380: HeroStateJump batch A 0x12df410 (proc +0x108, `(actor, proc+0x108, &pos, &vel,
-proc+0x3b8, remaining, 0.3, null, offset, 1)`), wall run 0x141a8b0 / 0x141ac10, 0x9952d0, 0xb09f40, 0xb0a3c0,
0x1240890, 0x1248310, 0x1259840, 0x12fbdc0, 0x181cce0, 0x1822400. 0x1454d00 is also called directly from 0x125ac00
and 0x1823120. Only the batch A call site is recorded by `landing.spec`.

## Algorithm

The arc is `p(t) = pos + vel·t + up·(accel/2)·t²`, cut into 16 segments of `step` = 0.1875 s. Casts are
asynchronous: what a call reads was issued by the previous call.

Prologue: collision filters (profile `(flags & 1)·2 | 1` for the segment casts and the synchronous ray, 0xb for
the midpoint casts; the actor excluded); MoverStandard (ClassInfo 0xc22b320) fields at +0x380/+0x394/+0x45f/+0x460;
field reset; `k = dot(up, vel) / |up|²` (0 when |up|² <= 1e-15), `vUp = dot(up·k, up)`, `posUp = dot(up, pos)`.
With the mover clamp active (+0x460): `clampTime = max(roots of (accel/2, vUp, posUp - dot(point, up)))` when in
(0, 100).

Loop over i = 0..15 (each result read sets its handle to 0xffff):
- segment cast i hit: landing (below), stop.
- down sweep i hit at height s: `floorUp/floorT` when s > floorUp + 1e-4; `floorGap = dot(up, mid[i]) - s` when
  smaller by more than 1e-4.
- up ray i hit with flags != 0 and without bit 0x100: `ceilUp/ceilT` and `ceilGap = s - dot(up, mid[i])` likewise.

Landing on segment i: `hit = 1`, `land = hit pos + up·offset`, `landArc = lerp(arc[i], arc[i+1], t)`, normal,
entity key. `dh = dot(up, flags & 4 ? landArc : land) - posUp`, capped at `0.4995·vUp²/|accel|` (the apex) when
vUp > 0 and accel != 0. A steep hit (normal·up <= 0.65, |normal·up| < 0.3, flags bit 1 clear) casts a synchronous
ray 50 m down along -up from 0.3 m short of the hit (horizontal direction from pos): a walkable hit (> 0.65)
replaces the landing (dh without the cap); a non-walkable one skips the solve (timeToLand stays 1000).
`timeToLand = max(r0, r1, 0)` of `(accel/2, vUp, -dh)`, or 0 when both roots are negative.

Release: the remaining handles of row i, then **the same handles of row i+1, 16-i times** (the pointers are not
advanced). For i = 15, row 16 is `down[0]`, `up[0]` and `land.x`: `land.x` is passed to Coll_GetResult as a handle
and becomes 0x0000ffff (a denormal). The port reproduces it.

Post: falling (vel.y < 1e-4) below the mover's +0x380 height with +0x45f set gives `timeToLand = 0.02`,
`floorUp = max(floorUp, +0x380)` and zero floor times. Without a hit but with a floor, `land` is projected onto the
floor height along up and copied to `landArc`. The arc is zeroed, then the issue runs unless flags bit 4.

Issue: `speedH` = horizontal speed (velocity minus its up part, via the max-component normalisation); for each i
with `i·step <= maxTime`: `arc[i]`, `arc[i+1]`, `mid[i]` (the X midpoint uses a different addition order than Y/Z),
and if 0x28a5b60 allows it a sweep from `mid[i]` 1000 m down (world y, radius `speedH·step/2`) and a ray from
`mid[i] + 1` to `mid[i] + 1000`. Then one segment cast per counted segment (sweep of `radius` when > 0, else ray).

## Evidence

- Oracle (77cac44, 1050218): 200,000 random states, 0 mismatches against the original 0x1455380 (+0x1454d00,
  0x46bbf0, memset), comparing the 0x2a8 block, the return value and the full callee log; 111k hits, 2.2k on
  segment 15, 18k steep rays, 36k clamp times. Reset 0x1456130: 20,000 / 0. Fourteen single changes to the port
  (constants, comparison tolerances, operation order, the release count) are each caught.
- Replay (`predict_landing`, d69236b): dev/landing-1 (air tricks pad, Miles), 2,026 batch A calls, 422,795 checks, 0
  mismatches (1,595 landings, 102,033 results read, 24,595 with hits, 544 steep-hit rays, 97,248 casts). Not reached in
  this recording (oracle only): the apex cap, the mover +0x380 case, walkable normals in (0.65, 0.7).
- Recorded engine answers: hit flags 0x43f and 0x6bf only; 0x28a5b60 returned 1 on all 36,752 calls.

## Host

`gta/plugin/src/msm2host/predict.{h,cpp}`: `HostPredict` runs each cast on `World::ray`/`sweep` when issued and
returns it through an MSM2-layout handle on the next call (t = dist / length, flags 0x43f, key 0, permission
always 1, clamp fields from the host's mover image). `tests/predict/host_predict_test.cpp` checks falls onto an
analytic floor against the ballistic time.
