# Dodges from the jump and dodge buttons: TransitionJump 0x1105420

HeroTransitionManager vf28 (+0xe0) `TM_TransitionJump` 0x1105420 is the air jump and dodge entry. Airborne states
call it from their transition checks (HeroStateSwingLocal CheckTransitions 0x1330070, the jump states around
0x12df310..0x12e8950). It asks HeroDodgeManager (`[HeroPointerCache+0x168]`) for a dodge type, then requests
one of three states by the class of the type's entry:

| entry class (vf1) | state requested | ClassInfo | request ctor (type id global) |
|---|---|---|---|
| 0xc5043bf2 HeroDodgeJump | HeroStateJumpDodge | 0xb2464b0 | 0x12e10f0 (0xb24652c) |
| 0xd92af381 HeroDodgeAir | HeroStateAirDodge, after the traversal dodge vf33 0x1106930 declines | 0xb2429f0 | 0x12beaa0 (0xb242a6c) |
| anything else, or the tracker holds a target | HeroStateSplineDodge through TM vf29 0x1105fe0 (+0xe8) | 0xb249ee0 | 0x1317c20 (0xb22e03c) |

Both requests are the jump base (JumpData_Ctor 0x12dec80, +0x00..+0x9b) followed by 8 bytes at +0x9c and a flag
byte at +0xa4, size 0xa5. The traversal dodge is in [traversal-dodge.md](traversal-dodge.md).

Arguments: `(tm, window, dir, kind, flags, data, entity, minTime, type)`. `type` -1 lets the manager choose
(0x1087060). `data` is a SwingJumpData (its +0x0c), `entity` an entity reference (u16 +8, u32 +0xc).

## Steps

1. Refused when TM +0x7c0 bit 10, 5 or 14 is set. Otherwise TM +0xb64 = the frame value 0xc10e708.
2. The press: flag bit 5 selects the jump button 0xd69724b0, else the dodge button 0x5f911068. With the dodge
   button and manager +0x1d96 bit 6 clear (0x1087f60), it counts as pressed on a tap (0x10569d0, the window and
   0.35), or when the button is held (0x1056430, 0.1 s) with action 0xcd07a28 up and either global 0x99e7a04 == 0
   or TM +0x802 bit 3 clear. Otherwise HeroButtonCache_Pressed with the window. Without a press and without bit 5,
   a queued input (0x11382a0) counts. Flag bit 0 forces the dodge without a press.
3. Type and entry: 0x10862e0(mgr, type). Entry +0x08 zero refuses.
4. Direction: the facing (TM +0x700), negated when entry +0x18 is set; the `dir` argument replaces it, else the
   manager's hint 0x1087220 when not all zero (NaN counts as zero). The stick (TM +0x760) replaces it when
   TM +0x7d4 >= global 0x99c181c and flag bit 1 is clear. Flag bit 12 needs that stick and a direction more than
   0.75 against the facing.
5. Volume target, for type 0x24 unless flag bit 4 or TM +0x7c4 bit 23 is set or the tracker holds a target
   (0xf310a0): 0xfae210 gives a handle; with bit 33 set and 0x28a8970 resolving it, the direction becomes the flat
   direction from the target to the hero (0x4c1790, -facing when zero) unless the stick set it, and
   0x10863e0(mgr, target, &dir) kind 0xb makes the type 0x26, kind 0xa 0x25.
6. The direction goes through 0x1085810. SwingJumpData for the type (0xf3ba60 with height 0); entry +0x98 >= 0
   caps its jump gravity at |+0x98|. The mover velocity is ((+0x2d4 - +0x3c4) - +0x304) / +0x44c (0 when
   +0x44c <= 0).
7. HeroDodgeJump: refused with flag bit 9, or with TM +0x7c4 bit 14 clear and tracker +0x2fc above 0.0001. The
   request: direction (the ledge path's negated tangent when the tracker's path +0x5f is 4), +0x5c =
   max(entry +0xb8, minTime) / (entry +0xb4 if > 0, else max(+0x48, 0) + max(+0x44, 0)), 0 with flag bit 2; +0xa0
   the entity's id bits; +0xa4 = 1 | (flag bit 0 ? 5 : 3), | 0x18 with +0x9c = its +0x174 when the state machine's
   top is HeroStateJumpOffTarget, | 0x20 for types 0x2e and 0x30. With `data` (+0x0c != 0x3e): +0x40 the mover
   velocity, +0x92 its +0x0c.
8. Not HeroDodgeJump: the tracker target or a class other than HeroDodgeAir hands over to vf29
   TransitionSplineDodge. It asks 0x1087060 again (bit 10 clear) and needs type 0x2b, flag bit 9 clear, a tracker
   with a target (0xf310a0) and tracker mode (0xf30360) other than 2. The request (0x38 bytes, the same as
   TransitionGroundJump's tracker jump): +0x24 = TM +0x76c, +0x30 the type 0x2b SwingJumpData anim, +0x34 its +0x08.
   The result is vf29's.
9. HeroDodgeAir without a volume target or `entity`: refused when 0x10882a0 holds (manager +0x1cf4 > 0, +0x1d96 bit
   7 clear) or when the mover is falling (vf+0x80 y < 0) with mover +0x6e0 < 0.5. TM vf244 0x11319b0 true ends with
   true. Flag bit 9 needs the volume target; without bit 9 and bit 11 the traversal dodge vf33 goes first. The
   request: +0x5c = entry +0xc4, +0x40 the mover velocity, +0x9c the handle of the volume target (+0xa4 bit 2) or of
   `entity` (bit 1), bit 3 from flag bit 7, bit 0 always.
10. Both requests: +0x58, +0x60, +0x64, +0x2c from the SwingJumpData; +0x74 = 1; +0x94 bit 6 when 0x1138d30. A
    granted request consumes the dodge button unless the state machine's +0xe38 is set.

## Port

`TransitionJump` and `TransitionSplineDodge` in port/state/transition_jump.cpp (msm2/state_transition_jump.h). The
manager predicates and the mover, tracker and global fields are read through `TransitionJumpWorld`; the calls go
through `TransitionJumpEnv`. `NormOr` (math.h) is 0x4c1790; `SetJumpType` and `TrackerJumpBase`
(state_ground_jump.h) are 0x12df2d0 and 0x1317c20.

state_transition_jump_oracle runs the originals with logging stubs on random TM fields, flags, types, directions,
entries, mover and tracker fields and answers; vf29 runs real inside 0x1105420 and alone (also without a tracker):
1M cases each, 5M checks (result, call log with the request bytes, the TM after), 0 mismatches. Mutations: 0x1105420
49 of 50, vf29 5 of 6. Both survivors are equivalent: +0x92 is written also when `data` +0x0c is 0x3e, the
request's default; and the type 0x2b anim is never 0. Not hosted: the GTA plugin's air states do not call it yet,
and HeroStateJumpDodge (partly) and HeroStateSplineDodge are not ported.

## Dodge entries

0x10862e0 returns a HeroDodgeJumpBase (reflection, 0xb0 bytes): IsEnabled +0x08, NoInputGoesBackward +0x18,
JumpConfig +0x20 (HeroJumpMotionData: TimeToPeak +0x44, TimeToFall +0x48), MaxFallGravity +0x98,
ForceEarlyTransitionStateTime +0x9c, FaceDodgeDirection +0xa0, AlignMotionJointWithTravelDirection +0xa1.
HeroDodgeJump (0x100) adds AllowSpeedModificationUsingStick +0xb0, TranslationTime +0xb4, BaseTranslationDistance
+0xb8, Neutral/Forward/BackwardStickSpeedPct +0xbc..+0xc4, MinForwardStickSpeed +0xc8, TimeForMaxStickInput +0xcc,
MaxStickInputAtMinTime +0xd0, Min/MaxAnimRate +0xd4, +0xd8, RestoreFacingOnLand +0xdc, RequireJumpAnimToFinish
+0xdd, UseNorthSouthAnimFilterOnly +0xde, JumpAnimName +0xe0, LandAnimName +0xf0; HeroDodgeAir (0xd8) adds AnimName
+0xb0, IntroDuration +0xc0, InitialSpeed +0xc4, DragStartTime +0xc8, StartingDrag +0xcc, EndingDrag +0xd0. Port:
`DodgeEntry`, `DodgeJumpEntry`, `DodgeAirEntry` (state_transition_jump.h). 0x10862b0 is 0x10862e0 returning null
unless the class is HeroDodgeAir.

## HeroStateAirDodgeLocal (driver, vtable 0x5452900, 0x3d8 bytes)

The JumpLocal record, then +0x3a0 the target handle, +0x3a8 the HeroDodgeAir entry, +0x3b0 intro end (actor value
0xf7b9026f), +0x3b4 rise rate, +0x3b8 face end (actor value 0x654cd1bc), +0x3bc time since the intro, +0x3c4 intro
velocity (request +0x40), +0x3d0 flags (bit 0 target, 1 align, 2 early exit, 3 TM vf26 exit), +0x3d1.

- OnEnter vf11 0x12bee30: the request's +0x9c handle when +0xa4 bit 2 (volume target), JumpLocal OnEnter; flags
  bit 1 set, bit 2 = request bit 0, bit 3 = !request bit 3; +0x180..+0x197 zero; +0x150 and +0x198 = the request
  direction (+0x34, 0x12dee60). With the target entity: 0x12fb650 turns +0x144 toward it (bit 0); else, without
  FaceDodgeDirection, +0x144 = the actor's forward. Then 0xfb7150, fall mode 0, 0xfc6630(1, 0, 0).
- vf12 0x12bf100: with bit 3 and the clip past the intro (and past +0x268 when there is a target), TM vf26 (+0xd0)
  first; then the base CheckTransitions 0x12e8950. vf25: true while bit 2 and the clip is before min(+0x270,
  duration); ForceEarlyTransitionStateTime > 0 ends bit 2 after that time in state. vf26: false while the graph's
  layer 0 plays. vf27: mover +0x6dc < 0 and (TimeToPeak + TimeToFall <= +0x3bc or the layer is done). vf29:
  TransitionFall with the mover's velocity and request +0x98 bits 1 (+0x364) and 5. vf33: time in state in
  [0.25, 1], clip past the intro, [cache+0xb8] vf+0x678. vf39 (once): +0x3b0, +0x3b8, +0x278 = -1. vf64: true.
- Motion (vf41 0x12bf220, then the base 0x12eb300): with bit 1, AlignMotionJointWithTravelDirection rotates the
  forward by the rotation from the layer root's motion (0x28ccad0 +0x14, flattened) to +0x150 into +0x144, and
  +0x3b4 is set so +0x3c8 reaches 0 by the intro's end (capped to 1 m). vf22 = (+0x308, +0x308, +0x308, 1), vf52
  = +0x308. vf56: during the intro only +0x180 x dt, while +0x3c8 moves to 0 at |+0x3b4| and +0x3c4 decays; after
  it, +0x308 along the direction, with drag from DragStartTime blending StartingDrag to EndingDrag over the jump
  time (expf), then vf60. vf57: +0x144; before +0x3b8 with a target, the graph turns it (0x28c8f30, rate 1e5);
  reports a turn (OR-ed into message 0x7a248ff0) with bit 0 or 1. vf60 = the traversal dodge's (floor clamp).

Port: port/state/air_dodge.cpp (msm2/state_air_dodge.h); the motion overrides are the `ad` branches of
port/state/air_motion.cpp, entered by `AirMotionAirDodge`; 0x12fb650 is `FaceTarget` (below).
state_air_dodge_oracle runs the 15 overrides from the exe on random drivers, entries,
requests, transforms and answers (FallRequest bytes the constructor leaves unwritten masked) and compares result,
call log and driver bytes: 1M cases each, 46M checks, 0 mismatches. Mutations 60 of 63; the three survivors are
equivalent (the swapped addends of a dot product, the sign of a zero intro velocity, and the rise-rate branch at
exactly 1 m, where both branches give the same rate). vf22, vf52 and vf60 there check the exe against the expressions; the port's lines in
air_motion.cpp wait for the recorded air-state tests.

## HeroStateAirDodge (processor, ClassInfo 0xb2429f0, vtable 0x5452698, 0x608 bytes)

The HeroStateJump record, then +0x498 the HeroDodgeAir entry, +0x4a0 the invulnerability handle, +0x4a4 the
collision entity, +0x4a8 the target, +0x4b0 a HeroAnimWebFXFireEvent (0x148 bytes), +0x5f8 intro end, +0x5fc the
vy at entry, +0x600 the group transition hash, +0x604 ignoring, +0x605 flags (bits 0..2 rate phase set, 3 counter
record, 4 FX fired, 5 FX blocked). The dodge type is 0xf3c9d0 of the jump type (+0x43c; HeroStateJump vf39
0x12de120): 0..5, 0x11, 0x36, 0x37 give 0x10; 0x12, 0x3b give 0xf; 0x20..0x22, 0x2b give 8; 0x24..0x27 give
9..0xc; 0x2d gives 0x11; 0x3d gives 0x17; the rest 0.

- OnEnter vf11 0x12bde20: request +0xa4 bit 1 the entity, bit 2 the target (both from the +0x9c handle); the entry
  of type +0x91; bit 3 from the target's counter record (0x1087740 +0x88). Direction tag: with a target entity,
  0x12fb650 faces it and the tag uses the 45-degree cone in that basis; else the request direction in the actor's
  rows with limit 0x3f34fdf4. Then HeroStateJump OnEnter 0x12db620, macro 0x400, intro end = actor value
  0xf7b9026f, the WebFX event starts, invulnerability (InvulnerabeTime +0x10, KnockbackImmuneTime +0x14), collision
  ignore of the entity. With the target and a local hero: lock 0xf272a0, notify 0xaa1c30, track 0xf698d0, and on
  the group 0x10395c0 a transition by dodge type: 0xb by the graph's direction tag (0x13eb3383 set 2 and
  0x2e001471, 0xeef2044b set 1 and 0xe156f62d, 0x3444af63 0xd051a36, else 0xa0d1784e), 0xa 0xa0d1784e.
- vf30 0x12be6f0, the clip rate, once per phase: intro end / IntroDuration; to rise end (+0x3c0) (rise end - t) /
  TimeToPeak; then (fall end or the clip duration - t) / TimeToFall, at least 0; 1 after fall end.
- OnExit vf13 0x12be350 undoes OnEnter (FX stop, collision scale 0x351fd90, invulnerability, macro, ignore, rope
  channels, group reset and leave, cache +0x228 exit 0x10537b0), rate 1. vf15 0x12be530: entering
  HeroStateJumpAction during the intro restores vy. vf37 0x12be590 (DodgeStart): HeroDodgeManager start 0x1088d40
  or chain 0x108ac10 without a target; with one, start if idle and register the WebFX handler 0x12bed60 (fires
  once unless blocked); cache +0x228 0x1053810(6, 0, +0x1c). vf38 0x12be850 (DodgeEnd): with a target, the lock
  time is restored and tracking ends; the manager continues 0x1089220 unless the next state is DodgeToWall.

Port: the `AirDodgeProc*` functions in port/state/air_dodge.cpp, `DodgeTypeOfJump` in transition_jump.cpp.
state_air_dodge_proc_oracle runs vf30, OnEnter, OnExit, vf15, vf37, vf38 and 0x12bed60 from the exe (0xf3c9d0,
vf30 and vf39 real inside) with about 50 logging stubs, and 0xf3c9d0 on 0..0x1ff: 1M cases, 14,001,512 checks, 0
mismatches. Mutations 66 of 67; the survivor raises the 0x3f34fdf4 limit by one ulp, which random directions do not
hit (the traversal dodge has the same survivor).

## HeroStateJumpDodgeLocal (driver, vtable 0x5456460, ClassInfo 0xb2467b0, 0x3e0 bytes)

The JumpLocal record, then +0x3a0 the clip time the dodge ends (actor value 0xf7b9026f), +0x3a4 a quaternion (the
rotation from the clip's root motion to the stick direction), +0x3b4 align pending, +0x3b8 the HeroDodgeJump
entry, +0x3c0..+0x3c2 request +0xa4 bits 0..2, +0x3c4 the target handle (request +0x9c), +0x3c8 0x1086c10(mgr)
+0x128, +0x3d4 lift (1e30 at entry), +0x3d8 signed stick time, +0x3dc root motion on, +0x3df request bit 6.
Overrides 11 12 13 22 23 25 26 27 28 33 39 41 46 52 56 57 59 60 61 63 64 67 68 and a new slot 70 (+0x230, true).

- OnEnter vf11 0x12e1ff0: the entry of request +0x91 (0x1086810), JumpLocal OnEnter, +0x3a4 = identity, +0x150 and
  +0x198 = the request direction, the CeilingCushioner component (0xafa480), without FaceDodgeDirection +0x144 =
  forward; 0xfb7150, 0xfc6630(1, 0, 0), [cache+0x138] +0x1000c |= 1, +0x274 = -1.
- OnExit vf13 0x12e21e0: 0xfb6360; unless the next state is HeroStateJumpDodgeLandLocal (0xb2466b0), 0xfc5da0 and
  the +0x1000c bit cleared; 0xf26f10([cache+0x1a8], 1); the target's WAMTarget component (0xb2173d0) +0x108 bit 8
  cleared; timescale request 9 ended (0x2daf240 on 0x9f97420); 0x10b6c30; cushion removed; JumpLocal OnExit.
- vf12: clip time >= +0x3a0 and TM vf26 (+0xd0), then CheckTransitions. vf25: true with RequireJumpAnimToFinish;
  else true while +0x3c0 and time in state < 0.35 and not 0x10b7f30([cache+0x178]) (+0x3c0 cleared otherwise).
  vf26: with RequireJumpAnimToFinish false while the graph's layer 0 plays, else JumpLocal vf26. vf27: false while
  the layer plays, else JumpLocal vf27. vf33: !+0x36a and [cache+0xb8] vf+0x678. vf39 (once): +0x3a0. vf46: air
  control only with AllowSpeedModificationUsingStick. vf64: 0x10b7f30 or time in state >= 0.4. vf67 = vf68: true
  unless 0xf3c940(type) and time in state <= max(0x99e7ab4 (0.4) + 0.1, 0.5). vf23: 0xd69724b0. vf63: empty.
- vf22 0x12e2960: with AllowSpeedModificationUsingStick (backward, neutral, max(MinForwardStickSpeed, forward)) x
  +0x308 percentages, else neutral x3; and 0.7. vf52 0x12e2a40 (mag > 0): w = 2 Sat((Norm(vf49) . stick + 0.707)
  x 0.707) mag - 1 picks between neutral and forward (w >= 0) or backward, and +0x3d8 counts State_Dt on either
  side (positive toward, negative away).
- vf41 0x12e23b0: with +0x3b4 and AlignMotionJointWithTravelDirection, the layer's root translation (0x28ccad0)
  in actor space gives +0x3a4 = QuatFromTo(it, stick); the actor forward rotated by it, flattened, becomes the
  facing and the basis (BasisFromDirection with up). Then, while the clip time is before +0x3a0 and +0x3dc is
  set, the graph's root block (+0x538: rotation +0x53c, displacement +0x54c) goes out as message 0x3678bf0
  (0xcb86ef8f displacement in actor space, 0xb37847ee facing, 0x7a248ff0 1) instead of the JumpLocal motion.
- vf56 calls the JumpLocal one; its target is vf59 0x12e2c70: the stick direction at |v|. vf57 0x12e2ee0: the
  facing turns by the (x, z) angle from the mover velocity minus its +0x2e0 component to v (both above 1e-4).
- vf60 0x12e2da0: removes the last lift from vy (+0x3d4 unless 1e30 or 0), JumpLocal vf60, adds the lift query
  0x1053150([cache+0x228]) to y and lift/dt to vy and +0x3d4, then the CeilingCushioner (0xafa230) when present.
- vf61 0x12e31c0: rate = Ramp(time in state, VelocityAccelTimeMin, Max), scaled with the stick by
  (1 - MaxStickInputAtMinTime) Sat(|+0x3d8| / TimeForMaxStickInput) + MaxStickInputAtMinTime and mag, maps onto
  VelocityAccelAccelMin..Max; MoveTowardsVec, then the length capped at cp.
- vf28 0x12e34a0: TM vf+0x6d0(1), else HeroStateJumpDodgeLand (0xb2465b0). Its request (0x12e15a0 on 0x1361be0,
  0x6c bytes, type id global 0xb24662c): +0x48 Norm(+0x15c), +0x54 the quaternion +0x3a4, +0x64 the current clip's
  HeroParkourTransitionEvent +0x154 (as in sprint-mount.md; 0 without), +0x68 the type byte +0x354.

Port: port/state/jump_dodge.cpp (msm2/state_jump_dodge.h); the motion overrides run as the `jd` branch of
air_motion.cpp. state_jump_dodge_oracle runs OnEnter, OnExit, vf12, vf22, vf25, vf26, vf27, vf33, vf39, vf41, vf46,
vf28, vf52, vf57, vf59, vf60, vf61, vf64, vf67 and vf68 from the exe (vf70 and the math real) with logging stubs on
random drivers, entries, movers, requests and answers, and compares result, call log (with the JumpDodgeLand
request bytes), driver bytes, the +0x1000c mark and the WAMTarget flag: 1M cases each of 20 functions (vf28 too),
0 mismatches; mutations 32/32, 48/49 (the survivor lets mover dt 0 through, which still gives no velocity) and 9/9
for vf28. No recorded session enters HeroStateJumpDodge yet, so the `jd` wiring in air_motion.cpp has no recorded
test. JumpDodgeLand's native Idle-derived callbacks and frame paths are ported below;
their host integration is still required.

## HeroStateJumpDodge (processor, ClassInfo 0xb2464b0, vtable 0x54560a8, ctor 0x12e1050, 0x4b8 bytes)

The HeroStateJump record, then +0x498 the invulnerability handle, +0x49c the request's +0xa0 entity (the hero's
collision ignores it), +0x4a0 the HeroDodgeJump entry, +0x4a8 the clip time the dodge ends (actor value
0xf7b9026f), +0x4ac vy after HeroStateJump OnEnter, +0x4b0 ignoring, +0x4b1 request +0xa4 bit 6.

- OnEnter vf11 0x12e0820: the entry (0x1086810), the direction tag before HeroStateJump OnEnter: 0xfc9d388b with
  request bit 5, else 0x119ef80 (North or South only, cos limit 0) with UseNorthSouthAnimFilterOnly, else 0x119ed90
  (no diagonals, 0.7071). Then macro 0x400 unless bit 6, the end time, 0x35206b0 when +0x3d4 < 0, the CVCMoveData
  +0xa5 = 1 when .data byte 0xb2465a1 is set, the invulnerability (InvulnerableTime, KnockbackImmuneTime, -1),
  +0x458 = 0, the clip jumped to the end time with request bit 3, the collision ignore, TrackingSenseComponent
  0x1013280 unless bit 6, and 0x1053810([cache+0x228], 4, 0, +0x1c) when request +0x9c is set. OnEnter does not
  null-check [cache+0xa8] or the CVCMoveData.
- OnExit vf13 0x12e0ac0: HeroStateJump OnExit, 0x351fc80(actor, 1), 0x351fd90, CVCMoveData +0xa5 = 0, release the
  invulnerability, macro 0x400 cleared unless bit 6, unignore, 0x10537b0.
- vf15 0x12e0bb0: in HeroStateJumpAction before the end time, vy = +0x4ac. vf30 0x12e0da0: clip rate 1 before the
  end time, else HeroStateJump vf30 and the graph rate clamped to Min/MaxAnimRate (each when > 0).
- vf28 0x12e0c50 (time to land): HeroStateJump's while vy > 0 or +0x370 > 0.707; else 0 when mover +0x6e0 is not
  above 0, else the roots of a t^2 + vy t - h with a = -0.5 x +0x3b8 (FLT_MAX without one; the smaller when both
  are >= 0, else the larger).
- vf38 0x12e0e70: HeroDodgeManager_Continue unless the next state is none or HeroStateJumpDodgeLand. vf39: 0 with
  +0x4b1, else 8. vf22..vf25 are constants 0.75, 2.0, 0.33, 2.0 (HeroStateJump: 0.5, 1.2, 0.5 or 0.8 by +0x474
  bit 6, 5.0).

Port: `JumpDodgeProc*` in port/state/jump_dodge.cpp, `DirectionTagNorthSouth` (0x119ef80) in
port/state/direction_tag.cpp. state_jump_dodge_proc_oracle runs OnEnter, OnExit, vf15, vf28, vf30, vf38 and vf39
from the exe (the direction tags and HeroStateJump vf28 real): 1M cases each, 14M checks, 0 mismatches; mutations
54/55 (the survivor drops a max with 0 under fabs).

## HeroStateJumpDodgeLand (Idle-derived ground landing)

HeroStateJumpDodgeLand (processor vtable 0x5456250, driver 0x5456378) derives from HeroStateIdle/IdleLocal.
The standalone runtime must retain this ground state and consume JumpDodge vf28's 0x6c-byte request.
`state_jump_dodge_land.{h,cpp}` ports processor enter/exit/clip choice and driver enter/exit/check/root motion.
The processor preserves native target start/focus/end calls, macro40 and mover limits. The driver requests
the next DropoffHunter direction (f0cb30), applies the ground edge guard (1458ce0), and sends facing and
displacement fields to the Idle processor. f0cb30 writes +438 and +444; it does not clamp the displacement.

Constructor12e1e30 initializes the transition window through1456350. Lazy loader12e1e80 fills it from graph
events and reads landing recovery time ad0aa0d9, using layer length for a negative or unordered result.
BatchA12e1c90/12e1f00 sets the minimum transition time, loads the window, executes IdlePhaseA and then clears
alignOn. BatchB12e1dc0 executes IdlePhaseB. Both loops retain component activation and clock scaling.
Shared1a1453df executable oracle:200k cases x13 paths,20.8M checks/0, including complete object writes and
ordered callbacks. Sharedceba3a96 ground-motion/direction oracle:200k cases/600k checks/0.

Native clip/config/request hosting and recorded replay remain open. The current traversal graph cache
lacks Dodge_Jump_Land e055d1ac and type21's override821d6807; the native active-animset stack is being recovered.
IdleDriver1363450 indexes the native gait table with signed stance, including -1. The table at9e9c6c0
has prefix9e9c6bc=0. dev/ground-boundaries idle_denter6054/7046/8258 each request stance-1 and return
driver+174=0; all574 captured hashes match the static table. Shared4da690f9 retains this prefix in
RunTuning::gaitHash and passes ground_host with native-constructor stance-1 for Peter and Miles.

## HeroStateSplineDodge (hosting pending)

HeroStateSplineDodge (processor vtable 0x5459b10, driver 0x5459be0) is entered only from vf29, which needs a
tracker target (0xf310a0). The host never sets one. The state is an animation-driven dodge around that target:
OnEnter 0x1317690 takes the direction from the request +0x24; when it is zero, the tag is request +0x34 and the
direction an actor transform row by that tag (0x13eb3383 row 0, 0x3444af63 row 2, 0xa97bead5 -row 2, else -row 0),
otherwise macro 0x20 when its y >= 0.5, else the 0x119ed90 tag (0.707) and macro 0x400. Then mover +0x77c |= 0xa0,
AnimGraph_Request of request +0x30 (-1.0), and HeroDodgeManager_Start kind 8 with the direction; vf20/vf21 hold and release a lock on the target while +0x100 (actor value
0x838a94f1) is > 0. The driver's vf12 0x1317d00 is its CheckTransitions (clip time against +0x140, then the TM
transitions).

## Facing toward a target: 0x12fb650

Called by both AirDodge halves and by HeroStateRollLocal OnEnter 0x12fcac0 and 0x12fa4d0 with (out0, facing,
basis, dir, actor, requestDir, dodge kind, target entity); the actor and the entity point at their transform
(0x378800 reads row 3). Kinds 2, 5, 6, 0xb (jump table 0x12fb9a8): the (x, 0, z) direction to the target,
normalized (the actor's forward when it is 0), snapped; facing = basis = it. Kinds 3, 0xa: facing = dir = -request,
basis = forward. Others: facing = forward, basis = forward snapped. The snap 0x12fb230 builds BasisFromDirection
(request, +y) and returns +-r2 when r2 . v is past +-cos 45 deg (NaN takes the negative side), else +-r0 by the sign
of r0 . v. out0 is always basis. Port: `FaceTarget` in port/state/direction_tag.cpp (msm2/state_direction.h).
state_direction_oracle runs 0x12fb650 from the exe on random transforms (NaN, inf, the target straight above),
requests and kinds: 1M cases, 4 outputs each, 0 mismatches; both AirDodge oracles now run it real. Mutations 32 of
33; the survivor regroups the dot products, which only matters for r2 (r0's y is exactly 0) at a cancellation that
lands on the threshold.
