# Moving surfaces: MovingSurfaceRider and MovingSurface

Owner: zip-port. The hero rides whatever it stands on, crawls on or is attached to through a MovingSurfaceRider
component, the "platform" of the state ports (`0x35139d0(mover)` = the component at MoverStandard `+0x740`). The
surface is a MovingSurface component on the entity below (or up to 8 parents above) it. MSM2 gives traffic
vehicles one within a tuned distance (string "The distance at which we give vehicles a MovingSurface."), which is
what a GTA vehicle maps to.

| Class | ClassInfo | vtable |
|---|---|---|
| MovingSurface | 0xc22cbe0 | 0x83cc780 |
| MovingSurfaceRider | 0xc22cdf0 | 0x83cc9c8 |

## MovingSurfaceRider layout (constructor 0x3533d30, reset vf0 0x35339c0)

| Offset | Field |
|---|---|
| +0x10 | owner actor (link calls 0x28a4a50 unlink, 0x28a6300 link to the surface's handle) |
| +0x48 | Vec3 displacement of the contact point by the surface's own motion this frame (0x352f2c0) |
| +0x54 | Quat rotation delta (0x352f560) |
| +0x64 | Vec3 the rest of the point's displacement (0x352f3e0) |
| +0x70 | Quat surface orientation (0x352f5b0) |
| +0x80 | dt of the last update (State_Dt 0x29ba820) |
| +0x84 | timer of the timed update 0x3534670 (-1 when off) |
| +0x88 | handle of the surface's entity link (0x29ba730) |
| +0x8c | the surface component's handle (MovingSurface +0x1c), read by the transforms |
| +0x90 | requested entity handle (attach 0x3534390) |
| +0x94 | current surface entity id ((index & 0x7ff) << 20 \| serial & 0xfffff) |
| +0x98 | flags: 1 off, 2 timed, 4 / 0x20 attach arguments, 8 no actor link, 0x10, 0x40, 0x80 release request |
| +0x99 | the surface's +0x218 flags at the last update |

Reset (vf0, and every path of the update that drops the surface): unlink unless flag 8; +0x48..+0x50, +0x58,
+0x64..+0x6c, +0x74, +0x88 = 0, +0x60 = +0x7c = 1 (identity quaternions), +0x94 = 0.

## Calls

- Attach 0x3534390(rider, handle, a, b): +0x90 = handle; +0x98 = (+0x98 & 0x5b) | (a ? 4 : 0) | (b ? 0x20 : 0).
- Release 0x3533ce0(rider, keep): when keep and 0x28a8970(+0x90) resolves, +0x98 |= 0xa0; else +0x98 &= 0x5b and
  +0x90 = 0.
- Point 0x3533c10(rider, &out, &p): out = p; when 0x29bd7b0(+0x8c) resolves the surface, out =
  surface vf10(p, -1).
- Direction 0x3533ae0(rider, &out, &q, &d): out = d; with the surface, vf11(q, d, -1).
- Yaw 0x3534300(rider, &out): r = 0xf4c690(+0x70, +0x54) (quaternion product); Euler angles of QuatToMatrix(r)
  (0x3116b60 order 0); x = z = 0; out = 0x3123b40(euler, order 0).
- Frame displacement 0x3534250: +0x64 + +0x48. Velocity 0x3534280: that / +0x80 when +0x80 > 1e-4, else 0.

## Update 0x3534930(rider, rec)

rec (0x20 bytes): +0x00 contact point, +0x10 surface entity (or null), +0x18 / +0x19 bytes, +0x1c part index.
MoverStandard vf25 0x350fb60 builds it from the mover: point +0x110, entity 0x28a8970(+0x1b0) when +0x24d,
+0x18 = +0x5e4 < +0x6dc, +0x19 = +0x460 && 0 > +0x444, +0x1c = +0x248. The wrappers 0x3534410 / 0x3534670 (timed by
+0x84) build it from the owner actor (+0x10) for the attach entity +0x90 and on success move the actor by the
displacement and the rotation delta (0x3967b0, 0xf4c690, RotateVector, BasisFromDirectionY 0x311e700, 0x2cf6980).

1. Flag 1: reset, return false.
2. a = 0x28a8970(+0x90). With a, the attach is dropped (+0x98 &= 0x5b, +0x90 = 0) when the record has an entity,
   flag 0x20 is set and 0x3535590(record entity) is non-null (and if 0x3535590(a) is the same surface, first
   +0x94 = the record entity's id), or else when flag 0x80 is set. +0x80 = dt (State_Dt).
3. Entity and "forced": a when it is still attached (forced = flag 4); else, with flag 0x10, none; else the
   record's entity (forced = flag 0x40).
4. No entity: unless rec+0x18 or rec+0x19, the last surface by id +0x94 (0x28a8970): its MovingSurface with
   0x29ba0c0(ms, 0x3f) and ms+0x218 bit 3 is kept: +0x88, +0x8c, +0x99, +0x94 as in 6, +0x48 = 0x352f2c0,
   +0x64 = 0x352f3e0, +0x54 = +0x70 = identity; link and register as in 6, return true. Else reset, return false.
5. With an entity: ms = 0x3535590(entity) (MovingSurface of the entity or of up to 8 parents), and
   0x29ba0c0(ms, 0x3f), else reset. Kept at once when forced, rec+0x18, ms+0x218 bit 2, or (bit 1 clear and the
   entity id equals +0x94). Bit 1 clear and another id: reset. Bit 1 set: the id must equal +0x94 and the surface
   must move up at the point: d = ms vf12(rec point, part); up = the surface entity's transform row 1 / its
   +0x74 (0 when +0x74 <= 0; (0,1,0) without a transform), replaced by the entity's MoverStandard +0x2f8 when
   it has one (0x29bd860 / 0x29bea20 on class 0xc22b320); kept when d . up > 0, else reset.
6. Kept at once (0x3534ccd): +0x88 = 0x29ba730(ms), +0x8c = ms+0x1c, +0x99 = ms+0x218, +0x94 = entity id,
   +0x48 = 0x352f2c0(ms, point, part), +0x64 = 0x352f3e0(ms, point, part), +0x54 = 0x352f560(ms), +0x70 =
   0x352f5b0(ms, point, part). Kept after the up test (0x3534c35): +0x48, +0x64, +0x88, +0x8c, +0x99, +0x94 only;
   +0x54 / +0x70 keep the previous frame's values. Then link the owner to +0x88 (0x28a6300, unless flag 8) and
   register the owner's id with the surface (0x352eee0: up to 8 ids at ms+0x1c4, count ms+0x1e4). Return true.

## Frame order

vf25 is not in the mover job: the "MoveSubmit" update (registered by 0x2e1080, job 0x3515a10 -> 0x3515f60 over the
movers) calls vf20 0x350f1a0 = vf25, then vf27, then the +0x774 component. vf25 also writes the move inputs: +0x450
dt, +0x2bc = target +0x11c - position +0x110, then 0x3511840, vf22, 0x3511140 and the +0x770 processor's vf10. With
no move queued (+0x150 clear) it first sets +0x110 to the actor position.

dev/vf25-order-1 (data/scratch/port-zip/vf25.spec, Miles on a street, 2,142 frames, 3 movers): in every frame, by
time stamp, the rider batch 0x3533a70 (0x3534670 per rider, nothing without an attach), MoveSubmit (vf20 -> vf25 ->
Update, per mover), the tracker frame 0xf348e0, the mover job 0x3509870 (vf11 -> Publish 0x3513d10, which reads the
displacement 0x3534250 into +0x304), then the readers: point 0x3533c10 from 0x1064344, the displacement from
0x35136cf and the yaw 0x3534300 from 0x3513815. So the states read the rider of the last MoveSubmit, MoveSubmit
uses the ground record, contact time and published +0x444 / +0x460 of the last mover job, and Publish reads this
frame's displacement.

## MovingSurface (the per-frame transform)

Fields (from Move 0x352f7a0 and vf0 0x352df80): +0x140 orientation, +0x150 its inverse, +0x160 centre; +0x114,
+0x124, +0x134 the same before the last Move; +0x16c / +0x17c a local turn and move applied since the last Move
(identity / zero on all 3,070 recorded traffic updates), +0x188 / +0x198 their values at the last Move; +0x1a4 the
last Move's world turn beyond +0x188, +0x1b4 its centre motion in the +0x114 frame, +0x1c0 its dt; +0x214 the frame
counter (.data 0xc10e6f4) at the last Move; +0x218 flags (bit 0 moved this frame, the rest in the config table).

- Move 0x352f7a0(s, &pos, &rot, ownerCall): +0x1b4 = Rotate(pos - (Rotate(+0x17c, +0x140) + +0x160), +0x150);
  r = rot * inverse(+0x16c then +0x140) normalised by its largest |component| and then its length (identity when
  that is 0) into +0x1a4; the current fields shift to the previous ones, (pos, rot, inverse(rot)) become current, the
  local turn / move shift to +0x188 / +0x198 and reset; bit 0 set; +0x214 = the frame counter. Then the owner's
  0x326cdc0 when argument 4 is set, and an attached body pose (0x2b85480 on +0x1e8) when +0x1f1 and +0x1ec < 0
  (traffic: +0x1f1 = 1, +0x1ec = 0).
- Batch 0x352eb00 (per active surface): +0x1c0 = dt * +0x18 (1 on the traffic), +0x1e4 (riders) = 0, then unless
  bit 0 is already set the entity matrix 0x352f1a0, MatrixToQuat and Move(.., 1); bit 0 cleared.
- vf0 0x352df80 places the surface at its entity's matrix: previous and current fields equal, turns identity, moves
  zero, +0x214 = 0, +0x1c0 = 1 / the rate 0x2c82a80; it then sets the flags from the config and registers it.
- Velocity 0x352f6f0: Rotate(+0x1b4, +0x114) * (1 / +0x1c0).
- CentreDisplacement 0x352f760: Rotate(+0x1b4, +0x114), the same motion unscaled (the wall run idle's platform velocity reads it).

- vf12 0x352e610(p): Rotate(Rotate(p - +0x134, +0x188), +0x1a4) + +0x160 - p (where p is now, minus p).
- vf10 0x352e790(p) = p + vf12(p); vf14 0x352e760 = 0xf4c690(+0x188, +0x1a4); vf11 0x352e7f0(d) = Rotate(d, vf14).
- 0x352f2c0(p): follow mode only (else 0): Rotate(p - +0x134, +0x1a4) + +0x134 + Rotate(+0x1b4, +0x114) - p.
- 0x352f3e0(p): not follow mode: vf12(p); follow mode: (vf12(p) + p) - ((+0x134 + Rotate(p - +0x134, +0x1a4)) +
  Rotate(+0x1b4, +0x114)) per axis. The two add up to vf12(p): the rider's frame displacement +0x48 + +0x64.
- 0x352f560: follow mode +0x1a4, else identity. 0x352f5b0: follow mode +0x188, else vf14.

## Surface config (MovingSurfacePrius, set by vf0 0x352df80)

| Config | Values | +0x218 |
|---|---|---|
| MotionStyle +8 | 0 kParentMode (motion applied after local motion), 1 kFollowMode (as part of it) | 1: 0x20 |
| ApplyStyle +0xc | 0 kApplyFirstContact, 1 kApplyAttachedOnly, 2 kApplyIfOver, 3 kApplyAlwaysJumps, 4 kApplyMomentum | 1: 2, 2: 4, 3: 0xc, 4: 0x12 |
| CameraStyle +0x10 | 0 kCameraAdjustAll, 1 kCameraAdjustRotation, 2 kCameraAdjustPosition, 3 kCameraAdjustNone | 0 / 2: 0x40, 0 / 1: 0x80 |

So +0x218 bit 1 is "only while touching" (with the up test), bit 2 "while over", bit 3 "and in jumps" (kept with no
contact), bit 4 momentum, bit 5 follow mode, bits 6 / 7 the camera adjusting position / rotation. Traffic vehicles
get theirs in code, not from their actor (veh_land_traffic.actor has no MovingSurface; the land perfspec's
LodMovingSurface gives only EnableRange 20 / DisableRange 30). Recorded: dev/surface-street-1 / -2 (Miles on a
street, hooks on vf0, the per-frame update 0x352f7a0 and the rider's Update): the 5 surfaces updated in -2 are the
cars of one lane 16-45 m from the hero, all +0x218 = 0xc0 (FirstContact, ParentMode, AdjustAll); the one vf0 call in
-1 had config (0, 0, 0).

## Port and tests

`port/include/msm2/moving_surface.h`, `port/moving_surface/moving_surface.cpp` (namespace `msm2::surface`): every
function above. The engine lookups (entity by handle, surface of an entity, active test, id, up vector, dt, link
handle, link / unlink, surface by handle) go through `RiderWorld`; the host maps them to GTA entities.

`tests/surface/surface_oracle` runs the exe's functions against the port on random states with the lookups patched
to one fake world: 200,000 cases each, 0 mismatches, for the 8 surface transforms (100,264 follow mode), Update
(52,093 kept, 25,906 links, 74,221 unlinks, 41,562 rider registrations, 1,521 up tests), Attach, Release, reset,
point, dir, yaw, displacement and velocity, Drop (0x3533c80 + 0x3533cd0), vf0's placement (the matrix, rate and
registration calls patched; the transform fields compared), Move (with and without the owner call) and the surface
velocity. 24 of 25 single-line mutations of the transforms and rider fail it; the one that passes is the sign of a
zero m02 in the yaw (negation vs 0 - m02), which does not reach the output. Of 10 for Drop, Place, Move and
Velocity, 9 fail; the one that passes swaps the operands of a vmaxss of two absolute values (they differ on NaN
only). `tests/surface/surface_rec <recordings>`: Move on dev/surface-street-2's 5 cars, each of the 3,065 updates
from the recorded state before it to the next one: 6,130 checks, 0 mismatches.

GTA host: `gta/plugin/src/msm2host/surface.{h,cpp}` HostSurfaces. Every frame `frame()` runs the batch's step on a
MovingSurface (flags 0xc0) for each vehicle volume World::gather finds within 30 m of the hero: Move to its
transform, after placing it there the first frame it is seen. HostMover::step runs `step()`, vf25's rider block on the mover (the gate above, the contact from the
mover fields), before its collect; HostMover::Velocity (Publish +0x304) is the rider's displacement. The zip's
platform callbacks read the rider (ported.cpp RiderPlatform). GTA has no actor links, so Link / Unlink do nothing.
`tests/host/surface_host`: a car at 10 m/s turning at 0.5 rad/s, 61 frames on it, one in the air (the rider keeps
the car's motion), one on map ground (it drops): 310 checks, 0 mismatches.

Readers hosted over HostSurfaces: the zip platform, the swing's platform yaw and release 0x3533ce0, the swing
processor's enter (no attach component: Drop), the jump's PlatformYaw / PlatformPoint, and the air motion's
Platform 0x35135e0 (the linked entity), PlatformRef (the +0x1b0 ground entity), PlatformBody 0x3535590,
PlatformUpdate 0x3512df0 (the same rider step as vf25), PlatformVel (Velocity) and PlatformRot (the rider's yaw).
When the step links a new surface, the air motion subtracts its velocity from the hero's: from then on the
velocity is relative and vf27 0x3510e30 (mv::RiderMotion, HostMover::queue after vf25) carries the hero, adding
the rider's displacement to the queued position +0x11c (and +0x134, its rest to +0x128) while +0x744 (the step's
result) is set. Not hosted: the wall crawl's platform calls.

The swing's 0x145d7f0 / 0x145e2e0 are not MovingSurfaces: they query MSM2's own platform volumes (.data
0xb261c20 / 0xb261d10) and, with none around p0, return zero and the displacement unchanged (10,150 recorded test
set calls each). GTA has none, so the host answers that.
