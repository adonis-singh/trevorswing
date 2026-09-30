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
  conditions, fills a TransitionData and calls `HeroCharacter` (cache+0x50) vtable +0x50
  `RequestState(ClassInfo*, TransitionData*)`. From inside a driver the call is
  `0x119fac0 HeroStateBaseLocal::RequestTransition(this, ClassInfo*, data)`.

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
9. `HeroCharacter->RequestState(ClassInfo HeroStateSwing 0xb24b740, data)`. On success
   `0xf4a070(hunter)` (commit to history) and `+0xb58 = 0.001f` (0x3a83126f).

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
- `arc = 0x1339930(this)` returns 0, 1 or 2 (1 = automatic release, 2 = release requested).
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

## Clock globals

| RVA | Type | Meaning | Conf |
|---|---|---|---|
| 0xc10e6e0 | double | game time (1,747 readers) | medium |
| 0xc10e6e8 | double | game frame dt (435 readers) | high |
| 0xc10e700 | double | a second frame dt used by input hold timers (254 readers) | medium |
| 0xc10e708 | int | frame counter (tested with `& 0x7f` by periodic code) | medium |
