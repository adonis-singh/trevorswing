# Perch: PerchEnter, BeamIdle, BeamIdleChargeJump, BeamMove

Static RE of Spider-Man2.exe v1.131.0.0 plus the dev recordings `dev/abilities-perch1` (swing_hang.pad, Miles,
midtown) and `dev/abilities-perch3` (low_swings.pad, Miles, midtown), spec `harness/hook/specs/testset/perch.spec`.
Every Peter test-set opening starts perched and takes off with the BeamIdle jump.

## States (from the recordings' hero_states)

| State | Processor (class, size) | Local (class, size) | Local CheckTransitions |
|---|---|---|---|
| PerchEnter | 0xb24d180, 0x1e0 | 0xb24d280, 0x1e0 | vf12 0x134e2e0 (vf11 0x134e190, OnExit 0x134e570, batch 0x134ea20 (loop form 0x134e5d0), base batch B 0x12193c0) |
| BeamIdle | 0xb237840, 0x1b0 | 0xb237b40, 0x1d8 | vf12 0x120a530 (vf11 0x120a330, vf13 0x120afd0, batch A 0x1204d00, batch B 0x120b370) |
| BeamIdleChargeJump | 0xb237940, 0x1b8 | 0xb237a40, 0x1d8 | vf12 0x120a0d0; vf11 / vf13 are BeamIdle's |
| BeamMove | 0xb237d90, 0x1b8 | 0xb237e90, 0x2b0 | vf12 0x120d250 (OnEnter 0x120cf90, OnExit 0x120d920, batch A 0x12101d0, batch B 0x120dc70) |

BeamEnter (0x1d0 / Local 0x148) and FlyToPerch (0x110 / Local 0x150) exist but are in no recording.
BeamIdle processor: OnEnter 0x1208350, OnExit 0x12088c0, update 0x1209580, vfa0 0x12089a0, vfb8 0x1208ab0.
BeamMove processor: OnEnter 0x120b7f0, OnExit 0x120b820, vf78 0x120b8c0, vfb8 0x120bb00.

Requesters of PerchEnter: HTM vf213-215 (0x112d740 / 0x112d910), vf217 0x112e020, vf218 0x112e110 (+0x6d0) and
0x1125130. vf218 takes the entry from 0x11486e0([tm+0x658]+0x258), which must be type 3 (kind at entry +0xb8,
LedgeRef at +0x58); kinds 1 and 3 need button 0x10e38fe within 0.2 s; it requests BeamMove (kind 2, stick > 0.04),
BeamIdle (kind 2, stick <= 0.04) or PerchEnter.

## Perch mode

BeamIdle vfa0 0x12089a0 copies byte +0x87 of the perched entity's component 0xb1f8b70 into processor +0x1a4 (the
mode). Modes 1 and 4 set processor +0x1a8 bit 3 (charge: clip 0xee09575, jump type 0x1c, flags 0x104); other modes
clear it (clip 0xf0d04aa7, jump type 3, flags 0x106). Bit 8 of the same component's +0x78 forbids side exits.
Modes 1, 4 and 9 are "along" modes (mask 0x212): the beam continues only through NextBeam. Both dev sessions
perch on mode 4 with flags 0x69.

## BeamIdleLocal CheckTransitions 0x120a530 (ported, `port/state/beam.cpp`)

Order: Local vf+0x98 0x1203a40 (copy of the actor's 0x40-byte block to +0x14c, TM stick direction 0x1136c70 to
+0x18c and magnitude 0x1136cb0 to +0x198), RefreshSides 0x1203c30, then the HTM transitions (+0x688, +0x1c0,
+0x1f8, +0x4c0, +0x170, +0x260, +0x278, +0x3e0), NextBeam 0x1203f70 (0.6 m), JumpDir 0x1203da0, the jump
TransitionGroundJump +0x2a8 (scale from the LedgePath component 0xae9d900 via 0xba4780 into SwingJumpData +0x28),
then +0xe0, +0x728, 0x113b9a0, +0x650, perch target + button 0x10e38fe + +0x528, 0x1219210, the drop, the moves
0x1204860 (next beam, other side, plain), the side walk-off 0x1204a40 (BeamWalkConfig +0x170 seconds of side
input), 0x12045f0, and the side exits (0x1204be0 within BeamWalkConfig +0x164 deg of the beam's side, else +0x340
with the perched entity, +0x318). The 0xb1f8b70 lookup on that path runs before the stick test.

JumpDir 0x1203da0: the beam tangent flattened (max-abs normalize with m = max(max(|0|, |z|), |x|)), turned toward
the stick, slerped (0x3129880) toward the stick by Sat(acos|d| / 10 deg - 1) and normalized (0x38a3d0); true while
that weight is below 0.99.

NextBeam 0x1203f70: 0xf98810 walks the pool of component 0xb1f8a50 (global 0xc0bd340), link entities whose +0x4c
and +0x54 handles both carry 0xb1f8b70, for a beam connected within 0.6 m; the candidate's direction must agree with
the stick (0.3 / 0.2 tests). Los Santos has no such links, so in the host NextBeam is false and a mode-4 perch takes
the along-end path: no jump direction, no move, only the side exits.

## PerchEnterLocal CheckTransitions 0x134e2e0 (ported)

Ready when PhaseDone 0x3673dc0(this, 0) or AtTarget 0x134d5d0 (the processor from 0x119f3f0 is fetched before
PhaseDone); with waitPhase (+0x1dc), AtTarget alone also needs TimeInPhase >= minPhaseTime (+0x1d4). Then +0x4c0
(when +0x1df), +0x3e0(8), +0x2f0, the jump-out 0x134e780, +0xe0(min(time in state + 0.2, 0.75)), +0x1c0, +0x1f8,
+0x170(0.2), +0x260(0, 1), and finally TransitionBeamIdle +0x6d8 on the ref's entity and t with flags
0x10 | waitPhase | (charge +0x1de ? 4 : 0). Jump-out: while the entry velocity +0x1c8 pitches under 30 deg, the phase is
within 0.66 s of minPhaseTime, the stick agrees with the flattened velocity (> 0.5) and the jump binding 0xd69724b0
passes its gate (hold min(max(t - 0.05, 0), 0.75)): GroundJump(0x1e, 5) with anim 0x53a4e47 (18, 8.75, gravity
21.875 / 20); otherwise GroundJump(0x1c, 0x104, 0.2).

Target 0x134d2e0(proc, point, dir): point and normal from 0x1203340(actor, ref.handle, ref.t); dir = the actor's
flattened forward, or the flattened way to point beyond 0.3 m; when Opposed(proc +0x178, up), -(proc +0x188) without
its normal component. AtTarget 0x134d5d0: within 0.01 m of point and 1 deg of dir.

Path point 0x1203340(actor, handle, t, point, tangent, fwd, platform) (ported, `PerchPathPoint`): fwd defaults to the
actor's row 2 (identity 0xa019980 without an actor); 0x1203420(handle, t, fwd, point, dir, tangent) gives the world
point (0x310f440 through the curve transform) and the world unit tangent (0x310f410 rotated); "normal" in the target
is this tangent. Point 0 and tangent untouched without the entity, its type-4 transform or its LedgePath component.
dir = fwd, or with perch mode 2 (component +0x87) the tangent's horizontal perpendicular (z, 0, -x) flipped to fwd's
side; then component vf+0x58 (LedgePath 0xf98f20: false) gates vf+0x60(point, dir). 0x1203340 drops dir and with
`platform` subtracts 0x3535670(entity, point). Oracle section in state_beam_oracle (exe's 0x1203340 restored for the
section, curve evaluation native): 1,000,000 cases (770,992 on a path, 501,685 perch mode 2, 230,948 adjusted), 0
mismatches; 14 of 14 mutations caught.

Update 0x134d700(proc, dt) (ported, `PerchEnterUpdate`): start frame S = proc +0x168 (Mat4: up +0x178, forward
+0x188, position +0x198). +0x1d8 clip-driven: time = instance +0x3f4 * +0x400, root = 0x28cbd60(graph, 0, time),
k = Sat(time / +0x1c8); the root translation in BasisFromDir(Across(S.up, Y) ? Y : -dir, S.up) plus S's position,
moved k of the way to the target point; rotation QuatToMat(root.q) S MatSlerp(I, Inverse(QuatToMat(root.q) S)
T, k) with T the target basis, giving dir (row 2) and up (row 1). +0x1d7 ballistic: velocity +0x1a8 under gravity
+0x1c0, horizontal speed max(speed - dt +0x1c4, 2), the horizontal step (trapezoid average) limited to the
distance; vertically the step is limited to the target height when it moves with gravity (or +0x1d6), and set to it
when it moves away. Otherwise MoveTowardsV(pos, point, 8, dt). Except clip-driven, never below the point's height.
Then the mover: up 0x3509be0, +0x628 = +0x624 = 4, +0x104 = up, +0x77c |= 4, 0x3514690(disp, BasisFromDir(dir, up));
the clip rate goes to 1 once 0x28cc750 >= +0x1c8.

OnEnter 0x134ca10(proc, request) (ported, `PerchEnterOnEnter`): BeamBase OnEnter 0x1202d90, start = the actor
transform, +0x1d7 = setup 0x134cda0(proc, request +0x48), +0x1d8 = +0x1d7 && request +0x4f, +0x1b4 = request
+0x3c..+0x47, rate 1 when request +0x4e or +0x1d8; when +0x1d7, AnimGraph_Request 0x28c7080 and SetRate 0x28ce590.
Then +0x1d4 = 1, 0x13daca0(actor) and the actor transform's z-bias word +0x9c = -81 (0x2cf6400 when it changes).
Setup 0x134cda0 (`PerchEnterSetup`): false without a clip (0x28ce180 + 0x28b6720). duration = EntityConfig_Range
of 0xfaac5e2 or the clip length, +0x1cc = range of 0x3bff28c9 or 1e30. From the mover velocity and the target point:
flight time tt = clamp(dist / max(along, 30), T/2, 3T); horizontal h0 = max(speed along, 1.25 avg), decel = (2h0 -
2avg) / tt; vertical vy = the mover's vy if it points toward the target height, else 0, gravity = 2(dy - vy tt) /
tt^2; rate = T / tt when T >= 0.05; +0x1d6 when gravity opposes vy and |vy / g| > T.

## Tests

`state_beam_idle` (tests/state/beam_idle_test.cpp) replays every recorded callee of each CheckTransitions call
(arguments, results, the whole Local after) and checks JumpDir against the recorded output. dev/abilities-perch1 +
perch3 (23:17 takes): 2,441 checks, 0 mismatches (41 checks, 41 TransitionGroundJump calls; no jump direction or
move yet).

`state_perch_transition` (tests/state/perch_transition_test.cpp) replays vf218, TransitionBeamIdle and PerchEnter's
CheckTransitions with their callees. The 23:17 takes: 1,741 vf218 calls, 101 perch records, all rejected; 3,704
checks, 0 mismatches. No perch landing in them, so the requests and PerchEnter wait for a set with perch.spec 9cfd7e27.

`state_beam_oracle` (tests/state/beam_oracle.cpp): the exe's 0x134d2e0, 0x134d5d0 and 0x134d700 (engine
calls stubbed) against the port, 1,000,000 random cases each (update: 339,958 clip-driven, 329,397 ballistic,
330,645 move toward), 0 mismatches. Mutations caught: Opposed branch skipped 64,986 / 200,000, 0.011 m 37, speed
floor 2.1 4,729, Across inverted 39,161, no height clamp 29,220, +0x1d6 ignored 9,809. OnEnter with the setup
(0x134ca10, 0x134cda0): 1,000,000 cases (902,353 with a flight), 0 mismatches, comparing the whole processor, call
counts and the z-bias. Mutations caught per 200,000: speed floor 25 5,725, 2.9T clamp 1,576, 1.2 avg 102,407, dy > 0
8,677, rate floor 0.06 364, no 1e30 53,846, +0x4f ignored 90,160, +0x4e ignored 31,733.

## BeamIdle motion 0x12099b0 (ported, `BeamIdleMotion`)

The first step of the update 0x1209580(proc, dt) (after the base update 0x1218f10), before the hand-pose ray (below).
With ref = [proc+0x100]:
- P = ref point minus 0x1203770's platform motion 0x3535670(entity, point) (0 without a platform component);
  D = ref tangent, through 0x12037e0 rotated by the inverse of the platform's turn (0x35357e0(entity) vf+0x70(&q,
  &point, -1), q conjugated over its squared norm, Rotate 0x31297d0) when there is a platform.
- facing = the hero's forward (row 2); unless flags bit 3, D signed to agree with it (0 <= forward . D).
- d = P - hero position. Flags bit 2: the whole XZ distance and dy at once. Otherwise XZ toward P at most 4 dt and
  dy at most 4 dt; when P is below the hero (!(dy >= 0)), dy = max(min(+0x190 - 30 dt, -4) dt, dy) and +0x190 =
  that / dt (a fall from at least 4 m/s under 30 m/s^2 that stops at the point).
- No move while +0x19c (request +0x40) > |d|; the first move zeroes +0x19c. HeroState_Move 0x119e880(proc,
  &disp, &facing, 0), then flags bit 2 is cleared.

`state_beam_oracle` BeamIdle section: 1,000,000 random cases (210,475 held, 594,892 dropping, 300,014 with a
platform turn), 0 mismatches against the exe with 0x3535670 / 0x35357e0 / 0x119e880 stubbed; 16 of 17 mutations
caught (the survivor drops the max with 0 in the XZ normalize, which only matters for NaN).

## BeamIdle hand-pose ray (ported, `BeamIdleHandPoses`)

The hands on a perch are the clip's: no BeamIdle / BeamMove / PerchEnter code turns an arm chain on (docs/re/ik.md,
"Perch"). What the state decides is the grip, the graph float Perch_Grip 0x67421fec (crc of the name in Peter's
animset; the processor's flags bit 5 inverted): 0 the hands are on a surface, 1 a point perch. LedgePerch_Idle
0x90f34330 adds ledge_perch_idle_grip_flat_l/r (0) or grip_bend_l/r (1) over its idle through two 1-D blends on it,
Ledge_Perch_Idle_Fidget 0xfdaae112 selects Ledge_ or Point_Perch_Idle_Fidget_Group by it, and
LedgePerch_ToPointPerch 0xee09575 is the transition between them. Peter's wrists sit 0.07 m ahead of his ankles and
0.05 m below them at 0 (on the ledge in front of his feet), 0.28 m ahead and 0.02 m below at 1, 0.20 m apart.

0x1209580 between the motion and vf23 (string `Hero::HeroStateBeamIdle::UpdateHandPoses`): with flags bits 5 and 3
set and bit 7 clear, and HeroMacroState [cache+0xa8] vf+0x60(0x100) false: when the last query (handle +0x168,
0xffff after OnEnter) is done (0x2beead0), flags bit 5 = Coll_GetResult 0x2beea10 != 0 (a hit). While bit 5 holds, a
new query: preset 3 (0x2bcdee0), 0x2bd6cd0(q, 0), 0x2bd6bc0(q, actor), q +0x14 bit 0 cleared, Coll_IssueRay
0x2c006d0 on 0x9f57530 from (x, y + 0.1, z) to (x, y - 0.1, z) with x = fwd.x * 0.15 + pos.x, y = pos.y + fwd.y *
0.15, z = pos.z + fwd.z * 0.15 (the actor's row 2 and row 3, identity 0xa019980 without one), its handle into
+0x168. So the ray looks for a surface within 0.1 m of the feet's height 0.15 m ahead, under the hands. Once it
misses, bit 5 stays clear (no more rays) and vf23 (phase 2 with bit 6, or phase 4 at its end or past eventA) plays
LedgePerch_ToPointPerch through 0x1209140 with the sync, which writes Perch_Grip 1 and bit 6 = 0; the loop then plays
LedgePerch_Idle at Perch_Grip 1 and the fidgets pick the point group. Nothing sets bit 5 again in BeamIdle; a new
request (TransitionBeamIdle's +0x4c / +0x4d from flags bits 8 / 9 and Perch_Grip > 0.99) carries it.

`state_beam_hand_oracle` (tests/state/beam_hand_oracle.cpp): the exe's 0x1209580 with 0x1218f10, 0x12099b0, the query
helpers, Coll_IssueRay and vf23 stubbed: 1,000,000 cases (431,750 rays, 232,135 bit-5 clears, 262,747 skipped), 0
mismatches in flags, handle, call log and ray end points; 9 of 9 mutations caught (bit 7 / bit 3 / macro tests
dropped, the result ignored or always read, a ray after a miss, row 0 for row 2, 0.11 for 0.1, the ends swapped).

Host: HostBeam runs it after the motion in BeamIdle and ChargeJump (whose update is the same 0x1209580) on World::ray
through the cast table (issued and done in the same frame, read on the next update), HeroMacroState 0x100 false
(a perch's macro is 0x180002 / 0x100002). The bake (anim/bake_classes.py) bakes the classes binding Perch_Grip at 0
and 1 (ledgeperch_idle_x0 / _x10000; Ledge_Perch_Idle_Fidget's variants and Aggro_Perch_ToPassive likewise), so the GTA clip is the grip the graph has.
`perch_takeoff_host` hand pose: on LS point perch path 4528 over a street 20 m below, the ray misses, layer 0 plays
LedgePerch_ToPointPerch from the first frame with Perch_Grip 1 and LedgePerch_Idle (ledgeperch_idle_x10000, weight 1)
after it; on a roof at the perch's height Perch_Grip stays 0 (ledgeperch_idle_x0) for 80 frames.

0x1218a00, the tail of the base update 0x1218f10 (BeamIdle and BeamMove), is not about poses: with the perched
entity's flexible-path component 0xae9d900 it reads the joints 0x48af81d3 / 0xb2a0bcb0, finds their path points
(0x29e7250, within 0.4 m) and hands the hero's weight to the path there (0xba40e0, ExpDecay at +0x108); LS paths have
no such component.

## RefreshSides 0x1203c30 (ported, `BeamRefreshSides`)

Local +0x1b0 / +0x1b4 = +0x1c4 / +0x1c8 of the hero's BeamPathFinder component (0xb1f87f0; handle Local +0x148 from
0xf952b0, which points the finder at the Local's ref and runs its refresh 0xf96a30; the component batch 0xf93640
reruns it while +0x23a is set). They are the finder's walkable sides (AvailableLength clamped by its capsule
distances, see BeamPathFinder below). Recorded: 0.1094669 on both sides in all 80
calls of dev/abilities-perch1 / perch3 (a short perch). +0x1b8 / +0x1bc = the
ledge available from the perch ref up to 5 m along / against its tangent: 0xfa9740 / 0xfa9610 are AvailableLength
(0xfa9000 / 0xfa90f0 with the ref's tangent, negated for 0xfa9610, as the walk direction; looping paths give the
whole 5 m), walk flags 0x80, dynamic, turns up to 100 degrees (0x3fdf66f3). +0x1c4 = 0 < tangent . the actor
block's forward (+0x16c).

`state_beam_oracle` RefreshSides section: the exe's 0x1203c30 with 0xfa9740 / 0xfa9610 running natively and the
walk 0xfa91e0 patched to the port's WalkLength over the same world (a random path, two connected paths past each
end): 1,000,000 cases (309,974 with a side under 5 m, 96,933 walking onto a next ledge, 145,579 loops), 0
mismatches; 10 of 10 mutations caught.

## BeamIdle processor OnEnter 0x1208350 (ported, `BeamIdleOnEnter`)

BeamBase vf11 0x1202d90; flags +0x1a8: bit 2 = request +0x45, bit 3 = +0x48 (charge), bit 4 = +0x49, bit 0 set, bit 1
clear, then bits 5-7: +0x4c without +0x4d gives 0x40, else 0x60 | (+0x4d ? 0x80 : 0). anim +0x184 = request +0x3c,
holdDist +0x19c = +0x40, +0x188 = 0, +0x18c = 5, +0x194 / +0x198 / +0x1a0 = 1e30, +0x168 = 0xffff,
SetProcFlags(0x41), 0xf1be40 with the perched entity (charge), layer 0's instance (0x28daca0 0xe2e03384, +0x188 =
its class), 0x28ce990(0xe2e03384, 0x93ecf2a). Phase 0x3676910(+0x178): charge 4 when direct (+0x4a, no bit 2) or
an anim was given, else 3 (bit 4, clip 0x99e042eb) or 2 (clip 0x90f34330); plain 0 with clip 0xf0d04aa7 unless an anim
was given (1). With a clip, 0x1209140(proc, 1): 0x28cb150, rate 1 (0 with bit 2), 0x28ceaf0(0x65df552d, 0xf2f7e0),
graph float 0x67421fec synced to bit 5 (bit 6 = bit 5), the four look variables at 0.5 unless in combat
(0x115c720 / 0x115dd50), AnimGraph_Request, and on its instance +0x188 = anim and the event times 0x372bbe14 /
0x3bff28c9 (negative: 1e30) into +0x194 / +0x198. Without one: 0xf32780, the same graph float and bit, the event
times on layer 0's instance. Then the foot IK 0x12031f0 (the leg chains; plain, holdDist < 0.03; docs/re/ik.md), mover +0x154 |= 4 (| 1 << 26 with
+0x44), 0xfbb0a0, 0x115ca20(3), 0x115cbb0(1), fallSpeed = min(mover vy, 0), [cache+0x98] +0x6c, mode -1 or (charge)
the perch target's ([cache+0x278] +0x7c, component +0x87: +0x48 is the perch ref the base OnEnter 0x12182b0 has just
set from the request, the one the Local's +0x140 points at, so the mode is the perched path's own +0x87; the host
answers its LS path's perch_type, 4 on point perches as on every Peter opening); modes 7 / 8 clear [cache+0x2a8] +0x88 bit 3 and set
0x28ce990(0x4548da6, 0xa3460509 / 0xc5de725a). Oracle `state_beam_enter_oracle` (every engine call stubbed into a call
log): 1,000,000 cases, 0 mismatches; 23 of 24 mutations caught (the survivor drops a test the exe repeats).

## BeamIdle anim phases 0x1208ab0 and BeamIdleChargeJump (ported, `BeamIdleAnimUpdate`, `BeamChargeJump*`)

The update 0x1209580 tail-calls vf23 after the motion and the hand-pose ray: BeamIdle 0x1208ab0(proc, dt), ChargeJump
0x1209e10. The phase tracker at +0x178 is a StateValue: 0x3676910(sv, id) stamps the clock (+2 bits 1..3 pick it; 0:
the game clock 0xc10e6e0) at +4, sets +2 bit 0, keeps the old id at +1 when it changes and writes the id; 0x3676890 is
max(clock - stamp, 0). 0x1208ab0 re-reads the id after its combat block, so a stance request goes to phase 6 at once.
Phases (charge = flags bit 3): 0 plain loop 0xf0d04aa7; 1 plain intro, on PhaseDone the loop and phase 0; 2 charge loop
0x90f34330 with a fidget timer +0x1a0 (Random(5, 8) 0x38b4f0 on entry; with flags bit 0 it runs down by dt and plays
fidget 0xfdaae112 unless flags bit 1, [cache+0x60] vf+0x70(0x2c) or 0xa8e4d0(0x9937b60), then phase 5); 3 the alt
loop 0x99e042eb, after 3 s 0x578c9dae and phase 4; 4 an intro or transition clip, done or past eventA: 0xee09575 again
with flags bit 6 without 5 or 4, else on done the loop (phase 2 or 3); 5 fidget, on done the loop; 6 combat stance
(0xc8a42f82 / charge 0x6ef065cd at rate 0), left without combat once 0x8fb2406f is gone or its instance word bit 21 is
set. Flags bit 6 without bit 5 also sends phase 2 to 0xee09575. The intro test 0x1209050 (CheckTransitions' gate for
the charge-jump request) is true outside phases 1 and 4, else once LayerTime(0) 0x3673d20 reaches eventA or eventEnd
(NaN false); it calls 0x3673dc0 and drops the result.

HeroStateBeamIdleChargeJump (processor 0xb237940, Local 0xb237a40) keeps BeamIdle's layouts and functions except
processor vf11 0x1209de0 (BeamIdle's OnEnter, then flags bit 0 cleared), vf23 0x1209e10 (in phase 1 or 4, done or past
eventA: the crouch loop 0xbe7e406b through 0x1209140 without the sync variable, phase 2) and the Local's vf12 0x120a0d0
(BeamIdle's CheckTransitions; else, with the tracker charge +0x2fc spent, TransitionBeamIdle on ref with clip
0x597a6fc5, flags 0x210, 0.1) and vf20 0x120a0c0 (false: no charge-jump request from ChargeJump). The BeamIdle Local's vf20
0x120b040 requests it through 0x1204780 when the tracker charge is above 1e-4 and the intro test passes; its request sets flags bit 3,
so the jump out of it is the charge jump 0x1c / 0x104. On a perch with charge the intro is 0x7fd82c63 (3.33 s), so
the loop starts 3.33 s after the request.

Oracles: `state_beam_enter_oracle` runs 0x1209050 and 0x1208ab0 after each OnEnter on a chosen phase (SetPhase
stubs write the id), entry bit, flags, fidget timer, dt (NaN, negative, equal to the timer) and answers (combat,
graph instances and word, camera, 0xa8e4d0, phase clock 3.0 / NaN, random): 1,000,000 cases, 0 mismatches
(391,400 intros done in phase 1 or 4; 2,319 fidgets, 43,929 stance requests); mutations: 0x1209050 5/5, 0x1208ab0 8/8.

OnExit 0x12088c0 (`BeamIdleOnExit`; ChargeJump's vf13 0x1209e00 jumps to it), args (proc, next state's ClassInfo):
HeroStateBeamBase OnExit 0x1202e50, mover +0x154 &= ~4, [cache+0x98] +0x6c = 0, with flags bit 3 (charge entry)
HeroMacroState [cache+0xa8] vf+0x58(0x80000) (clear), [cache+0x2a8] +0x88 |= 8, 0x115b440([cache+0xd0]), and unless
the next class is HeroStateZipToPointLaunch 0xb255bb0, 0x28ce990(graph, 0x4548da6, 0xfe3ea8d6). Each object is
tested for null. The oracle step runs it last in each `state_beam_enter_oracle` case (next class PointLaunch or
ChargeJump's, cache objects present or not, flags bit 3 toggled): 1,000,000 cases, 700,112 tag resets, 399,295
macro clears, 0 mismatches; mutations 7/7 (`data/scratch/abilities/exit_mut.py`).
`state_beam_move_check_oracle` covers 0x120a0d0: 1,000,000 cases, 573,430 taken, 106,212 back to BeamIdle, 0 mismatches.

## Local lifecycle (ported, `BeamBaseLocalEnter`, `BeamIdleLocal*`, `PerchEnterLocal*`)

Both Locals start with HeroStateBeamBaseLocal (`BeamBaseLocal`, 0x1c8). Its OnEnter 0x12039b0: StateDriverBase vf11
0x3678b70, SetRef 0xfaa0a0 from the request head (+0x23 handle, +0x2b extra, +0x37 t, +0x3b flag), +0x148 = 0xf952b0,
Inputs (vf+0x98 = 0x1203a40: actor matrix or the 0xa019980 identity into +0x14c, TM +0x760 stick direction, TM +0x7d4
magnitude), RefreshSides, find-or-create the actor's HeroBeamCollision (0x28a42c0, class 0xb1f12f0), then the look
blends +0x19c (pitch) / +0x1a0 (yaw) = 0.5 with spring velocities +0x1a4 / +0x1a8 = 0, +0x1ac = 1 (springs moving),
+0x1c0 = 0.

BeamIdle Local: OnEnter 0x120a330 clears [cache+0x2d8] +0x240 (-1), +0x1c8 / +0x1d0 / +0x1d4 / +0x1d5, lookDelay
+0x1cc = 1.5 with request +0x44 or +0x4b else -1, registers 0x120b180 (lookDelay = -1) for message [0xba45e18]; +0x44
writes the look blends to graph floats 0xb9381d66 / 0x9de5bef1 / 0x18f48f09 / 0x2be47be1, neither flag reads
0x2be47be1 / 0x18f48f09 back and resets the graph. Batch A 0x1204d00: base batch 0x1219370, +0x1c0 += dt while 0.5 >=
+0x1b0 and +0x1b4 (else 0), Inputs, then a tail call to RefreshSides. Batch B 0x120b370: base 0x12193c0; lookDelay = 0
in combat (0x115c720) or with [[cache+0x128] +0x68]; lookHold +0x1d0 = 0.5 while the HeroCameraManager turn rates
(vf+0x90 / vf+0x98) exceed 0.05, else counts down to 0, mirrored in processor +0x1a8 bit 1 (> 0.0001); +0x1d4 latches
processor phase 5 until a turn without it, mirrored in AimAngleGenerator +0x1b4 bit 5; when TimeInState >= lookDelay,
0x1204d70: aim yaw / pitch (vf+0x58 / vf+0x50 after 0xf68eb0) mapped to [0, 1], SpringStep(-1.85, -25, 1) toward them
while +0x1ac and no combat / 0x115dd50 (springs stop under 0.003), else snapped; written to the four graph floats and
layer 0's instance (0x28db050, yaw mirrored 1 - yaw on clips 0xf0d04aa7 / 0xc8a42f82 / 0x6ef065cd with graph int
0x65df552d set). OnExit 0x120afd0: base 0x1219040, aim bit 5 off, and after a ground jump the camera manager's blend
(+0x1214 its actor's position, +0x1220 0.05, +0x1224 1.5, +0x1228 = +0x788, +0x122c / +0x122d = 1).

PerchEnter Local: OnEnter 0x134e190: impactTime +0x1d8 = 1e30; waitPhase = request anim != 0, minPhaseTime -1 (anim) or
1e30; impactPending +0x1dd / charge / checkLedge from request +0x4c / +0x4d / +0x50; entryDir +0x1c8 = unit vector from
the hero to the perch point (max-component prescale; the raw difference when it is zero). Batch 0x134ea20: while
minPhaseTime < 0 it = anim event 0x3bff28c9 (1e30 when negative) and impactTime = event 0xfaac5e2 (0x3256ed0), then
0x134eaa0(L, 0). OnExit 0x134e570: base, 0x134eaa0(L, 1). 0x134eaa0(L, force): with impactPending, once phase time >=
impactTime (when >= 0) or at the target (0x134d5d0) or forced, the camera manager plays "Perch Entry Impact" (vf+0xc0
with 0x107dad0([cache+0x80]) +0x1ac) and impactPending clears.

Oracle `state_beam_local_oracle` (exe and port on the same fake Local, every engine call stubbed into a call log, runs
of OnEnter / batches / OnExit with fresh answers per step): 1,000,000 cases, 0 mismatches; 48 of 48 mutations caught.

## Host (`gta/plugin/src/msm2host/beam.{h,cpp}`, HostBeam)

HostBeam runs TransitionPerch (on the record HostZip's near-ledge selection gives), TransitionBeamIdle, PerchEnter,
BeamIdle and BeamMove over the LS LedgePaths and the hero graph. Per frame: CheckTransitions, then on a hand-off the old
Local OnExit, then its processor OnExit (BeamIdle / ChargeJump 0x12088c0 with the next class PointLaunch when the
web zip requested it), and the new processor and Local OnEnter (BeamMove: Local init
0x120cdf0 and processor vf11 first), then PerchEnter's update and batch, BeamIdle's (and ChargeJump's) batch A, motion, vf23 and batch B, or
BeamMove's batch A, processor update and batch B (order assumed, as HostWallCrawl). BeamMove's two messages are
delivered when sent: batch A's graph message to the processor's vf16 (and through it the mover move), vf21's to
0x120c410. PhaseDone 0x3673dc0 is the anim component's layer-0 end test (HostLaunch's
LayerDone): Perch_Enter_AirPose_Over_Short has no 0x3bff28c9 event, so its hand-off waits for the clip's end. The
hero takes the states' displacement and orientation at once (STAND-IN for the mover); the transitions to states the
host does not run decline (DynamicSplineMove, beam hop, next beam, perch-to-perch). The side exits run (see "Side
exits" below). BeamIdle and
ChargeJump switch state when a request was made even if CheckTransitions returns false (Local vf20 requests and
returns false). BeamIdle's and BeamMove's processor updates start with 0x1218f10: the host sets the tracker's
standing ledge 0xf32d30 to the ref (the refresh 0xfaa060 and hand probe 0x1218a00 not run). TimeInPhase is LayerTime(0); SetPhase and the phase clock emulate 0x3676910 / 0x3676890 on the frame clock;
Random draws from Ported's Xorshift128 state. STAND-INs: CameraBusy and 0xa8e4d0 false, 0x119e380 (fidget) not run;
OnExit's base 0x1202e50, HeroMacroState, crawl flag and 0x115b440 not run. The processors' mover +0x154 bit 2
(fixed ground: BeamIdle OnEnter sets it, its OnExit and BeamMove's clear it) is written to the host's mover image;
HostMover seats the perched hero without collision (`HostMover::posed`, as the wall crawl; MSM2's BeamIdle mover
collides, LedgePath init 0x12181f0 sets +0x154 bit 0 only when the processor's vf22 is true and BeamIdle's 0x11e3fb0
is false); before, the capsule's push off the LS perch geometry reached the output for a frame (0.4 / 0.6 m pops on
frames 1 and 3 of a perched start);
the combat stance throws (the host has no combat). A perched start (`Seed::perch`, tse_game `--enter-perch ROW`) enters BeamIdle
(TransitionBeamIdle, anim 0, flags 0) on the LS point perch (perch type 4) nearest the start, at most 5 m away: the
recorded Peter openings (corners_turns, high_swings, peter_fall_rt140, peter_swing_jump_chain, swing_launch) take off
with jump type 0x1c (FallData +0x91), gravity 32.65, up 11.43 m/s, horizontal 6.82-7 m/s and no ChargeJump before
it, which is BeamIdle's jump on a point perch (the request's charge bit). tse_game on the swing_jump_chain pad from
point perch 7882: jump on row 93 (MSM2 93), horizontal 6.82 m/s, heading +1.3 deg.
HostBeam owns the BeamPathFinder (activated by BeamBase OnEnter's 0xf952b0; results pass after the collision
results, update pass after the side sweeps) over the ledge world, hunter list 6 of HostPerch's LedgePathHunter, the
mover radius (MoverStandard +0x78) and World::capsuleCast / sweep answered the next frame; its queries replace the
BeamIdle / BeamMove stand-ins (0xf93d70 1.25 / 3 / 0.66, the hop target, past the end, the walk direction); the hop
filter's reach test is `launch::ReachesWalking` (0xfa9840, q 0, 8 m, dynamic). The snapshot data/gta/tuning/beam.tsbm3 (`beam_tuning.py`,
TSBM0003): BeamWalkConfig 1.25, 60, 1.5, 35, 1.35, 0.4, 0.3, the type ids 0xb7c20bd6 / 0x84d889bb / 0x33388a76
(BeamMove / BeamIdle / PerchEnter) and ChargeJump's 0x82272a41 (global 0xb2379bc, from its OnEnter request in
testset.1002-1015/swing_jump_chain), equal in every call of dev/abilities-perch1/3, and the kBeam HeroSpeedConfig
0.9, 0.8, 1.5, 2, 3, 3, 6, 6, 6 (Peter has none of his own: the shared Motion.SpeedItemList of
data/msm2/configs/core/traversal.txt). The gait pair takes [[0x9e9ba70]+0x20][gait] for walk / jog / run
(0x588b006a / 0xfee3bf73 / 0x25270fc4, .data 0x9e9c6c0 entries 0x17..0x19); the processor's event kinds are the
AllowIdleTransitionEvent's DriverName (a clip class hash; at most two per clip in the pack) and the
HeroSetBeamModeEvent's BeamAction (absent from the pack).
The perch jump's (type 0x1c) JumpMotionConfig 2, 0.35, 0.3 (0xf3c0d0 case 0x1c: HeroTraversalConfig +0x14d8 + 8, the
config at +0x28 = +0x1500) and GroundJumpSpeed 7, 0, -1 (0xf3c610 case 0x1c: +0x1ae0 + 8, fields +0x1af8 / +0x1b10)
come from dev/ground_jump's whole config (air tuning perchMotion / perchSpeed). The recorded type-0x1c jump (high_swings.tsair) has rise gravity 32.653 = 2 * 2 /
0.35^2 and fall gravity 44.444 = 2 * 2 / 0.3^2. PerchEnter's type 0x1e takes 0xf3c0d0's and 0xf3c610's default case
(the stand jump's).

Ported (msm2host/ported.cpp): the Fall CheckTransitions step 10 (AirHooks::perch, HTM +0x6d0) enters on
HostZip::nearPerchTarget(); the point launch's TmLedgePerch (HTM +0x6d8) enters BeamIdle on the launch target entity
(driver +0x1d4). Move::Perch runs HostBeam::frame; its exits: TransitionGroundJump (GroundEnvImpl, types 0x1c / 0x1e)
to the air driver's Jump, TransitionFall to Fall, TransitionWebZip to HostZip, and the walk-off's HeroStateRun to GTA's
ground (Output::grounded, facing the request). The air tuning has no type-0x1e kind, so PerchEnter's own jump stops
the host ("air: no snapshot for jump type 30"). STAND-INs: macro 0x20 (not recorded; the beam bits 0x80000 / 0x100000 select camera mode 6/7, not hosted), camera turn and aim angles 0,
TransitionJump declines; the perch state's OnEnter runs inside the old state's CheckTransitions, before that state's
OnExit (the air OnExit is not hosted; the launch's runs after).

`beam_host` (tests/host): 1,417 air entries onto LS point perches (hero 0.4 m above, 0.3 m beside, falling at 5 m/s)
all hand over to BeamIdle within 3 s; 2,942 direct BeamIdle entries; the hero stays on the perch point (0.0000 m)
until the ground jump (type 3 or 0x1c on point perches, flags 0x106 / 0x104); 15 short-ledge drops to fall over
the idle and move scenarios, each with both finder sides at most 0.5 m (13 on nearly vertical paths, whose samples
are horizontally short: BeamBaseLocalBatchA's timer); byte-identical over two runs. Walk scenario (stick to the
+side over ground): 1,525 line-perch walk-offs; the 1,417 point perches (BeamIdle mode 4 from the perch target, an along
mode with no NextBeam in LS) have no walk-off and stay until the ground jump. PerchEnter's own jump (0x134e780): 1,417 shallow entries (0.2 m above, 0.45 m back, the
stick along the path) leave PerchEnter when it is ready (frame 8: the entry clip's minPhaseTime 0.234 s, event
0x3bff28c9) with type 0x1e flags 5 when A was pressed on frames 2-3, and with the charge jump 0x1c / 0x104 without a
press. The gate 0x29deee0 reads a jump history that starts at PerchEnter's entry (its window TimeInState - 0.05, at
most 0.75 s, never reaches further back), so a press after the hand-off goes to BeamIdle. A hero starting below the point is snapped up to it by PerchEnterUpdate's height floor
and the flight, aimed at a climb, overshoots: TransitionPerch's entries come from above.
Move scenario: 1,525 line perches entered at curve parameter 0.5 with the stick along the path for 100 frames, then
released. 495 walk (BeamIdle -> BeamMove: start clip, walk 0xc3cac8ca, stop clip 0xb693a96 after the release) 0.30
to 5.33 m with the hero on the path point (or, while BeamMove blends onto the finder's next entry, on the line to it;
92 turn onto it) and back to BeamIdle by frame 200; 633 walk off the end while the stick is held (0xf97850, with the
finder's side in the walking direction under 0.3 m); 389 paths with at most 0.255 m of ledge on both sides stay in
BeamIdle (0x1204860's rule); 8 drop (the short-ledge fall).

## Walk-off (HeroBeamCollision 0xb1f12f0 and 0x1204a40)

BeamIdle's CheckTransitions walks off a perch when the stick has pointed within sideWalkoffInputAngle (BeamWalkConfig
+0x164) of a clear side for longer than sideWalkoffInputTime (+0x170): 0x1204a40 requests HeroStateRun (0xb248790)
with type 0x17 (speed 0.5, stick magnitude at most 0.9) or 0x18 (0.4), toward the stick (rotated by the mover's
platform), unless TM +0x7c0 bit 4; taken, the zip targeting skips the perched entity for 1.25 s (0x114f520) and ability
lock 0x21 is set 2 for the speed in seconds (xmm3 = the speed at 0x1204bb1).

Which side is clear is HeroBeamCollision's (0x418 bytes, created at the perch Locals' OnEnter). Batch B 0xf11350,
while HeroMacroState vf+0x60(0x100000) holds and the actor has a BeamBaseLocal, copies the ref's point and side into
+0x3f8 / +0x404, charge +0x414 = BeamIdle flags bit 3, and issues 0xf11820: per side (+side, -side) with r =
sideWalkoffTestRadius (+0x16c) and L = max(sideWalkoffTestLeft (+0x168) - 2r, 0.05), a sweep of radius r from the point
raised r + 0.35 and moved r along the side, out by L more (on +side from the point by L + r), then from there down by
sideWalkoffDropDistance (+0x160) + 4. Without a beam state it clears valid +0x413. Batch A 0xf11e00 (results, with
pending +0x412): both sides cleared, valid set; a side is clear (+0x410 / +0x411) when the outward sweep has no hit and
the down sweep's hit 0 lies between 0.275 above and sideWalkoffDropDistance below the point (NaN distance passes the
second test: `jae`) with hit flags bit 2 (every host hit: map 0x6bf, vehicle 0x43f). 0xf116a0 SideInput: valid, the
side the stick points at clear (side . stick > 0: +side; NaN: -side) and acos|side . stick| in degrees not above the
angle (NaN passes: `setbe`). With charge, 0xf11bc0 / 0xf120d0 test a jump arc (+0x3e5); not ported.

`state_beam_walk_oracle` (tests/state, exe vs port): 1,000,000 cases, 500,524 sweep issues, 233,530 clear sides,
152,911 side inputs, 640,866 walk-offs (255,723 rotated by a platform), 0 mismatches; mutations 31/31
(data/scratch/abilities/beam_walk_mut.py). HostBeam runs the results before CheckTransitions and the sweeps after the
batches (World::sweep at once, answered the next frame); `beam_host` walk scenario: 2,942 perches with ground on the
+side and the stick pushed there all walk off (type 0x18, speed 0.4, skip 1.25 s) after sideWalkoffInputTime; pushed
to the -side (no ground) none does.

## Move along the beam (0x1204860, `BeamMove`)

BeamIdle's CheckTransitions calls 0x1204860(this, inputMotionAngle, mode, ref, hash). False on TM +0x7c4 bit 1. A side
is "along" when 0x1204470 holds for it and the BeamPathFinder length that way (+0x1b0 for +tangent, +0x1b4 for
-tangent) exceeds 0.255 (.data 0x99c18fc 0.25 + 0.005; NaN passes, `jb` / `jae`). 0x1204470(this, angle, 0.2, neg):
the stick magnitude +0x198 not below 0.2 (NaN passes), and the ref tangent (+0x1c, negated by sign flip for neg) with
y = 0, normalized max-scaled (m = vmaxss(vmaxss(0, |z|), |x|); unchanged when !(m > 0)), within angle of the stick
+0x18c (AngleBetween 0x31272c0 in degrees; NaN fails, `seta`). Unless mode & 0x18: along or mode bit 1 is needed, and
the TM gate 0x1138380: stick magnitude +0x7d4 above 0.02 (.data 0x99c1820; NaN passes) and 0x144ec00(actor, &+0x760),
which is true unless the actor's HeroEnvironmentManagerLocal (0xb220880) has an active entity whose forward is outside
its angle limit (the host has none). The request (0x120be30, typeId u32 0xb237e0c, size 0x44; 0x12189b0 copies ref, or
the perch ref when null) has +0x3c hash, +0x40 mode bit 0, +0x41 !along, +0x42 mode bit 2, +0x43 mode bit 3; it asks
for HeroStateDynamicSplineMove 0xb2380e0 when the ref entity's LedgePath component 0xb1f8b70 has +0x87 == 6, else
HeroStateBeamMove 0xb237d90.

`state_beam_move_oracle` (tests/state, exe vs port): 1,000,000 cases, 722,422 stick tests true, 567,867 requests
(151,023 dynamic spline), 0 mismatches; mutations 12/14 (data/scratch/abilities/mut_move.sh; survivors: the m max order
and the sum order, equivalent without two different NaN payloads).

## BeamMove Local (ported, `port/state/beam_move.cpp`, `state_beam_move.h`)

The walk along a beam. Phases (+0x1c8, StateValue): 0 pick the start clip, 1 start, 2 walk, 3 stop.
- Inputs 0x1210620: stick (averaged over 0.14 s, unaveraged, then lastDir), walk direction bits +0x2ad from the stick within
  inputMotionAngle + 5 of the tangent, the next ref while blending, a path point up to 3 m ahead, timers, stop bit.
- Clip events 0x120f500, gait and speed 0x120ee00, motion 0x120e520 (offset decay, start / stop root speed, the ref
  moved by MoveRef 0xfa54e0 at 91 degrees, blending onto next), facing 0x120dd90, phases 0x120f740 with Play 0x12110e0,
  camera alignment 0x120fde0.
- Batch A 0x12101d0: base batch 0x1204d00; when not blending (phases 1 / 3: 0.06 s after startTime / stopTime) the
  finder's entry 0.66 m ahead or with the stick NextBeam 0x1203f70 becomes next; inputs; mover mode 0x115cb90 (3 in the
  stop phase or a start clip with a variant, else 2); camera flag [[cache+0x128]+0xc9a6]; motion, facing, phases; graph
  message on [this+0xf8] (move, facing, +0x2ad bit 7, speed, gait, clip, variant, pitch, turnStart; 0x3678bf0); camera.
- Batch B driver 0x120dc70 (dt times +0x18 for Locals with +0x25 bit 0 and not bit 1): BeamLook 0x1204d70, the update
  message 0x120f370 on [this+0xf0] (since, 0.05 above 100; speed, gait, clip, variant, pitch; 0x3678e20) when the time
  since the last one is above 0.1 s, the time in state is 0 (or NaN) or +0x2ae bit 3 is set, then 0x29ba030.
- OnEnter 0x120cf90: base enter 0x12039b0; +0x2ac bit 1 = !request +0x40 (start clip), +0x2ae bits 5 / 7 from +0x42 /
  +0x43, anim +0x3c; walk direction from the stick (0x1204470 at inputMotionAngle, 0.05) unless +0x41, else the actor's
  forward . tangent > 0 (outside t 0.03..0.97: t < 0.5, NaN true), inverted by the ref's flag (+0x40 of the ref, not of
  the request); offset = position - ref point; offsetVy = min(mover velocity y (vf+0x80 excludePlatform 0), -4);
  [cache+0x2d8]+0x240 = -1; message defs 0x3505f00; vf20 0x120d950 (inputs and gait with dt 0, RefreshSides, phases).
- vf21 0x120d990: the processor's message (0x120c410): speed, gait, clip, variant, 0x5263ab89 = !(+0x2ae bit 7),
  turnStart. OnExit 0x120d920: base exit 0x1219040, +0x2ac bit 4 off, camera alignment.
- vf10 0x120cdf0 (the Local's init before OnEnter; BeamIdle / PerchEnter Locals have only the base 0x1218fb0, which
  sets +0x140 = [cache+0x278]+0x48, the ref): base init; speed, clip, anim, pitch, turnStart, accel, lastDir, nextBlend,
  slowTime and the side / idle / turn / camera timers 0; variant, gait, f294 and the five clip event times -1; gaitTime
  9, rootScale 1; startFacing = graphFacing = the actor's forward; +0x2ac & 0x40, +0x2ad & 0x39 | 1, +0x2ae & 0x50 | 9,
  +0x2af | 1; phase 0 (StateValue_Set) on the actor's clock 0x29ba730 with clock source bits 4. Same oracle, 1,000,000
  cases, 0 mismatches; mutations 32/33 (the survivor, & 0xf1 for & 0xf9 before | 8, is equivalent).

`state_beam_move_local_oracle` (tests/state, exe vs port, every engine leaf stubbed and logged): 1,000,000 cases per
section, 0 mismatches (inputs 172,340 stops; motion 235,213 finished blends; phases 259,388 restarts; batch A 249,057
fetches, 33.0M engine calls; batch B 904,818 updates; OnEnter 188,196 directions by the stick). Mutations: batch A 17/19,
batch B 11/11, lifecycle 25/27; the survivors are equivalent (a NaN turnTime, phase time exactly 0.35, vy exactly -4,
t = 0.5 which lies inside the 0.03..0.97 band). OnEnter's writes of +0x2ad bits 3 / 4 are left out: vf20's inputs
overwrite them.

CheckTransitions 0x120d250 (`BeamMoveCheckTransitions`, its env `BeamMoveCheckEnv` shares `BeamCheckEnv` with
BeamIdle): Ready 0x115e000, vf+0x98 inputs, RefreshSides; then in order 0x113b0d0, 0x1219210, TM vf+0x688 (only with
+0x2af bit 0), vf+0x1c0, +0x1f8, +0x4c0(ref, 0), +0x170(0.2), +0x260(0, 1), +0x278(ref, 1), +0x3e0(8); the ground jump
vf+0x2a8(3, 0x106, 0x1203da0's direction or null, jump data with +0x28 = Sat(0xba4780(LedgePath, t, 1)), 0.2); vf+0xe0
jump(0.2); vf+0x728; 0x113b9a0(clip 0 in the stop phase, else 0xb693a96; 0; ref) after the unused processor lookup
0x119f3f0; side exits 0x1204be0. Unless the perched entity's 0xb1f8b70 component has +0x78 bit 8: off the path's end
(mover +0x45d clear, finder 0xf97850, 0xf93de0 picks the way) with the stick within 91 degrees of that way (0x12045e0 /
0x12045d0, magnitude 0.2) and finderAhead / finderBehind below 0.3, the walk-off 0x1204a40 along +/- the tangent by
+0x2ad bit 5 with gait +0x278, when TM +0x802 bit 6 or no point of [cache+0xe8] within 1.8 m (0xf0bfe0, height 5); then
the side walk-off: walkoffTime +0x2a4 += frameDt (f64 0xc10e6e8) while stickMag > 0.05 (NaN passes), +0x2ac bits 5 / 6
clear, the actor has 0xb1f12f0 and 0xf116a0 at sideWalkoffInputAngle, else 0; above sideWalkoffInputTime the walk-off
along the stick. Then TM vf+0x650; in the stop phase, once TimeInPhase > stopTime or the stop clip is done (clip 0 or
0x3673dc0), the charge jump 0x1204780 (tracker [cache+0x250] +0x2fc above 0.0001, [cache+0xa8] vf+0x60(0x100) false,
0x29ba530([0xb223c48], 0xb237a40) false: request 0xb237940 with anim 0x7fd82c63, +0x48 1, +0x4b 0) and, only with the
clip done, BeamIdle 0x1204730 (request 0xb237840, +0x4b 0); last BeamHop 0x12045f0(this, 0, 0, 0).
`state_beam_move_check_oracle` (exe vs port, 0x1204470 / 0x1138aa0 / 0x1204780 / 0x1204730 and the request ctors
native): 1,000,000 cases, 615,426 taken, 20,359 path-end near tests, 86,718 side inputs, 80,122 charge-jump and 152,863
idle requests, 0 mismatches. Mutations 30/30 (data/scratch/abilities/mut_check.py).

## BeamMove processor (ported, `port/state/beam_move_proc.cpp`, `state_beam_move_proc.h`)

Vtable 0x5445858 (vf11 +0x58 0x120b720, OnEnter +0x60 0x120b7f0, OnExit +0x70 0x120b820, vf16 +0x80 0x120b8c0,
vf24 +0xc0 0x120bb00); update 0x120cc40 (batch driver 0x120bc60, dt times +0x18).
- vf11: base 0x1202d00; events -1 / 1e30, played 0, gaitHold 0, clip 0, rate 1, rateNow -1, started 0; mover +0x154
  |= 4; 0x115ca20([cache+0xd0], 1); camera hint [cache+0x98]+0x6c = 0x78d96fd9. OnEnter: base 0x1202d90, foot IK
  0x12031f0 unless request +0x42. OnExit: mover +0x154 &= ~4, hint 0, 0x28cae60 on 0x184c2554 / 0x6908b4a, base
  0x1202e50.
- vf16 receives the Local's graph message (batch A): move (0xcb86ef8f) with facing (default mover +0x680) and graph
  turn to MoverStandard_Move 0x35145b0(mover, &move, &facing, turn, 0); gait, clip, variant, pitch, turnStart, speed
  (+0x1ac); then the clip play 0x120c860(proc, 0). 0x120c410 receives the Local's processor message (vf21): the
  playing clip (layer 0 class) and variant (graph int 0xbcb74ebf), speed 0 unless sent, the vars and 0x5263ab89
  (walking) as the restart argument; started = 1.
- Clip play 0x120c860: clip 0 means the walk 0xc3cac8ca; variant < 0 keeps the playing one. The gait pair 0xe2e03384
  goes from graph var 0xe2e03384 to [[0x9e9ba70]+0x20][gait] (0x28ce990) when they differ, the gait is not -1, the
  clip is not 0x38f6e792 / 0x3311fa8, and the state is under 0.101 s old (NaN too) or the clock passed gaitHold
  (then +0.15 s once started); that restarts the clip from the playing one's time when it is the same clip. A new clip
  or restart: rate 0 for 0x3311fa8 -> 0x89e39b11 or 0x3311fa8 with variant 1; with turnStart the actor event 0xf2f3e0
  when the anim time lies in [turnFrom, turnTo); 0xf328e0; AnimGraph_Request(clip, -1); with an instance a graph
  reset, its events 0x120bec0 (0x305e5717 kinds 0/1/2 into landTime / turnFrom / turnTo, 0x372bbe14 in order into
  +0x174 / +0x17c) and the start time (looping clips: whole loops into +0x3fc and the fraction; else clamped to 0..1).
  Rate: |speed| / root speed (0x28cc530, 1 under 0.01 or NaN) in [0.1, 2], toward it at 8/s (MoveTowards 0x3113c10)
  unless rateNow < 0; 1 off the walk clip; 0x28ce590.
- Rates 0x120ccd0: anims 0x184c2554 / 0x6908b4a (0x28cc1a0) at |speed| / 3, at least 0.5 once the first one's
  length x phase is above 0.4, clamped to +/-20 when finite (+8 |= 1, +0x404). Update 0x120cc40: base 0x1218f10(dt),
  mover 0x3514aa0 unless mover +0x150, foot IK 0x12031f0 after 0.2 s unless +0x160, rates, 0xf2f3e0 once the phase time reaches
  landTime (>= 0) and landTime = 1e30. vf24: layer 0 instance vars 0x65df552d, 0xbcb74ebf, 0xb9381d66, 0x9de5bef1,
  0x18f48f09, 0x2be47be1 and flags 0x6341694, 0xe2e03384.
- Stop clip 0x120c230 (BeamMove Local's phases ask it through 0x119f3f0): stepKinds[1] once the phase time reaches
  steps[1], else stepKinds[0] (NaN: [0]). The 0x372bbe14 events are the walk's foot steps.

`state_beam_move_proc_oracle` (exe vs port; the event iterators 0x23cbe90 / 0x20dd3e0 stubbed, so 0x120bec0's fold
runs in the exe): 1,000,000 cases over the ten functions, 253,452 clip requests, 74,339 gait changes, 76,498 mover
moves, 70,622 actor events, 0 mismatches. Mutations 35/38; the three survivors are equivalent (floor vs trunc of a
time >= 0, the played clip vs the requested one after the play block, gait == -1 vs < 0 where the gait is -1 or a
table index).

## BeamPathFinder (ported, `port/state/beam_finder.cpp`, `state_beam_finder.h`)

A hero component (ClassInfo 0xb1f87f0, 0x240 bytes; the beam Locals find it through 0x29bd7b0(Local +0x148)). 0xf952b0
(from BeamBase OnEnter 0x12039ce) adds it if missing and activates it on the perched ref (0xf95290: ref +0x1e8,
entryFound / entryAligned cleared, active, then Inputs). Two passes run it for components with flags +0x25 bit 0 set
and bit 1 clear:
- the update pass 0xf93640 (and the refresh 0xf97800), active finders only: Inputs 0xf96a30 (actor matrix, stick,
  AvailableLength 0xfa9740 / 0xfa9610 both ways to 5 m with 45-degree turns into availAhead / availBehind and their
  same-path lengths bendAhead / bendBehind, the mover radius, the walk direction: the BeamMove Local's +0x2ad bit 5,
  else tangent . actor forward > 0), Entry 0xf95670, Distances 0xf937b0, Issue 0xf94030, Hop 0xf96cc0;
- the results pass 0xf935d0 (0xf96510): active from the macro state's 0x100000 bit while the ref is set (the ref is
  dropped otherwise), Inputs when active, Results 0xf953f0 (the sweep results, first hit per list), then Distances.

Entry: on a linear path (ctype 2) the control points before and after the perch's segment are candidates when the path
turns there by more than 45 degrees (a point 0.35 m past the corner, within 100 m on the walking side and 0.25 m on the
other); then NextLedge both ways (the paths connected at the ends; the candidate is the closest point to the end
offset 0.35 m sideways toward the stick), kept when it turns more than 45 degrees from the walk, lies within 0.4 m
sideways and the limits. The candidate most along the stick wins; entryAligned when its stick dot > cos 70 degrees,
with entryDist its distance along the walk. Issue: four samples each way at the radius + 0.4 m above the path (along
the ledge with MoveRef when it bends before 4 m, else straight 1 / 2.5 / 5 m, held at the ledge's height), capsules
of the radius + 0.02 between them and one 5 m sphere sweep along the walk. Distances: the horizontal length through
the samples to the first blocked capsule (its hit's distance along that segment), the forward hit's distance along
the tangent, sideAhead / sideBehind = min(max(dist - radius, 0), avail). Hop: hunter list 6 entries of another
entity within 0.5 m height, 1.25 m across, -0.05..2.5 m along, not reachable by walking 8 m (0xfa9840), with
LedgePath flags bit 7 set and bit 16 clear, beside (or moved 0.25 m toward the stick side) by at least 0.2 m, facing
the stick within 70 degrees or along the hop within 0.8, and (unless the perch is within 5 % of its end) not more than
0.8 along the walk; the lowest (dist^2 * max(1 - stick dot, 0.5)^2) wins, moved by 1.25 - |across| toward the stick;
two sweeps test it (hero to the point at 1.25 m, and 0.5 m vertical at the point).
Queries: 0xf93c60 (BeamHop) takes the hop sweeps when pending and gives the hop entry when clear and farther than
dist; 0xf93d70 the stick's entry nearer than dist (BeamIdle strict 1.25: aligned with 0.4 m of samples past it;
BeamMove 0.66: any found entry); 0xf97850 walking off the end (no entry, more than 1 m of samples ahead, nothing
within 1.9 m forward); 0xf93de0 the walk direction.

`state_beam_finder_oracle` (exe vs port on a fake finder, ledge world and hunter list; every LedgeRef, curve, entity,
component and collision call stubbed into a call log, answers hashed from the arguments): 1,000,000 cases over the
twelve functions (55,723 entries found, 26,210 on another path, 16,572 hops, 8,388 hop targets, 17,620 past-end),
0 mismatches; mutations 59/61 (survivors equivalent: the capsule top's 1 + y vs y + 1, a sample's height on a path
that the NaN check replaces anyway). Every caller passes strict 1 to 0xf93d70: BeamIdle 1.25 (0x120ac2a), BeamMove
batch A 0.66 (0x1210151), BeamMove inputs 3 (0x1210b42).

Reach test 0xfa9840 (ported, `port/launch/ledge_snap.cpp` `ReachesWalking`; also called by the launch post filter
with q 0x81 / 4 m and the ledge grab's standing-ledge test): 0xfa9900 forward, then backward. Each step: the target
and the ref's entities resolve (else false), the same entity is true (distance untouched), a looping curve is false;
the length to the curve's end in the walk direction (0x310ea70 / 0x310eab0, curved formula even on linear paths) plus
|ref.extra| over the radius is false; else 0xfa5f60 gives up to 4 connected ledges and the step recurses on each with
the radius left, adding the distances. 0xfa5f60 (`ConnectedLedges`): component +0x86 bit 6 gives none (set on 400 of
501 MSM2 tile i22 paths and 18,117 of 23,843 LS paths); static connections (bit 5, not closed by bit 2 / 3) throw as in
NextLedge (none in either set); without dynamic none; else 0xfa6410: the paths 0xf9de30 finds 0.5 m around the end
point pushed 0.1 m sideways (GetBestLedgePathFromAllPaths' filters without ranking or direction override, up to 4,
flag by t), each at its closest point (8 iterations) with extra = end point - that point and the direction away from
ref (within 0.25 m of its own end by t, else by its tangent along ref's walk).
`launch_snap_oracle` (exe vs port over MSM2 tile i22 and LS LedgePaths, bit 6 cleared on 60 % of paths for
coverage): 100,000 cases per set each for 0xfa9840 (targets: own path, up to three connected hops, random, dead),
0xfa5f60 and 0xf9de30 (random points, reaches, caps), 0 mismatches; mutations 31/33 (survivors equivalent: the
length's scale factor without |y|, 0xfa6410's own-path skip that 0xf9de30 already does).

## Side exits (ported, `BeamSideExit`, `TransitionJumpDownStick`, `TransitionFreeRunLaunchHeld`)

With the stick off the beam's side (BeamIdle CheckTransitions' last block: stick magnitude above 0.05, no 0xb1f8b70
+0x78 bit 8, acos|ref side . stick| in degrees at least sideWalkoffInputAngle) BeamIdle and BeamMove try 0x1204be0;
with the stick toward the side (under that angle) BeamIdle tries TM vf104 then vf99.
- 0x1204be0(L): the TM stick gate 0x1138380 (TM +0x7d4 not at most 0.02 (.data 0x99c1820; NaN passes, `jae`) and
  0x144ec00(actor, &TM +0x760)), TM_Bit802_6 0x1138aa0 (the free-run button), the perched entity (Local ref +0x34)
  without 0xb1f8b70 +0x78 bit 8, the stick +0x18c within acos 0.8 of the actor block's forward +0x16c (`(s.y f.y + s.x
  f.x) + s.z f.z >= 0.8`, NaN fails), at most 1.5 m of ledge the way the hero faces (+0x1b8 when +0x1c4, else +0x1bc;
  NaN passes, `ja`), then TM vf102 0x1114d00(0), the free-run launch off the ground (vf98's mount or dive-off, vf100's
  pivot / dismount / type-2 jump).
- TM vf99 0x1113e10(tm) and vf104 0x1114df0(tm, ledge) share a gate: stick magnitude +0x7d4 not under global 0x99c181c
  (`ja`, NaN passes) and TM +0xaa0 (the free-run hold time the HTM input update keeps) not under 0.25, or 0.4 when TM
  +0xa9d is set (vblendvps on the dword compare). vf99 then needs TM +0x7c4 bits 4 and 8 clear and the tracker charge
  ([[tm+0x658]+0x250] +0x2fc) at most 0.05 (`jb`, NaN fails) and calls vf100 TransitionJumpDownFromLedge with
  {0, TM stick +0x760, anim 0, distance 0.66, mount / force / run 0; +0x1b not written}. vf104 calls vf105 0x1114e70(tm,
  0, 0, 0, 0, ledge, 0) with BeamIdle's perched entity (rbx at 0x120af39) as the ledge, whose markup component
  0xb1f0c00 the free-run launch reads (LS ledges have none).

Oracle `state_beam_side_oracle` (tests/state, exe vs port; 0x1138380 and 0x1138aa0 native, 0x144ec00, the resolve,
both component lookups and the TM vtable's +0x320 / +0x330 / +0x348 stubbed into a call log): 1,000,000 cases (74,883
side exits reach vf102, 142,277 vf99 calls reach vf100, 525,102 vf104 calls reach vf105), 0 mismatches; mutations 24/24
(`data/scratch/claude-perch/side_mut.py`). Recorded: 0x1204be0 returns true once in peter_ground (Peter's RT + forward
off the perch: HeroStateJump type 2, +0x94 0x20) and once in swing_launch; TM vf104 / vf99 are called 2-3 times per
session from BeamIdle and never true on the 34-session set.

Host: HostBeam's check envs run the three (StickGate true: no look component target; NoSideExit from the LS path's
flags bit 8; the tracker charge from BeamFrame::tracker; global 0x99c181c as BeamFrame::stickMin) and hand the TM
calls to BeamHost: groundFreeRun (Ported::groundFreeRunCheck, the ground's TM vf102), jumpDown
(TransitionJumpDownFromLedge on Ported's jump-down world and free-run env) and freeRunLaunch (HostMount's
FreeRunLaunch with no markup). Ported::perchSideExit sorts the result: a ground jump request (GroundEnvImpl in
Move::Perch) is BeamNext::Jump, a pivot or dismount request downNext_, any other taken one the SprintMount / vault
request (DownNext::Mount); perchFrame enters it with downEnter(true). `beam_host` side / drop scenarios check
HostBeam's calls (1,322 point perches ask the free-run launch on the first frame of the stick along the hero, 95
with more than 1.5 m ahead do not; 1,417 ask vf104 then vf99 once the button is held 0.25 s). `perch_takeoff_host` (tests/host) runs the whole traversal (makePorted, Seed::perch on LS point perch
path 4528, a street plane 20 m below, camera along the hero, 30 Hz): A on frames 30-31 jumps on frame 32 with the
request type 0x1c / +0x94 0 (the ten Peter openings' request), RT + forward from frame 30 takes the side exit and TM
vf102's type-2 jump on frame 30 (+0x94 0x20, peter_ground's request), RT + the stick toward the side enters
HeroStateParkourPivotToDismountJump on frame 38 through vf99. That pivot then stays at its clip's time 0: the
processor's GraphStateRate reads layer 0's instance as the graph state entity (HostPivotDismount), BeamIdle's looping
clip mid-loop, so the rate is 0; MSM2's entity for a perch drop is not recorded.

## Not ported

NextBeam 0x1203f70 (Los Santos has no beam links, component 0xb1f8a50: the host answers false; never true on the
34-session set), the rest of the BeamIdle
processor (vfa0 0x12089a0: after BeamBase's 0x1202f20, which moves the ref to (entity, t) through 0x1218620 /
0xfaa0a0 and sets up the foot IK, it re-reads the new path's perch mode into +0x1a4, sets or clears flags bit 3 and
requests 0xee09575 (phase 4) or 0xf0d04aa7 (phase 1); no caller in the beam code, it runs when the ref moves onto
another path, which needs beam links that Los Santos does not have; no call on the 34-session set (pc_bi_va0)),
HeroStateBeamHop (0xb237640, from 0x12045f0: the finder's hop target 0xf93c60 at 1.7; never true on the 34-session
set), HeroStateBeamEnter and HeroStateFlyToPerch (no recording has them).
