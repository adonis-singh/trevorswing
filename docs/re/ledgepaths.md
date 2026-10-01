# LedgePaths at runtime: curve objects, curve queries, LedgePathHunter

Baked asset format, statistics and the Los Santos generator: `volumes/MSM2_LEDGEPATHS.md`. This file covers
what the game builds from it and how the traversal code queries it. Port: `port/ledge/`,
`port/include/msm2/ledge.h` (namespace `msm2::ledge`). Tests: `tests/ledge/` (README there).

## 1 Objects

A ledge path is an entity whose `entity+0x00` points to a **curve transform** R (0xc0 bytes, `CurveXform`),
type byte `R+0x5f = 4`. The entity also carries a **LedgePath component** (ClassInfo 0xb1f8b70, 0x90 bytes)
that the perch/launch gather reads (`+0x5f == 4`, count `+0xb2`, closed `+0xb6`).

| R offset | |
|---|---|
| +0x00 | world matrix (rows X, Y, Z, translation; w column 0,0,0,1) |
| +0x40 | local bounds centre (12) + radius (+0x4c) |
| +0x50 | local half extents |
| +0x5c | bits 0-4 matrix class (0x3116f10), bit 12 = skip in the hunter, byte +0x5f type (4) |
| +0x68 | entity handle (the hunter resolves it with 0x28a8970) |
| +0x6c | clock (global 0xc10e6f4 at load) |
| +0x70 | row lengths (scale) |
| +0x80 | runtime **curve** (0x40, `Curve`) |

Curve (R+0x80): points `+0x00` (local), up vectors `+0x08`, spline `+0x10` (0x30, `Spline`: coef 4 Vec3 per
point, spline up, segment (length, cumulative) pairs, n, loop, k0), arc-length samples `+0x20`, `+0x28`,
length `+0x2c` (straight only), nsamples `+0x30`, npts `+0x32`, flags `+0x36` (bit 0 looping, bit 7
straight: two points, evaluated as a lerp), ctype `+0x37` (2 linear, 0 cubic, 1), k0 `+0x38`.

## 2 Loader (0x14623f0 -> 0x29e7c90)

Per baked record S (LedgePaths entry +0x60): n `+0x9c`, points `+0x9e`, up `+0xa0` (0xffff none), coef
`+0xa2` when `+0xaa != 0`, segment lengths `+0xa4` when `+0xac != 0`, samples `+0xa6` (count `+0xa8`), loop
`+0xae`, ctype i8 `+0xaf` (offsets relative to S).

1. **0x3110b20** (skipped when n <= 1): copy points and up; `C+0x38 = k0`, `+0x32 = n`, `+0x37 = ctype`,
   `+0x36 = loop`. Straight when n == 2, not looping, and (no up, or ctype != 1, or both
   `|dot(Norm(p1-p0), up_i)| <= 0.01`): `C+0x28 = 0`, `C+0x2c = Len`, samples `[0, len]`. Otherwise a spline:
   n, loop, `k0 = min(0, n-2)`, baked coefficients, segment pairs (length, cumulative before adding), spline up;
   0x310bf90 (coefficients) runs only when the record has none and 0x310c5e0 (lengths) only when it has no
   lengths. Then the samples are copied. Every MSM2 record has both, so the port traps without them.
2. **0x2cf5bd0**: matrix (w column forced to 0,0,0,1), centre+radius to +0x40, half extents to +0x50, scale
   to +0x70; `f5c = (f5c & ~0x1f) | MatrixClass`; `f6c` = clock.
3. **0x3116f10** matrix class: determinant sign -> bit 2; uniform (`min*0.01 > |max-min|` of the row
   lengths) -> 0x10; index of the middle row -> bits 0-1. Row lengths include the w column,
   `scale = sqrt(max(L, 0))`.

Port: `InitFromBaked` (build.cpp). Test `ledge_build`.

### Curve from points (0x29e86d0 -> 0x29e8140)

Curve::SetFromPoints on a curve transform, used by ScaledAnimToLedge's camera motion vf19 (3 or 4 points,
no up vectors, spline type 0, flags 0). 0x29e8140: bounds of the points (min/max with the point as the first
operand), centre = (max + min) * 0.5, half = max - centre, radius = Len(half); 0x2cf5bd0 with the identity
matrix; then the points copied into one block with the samples, 0x31103d0 -> 0x3110600 (curve header, straight
test for n == 2) -> 0x3110f30 (spline storage, `k0 = min(k0, n-2)`), and 0x310b590 for the samples.
- **0x310bf90** coefficients, type 0: per segment i (not looping), 0x3109290 on the points
  `P[clamp(i-1)], P[i], P[min(i+1)], P[min(i+2)]`: knot intervals `sqrt(max(Len(chord), 0))` for A-B, B-C,
  C-D (centripetal Catmull-Rom), then 0x3108f30 (a = B; b, c, d from the intervals; a zero or NaN middle
  interval gives a constant segment; a zero outer interval takes the middle one). The last block's b, c, d are 0.
- **0x310c5e0** segment lengths: Simpson's rule on `|b + 2cu + 3du^2|` over 258 intervals
  (`((0x100 + 5) & ~3) - 2`), four lanes at a time with FMA, weights 1 4 2 4 ... 2 4 1 (the last group's lanes
  corrected by 0 0 -1 -4), lanes summed in order, `* h * (1/3)`. Pairs (length, cumulative before adding).
- **0x310b590** samples: `(n-1) * 8 + 1` (0x310ec00), sample k = sample k-1 + the arc length of segment units
  [(k-1)/8, k/8] (0x3109890 divides by the segment count and saturates; 0x310b840 splits by 0x31102b0 and
  moves an end with u < 1e-4 to u = 1 of the previous segment; 0x310ba40 is 0x310c5e0's rule on [u0, u1]).

Port: `InitFromPoints` (build.cpp). Test `ledge_points_oracle` (exe oracle, 200,000 cases).

## 3 Curve queries

| addr | | port |
|---|---|---|
| 0x31102b0 | t -> (segment, u), `vroundss` mode 1 | `SplineSegment` |
| 0x310f440 | point at t; straight: lerp; spline `((((u*d)*u)+u*c)*u)+(u*b+a)` | `Eval` |
| 0x310de00 | derivative `(u2*c+b)+u3*d`, u3 = (u*3)*u, u2 = u+u | `Deriv` |
| 0x310f410 | Norm(derivative) | `Tangent` |
| 0x30d4560 | closest point on a segment (returns the clamped parameter in xmm0) | `ClosestOnSegment` |
| 0x30d4880 | segment-segment, fails when \|den\| < 1e-4 or \|e\| < 1e-4 | `ClosestSegmentSegment` |
| 0x310ce70 | closest point on the control polygon | `ClosestPolyline` |
| 0x310c8d0 | polygon pass, then 8*max(iters,1) chords on the best segment | `ClosestSpline` |
| 0x310d2d0 | closest point to segment a-b (tracks the best line point, initially the midpoint) | `ClosestToSegment` |
| 0x29e7400 / 0x29e7250 / 0x29e75a0 | world wrappers: p into local space, result back `(p.y*r1+p.x*r0)+(p.z*r2+r3)` | `*World` |

Polyline, spline and to-segment share one vertex tie-break rule. Test `ledge_curve`.

## 4 LedgePathHunter

Reached from the traversal component as `[T+0x48]+0x270`. 0xfa1840 returns list k (perch/launch gather reads
list 3). Layout (hunter offsets):

| offset | |
|---|---|
| +0x10 | `[[+0x10]]` hero matrix |
| +0x48 | `[[+0x48]+0x108]` HeroCameraManager |
| +0x60 | lists: 2 buffers x 9 lists x 256 entries of 0x44 (`Entry`) |
| +0x4c860 | entry counts [18] (index buffer*9 + list) |
| +0x4c8a8 | current buffer |
| +0x4c8b0 / +0x4c8b4 | list 3 range / range override |
| +0x4c8b8 .. +0x4c963 | `ListConfig` (along, perp, dyMin, dyMax [9] floats; bounds, vertical [9] bytes; +0x4c95a; type [9]) |
| +0x4c970 | 9 query shapes (0x100 each, 0x30f01e0) |
| +0x4d298 | candidates: 9 x 512 curve transform pointers |
| +0x562bc | candidate counts [9] |

List configuration, set by the constructor 0xf9d880 (port `InitHunter`). Lists 0 and 1 come from
HeroTraversalConfig (0x107e070): list 0 = PoleSwingConfig (+0xd8: along = PoleSwingDistanceSide,
perp = PoleSwingDistanceForward, band = PoleSwingHeightMin..Max), list 1 = WallClimbSearchData (+0xc0:
DistanceSide, DistanceForward, HeightMin..Max); lists 2-8 are constants. Range +0x4c8b0 = 50, override
+0x4c8b4 = -1; recordings show the override at 50, written by code that does not address the field directly
(only 0xf9d880 and Update reference +0x4c8b4). Values as recorded:

| list | along | perp | \|dy\| band (dyMin, dyMax) | bounds | vertical |
|---|---|---|---|---|---|
| 0 | 0.5 | 8 | (-2, 4) | 0 | 0 |
| 1 | 1 | 3 | (0.1, 12) | 0 | 1 |
| 2 | 16 | 16 | (-10, 34) | 1 | 0 |
| 3 | r = 50 | r | (-r, r) | 1 | 0 |
| 4 | 4 | 4 | (-2, 32) | 1 | 1 |
| 5 | 4 | 4 | (-4, 4) | 1 | 0 |
| 6 | 8 | 8 | (-8, 8) | 1 | 0 |
| 7 | 8 | 8 | (-8, 8) | 1 | 1 |
| 8 | 16 | 16 | (-10, 10) | 1 | 0 |

### 4.1 Update 0xfa24f0 (per frame)

- P = hero matrix row 3. dir = row 2 of the camera matrix (`HeroCameraManager` vf16 0x1059030
  GetCurrentMatrix, returns the matrix pointer) when the hunter's vf +0x30 is true, else the hero's row 2.
- List 3 range: `r = +0x4c8b4 if > 0 else +0x4c8b0`; along = perp = dyMax = r, dyMin = -r. Sets
  `+0x4c95a = 1`.
- One query sphere per list: `top = P.y + dyMax`, `cy = ((P.y + dyMin) + top) * 0.5`, `hh = top - cy`,
  `radius = sqrt(max((hh^2 + along^2) + perp^2, 0))`, centre (P.x, cy, P.z). List 3:
  `m = max(max(hh, along), perp) * 0.5`, centre `P + dir*m` (component order as in `ListSphere`),
  radius `m + 3`.
- Then the spatial query job 0x2cf9be0 ('LedgePathHunter::UpdateMiddle') fills the candidate arrays from the
  shapes (transform type +0x4c95b), and the filler job.

Port: `SetList3Range`, `ListSphere` (hunter.cpp). Test `ledge_update`. The spatial query is not ported: a
host has its own broadphase (`CandidateQuery`), so candidate order (and with it entry order) cannot match
MSM2's. `HunterFrame` runs Update, the query and the filler for a host.

### 4.2 Filler 0xfa1bb0 (parallel job, lists taken with `lock xadd`)

Per list, per candidate R in order until 256 entries:

1. Skip if `R+0x5c` bit 12. Resolve `R+0x68` (0x28a8970); skip if no entity.
2. Lists with `bounds`: centre = entity transform applied to its local centre
   `((c.y*r1+c.x*r0)+c.z*r2)+r3`, radius = `max(max(|sz|,|sy|),|sx|) * R.radius`; a null transform gives centre
   (0, -1048576, 0), radius 0. Reject when `dist^2 > (radius + pad)^2`, pad =
   `max(max(dyMax, dyMin), max(perp, along)) + 1`.
3. Skip if the entity has no LedgePath component (0x29becd0).
4. Closest point: `vertical` lists use 0x29e75a0 against the segment P +- (0, 100, 0); others 0x29e7400
   (ctype 2) or 0x29e7250 (4 iterations). Tangent 0x310f410 at t, rotated by R's rows; in vertical lists
   XZ-normalized (`NormXZ_MaxZ0X`) with T.y = 0.
5. With d = closest point - P: reject if `|dot(d, T)| >= along`, or `Len_MaxYZX(d - (d.T) T) >= perp`, or
   `!(|dy| > dyMin)`, or `|dy| >= dyMax` (comiss: NaN rejects only in the third test).
6. Entry 0xfaa110 at slot count: point +0x04, side +0x10 (0xfa5e20: `Norm(-n.z, 0, n.x)`), tangent +0x1c,
   +0x28 = 0, handle +0x34 (0x34d2b10 of the entity), t +0x3c, +0x40 = 0. +0x00 and the padding are not
   written.

Port: `Limits`, `BoundsCheck`, `Accept`, `Side`, `FillList` (with an `EntityLookup` for steps 1 and 3).
Test `ledge_fill`.

### 4.3 LedgeRef refresh 0xfa9d80

Holders of an entry (LedgeRef) refresh it through 0xfa9d80(entry, R), R the transform the entry's handle
resolves to; every LedgeRef copy/assign 0xfa51b0..0xfaa0a0 (19 sites, e.g. launch's 0xfa5260 and the
fall/jump OnEnter reference at driver +0x310) calls it. Only +0x28 extra, +0x34 handle, +0x3c t and +0x40
flag are inputs:

- joint offset o = 0xf9bf20 on the LedgePath component of the handle's actor: when component `+0x86` bit 1
  is set and its joint entity (handle at `+0x74`) resolves with byte `+0x5f == 0`, the joint matrix
  (0x2b15fe0) times the entity's transform, translation row minus component `+0x68`; else 0, also 0 without
  a component.
- `+0x04 = (PointWorld(R, t) + extra) + o` per component, PointWorld = 0x394bc0 (Eval 0x310f440 through R).
- `+0x1c = Norm(T)` with T the 0x310f410 tangent rotated by R's rows (as in the filler), negated when flag.
- `+0x10 = Side(+0x1c)`.

Wrappers: 0xfaa060 refreshes when the handle (0x34d2d20) resolves to a transform with byte `+0x5f == 4`;
0xfaa0a0 sets handle, t, flag, extra (zero for a null pointer) then does the same; 0xfa5260 (assignment)
releases dst's handle (0x34d2b30), copies handle, flag, t, extra, does the same and clears byte +0x00.

Port: `PointWorld`, `RefreshEntry(e, R, o)`, `UpdateRef` / `SetRef` / `AssignRef` over a `RefLookup`
(`tslp::LedgeWorld` implements it, o = 0). Test `ledge_ref` (hooks `lp_ref`, mid-function `lp_refoff` at fa9e07
for o); `ledge_world` checks `AssignRef` on hunter entries.

## 5 Host objects

`volumes/runtime/ledgeworld.h` (`tslp::LedgeWorld`) builds one curve object per path of a `.tslp` file from
its embedded MSM2 records with `InitFromBaked`, answers `CandidateQuery` by bounding sphere (brute force, path
order) and `EntityLookup` with handle = path index + 1 (entries carry it, so a consumer reads the component
values from `tslp::View::paths[handle - 1]`). Check `ledge_world` on the LS file.

## 6 LedgePath component (0xf9c2a0 fill)

`+0x86 = flags2 | 0x80`, `+0x78` flags, `+0x87` PerchType, `+0x82` material, `+0x80 = 0xffff`,
`+0x88 = 10`; consumers read `+0x5f` (4), `+0xb2` count, `+0xb6` closed.
