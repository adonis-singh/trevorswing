# Swing state machine

RVAs throughout (VA = 0x140000000 + RVA). Decompilations referenced here are regenerated with
`re/decomp.sh <rva>` into `data/re/decomp/<rva>.c`.

## Engine model

- Hero states are **components** on the hero actor. A state is active when its flags byte
  `+0x25 & 3 == 1`; the per-class batch updaters (ClassInfo slots) skip other instances.
- Each traversal state is two classes:
  - processor `Hero::HeroStateSwing` (vtable 0x545b170, size 0x2f0, ClassInfo 0xb24b740), chain
    HeroStateSwing <- HeroStateBase <- StateProcessorBase <- State <- Component. Replicated;
    applies motion results and effects.
  - driver `Hero::HeroStateSwingLocal` (vtable 0x545b290, size 0x730, ClassInfo 0xb24b850), chain
    HeroStateSwingLocal <- HeroStateBaseLocal <- StateDriverLocal <- StateDriverBase <- State.
    Computes the motion.
  - They exchange messages: `HeroStateSwingAction` (driver -> processor, sent at the end of
    UpdateMotion) and `HeroStateSwingUpdate` (sent by the driver's Update). Fields are keyed by
    32-bit hashes: 0xcb86ef8f displacement, 0xb37847ee second displacement, 0x44d96bd9 velocity,
    0x25f068d0 line direction, 0x5becae87 float (+0x634), 0x7a248ff0 bool. The processor's handler
    0x1328ec0 (vf15) stores 0x44d96bd9 -> +0x26c, 0x5becae87 -> +0x288, 0x25f068d0 -> +0x278.
- ClassInfo layout (`re/classinfo.py`): +0x00 batch update A, +0x10/+0x18/+0x20/+0x28 other phases,
  +0x60 class-name pointer, +0x78 instance size, +0x80 parent ClassInfo, +0xd0 constructor.
  `python3 re/classinfo.py -r <rva>` names any ClassInfo address (index of 6,916 classes).
- Transitions are requested by `HeroTransitionManager` (vtable 0x542ebe0, 0xbc0 bytes; one per hero,
  `HeroPointerCache+0xb8`; its `+0x658` = HeroPointerCache). Each `Transition*` virtual checks its
  conditions, fills a TransitionData and calls `tm+0x50` vtable +0x50 `RequestState(ClassInfo*,
  TransitionData*)`. `tm+0x50` is the hero's `SyncStateMachine` (the same object as driver `+0x48`), so
  the call is 0x3676d30 `SyncStateMachine::RequestState` (checks its `+0xe38`; recorded as
  `SSM_RequestState`). It was earlier taken to be HeroLocal 0xf00f60; a dev session with 11 swing entries
  recorded 0 calls of 0xf00f60. The request is deferred: no OnEnter runs inside a Transition* call. From
  inside a driver the call is `0x119fac0 HeroStateBaseLocal::RequestTransition(this, ClassInfo*, data)`.

## Per-frame order inside the swing driver

| Phase | Batch | Instance function |
|---|---|---|
| ClassInfo +0x00 | 0x13310f0 | 0x133b2b0 UpdateMotion(this, dt) |
| ClassInfo +0x18 | 0x1331160 | 0x133bf70 Update(this, dt) |
| vf12 | (called by the state machine) | 0x1330070 CheckTransitions(this) -> bool |

UpdateMotion 0x133b2b0: world attach points from the local points and the attach-object transform
(+0x490), `0x14684c0(this+0x140, dt)` SwingCollider, `0x1333910(this, dt)`, `0x1334640 Physics(this,
&disp, dt)` (4 sub-steps), `0x1334140(this, &disp2, dt, &flag)`, a blend with +0x5f8, 0x133b020,
0x133a500, send HeroStateSwingAction, 0x133c7e0. Physics details: `docs/re/swing-physics.md`.

## Entering the swing

### TransitionSwing — HeroTransitionManager slot 119 (+0x3b8), 0x1119d70 (high)

`bool TransitionSwing(HeroTransitionManager* this, SwingParams* p /*may be null*/)`

1. Gate: return 0 (and clear the hold timer +0xb98) if `this+0x7c0 < 0`, or
   `cache->(+0x128)->(+0x68) != 0`, or `this+0x803 & 1`.
2. `hunter = cache+0x280` (SwingPointHunter). `ok = 0xf47550(hunter, &point, &normal, &x, &handle)`
   reads the current selected attach point (the +0xfbcc record produced by SelectBest). If ok, store
   the frame counter (0xc10e708) in +0xb78.
3. Swing input: the trigger with hash 0xcd07a28 is read through `0x29e1050`/`0x29de7d0` on the input
   object at `(this+0x48)->+0x50`; pressed means value > 0.12. With the assist option 0x59 (global
   settings object 0x14b6c9270), bit 5 of +0x802 is used instead.
4. While pressed, `holdTime(+0xb98) += (float)clock[0xc10e700]`; the transition is attempted when
   `holdTime >= 0.05` s or `p->+0x34` forces it. Released resets it to 0.
5. Height gate: `|MoverStandard(cache+0xf8)+0x440| >= minHeight`, minHeight 0.5, or with `p->+0x32`
   and `0xf30f70(tracker)`: `8 - clamp(setting 0x5b, 0.1, 0.5) * 4`. Below: return 0.
6. No valid point: if trigger analog < 0.15 and more than 0.5 s since the last one, fire the
   "no swing point" event 0xb08864a1; set +0xb58 = max(+0xb58, 2.0), +0xba0 = time + 0.35,
   +0xb9c = 1; return 0.
7. Rising gate: v = `p->+0x24` if `p->+0x30` else `this+0x7a8` (velocity). If horizontal speed > 0.5 and
   `this+0x7d4 > 0.1`: `a = AngleBetween(flat(v), this+0x778)` in degrees, `t = 0x424bc0(a, 20, 60)`
   (a clamp/ramp), `limit = 40 - 30*t` (or `4 - 14*ramp` when `0x1138d30(this)`); if `v.y > limit`
   return 0.
8. Build HeroStateSwing TransitionData: `0x13296d0(data)`, `0x132c1a0(data, handle, point, normal)`,
   copy `p` fields; flags |= 0x20/0x40/0x80/0x400/0x2 from p bytes +0x31/+0x32/+0x33/+0x35/+0x30;
   |= 0x200 with a velocity override `v * this+0x79c..0x7a4` when `p->+0x32` and hunter+0xfbc9;
   |= 0x100 when `0xf310d0(tracker, 0)`. Three bytes from HeroTraversalTracker 0xf2fcd0/0xf2fcb0/0xf2fcc0.
   Recorded on the 18-session test set and dev sessions: flags 0, 0x20, 0x80, 0x240 (dive with the perk).
   Never recorded: 2 and 0x100. Flag 2 needs `p+0x30` from a source block, i.e. the air driver's cached
   request +0x2b4 tied to an entity the hero left (`+0x2dc` id, slower than `+0x2d8`), or the global copy
   0xb247110 that HeroStateAirTrick2Local vf29 0x12c4040 -> 0x12efcd0 writes from it; 0x100 needs
   Tracker_AimAssistActive (tracker +0x770 & 0x18 or +0x314/+0x318 > 1e-4). Neither occurs on a free
   fall seeded without an entity.
9. `SyncStateMachine->RequestState(ClassInfo HeroStateSwing 0xb24b740, data)`. On success
   `0xf4a070(hunter)` (commit to history) and `+0xb58 = 0.001f` (0x3a83126f).

Exact details from the port (`port/state/swing_start.cpp`, verified against the disassembly and the
recording):

- Pressed is `trigger > 0.12` (ordered, `seta`). With assist setting 0x59 the pressed bit is tm+0x802
  bit 5; then `p->+0x20 >= 0` and `(float)(now - tm+0xa0) > p->+0x20` cancel the press (a max age of the
  press relative to the state start), and the force flag is `p->+0x34`.
- The analog value for the "no swing point" event is `0x29de5d0` (a second input read); the event fires
  when it is `< 0.15` (or unordered) and `now - tm+0xb20 > 0.5`. The binary then stores
  `now - tm+0xb20` (not `now`) into +0xb20.
- Dive minimum height: `8 - ramp(GetGameSetting(0x5b), 0.1, 0.5) * 4`.
- Rising gate runs when horizontal speed > 0.5 and `!(0.1 >= tm+0x7d4)`; the assist limit is
  `4 - ramp(|mover+0x440|, 0.5, 8) * 14`.
- Swing data (constructor 0x13296d0): +0x2c..+0x63 = 0, +0x64 = 0.2, +0x7c dword 0xff0000;
  `p` words are copied to +0x44.. in the order 2,3,0,1,4,5,6,7; the direction at +0x6c; flags word +0x7c;
  tracker bytes +0x7e/+0x7f/+0x80.

### Scripted starts — 0x113f010, 0x113f490 (medium)

`bool (HeroTransitionManager* this, Mat4* xf)`: run the synchronous hunt `0xf4a1f0(hunter)`, take the
result via 0xf47550; if none, use the point `(xf.row1 + xf.row2) * 30 + xf.row3` with the transform
itself as normal source. Orients the hero (0x311d2f0 / 0x311dad0 build a basis; MoverStandard
0x3513310 teleports), then requests HeroStateSwing with a TransitionData holding 2.5 (0x40200000) and
id 0x17, commits the hunter, and sets +0xb58 = 0.001. Used for cinematic and scripted swings.

### Other referrers of the HeroStateSwing ClassInfo

`python3 re/xref.py refs b24b740` lists 22 functions (AI bots, missions, perks, 0x11414b0 which also
references HeroStateSwingLocal, 0x113e080 ValidateWallRunPositionForSwing). Not needed for the
player swing.

## Leaving the swing: CheckTransitions 0x1330070 (high for structure, medium for meaning)

Local state: `tm = this+0x110` (HeroTransitionManager), `cache = this+0x128`.

Release inputs computed first:

- `released` = the swing trigger (hash 0xcd07a28 on `cache->HeroLocal(+0xa0)->+0x50`) reads < 0.09, and
  `+0x718 == 0`. If `0x1138d30(tm)` (an override is active), `released = !0x1138d20(tm) && !+0x718`.
- `forced` = `+0x620 != 0` or the attach object's handle `+0x48c` no longer resolves.
- `lineBroken` = `0x1468470(SwingCollider this+0x140)` is false, or time-in-state > 0.25 and
  `+0x719`, or `+0x4f4 >= 0.1` (collider state).
- `arc = 0x1339930(this)` returns 0, 1 or 2 (1 = automatic release, 2 = release requested); see
  "AutoRelease 0x1339930" below.
- `allowRelease` is false only while the `+0x72e` hold counter is still positive (it decrements each
  call) and none of the release reasons hold; tm+0x7c0 < 0 or `+0x72d` force it true.

Then, in this order, the first transition that succeeds returns 1:

| Order | Condition | Call (tm vtable offset -> function) | Target states |
|---|---|---|---|
| 1 | swing mode `+0x6a4 != 3` and (speed(+0x598) > 8 or `+0x460 > 0.05`) | +0x5c8 -> 0x1127070 | wall run (HeroStateWallRunMove, HeroStateWallCrawlToWallRun) |
| 2 | always | +0x4a0 -> 0x1121400 | WallVaultable, HeroStateZipToPointLaunch |
| 3 | t < 0.4 or (mode `+0x698 == 0` and line angle 0x4c15d0(+0x5bc) > 15 deg): arg 1 else 0 | +0x408 -> 0x111d9d0 | HeroStateLedgeCrest, HeroStateAutoLaunchSling |
| 4 | collider wall hit 0x1466b70 and horizontal speed > 5 | +0x670 -> 0x112c7e0 | HeroStateWallGrasp |
| 5 | button 0x775e96e1 on HeroButtonCache and target from 0x1048510 | +0x120 -> 0x11074a0 | HeroStateAirDash / GroundDash |
| 6 | always (next five, each with arg 0/1) | +0x758 0x1130c50, +0x458 0x1120100, +0x438 0x111f540, +0x448 0x111f910, +0x3d8 0x111b2c0 | pickup, HeroStateZipToGround, (unnamed), (unnamed), HeroStateWebZip |
| 7 | t < 0.15 | +0x3e0 -> 0x111b670 | HeroStateWebZip (early re-zip) |
| 8 | MoverStandard `+0x6dc > 0.01` and vel.y < -0.1 and ground within 0.2 below | RequestTransition HeroStateJumpLandIdle (0xb250bc0) with speed +0x59c, 30.0, then HeroStateJumpLand (0xb246af0) with +-40 | landing |
| 9 | always | +0x700 -> 0x112ede0 (arg 0x7855324c) | HeroStateSwim |
| 10 | t > `+0x544` (minimum swing time) and a release reason and allowRelease | compute release: 0x1338830(this, arc==1, lineBroken, arc==2, &out+0x628, &+0x624, &x), 0x1338120 -> id; if mode `+0x6a4` in {2,3}: fixed release (0xaa782917, +0x62c = -0.1); then +0x3c0 -> 0x111a4b0 | **HeroStateSwingJump** (release) |
| 11 | always | 0x1338830 again, +0x258 0x110c510, +0x270 0x110dd50, +0x260 0x110c8a0 | chase zip, web yank, web line fire, wingsuit, perch |
| 12 | argument 0x14 if t < 0.15 and +0x72b else 0x10 | +0x468 -> 0x1120960 | HeroStateWingsuitGlide |
| 13 | always | +0x3c8 -> 0x111a870 `TransitionSwingCorner` (string-confirmed) | HeroStateSwingCorner |
| 14 | always | +0x1c0 0x110aa60, +0x1f8 0x110af30 | (unnamed) |
| 15 | point-launch id 0xd865fadc if `0x119f3f0(this)+0x210` < 35, 0x6b0e4660 if 35..100 | +0x400 -> 0x111cb10 | HeroStateZipToPointLaunch, CustomPointLaunch, LedgePath |
| 16 | always | +0x450 0x111fcb0, +0x490 0x11210b0 | web/wingsuit tunnel, drag |
| 17 | always | +0xe0 -> 0x1105420 (jump with -1.0) | HeroStateJump, JumpOffTarget, AirDodge |

If the wingsuit call (12) failed, the release blend fields are set before returning:
`+0x60c = 0.6, +0x610 = 0.5`, or `+0x60c = +0x610 = 0.8` when time-in-state < 0.75 (these go to the
release). Steps 5 and 6 are one short-circuit condition; when any call in it returns true the
function skips to its final `return 1`. It returns 0 only when the jump check (17) fails. The table
order is exact; the target-state names are the ClassInfos each function references
(`python3 re/vtslots.py 'HeroTransitionManager$' <offsets>`), so they are medium confidence.

### Inputs of CheckTransitions found while porting (`port/state/swing_exit.cpp`)

- Per frame the state machine runs CheckTransitions before Update (ClassInfo +0x18 phase).
- The swing trigger read through 0x29de7d0 equals `pad.rt / 255` on all 1421 calls of dev session
  `dev/port-state-dev1`; the test takes it from the pad record, so 0x29de7d0 (hot) is not hooked.
- HeroStateSwing processor: `0x119f3f0(drv) = 0x3674340([drv+0x48])`. Its bytes +0x2e1/+0x2e2 and float
  +0x210 (step 15) are read from the processor found through the actor's component hash table
  0x29bd860: table `[actor+0x80]`, 1024 slots of {ClassInfo*, component*}, index
  `(ClassInfo >> 4) & 1023`, linear probing. HeroStateSwing lands in slot byte offset 0x3740.
- `0x1468470(drv+0x140)` runs the collider update 0x14678c0 with the frame dt, so collider bytes
  drv+0x1a0..0x1a3 and +0x1c8..+0x1d7 change inside CheckTransitions; the test applies the recorded
  collider post-state. `0x1339930` (AutoRelease) is ported and runs inside the CheckTransitions port.

### AutoRelease 0x1339930 (ported: port/state/swing_autorelease.cpp)

`p` = SwingAutoBreakParams at `[drv+0x3b8]` (tracker +0x548; config.md names the fields).

1. `pivot` = attach matrix +0x490 applied to localA +0x504, x = `(c*R2.x + a*R0.x) + (b*R1.x + T.x)`.
   `Swing_ArcAngles(pivot, +0x404, +0x5bc, keepSign 0)` gives `tilt` and `arc` (port-swing, arc.h).
2. `d = +0x404 - pivot`; `lineAngle = Atan2(Norm(d).y, LenXZ_MaxZX(Norm(d))) * -57.295776` (degrees,
   positive when the hero is above the pivot); `len = Len(d)`.
3. `t` = `clamp((len - LineLengthMin) / (LineLengthMax - LineLengthMin), 0, 1)` when the span exceeds
   1e-4; else 0 below LineLengthMin, 1 above, 0.5 at it. `breakAngle = lerp(BreakAngleMin, BreakAngleMax, t)`.
4. `+0x3d0 apexCap = 1e30`. `result = Len(+0x598) > ToJumpSpeed ? 1 : 2` (2 also when unordered).
5. Volume test: if `+0x3c8` (volume object) is set, mode `+0x698 == 1` and `!(lineAngle > 60)`:
   `h = 0x1007ff0(+0x3c8)`, `apexCap = h - 2.5`, ComputeRelease(auto 1, lineBroken 0, requested 1);
   `ty = vel.y / gravity`; return `result` when `(ty*vel.y - 0.5*gravity*ty*ty) + actor y >= h - 3.5`.
6. If mode != 3 and (`+0x674 == 0` or `+0x675 != 0`): with `0x1138d30(tm)` (assist mode) `breakAngle =
   lerp(ToggleBreakMin, ToggleBreakMax, clamp(+0x468, 0, 1))`. Return `result` when
   (`!(lineAngle >= breakAngle)` and `!(0 >= +0x59c)` and mode != 0) or
   (`!(tilt > PlaneAngleMax)` and `arc >= 180 - breakAngle`).
7. Return 0.

Test-set coverage: 11401 calls, 7 return 1 and 4 return 2 (hitches, corners_turns, high_swings, swing_dive,
peter_zip_wings, web_zip, abilities_ground, swing_hang, swing_walls). Step 5 never runs (+0x3c8 is never set
in the test set) and the assist-mode angle is never used.
- The random choice uses xorshift128 0x307ec20 over the 16-byte state at 0xc149df8.
- TransitionSwingJump data (constructor 0xf3b840, 0x58 bytes): +0x08 0xeef2044b, +0x0c 0x3e,
  +0x10..+0x1c and +0x30 = 1e30 (unset), +0x20/+0x24/+0x2c/+0x34 = -1, rest 0; the swing driver sets
  +0x00 anim, +0x18 gravity, +0x1c jump gravity, +0x3d (facing mode 4). Byte +0x3f is not initialised.

## Update 0x133bf70 bookkeeping (high; port `port/state/swing_update.cpp`)

Runs after CheckTransitions each frame.

1. `+0x719 = 0x1056720([cache+0x68], 0xd69724b0, 0.05, 0, 0)`: the jump event (0xd69724b0 is also the
   event TransitionSwingJump fires) happened in the last 0.05 s.
2. World attach point A = attachM (+0x490 rows, +0x4c0 translation) * localA (+0x504); arc angle =
   Swing_ArcAngles(A, +0x404, +0x5bc) (6th output).
3. Buffered jump. If `+0x718` (pending): `+0x714 -= dt`; `+0x719 = !(+0x714 > 0 && arc < +0x710)`,
   i.e. the release becomes due when the window time runs out or the arc angle reaches the window end.
   Else if `+0x719`: for every HeroSwingConfig +0xba8 window (0x18-byte elements, count +0xbe8) with
   `lo <= arc <= hi`: `+0x710 = hi`, `+0x718 = 1`, `+0x719 = 0`, `+0x714 = time` (the last match wins).
   CheckTransitions treats `+0x718` as "released" and `+0x719` as a release reason.
4. Collider update 0x14686c0(+0x140, dt); attach transform 0x1339720 (+0x490..+0x4f3 from the attach
   object's matrix, identity for the world).
5. Platform yaw q = 0x3534300(0x35139d0(mover)); +0x678, +0x598 (velocity), +0x5a4, +0x55c, +0x5bc,
   +0x5c8, +0x5d4 are rotated by q (0x31297d0).
6. +0x51c = attachM * localB (+0x528) (different add order from step 2: `(x*m00 + z*m20) + (y*m10 + t.x)`).
7. HeroStateSwingUpdate message (velocity 0x44d96bd9, +0x634 0x5becae87) when more than 0.1 s since
   the last one (`+0x108`, -1 = never) or time in state is 0; `+0x724 = 0`.

## Release: TransitionSwingJump 0x111a4b0 (high)

`bool (tm, Vec3* vel, SwingJumpData* d, uint8 type /*0xff -> 0x11*/, uint32 flags)`; port
`port/state/swing_jump.cpp`. Builds the HeroStateSwingJump TransitionData (0x1387960 on the jump base
0x12dec80, 0xa4 bytes) and requests ClassInfo 0xb2544a0:

- dir = normalised horizontal velocity (max-component prescale); `tm+0x700` (facing) when every
  component is <= 0.01. `0x12ded50` removes the component along the mover normal `mover+0x60c` and
  normalises (unless ~0) into +0x34.
- +0x2c anim (`d.anim`, or 0x2d8ca290 when 0), +0x30 0x25270fc4, +0x58 vel.y, +0x5c horizontal speed,
  +0x60/+0x64 `d` gravity/jump gravity, +0x74 `tm+0x7d4`, +0x7c/+0x80/+0x84 `d` +0x20/+0x2c/+0x30.
- +0x78 blend: `d+0x24` if >= 0, else for types 0x12/0x3b 0.1 (tm+0x7ff bit 2) or 0.25, else 0.
- +0x91 type (0x12df2d0: type 0x2a becomes 3 with flag 0x100).
- +0x94 flags: 0x200 (flags bit 13), 0x400 (`d+0x3c`), 0x800 (`d+0x3d`), 0x10 (bit 9), 0x1 (bit 3).
  +0x97 = 0xf2fcd0(tracker). +0xa0 bits from tm+0x7d0: bit 19 -> 1, bit 13 -> 2, bit 12 -> 4.
- On success: event 0x1056b90(0xd69724b0) unless `[tm+0x50]+0xe38`, and `tm+0xb48 = 0`.

## State graph around the swing

States are the processor ClassInfos. Triggers are the conditions above.

```
Idle/Run --kJump (TransitionGroundJump 0x110f620)--> Jump
Idle/Run --ground lost (TransitionFall 0x1103dc0)--> Fall
Jump/Fall/SwingJump --CheckTransitions 0x12e8950 ... last step +0x3b8 TransitionSwing--> Swing
    (trigger held >= 0.05 s, height >= 0.5 above ground, a valid attach point, rising gate)
Swing --CheckTransitions 0x1330070 step 10: release (trigger released / line broken / auto release),
        t > +0x544--> SwingJump (TransitionSwingJump, type 0x11)
Swing --step 8: moving down onto ground within 0.2--> JumpLandIdle / JumpLand
Swing --steps 1-7, 9, 11-17--> WallRun, LedgeCrest, WallGrasp, AirDash, WebZip, Swim, ChaseZip,
        WingsuitGlide, SwingCorner, PointLaunch, Jump
SwingJump (a HeroStateJump child, shares CheckTransitions 0x12e8950) --TransitionSwing--> Swing (reswing)
SwingJump/Fall --landing (Fall vf28 0x12d3d70)--> RollLand / JumpLand / JumpLandIdle
```

## Ground -> swing entry (for the GTA mode switch)

No ground state calls TransitionSwing (`docs/re/abilities/ground-entry.md`, `re/statedump.py slotcallers
3b8`). From the ground MSM2 always goes through an airborne state: Idle/Run leave the ground by jump
(TransitionGroundJump 0x110f620 -> HeroStateJump) or by losing the ground (TransitionFall 0x1103dc0 ->
HeroStateFall). The shared air CheckTransitions 0x12e8950 calls TransitionSwing as its last step (skipped
when driver +0x36d), with `p` copied from driver +0x2b4 or the default block 0x14b247110 and
`p+0x32 = (jump type == 0xc)`. Exact construction (0x12e93bd..0x12e94df, the step right after
TransitionSlipstream +0x488):

1. `0x1134ee0(p)`: all 0x38 bytes zero except `p+0x20 = -1` (no press age limit).
2. Source block: the driver's cached request `drv+0x2b4` when `drv+0x2e1 && drv+0x2e0`, the entity
   `r14` (looked up in registry 0xba9da60 at CheckTransitions entry) is non-null, `r14[0]` equals
   `drv+0x2dc` and `r14+0x400 * r14+0x3f4 < drv+0x2d8`. Otherwise the global block 0xb247110 while
   `now <= double 0xb247138`, else none (words and bytes zero).
3. Copy: `p+0x00/+0x04 = src+0x08/+0x0c`, `p+0x08/+0x0c = src+0x00/+0x04`, `p+0x10..+0x1c = src+0x10..`,
   `p+0x31/+0x33/+0x35 = src+0x20/+0x21/+0x22`.
4. `p+0x32 = (drv+0x354 == 0xc)`; `p+0x34 = drv+0x375 || (src is the global block)`, so a live global
   block starts the swing without the 0.05 s hold.
5. Driver virtual +0xf8(drv, p) may adjust p; then TransitionSwing(tm, p) unless `drv+0x36d`.

TransitionSwing then also requires `|mover+0x440| >= 0.5` (8 - 4 *
ramp for dives). The GTA mode switch must copy this: enter swing only from an airborne state, with the
trigger held for 0.05 s and the TransitionSwing gates above.

### Free fall into swing, as recorded (test set `fall_rt100/130/170`)

The three pads step off the same ledge (HeroStateFall at script frame ~84) and press RT at script frame
100, 130 or 170 while falling. Every call on the way is covered by the state tests at 0 mismatches
(state_transition_fall, state_fall_enter, state_air_exit, state_swing_start, state_swing_enter,
state_init_vel, state_swing_proc, state_air_motion, state_fall_update, state_fall_proc on `testset/fall_rt*`,
2026-10-01).

- `fall_rt170`: the Fall's CheckTransitions (0x12d3260 -> 0x12e8950, step 19b) calls TransitionSwing
  every frame. The first calls after the press stop after the hold gate; from the frame where the hold
  reaches 0.05 s they query the attach point (0xf47550) and the press (0x29de5d0). At script frame 178
  (8 frames after the press) the attach query hits and the request goes through (0x1138d30, tracker
  bytes, 0xf310d0, SSM_RequestState, SPH_CommitHistory): HeroStateSwing is entered straight from Fall.
- `fall_rt130` and `fall_rt100`: the same path runs, but 0xf47550 returns no attach point on every frame
  (e.g. frames 3309..3320 of `testset.new/fall_rt130`). With no hit TransitionSwing returns 0 after the
  no-hit bookkeeping (fail event when the press is short, `tm+0xb58 = max(.., 2)`, `tm+0xba0` = now +
  0.35 s, `tm+0xb9c = 1`). About 23 frames after the press the Fall's CheckTransitions enters HeroStateAirDive
  instead (step 19c, driver vf34 -> TransitionAirDive +0x3f0). Processor states by script frame (state_enter, `testset/fall_rt100` / `fall_rt130`): Fall 84/85,
  AirDive 124/153 (~23 frames after the press), Fall 154/183, WallRunMove 167/184, Jump 233/244, Swing
  262/273. `fall_rt170`: Fall 84, Swing 178; `dev/harness-fall150n` (stick neutral): Fall 81, Swing 174.

So after the Fall is seeded, the swing start depends on the TransitionSwing gates above and on the
attach-point query, which reads the scene around the hero. The handover also depends on driver `+0x36d`:
the Jump/Fall OnEnter 0x12e82d0 sets it from bits 5 and 6 of transition data `+0x94`, and while it is set
step 19b never calls TransitionSwing, so a Fall seeded with those bits waits for an RT release.

## Clock globals

| RVA | Type | Meaning | Conf |
|---|---|---|---|
| 0xc10e6e0 | double | game time (1,747 readers) | medium |
| 0xc10e6e8 | double | game frame dt (435 readers) | high |
| 0xc10e700 | double | a second frame dt used by input hold timers (254 readers) | medium |
| 0xc10e708 | int | frame counter (tested with `& 0x7f` by periodic code) | medium |

## Airborne CheckTransitions 0x12e8950

`bool HeroStateJumpLocal::CheckTransitions(driver)` (vf12), the exit check of every HeroStateJumpLocal child:
HeroStateJumpLocal (vtable 0x5446e00, 0x3a0 bytes), HeroStateFallLocal (0x5454e08, 0x3c0; its vf12
0x12d3260 first returns 1 if `0x113af90(tm)` requests ClassInfo 0xb256be0, then tail-calls 0x12e8950),
HeroStateSwingJumpLocal (0x5462ca8, the state after a swing release), HeroStateJumpOverLedgeLocal
(0x5457808), HeroStateWallRunTopCrestLocal (0x546db90), HeroStateJumpDismountLocal (0x5455e50, 0x3a8
bytes). Port `port/state/air_exit.cpp`
(`AirCheckTransitions`, `FallCheckTransitions`), test `state_air_exit`.

Driver fields: +0x18 dt scale, +0x24c gravity, +0x25c vertical velocity (vy), +0x354 jump type,
+0x36c no wall run, +0x36d swing held since before the state, +0x375 swing auto start, +0x377 landed.
Driver virtuals shared by all six classes are stubs: +0xc8 (vf25) false, +0xf8 (vf31) no-op, +0x130
(vf38) 4, +0x200/+0x210/+0x218/+0x220 true. Fall overrides +0xe0 (landing 0x12d3d70), +0x100, +0x110,
+0x128. JumpDismount overrides +0x130 (0x12e0470: 12) and +0x200 (vf64 0x12e03e0: true when
`0x10b7f30([cache+0x178])`, else time in state > 0.35 and processor vf28 > 0.1).

HeroStateJumpDismount (the drop off a ledge, TransitionJumpDownFromLedge's FallData of 0xa4 bytes: +0x9c drop
height, +0xa0 travel). Driver HeroStateJumpDismountLocal (vtable 0x5455e50, 0x3a8 bytes): OnEnter 0x12e02e0 is the
JumpLocal OnEnter, ability locks 0x1f and 0x1c (set 2, HeroAbilityLock [drv+0x128]+0x60 vf10, not null-checked), +0x3a4 = 1, +0x3a0 =
0.25 and TM +0x9c = g 0x99e7aac (0x113a470); OnExit 0x12e0360 releases them (vf11) when +0x3a4 is set. Processor
(vtable 0x5455ca8, 0x498 bytes): activation vf10 0x12dff20 is HeroStateJump's plus +0x475 bit 0; OnEnter 0x12dff40
sets graph variables 0x76830dab = travel and 0xf6e5e8c1 = -height, runs HeroStateJump OnEnter, then, with the
actor's entity (0x28b6720), the clip rate min(max(+0x400 x +0x3f4 + t x +0x404 - +0x400, 0) / t, 1) for the frame
value t (1 when t < 0.01) and 0xfbad30([cache+0x1f0]); OnExit 0x12e0070 is HeroStateJump's and 0xfbad50. vf22 1.0,
vf24 0.1. Port `port/state/jump_dismount.cpp`, exe oracle `state_jump_dismount_oracle`.

HeroStateParkourPivotToDismountJump (processor vtable 0x5457f70, 0x118 bytes; driver 0x5458040, 0x198 bytes), the
turn before a ledge drop (PivotDismountRequest, state_jump_down.h). Processor OnEnter 0x12f63a0: State OnEnter,
+0x100 dir, +0x10c pivot, +0x110 anim; mover +0x154 |= 1 and +0x77c |= 0xa0 (root motion; not null-checked);
graph variable 0x995ee29c = pivot; AnimGraph_Request(anim, -1); +0x114 = the clip has an entity; clip rate as
JumpDismount's (1 without the graph state entity); HeroState_SetProcFlags(1); 0xfbadc0([cache+0x1f0]). OnExit
0x12f6520 clears the mover bits and calls 0xfbad50. The processor batch 0x12f65c0 (one processor: 0x12f66e0) sets the
layer 0 rate to 1 for each processor with +0x25 bit 0 set and bit 1 clear, every frame after the graph advance, so a
rate 0 from OnEnter (the previous clip mid-play) holds the clip only on the entry frame. Driver OnEnter 0x12f6730: +0x140 the actor transform, +0x180 dir,
+0x18c -1, +0x190 dist, +0x194 run, +0x195 mount, motion classes HeroSimpleMotionUpdate/Action, [cache+0x108] +0x80 =
1 and +0x84 = 2, [cache+0xd8] +0x744 |= 0x45, 0x10a3140([cache+0x240]). CheckTransitions 0x12f6830: TM vf47 leaves;
once the clip is done (not playing, or time >= +0x18c) TM vf223(0x85a6f299) or vf224 leave, else
TransitionJumpDownFromLedge (vf100) with the stored dir, dist, mount, run and `force` set. The driver batch
0x12f69a0 (ClassInfo +0x00) runs 0x12f6b30 per driver (its dt unused): +0x18c = the time of clip event 0x3bff28c9
(0x3256ed0; 1e30 when negative) while +0x18c < 0; the start translation += the mover platform delta (0x35136a0), +0x17c
= 1; disp = the graph root position ([cache+0x50] +0x5c4) through the start transform minus the actor position;
facing request 0x28c8f30 {dir, 100000, 0, 1e30, 0, 1, 1}; message +0xf8 ('HeroSimpleMotionAction') with 0xcb86ef8f
disp, 0xb37847ee facing, 0x7a248ff0 the request's result. Port `port/state/pivot_dismount.cpp`, exe oracle
`state_pivot_dismount_oracle`.

Prologue (every call): stick direction `0x144e060(&dir, actor, &mag, 0, 1, 0.02, g 0x99c1824)`, replaced
by the actor forward (transform row 2) when `mag < 0.0001`; `0xf31670(actor, &dir, &mag, 0, 0.7, 0, 0)`;
processor `0x119f3f0`; entity `E = 0x28b6720(registry 0xba9da60, 0x28d2480([cache+0x50]+0x70, 0))` (may be
null) and `eSpeed = E ? E+0x400 * E+0x3f4 : 0`; `tm+0xb68 = frame value 0xc10e708` (0x113df90).
Derived flags: `dive = type in {0xb, 0xc}`; `falling = vy < 0 or E+4 bit 2 or dive or gravity == 0 (or
NaN)`; `settled = time in state > 0xf3c5c0(cache, type)` (0.2, or config +0x1098 for type 0x3d);
`nearApex = falling or (+0x365 and mover+0x461 and 2.2 (g 0x99e7a94) > mover+0x448) or 0.2 (g 0x99e8150) >
vy / gravity`; `anim = 0x34d2e50(drv+0x344)` when `!nearApex or dive`, else 0.

Swing-held update (before the table): if +0x36d and time in state > driver dt * 1.2, +0x36d = the swing
trigger read (`|analog 0xcd07a28| > |g 0x9f0c740|` via 0x29df9b0 on `[drv+0x130]+0x50`; tm+0x802 bit 5 in
assist mode); it is also cleared when still set, vy < -0.1, +0x36f == 0, processor vf28 0x12dce10 (+0x3a8 >
0 ? min(+0x3a8, +0x3a4) : +0x3a4) > 0.66 and hero y - processor +0x358 > 8.

In this order, the first call that returns true makes the function return 1:

| # | Condition | Call (tm vtable offset -> function, arguments) | Target states |
|---|---|---|---|
| 1 | always | +0x758 0x1130c50 (1) | pickup |
| 2 | drv+0x284 >= 0.0001 | none: return 0 | |
| 3 | drv+0x274 >= 0: this replaces 4..27 | +0x68 TransitionIdle (1, 0, 0, 0, -1, 0, 1.0, 0, 0, 0, 0, 0.0, 0), result returned; return 0 without `[cache+0x50]` or when its +0xa0 bit 0 is set, +0xa8 bit 0 clear and `0x28cc750(obj, 0) < +0x270` | idle |
| 4 | falling | driver vf35 +0x118 (0x12ea990) | |
| 5 | driver vf25 +0xc8 (false for all air drivers): skip to 22 | | |
| 6 | settled | +0x308 0x1112f90 (0, &forward, 0.785398, 1, apex) with apex = vy > -2, or vy/gravity < 0.15 when vy > 0; calls +0x300 | sprint mount / vault (free run) |
| 7 | settled | +0x4a0 0x1121400 (0, t < 0.5 and type in {0x11, 0x12, 0x3b}, 0) | WallVaultable, ZipToPointLaunch |
| 8 | settled | +0x2b0 0x1110150 TransitionLedgeGrab (vf38: 4, JumpDismount 12, anim) | LedgePath, ScaledAnimToLedge |
| 9 | type != 0x27 | +0xe0 TransitionJump (0.2, 0, 0, 0, &SwingJumpData{+0x0c = type}, 0, -1.0, -1) | Jump, JumpOffTarget, AirDodge |
| 10 | settled, or dive and vy < 0 (else skip to 20) | +0x6d0 0x112e110 (0) unless tm+0x802 bit 6 | beam, perch enter |
| 11 | | +0x1c0 0x110aa60, +0xf8 0x11064e0 (0) unless type 0xc/0x38, +0x1f8 0x110af30 | rage, parry |
| 12 | | +0x170 0x1108b50 (0.2) (calls +0x168) when driver vf64 +0x200, +0x270 0x110dd50, +0x130 0x1107910 | air melee / ground pound, web yank, power jump |
| 13 | | +0x688 0x112d0b0 (2, 0, 0), +0x140 0x1108130 (0, 0, 0), driver vf36 +0x120 (-> +0x3e0 web zip; sets +0x37a) | stationary fire / beam, JumpOffTarget, WebZip |
| 14 | | +0x490 0x11210b0 (0, 0, 0, 1, 0, 0), +0x128 0x11076e0, +0x260 0x110c8a0 (0, 1) unless type 0x27 | drag, venom dash, web line fire |
| 15 | eSpeed >= +0x2a8 | +0x468 TransitionWingsuitGlide (flags, 0, 0, +0x2b0): flags 2, 3 when +0x2ac == 1 and tm+0xae0 != 0, \|4 for type 0xc | WingsuitGlide |
| 16 | | +0x3c8 TransitionSwingCorner (0, 0) | SwingCorner |
| 17 | | +0x258 0x110c510 (&{mover vel x, vy, mover vel z}, gravity); mover vel = (pos - prev - platform) / mover dt | chase zip |
| 18 | +0x36c == 0 | +0x5c8 TransitionWallRun (~(tracker+0x76f << 6) & 0x800, 0, 0, 0.0) | WallRun |
| 19 | type <= 3 | +0x658 0x112bed0 (&mover velocity) (calls +0x500) | wall crawl enter/perch, wall grasp, ceiling hang |
| 19a | | +0x408 0x111d9d0 (0), +0x488 0x1120f70 | LedgeCrest / AutoLaunchSling, Slipstream |
| 19b | +0x36d == 0 | build `p` (below), driver vf31 +0xf8 (no-op), **+0x3b8 TransitionSwing (&p)** | **Swing (reswing)** |
| 19c | | driver vf34 +0x110 (0x12ea910 -> +0x3f0 unless +0x36d, +0x374 or tracker state 2/4; Fall: only when +0x3a8 == +0x3b6 == 0) | AirDive |
| 19d | eSpeed >= +0x2a4 and +0x376 | driver vf32 +0x100 (0) (0x12ea7a0 -> +0x808) | AirTrick2 |
| 20 | 0.0001 < tm+0xa98 (0x1135fb0) | +0x2a8 TransitionGroundJump (1, 4, &forward, 0, 0.2) | |
| 21 | | +0x98 0x1103c90 (clears tm+0xa64/+0xa68, returns 0) | |
| 22 | | driver vf33 +0x108 (0x12ea880 -> +0x668 for types > 2 except 0x33, unless +0x36a) | WallGrasp |
| 23 | +0x304 > 0.5 | +0x2a8 TransitionGroundJump (0, 4, null, 0, 0.2) | |
| 24 | +0x288 >= 0, +0x28c > 0, t >= +0x288, eSpeed >= +0x2a8 | +0x468 WingsuitGlide (flags, 0, &+0x28c, 0) | WingsuitGlide |
| 25 | driver vf26 +0xd0 (0x12e9dc0) | vf28 +0xe0 landing (Jump 0x12ea100, Fall 0x12d3d70): true -> return 1; first time also the landed event (0x2a3eea0 id 0xb47a06a, driver vf37 +0x128), the 'Fall_Distance_On_Land' stat (0x2d38870, +0x300 - hero y) and +0x377 = 1; false -> 27 | JumpLand, JumpLandIdle, RollLand |
| 26 | vf26 false, driver vf27 +0xd8 (0x12e9f30) | WingsuitGlide (flags, 0, &+0x28c, 0) when +0x288 < 0, +0x28c > 0, eSpeed >= +0x2a8; then driver vf29 +0xe8 (0x12ea620) | WingsuitGlide |
| 27 | type 0x11 or 0x2c | +0x400 TransitionPointLaunch (0x100010, 0), then return +0x448 0x111f910 (0) | PointLaunch |
| 28 | | return 0 | |

Comparisons follow the binary: "x >= a" rows are ordered (false with NaN); `!(0.0001 > +0x284)` and the
0x1135fb0 test are true with NaN.

TransitionSwing request `p` (0x38 bytes, 0x1134ee0: zero, +0x20 = -1.0; +0x36/+0x37 not written). Source:
none without an entity E; the driver block +0x2b4 when `!(E+0x400 * E+0x3f4 >= +0x2d8)`, `E+0 == +0x2dc`,
+0x2e1 and +0x2e0; otherwise the global block 0xb247110 while `game time <= double 0xb247138`; otherwise
none. Copy: p words 0..7 = src words 2, 3, 0, 1, 4, 5, 6, 7; p+0x31/+0x33/+0x35 = src+0x20/+0x21/+0x22;
p+0x32 = (type == 0xc); p+0x34 = +0x375 or the global block was used.

### Reswing (HeroStateSwingJump after a release)

A SwingJump driver (type 0x11 from TransitionSwingJump, 0x12 for the slingshot) reaches TransitionSwing
only when: TM +0x758 fails; +0x284 < 0.0001 and +0x274 < 0 (both hold in every recorded call); driver
vf35 is not taken (only tried when falling); the hero is `settled` (time in state > 0.2 s) or diving with
vy < 0; steps 6..19a all refuse (+0x308, wall vault, ledge grab, TransitionJump, beam, rage, parry, melee,
web yank, power jump, stationary fire, JumpOffTarget, web zip, drag, venom dash, web line fire,
wingsuit, swing corner, chase zip, wall run, ledge crest, slipstream); and +0x36d is clear, i.e. the
swing trigger was released at least once since the state began (it is re-read every call once time in
state > 1.2 dt). TransitionSwing itself then needs the trigger held 0.05 s (or p+0x34), height >= 0.5,
an attach point and the rising gate. Before 0.2 s in state (and not diving) the whole block 10..19d is
skipped: a SwingJump cannot reswing during its first 0.2 s. After a failed TransitionSwing, SwingJump
(type 0x11) also tries TransitionPointLaunch and 0x111f910 at the end.

## Fall driver per-frame

The per-frame code of the airborne drivers. Port `port/state/fall_update.cpp` (`JumpLocalMotion`,
`JumpLocalLoadEntityConfig`, `JumpLocalUpdate`) and `port/state/fall_frame.cpp` (`FallFrameA`,
`FallAction`, `FallDiveMomentum`), header `port/include/msm2/state_fall.h`, test `state_fall_update`.
`d` is the driver, `cache` = `d+0x128` (HeroPointerCache), `tm` = `d+0x110`, `actor` = `d+0x10`,
`trk` = `[cache+0x250]`. All six HeroStateJumpLocal children share vf39 +0x138 (0x12eac20), vf41 +0x148
(0x12eb300), vf42 +0x150 (0x12ec610); +0x168 is 0x12ed170 except Fall (0x12d3750, dive input).

Batches. HeroStateFallLocal batch A 0x12d4640 and batch B 0x12d48a0 take `(list, n, dt)` and run an
instance when `!(d+0x25 & 2) && (d+0x25 & 1)`, with `dtd = dt * d+0x18`. Batch B's body is
`HeroStateJumpLocal_Update(d, dtd)`.

Batch A body, in order:
1. `HeroStateJumpLocal_Motion(d, dtd)`.
2. `d->vf71(dtd)` (+0x238; Fall 0x12d39a0, below).
3. `p = 0x119f3f0(d)` (processor). If `d+0x3a8` (dive entered): `p+0x4d6 = 1`.
4. If `[cache+0x50]`: entity `E` (0x28d2480 + 0x28b6720, as in CheckTransitions); if `E` and `E.id !=
   d+0x35c`: `d+0x360 = 0` (vf39 reloads the entity config).
5. If `0x12d28d0(p)` (`p+0x450 != 0 && p+0x450 == p+0x4b4`) and `d+0x3b4`: `d+0x360 = 0`, `d+0x3b4 = 0`.
6. `0x12d50a0(d, dtd)` (below).
7. If `!(0.0001 > d+0x3a0) && !d+0x3b9`: camera pitch limits `0x10616d0([cache+0x108], &blk, 1)` with the
   0x38-byte block from 0x105b370 (8 x 1e30, 4 x -1.0, 0, 0xffffffff) then `+0x08 = -35, +0x0c = -30,
   +0x18..+0x24 = {-35, -30, 0.1, 1.5}`; `d+0x3b9 = 1`.
8. `v = p->vf(+0xe0)` (0x12dce10). If `d+0x3a8`, or `TimeInState(d) > 1.0 && v > 1.0` (TimeInState is only
   called without the dive): if `!d+0x3b5`, `[cache+0x108]+0x1261 = 1` (HeroCameraManager).

Fall vf71 0x12d39a0 (fall action): `mode = 0xf2fcd0(trk)`; `ok = mode in {2, 4, 5}`. Return if
`[cache+0x60]->vf14(0x50)` (HeroAbilityLock 0x33cf2b0, always called) or `!ok` or processor `+0x4d9`. If
`[cache+0x168]+0x1d30` (HeroDodgeManager count): `0x1089220(mgr)`, return. Return unless
`0x1056720([cache+0x68], 0x5f911068, 0.2, 0, 0)`; then `0x1056b90(bc, 0x5f911068, 0.0, 0)`.
`x = 0x348aad0([[cache+0xa0]+0x50], 0x4453c00, 0.1)`, `y = ... 0x73420c96 ...`. Camera basis
`[cache+0x108]->vf15` (0x1058fd0, packed 3x3) is read twice: `a = Norm(r0.x, 0, r0.z)`, `b = Norm(r1.x, 0,
r1.z)` (0x38a3d0). `dir = |x| >= 0.2 ? x*a + y*b (per component, x*a first) : 0`.
`0x1088d40(dodgeMgr, 9, 0, &dir, 1)`; message 'HeroStateFallAction' with field 0xdb8be1ed = dir (12 bytes)
sent by `0x3678bf0(d, &msg)`.

0x12d50a0 (dive momentum), `dt`:
1. `cfg = GetHeroSwingConfig([cache+0x80])`; `dive = d+0x3a8`; `mode = 0xf2fcd0(trk)`.
2. Dive: `d+0x3a0 = dt + d+0x3a0`, `d+0x3a4 = dt + d+0x3a4`, `t = d+0x3a0`. Otherwise `d+0x3a0 = 0`;
   `d+0x3a4 = mode in {2, 4} ? dt + d+0x3a4 : 0`; `t` = air time 0xb24710c (0x12effa0).
3. Curve `c` = `cfg+0xf68` when diving, else `cfg+0xf40`: `timeLo +0, timeHi +4, speedLo +8, speedHi +0xc,
   a0 +0x10, a1 +0x14, b0 +0x18, b1 +0x1c`.
4. `W(x, lo, hi)`: if `|hi - lo| > 0.0001`: `min(max((x - lo)/(hi - lo), 0), 1)`; else `!(x >= lo) ? 0 :
   (lo < x ? 1 : 0.5)`. `ws = vy > 0 ? 0 : W(|vy|, speedLo, speedHi)`; `wt = W(t, timeLo, timeHi)`.
5. `b = (b1 - b0)*ws + b0`; `a = (((a1 - a0)*ws + a0)*wt)*dt`; `0xf2d8d0(trk, a, b, 1.0)`.
6. `tc = GetHeroTraversalConfig([cache+0x80])`. If `!(tc+0x1f78 >= d+0x3a0)`: if `tc+0x1f7c > 0.0001` and
   `[cache+0x188]`: `0x10f1ed0(mgr, tc+0x1f7c*dt, 10, "Dive")`; if `[cache+0x180]`:
   `0x10ece70(mgr, -(dt*tc+0x1f80), 10, "Dive")`.

HeroStateJumpLocal_Motion 0x12f0380, `dt`:
1. `p = 0x119f3f0(d)`; `d+0x361 = !d+0x362 && !(0x3673d20(d, 0) >= p+0x3cc)` (time in phase).
2. vf39 (below).
3. Air time `g 0xb24710c = dt + g`; `d+0x284 = d+0x284 - dt`; `vf41(dt)`.
4. Component 0xb1f2ed0 (0x29bd860 on actor+0x80, or 0x29bea20 on actor+0x58): `0xf26ad0(comp)` if
   `gravity(+0x24c) > 0 && !((dt*3.0)*gravity + vy >= 0)`, else `0xf26a90(comp)`.
5. `lift = mover+0x70 - mover+0x78` (`[cache+0xf8]`, after vf41); `y = ([actor]+0x30).y` (0x29ba760).
   Joints `A = 0x2b15fe0(X, &m, 0x6c8e2082) * X`, `B = ... 0x96811de1 ...` (0x31151c0; `X` = `[actor]`,
   null when `X+0x5f`). `low = min(A.r3.y - y, B.r3.y - y)`. `v = 0`; if `low > lift`: `v.y =
   min(low - lift, 0.33) * min(max((mover+0x448 - 2.2)*1.25, 0), 1)` (1.25 is 0x3fa00001).
   `0x350d190([cache+0xf0], &v, 1, 2.0, 1, 0)`.
6. `d->vf(+0x168)(dt)`. If `trk`: `d+0x291 = 0xf310d0(trk, 0)`.
7. `early = !(TimeInState(d) >= 0.2)`, `keep = tm+0x7c4 & 1`. If `tm+0x7c0` bit 28: return if
   `0xf308e0(trk) > 0.2`, or no entity `E`, or `!(r >= 0)` with `r = 0x3257000(actor, E, 0xc9305508)`, or
   `max(r - E+0x400*E+0x3f4, 0) / max(E+0x404, 0.001) >= 0.2`. Otherwise return if `!early`.
8. `tm+0xa3c = frame value 0xc10e708` and, if `!keep`, `tm+0xa28 = frame value`; both skipped while
   `[tm+0x50]+0xe38` (0x1139b90, 0x1139bb0).

vf39 0x12eac20 (entity config, once per entity): return if `d+0x360` or no `[cache+0x50]`. `E` = entity,
`fl = 0x28cb8c0([cache+0x50], 0)` (called before the null check); return if no `E`. `d+0x360 = 1`,
`d+0x35c = E.id`. `ctx = 0x3256630(&ctx, actor, E, 0.0, 1e30)`; `0x3256e90(&ctx, hash)` in order:
0x4ca735f3 -> +0x268 (`ok = v >= 0`; else `E+0x400 * 0.5`), 0x3bff28c9 -> +0x270, 0xa47f1d9e -> +0x294,
0xbdcdbce5 -> +0x298, 0x71677b99 -> +0x29c (`v >= 0 ? min(v, +0x298) : +0x298`), 0xae16face -> +0x2a0,
0x85074850 -> +0x278, 0x9bae7439 -> +0x2d8, 0xbbdfd32d -> +0x274, 0x6d366ecc -> +0x2a4. Then `+0x2d8 = 0 >
+0x2d8 && !fl && ok ? +0x268 * 0.9 : 1e30`. Zero +0x2b4..+0x2d6, +0x2dc, +0x2e0. `r = 0x3256da0(&ctx,
0xf1342eac)`: if `r`, a HeroReswingEvent is loaded from it and `+0x2b4 + 4i = ev+0x144 + 0x10i` (i < 8),
`+0x2d4..+0x2d6 = ev+0x1b8..+0x1ba`, `+0x2e0 = 0.05 > r+8`. `+0x2dc = E.id`. `w = 0x3256dd0(actor, E,
0x793a8e68)`: `+0x2a8 = w+8`, `+0x2ac = ev+0x138`, `+0x2b0 = ev+0x14c` (JumpToWingsuitEvent), else
`+0x2a8 = -1`, `+0x2ac = +0x2b0 = 0`.

HeroStateJumpLocal_Update 0x12f08d0, `dt`:
1. `vf42(dt)`. `q = 0x3534300(0x35139d0(mover))`; `Rotate(v, q)` (0x31297d0) for +0x144, +0x174, +0x150,
   +0x15c, +0x180, +0x18c, +0x198, +0x1a4, +0x1b0 in that order; `+0x168` and `+0x1c0 =
   0x3533c10(platform, &out, &p)`.
2. Send the update message when `0x3678de0(d) > 0.1` (`d+0x108 == -1 ? 1e6 : (float)(now - d+0x108)`), or
   when TimeInState is 0 or NaN.
3. Message ([d+0xf0] type; header 0x3536d00, 0x3678d40), transform rows 2 and 3 of `[actor]` (0xa019980
   when null): 0x5bf7469f = +0x24c; 0x3797ecbe = +0x258; 0x0c627092 = `vy > 0.0001 && g > 0.0001 ?
   ((vy/g)*vy)*0.5 + r3.y : r3.y`; 0x3cb31d7d = `WrapPi(Atan2(r2.x, r2.z) + aim+0x17c)`; 0x3ecc7218 =
   `WrapPi(aim+0x180 - Atan2(r2.y, h))` with `m = max(|x|, |z|)`, `h = 0 < m ? sqrt((z*s)^2 + (x*s)^2)*m :
   0`, `s = 1/m`, products `x*s` in that operand order; 0x71e819a6 = +0x390 (4 bytes); 0xf3a88cc7 = +0x394
   (1 byte). `aim` = `[cache+0x118]` (AimAngleGeneratorLocal, vf11 +0x17c then vf10 +0x180). Sent by
   `0x3678e20(d, &msg)`.

Landing vf28 (+0xe0, 0x12d3d70) is not called on this path; the batch's `+0xe0` call is the processor's
vf28 0x12dce10.

## Host seeding of a Fall entry

Port: `port/state/fall_enter.cpp` (`TransitionFall` 0x1103dc0, `JumpOnEnter` 0x12e82d0, `FallOnEnter`
0x12d2db0), tests `state_transition_fall` and `state_fall_enter`. Reference: MSM2's own ground-loss falls in
`dev/port-state-fproc1`. Frames 3176 and 4174 are HeroStateRunLocal vf27 0x1304320 running off an edge
(return 0x1304454). Frames 2903 and 6816 are HeroStateJumpLandLocal vf12 0x12e61d0 losing the ground during
a landing (return 0x12e64a9). `dev/port-state-fent1` (same pad) repeats them: Run at frames 3210 and 4216,
JumpLand at 2938, with the same values in every field except the velocity-derived ones. In every case
TransitionFall is not forced, the HeroStateFall request is applied and Fall OnEnter runs in the same frame.
The values quoted are from fproc1 frame 3176 unless stated.

### How MSM2 enters Fall from the ground

`bool TransitionFall(tm, const Vec3* vel, bool force, FallRequest* p)` (HeroTransitionManager vf22,
slot +0xb0). Callers from the ground:

| Caller | vel | force | p |
|---|---|---|---|
| Run vf27 0x1304320 (Run and 3 other classes) | horizontal mover velocity 0x1137960 (y = 0) | driver +0x348 > 0.2 | 0x1134e30 default with +0x98 bit 3 = driver +0x241 |
| JumpLand vf12 0x12e61d0 | full mover velocity | 0 | null |
| Idle vf20 0x1363bf0 | (0, 0, 0) | 0 | null |

`force` only skips the gate `-0.07 > mover+0x6dc`; it changes nothing else. At the Run walk-offs
mover+0x6dc is -0.0833 (3176) and -0.0852 (4174); the JumpLand ones are -0.0833 and -0.0840.

### What a host must write

To enter HeroStateFall at hero position P with velocity V, a host sets the inputs in the first table and
calls TransitionFall(tm, &V, 1, null). Alternatively it writes the transition data in the second table and
runs Fall OnEnter directly. Everything else is derived by the ported functions.

Inputs read by TransitionFall and the OnEnters:

| Field | Host writes | Walk-off value (fproc1 3176) | Use |
|---|---|---|---|
| actor transform row 3 (0x378800: `[actor+0]+0x30`) | yes: P | (202.64, 21.0016, -31.9694) | driver +0x300 = max(P.y, data +0x70) |
| mover velocity (mover vf16 0x350f0e0, excludePlatform = 1: (pos - prev - platform) / dt) | yes: V | (2.7376, -0.583113, 4.68596) | driver +0x388; +0x15c when data +0x92 != 0x3e |
| `vel` argument | yes: V (Run passes V with y = 0, JumpLand passes V) | (2.7376, 0, 4.68596) | split along mover +0x60c into data +0x58 and +0x5c, +0x34 |
| mover +0x60c up normal | yes: (0, 1, 0) | (0, 1, 0) at every recorded call | velocity split |
| mover +0x680 last direction | only when \|V horizontal\| <= 0.01 | (0.504415, 0, 0.863461) | data +0x34 fallback |
| mover +0x6dc ground gap | no with force = 1; else < -0.07 | -0.0833 | gate |
| `force` | yes: 1 (skips the gate) | 0 | gate only |
| `p` | null (the default request) | 0x1134e30 default, +0x98 = 2 | see the request table below |
| hero gravity 0xf2fcf0(actor) | no (engine config) | 27 | data +0x60, +0x64 |
| jump config 0xf3c610(actor, 0xb) +0x10 | no (engine config) | 8 | data +0x74 = min(hspeed / 8, 1) |
| trackers 0xf2fcd0, 0xf2fcb0, 0xf2fcc0 | no (HeroTraversalTracker state) | 3, 0, 0 | data +0x97, +0x98, flag 8; driver +0x2e1 |
| TM +0x7d4 stick magnitude (TM_UpdateInput 0x113d250) | no; read only with request +0x98 bit 5 | 1 | data +0x74 override |

Request fields (`p`, 0xa0 bytes) that change the result: +0x99 bit 0 selects the dive type 0xc (type
0xb otherwise); +0x98 bit 1 clear sets data flag 2 (driver +0x364 = 0: weapon path); +0x98 bits 3 and 4
set driver +0x36e / +0x36f and so +0x36d (swing held since before the state, which blocks the reswing
until the trigger is released); +0x64 > 1e-4 replaces the gravity; +0x68 (\|x\| >= 1e-4) replaces the
jump gravity; +0x8c (some \|component\| > 0.01) replaces the direction; +0x58 low byte -> data +0x92.
The walk-off request is the default: every one of these is zero, +0x98 = 2 and +0x58 = 0x3e.

HeroStateFall transition data (0xb0 bytes) as TransitionFall builds it at a walk-off:

| Data field | Value (fproc1 3176) | Source |
|---|---|---|
| +0x00 typeId, +0x04 size | global 0xb244f1c, 0xb0 | constructor 0x12d2720 |
| +0x34 dir | (0.504437, 0, 0.863448) | Norm(V - up * (V . up)) via 0x12ded50 |
| +0x58 vy | 0 (JumpLand 2903: -0.582973) | V . up |
| +0x5c hspeed | 5.42704 | Len of the horizontal part |
| +0x60 gravity, +0x64 jump gravity | 27, 27 | hero gravity |
| +0x74 | 0.678379 | min(hspeed / cfg +0x10, 1) |
| +0x70 minStartY | -1e30 | request +0x5c |
| +0x91 type, +0x92 | 0xb, 0x3e | request +0x99 bit 0, +0x58 |
| +0x94 flags | 0 | request +0x98 bits 1, 3, 4; tracker 0xf2fcc0 bit 3 |
| +0x97, +0x98 | 3, 0 | trackers 0xf2fcd0, 0xf2fcb0 |
| everything else | constructor defaults (+0x7c, +0x80, +0x88 = -1; +0x84 = 1e30; the rest 0) | 0x12dec80 |

### What OnEnter copies from where

Driver (0x3c0 bytes) after Fall OnEnter at a walk-off:

| Driver field | Written by OnEnter | Walk-off value | Source |
|---|---|---|---|
| +0x24c gravity | yes | 27 | data +0x60 |
| +0x250 jump gravity | yes | 27 | data +0x64 (data +0x60 when >= 10000) |
| +0x25c vy | yes | 0 (JumpLand 2903: -0.582973) | data +0x58 |
| +0x354 jump type | yes | 0xb | data +0x91 |
| +0x358 | yes | 0x3e | data +0x92 |
| +0x36d swing held | yes | 0 | data flags bit 5 or 6 (request +0x98 bit 3 or 4) |
| +0x375 swing auto start | no | 0 before and after | set only by driver vf10 0x12e7c20 (0 for Jump and Fall; AirTrick2 0x12c3b60 sets 1) |
| +0x2b4..+0x2d7 cached swing request | no | all zero before and after | vf10 zeroes it; entity config vf39 0x12eac20 fills it per frame |
| +0x2d8, +0x2dc, +0x2e0 | no | 1e30, 0, 0 | vf10; vf39 |
| +0x2e1 | yes | 0 (1 before, from vf10) | tracker 0xf2fcd0 in {4, 5} |
| +0x300 start height | yes | 21.0016 | max(P.y, data +0x70) |
| +0x144, +0x150 direction | yes | (0.504437, 0, 0.863448) | Norm(data +0x34), or actor forward when ~0 |
| +0x248, +0x308, +0x2f0, +0x2f8, +0x380 | yes | 0.678379, 5.42704 (x4) | data +0x74, +0x5c |
| +0x388 | yes | NaN (0 / 0) | max(+0x380 - \|mover velocity xz\|, 0) / data +0x78 |
| +0x15c enter velocity, +0x363 | only when data +0x92 != 0x3e and !data +0xa9 | 0, 0 | mover velocity; 1 |
| +0x3a8, +0x3a9 dive | yes | 0, 0 | type 0xc sets both to 1 |

TM fields. TransitionFall and the OnEnters do not write any of these on a walk-off:

| TM field | Walk-off value (fproc1 3176, 4174) | Writer / reader |
|---|---|---|
| +0x7a8 hero velocity | (2.7376, -0.583113, 4.68596) = mover velocity | read by the TransitionSwing rising gate; host writes V |
| +0xa0 (double) | 0 | Fall OnEnter writes 0 on a dive entry (0x1136110); host writes 0 |
| +0xb98 swing hold timer | 0 | TransitionSwing 0x1119d70 and TM vf0; host writes 0 |
| +0x7c0 | 0 | negative blocks transitions; host writes 0 |
| +0x7d4 stick magnitude | 1 | TM_UpdateInput; host writes the stick magnitude |
| +0x802 | 0 | 0x1102720 input bits (bit 5 swing held in assist mode); host writes 0 |
| +0x803 | 0 | bit 0 blocks the swing start; a dive entry clears bit 2; host writes 0 |

Derived only (a host never writes them): the whole transition data except `vel`, `force` and `p`; driver
+0x144/+0x150, +0x248, +0x250, +0x2e1, +0x2f0, +0x2f8, +0x300, +0x308, +0x380, +0x384, +0x388, +0x36d and
the rest of the 0x3c0 bytes; camera manager +0x80/+0x84 (3, 2), +0x1258/+0x1263; HeroWeaponManager +0x744
or `[cache+0xd8]` +0x878/+0x880; globals 0xb247100..0xb24710c (zeroed for type 0xb with +0x358 == 0x3e).

## Jump and Fall driver OnExit

Port `port/state/air_onexit.cpp` (`JumpDriverOnExit`, `FallDriverOnExit`, env `AirOnExitEnv` in
`msm2/state_air_onexit.h`), test `state_air_onexit`. `next` is the next state's ClassInfo (null: none).
`find(C)` = Actor_FindComponent 0x29bd860 / 0x29bea20 on the actor; `off(x)` = 0x29ba570(x, 0) (component
SetActive false).

HeroStateJumpLocal::OnExit 0x12e8050 (also the OnExit of 4 other Jump children):
1. HeroStateBaseLocal::OnExit 0x119f330 (driver +0x138 bits 0/1 clear `[cache+0xd0]+0x744` bits 0/16).
2. `[cache+0xd8]+0x870 = 0`.
3. next and not IsA(next, HeroStateJumpLocal 0xb247140): `off(find(MoveInputLock 0xb1f41a0))`.
4. +0x378: 0x1164280(find(TrickRewardManager 0xb224850)), 0x1156bc0([cache+0x1b8]) (event 0x364192c6 when
   its +0x80 == 4).
5. anim graph `[cache+0x50]+0x48 |= 2`.
6. next and not IsA(next, Jump): HeroCameraManager `[cache+0x108]+0x1302 = 1`.
7. `off(find(HeroStuckFallTracker 0xb1f2ed0))`.
8. Tracker 0xf33050(trk, 0): if +0x770 bit 1, +0x3fc = (float) game time; clear the bit.
9. 0x350c8e0([cache+0xf0] HeroMoverManager, 0.0f); `off` of handle +0x30c (0x29bd7b0).
10. +0x37b: 0x3533ce0(find(MovingSurfaceRider 0xc22cdf0), 0); +0x37b = 0 only when the component exists.
11. next: +0x37a and next == HeroStateWebZipLocal 0xb2551c0: 0x113a610(TM, 0) = TM +0xae0 = 3, +0xae4 = 0,
    return. Otherwise, next not IsA HeroStateWingsuitGlideLocal 0xb2600d0: 0x1162e40(find(HeroWingsuitManager
    0xb224720), 0).

HeroStateFallLocal::OnExit 0x12d2f60: the Jump OnExit, then
1. +0x3b9 (pitch limits sent) and next: +0x3a8 (dive): 0xf81150(find(HeroTraversalCameraShaker 0xb1f6f00),
   next == HeroStateSwingLocal) sets its +0x7c = 0. Camera manager set: CameraPitchLimits_Init block with
   +0x20 = 0.6, +0x24 = 1.9, +0x28 = 0, byte +0x33 = 1 -> 0x10616d0(cam, block, 1). +0x3b9 = 0.
2. Not HeroAbilityLock vf14 0x33cf2b0(0x50) and `[cache+0x168]+0x1d30` != 0: HeroDodgeManager_Continue.
3. +0x3b7 and MoverStandard +0x2bc block byte +0x1a3: event 0x90f87a42 (actor handle) with +0x138 = block
   +0x164 and transform BasisFromDirPos(block +0xc0, block +0xb4, actor matrix row 2).
4. +0x3a0 (dive time) > 0.0001, next and tracker: 0xf2d500(trk, t): k = clamp((t - S+0x1038) / (S+0x103c -
   S+0x1038), 0, 1) (S = HeroSwingConfig; a step 0 / 0.5 / 1 when the range is under 0.0001); trk+0x398 +=
   clamp(min(S+0x1028, k * S+0x1044) - trk+0x398, 0, 1); trk+0x39c = max(trk+0x39c, S+0x1040).
5. 0x29bd730(+0x3bc): `off` of the AirCombatMotion handle, which is zeroed.

Where the flags come from: +0x37a = 1 in vf36 0x12eab40 when its TransitionWebZip (TM vf+0x3e0) succeeds
with flag bit 15, which it passes while TM +0xae0 != 0 (a zip chained after a zip); +0x378 / +0x37b from the
transition data +0x9a in OnEnter; +0x3b7 in Fall vf28 0x12d3d70; +0x3b9 = 1 where the Fall driver sends
pitch limits (0x12d4640 via 0x10616d0; also 0x12d4e80, 0x12d4f00); +0x3a0 counts the dive time.

For a GTA host the tracker writes (steps 8 and Fall 4) carry into the next swing; the rest acts on MSM2
components (input lock, camera, anim graph, dodge) that the host either lacks or drives itself.

## Swing entry velocity: InitVelocity 0x13371b0

Port `port/state/swing_init_vel.cpp` (`SwingInitVelocity`), test `state_init_vel`; `state_swing_enter` calls
the port. HeroStateSwingLocal::OnEnter 0x132f260 calls it right after Swing_UpdateInputAndConfig (stick
direction +0x454, stick magnitude +0x460, camera matrix +0x414) and before the flag-2 override and
Swing_TangentVel. It writes driver +0x598 (velocity), +0x5f8 (entry blend) and +0x729 (stick reversed).

1. `v` = mover velocity, MoverStandard vf16 0x350f0e0 with excludePlatform = 1
   ((position - previous position - platform displacement) / dt). 0xf489c0 replaces `v` with SwingPointHunter
   +0xfa78 when hunter +0xfa84 is set.
2. `speed` = horizontal length of `v` (LenXZ, scaled by max(|z|, 0, |x|)).
3. `camDir` = normalised (camera row 2 x, 0, camera row 2 z) (+0x434, +0x43c). `dir` = normalised (v.x, 0,
   v.z) when `speed >= 0.001`, else `camDir`.
4. `st` = 0xf415c0 StickTurnDirection(camDir, dir, stick +0x454, &+0x729): the stick direction compared
   with `mid` = Slerp(camDir, dir, Sat(angle(camDir, dir) * 6/pi - 1)) (camDir while they are up to 30
   degrees apart, dir from 60). Up to 90 degrees from `mid`, `st` = stick. Between 90 and 135 degrees the stick is projected onto the plane perpendicular to `mid`; at 135 degrees or more +0x729 = 1 and
   `st` = Slerp(stick, -mid, Sat((a - 135) * 0.0285714) * 0.65 + 0.35).
5. Weights: `turn = Sat(angle(dir, st) * 6/pi - 2/3)` (0 up to 20 degrees, 1 from 50), `slow = 1 - Sat((speed -
   10) * 0.04)` (1 up to 10 m/s, 0 from 35 m/s), `stickW = Sat((stickMag - 0.1) * 3.3333333)`.
6. `w` = `k + (1 - k) * hunter +0xfb84` with `k = turn * slow * stickW` when +0x729 is 0. When +0x729 is 1:
   `w = 1` and `speed = min(speed, 6)`.
7. +0x598 = `speed * Slerp(dir, st, w)` + (0, v.y, 0). +0x5f8 = 1 when `w < 0.0001`, else 0.

After it, OnEnter replaces +0x598 with the transition data direction when data flag 2 is set (SwingParams
+0x30; the air CheckTransitions and TransitionSwing never set it) and +0x5f8 with data +0x78 when flag 4 is
set.

How the entry depends on the Fall velocity at the handover. The only hero-motion input is the mover
velocity of the frame the swing starts, which is the Fall state's velocity (a host writes it as the mover
velocity, see "What a host must write"):

- The vertical component is carried over unchanged: +0x598.y = Fall v.y.
- The horizontal speed is kept (capped at 6 m/s when the stick points back, +0x729 = 1).
- The horizontal direction is the Fall direction turned toward the stick-derived direction `st` by `w`. With
  the stick near the travel direction (up to 20 degrees off), or the stick released (magnitude <= 0.1),
  or `speed >= 35`, `k` = 0 and `w` equals the hunter's camera-turn blend +0xfb84, which is 0 unless the
  camera is turning. Then `w` < 0.0001, +0x598 is exactly the Fall velocity and +0x5f8 = 1.
- +0x5f8 = 1 means no entry blend: UpdateMotion step 6 (which blends toward the mover velocity while +0x5f8
  < 1) does nothing. +0x5f8 = 0 (w >= 0.0001: a turned stick, a camera turn, or +0x729) starts that blend.

Recorded (20 entries in `dev/port-state-sexit1`, `-sexit2`, `-fent1`; hunter override and +0xfb84 were 0
in all): 18 have +0x5f8 = 1 and +0x598 equal to the mover velocity up to a turn below 0.03 degrees. Two
(sexit1 frames 3821 and 5895, horizontal speed 29.3 and 33.4, stick magnitude 0.975) have +0x5f8 = 0 and
turn the direction by 0.41 and 3.25 degrees. The two entries straight from HeroStateFall (sexit1 frames 3884
and 6482, v = (6.831, -42.345, 21.579) and (-7.983, -8.446, -24.485)) keep the Fall velocity, +0x5f8 = 1.

## Swing state entry and exit

Ports `port/state/swing_onexit.cpp` (`SwingDriverOnExit`) and `port/state/swing_proc.cpp` (`SwingProcOnEnter`,
`SwingProcOnExit`, `SwingProcTangent`), header `port/include/msm2/state_swing_proc.h`, tests
`state_swing_onexit` and `state_swing_proc`. Order in a frame: the driver's OnEnter 0x132f260 runs before the
processor's OnEnter 0x1328600; on exit the driver's OnExit 0x1330b80 runs before the processor's 0x1328fd0.

### Driver OnExit 0x1330b80

`next` is the next state's ClassInfo (null when none).

1. HeroStateBaseLocal::OnExit 0x119f330: driver +0x138 bit 0 clears `[cache+0xd0]+0x744` bit 0, bit 1 clears
   bit 16 (each only when the object exists), and the driver bit is cleared with it.
2. `jb = -1`; when +0x61d (release high) `jb = +0x61c ? 1 : 0.4`. `jb2 = max(jb, 0.35)`. `cb = +0x61c ? 0.3 :
   0` (+0x61c: release by the jump button).
3. `[cache+0x258]+0x254 = +0x610`. 0x10bfb90([cache+0x248], cb): +0xf9d = !(cb > 0), +0xf98 = cb or -1.
4. HeroTraversalTracker `[cache+0x250]`, when present:
   - 0xf33110(+0x610, +0x60c): +0x3c8 = min, +0x3cc = max, +0x3bc = 0, +0x770 bit 0 cleared.
   - 0xf33280(jb, jb2): +0x3e0 = jb, +0x3e4 = jb2.
   - 0xf332d0(+0x610) and 0xf32890(+0x610): +0x3d0 and +0x3d8 = max(+0x610, 0).
   - 0xf32190(+0x618 release angle, TimeInState): +0x738 = min(+0x738 + 0.35, 1) when angle > -10, the swing
     lasted more than 0.5 s and +0x738 < 1.
   - +0x76e bit 4 cleared; 0xf32d60: +0xe4 = world attach point (attach matrix +0x490 applied to +0x504),
     +0xf0 = +0x598 velocity.
   - 0x1338550(drv, +0x61c, 4 outputs); when it returns true and +0x729 is 0, 0xf33650(trk, outputs).
     ReleaseMomentum (ported, port/state/swing_momentum.cpp): false when mode == 3, `[cache+0x80]` is null
     or the stage count is 0. Config `C` = GetHeroSwingConfig +0xda8: stages (0x40 bytes: +0x08 angle,
     +0x30..+0x3c values) at the 0x3098730 reference +0xdc0 (manual, count +0xdc8) or +0xdd0 (auto, count
     +0xdd8). `perk` = 0x1596290(hero component 0xb6b7710) +0xc, 1 without it. With +0x675 and mode 1:
     outputs `perk*C+0x00, C+0x04, C+0x0c, C+0x08`. Otherwise target = +0x618 + 90; walk the stages from 1
     while `!(stage.angle > target)` (t = 1, both ends on that stage); at the first larger angle t =
     clamp((target - prev.angle) / span, 0, 1) (span <= 1e-4: 0 below, 1 above, 0.5 at). Outputs
     `lerp(+0x30)*perk, lerp(+0x34), lerp(+0x3c), lerp(+0x38)`.
   - With +0x675 and mode 1 (loop), 0xf2d780: +0x398 += clamp(min(cfg +0x1028, +0x1054) - +0x398, 0,
     +0x1050), +0x39c = max(+0x39c, cfg +0x1058) (HeroSwingConfig).
   Each of the first four setters sends tracker event 0x1f, 0x16 (only when jb > 0), 0x1c, 0x2b once per
   swing, marked in +0x76e bits 6, 7 and +0x76f bits 0, 3.
5. Rumble on a jump release (+0x61c, mode != 3, `next`, `[cache+0x188]` and `[cache+0x80]` set): `k = 1`, in
   mode 0 `k = 1 - Ramp(NegElev(+0x598) * 57.2958, 5, 20)`. 0x10f1ed0([cache+0x188], k * traversal cfg
   +0x1f90, 0xa, "Swing Jump Exit") when > 0.0001; 0x10ece70([cache+0x180], -(k * cfg +0x1f94), 0x1a, ...).
6. Camera `[cache+0x108]`: 0x1060cd0(cam, 0, 0), then +0x14c..+0x158 zeroed. When `next` IsA
   HeroStateJumpLocal and release velocity y +0x62c > 0.0001: 0xf74360(cam+0xc98, +0x62c, |+0x62c / +0x624|,
   or 0.25 when |+0x624| <= 0.0001).
7. With `next`: TM +0xa28 = frame value 0xc10e708 (unless `[tm+0x50]+0xe38`), TM +0xa90 = now + 0.25.
8. Event 0xcdd16db5 to 0xbb51c20 with the actor handle.

### Processor activation vf10 0x1328370

The state machine calls it before the OnEnters on every entry; the processor persists across entries, so this is
what clears the last swing's animation state (port `SwingProcActivate`, oracle test
`state_swing_activate_oracle`). HeroState_InitProcessor 0x119deb0: +0xe8 |= 2, +0xf8 = 0, +0xf0 =
GetHeroPointerCache, message subscription 0x29b9ef0; then +0xf8 |= 0x41, +0x108 = actor handle 0x29ba730, phase
flags `(f & 0xf9) | 8`, the attach (+0x15c..+0x1c8: handle 0, transform identity, points zero), +0x1d0..+0x1f5,
the anim and handle slots (+0x1f8 requested anim, rise/release/loop, +0x2a8..+0x2c8), timers 1e30 / -1 / 0.5,
web line and timer 0, hand swap 1, then SetPhase(+0x100, 0) 0x3676910. When the select counter 0xb24b668 is 0 it
clears the last-pick table 0xb24b670 and sets the counter to 100. Without it a swing released during its rise
keeps +0x1f8 and phase 2, and the next swing's rise class (often the same) is never requested.

### Processor OnEnter 0x1328600

Writes the processor (SwingAnimProc, 0x2f0 bytes), the mover and the swing globals:

- State::OnEnter: +0xe8 |= 4, +0xe9 = data +0x21. +0x15c = attach handle 0x34d2e50(data +0x24).
- +0x1b8 = data +0x2c (local P), +0x1c4 = data +0x38 (local A), +0x1ac = +0x1b8. Flag bits of data +0x7c:
  bit 4 -> +0x2e4, bit 6 -> +0x2ea, bit 7 -> +0x255, bit 9 -> +0x2ed (loop).
- 0x132c020 writes the attach matrix +0x160. Unless global 0xb24b632: +0x1d4..+0x1f3 = data +0x44..+0x63 and
  +0x1f4/+0x1f5 = flag bits 5 and 10.
- +0x11c = actor transform (identity when none). +0x26c = mover velocity (vf16, excludePlatform), or data
  +0x6c with flag 2; +0x1a0 = the same; +0x2e0 = !(0 >= v.y).
- +0x278 = 0x1329d70(v, fixDown = 1): `n` = normalised (world web point from +0x1ac - hero position); `v - n *
  (v.n / n.n)` (no correction when |n.n| <= 1e-15). When the web point is below the hero (d.y < 0) the result
  is (0, -|v|, 0); otherwise it is negated when its y is positive.
- Swing_ArcAngles(world P, hero position, +0x278): +0x210 arc, +0x214 tilt. +0x284 = tracker +0x730.
- Hand side +0x2e1 = ((world A - hero).x * right.x + right.z * (world A - hero).z) > 0 (actor row 0), flipped
  by global 0xb24b633; +0x114 = !+0x2e1, +0x110 = 0.35, +0x118 = 0.
- HeroMacroState set 0x1000; +0x2ec = macro +0x4c bit 8. Anim layers 0 and 1 restarted (0x28cb150).
- When data +0x7e != -1: 0xf329f0(trk, +0x7e, +0x7f, +0x80 != 0) and anim variable 0x6db5aa73 = the entry
  of table `[[0x9e9ba70]+0x20]+0x88` at +0x7f.
- Globals 0xb24b63c and 0xb24b650..0xb24b660 count down by one to 0; 0xb24b664 counts entries.
- 0x132c290 (anim swing variables) and 0x132b040 write the processor.
- Mover: +0x77c |= 0xa0, +0x154 |= 0x10, +0x5c8..+0x5d3 = (-1.42, -44, 4.18879) (0x3514e50).
- Engine calls without modelled state: 0x35206b0(actor, 1); platform attach 0x3534390 when the attach
  entity has a component, else 0x3533c80 and 0x3533cd0; 0x418b20([cache+0x2b0], 0x98, 0); events 0xe2aee49e
  and (loop) 0x4385de3d; the attach event 0x29ba890 when the handle resolves; three subscriptions.

### Processor OnExit 0x1328fd0

- The base 0x3674a80 calls vf+0x90, which is empty (0xc10650) for this class.
- Actor component ClassInfo 0xb262790: 0x1461840(comp, identity, 5.0, 1) and 0x1461890(comp).
- When `next` IsA HeroStateJump 0xb245e90: `blend` = 0x3257000(actor, entity of clip 0x28ce180(anim,
  next data +0x2c), 0x430d2232) when the entity exists (else -1), the clip is released, and next data +0x94
  bit 4 selects the audio blend. Mover +0x77c &= ~0xa0, +0x154 &= ~0x10, 0x351fc80(actor, 1), and when the
  next state is not a jump 0x3533ce0(platform, 1).
- `next` == HeroStateForceReturn 0xb257120 sets blend = 0.
- Web line audio +0x10c ([cache+0x2e8]): with the blend bit, +0x2e2 and blend > 0: 0xab5170, 0x10ebd00, then
  0xab2710(&+0x10c, blend). Otherwise 0x10ebd00, then 0xab2710 when blend > 0, 0x10ebbc0(+0x10c, 0, 0.5) for
  ForceReturn, else 0xab25e0(&+0x10c, 0, 0). 0xab2710 and 0xab25e0 write +0x10c.
- Anim handles +0x2c0, +0x2b0, +0x2cc: released (0x28cae60) and zeroed when set. HeroMacroState clear
  0x1000. The attach event 0x29ba890 when +0x15c resolves.

## Air motion vf41 0x12eb300

Port: `port/state/air_motion.cpp` (`AirMotion`), header `port/include/msm2/state_air_motion.h`, test
`state_air_motion`. HeroStateJumpLocal_Motion 0x12f0380 calls `d->vf41(dt)` (+0x148) every frame for all six
HeroStateJumpLocal children. The Fall driver overrides vf49 (0x12d36b0), vf54 (0x12d3710), vf55
(0x12d3730), vf56 (0x12d3330) and vf60 (0x12d34a0), and adds vf70 (0x12d3550). JumpOverLedge and
WallRunTopCrest override vf56 and vf57 (0x12f3ab0, 0x12f4030), ported as `OverLedgeVf56` / `AirMotionOverLedge`
(f1def45); the test compares those classes on sessions with `air_crest.spec` and skips them on older ones. Jump, SwingJump and JumpDismount use the base functions.

Notation as in "Fall driver per-frame". `X` = `[actor]` transform (0xa019980 when null) with rows R0..R3,
`M` = mover `[cache+0xf8]`, `tm` = `d+0x110`, `trk` = `[cache+0x250]`, `g` = air time 0xb24710c. `Sat(x)` is
`min(max(x, 0), 1)`. `Ramp` is LinearStep 0x424bc0. `Len`, `Norm`, `SetLen` and the XZ forms are the idioms
of `port/include/msm2/math.h`, with the max order given where it matters. `a*b` products are
commutative; the sum grouping shown is the binary's.

Inputs: `d`, `dt` (xmm1), `X`, `M`, `g`, 0x99c181c (stick minimum, vf52), 0x99c1824 (stick deadzone),
0x99e81d0 (ceiling margin), 0xc10e6e8 (frame dt, double), 0xb247134 (facing blend), TM +0x7c0 bit 4 (stick
input off). The debug byte 0xb24b630 only adds an unused mover velocity call.

Outputs: the driver fields below, HeroCameraManager `[cache+0x108]+0x15c = d+0x180` (after the platform
step), global 0xb247134 (vf57), and a message sent by `0x3678bf0(d, &msg)`. The message holds
0xcb86ef8f = displacement `res` (12 bytes), 0xb37847ee = facing (12), 0x71e819a6 = `d+0x390` (4),
0x5bf7469f = `d+0x24c` gravity (4) and 0x7a248ff0 = turn flag (1). It is built by `0x3505730(&msg, index,
&v, size)`. vf41 writes nothing in the mover; the engine moves the hero by the message's displacement.
0x3512df0 (platform update) changes the mover during the call.

Driver fields written: +0x15c air velocity (vf56), +0x180/+0x18c extra velocity and its pre-decay copy
(vf40, platform step), +0x1a4 correction, +0x1b0 horizontal velocity, +0x1bc correction count, +0x1cc,
+0x1dc, +0x1ec anim root rotation (current, previous, delta), +0x24c/+0x250 gravity and target, +0x254
descend time, +0x258 previous vy, +0x25c vy, +0x260 drag (vf53), +0x264 terminal speed (vf60), +0x290
tracker gravity latch, +0x2e4/+0x2e8/+0x2ec lift, lift gravity, lift time (vf24, vf60), +0x2f0 speed
(vf53), +0x2f8/+0x2fc speed limit and its rate (vf22), +0x300 highest y, +0x363 air control, +0x369 lift
done, +0x37c lift clock, +0x380/+0x384/+0x388 boost distance, time and rate (vf56), +0x38c stick time,
+0x390 stick magnitude sent, +0x394 jump held, +0x395 turn side, +0x398 facing blend, and in Fall +0x3aa.

Mover fields read: +0x1cc (Fall vf56), +0x2bc/+0x450 (vf56), +0x2d4 pos, +0x2ec up, +0x2f8 (vf57), +0x304
platform displacement, +0x398 ceiling y, +0x3c4 previous pos, +0x3f4 contact normal, +0x44c dt, +0x45d
contact, +0x460 ceiling hit, +0x680 last facing. GetVelocity `v(sub)` (mover vf16 0x350f0e0) is `((pos -
prev) - (sub ? plat : 0)) * (0 < dt ? 1/dt : 0)`.

### vf41, in order

Root-motion branch, when `!(0 > d+0x274)`: `r = 0x425ee0([cache+0x50])` (rotation `q` at +4, displacement
`t` at +0x14); `fac = Rotate(R2, q)`; `res.i = (t.x*R0.i + t.y*R1.i) + R2.i*t.z`;
`0xf31e30(actor, &res, &fac, 0, 0, 0, 0, 0.7, 0)`; the message with `res`, `fac` and flag 1; return, with no
+0x363 update.

Main path:
1. `d+0x300 = max(d+0x300, R3.y)`. `disp = vf49()`.
2. If `M+0x45d && d+0x363`: when `n = d+0x1bc < 2`, `c = d+0x1b0 - disp`, times 0.7 when `n == 0`,
   `d+0x1a4 = c`, `d+0x1bc = n + 1`; otherwise `d+0x1a4 = MoveTowardsV(d+0x1a4, 0, 16, dt)`. Else
   `d+0x1a4 = 0`, `d+0x1bc = 0`.
3. `disp += d+0x1a4`; `vf40(dt)`; `disp -= d+0x18c`.
4. Platform: `p = 0x35135e0(M)`, `q = 0x28a8970(M+0x1b0)`. If `!p || q != p`: `a = 0x3535590(p)`,
   `0x3512df0(M)`, `b = 0x3535590(0x35135e0(M))`. If `a && a != b`: `d+0x180 = (v(0) - v(1)) + d+0x180` per
   component. If `(!a || a != b) && b`: `d+0x180 -= 0x352f6f0(b)`.
5. Camera +0x15c = `d+0x180`. `vf24(dt)`. `d+0x258 = d+0x25c`. `(a, b, c, dd) = vf22(dt)`. `dir = d+0x150`,
   `mag = d+0x248`.
6. `s = 0x144da50(actor, 0, 0x4453c00, 0x73420c96, 0)`, 0 when TM +0x7c0 bit 4. `d+0x38c = s >= 0.01 ?
   (d+0x38c >= 0 ? d+0x38c + dt : 5) : 0`.
7. Anim `A = [cache+0x50]`: if `!d+0x363`, `d+0x1dc = 0x28cbd60(A, 0, 0x28cc330(A))+4`. Then `dur =
   0x28cc330(A)`, `t = 0x28cc750(A)`, `d+0x1cc = 0x28cbd60(A, t, dur)+4`.
8. `d+0x1ec` from `q = d+0x1cc`, `p = d+0x1dc`, `n = -q.xyz`: `k = 1/((n.z^2 + q.w^2) + (n.y^2 + n.x^2))`,
   `u = k*n`, `w = k*q.w`: `x = ((p.x*w + p.w*u.x) - p.z*u.y) + p.y*u.z`, `y = ((p.y*w + p.z*u.x) + p.w*u.y) -
   p.x*u.z`, `z = ((p.z*w - p.y*u.x) + p.x*u.y) + p.w*u.z`, `w' = ((p.w*w - p.x*u.x) - p.y*u.y) - p.z*u.z`.
9. `gate = d+0x363 || (d+0x354 - 0xb <= 1 unsigned && d+0x358 != 0x3e)`. vf46 is always called. If vf46 and
   `gate`: `dir = 0x144e060(&o, actor, 0, 0, 1, 0.02, 0x99c1824, 0, 0x4453c00, 0x73420c96, 0, 1, 0)`. If
   every component is 0 or NaN (ucomiss), `mag = 0`. Otherwise, if `d+0x291`,
   `dir = 0x1457950(&o, &dir, cam, 0.785398)` with `cam` = HeroCameraManager vf16 0x1059030, and `mag = s`.
   Both cases then call `0x145e9d0(actor, &dir)`.
10. `L = Len_MaxYZX(disp)`. If `!(mag >= 0.01)`: `dir` = the (x, 0, z) normalize of `disp` with `m =
    max(max(0, |z|), |x|)`, `k = 1/sqrt(((s*0)^2 + (s*x)^2) + (s*z)^2)` (unchanged when `!(m > 0)`) if
    `LenXZ_MaxZX(disp) > 0.01`, else R2; then `dir = Rotate(dir, d+0x1dc)`.
11. `0xf31190(trk, &R3, &dir, &mag, 0, 0.7, 0, 0)` (may change `dir`, `mag`). `spd = vf52(mag, a, b, c,
    dd)`. `o = 0`; `r = vf53(&dir, mag, spd, &disp, dt, &o)`; `c' = max(max(max(o, c), b), c)`.
12. `res = vf56(&dir, mag, &disp, r, c', dt)`. If `d+0x367` and `0x29bd7b0(d+0x30c)`: `0xf14c70(t, &res)`.
13. `fac = vf58() ? d+0x144 : vf57(&flag, &dir, mag, (1/dt)*res)`. If `fac.x^2 + fac.z^2 > 0.001`: `fac =
    NormXZ_MaxZ0X(fac)` with y 0; else `fac = Rotate(R2, d+0x1dc)`. `flag |= vf48(&fac)`.
14. If `0 > d+0x25c`: `d+0x254 = (float)frameDt + d+0x254`; if `TimeInState(d) > d+0x26c`: `d+0x24c =
    d+0x250`, and if `0xf30e80(trk) || d+0x290`: `d+0x250 = d+0x24c = 0xf2fce0(trk)`, `d+0x290 = 1`.
15. `d+0x390 = L > b ? mag : s`. `f = fac`; `0xf31e30(actor, &res, &f, 0, 0, 0, 1, 0.7, 0)`; `fac = f` if
    `0xf31080(trk)`. Message fields in the order listed above.
16. `k = 1/dt`, `d+0x1b0 = (k*res.x, 0, k*res.z)`. If `!(0.01 >= d+0x390)`: `q = (dir.y^2 + dir.x^2) +
    dir.z^2`, `s = (v.z*dir.z + v.x*dir.x)/q` (0 unless `1e-15 < |q|`) with `v = d+0x1b0`; `h =
    LenXZ_MaxXZ(v)`; `d+0x1a4 *= h >= 0.01 ? Sat(LenXZ_MaxZX(s*dir.x, s*dir.z)/h) : 0`.
17. vf63 (no-op). Send the message. If `d+0x354 != 0x38`: `d+0x363 = !d+0x361`.

### Driver virtuals

vf49 0x12ed340: `Rotate(0x1137960(M+0x2bc, &o, 0, 1), 0x3534300(0x35139d0(M)))`. Fall 0x12d36b0: the base,
then `Norm` of it when `d+0x3aa`.

vf40 0x12eb0e0: `v = d+0x180`; if `Len(v) > 0.001 && M+0x45d`: `v -= n*((v.y*n.y + v.x*n.x) + v.z*n.z)` with
`n = M+0x3f4`. `d+0x18c = v`; `d+0x180 = ExpLerpV(v, 0, d+0x280, dt)`.

vf24 0x12e9c30 (held-jump lift): `d+0x2e4 = d+0x2e8 = d+0x2ec = 0`. Return if `d+0x369 || d+0x361`. If
`-0.0001 > vy`: `d+0x369 = 1`, return. Return unless `type <= 0x3d` and bit `type` of 0x2001e00717000009.
`d+0x394` = jump input (`0x29df9b0(in, 0x29e1050(in, &key), 0)` with `in = [d+0x130]+0x50`; 0 when either
is null). If neither `d+0x394` nor `d+0x370`: `d+0x369 = 1`. Else with `cfg = vf20()` and `x = d+0x37c`:
`d+0x2e4 = cfg+0x2c`, `d+0x2e8 = cfg+0x30`, `d+0x2ec = max(dt - max(x - cfg+0x34, 0), 0)`, `d+0x37c = x +
dt`, `d+0x369 = x + dt >= cfg+0x34`.

vf22 0x12e9b10, with `k = vf21()`: `v = max(k+0x18, d+0x2f8)` stored in `d+0x2f8`. If `v >= k+0xc`: `v =
min(v, k+0x10)` stored. Else, if `g > k+0x20`: when `k+0x1c > 0`, `r = k+0x24 > 0 ? min(k+0x24*dt + d+0x2fc,
k+0x1c) : k+0x1c`, `v = min(r*dt + v, k+0xc)`, `d+0x2fc = r`, `d+0x2f8 = v`; otherwise `d+0x2f8 = v =
k+0xc`. Outputs `c = v`, `b = min(k+0x8, d+0x2f8)`, `a = min(b*0.25, 0.25)`, `dd = k+0x14`.

vf46 0x12ed210: `g >= vf20()+0x68 && 0 >= d+0x284`. vf58 0x12ee9f0: `!vf46() || some |d+0x198.i| > 0.0001`.

vf52 0x12ed4c0 `(mag, a, b, c, dd)`: 0 unless `mag > 0x99c181c`. If `!(mag >= dd)`: `Sat(mag/dd)*(b - a) +
a`. Else `t = dd >= 1 ? 1 : (mag - dd)/(1 - dd)`; `Sat(t)*(c - b) + b`.

vf53 0x12ed550 `(&dir, mag, spd, &disp, dt, &o)`: when `!d+0x363`, `d+0x384 > 0.0001`, `d+0x361` or `d+0x284 >
0.0001` (NaN included): `o = d+0x2f0`, return it. Else `k = 0xf3c540(actor, vf20())`, `L = Len(disp)`,
`d+0x260 = k+0x58`.
`x = powf(Ramp(L, k+0x18, k+0x1c), k+0x28)*(k+0x24 - k+0x20) + k+0x20`; if `L > k+0x1c`: `x = (((x + x)/(k+0x1c
* k+0x1c))*L)*(L*0.5)`. `x7 = (1 - 0xf2f5e0(trk)*0.8)*x`. `t = Ramp(g, k+0x44, k+0x48)`; `a6 = max((k+0x34
- x7)*t + x7, x7)`, `a9 = max((k+0x2c - x7)*t + x7, x7)`, `a10 = max((k+0x30 - x7)*t + x7, a9)`. If
`0x1138620(tm) && (d+0x375 || d+0x376)`: `a6 = a9 = x7`, `a10 = min(a10, x7)`. `r = a6`. If `mag > 0.05`:
`mn = min(dir . Norm(disp), dir . Norm(d+0x15c))` (each `(x*x + y*y) + z*z`), `th = max(k+0x50, 0)`: `r =
mn > th ? Ramp(mn, th, k+0x4c)*(x7 - a9) + a9 : Ramp(mn, min(k+0x54, k+0x50), k+0x50)*(a9 - a10) + a10`.
`t3 = Ramp((float)0x1161fd0([cache+0x260]), 1, 3)`; `r = (Ramp(g, k+0x38, k+0x3c)*(1 - k+0x40) + k+0x40)*((t3
>= 0.0001 ? (t3 + 1)*3 : 0) + r)`. vf54: Fall with `d+0x3a9` sets `r = 15`. `d+0x2f0 = min(d+0x2f0, L)`; `o =
d+0x2f0 = max(MoveTowards(d+0x2f0, spd, r, dt), spd)`, returned.

vf56 0x12ed990 `(&dir, mag, &disp, spd, c', dt)`:
1. `0x107ddd0([cache+0x80])`. `tv = SetLen(dir, spd)`; `base = (disp.x, 0, disp.z)`.
2. If `d+0x361`: if `d+0x371`, root motion `t = 0x425ee0(...)+0x14` gives `out.i = (t.y*R1.i + t.x*R0.i) +
   (t.z*R2.i + dt*d+0x180.i)`; else if `type != 0x38`: `out = ((disp.x + v.x)*dt, dt*v.y, (disp.z + v.z)*dt)`
   with `v = d+0x180`. Either returns without vf60.
3. If `!d+0x363`: `v = 0xf3caa0(type) ? SetLen(dir, c') : SetLen(some |d+0x198.i| > 0.0001 ? d+0x198 :
   d+0x144, d+0x308)`; `d+0x15c = tv = v`. If `d+0x384 >= 0.0001`: `n = Norm(d+0x15c)`, `p = n*((n.z*disp.z
   + disp.x*n.x)/((n.x^2 + n.y^2) + n.z^2))` (0 unless `1e-15 < |q|`), `p = 0` unless `(p.y*n.y + p.x*n.x) +
   p.z*n.z >= 0`, `d+0x388 = max(d+0x380 - LenXZ_MaxXZ(p), 0)/d+0x384`, `base = p`. Else `base = v`.
4. If `d+0x384 > 0.0001 && M+0x45d && d+0x363`: `w = M+0x2bc * (M+0x450 > 0 ? 1/M+0x450 : 0)`, `w = Norm(w -
   u*((u.x*w.x + u.y*w.y) + u.z*w.z))` with `u = M+0x2ec`, `e = expf((-5 - Ramp((w.y*n.y + w.x*n.x) +
   w.z*n.z, -0.65, -0.8)*15)*dt)` with `n = M+0x3f4`; `d+0x384`, `d+0x380`, `d+0x388` are multiplied by `e`.
5. If vf46 (via vf47): `base = d+0x375 || (0x12efda0() && d+0x376) ? vf62(&dir, &disp, mag, spd, c', dt) :
   vf61(base, tv, dt, mag, c')`. Else if `0.0001 > d+0x384`: `base = SetLen(d+0x15c, min(Len(d+0x15c), c'))`.
6. If `d+0x384 > 0.0001`: `rem = max(d+0x380 - Len_MaxYZX(base), 0)`, `x = min(d+0x384, dt)`; if `rem >
   0.0001`, `base += SetLen(d+0x15c, min(x*d+0x388, rem))`; `d+0x384 -= x`.
7. `f = base + d+0x180`. If `[cache+0x2f8]` (environment): `t = 0x145d7f0(&o, env, &R3, &f)`, `f = (dt*t +
   f)*dt`, `f = 0x145e2e0(&o, env, &R3, &f)`; else `f *= dt`. Return `vf60(&f, dt)`.

Fall vf56 0x12d3330: the base; if `M->vf18() == 1`, `r -= n*((n.x*r.x + r.y*n.y) + n.z*r.z)` with `n =
M+0x1cc`; then `vf70(&r, dt)`.

Fall vf70 0x12d3550: `p = 0x119f3f0(d)`, `d+0x3aa = 0`. If `p+0x4d9` and entity `E` (0x28d2480 +
0x28b6720): `c = GetHeroTraversalConfig+0x1fe0`, `k = (c/E+0x400)*(2/E+0x400)`, `x5 = E+0x3f4*E+0x400`, `x =
E+0x3f4 > 0.4 ? (E+0x400 - x5)*k : x5*k`; `r += (x*p+0x4dc)*dt` per component (z as `p+0x4e4*x`);
`d+0x3aa = E+0x3f4 > 0.9 or NaN`.

vf57 0x12ee4e0 `(&flag, &dir, mag, &v)` (flag untouched):
1. `a = mag > 0.01 ? dir : Rotate(M+0x680, d+0x1dc)`. If `0xf30e90(trk)`: return `0xf30380(trk)`. If
   `type - 0xb <= 1 && d+0x358 != 0x3e`: return `a`.
2. If `d+0x375 || (0x12efda0() && d+0x376)`: `w = v - n*((v.x*n.x + v.y*n.y) + v.z*n.z)` with `n = M+0x2f8`;
   return `Len(w) >= 0.1 ? Norm(w) : R2`.
3. `t = Ramp(g, vf20()+0x4c, +0x50)`; `h = NormXZ_MaxZ0X(v.x - d+0x180.x, v.z - d+0x188)`. If `!(mag >= 0.01)`
   and `!(LenXZ_MaxZX(v) >= 0.25)`: return `M+0x680` (nothing stored).
4. If `t > 0.9999`: `a`. Else if `t > 0.0001`: `m = M+0x680`, `r = Sat((t - d+0x398)/(1 - d+0x398))`, `sg =
   0 <= m.z*a.x - m.x*a.z ? 1 : -1`, `ang = AngleBetween(m, a)`. If `d+0x395 && ang >= 2.98451`: when
   `d+0x395 != (sg > 0)`, `sg = -sg` and `ang = 6.28319 - ang`. Otherwise `d+0x395 = sg > 0`. Result
   `Rotate(m, AxisAngle((0, sg, 0), ang*r))`. Else `d+0x379 ? d+0x174 : (h.x, 0, h.z)`.
5. `d+0x398 = 0xb247134 = t`.

vf48 0x12ed250 `(&fac, &flag)`: `QuatToAxisAngle(d+0x1dc)`; if the angle is `> 0.0174533`: `fac = Rotate(R2,
d+0x1ec)`, `flag = 1`. Always `d+0x1dc = d+0x1cc`.

vf60 0x12eea60 `(&f, dt)`:
1. `ceil = !0x1138880(tm) && M+0x460 ? M+0x398 - 0x99e81d0 : -1e30` (0x1138880 always called).
2. If `M+0x45d && vy > 0 && d+0x363`: `m = ((pos - prev) - plat)`, `k = 0 < M+0x44c ? 1/M+0x44c : 0`, `q =
   (u.x^2 + u.y^2) + u.z^2`, `py = |(((m.y*k)*u.y + (m.x*k)*u.x) + (m.z*k)*u.z)/q * u.y|` (0 unless `1e-15 <
   |q|`). If `!(py >= max(|vy| - 0.5, 0))`: `x = |vy| >= 0.001 ? 1 - Sat((py/|vy| - 0.25)*1.53846) : 1`, `e =
   expf((-3 - x*9)*dt)`, `d+0x37c = x*dt + d+0x37c`, `d+0x2e4 = e*d+0x2e4`, `vy = vy*e`.
3. `lt = d+0x2ec`, `x4 = lt*d+0x2e8`, `x15 = lt*d+0x2e4`, `w = ((1 - Sat(lt/dt)) + 1)*0.5`, `g0 = d+0x24c`,
   `x3 = g0 + x4` (+ `dt*35` when `d+0x374`), `x7 = ((x3 - g0)*w + g0)*dt`. `d+0x250 = x4 + d+0x250`,
   `d+0x24c = x3`.
4. `T = d+0x264 = 0xf2fd50(actor)`. `x5 = (vy - x7) + x15`; `dr = (x5*x5)*(d+0x260*-0.5)`, negated unless `0
   <= x5`; `vy' = max(dr*dt + x5, -T)`; `dy = max((vy - x7*0.5) + w*x15, -T)*dt`. If `!((R3.y + f.y) + dy >=
   ceil)`: `dy = ceil - R3.y`. `f.y += dy`; `d+0x25c = vy'`.

Fall vf60 0x12d34a0: the base; then if `!d+0x374 && d+0x3bc` and `o = 0x29bd7b0(d+0x3bc)`: `h = 0`; if
`0xfaa7b0(o, &h, d+0x24c, vy, dt)`: `f.y = h` and, if `dt > 0`, `vy = h/dt`.

vf61 0x12eee70 `(&base, &v, dt, mag, c')`: `x8 = mag > 0.1 && min(Len_MaxYZX(v), Len_MaxYZX(base)) > 0.1 &&
b.z*w.z + w.x*b.x < -0.5 ? mag : 0` with `b`, `w` the NormXZ_MaxZ0X of base and v. `t = Ramp(g, cfg+0x40,
cfg+0x44)`, `x6 = ((1 - t)*x8 + t)*(cfg+0x3c - cfg+0x38) + cfg+0x38`, `x1 = (Sat(mag*1.33333)*0.75 +
0.25)*max(Sat(d+0x38c*3.0303), 0.2)` (vf55: Fall with `d+0x3a8` halves it). `r = MoveTowardsV(base, v,
x6*x1 + x8, dt)`; `base = SetLen(r, min(Len(r), c'))`.

vf62 0x12ef300 `(&base, &dir, &disp, mag, spd, c', dt)`: `x9 = (cfg+0x3c - cfg+0x38)*Ramp(g, cfg+0x40,
cfg+0x44) + cfg+0x38`; `h = LenXZ_MaxXZ(disp)`; `s = min(MoveTowards(h, spd, ((Sat(mag*1.33333)*0.75 +
0.25)*max(Sat(d+0x38c*3.0303), 0.2))*x9, dt), c')`. `fwd = h > 0.1 ? NormXZ_MaxZ0X(disp) (y 0) : R2`; `e =
dir` unless `!((dir.x*f.x + dir.y*f.y) + dir.z*f.z >= -0.7)`, then `fwd`. `k = Sat((0x1136980(tm) -
0.5)*0.666667)`; `ang = AngleBetween(fwd, e)*57.2958`; `lim = ((Sat((ang - 30)*0.0111111)*15 + 10)*dt)*k`.
`res = ang >= lim ? Rotate(fwd, AxisAngle(Norm(fwd x e), lim*0.0174533)) : e`; `base = res*s`.

0x12efda0: false if `d+0x375` or `!0x1138620(tm)`; true if `-1 >= d+0x2a4`; else `(E ? E+0x400*E+0x3f4 :
-1e30) - 0.2 >= d+0x2a4`.

## Jump over ledge and wall run top crest

Port: `port/state/air_crest.cpp`, header `port/include/msm2/state_air_crest.h` (entry and exit) and
`port/state/air_motion.cpp` `OverLedgeVf56` / `AirMotionOverLedge` (vf56, vf57). Tests: the exe oracles
`state_air_crest_transition_oracle`, `state_air_crest_overledge_oracle`, `state_air_crest_enter_oracle`,
`state_air_crest_exit_oracle` and
`state_air_crest_oracle` (vf56), and the replays `state_air_crest` (OnEnter tails, CheckTransitions, OnExit) and
`state_air_motion` (vf41 with the overrides) on sessions recorded with `harness/hook/specs/testset/air_crest.spec`.

HeroStateJumpOverLedgeLocal (vtable 0x5457808, 0x498 bytes) is the jump driver (0x3a0) plus a tail
(`OverLedgeTail` in `state_air_motion.h`): +0x3a0 platform handle, +0x3a4 platform matrix, +0x3e4 its inverse,
+0x424 `ledge - 2*normal`, +0x43c inward (`-normal`), +0x454 ledge point, +0x46c normal, and +0x430, +0x448, +0x460,
+0x478 the same four in platform space; +0x484 margin, +0x488 height, +0x48c kind, +0x490 above the ledge,
+0x491 launch, +0x492 camera hint set. HeroStateWallRunTopCrestLocal (0x546db90, 0x4f8 bytes) adds +0x498..+0x4f8
and overrides only vf1, vf2, vf5, vf9, the OnEnter vf11 0x1434000 and vf69 0x1434040. Both share vf10,
CheckTransitions vf12 0x12f3970, OnExit vf13 0x12f39d0, vf56 0x12f3ab0 and vf57 0x12f4030.

### TransitionWallRunTopCrest 0x1129d30 (HTM +0x608)

`(tm, &ref, speed, force)`, `ref` a LedgeRef_Build 0xfa5300 output (+0x04 point, +0x10 normal, +0x34 handle,
+0x3c t, +0x40 flag). Called with force 1 by TransitionWallRunJump 0x1129240 when the ledge is near.

- `HeroButtonCache_Pressed([tm+0x60], jump 0xd69724b0, 0.25, 0, 0)` is always called; without it and without
  force, false.
- `cfg = 0x107dd60([cache+0x80]) + 0xf0`. `rise = max(ref.point.y - tm+0x714, 0)`; `hs = max(speed + 3, 20)`.
- With rows (`cfg+0x10`; 24-byte rows from `0x1fd18d0(cfg, i)`, key +0x08): `m = 0xf2f7b0(tracker)`, the
  bracketing rows `lo`/`hi` (the loop stops at the first row with `!(m >= key)`), `k = Ramp(m, lo.key, hi.key)`
  (the inlined ramp: `|hi - lo| > 1e-4 ? Sat((m - lo)/(hi - lo)) : m >= lo ? (lo < m ? 1 : 0.5) : 0`), each of
  +0x0c/+0x10/+0x14 lerped by `k`: `hs = max(min(max(target - speed, 0), maxGain) + speed, minSpeed)`.
- `k = Ramp(hs, cfg+0x18, cfg+0x1c)`; `T = lerp(cfg+0x28, cfg+0x2c, k)`; `step = (cfg+0x24 - cfg+0x20)*k`;
  `up = ((2*rise) + cfg+0x20) + ((cfg+0x20 + step) + step)`; `vy = up*(1/T)`.
- Jump data 0x12f3430 (0xb0 bytes: JumpData_Ctor 0x12dec80, type id 0xb24762c, +0x9c handle, +0xa9 = 1):
  dir `-normal` through JumpData_SetDirection(up (0, 1, 0)), +0x5c `hs`, type 7, +0x60 `(1/T)*vy`, +0x58 `vy`,
  +0x2c 0xbbf6fd08, +0x64 `cfg+0x34`, the ledge handle/t/flag into +0x9c/+0xa4/+0xa8 (0x12f3530) and
  +0x24/+0x68/+0x96 (0x12df2f0), +0x78 `cfg+0x38`, +0xac `cfg+0x30`, +0xa9 = 0, +0xaa = 1.
- `[tm+0x50] vf+0x50(0xb25f8c0, &data)`; false if refused. Then with `b = T*1.25`: HTT_SetReleaseBlend(b, b),
  0xf332d0(b), 0xf32840(b), 0xf32890(b), HTT_SetJumpBlend(0.15, 0.15), and unless `[[tm+0x50]+0xe38]`,
  HeroButtonCache_Consume(jump, 0, 0, 0). True.

### TransitionJumpOverLedge 0x1129910 (HTM +0x600)

`(tm, speed xmm1, handle r8d, t xmm3, flag, anim)`. Callers: HTM vf190 0x11295d0 (the wall run's TryTopMount
+0x5f0: with the probe's ledge contour 0xf508d0, speed > 12 and no jump press, anim 0x7a76da3b) and
HeroStateWallRunToLedgeLocal CheckTransitions 0x1432800. Oracle: `state_air_crest_overledge_oracle`.

- `o = [0x28a8970(&handle)]`; false if either is null or `o+0x5f != 4`. `p = 0x394bc0(o, &out, t)` (only `p.y`
  is read), `v = 0x310f410(o+0x80, &out, t)` rotated by the rows `o+0x00/+0x10/+0x20` (each component
  `(v.y*r1 + v.x*r0) + v.z*r2`), negated when `flag`. `(a, b) = (-w.x, w.z)` normalized in xz the inlined way
  (`m = max(max(|a|, 0), |b|)`; when `m > 0`: scale by `1/m`, then by `1/sqrt(a² + b²)`).
- `k = Sat((speed - 15) * 0.0555556)`, `e = sqrt(k)*k`, `T = e*0.4 + 0.6`,
  `h = (max(p.y - tm+0x714, 0) + e*7) + 3`, `vy = (h + h)*(1/T)`.
- Jump data 0x12f3430: dir `(-b, -0, -a)` through SetDirection(up), type 7, +0x5c = 6, +0x60 `(1/T)*vy`,
  +0x58 `vy`, +0x64 `0xf2fcf0([tm+0x10])` (hero component +0x158, 22 without it), +0x2c anim, +0x9c and +0x24 the
  entity handle `EntityHandle_FromEntity(0x28a8970(&handle))` (computed twice), +0xa4/+0x68 `t`, +0xa8/+0x96
  `flag != 0`, +0x78 `min(T*0.5, 0.33)`, +0xac = 1, +0xa9 = 0, +0xaa = 1.
- `[tm+0x50] vf+0x50(0xb2475b0, &data)`; false if refused. Then HTT_SetReleaseBlend(T*0.3, T*0.4), 0xf332d0 and
  0xf32890 with `max(T*0.5, 0.5)`, HTT_SetJumpBlend(0.15, 0.15). True; no button consume.

HeroStateScaledAnimToLedge(Jump) CheckTransitions 0x121f7b0 / 0x121ee60 (and 0x121f240) also build the 0x12f3430
data themselves.

### OnEnter 0x12f35c0 and 0x1434000

JumpOnEnter 0x12e82d0 (reads only the 0x9c jump data base), then `ref = LedgeRef_Build(data+0x9c, data+0xa4,
data+0xa8 != 0, 0)`: +0x424 `point - 2*normal`, +0x43c `-normal` (sign flip), +0x454 point, +0x490 = 0, +0x46c
normal, +0x488 `data+0xac`, +0x48c `data+0x2c == 0xbbf6fd08 ? 2 : 1`, +0x491 `data+0xa9 != 0`. +0x3a0 =
`*0x34d2e50(&handle)`; the platform matrix +0x3a4 is the entity transform `[0x28a8970(&d+0x3a0)]` with rows 0..2
multiplied by `1/scale` (+0x70..+0x78; 0 unless `scale > 0`), or the identity 0xa019980 (filled by a static
initializer; the image holds only its first float) without one; +0x3e4 = Mat4_Inverse 0x3118560 of it.
0x12f4610 writes the platform-space copies (row vector times the inverse, points minus the platform
translation). `0x1061090(cam, 0, &copy of cam+0x1f0, 0x18)`; with `data+0xaa`, the camera request 0x12f4be0
(not ported; camera). Without +0x492: `cam+0x14c = d+0x308 * inward`, `cam+0x158 = 1`, +0x492 = 1.

The TopCrest OnEnter 0x1434000 runs that, then +0x484 = 0.6 and zeroes +0x498..+0x4c0 and +0x4f4.

### CheckTransitions 0x12f3970 and OnExit 0x12f39d0

CheckTransitions: true if `[d+0x110] vf+0x758(1)` (0x1130c50); false if `!d+0x490 && !(0 >= vy)`; else the
airborne CheckTransitions 0x12e8950. OnExit: JumpLocal_OnExit 0x12e8050, then the event `0x2a3eea0(0xbb51c20,
0x42fcd843, actor handle 0x29ba730, ...)` with +0x138 = +0x48c and +0x08, +0x18 `|= 0x200`; with +0x492 set,
the camera hint +0x14c..+0x158 is cleared (when the camera exists) and +0x492 = 0.

## ScaledAnimToLedge

HeroStateScaledAnimToLedge (processor 0xb238de0, 0x2d8, vtable 0x5446570, parent HeroStateLedgePathBase),
HeroStateScaledAnimToLedgeLocal (driver 0xb2390e0, 0x190, vtable 0x54467a8) and the Jump variant (processor
0xb238ee0, driver 0xb238fe0, 0x198, vtable 0x5446860, vf11 0x121ee30, vf12 0x121ee60). Requested by TransitionLedgeGrab 0x1110150 (HTM +0x2b0) and the point launch.
The state plays the request's clip and warps it onto a target basis at a ledge path point so the clip's bone
0xbc899af4 lands there. Port: port/state/scaled_ledge.cpp (msm2/state_scaled_ledge.h); field list in the header.
Hook spec: harness/hook/specs/testset/scaled_ledge.spec.

Transition data (0x6c; ctor 0x121c460 over the LedgePath base 0x1218770; Jump variant 0x70 with +0x6c = 0):
typeId global 0xb238e5c, +0x23 ledge path entity handle, +0x2b offset, +0x37 t, +0x3b flag, +0x3c local
direction (default `(-0, -0, -1)`), +0x48 local point, +0x54 anim, +0x58 hash, +0x5c rate (1), flag bytes
+0x60..+0x6a.

The vtable's small virtuals are constant: vf23 +0xb8 0x121c270 returns 1, vf24 +0xc0 0x121c280 does nothing,
vf21 +0xa8 0x121c290 returns 0, vf25 +0xc8 0x121c2a0 writes rate limits 0.6 / 1 and weight 0.5 and returns 1.

### Processor OnEnter 0x121bc90

LedgePath base OnEnter 0x12182b0 (State_OnEnter; ledge ref `[p+0x100]` from 0xfaa0a0(handle, t, flag,
&offset); tracker 0xf32d30; mover platform; 0xba4e20; hand probe 0x1218a00(p, 0)). Then copies: +0x29c / +0x29f
= d+0x60 != 0 / == 0, +0x29d d+0x63, +0x120 anim, +0x2c8 rate, +0x2d4 d+0x64, +0x2a0 d+0x65, +0x2d7 d+0x68,
+0x144 = d+0x69 == 0, +0x145 d+0x6a, +0x148 local point, +0x154 local direction, +0x2d5 = d+0x67 == 1. The ledge
path component (handle ledge+0x34, class 0xb1f8b70): +0x29e = 0xf9b220(c, 9), +0x2a2 = c vf+0x58 (both 0
without). Clip setup 0x121c520. With +0x29d 0xf1be40([cache+0xa8], path entity). 0x28cb150(graph, 0). Target
`Mul(+0x1a0, basis 0x121cd20)`, translation `(t + +0x1e0) + +0x138` per component. Local delta from the actor
position through the inverse (0x3b4cd0) of the actor rotation, `lx = (dy*i10 + dx*i00) + dz*i20`, `lz` the same
with column 2; graph variable 0xb9381d66 = `Sat((Atan2(lx, lz) + pi) * 1/(2pi))`. AnimGraph_Request(anim, -1),
warper 0x32d1340(p+0x1fc, actor, clip, 0, 0), 0x28ce590(graph, +0x2cc). +0x29a = 0 when +0x2a2.
SetProcFlags(1), 0x119e8f0(1, 1, 1), +0x2a1 = 0, callback 0x29b9ef0, event 0x632ba14b.

### Clip setup 0x121c520

Clip of `0x28ce180(graph, &h, anim, 0)`; nothing without one. EntityConfig over the clip: +0x2b8 reswing
0xc2b52c3b time (StartWebLineEvent +0x138 / +0x164 to +0x12c / +0x130), +0x2bc event 0x430d2232, both 1e30 when
negative; +0x2c4 clip +0x400; +0x2a8 0x4ca735f3, +0x2b4 = 0, +0x2a4 0x3425fd39, +0x2b0 0x2bb08463, +0x2ac =
`max(+0x2b0, e)` with `e` event 0xafea2dde, else +0x2b0, else the clip length (each taken when >= 0). +0x160 and
+0x1a0 identity. When +0x2b0 > 1e-4 (or NaN): with +0x1ec, sample bone 0xbc899af4 at 0 (0x28da300) into +0x160,
+0x1a0 = Inverse, +0x1e0 = `(0, actor y - target y, 0)`; then sample at +0x2b0 and invert again. Else +0x2b0 = -1.
+0x2c0 = RobustLength of the root motion (0x28cbd40 out+0x14). +0x2cc = global 0x99e7f98 (1); with +0x2d4:
`d = Distance(target, actor)`, `r = d >= 1e-4 ? +0x2c0/d : 2`, `+0x2cc = min(max(1 - (1 - r)*0.5, 0.6), 1) *
+0x2c8`.

### Target basis 0x121cd20 and world target 0x121cc80

`M = Basis(point ledge+4, dir ledge+0x10, up)`. With +0x2a2 and the path component: its vf+0x60 moves point and
direction, result `Basis(point', dir')`. Else with +0x29f: point `M * +0x148 + point` and direction `M * +0x154`.
Else the cached xz direction +0x1f0 (filled when all three are zero, NaN counting as zero): `(dx, dz)` = point
minus actor translation, robust length with `m = max(max(|dz|, 0), |dx|)` and true divisions; actor row 2 when
the length is below 0.05, else `(dx, 0, dz)` normalized. World target: `Mul(+0x1a0, basis)` with translation
`(x + +0x1e0) + +0x138`, `(+0x1e4 + y) + +0x13c`, `(+0x1e8 + z) + +0x140` (OnEnter inlines it as `y + +0x1e4`).

Oracle: `state_scaled_ledge_enter_oracle` (the four functions; 200k cases).

### Processor frame: batch 0x121c300, phases, tail, OnExit 0x121c130

Batch `(states, n, dt)`: per state with flags +0x25 bit 1 clear and bit 0 set, `d = dt * [p+0x18]`,
0x29ba030(p, 0xb238de0, 0, d), grab 0x121d400, then by `t = TimeInPhase`: late 0x121def0 when `t > +0x2ac`, else
early 0x121d890 when `!(t >= +0x2a4)` and not +0x2d5, else mid 0x121e530 when `t >= +0x2a4` and `!(0 >= +0x2a8)`,
else hold 0x121dcb0. Then tail 0x121e9b0 and 0x10a4a60([cache+0x240], ledge point) when present. `T` below is the
world target (`Mul(+0x1a0, basis)`, translation `(t + +0x1e0) + +0x138`), `M` the mover matrix 0x35133c0, and
every phase but late ends with hspeed +0x2d0 = `LenXZ_MaxZX(step) / dt`.

- Grab (dt unused): nothing once +0x144. With sweeps ready (0x2beead0): when sweep 0 has no result and sweep 1
  has one, project its hit position minus `B.r3` onto `B.r2` (`s = dot/q` when `1e-15 < |q|`, else 0) into
  +0x138, zeroed when the projection points forward; +0x144 = 1. Else issue two capsule sweeps (0x2c00900,
  radius 0.05, or 0.5 with +0x145) from 0.5 up above `r3 - k*r2` (k 0.5, or 0.75 with +0x145) down to `radius`
  below it, and from there to `r3 + 0.1*r2` lowered by `radius`; handles into +0x118 / +0x11c.
- Early: move toward `T` with the root step's xz length (`LenXZ_MaxXZ`), y offset by the accumulated root
  y +0x2b4; zero distance (`q < 1e-15`) moves by `(L, 0, 0)`. Facing: `M.r2` below distance 0.5, else the xz
  direction to the target (`NormXZ_MaxZ0X`).
- Hold: warp frame (+0x1fc) = `Basis(M.r3, T.r2, M.r1)` with HasFrame; 0x32d21a0(warp, pos, dir, T.r3, T.r2,
  +0x2ac, dt); step `pos - M.r3`, facing `dir`.
- Mid: progress fraction `root step xz / remaining xz` (0x28ccbe0; 1 below 0.001) toward `T`; y accumulates the
  root y until layer time reaches +0x2a8, then decays by `|min(step y, 0)| / |min(remaining y, 0)|`, floored at 0.
- Late: root delta 0x28cbd60(+0x2ac, now) through `T`'s rotation; with +0x2d7 and hspeed > 0 its xz length
  becomes `hspeed * (now - +0x2ac)`; facing `Rotate(T.r2, q)`. When the layer is done the xz step is scaled by
  `dt / ((phase - previous) * duration)` of the clip instance; +0x2a1 zeroes the y step.
- Tail: after +0x2b8 spawn effects (types 0, 1, 3 the first, types 2, 3 the second) and move them to the ledge
  point; after +0x2bc stop them (or clear slot 0 when empty) and set both times to 1e30.
- OnExit: 0x12183f0, mover bits (+0x154 bit 0, +0x77c bits 5 and 7), stop the effects when slot 0 is live and
  the effect system exists, `[cache+0xa8]` vf+0x58(0x80000) with +0x29d, 0x109d720 tick, event 0x4e13b3de.

Oracle: `state_scaled_ledge_frame_oracle` (the eight functions; 100k cases, 2.4M checks; exact-boundary
generators for distance 0, distance 0.5 and squared distance 1e-15).

### Drivers: Local 0xb2390e0 and JumpLocal 0xb238fe0

Driver fields (header has the full list): +0x140 ledge ref (`[cache+0x278]+0x48`), +0x148 entity id, +0x14c t,
+0x150 / +0x154 land sweeps, +0x158 vault point, +0x164 exit anim, +0x168 anim, +0x16c land distance, +0x170 exit
time (-1 until read, 1e30 without the event), +0x174 camera curve, +0x178 camera start, flags +0x184..+0x18d, Jump +0x190.

- OnEnter 0x121f490 (Jump 0x121ee30 adds +0x190 = data +0x6c): base 0x1218fe0, request fields, path flag 9 into
  +0x185, camera +0xd0 |= 0xa0, camera mode 3 (+0x18a, start = camera +0x1f0, 0x1061090) or 1, land sweeps 0xffff,
  camera blend done when beam and path component +0x78 bit 7; +0x18a registers the camera motion callback 0x1220820.
- Batch A 0x1220630 / 0x121f100 (flags +0x25 as the processor): 0x1219370 with `dt * [d+0x18]`; first frame reads
  event 0x3bff28c9 into +0x170 (1e30 when negative). Beam: vf20 0x1220520 camera blend once layer time reaches
  `max(min(exit, duration) - 0.5, 0.05)`, rate `clamp(0.5 / left, 0.2, 1)` (1 below 0.001 left). Else land read
  0x1220ba0 (vault = target basis r3 or the forward-probe hit projected onto the ledge plane; distance = xz length
  to the second hit, 10 without) and land probe 0x1220840 (two sweeps of radius 0.1 from the clip's root at proc +0x2ac in
  the target basis: down 0.5 / -4 at 0.65 ahead along basis r2, or 0.1 with proc +0x2a1, and forward 10 at +1). Batch B 0x1220750 /
  0x121f170: 0x12193c0.
- OnExit 0x121f740: 0x1219040, camera exit, release the camera curve when its high byte is set.
- CheckTransitions 0x121f7b0 once the layer is done or layer time >= exit time. Beam: BeamIdle 0xb237840 (timed
  when exit != 1e30, NaN counts as timed; untimed anim = exit anim or 0xfbb8c77e), Fall without the path
  component. Path flag 9: WallRun or Fall. Else with `dyA = ledge y - actor y`, `dyS = ledge y - vault y`: the
  over path when (path component and not +0x186: +0x187 or flag 5 and (not flag 4 or not indoor)) or (no
  component and not +0x186), or when `dyS > 1.5` and `dyA < 0.2`; ScaledAnimToLedge 0xaa2ce4b5 facing the actor
  when `dyS > 1.5` and `dyA > 0.2`; else LedgeVault 0xb2388e0 at the vault point. Over path: SprintMount (low,
  sprint), JumpDown (`dyS > 1.5`, low), else JumpOverLedge 0xb2475b0 with the ledge jump 0xf3ba60(7, max(h, 0)),
  hspeed 8 when sprint and `!(8 >= land distance)` (NaN boosts), direction -normal; then tracker release / jump
  blends `T * (0.75, 1.1)`, `T * (0.66, 0.66)`, +0x3d0 `T * 0.3`, +0x3d8 `T * 0.75`, TM +0xa88 = 2, with
  `T = |vy / gravity|`.
- Jump CheckTransitions 0x121ee60: after 0.01 s in state, 0x121f240: JumpArcSolve(0.33, 1.5, target y - actor
  y), JumpOverLedge with hspeed 5, jump gravity 22, +0x78 0.25, height 0.2, flag from the processor's ledge.
- Camera motion vf19 0x121ff90 (from the callback 0x1220820): S = camera start, T = target basis r3 (y raised to at
  least S.y unless +0x18d). Without a live curve and with +0x188 it builds one (0x2ce58f0 handle, 0x29e86d0 points)
  through the ledge point pushed out along the normal by mover radius + 0.25 at height clamp(S.y, T.y): four points
  (an extra corner at S.y) when that point is more than 0.001 from S in x or z and in front of it along the normal,
  else three. The camera goes to the actor at clip phase 1 with +0x18c, else along the curve at arc length
  `total * min(phase, 1)` (0x3108c00, 0x310f440, curve matrix), else the straight line S to T; plus proc +0x2b4 in y,
  then 0x1061090 mode 1 and 0x105f0e0(-1, 0).

Oracle: `state_scaled_ledge_driver_oracle` (14 originals; 100k cases, 8.4M checks; the port world builds request
data with the game's constructors; exact 0.2 / 1.5 height boundaries; vf19 follows LS LedgePath curves through the
exe's own arc-length code).

### TransitionLedgeGrab 0x1110150 (HTM +0x2b0)

Ported in `port/state/ledge_grab.cpp` (msm2/state_ledge_grab.h). Arguments (tm, flags, actor handle); flags bit 0
fails while TM +0x7d4 is below `0x99c181c` (0.04) and skips the ground-height and wall-run-ledge paths, bit 1
skips the grab button and the +0x7c0 bit 15 / +0x7d0 bit 1 blocks, bit 2 keeps the TM basis, bit 3 selects the
config +0x40 range, bit 4 goes to TransitionWallRunLedge.

1. NoTraversalVolume: TM +0x7fe caches `[cache+0x2f8] && 0x33ddbe0(c, 0xae930a0)` as 1 (inside, fail) or 2.
2. Grab button 0x1056720(cache, 0xd69724b0, 0.2) or the alternate entry (TM +0x802 bit 6 with stick
   `!(0.04 >= +0x7d4)`), or flags bit 1. With the stick and without bit 2 the query basis is
   BasisFromDirectionPos(TM position, TM +0x760, up).
3. LedgePathHunter query 0xf9ede0([cache+0x270], 1, q, hit): defaults 0xfa29b0, include |= 1, config
   (HeroTraversalConfig 0x107e070([cache+0x80])) +0x44 behind, +0x48 lateral, ahead = +0x38 (button) / +0x40
   (bit 3) / +0x3c (alternate), maxDy = max(+0x50, +0x4c), minDy 0.25, minDyBehind 1.5, align = cos(deg) of +0x58
   / +0x5c, fwd +0x60 / +0x64, minFacing 0.3, side/face 0.6 / 0.4 / 0.7 / 0.9, snapBehind. On a miss once more
   with maxDy = +0x54 and include |= 0x200.
4. LedgeRef from the hit (0xfa51b0), walked `radius + 0.25` each way (0xfa9000 / 0xfa90f0; on failure 0xfa54e0 by
   the remainder). With mover +0x45f and not bit 0 the ledge must be 1.2 above mover +0x380.
5. Fail on a standing ledge (0xfa9840 with radius `0x99e7a90`, 2) or when the hang test 0x10ba5a0 fails.
   Alternate entry with path flag 9 (not bit 0): TransitionWallRunLedge TM +0x610 and return its result.
6. Path flags 4 and 5 (5 wins unless 4 is set and TM +0x7ff bit 2); neither fails, as do +0x7c0 bit 18 and
   +0x7c4 bits 4 / 8.
7. Clearance (capsule radius `0.8 * radius`): in front (`ahead > -0.25 * radius`, ahead = (P - A) . side) a
   capsule from the hero at mover height to radius short of the ledge; then over the ledge (`P + reach * side`,
   1.25 up) and down onto it (`0.95 - radius` behind the edge, skipped with path +0x78 bit 19). Any hit fails.
8. Behind: probes radius 0.2 from 0.33 and 0.66 of the ledge height toward the ledge, length `max(2 len, 4)`;
   clear when either misses or the farther hit is beyond `len + 0.6`, near when the nearer hit is short of
   `len - 0.33` (len = XZ distance hero to ledge).
9. Height limit: +0x4c when path 5 and clear, else +0x50.
10. Path 5 (unless not clear with flag 4 and not bit 12): near fails; above 3.5 the Jump variant 0x8753d1dc /
    0x733000ca only when not clear, behind, and with the button or bit 1; above 2.25 or in front 0xd266076b
    (front) / 0x96c2951a (clear) / 0x95da7c6d with 0x2ac33e5c and scale; above 1.1 0x8fd9a45b / 0x8cc14d2c with
    0x2f0fd49d and scale; else 0xb6fab778 / 0xdf4d0c3b. Otherwise with flag 4 and not bit 12: above 3.0 the Jump
    variant (button or bit 1), behind the mount (TM +0x300 0x1113130 with entity id, side, point, t, flag).
11. Without the mount: [cache+0x1c0] replaces the anim with 0xe3307ec9 / 0x49a6a98c (Local); RequestTransition
    ScaledAnimToLedge (Local 0xb238de0 or Jump 0xb238ee0) with the data in the header. On success the grab is
    consumed (0x1056b90) unless the machine +0xe38 is set.

Oracle: `state_ledge_grab_oracle` (1M random states, 3M checks: result, TM, ordered calls with query, ledge refs,
capsules, mount and request data; axis-aligned cases for the exact front, 1e-15 and probe-distance boundaries).

## LedgeVault

HeroStateLedgeVault (processor ClassInfo 0xb2388e0, 0x128, vtable 0x5446188, ctor 0x1219c80, parent
HeroStateLedgePathBase 0xb2385e0) and HeroStateLedgeVaultLocal (0xb2389e0, 0x150, vtable 0x5446260, ctor 0x121a3d0,
parent HeroStateLedgePathBaseLocal 0xb2386e0). ScaledAnimToLedge's CheckTransitions requests it at the land read's
vault point when the ledge is neither high enough for the over path nor for a second ScaledAnimToLedge; on the LS
LedgePaths that is 1,840 of 2,952 `scaledledge_host` runs. Port: `port/state/ledge_vault.cpp`
(msm2/state_ledge_vault.h).

- Data 0x1219c50: LedgePath base 0x1218770, type id 0xb23895c, size 0x48, +0x3c vault point (zero by default).
- Processor OnEnter vf11 0x1219650: base 0x12182b0 (ledge ref at +0x100). Target height +0x124 = vault y, or the
  ledge point's y when all three vault components compare equal to 0 (vucomiss, so NaN counts as 0). Clip
  0x8c7f1aae when `ledge y - target > 0.5`, else 0x49a6a98c (AnimGraph_Request(graph, anim, 0, -1, 0)). +0x120 exit
  = event 0x3bff28c9, the layer 0 length when `!(>= 0)`; +0x118 = event 0xafea2dde, else +0x120; +0x11c = event
  0x3425fd39 as read. Message 0x31c7a087 to 0xbb51c20 with the actor handle.
- Processor OnExit vf13 0x1219810: base 0x12183f0, message 0xcaf0496d.
- Batch 0x12198d0 (flags +0x25 as usual, dt = dt * +0x18): 0x29ba030(p, 0xb2388e0, 0, dt). Facing = ledge normal
  * -1; B = BasisFromDirection(facing, up); step = graph +0x54c root step turned by B (`(y r1 + x r0) + z r2`).
  With t = layer 0 time: when `t > +0x11c` and `!(t - dt >= +0x118)`, step y = `dy * step.y / (step.y + rest.y)`
  with dy = target - actor y and rest = 0x28cbd60(graph, t, +0x118) out +0x14 (the clip's remaining root motion),
  or `dy * dt / (+0x118 - max(t - dt, 0))` when `|step.y + rest.y| <= 0.001`; else mover +0x77c &= ~0xa0.
  MoverStandard_Move(mover, step, facing, 0, 0).
- Driver OnEnter vf11 0x121a030: base 0x1218fe0, camera +0xd0 |= 0xa0, +0x80 = 1, +0x84 = 2, exit +0x148 = 1e30.
- Batch A 0x121a270: 0x1219370; while +0x148 compares equal to 1e30 (vucomiss: NaN too) it becomes event
  0x3bff28c9, or 10000 when that is negative. Batch B 0x121a360: 0x12193c0.
- CheckTransitions vf12 0x121a080: while layer 0 plays (+0xa0 bit 0 and not +0xa8 bit 0) nothing before
  `t >= +0x148`. Then TM +0x2a8 TransitionGroundJump(0, 0, 0, 0, 0.2), TM +0x70 Run(1, ..., 0xccf0abb4,
  0xbc424c14, 0x6c5e4010, ...); when the layer is done, Hero::Attitude [cache+0x2a8] 0xf09eb0(3.0, 0) and TM +0x68
  Idle(1, 0, 0, 0, -1, 0, 1.0, ...).
- Driver OnExit vf13 0x121a200: base 0x1219040, camera +0xd0 &= 0x5f when [cache+0x108].

Oracle: `state_ledge_vault_oracle` (1M cases, 32M checks: the eight functions' call logs, result, processor, driver,
mover and camera bytes).

## HeroStateFall processor

Ports `port/state/fall_proc.cpp` (batches and virtuals) and `port/state/fall_proc_enter.cpp` (`FallActivate`,
`FallOnEnter`, `FallOnExit`), header `port/include/msm2/state_fall_proc.h`, test `state_fall_proc`. The
processor is the HeroStateFall object at driver `+0x128` (ClassInfo 0xb244ea0, vtable 0x5454c48, 0x4e8
bytes; HeroStateJump is its parent with 0x498 bytes). It persists across Fall entries: fields that nothing
below writes keep what the previous Fall run (or another code path) left.

Order: the state machine calls vf10 (activation, 0x12dc8b0), then OnEnter 0x12d1540 in the same frame; per
frame the Fall driver batch runs batch A 0x12df410 (dt already multiplied by `+0x18`), then batch B 0x12df970;
on leaving, OnExit 0x12d1740 (vtable slot +0x68).

### Activation vf10 0x12dc8b0

HeroStateJumpBase vf10 0x12dfad0: HeroState_InitProcessor 0x119deb0 (State vf10: `+0xe8 |= 2`; `+0xf8 = 0`;
`+0xf0 = GetHeroPointerCache(actor)`; subscription 0x29b9ef0 with message key [0xba45e08], flags 0x10101),
HeroMacroState vf10 0xf1b350(`[cache+0xa8]`, 0x20), mover `+0x154 |= 0x10`. Then anim variable 0x4548da6 =
0xfc9d388b (0x28ce990), `+0xf8 |= 0x41`, `+0x474 = (+0x474 & ~4) | 3`, `+0x3b8 = 0`, `+0x450 = 0`, `+0x475 =
(+0x475 & 0xe0) | 0x20`, `+0x3bc = -1`, `+0x46c = 0`.

### OnEnter 0x12d1540

1. With data `+0x97 != -1`: tracker 0xf329f0(`[cache+0x250]`, +0x97, +0x98, +0x94 bit 3). `+0x49c` = tracker
   handle (+0x1c). Fall fields: `+0x4b4 = 0`, `+0x4b8 = +0x4bc = 0`, `+0x4d0..+0x4d3 = 0`, `+0x4a8 = -1`,
   `+0x4c0 = 1e30`, `+0x4ac = data +0x9c`, `+0x4b0 = data +0xa4`, `+0x4d4 = data +0x9c != 0`, `+0x4d5..+0x4d9
   = 0`, `+0x4c4 = 0.1`, `+0x4cc = 1e30`, `+0x4dc = 0`; `+0x4a0` = handle of component 0xb215ce0 when present.
2. HeroStateJump_OnEnter 0x12db620:
   - State::OnEnter (`+0xe8 |= 4`, `+0xe9 = data +0x21`), mover `+0x77c |= 0xa0`, `+0x154 |= 0x1000000`.
   - `+0x43c = data +0x91` (type), `+0x440 = data +0x92`; `+0x474` bit 4 cleared, bit 5 = 0xf3c960(type);
     `+0x475` bit 0 |= data +0x9a bit 0, bits 1 and 2 = data +0x94 bits 9 and 10. With bit 10: `+0x475` bit 3
     = 0x10b5220([cache+0x1d8]) and two subscriptions (keys [0xba7e748], [0xba7e750]).
   - Event 0x2903bc21 with type, subtype and three type flags; stats component 0xb1f3cd0 created when
     missing; data +0x94 bit 1: TM vf 0x828 and weapon manager vf 0xc8; TM vf 0x810 true: weapon vf 0xd8.
   - Anim: iflags on the layer entity, variables 0x6db5aa73 (table `[[0x9e9ba70]+0x20]+0x88` at data +0x98),
     0xe205dc76/0xe2320803 (data +0x94 bits 3, 4), 0xe2e03384 = data +0x30 when nonzero.
   - `+0x3b8, +0x3bc, +0x3dc, +0x3e0 = data +0x60, +0x7c, +0x58, +0x6c`; `+0x430 = data +0x34` (actor
     forward when every |component| <= 1e-4 and data +0x5c < 1e-4; normalised when |1 - len^2| > 0.002);
     `+0x40c = (0, data +0x58, 0)`; `+0x444 = +0x3e4 = max(actor y, data +0x70)`; `+0x454` = vf40(data +0x2c).
   - Entry anim request when `+0x454 != 0` and (`+0x475` bit 0 or the layer does not play it): data +0x84
     (unless 1e30) restarts layer 0 and sets variable 0x9d1aea3d; request time 1 when data +0x99 == 0 and a
     layer entity exists, else 0; `+0x450 = +0x454` when the request resolves. The request 0x28c7080 sets
     graph `+0x74` bit 5; the variable setters 0x28cebc0 (float), 0x28ce990 (int) and 0x28ceaf0 (bool)
     set bit 2 (`dev/port-state-dev5`: 0x200 -> 0x204, 0x300 -> 0x304).
   - Anim config reader 0x3256630 on the entity: `+0x3e8` = frame time, `+0x448`, `+0x44c` and `+0x46c`
     (StartWebLineEvent), `+0x3c0` (JumpPeakEvent, `+0x474` bit 6), `+0x3c4`, `+0x3ec`, `+0x3cc` (`+0x474`
     bit 7 = `+0x3cc > 0`), `+0x3c8`, `+0x3d0`, `+0x3d4`, `+0x3d8`; graph `+0x74 = (+0x74 & ~0x100) | 4`.
   - Lean: `+0x45c` = crc "Air_HeadAim" 0xc10f3dee, `+0x458` = "Air_Lean" 0x28d7c72d, `+0x3f0 = 0.5`, `+0x3f4
     = 0`, `+0x3f8 = 0`, `+0x3fc = 6`, `+0x400 = 1`, `+0x460 = -1`, `+0x464 = 0`; for type 0xb/0xc with
     subtype != 0x3e the lean continues from anim variable 0xf8d44865 and global 0xb245df8, and `+0x460`,
     `+0x464` take the tracker state; AnimStartLeansEvent sets `+0x3f8`, `+0x3fc`, `+0x400 = 0`.
   - Rate 0.001 when the entity's flags bit 2 is clear, vy >= 1e-4 and type != 0xb. Variables 0x1f45b9f2 =
     0, 0xebc4cc9b = 0; `[cache+0x2d8]+0x240 = 2`.
   - vf37 (dodge start), vf42 (camera, `+0x468`), landing predictor reset 0x1456130(`+0x108`), vf20
     (landing type 0 to `[cache+0x320]` when mover +0x460 and +0x444 <= 0x993a5ec).
   - `+0x478` = GetHeroTraversalConfig +0x1e28, `+0x488 = -1`; `+0x480 = 0` when the config handle
     does not resolve; subscription key [0xc2750c8], flags 0x10101.
3. `+0x498 = data +0x92`, `+0x4a4 = 0`, `+0x3cc = -1`; event 0xeb5bbab when data +0xa8; `+0x4c8` =
   0x3256ed0(actor, 0xde88296f); anim select 0x12d2a70(force 0, state -1); `+0xf8 |= 0x20`.

### OnExit 0x12d1740

HeroStateJump_OnExit 0x12dc930 (`next` = next ClassInfo or 0, `nd` = next TransitionData):
1. HeroStateJumpBase vf13: `[cache+0xa8]` vf 0x58 (0xf1b620)(0x20). Mover `+0x77c &= 0xefffff5f`. With
   `+0x475` bit 1: platform release 0x3533ce0 and the bit cleared.
2. Graph `+0x74 |= 0x104`. With the graph and `next`: when `next` is not a HeroStateJump 0xb245e90, is a
   0xb2464b0, or is one of 0xb2429f0, 0xb23ada0, 0xb242c00, 0xb2392e0, 0xb242f10, 0xb2547a0, the layers of
   `+0x458` and `+0x45c` are restarted (0x28cb150) and removed (0x28cae60; its listeners set graph `+0x74`
   bit 5). With `+0x475` bit 5 and `next` a HeroStateFall 0xb244ea0 whose `nd +0x2c != +0x450`: rate 0.01.
3. Sound 0x2d38590(component 0xc0db720, id of "VerticalSpeed", "Hero Jump Deinit"). `+0x475` bit 4:
   event 0x37356b17, bit cleared. vf21(`+0x3dc`, force = `next` IsA 0xb24b330). vf43: 0x105c6b0(camera,
   `+0x468`, 0.4, 3, 0) when `!(0 > +0x3d4) && 0 < +0x3d8`. 0x29ba570 on components 0xb1f3dd0, 0xb1f3ec0.
   Rope `[cache+0x2e8]`: 0x10ebec0. `+0x475` bit 3 with `next`: unless `next` IsA 0xb244ea0 with `nd +0x94`
   bit 10, 0x10b4640([cache+0x1d8]) and the bit cleared.
4. vf38 (tail call): 0x1089220([cache+0x168]) unless `next` is 0xb244c70.

Then event 0x54595073 when `+0x4d5`.

### Per frame

Batch A 0x12df410: `+0x444 = max(y, +0x444)`; `+0x3e0` fall time (0 while vy > 0); `+0x474` bit 0 clears
mover `+0x77c` bit 7 once falling; landing predictor 0x1455380 from (x, y + 0.05, z) with `+0x40c` (ground
normal part removed on the ground); `+0x3e4 = max(y - +0x354.y, 0)`; landing event 0x6bf1eef2 (`+0x474` bit
2) when falling and `+0x3a4 < 0.5`; mover `+0x77c |= 0x10000000` when falling; vf29 (anim state), vf31 (air
lean), vf30 (rate), vf33 (sound parameters), the fall-distance event 0x41cf6cbf (`+0x478` +0x30/+0x34,
`+0x475` bit 4), vf21, vf34, vf35; `+0xf8` bit 3 by type and time; `+0x474` bit 7 = phase time < `+0x3cc`.
Batch B 0x12df970: platform release with `+0x475` bit 1, vf47.

### Seeding a Fall entry: processor fields

A host that runs `FallActivate` and `FallOnEnter` on a processor must provide, before activation:

| Field | Value | Why |
|---|---|---|
| +0x0 vtable, +0x10 actor, +0x18 dt scale | 0x5454c48, the actor, 1 | constructor; +0x18 multiplies dt |
| +0x474 bit 3, +0x418 | 0 (vf34 off) | set by the message handler vf15 0x12dc5e0; nothing below clears them; vf34 reads +0x418 every frame while the bit is set |
| +0x100 | 0 to allow vf21's landing type; MSM2 leaves arbitrary bytes (0, 0x40, 0x50, 0xd0, 0xf0 at the fproc2 entries) | only vf21 writes it (1) |
| +0x475 bits 6, 7 | 0 | kept by activation and OnEnter; unused here |
| +0x480, +0x490 | 0 | both set would release a config resource (0x29d8ab0/0x29618e0, not ported: the port aborts) |
| +0x4a0 | 0 | kept when component 0xb215ce0 is missing |
| +0x474 bits 0, 1 | activation sets them | bit 0 holds mover +0x77c bit 7 until falling |

Everything else in the 0x4e8 bytes is written by activation, OnEnter or the per-frame functions before it
is read: +0xe8/+0xe9, +0xf0, +0xf8, +0x108..+0x3b7 (landing predictor, 0x1456130 then 0x1455380 each frame),
+0x3b8..+0x46b, +0x46c, +0x474 bits 2 and 4..7, +0x475 bits 0..5, +0x478, +0x488, +0x498..+0x4e7. Outside
the processor, activation and OnEnter also write mover +0x77c, +0x154, graph +0x74, `[cache+0x2d8]+0x240`
and the anim variables listed above, and read the transition data fields in `FallEnterData`.

Unrecorded branches (the port aborts or the env call has no recorded answer): config resource
subscription when `[cfg+8]` resolves (0x29d8a00), the release above, the web line in vf35 (0x3093c20,
0xaac7a0, vf36), the 0x12deef0 start and the weapon manager vf 0xd8 (0x115a8f0) in OnEnter, vf43's camera
call (0x105c6b0), 0x10b4640 and 0x29ba570 in OnExit.

Jump web line (vf35 0x12dddb0, `JumpVf35`; checked against the exe in webline_oracle "jump lines"). When phase
time reaches `+0x44c` (from the clip's StartWebLineEvent), 0xaac7a0 acquires kind 1 slot 1 with the event's
RopeConfig when `+0x470` < 0, then vf36 (+0x120) gives the far end, 0xab5290 sets it, 0x10ebbc0(0, line, 0.5)
and `+0x44c = -1`. At `+0x448`, 0x10ebec0 and `+0x448 = -1`. vf36 0x12ddf90 (17 classes): actor `[[p+0x10]]`
(identity without one) `(r1*20 + r3) + r2*5`, entity 0. HeroStateMeleeAir has that vf36 but an empty vf35
0x1243c40. vf36 0x12f3170 (JumpOverLedge, WallRunTopCrest): the platform matrix of entity `+0x498`
(0x3967b0(0x28a8970), identity when the slot is empty) times the local point `+0x49c`. Both are written by the
OverLedge processor vf11 0x12f2f90 (TopCrest vf11 0x1433d60 runs it): JumpOnEnter 0x12db620, LedgeRef_Build
(td +0x9c handle, +0xa4 t, +0xa8 flag), `+0x498` = 0x34d2e50(handle), `+0x4a8` = max(point.y - actor.y, 0)
(no processor virtual reads it), `+0x49c` = (point - M.r3) times Inverse(M) rows 0..2, then the platform attach
0x119f190 (not ported). HeroStateJump_OnExit 0x12dc930 runs 0x10ebec0 when `[cache+0x2e8]` exists.
