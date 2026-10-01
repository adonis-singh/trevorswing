# DropoffHunter

Hero component at HeroPointerCache +0xe8 (0x4a0 bytes, registered in 0x103790 under the name
`DropoffHunter`). Every frame it casts a forward sweep and a row of downward probes along the hero's flat
travel direction and keeps the floor points they hit. Two systems read those points:

- SwingPointHunter UpdateInputState 0xf41830: `0xf0bb50(D, &out, 16, 0)` and `(D, &out, 8, 0)` (the hunter's
  floor probes, `docs/re/attach-points.md` 3.1).
- 0xf0baa0(A, &out, flag, actor) -> 0xf0b700: swing physics 0x1334640 (`docs/re/swing-physics.md` step 8)
  and 0x1440cd0.

Port: `port/dropoff/dropoff.cpp`, API `port/include/msm2/dropoff.h`. Tests: `tests/dropoff/dropoff_oracle.cpp`
(original code vs port), `tests/dropoff/dropoff_rec.cpp` (recorded calls). Hook spec
`harness/hook/specs/testset/dropoff.spec`, dev recording `dev/dropoff-1`. GTA adapter
`gta/plugin/src/msm2host/dropoff.{h,cpp}`. Owner attach-port.

## Frame order (dev/dropoff-1, every frame)

1. Collect 0xf0c700 (batch 0xf0acb0, class info +0x00) reads the probes issued the frame before.
2. Hero update; swing physics calls 0xf0baa0 while swinging (190 calls, all found a point).
3. SwingPointHunter select, then UpdateInputState 0xf41830 with 0xf0bb50 at 16 m and 8 m.
4. Issue 0xf0af60 (batch 0xf0ab60, class info +0x20) on a job thread.
5. Snapshot 0xf0abd0 (class info +0x28) between the issue and the next collect: in all 4532 frame pairs the
   collect's `issuedStart` equals the previous issue's `start`.

The issue job reads the hero matrix while the main thread writes it: 3 of 4533 issues used a translation that
differs from the one at the issue's entry (1 ulp to 0.22 m in y). Between the issue and the next collect only
the direction override changes (3 times); see below.

## Functions — high (every instruction read; oracle test 0 mismatches)

| RVA | What |
|---|---|
| 0xf0ad20 | constructor (via 0xf0b6f0): handles 0xffff, overrides and parameter snapshots 1e30, counts 0 |
| 0xf0a980 | activation (vtable slot 0): HeroPointerCache +0xe8 = D and D+0x48 = cache; dir = hero forward row (y kept); handles 0xffff; points 0; drop-off -1; request and override flags 0 |
| 0xf0ab60 | batch: AsyncRequestCollision 0xf0af60 on each active component (+0x25 bit 0 set, bit 1 clear) |
| 0xf0abd0 | batch: `+0x170[24] = +0x50[24]` (start points of the probes the collect reads) |
| 0xf0acb0 | batch: collect 0xf0c700 on each active component |
| 0xf0af60 | `DropoffHunter::AsyncRequestCollision` (name from its collision request tag) |
| 0xf0c700 | collect: forward distance, floor points, first drop-off |
| 0xf0bb50 | highest floor point within a horizontal ring around the hero |
| 0xf0baa0 | find the actor's DropoffHunter, call 0xf0b700 |
| 0xf0b700 | nearest floor point to a position |

## Layout

| Offset | Field |
|---|---|
| +0x10 | transform pointer (hero world matrix `[[D+0x10]]`, identity 0xa019980 when null) |
| +0x48 | HeroPointerCache: +0xa8 HeroMacroState, +0xf0 HeroMoverManager, +0xf8 MoverStandard |
| +0x50 | Vec3 start[24]: probe start points issued this frame |
| +0x170 | Vec3 issuedStart[24]: copy of start (batch 0xf0abd0) |
| +0x290 | Vec3 point[24]: floor point per probe, 0 = none |
| +0x3b0 | u32 handle[24] |
| +0x410 | u32 forward sweep handle |
| +0x414 | Vec3 dir (flat, y = 0) |
| +0x420 | Vec3 issued start of the probe at the first drop-off |
| +0x42c | Vec3 reference: hero position, then the issued start before the drop-off |
| +0x438, +0x440 | requested direction (x, z), used once when the velocity is small; +0x444 its flag |
| +0x448, +0x44c | first drop-off: distance along dir and height; -1 none; height 1e6 when the probe found no floor |
| +0x450..+0x45c | overrides of forward length, start height, depth, radius (1e30 = default) |
| +0x460 | probe count override (0 = 10) |
| +0x464..+0x474 | parameters and count of the probes issued this frame |
| +0x478..+0x488 | parameters and count of the collected probes |
| +0x48c | forward distance: sweep hit along dir, 100 without a hit |
| +0x490, +0x49c | direction override and its flag |

The direction override +0x490/+0x49c is written by HeroStateRollLocal OnEnter 0x12fcac0, HeroStateAirHitReact
OnEnter 0x12c0630 and the sprint-mount states (0x131b5c0 clears it; also 0x11ca890, 0x12fe000, 0x131d2a0,
0x11396f0); dev/dropoff-1 sets it 3 times during the hero update and clears it before the next collect. Writers
of the requested direction and of the parameter overrides are not known; neither changed in dev/dropoff-1.

## AsyncRequestCollision 0xf0af60

1. If HeroMacroState vf 0x60(0x14004) is true: all handles = 0xffff, return.
2. Direction: MoverStandard::GetVelocity 0x350f0e0(excludePlatform = 1). If `vz² + vx² > 0.01`, dir = flat
   (vx, vz) normalized (scale by `1/max(|x|, max(|z|, 0))`, then by `1/sqrt(x² + z²)`). Else if the
   request flag is set and `x² + z² > 0.0001` of the requested direction, dir = it normalized the same way and
   the flag is cleared. If the override flag +0x49c is set, dir = +0x490.
3. `swing` = HeroMacroState vf 0x60(0x10001000). Parameters (override when not 1e30): forward length 18,
   start height `swing ? 3 : 1`, depth `swing ? 40 : 15`, radius 0.05; count = override or 10. Stored at +0x464.
4. Collision parameters: type 5 if HeroMoverManager +0xf10, else 3; flag 0x100 when `swing`; the hero
   excluded; profile 10.
5. `S = T + U * height` (T translation, U the up row of the hero matrix). Forward sweep S -> `S + dir * len`,
   radius r, handle +0x410.
6. For i < count: `S += dir * (i < 3 ? 0.75 : (len - 2.25) / max(count, 1))`; probe S -> `S - U * depth`
   (sweep with radius r for i < 3, ray after); handle[i], start[i] = S.

## Collect 0xf0c700

1. ref = hero position T; drop distance and height = -1. If the forward sweep is not ready (0x2beead0),
   return.
2. Forward distance = `max(dot(hit - T, dir), 0)` from the sweep's hit position, 100 without a hit.
3. Snapshot: +0x478 = +0x464 (parameters), +0x488 = count. Spacing = len / count.
4. For each probe i: read it if ready (a not-ready probe counts as no hit). point[i] = 0; if
   `forward distance > i * spacing`, point[i] = hit position, and while no drop-off is known: ref =
   issuedStart[i-1] (T for i = 0); a probe without a hit is the drop-off (height 1e6); else the drop
   `-dot(point - previous point, U)` (previous point starts at T) counts when it is above 0.45.

## Queries

- 0xf0bb50(D, out, maxDist, minDistSq): out = 0; scan points in order, skip zero points and points whose
  horizontal squared distance from the hero is below minDistSq; stop at the first point beyond maxDist; keep
  the highest point (only y above the current out.y, which starts at 0).
- 0xf0b700(D, A, out, unused): nearest point to A (3D squared distance) among non-zero points with
  `i * spacing <= forward distance - 2`; returns whether one was found.

## Engine calls (host interface in the port)

| Call | Port |
|---|---|
| HeroMacroState vf 0x60 0x3480020 = `(bits +0x4c & mask) != 0`, masks 0x14004 and 0x10001000; a null macro state counts as not suspended. Bits seen per state in dev/dropoff-1: 0x1000 HeroStateSwing (190 frames), 0x4 the wall-run states (236), 0x20 Jump/Fall/SwingJump/JumpOverLedge/WallRunTopCrest, 0x40 JumpLand, 0x2000 WebZip, 0 Run/Idle; 0x10000000, 0x4000 and 0x10000 never set | `DropoffHost::suspended`, `swinging` |
| MoverStandard::GetVelocity 0x350f0e0 | `DropoffHost::velocity` |
| Coll_IssueSweep 0x2c00900, Coll_IssueRay 0x2c006d0 | `ProbeService::sweep`, `ray` |
| 0x2beead0 ready: false for slot 0xffff or generation 0 | `ProbeService::ready` |
| 0x2bff6f0 result (consumes the handle), CollResult_HitPosition 0x2bf1a40 | `ProbeService::hit` |

## Evidence

- `dropoff_oracle`: original 0xf0a980, 0xf0af60, 0xf0c700, 0xf0bb50, 0xf0b700 in the mapped exe against the
  port with one shared stub service. 200,000 random frames, 15,577,376 checks, 0 mismatches (NaN payloads
  included); dev/dropoff-1 states, 543,114 checks, 0 mismatches.
- `dropoff_rec` on dev/dropoff-1: 4533 issues (236 suspended, 190 swinging; 17,188 sweeps, 30,079 rays), 4533
  collects (2133 drop-offs, 558 without floor), 9066 highest-point (8371 found), 190 nearest-point, and a chain
  on the port's own state over all 9066 issue/collect calls: 476,354 checks, 0 mismatches. The 3 raced issues
  are replayed with the translation rebuilt from the recorded forward sweep start and then match bit for bit.
- Mutations caught: reference point from `point[i-1]` (5,553), drop threshold 0.5 (145 oracle, 1,102 recorded),
  activation without the request clear (79,778).

## GTA host adapter

`HostDropoff` (`gta/plugin/src/msm2host/dropoff.h`): `reset(hero)` = constructor + activation; per frame
`collect(hero)` first (snapshot + collect), `issue(DropoffFrame, World&)` last; `highest(hero, maxDist, minSq)`
answers 0xf0bb50 and `nearest(a, &out)` answers 0xf0baa0. Sweeps and rays run synchronously over
`World::sweep`/`World::ray` at issue time, so every probe is ready at the next collect (as in dev/dropoff-1,
where every probe of a non-suspended issue was ready). The host answers `swinging` with its swing state and
`suspended` with false (the host has no wall run); the direction override is never set.
