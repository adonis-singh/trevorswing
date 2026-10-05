# Hero::HeroStateWallRunMoveLocal per-frame motion (static RE, in progress)

Binary `Spider-Man2.exe` v1.131.0.0, RVAs. `this` = `HeroStateWallRunMoveLocal` driver (size 0x478, ClassInfo
0xb25eed0, vtable 0x546d1b8, parent HeroStateWallRunLocal 0xb25d7a0). Decompilation in
`data/re/decomp/<rva>.c` (`re/decomp.sh`). Summary-level notes of the whole ability:
`docs/re/abilities/wall-run.md`. Survey spec: `re/specs/wallrun/survey.spec`.

## Per-frame order

| Phase | Batch | Instance function |
|---|---|---|
| ClassInfo +0x00 | 0x14231c0 | 0x1428000 Motion(this, dt) |
| ClassInfo +0x18 | 0x1423230 | 0x1415710 + message |
| vf12 | state machine | 0x1422150 CheckTransitions |
| vf11 / vf13 | | 0x14211e0 OnEnter / 0x1422f60 OnExit |

## Motion 0x1428000 (this, dt)

1. 0x1426cc0: local -> world for the wall-space vectors (port: `wallrun::ToWorld`; the frame is the identity
   with zero translation in every recorded call, so only `wallrun_oracle` exercises the arithmetic). Transform `M` = rows `+0x144/+0x154/+0x164`,
   translation `+0x174` (16-byte rows). Directions (no translation): `+0x304->+0x310`, `+0x350->+0x35c` (then
   `+0x35c` = Norm2(x,z) of itself, y = 0), `+0x368->+0x374`, `+0x3b0->+0x3bc`, `+0x3e0->+0x3ec`,
   `+0x240->+0x24c`, `+0x298->+0x2a4`, `+0x45c->+0x468`, `+0x280->+0x274`. Points (with translation):
   `+0x320->+0x32c`, `+0x338->+0x344`, `+0x3c8->+0x3d4`.
2. Timers: `+0x218 += (float)g_dt` (0xc10e6e8, double), `+0x220`, `+0x224`, `+0x238` count down to 0 by
   `(float)g_dt` (`x > t || t < 0 ? x - t : 0`).
3. 0x1429030 input: `kWallRun` 0x74465ea1 (or the assist path 0x1138d30/0x1138df0 on `+0x110`), action
   0x5f911068 -> `+0x2f8`; `+0x41c` released time, `+0x420`; StickWorldDirection -> `+0x3f8` dir, `+0x404`
   magnitude, `+0x408` angle; InputQueryByHash; override volume 0x145e650/0x145e600/0x145e9b0 (stick floor);
   `+0x40c` time without stick; reversal (`+0x2f9`, `+0x2f4`), back-off timer `+0x28c`/`+0x294`, camera
   matrix 0x2985240(0x149efee10), lane markup 0x33ddbe0(cache+0x2f8, 0xb262da0) / 0x146b7c0, animation
   request 0x1424b40(this, 0x2cd84374).
4. 0x1427ce0 animation stage (`+0x1d8` state value 0..5, hash `+0x1e4`, 0x1424b40 requests, 0x1427500).
5. `cfg = 0x107dd60(cache+0x80)`; actor matrix copy (`**(this+0x10)` or the identity 0x14a019980).
6. 0x1423940 speed (returns speed): stack speed-setup object (constructor 0x1fce540, destructor 0x1fce760),
   0x14249a0 fills it by blending configs 0x107c6f0 / 0x107ce90 with 0x14237c0 (`(b - a)*t + a` on the 14
   floats at +0x08..+0x40), `+0x258`
   speed, `+0x25c` target, `+0x260/+0x264/+0x268` timers, config 0x107d060(cache+0x80, +0x2f3).
7. 0x1425510 wall following: wall probe object `W = cache+0x290` (`+0x11b0` point, `+0x11e0` normal,
   `+0x11e4` normal.y, `+0x11ec`, `+0x11f0` flags, `+0x11fc/+0x11fd/+0x11fe` bytes, probe records via
   0xf50b40(W, i) i < 0x18: `+0x18` normal, `+0x28` flags, `+0x30` distance, `+0x34` valid; 0xf50990 /
   0xf50b70 scalars), SpringStep / SlerpDir / RotateVector / 0x3113950, writes the wall frame `+0x32c`,
   `+0x35c`, `+0x374`, `+0x3d4`, `+0x3ec`, velocity dir `+0x24c`; 0xf331d0(actor, ...) at the end.
8. Speed hold `+0x444` (`+0x440` timer; clears mover `+0x154` bit 0) or the side-step component check
   (0x29bea20/0x29bd860 component 0xb1f4dc0 -> 0xf65510 -> 0x28a8970, 0x1427620).
9. 0x142a110 exit flags `+0x228`, `+0x22b` (mover `+0x3f4`/`+0x45d`, contact list 0x351f060 on component
   0xc22b880, records 0x134 bytes, `+0x108`), distance from the wall frame `+0x3d4`.
10. If `!+0x228`: velocity `+0x24c * +0x258`, override volume projection (0x145e650/0x145f0e0), 0x1424d10
    (facing requests 0x28c8f30, 0x28cc750, 0x425ee0, 0x29ba820, SlerpDir), displacement `+0x468` toward the
    wall (MoveTowardsVec rate `Sat((d-0.25)*0.5714286)*7+3`), 0x14233c0 steering (0x1423c00 lane direction,
    RotateToward, FromYawNegPitch, 0x1429b30), 0x1429e50 (component 0xb1f4dc0, 0xf656a0), 0x1414020(cache),
    `+0x31c` MoveTowards rate 10, mover 0x350d190 / 0x350d2f0 / 0x350d030 with the blended velocity
    `+0x310` -> target (TimeInState*5), tracker (cache+0x108) `+0x13c..+0x148`, `+0xe64`; message with fields
    0xcb86ef8f (displacement), 0x7786b7be (`+0x21c`), 0x3b88625d (`+0x35c`), 0x8c21510c (`+0x24c`), 0xbcb74ebf
    (`+0x1ec`), 0xfaf1bd0 (`+0x1e4`), 0x557ddd2b (`+0x1f6`), 0xc6d5613e (`+0x1f0`), 0xb37847ee (facing dir,
    when 0x1424d10 set it); `+0x230 += |displacement|`, `+0x214 = 0`, `+0x2fc` timer; 0x1426590.

Local helpers in the Motion call tree (20 functions, 24.6 KB): 0x1413b90 0x1414020 0x14233c0 0x14237c0
0x1423940 0x1423c00 0x14249a0 0x1424b40 0x1424d10 0x1425510 0x1426590 0x1426cc0 0x1427500 0x1427620
0x1427ce0 0x1428000 0x1429030 0x1429b30 0x1429e50 0x142a110.

## Motion's message receiver HeroStateWallRunMove vf15 0x141fd10 (ported, port/wallrun/receive.cpp)

Motion sends the message through 0x3678bf0, which delivers it synchronously to the remote state's vf15 (`this` =
the 0x1f0-byte HeroStateWallRunMove, layout `WallRunRemote` in gen_layout.py). The params are found with
0x3093b20 and read with 0x35051c0; the order: `+0x1dc = -101.0` (0x5becae87 is never sent), 0x7786b7be into
component 0xc21b590 `+0x48` (0x28a42c0(actor, cls, 0)), normal `+0x1a8`, velocity dir `+0x1c0`, anim hash
`+0x18c`, `+0x1e1`, rate `+0x1a4`; `+0x1b4` / `+0x1cc` = normal / velocity dir through the frame rows `+0x144`
(`(y*r1.x + x*r0.x) + z*r2.x`, `(x*r0.y + y*r1.y) + z*r2.y`, `(x*r0.z + y*r1.z) + z*r2.z`); the side `+0x19c`
only when the sent value is not negative. Then 0x1420730 (graph params, clip request, rate, sound). Facing: the
sent facing (0xb37847ee) when present, else TurnAway(velocity dir, normal), replaced by -normal when an override
volume exists (0x145e650 on the actor position) and 0x145e5e0 says it faces the wall. Last,
MoverStandard_Move([cache+0xf8], &displacement, &facing, 1, 0) 0x35145b0 moves the hero.

StateValue 0x3676910 / 0x3676890 take the entity clock handle by pointer: 0x28a8970(&sv.handle).

## Receiver animation 0x1420730 (ported, port/wallrun/recv_anim.cpp, exe oracle)

Before the first clip: graph Restart(0), SetVar(0xf8d44865, 0.5). Speed = `+0x1dc` when >= -100, else |v| of the
inlined mover vf16 ((+0x2d4 - +0x3c4 - +0x304) * 1/+0x44c, max-abs scaled). Side = !(n.z*d.x - d.z*n.x > 0) for
normal n and velocity dir d; SetVarInt(0x5a9c8ddf, side) only when started or `!+0x1e3`, then SetVarInt(0xd2a5efb7,
side). The yaw 0x1413d20(d, n) goes through the volume spring (0x145e650 / 0x145ea30 give c1, c2, max, lo, hi;
defaults -2, -12, 360, -90, 90; skipped when the spring is 1e30 or NaN), t = Sat((s - lo)/(hi - lo)) (0, 0.5 or 1
when |hi - lo| <= 1e-4); a clip phase other than 1e30 replaces t once, for the first clip. SetVar(0x4c4ff823, t).
On a new or changed clip: SetVarInt(0xbcb74ebf, left) when the side changed, Request(hash, -1), then Restart when
`+0x1f6` else SetInstanceFlag 0xbcb74ebf (and 0x5a9c8ddf when `+0x1e3`), and the event WallRunOnEvent 0xd6f66c29 to the hero with
+0x138 = side. Rate = the sent rate when > 0, else clamp(speed / RootSpeed, 0.15, 1.15) on the loop clip 0x3397cc6a
and 1 on the others; SetRate, `+0x1e3 = 0`.

Graph calls behind the state's clip helpers: 0x28cc530(graph) = layer 0's root speed, |RootMotion 0x28d79e0 of
the current instance over 0..min(dur - 1e-4, 1e6)| (max-abs scaled) / dur, 0 without an instance or dur <= 1e-4;
0x28cc700 = the current layer 0 instance's rate (+0x404) or 1; 0x3673d20 TimeInPhase = LayerTime(layer)
0x28cc750; 0x3673e50 = NearEnd. RequestClip 0x1424b40 does not play the clip: 0x28ce180 probes the class
(EntityRegistry_Lookup finds the instance), length = instance +0x400, the first four 0x3bff28c9 event times
(0x3256bd0 = 0x28d7820 over the whole instance), ranges from EntityConfig_Range 0x3257000 (first event of the key
or -1) for 0x54638a5f, 0x3889fb34, 0x39f3330f, 0x4e54fa8f; 0x28cc150 releases the probe.

WallRunOnEvent 0xd6f66c29 is a reflected event type (type record .data 0x9d0b560: name 0x59b4190, hash, parent
EventBase 0xbedf127a; IsA 0x228f510 / 0x2297270). 0x2a3eea0(list 0xbb51c20, type, actor id, params) finds the type
in the list's table (+0x331e0, 0x3093b20), creates the event (0x2a3ba40, type vf+0xc8 / +0xd8), fills its
parameters (0x309fe10) and posts it to the actor. No code outside the type's own functions compares 0xd6f66c29, so
its listeners are registered by data.

## Small helpers (ported, port/wallrun/frame.cpp)

- 0x1426cc0 / 0x1426590: see step 1. Point components add the translation to one product before the final
  sum (x: `(P + Q) + (z*c.x + t.x)`, y: `(z*c.y + x*a.y) + (y*b.y + t.y)`, z: `(x*a.z + z*c.z) + (y*b.z + t.z)`);
  Ghidra shows these flattened. 0x1426590 subtracts the translation +0x174 first and does not renormalize.
- 0x14237c0(out, a, b, t): the 14-float lerp above.
- 0x1414020(cache): `cfg = 0x107dd60(cache+0x80)` = `[[cache+0x80]+0x48]+0x6c0`; returns `W[+0x1c84]` when
  `W = cache+0x290` is set, else `max(cfg+0xb4 - (cfg+0xb0 - mover+0x78), 0)`.
- 0x1413b90(out, a, b): `side` = `(-b.z, 0, b.x)` if `b.x*a.z + (-b.z)*a.x >= 0`, else `(b.z, 0, -b.x)`;
  basis = BasisFromDirection(dir (0,1,0), up = b) (`r8` is passed through; Ghidra drops it);
  `t = Sat(|Atan2(a.r0, a.r2)*57.295776| * 0.011111111)`; returns SlerpDir(-b, side, t).

## Lane direction 0x1423c00(out, actor, &this+0x35c, angle this+0x408, this+0x2f3, flag)

Components 0xb220220, 0xb21fd70 (vf+0x80), 0xc20f1e0, the lane markup and 0x3967b0; slerps by angle bands at
15/80/100 degrees and 10/65/150/165 degrees. 0x1429b30: component 0xb1f4dc0 values 0xf65690 (+0x36c) and
0xf65680 (+0x370), volume angle 0x145e3e0, RotateAxisAngle.

## Activation vf10 0x1420fe0(this) and 0x141faa0 (ported, port/wallrun/enter.cpp, receive.cpp, exe oracle)

The state machine calls vf10 each time the state becomes active, before OnEnter; the driver object persists across
entries, so this is where its per-entry fields are reset. Base HeroStateLocal_InitDriver 0x119f2a0 (State_Activate
0x3673aa0: +0xe8 |= 2; +0x100 = 0; message ids +0xf0/+0xf8; hero cache +0x128 and its +0x110..+0x130; +0x138 = 0),
then the move's message ids, about 50 stores: +0x228 dword = 0x10000 (exit 0, dist_check 0, f22a 1), +0x270 = 0.7,
+0x290 = 100, +0x31c and +0x1fc = 1e30, +0x1ec = -1, +0x214 = 1, the clip ranges (-1, 0.25, -1), the rest 0. The
anim state value +0x1d8 gets time source 8 with the actor's entity handle (0x29ba730) and is set to 0
(0x3676910). Last, mover +0x154 bit 18 is moved into +0x459 (OnExit sets it back).

The processor HeroStateWallRunMove vf10 0x141faa0 (port/wallrun/receive.cpp ActivateRemote, exe oracle): base
0x1413780 (HeroState_InitProcessor 0x119deb0: State_Activate, +0xf8 = 0, cache +0xf0, message handler 0x29b9ef0;
+0xf8 |= 1; HeroMacroState [cache+0xa8] vf+0x50(4); +0x100 = 0; identity Mat4 at +0x104 and +0x144), then actor
component flag 0x35206b0(actor, 1), speed 1, f1dc -101, anim_started/f1f6/f1e3 0, spring 1e30 (velocity 0), rate -1,
anim_cur = anim_hash = the first dword of the graph's current instance (0x28d2480 + 0x28b6720; 0 without one),
side_cur = side_left = graph int 0xbcb74ebf (0x28d2a10 mode 0), clip_phase 1e30, anim_first 0, then
0xf12750(actor, 0, 1, -1) and the mover's 0x3512ef0. The other wall run states' vf10s are the bases (driver
0x119f2a0, processor 0x1413780 or 0x119deb0); TopMount's driver 0x1218fb0 adds +0x140 = [cache+0x278]+0x48.

## OnEnter 0x14211e0(this, request) (ported, port/wallrun/enter.cpp)

The request is WallRunEnterRequest (0x78 bytes, layout in port/wallrun/gen_layout.py): wall ref +0x24, point
+0x2c, normal +0x38, vel_dir +0x44, time, speed, min_speed, anim fields, selectors, flatten +0x6f, reverse +0x70.

- Base 0x1414180: state flags |= 4, +0xe9/+0x100 = request+0x21, base input 0x1414470 (cache action 0x74465ea1
  held, stick in world space with a null angle), HeroAbilityLock [cache+0x60] IndexLockComponent::vf10 0x33cf040
  (1, 3, 0.0f), camera enter flags, wall handle 0x34d2e50(ref) at +0x140, wall frame 0x14142d0, ToWorld,
  probe 0xf55f30(point, normal, 0), [cache+0x2d8] enter 0xf1ec40.
- Wall frame 0x14142d0: the handle's transform with rows 0..2 divided by the scale (0 for scale <= 0), row 3
  kept; identity without a transform. to_local is its general inverse.
- Velocity: manager velocity 0x10ba910 (+0xd24) when there is one, then the request copies, cfg_sel0 =
  assistant selector 0x11389b0, reverse_time 2.0 when requested, ToWorld again, mover velocity vf+0x80 (0x350f0e0)
  into +0x2a4.
- Entry speed: request speed when > 0; else, running up (vel_dir.y > 0.5), the upward speed plus the speed into
  the wall (scale cfg+0x98) blended by cfg+0x9c toward the horizontal speed; else the horizontal velocity with its
  part along the wall normal scaled by a ramp of its angle to vel_dir (cfg+0xa0..0xac). Floor: request min_speed.
- Impact sound 0x29ba730/0x2a3eea0 when wall info +0x128 < 0.05 and (|mover velocity| > 12 or f2f0).
- Normal flattened to XZ; local normal from the actor's row 2 when it is not finite. Then Input(0), SpeedSetup,
  speed target/ramp/hold; the point moves along the normal by clamp(dist, 0.33 fb0, fb0); horizontal disp with
  its part against the normal removed; probe 0xf55f30(point, normal, disp); [cache+0x2d8] mode 0x29ba730 path;
  camera 0x105e290 / HeroCameraManager vf+0x80 into enter_cam (+0x2b0).
- HeadOn 0x14245e0: vel_dir.y <= 0.8, |mover velocity| >= 12 unless f2f0, camera forward against the normal and
  l398/l3a4 all below -0.5, horizontal velocity >= 0.1 and against all three below -0.5. Sets f2fc = 0.6, f300,
  camera e64 0x1060790.
- Wall info +0x3bc (from normal, vel_dir) < 0.2 sets timer220 = 0.75, timer224 = 0.2. The ability lock is taken
  again at the end.

## CheckTransitions 0x1422150(this) (ported, port/wallrun/transitions.cpp)

Returns true when it left the state. tm = HeroTransitionManager `[this+0x110]` (vtable 0x542ebe0); the
transitions are its slots (WallRunExits in wallrun.h lists slot, RVA and arguments). "Leave" below sets
exit_blend (+0x270) = 0 before returning true.

1. locked = 0x1138980 (tm +0x7ff bit 5), up_half = vel_dir.y > 0.5. base_ok is false when f2f2 is clear, the anim
   stage is 1 or 4 and TimeInPhase < anim_range3.
2. Probe collection 0xf4fd90 (W+0x11b0..+0x1240); top = W+0x1224 - Position.y when vel_dir.y > 0.71, W+0x1240
   and no side step; near_top = top < 2.5.
3. Over-the-top check (top_exit): (TimeInState > 0.4 and a fresh stick, or near_top), timer238 and reverse_time
   below 1e-4; f22a or sets dist_check. The volume up speed (0x145f0e0) > 0 cancels it.
4. Mover velocity with platform; Swim +0x700 when vel_dir.y < -1e-4; WallRunJump +0x5e8 (Leave).
5. If base_ok: lane jump driver vf+0xb8 0x1414990, dodge vf+0xc0 0x1414cb0, Leap +0x5d0 when up_half (Leave),
   PointLaunch +0x400.
6. Vent +0x3f8(4 * normal) and Jump +0x2c0(.., 0, 0) when base_ok (exit_blend 0.4, jump_exit +0x22d = 1);
   AnimToVaultable +0x618.
7. dist_check: within 0.5 s, tm +0x7c0 bit 25 clear and HeadOn: corner hook request (0xb25d9a0, ctor 0x1415c90,
   point/dir/vel_dir/camera XZ, f54 = 15; Leave). CornerSling +0x5d8 (vel_dir.y < 0.8, no action latch, mid =
   world mean of l398/l3a4; Leave), else Jump(1, 0) with exit_blend 0.15.
8. Unlocked: Run +0x70 / Idle +0x68 when not up_half, mover +0x6e0 < 0.2 and TimeInState > 0.1; slot +0x7a0(w374).
9. TopMount +0x5f0 (low = top < 6, exit_blend 0.15), ToLedge +0x5f8, AnimToWallRun +0x630, FallReact +0x638
   (Leave), Tunnel +0x450. On the ledge path the ledge check 0x1427930, then f234 += dt; else f234 = 0.
10. Jump off: tap (jump button 0x1138710 when base_ok), timers (timer224 and release_time > 1e-4), long_run
    (f234 > 0.2), or exit; Jump(1, !timers && !strong); the tap is consumed 0x11396c0; exit_blend 0.66 for a
    tap, else 0.4.
11. YankCollectible +0x250, WallRunMove +0x5e0(run_dist).
12. top_exit: probe again; valid with flags 0x80, the ledge within 1.25 of the wall plane and all three slots
    within 2: HeroStateWallRunIdle request (0xb25df00, ctor 0x1417d70; 0x14140a0/0x1417eb0 convert point, normal and
    vel_dir to the wall entity's space; point at Position.y; Leave).
13. Portal: HeroTraversalTargeting (0xb223dd0) with +0x15040 set and a target 0x1148a40([cache+0x258]):
    HeroStateEnterPortal request (0xb232b60, ctor 0x11d3400; Leave).

## OnExit 0x1422f60(this, next) (ported, port/wallrun/onexit.cpp)

Base 0x1414280: HeroStateBaseLocal::OnExit 0x119f330, HeroAbilityLock [cache+0x60] vf+0x58(1, 3), [cache+0x2d8]
0xf20c50 (+0x24c decremented down to 0). Then [cache+0xd8]+0x870 = 0; mover +0x154 |= 0x40000 when +0x459 (the
activation vf10 0x1420fe0 saved that bit there), &= ~1; 0x14156a0 = [cache+0xf0] vf+0x70(4.0); the ability unlock
again; HeroCameraManager +0xd0 &= 0x5f, +0x13c..+0x148 = 0, 0x1060790(c, zero), +0xe64 = 0 when f300;
tracker HTT_SetJumpBlend(exit_blend, exit_blend) when exit_blend > 1e-4, and with jump_exit the release blend
(1, 1), +0x3d0 = 1, +0x3d8 = 1; the exit sound 0x9d2744ef when exit_contact and next != null. The driver is not
written.

## Batch 0x1423230(drivers, count, dt) (ported, port/wallrun/frame.cpp Batch)

Per driver with +0x25 bit 0 set and bit 1 clear: vf19 0x1423160 (0x14142d0 wall frame, then the same transforms
as 0x1426cc0; its dt * +0x18 argument is unused). After TimeInState > 0.005: since = 0x3678de0 (now - +0x108 in
double, 1e6 when +0x108 is -1); when since > [0x99e8388] (0.1), the refresh message [this+0xf0]: 0x3678d40 sets
0xe3c752bb = since (0.05 when since > 100), 0x7786b7be = f21c, 0x3678e20 sends it and sets +0x108 = now.

## TransitionWallRun 0x1127070(tm, flags, dir, anim, min_speed) (ported, port/wallrun/entry.cpp)

HTM slot +0x5c8. Interface: msm2/wallrun_entry.h (WallRunEntryInput = the HTM fields, WallRunEntryCalls = the
engine calls). Flag bits: 0 skips the angle gates and the 0xa40 stamp, 1 forces the up direction (0,1,0), 3 (or
bit 7, or 0xf31010(actor)) requires up.y >= 0.95, 8 swing (config 0x107e1f0, ValidateWallRunPositionForSwing
0x113e080 when the wall faces the motion, th > 0.9), 9 from a crawl (HeroStateWallCrawlToWallRun 0xb25cda0,
record test, no reject), 10 no angle reject, 12 anim 0xe01a3c5e at 0.45, 13 never, 14 keeps the jump button,
15 wingsuit (config 0x107e200, direction projected off the actor forward when it points back, mover +0x6e0 >=
0.35), 16 requires the actor side axis within 60 degrees of the wall plane, 17 passed to the attach test, 18
skips the gates. Returns 0 at once on tm +0x7c0 bit 22, and from a crawl while +0x7d4 < [0x99c1820] (0.02).

1. AttachTest 0xf60490(hunter, &P, &N, &handle, dir, vel, 3.0, b17) with dir = override or tm +0x784, vel =
   override or tm +0x7a8. v = mover vf+0x80(1), then the hunter getter 0xf5f170(hunter, &v) replaces it with
   the hunter's dir2 while its useDir is set; hdir = (x, 0, z) normalize of v (tm +0x784 when all zero or NaN),
   hspeed its horizontal length. The direction (override, hdir while +0x7d4 < 0.05 and not bit 0, else +0x784)
   is likewise replaced by the hunter's dirOverride through 0xf5f140 while useDir is set.
2. Angles: a1 = angle(dir, -N), a2 = angle(dir, tw) (tw = horizontal way to P, +0x700 under 1 mm), ahn =
   acosf(|dot(-N, hdir)|), dist = |dot(N, P - pos)|. Reject when a1 > c30 or a2 > c34, unless the head-on case
   (velocity into the wall > c44, dot(tw, hdir) > cos(c48), dist < c4c) under bit 8. From a crawl: no reject,
   but any of the 8 records 0xf58b20([cache+0x298], i) with byte +0x226 within 0.5 m horizontally and 0..2 m
   above pos blocks.
3. Distance gate (not bit 18): ramps r1 (ahn over c38..c3c), pw = powf((1 - Sat((hspeed - 1)/2))*r1 + 1 - r1,
   c40), r2 (hspeed over c50..c54); the limit is the bilinear mix of the 4 pairs c60..c7c (r2 within a pair, pw
   between pairs) and then over the camera's dot with -N.
4. Entry up direction U: blends (SlerpDir) of the velocity along the wall plane with its horizontal part, up
   and the camera angle (35..65 degrees), then toward up by nh/dn/hlen ramps; side-on entries (a1 > 45) lean
   it to the wall side axis (-N.z, 0, N.x) or its negative by the side of dir, hdir and the camera. Lane
   0x1423c00(out, actor, &N, +0x7e0, +0x7ff bit 2, 1) replaces it while +0x7d4 >= [0x99c181c] (0.04) with a
   lane markup [cache+0x2f8] or from a crawl; then bit 1, then +0xb04 when +0xb10 is not <= 0.
5. Unless bit 0: tm +0xa40 = u32 [0xc10e708]. Volume 0x145e650(tm+0x710) / 0x145e600 must allow the run unless
   +0x802 bit 7, bit 0 or bit 18. Request: crawl 0x140bef0 / 0x14140a0 / 0x140cf70 (the result is returned);
   else 0x14204d0, 0x14140a0, 0x14206e0, fields +0x5c anim, +0x64 max(+0xb10, min_speed) (at least 1 for the
   wingsuit while +0x7d4 < 0.04), +0x68 !bit 4, +0x69 bit 5, +0x6b bit 11, +0x6c bit 9, +0x6d bit 8, +0x70 bit
   15; on success HeroButtonCache_Consume([tm+0x60], 0xd69724b0, 0, 0, 0) unless bit 14 or [tm+0x50]+0xe38.

From the ground the wall run does not go through 0x1127070: Idle, Run and JumpLand call the ground wall engage
0x112b6c0, whose vf201 0x112b700 builds the same request (0x14204d0, 0x14140a0, 0x14206e0, +0x68 = 1, +0x6b = 1)
from its own attach test (docs/re/abilities/wall-crawl.md, Entry; port msm2::wallcrawl::GroundWallRun).

## ValidateWallRunPositionForSwing 0x113e080(tm, &P, &N, &v) (ported, port/wallrun/entry.cpp)

TransitionWallRun's swing gate (bit 8, th > 0.9). Returns 1 unless the current state (0x29bd7b0 of
[0x36742d0([tm+0x50]) +0x1c]) IsA HeroStateSwing (0xb24b850). With A = its Swing_WorldAttachA 0x1339490:
1. rope = |A - (tm+0x710 + (0, 0.5, 0))|, wall = |A - (P + N)| (both scaled by the max component; wall 0 when
   that is 0), h = (v.x, 0, v.z) normalized when its max component is > 0. turn = clamp(AngleBetween(h, -N) *
   2.291831 - 0.79999995, 0, 1) * 25 (0 below 20 degrees, 25 from 45). Returns 0 unless turn + 20 (+ rope when
   the anchor is not at the chest) >= wall, NaN included. With P from the attach test (3 m) this only fails for
   anchors far behind the hero.
2. Returns 1 without a LedgePathHunter [[tm+0x658]+0x270]. Query (0xfa29b0, BasisFromDirectionPos(the hero
   projected on the wall plane + N, -N, up), include |= 1, maxAhead 2, maxBehind 1.5, maxLateral 0.5, maxDy 3.5,
   align 0.7/0.7, keepT) on list 1; none: 1. From its LedgeRef (point p, side s), a 0.25 m sweep (query 0xf
   without the actor) from p + (0, 1, 0) + s to p + (0, 1, 0) - 8 s: 1 when it hits with (hit - p) . s >= -3,
   else 0. So from a swing, no wall run up into a ledge within 3.5 m whose top is open for 3 m behind the edge
   (wallrun_host: a 7 m roof edge declines it, a wall 2 m behind the edge lets it start).

## Lane jumps vf23 0x1414990 / vf24 0x1414cb0 (ported, port/wallrun/lane.cpp)

HeroStateWallRunBaseLocal slots +0xb8 / +0xc0, called from CheckTransitions with (&stick_dir +0x3f8, &point
+0x32c, &normal +0x35c). tm = [driver+0x110], buttons = [[driver+0x128]+0x68].

- Lane jump 0x1414990: false with tm +0x7c0 bit 10 or 14. Override volume 0x145e650(actor position 0x29ba760);
  0x113df60(tm) (result unused). Shape [[vol+0x10]] is read as a box without a type check (type byte +0x5f
  must be 2, otherwise the game reads address 0x50): matrix +0x00, half width +0x50. dot = row0 . stick,
  lx = row0 . (P - row3). Edge = sign(dot) == sign(lx) (sign: 0 <= v ? 1 : -1) and
  |dot| * 0.75 + 0.5 > |half width - |lx||. Needs (Pressed(0x5f911068, 0.2) or edge) and (|dot| >= 0.5 or edge).
  Neighbour lane handle vol +0x4c when dot > 0, else +0x50; entity 0x28a8970, WallRunShaftLane 0xb261ef0
  component; 0x145e760(component, &P, &a, &b). Request HeroStateWallRunLaneJump 0xb25e860 (constructor
  0x141d840): +0x2c point, +0x38 normal, +0x44 lane entity handle (0x34d2ea0), +0x4c a, +0x58 b.
- Dodge 0x1414cb0: false with bit 5. Actor matrix M = [[driver+0x10]] or the identity 0xa019980. With buttons:
  Pressed(0xd69724b0) and Pressed(0x5f911068) both evaluated, one must be set, and [cache+0x198] null or its
  +0x3a0 set. Volume 0x145e650(M row 3), 0x145e620(vol, &a, &b, &t) must be true, 0x29ba730(vol) (result
  unused), v = 0x1136cd0(tm). Request HeroStateWallRunLaneJumpDodge 0xb25e960 (constructor 0x141e5b0): +0x24
  handle 0x34d2ae0(driver+0x140), +0x2c point, +0x38 normal, +0x44 t * M row 1 + M row 3, +0x50 a, +0x54 b,
  +0x58 |v| (scaled length: m = max(max(|z|, |y|), |x|), sqrt of the squares of v/m times m, 0 unless m > 0).

## TryWallCrawlTransition 0x1427930(this) (ported, port/wallrun/tocrawl.cpp)

CheckTransitions' LedgeCheck. L = wall probe ledge point 0xf509c0(W, &L) (false: no transition), A = actor
position. Needs (L - A) . normal(+0x35c) >= -1.75 (NaN fails). Collision filter on the stack (0x2bcdee0 kind 3,
actor excluded); side s = (n.x, 0, -n.z) normalized (scale m = max(|n.z|, max(|n.x|, 0)), unchanged unless
m > 0). Sphere sweeps 0x2c00950 radius 0.32 on world [0x9f57530] from S = +0x344 + 0.62 n to E = L + 0.62 n: a hit
fails; otherwise sweeps shifted by +-0.33 (s.z, 0, s.x) fail only when both hit. Then L.y = max(actor y + 0.75,
L.y) (second position call) and [tm] vf+0x520 0x1123280(tm, &L, &+0x374, +0x140 handle, &+0x24c vel_dir)
decides. The filter destructor 0x2bd6b90 runs on every exit after the filter is built.

## TransitionJump 0x1111680(tm, &vel_dir, &normal, force, keep) (ported, port/wallrun/jump.cpp)

HeroTransitionManager vf88, the wall jump off a wall run (TryJump slot +0x2c0). Returns false, with no request,
when tm+0x7c0 bit 5 is set; when Pressed(0xd69724b0, 0.2) is false and not force; when tm+0x7ff bit 5 is set and
not force; and, when vel_dir.y > 0.5 and not force, when stick(+0x760) . normal < -0.5 or 0.02 > tm+0x7d4.

- Config: 0x107dd60 then 0x107d020 on cache+0x80 (layout `WallJumpConfig`, 0x110 bytes). v = mover vf+0x80(1),
  speed = |v| (scaled length). Request HeroStateJump data, constructor 0x12dec80 (0x9c bytes; +0x1d..+0x20,
  +0x23, +0x93, +0x9b and +0x9a bits 2..7 stay unwritten), SetType 0x12df2d0(0x14), +0x74 = 1, +0x30 =
  0x25270fc4, +0x34 jump gravity = 0xf2fcf0(actor).
- keep: gravity = max(v.y / Lerp(time_lo, time_hi, Ramp(v.y, vy_lo, vy_hi)), min_gravity); v += normal *
  min(|v.xz| * push_k, push_max).
- Otherwise 0x1136720 blends cfg rows +0x60/+0x90/+0xc0 by vel_dir.y (rows 0..1 below 0.7071, 1..2 above) into
  T[9]: speed += min(max(T4 - speed, 0), Lerp(T3, T2, Ramp(speed, T0, T1)) (x0.25 with force); v is rescaled to
  speed (to (speed, 0, 0) when |v|^2 < 1e-15); v.y += Lerp(T5, T6, b), gravity = v.y / Lerp(T7, T8, b).
  The direction is 0x1136d10(cfg, vel_dir, normal, stick79c, cam+0x740):
  side = vel_dir minus its normal part in xz, normalized; h = cam.xz normalized. Unless side or h is all zero
  (ucomiss, NaN counts as equal), when angle(side, h) > 0.01 degrees and h . normal < 0, the stick is rotated
  about h x side by (1 - Sat((ang - 12) / 18)) * ang. a = atan2(P . r0, P . r2) of the rotated stick in the
  basis of side, in degrees, negated when side.z n.x - side.x n.z < 0; r = turn_lo if a >= turn_cap, else
  Lerp(turn_lo, turn_max, Ramp(a, turn_lo, turn_hi)); the result is side rotated about up by +-r.
  The target dd = stick(+0x760), or with 0.05 > tm+0x7d4 the flattened vel_dir (vel_dir.y < 0.95) or tm+0x700;
  s = Ramp(-elevation(vel_dir) degrees, elev_lo, elev_hi), u = Norm(SlerpDir(dir, dd, s)). The horizontal speed
  goes along u scaled by Lerp(1, into_k, Ramp(max(u . normal, 0), 0.34, 1)), plus u * up_k * s.
- Animation 0xf9aa9ac0, or 0x0b978139 when speed > 16 (with force also TimeInState > 0.35) and tm+0x7d0 bit 8
  is clear, or 0x7a76da3b when vel_dir.y > 0.85.
- Platform carry 0xf3b8b0: hd = v.xz normalized, hs = |v.xz|; with a platform velocity p, hs = max(p . hd + hs,
  hs / 4) and +0x40 = p - (p . hd) hd (the two dot products sum in different orders, which shows in NaN
  payloads); p comes from the actor's platform (0x29bd860 component, 0x29bea20, entity 0x28a8970, velocity
  0x35357e0). The data also gets the direction JumpData_SetDirection 0x12ded50(v, up), vy, hspeed, gravity and
  the animation.
- SSM vf+0x50(0xb245e90, &data); on success Consume(0xd69724b0) unless ssm+0xe38, then tm+0xb48 = 0.

## TransitionWallRunJump 0x1129240(tm, &normal, &vel_dir, speed) (ported, port/wallrun/wrjump.cpp)

HTM slot +0x5e8, CheckTransitions step 4 with (+0x35c, +0x24c, +0x258). False on tm +0x7c3 bit 0. pressed =
HeroButtonCache_Pressed(jump, clamp(tracker +0x128, 0.25, 0.5), 0, 1) (since the button went down), or tm +0xb1e.
The ledge is 0xf508b0(W): collect-all, then W+0x1b74 = contour 1's result; false unless its +0x30, and on tm +0x7ff
bit 2. ok needs vel_dir.y >= 0.4, and below 0.75 also tm +0x7d4 >= 0.05; then -dot(tm +0x76c, normal) >=
(1 - Sat((vel_dir.y - 0.4) * 2.2222221)) * 0.7. h = max(ledge y (+0x10) - tm +0x714, 0), v = vel_dir.y * speed.
- h >= clamp(1.5 v, 8, 20): with pressed, ok and the ledge's +0x31, HeroStateWallRunJump request (0xb25e260, ctor
  0x141a320; 0x14140a0 point tm +0x710, normal, entity key of [cache+0x100]+0x88; 0x141a690 velocity): a =
  max(v + 1, 20), k = 2 / ((h - (LinearStep(v, 10, 20) * 3 + 6)) / a), velocity (2k n.x, 2k n.y + a, 2k n.z),
  +0x44 anim 0x3292ba7a, +0x58 = +0x5c = 2k^2.
- else, when ok: tm +0xa44 = u32 [0xc10e708]; with pressed, TransitionWallRunTopCrest (HTM +0x608 0x1129d30,
  HeroStateWallRunTopCrest) with the ledge reference LedgeRef_Build(handle of the ledge's entity +0x00, t = f32
  +0x04, +0x08 != 0, 0) and v.

The contour searches are in port/wallprobe/contour.cpp; on the host they run over the LS LedgePaths
(msm2host/contour.cpp). HeroStateWallRunTopCrest's transition is abilities' (port/state/air_crest.cpp); the host
declines it for now.

## HeroStateWallRunJump (ported, port/wallrun/jumpstate.cpp, jumpproc.cpp; hosted in msm2host/wallrun.cpp)

Driver HeroStateWallRunJumpLocal (0x218 bytes, vtable 0x546c7f8), processor HeroStateWallRunJump (0xb25e260, 0x480
bytes, vtable 0x546c6f0). Measured order on dev/wallrun-dev7 (one jump, 26 frames):
- entry frame: wall run CheckTransitions 0x1422150 -> TransitionWallRunJump -> request 0x3676d30 -> wall run OnExit
  0x1422f60 -> driver OnEnter 0x141afb0 (vf19 twice inside) -> processor OnEnter 0x1419aa0 (vf20 twice inside) ->
  the jump's batches in the same frame.
- jump frames: driver CheckTransitions 0x141b0d0 -> batch 0x141b790 (motion 0x141ba30, the action message to the
  processor's receiver 0x1419ce0) -> processor phase A 0x141a8b0 -> processor vf20 0x1419f70 -> driver vf19
  0x141b5f0 (batch 0x141b990) -> processor vf20.
- landing frame: 0x141b0d0 -> re-entry 0x1414610 -> request 0x119fac0 -> driver OnExit 0x141b5a0 -> wall run OnEnter
  0x14211e0 -> wall run Motion and batch in the same frame. The next frame left the wall run through the top crest.

The wall probe keeps running in the jump (W valid on every frame, its wall point following the hero): 0xf56fe0
takes the basis from the processor, normal = -(+0x434 grav_dir), up = 0x141a4a0 = Norm(vel - grav_dir *
(grav_dir . vel)) (sum (gx vx + gy vy) + gz vz), offset 0. 0x3673dc0(this, 0) (InPhase in the port): true without
the actor component .data 0xba9e3a0 or when its mask +0xa0 lacks bit 0, else flag bit 0 of +0xa8; false on all 25
recorded calls. The jump's hero config (0x107dd60 +0xb0, LandOffset) is the same block as the wall run config's.

The enter request's first 0x24 bytes (with +0x21, which goes to state_e9 / driver_f100) are not written by ctor
0x141a320 (stack bytes); the host copies dev7's. The processor's clip 0x3292ba7a has ranges 0x4ca735f3 = 0.5348
and 0x85074850 = 0.9667, so neither clip length is read.

## HeroStateWallRunToLedge (ported, exe oracle)

Driver HeroStateWallRunToLedgeLocal (vtable 0x546d898; vf19 = base wall frame 0x14142d0, vf22 = re-entry 0x1414610,
no batches of its own), processor HeroStateWallRunToLedge (vtable 0x546d7c8; vf20 = base 0x1413920). The hero moves
by the clip's root motion; no ToLedge function computes a displacement. Test set: 6 entries from the wall run
(air_tricks, low_swings, swing_hang, zip_wall), exits to WallRunAnimEntry 3 and JumpOverLedge 3.
Frame order (dev/wallrun-toledge-6, hosted in this order by HostWallRun): entry frame = wall run CheckTransitions
(TransitionWallRunToLedge) -> wall run OnExit -> driver OnEnter -> processor OnEnter -> update -> event; then
CheckTransitions -> update -> event each frame; exit frame = CheckTransitions -> driver OnExit -> processor OnExit ->
the next state's OnEnter. The entry needs contour 2, a ledge 1..8 m above the hero and at most 0.1 m beyond its
plane, so it is an overhang exit (clip wall_run_up_tooverhang); a plain roof edge never takes it.

- 0x1431c60(proc, &out) ledge frame: out = actor matrix (identity 0x14a019980 without one); entity
  0x28a8970(&proc +0x188); without it, out stays. LedgePath component (ClassInfo 0xb1f8b70) and [entity] with kind
  +0x5f == 4; without both, out = [entity] (identity when null). Else P = 0x310f440(x+0x80, t = proc +0x18c)
  through x's rows (x row0 * p.x + row1 * p.y + row2 * p.z + row3, sums ((r0 x + r1 y) + (r2 z + r3))), T =
  0x310f410(x+0x80, t) rotated by x, negated when proc +0x190; T's XZ normalized (y = 0, max-abs scaling then
  1/sqrt((0 + x^2) + z^2)), dir = (z, 0, -x) normalized the same way, out = BasisFromDirectionPos 0x311dad0(P,
  dir, up (0, 1, 0)).
- Processor OnEnter 0x1431470(proc, q): base 0x1413870; proc +0x188 = 0x34d2e50(&q +0x48), +0x18c = q +0x50 (t),
  +0x190 = q +0x54 (flag); AnimGraph_Request 0x28c7080(graph [cache+0x50], &h, q +0x44, 0, -1, 0); 0xf331d0(actor,
  &q +0x38, &(0, 1, 0), null); mover [cache+0xf8] +0x154 |= 1; clip = registry 0xba9da60 of Handle_Get(graph
  +0x70); land = EntityConfig_Range(actor, clip, 0xafea2dde), 0.15 when < 0 -> +0x194; L = 0x1431c60, Linv =
  Mat4_Inverse 0x3118560(L); R = 0x28da300(clip, &R, actor transform when [actor] +0x5f == 0 else null, land,
  bone 0xbc899af4, 0x2af4760()); M = Mul(InverseRigid(R), L), +0x198..+0x1d7 = Mul(M, Linv) (Mat4_Mul 0x31151c0,
  this = left); 0x28cbdd0(graph, clip, &m, 0, land) root motion over [0, land]; rate = m.trans.y (+0x18) /
  (M.row3.y - actor y), clamped to [0.8, 1.5] (NaN gives 0.8), 0x28ce590(graph, rate, 0).
- 0x1431b00(proc, &out, t) pose at clip time t: A = Mul(+0x198, L); r = 0x28cbd60(graph, &r, +0x194, t); position
  = r.trans through A, direction RotateVector(A row 2, r.rot), out = BasisFromDirectionPos(.., up (0, 1, 0)).
- Processor OnExit 0x1431710: base 0x14138d0, mover +0x154 &= ~1.
- Driver OnEnter 0x14325b0(d, q): base 0x1414180; +0x20c = 0x34d2e50(&q +0x48), +0x228 = q +0x50, +0x22c = q
  +0x54, +0x230 = 1e30 (0x7149f2ca), +0x1ec = 0, u16 +0x23d = 0x100; +0x210..+0x218 = camera vf+0x120 +0x30..+0x38,
  +0x21c..+0x224 = that point minus +0x174.. in the wall frame (rows +0x184 / +0x194 / +0x1a4); 0x14155f0(d, q
  +0x38 normal in the wall frame) (HeroMoverManager feet 0x350d190 / 0x350d2f0 / 0x350d030 with the normal times
  0x1414020); event callback 0x1432ec0 registered (0x29b9ef0, type .data 0xba5b4d0, flags 0x10101).
- Event 0x1432ec0 -> 0x1432ed0(d, value +0x138): camera hint only (0x1061090, HeroCameraManager +0x13c..+0x148 =
  -0.3 * ..., +0x210..+0x224 refreshed); the target lerps by min(value / max(min(+0x230, AnimLength) + 0.07 -
  AnimTime, 0), 1) when that is above 0.001.
- Driver CheckTransitions 0x1432800: L of the processor; while the graph's [+0xa0] bit 0 is set, [+0xa8] bit 0
  clear and AnimTime < +0x230: false. Then in order: TransitionAnimToVaultable (HTM +0x618)(actor position,
  -L row 2, &+0x140, up); with +0x1ec, HeroStateWallRunAnimEntry (0xb25d0a0) request (ctor 0x140ee00, 0x14140a0
  point +0x1f4, normal +0x200, handle +0x1f0, +0x44 = 0x2b2ad57); else TransitionJumpOverLedge (HTM +0x600)(15,
  handle, t, flag of +0x20c/+0x228/+0x22c, or +0x234/+0x238/+0x23c when +0x23d, anim 0xb0dc9441); else Fall (HTM
  +0xb0)(zero, 1, 0).
- Driver OnExit 0x1432a30: base 0x1414280; HeroCameraManager +0x13c..+0x147 = 0; tail 0x14156a0(d, 4.0).
- Request 0x58 bytes (ctor 0x1431860 on 0x1413b30 on 0x119e0f0 on TransitionData_InitBase 0x3674cd0; ported as
  NewToLedgeRequest): +0 type (u32 global 0xb25f73c), +4 0x58, everything else zero except +0x40 = 1.0 (normal
  (0, 0, 1)); +0x1d..+0x20, +0x23, +0x55..+0x57 not written. TransitionWallRunToLedge 0x1129840(tm, &normal,
  &vel_dir) (ported): 0xf509a0(W) = collect-all 0xf4fd90, then &W->contour[2].result (+0x1c3c; the null test
  after it is dead); needs its ok (+0x30) and !(0.7 > vel_dir.y); +0x38 normal, +0x44 0xd26af11c, +0x48
  EntityHandle_FromEntity(0x28a8970(&result.id)), +0x50 result +4 (t), +0x54 result +8 (flag); the wall ref +0x24
  stays 0; RequestTransition [tm+0x50] vf+0x50(0xb25f6c0, &q).
- Driver ctor 0x1432e30 (ClassInfo 0xb25f7c0, size 0x240): +0x1d8..+0x1e8 = 0xffff, +0x1f0 = +0x20c = +0x234 = 0.
- Update 0x1432ac0(drivers, count) (ClassInfo 0xb25f7c0 +0, the drivers with batch_flags bit 0 set and bit 1
  clear; ported as ToLedgeUpdate; the loop prefetches drivers[i + 1], so the array is read one past count):
  - while +0x230 == 1e30 (NaN too) it becomes 0x3256ed0(actor, 0x3bff28c9, 0), 100 when negative (NaN kept);
  - UpdateCollision 0x1433220, L = ledge frame of the processor: for ray i of the previous update (handles
    +0x1d8 + 4i), d_i = 1e30, and when Coll_GetResult gives a result whose CollResult_HitFlags(res, 0) has bit 7,
    d_i = ((p - L.r3).x * L.r2.x + (p - L.r3).y * L.r2.y) + (p - L.r3).z * L.r2.z with p = HitPosition(res, 0).
    Ray 1's result (hit or not) sets +0x1f4 HitPosition, +0x200 0x2bf1960 normal, +0x1f0 HitEntityId.
    far = max_i d_i, spread = max over i <= j of |d_i - d_j| (both maxss from 0); +0x1ec = 0 when spread > 0.5 or
    far == 1e30 (unordered too), else 1, or 2 when far > 0.2. Then, with a ray query 0x2bcdee0(&q, 3),
    0x2bd6cd0(&q, 0), 0x2bd6bc0(&q, actor), q +0x14 bit 0 cleared, 5 new rays Coll_IssueRay([0x9f57530], &h, &q,
    &from, &to, 0, 2, "UpdateCollision"): from = L.r3 - 0.75 L.r2 with y + (2.2 + 0.7 i) first, to = 5 L.r2 + from;
    0x2bd6b90(&q) after;
  - until +0x23d, with a LedgePathHunter [cache+0x270]: 0xf9ede0(hunter, 6, &q, &hit, null, 0) with q = 0xfa29b0
    and basis L with r3' = -0.5 r2 + r3 (y: (0.35 + y) - 0.5 r2.y), include |= 1, maxAhead 2, maxBehind 0,
    maxLateral 0.2, minDy 0, maxDy 5, keepT 1, flat 1. A hit sets +0x234 the entity's handle ((u16 [e+8] & 0x7ff)
    << 20 | ([e+0xc] & 0xfffff)), +0x23c hit flag, +0x238 t, +0x23d = 1.

## HeroStateWallRunIdle (ported, port/wallrun/idle.cpp, exe oracle)

The stop at the top of a wall run: the wall run's CheckTransitions requests it (0xb25df00, ctor 0x1417d70) when the
top is within 2. Never entered in the 13:06 test set, so only the exe oracle (wallrun_idle_oracle) covers it.
Driver HeroStateWallRunIdleLocal (0x248 bytes, vtable 0x546c540; vf19 0x14142d0, vf20 0x1414470, vf21 0x1414570,
vf22 0x1414610 are the base's), processor HeroStateWallRunIdle (0x190 bytes, vtable 0x546c438; vf20 base 0x1413920).
Layout in msm2/wallrun_idle.h. Request 0x50 bytes: wall ref +0x24, point +0x2c, normal +0x38, vel_dir +0x44, all in
the wall entity's frame.

- Frame 0x1418f80 / 0x1418cf0: point, normal, vel_dir and the feet offset between the wall frame (+0x1e4..) and
  world (+0x1d8..); then 0xf331d0(actor, &normal, &vel_dir, null). Each component sums its three products in its
  own order ((X + Y) + Z, (Y + X) + Z, matrix entry first in some products); the port lists them per call site.
- OnEnter 0x1417f90: base 0x1414180, the request's locals, lock_time 0.25, leave/exit_event 0, feet 0, hover 1e30;
  feet from the HeroMoverManager [cache+0xf0] (0x10ba910, then +0xd24) when there is one; the frame; vel_dir =
  the flattened (-n.z, n.x) signed along the old vel_dir when 0.7 > vel_dir.y, else (0, 1, 0); descriptors
  "HeroStateWallRunIdleAction" (+0xf8) and "HeroStateWallRunIdleUpdate" (+0xf0).
- Motion 0x1419350 (batch 0x1418790, dt * time_scale): the frame, vf20; leave + exit_event when the mover is on the
  ground for over 0.05 s or the CVCResolver (0xc22b880) has contacts; leave alone when the ground entity has a
  platform component 0xc22cbe0 with |mover +0x440| < 1 rising (0x352f760 y > 0). hover = MoveTowards(hover,
  0x1414020(cache), 10, dt) (the clearance at once while hover is 1e30); feet = blend toward the flattened normal
  * hover by min(max(TimeInState * 5, 0), 1) (1 when the feet are zero), into LiftFeet 0x350d190 / 0x350d2f0 /
  0x350d030; action message (0xcb86ef8f displacement = pull 0x14189e0, 0xb37847ee facing = vel_dir, or -normal
  when vel_dir.y > 0.5); stick_time grows with dt while the stick is above 0.05.
- Hover 0x1413e00(actor, &point, &normal, k): r = hero config 0x107dd60 +0xb0 (0.5 without); r - min(min(s, k /
  tan(AngleBetween(up, normal))), 0.75 r), the slope term 0 when normal.y <= 1e-4, s = the nearest of the wall
  probe component's (0xb1f48c0) slots 1 / 2 along the flattened normal, from 0 (0 when neither slot is set).
- Pull 0x14189e0: toward point + flattened normal * hover(0.65) (y: point.y), at most 2 dt long; (L, 0, 0) when
  the squared distance is below 1e-15.
- CheckTransitions 0x14182d0: FallReact; unlocked (0x1138980 false): jump straight up, slot +0x7a0; with the jump
  button, the input bit 8 of tm +0x7d0 and kWallRun held all clear, the wall crawl from 0.75 above the point
  (vf21); jump off (Fall with 2 normal) on the jump button (or kWallRun released without bit 8) when unlocked, or
  on leave; PointLaunch, Yank; stick above 0.95 or held over 0.12 s: the wall run again (vf22, speed mag * 3 + 1,
  options +0xc..+0x14 = vel_dir, alt_anim); a jump press in the last 0.25 s: wall jump along vel_dir. lock_time 1
  after a jump or leave fall and after the wall jump, 0 after the re-entry.
- OnExit 0x14186a0: base 0x1414280; ability 0x16 locked for lock_time when above 1e-4; exit event 0x9d2744ef
  (0x2a3eea0) when exit_event.
- Batch 0x1418800: vf19, the frame; after 0.005 s in the state, every 0.25 s the update message (0xe3c752bb =
  time since the last message, 0.05 above 100) through 0x3678d40 / 0x3678e20.
- Processor OnEnter 0x1417a10: base 0x1413870; v, n = request vel_dir and normal to world; anim 0x2f0e6f14 when
  v.y >= 0.7, else 0x8675ac51 / 0x36b38cfd by the sign of v.z n.x - v.x n.z; next 0xbdac1ab7 when v.y > 0.7, else
  0x43f683a; 0x3673ad0(this, anim, -1). The batch 0x1417c30 switches to next when layer 0's clip is within 0.05 s
  of its end (0x3673e50 = the anim component's 0x28cb900(graph, 0.05, 0), true without it); 0x1417d00 is vf20;
  the receiver 0x1417be0 is the generic 0x3674ba0 (MoverStandard_Move with both fields).

## HeroStateWallRunLeap (ported, port/wallrun/leap.cpp, exe oracle; hosted, msm2host/wallrun_leap.cpp)

The jump from a wall run across to the wall the probe found; 21 entries in testset.1001-1957 (13 sessions).
Processor Hero::HeroStateWallRunLeap (ClassInfo 0xb24c240, 0x2f0 bytes, vtable 0x545bb60), driver
HeroStateWallRunLeapLocal (0xb24c340, 0x140 bytes, vtable 0x545bc20). Layout in msm2/wallrun_leap.h. Request 0x58
bytes (ctor 0x1344650): hero ref +0x24, from_normal +0x2c in the hero's frame, wall ref +0x38, point +0x40 and
normal +0x4c in the wall's frame. TransitionData_InitBase 0x3674cd0 leaves +0x1d..+0x20 and +0x23 unwritten.

- TransitionWallRunLeap 0x1128640 (HTM vf186, TM +0x5d0): not with tm +0x7c0 bit 23; the leap button 0xd69724b0
  (the jump button, window 0.2) and either the stick into the wall (-(n.y s.y + n.x s.x) >= 0.5, n from 0xf30780
  = the component 0xb1f3990 +0x104, the wall run's normal out of the wall, (0, 0, 1) without it) or stick
  magnitude <= 0.02; the probe target 0xf50c70; not while the 0xf508b0 contact is active and not done. The request
  goes to the SSM (vf+0x50, class 0xb24c240); the button is consumed (0x11396c0) unless SSM +0xe38. The wall run's
  CheckTransitions asks only while running up (vel_dir.y > 0.5) and after TransitionWallRunJump, which needs a
  ledge in contour 1, so the Leap is the A press up a face with no ledge in reach.
- Target 0xf50c70(W, &point, &normal, &entity): the collect 0xf4fd90, false when capHit and 30 > capDist (the
  capsule reach; NaN passes), else fan A's okA (+0x15d4), point (+0x15a0), normal (+0x15ac) and entity (+0x158c).
  Fan A is cast into the hero's own wall from 20 m above the hero, so the target is the face 20 m up (okA needs
  the hit within 5 m and wall flags on rays 3, 4, 7, 8). Contact 0xf508b0(W): the collect, then W+0x1b74 = contour
  1's result (active = ok +0x30, done = ok2 +0x31).
- While in the Leap, 0xf56fe0 takes the probe's basis from the processor: 0x1344d50 and 0x13452c0 on it, then
  rawNormal = its normal (+0x27c), up (0, 1, 0), no offset.
- Frames 0x1344d50: A = the hero entity's world matrix (0x3967b0), B = the target wall's, each with its inverse
  (Mat4_Inverse 0x3118560), the identity without the entity. 0x13452c0 local to world, 0x1344e70 world to local;
  each component sums its products in its own order (msm2/wallrun_base.h MulDir orders per call site).
- OnEnter 0x1343e90: target = point + 0.5 normal, hands 3, flight_time 1; l_pos is converted from the stale
  from_normal (MSM2 bug, pos is never read) and l_offset with frame B's translation (0x1344e70 has none); offset =
  0.5 (normal - from_normal); mover wall attach, probe leap flag, a8 enter, clip 0x370fd02e at rate 1.5, mover
  flags; clips 0x1344a30 (launch_len = 2/3 of 0x370fd02e, flight 0x8fa5cff3, land 0x6f4eda9f, 0.05 without;
  grab_time from the launch clip's wingsuit entry 0xc2b52c3b, release_time EntityConfig_Range 0x430d2232, 0.25
  without). Launch: h = (max(d, 0) + 1) / launch_len with d = (target - pos) . from_normal, vel = 2h from_normal +
  (0, max(mover v.y, 8), 0), decel = max(2h - 0.5, 0) / launch_len, fall = 0.2 vy / launch_len.
- Motion 0x1345ae0 (batch A 0x1344560, dt * time_scale): elapsed grows after phase 0; vel.y -= fall dt; phase 0
  decelerates the horizontal speed by decel, later phases subtract decel from_normal dt and, once moving back
  toward the wall, clamp the speed to the distance to the target plane / dt; MoverStandard_Move with the
  trapezoid step plus the offset decayed by 2 dt / |offset| (all of it below 0.01), facing -normal; feet 0.4 normal.
- Phases 0x1345860: 0 waits for the clip, then t = 2 dy / (2 vy - 6) with vy = clamp(vel.y, 30, 45), vel = (0,
  vy, 0), fall = 6 / t, decel = 2 |d| / t^2, rumble 0x1346690 "Wall Run Leap Launch", clip 0x8fa5cff3 at 1.05;
  1 waits for it and requests 0xe1561370; 2 requests 0x6f4eda9f at rate land_len / remaining once the remaining
  flight time is <= land_len.
- Hands 0x13460a0: the web lines [cache+0x2e8] (start 0xaac7a0, target 0xab5290, release 0xab25e0) of the hands in
  `hands`, shot in phase 0 after grab_time and held in phase 1 until release_time; they end at the target point
  -/+ 0.15 x the horizontal side (n.z, -n.x) - normal x HandReach (0x1414080), on the wall entity.
- Driver: CheckTransitions 0x1346430 when 1 / fps > flight_time - elapsed (fps 0x2c82a80(0xc0b28b0): 30, 20, 24,
  40, 60, 90, 75, 120, 144 or 240 by its mode +0x2c, 30 for mode 0 in every recording): the wall run (TM +0x5c8 with 0x4043, 0,
  0xf0be60c6, 0) or Fall(0) (TM +0xb0); batch 0x1346520: 0xf331d0(actor, &normal, &(0, 1, 0), null).
- OnExit 0x1344460: base, a8 exit, mover flags and wall attach cleared, web lines released, probe leap flag off.

## HeroStateWallRunAnimToWallRun (ported, port/wallrun/animto.cpp, exe oracles; hosted, msm2host/wallrun_animto.cpp)

The jump from a wall run up onto the ledge or ladder top the jump hunt found; 9 entries in testset.1001-1957.
Processor Hero::HeroStateWallRunAnimToWallRun (ClassInfo 0xb25d4a0, 0x340 bytes, vtable 0x546bd68, base
HeroStateWallRunScaledAnimToPoint), driver HeroStateWallRunAnimToWallRunLocal (0x330 bytes, vtable 0x546bea8, base
HeroStateWallRunScaledAnimToPointLocal). Layout in msm2/wallrun_animto.h. Request 0x98 bytes (ctor 0x1412ae0 on 0x142b280 on 0x1413b30): wall
ref +0x24, point and normal +0x2c / +0x38 in the wall frame, target ref +0x44, target point and facing +0x4c /
+0x58 in the target frame, l_vel +0x64, anim +0x70, speed +0x74, flags +0x78..+0x7a, ray normal and velocity
+0x7c / +0x88 in the wall frame, anim2 +0x94. Unwritten: +0x1d..+0x20, +0x23, +0x7b.

- TransitionAnimToWallRun 0x112b2b0 (HTM vf198, from the wall run's CheckTransitions): 0xf50970(W) runs the
  collect 0xf4fd90 and returns W+0x19bc, the jump hunt's +0x48 (the hunt is at W+0x1974). Needs hunt +0xa0. far =
  maxDist > 2.66. s = clamp((speed - 14) 0.1), g = clamp((maxDist - 1) 2/3); reach = 2 when far, else (|v.y| 1.5 +
  2g (1 - s)) + (2s + 3); fails if reach < range (+0x54) or NaN. Target = hit point + 0.5 normal (far: the last
  ladder hit +0x80 / +0x8c / entity +0x7c, else the ledge +0x64 / +0x70 / +0x60), facing TurnAway(vel, n). Anim
  0x8c9a5be7 far, else 0x8f3b38a1; speed clamp(speed, 10, 10 (s + 1)); rate_by_speed = camera = !far.
- Frames vf20 0x14127b0: the wall frame (0x1413920), the target frame 0x142ad80 (EntityHandle_Resolve 0x34d2d20,
  rows / scale, Mat4_Inverse), then 0x142bc30 (frame values to world, 0xf331d0 wall info) and the ray vectors to
  world. 0x142b910 converts back; l_pos goes both ways without the wall frame's translation (MSM2 bug, harmless).
- OnEnter 0x14125e0 / 0x142aa10: State::OnEnter, the wall frame, mover attach, the request's fields, l_pos from the
  actor position, l_fwd = the actor's forward row, the graph var 0x4c4ff823 = (yaw(ray_vel, ray_n) + 90) / 180 (vf23
  0x1412910), the rate 0x142b2f0, AnimGraph_Request, the clip setup 0x142b630, mover +0x154 bit 0, the event
  callback 0x142b8a0 for two types; with fwd_from_rays fwd = TurnAway(ray_vel, ray_n); side_step = ray_vel.y < 0.9.
- Rate 0x142b2f0: dist = |actor - target|; with the clip found and speed > 1e-4: clamp(end speed / dist, 0.33,
  1.25), end = EntityConfig_Range 0xafea2dde (the clip length when negative); else the clip's own travel q =
  travel / dist (1 below 0.001), clamp(0.6 (q - 1) + 1, 0.5, 1). 1 without the clip.
- Clip setup 0x142b630: start / end = the actor events 0x2bb08463 / 0xafea2dde (end: the anim length when not >= 0,
  then max(start, end)); bone_inv = inverse of the playing clip's bone 0xbc899af4 at start when start > 1e-4 (start
  -1 without a clip); the web line system's id ([cache+0x2e8] +0x1c).
- Motion 0x142c910: done = time >= end. Before end: the move toward the target basis (or bone_inv * basis before
  start) by the share of the root motion left until the key time that this frame covers (0x142bfe0), or split
  along fwd and its side when side_step (0x142c2a0); facing from 0x28c8f30. After: mover anim flag off, the root
  motion since end applied in the basis, rotated facing, held 0.4 off the probe wall (W +0x11b0 / +0x11e0, valid
  +0x11fc). MoverStandard_Move.
- Step 0x142c730 (batch 1 0x14129e0 with dt time_scale, then the rays 0x1412c50): world, motion, web line release on
  StopWebLineEvent 0x430d2232, a web line (0xaac7a0 / 0xab51d0) on StartWebLineEvent 0xc2b52c3b from the higher
  hand joint (0xa8a6e397 right vs 0xbb15a07f left) to the hit point,
  local. Rays: three Coll_IssueRay "UpdateRopeProbe" from 1.66 up and 0.5 out to 5, 3 and 1.5 ray_vel ahead; once
  0x2beead0 says all three finished, Coll_GetResult 0x2beea10 on each in turn until one has a hit (each call sets
  its handle to 0xffff, 0x2bf3110), whose hit point replaces hit. Batch 2 0x1412a70: the frames.
- Driver frames vf19 0x142d490: the wall frame 0x14142d0, the target frame (as the processor's), then 0x142e400:
  target, dir and the camera start cam to world from the target frame, normal from the wall frame. Batch B
  0x14132c0 runs it.
- Driver OnEnter 0x1412fc0 / 0x142d010: the base OnEnter (its vf19 runs on the old fields), the request's target
  ref, target, facing, normal, anim and camera flag, vf19 again, enter_inv = target_inv, proc_id = the actor's
  component 0xb25f0c0 +0x1c. Camera manager [cache+0x108] (not null-checked): +0xd0 |= 0xa0, 0xf74590(+0xc98, 0),
  0xf745a0(+0xc98, 40). With camera: cam = manager +0x1f0 - +0x130, l_cam in the target frame, +0x80 = 3, 0x1061090,
  the event callback 0x142e150 (calls vf27); else +0x80 = 1. Then +0x13c = 0.3 normal (vf28 0x142e070), u16 +0x148
  = 1. 0x1412fc0 then copies anim2, the ray normal and velocity and speed.
- Driver camera vf27 0x142d640 (the event value is not read): B = the processor's basis (vf21). Unless the curve
  handle +0x2ec is live (0x2cf5d60), a new curve 0x2ce58f0 / 0x29e86d0 in the target frame: when B is over 0.2
  ahead of cam along the normal (and 0.1 on some axis), four points: cam; cam moved along the normal onto B's
  plane, then in it to 1.5 short of B; B at max(B.y, cam.y); B at top (B.y with keep_height, else the same); else
  three (cam and the last two). Then u = clip time (layer
  instance +0x400 x +0x3f4, 0x28cc1a0) / processor end, clamped; 0.5 when end is within 1e-4 of 0 and the time 0,
  0 when negative. At u = 1 (or end 0 and time > 0) the camera goes to the actor position, else to the curve at
  u of its length (0x3108c00 / 0x310f440), or the straight line cam -> B without a curve. 0x1061090(cam, 0, &p, 0),
  0x105f0e0(cam, -1, 0).
- Driver CheckTransitions 0x1413030: when the clip is within 0.025 of its end (0x28cb900) or the processor is done
  with anim2 0 or the same clip: 0x14133a0 back into the wall run (vf22 0x1414610) at the actor position projected
  onto the plane through B with the ray normal, 0.5 out, anim anim2, keep_clip when anim2 is the clip, direction
  the ray velocity, speed when positive; failing that the jump (tm +0x2c0) along the ray velocity. OnExit 0x142d3b0:
  the base OnExit, then the camera manager's +0xd0 &= 0x5f, 0xf74590(+0xc98, 1), 0xf73960, +0x13c..+0x147 = 0.

## HeroStateWallRunCornerHook (ported, port/wallrun/cornerhook.cpp, exe oracle; hosted, msm2host/wallrun_cornerhook.cpp)

The turn around an outside corner (CheckTransitions step 7): a wall run entered head on (HeadOn: the run direction
at most 0.8 up, so a side-on run along the face) that loses the wall (Follow sets dist_check when the probe has no
wall) within 0.5 s. 8 entries in testset.1001-1957; in testset.1002-0256 low_swings f2188, peter_swing_jump_chain
f2412 and point_launch f1142, each 0.15-0.3 s into the wall run with the stick held, each ending in HeroStateJump
(type 0x17) after 0.3-0.45 s. Processor Hero::HeroStateWallRunCornerHook (ClassInfo 0xb25d9a0, 0x170 bytes, vtable
0x546c018), driver HeroStateWallRunCornerHookLocal (ClassInfo 0xb25daa0, 0x158 bytes, vtable 0x546c0e0). Layout
in msm2/wallrun_cornerhook.h. Request 0x58 bytes (ctor 0x1415c90 on 0x119e0f0): point +0x24, wall normal +0x30,
vel_dir +0x3c (1, 0, 0), cam_dir +0x48 (0, 0, 1), speed +0x54 (10); unwritten +0x1d..+0x20, +0x23.

- OnEnter 0x14158e0: State::OnEnter, the request's fields (speed_from = speed_to = speed, from_dir = vel_dir,
  to_dir = cam_dir), facing = actor matrix row 2, then the setup 0x1415d70: lead 0.03, tail 0.15, speed_from 15,
  from_dir and to_dir flattened (FlatNormal), vel = 15 from_dir, turn = 0.13 + 0.1 clamp(angle * 6 / pi - 1). Clip
  0xa46429be: anim_end, line_from, line_to = EntityConfig_Range 0x3bff28c9 / 0xc2b52c3b / 0x430d2232 (1e30 when
  negative or without the clip), rate = length / ((turn + lead) + tail), else 1. AnimGraph_Request, the rate,
  [cache+0xa8] vf+0x50(4) (not null-checked), mover flags 0x119e1c0.
- Motion 0x14160a0 (batch 0x1415c20, dt * time_scale): three ramps clamp((t - start) / len) (a step to 0, 0.5, 1
  when |len| <= 1e-4): u over the turn, w over lead + turn + tail, the facing ramp over min((tail + lead) / 2,
  0.3). dir = SlerpDir(from_dir, to_dir, u); speed = lerp(speed_from, speed_to, w); disp = ((speed dir + vel) / 2)
  dt, vel = speed dir; facing SlerpDir(entry facing, dir, ramp). HeroState_Move 0x119e880, then the line.
- Line 0x1416310: with [cache+0x80] and the web line system [cache+0x2e8], while the layer time is in [line_from,
  line_to]: start a line once (0xaac7a0, swing config 0x107dd00 +0x7d8, right hand = !(n.z f.x - n.x f.z > 0))
  and aim it at (point - normal) - 0.5 from_dir, 1.25 up (0xab51d0); outside the window or on release 0xab25e0.
- Done: TimeUp 0x1416060 = TimeInState >= lead + turn + tail; AnimDone 0x1415ce0 = TimeUp or layer time >
  anim_end (without the graph only TimeUp).
- Driver CheckTransitions 0x14165b0: when AnimDone, tm +0x5c8 TransitionWallRun(0, 0, 0, 0); failing that, once
  TimeUp, the jump 0xb245e90: type 0x17, anim 0xcf0bc855, dir = JumpDataDirection(flat cam_dir), vy = 2h / T,
  gravity = vy / T, hspeed = speed, f74 = 1, jumpGravity = 0xf2fcf0. T, h: HeroWallRunConfig CornerSlingData
  (+0x138) TimeToPeak +0x14c, JumpHeight +0x150.
- Driver camera batch 0x1416860: once TimeInState > 0.02, the hint 0x105fce0 with FromYawNegPitch(yaw of cam_dir,
  the camera's pitch), then out of the batch 0x29ba130(this, 1). Driver OnEnter / OnExit set and clear the camera
  manager's +0xe64.

## HeroStateWallRunTopMount (ported, port/wallrun/topmount.cpp, exe oracle; hosted, msm2host/wallrun_topmount.cpp)

The climb onto the top of a low wall from the wall run, requested by TryTopMount (TM +0x5f0 0x11295d0). 9 entries in
testset.1002-0256. Processor Hero::HeroStateWallRunTopMount (ClassInfo 0xb25fac0, 0x1b8 bytes, vtable 0x546de38,
parent HeroStateLedgePathBase), driver HeroStateWallRunTopMountLocal (ClassInfo 0xb25fbc0, 0x150 bytes, vtable
0x546df60, parent LedgePathBaseLocal). Layout in msm2/wallrun_topmount.h. Request 0x3c bytes (ctor 0x1434e90 on
0x1218770, type global 0xb25fb3c): ledge handle +0x23 and t +0x37 (0x1218970), flag +0x3b.

- TryTopMount(tm, normal unused, &vel_dir, speed, low): the probe's ledge contour 0xf508d0 (W+0x1aac); false
  unless ok. s = speed vel_dir.y. With s > 12 and neither blocked (tracker +0x128 < 0.15, tm+0x7ff bit 2, low) nor
  the roll button 0x5f911068 (analog 0x29e1050 / 0x29df9b0 or pressed within 0.3 s), JumpOverLedge tm+0x600(s, id,
  t, flag, 0x7a76da3b). Else with contour height < 0.6 the TopMount request ([tm+0x50] vf+0x50), tm+0xa80 = now +
  1. Else Mount tm+0x300 {id, dir, pos, t, flag, u16 1}, then the grab button 0xd69724b0 consumed unless
  [tm+0x50]+0xe38.
- OnEnter 0x1434970: LedgePathBase OnEnter, [cache+0xa8] vf+0x50, the processor flags 0x119e120, basis =
  BasisFromDirPos(ledge point, -ledge normal, up). Clip 0x37f21edf: t_start = range 0x2bb08463 (0.15 when
  negative), t_end = range 0xafea2dde (clip length when not >= 0), bone_inv = inverse of the root bone at t_start;
  without the clip 0.15 / 0.35. AnimGraph_Request 0x37f21edf; ground sweep handle 0xffff.
- Root on the basis 0x1435140(t): M = bone_inv basis; the root delta from t_start to t, its translation through M,
  facing = M row 2 rotated by its rotation.
- Motion 0x14352b0 (batch 0x1434cc0, dt * time_scale): once, a 0.2 m sweep ("UpdateGroundQuery", type 6) 10 m
  down from basis pos + forward + 1 up, the hit kept in basis coordinates. Before t_start: approach M's position
  by the root step's share of the root motion left to t_start (horizontal and vertical separately, dt / (t_start -
  t) when that motion is < 0.001), facing M row 2. From t_start to t_end: follow the root at the layer time, the
  vertical step blended to the ground hit. After t_end: mover release 0x28cbd60 and no vertical step.
  MoverStandard_Move.
- Driver: OnEnter 0x1435dd0 sets the camera [cache+0x108] +0xd0 |= 0xa0, +0x80 = 1, +0x84 = 2 (OnExit 0x1436000
  clears 0xa0), anim_end = range 0x3bff28c9 (1e30 when negative). CheckTransitions 0x1435ea0: once the layer stops
  or reaches anim_end, GroundJump (+0x2a8, 0.2), Run (+0x70) or Idle (+0x68).
- Contour 0 (W+0x1aac) searches the hero LedgePathHunter's list 1, WallClimbSearchData in core/traversal.txt:
  along 1, perp 3, height band 0.1..12 (SearchLimits {3, 1, 0.1, 12}, HostPerch's kWallClimbSearch).

## HeroStateWallRunAnimEntry (ported, port/wallrun/animentry.cpp, exe oracle; hosted, msm2host/wallrun_animentry.cpp)

ToLedge's exit when its five rays (2.2..5.0 m over the ledge, 0.75 m back, 5 m forward) agree within 0.5 m on a
wall above the overhang: the climb onto that wall and back into the wall run. 5 entries in testset.1002-0256, all
back to WallRunMove. Processor ClassInfo 0xb25d0a0 (0x1e0 bytes, vtable 0x546b6a0, vf20 0x140eac0), driver
HeroStateWallRunAnimEntryLocal ClassInfo 0xb25d1a0 (0x230 bytes, vtable 0x546b770: +0x98 vf19 0x140fb20, +0xa0
0x1414470, +0xb0 ReEnter 0x1414610). Request 0x4c bytes (ctor 0x140ee00, type u32 0xb25d11c): ToLedge's ray 1
hit point, normal and entity, clip 0x2b2ad57, mode. Layout in msm2/wallrun_animentry.h.

- The base OnEnters call vf20 / vf19 through the vtable: processor 0x1413870 runs AnimEntry's full vf20 (WallInfo
  on the previous entry's fields) before the request is copied; driver 0x1414180 calls vf20 and vf19. Base OnExit
  0x14138d0 reaches vf18 through 0x3674a80.
- Processor OnEnter 0x140e870: request point / normal into the wall frame, first = 1, dir (0, 1, 0), or with mode 1
  the actor's flat facing (row 2 / scale z); l_dir = to_local dir; vf20; AnimGraph_Request(clip). vf20 0x140eac0:
  point, normal and dir from the wall frame, WallInfo(normal, dir).
- Motion 0x140f110 (batch 0x140ed20, dt * time_scale): first frame start = max(event 0x3425fd39, 0), end = event
  0xafea2dde (clip length when negative). Outside (start, end): the root step's length straight up, facing turned by
  the root rotation. Inside: toward point + HandReach normal, the horizontal part scaled by the frame's horizontal
  root step / the root's horizontal motion left to end (A, at = clip length * prev phase), the vertical by |y| /
  |A.y|; the dt / (end - max(at, start)) share when the motion from start to end (B) is under 0.001.
- Driver OnEnter 0x140f740: base OnEnter, reenter = 0, window_end = 1e30 (0x7149f2ca), camera point into the wall
  frame, camera back 0.3 normal, feet clearance * normal, the anim event 0x14100f0 registered. Batch 1 0x140fd90:
  window_end from event 0xafea2dde once; reenter = W valid, and then W's point, normal, entity in the wall frame.
  Batch 2 0x1410030: vf19 (point, normal, camera to world). Event 0x1410100(value): e = min(window_end, clip
  length) + 0.07; the camera moves value / (e - t) (all of it under 0.001) of the way to point + (HandReach + 0.3)
  normal while e > t, else to the actor.
- CheckTransitions 0x140f960: waits for end <= the processor's time in phase (0x140f0e0); then with reenter
  ReEnter(point, normal, entity, -normal, {dir, min_speed TM +0x7d4 * 8, use_dir}), else Fall. OnExit 0x140fad0:
  base exit, ability unlock, cache+0x2d8 exit, camera hint cleared, camera manager exit 4.
- Mutants: 56 of 64 caught by the oracle. The other 8 are equivalent: NaN cases that take the same branch or keep
  the same payload (to_local is a full inverse, so one NaN entry makes them all NaN), or ReEnter's forward, which it
  does not read with use_dir set.

## HeroStateWallRunCornerSling (ported, port/wallrun/cornersling.cpp, exe oracle)

The swing around an outside corner from a wall run, requested by TransitionWallRunCornerSling (HTM +0x5d8
0x1128820, CheckTransitions step 7, force 0). 1 entry in testset.1002-0256 (swing_walls, WallRunMove ->
CornerSling -> HeroStateJump). Processor Hero::HeroStateWallRunCornerSling (ClassInfo 0xb24c040, 0x200 bytes, vtable
0x545b9a8), driver HeroStateWallRunCornerSlingLocal (ClassInfo 0xb24c140, 0x210 bytes, vtable 0x545ba90). Layout in
msm2/wallrun_cornersling.h. Request 0x50 bytes (ctor 0x1341f30 on 0x119e0f0, type u32 0xb24c0bc): wall ref +0x24,
vel_dir +0x2c, dir +0x38, sling +0x44, all in the wall entity's space (0x3535ac0).

- Transition: not with tm +0x7c0 bit 25. sling = w3bc, or -dir when w3bc is zero (ucomiss: NaN counts as zero). The
  stick (tm +0x760) . dir below -0.6, the roll button 0x5f911068 (analog or pressed within 0.3 s) or force; else
  false. With dir . vel_dir > 0.2, dir loses its part along flat vel_dir and is renormalised. Request
  ([tm+0x50] vf+0x50), then the roll button consumed unless [tm+0x50] +0xe38.
- Frames 0x1342e80: the wall frame 0x13423b0 (identity without the entity) and the world vectors 0x1342550.
- OnEnter 0x1341a70: the request's local vectors, the frames, mover wall attach 0x119f190, Arm_Angle 0.5, clip
  0xc492023 (WallRun_JumpOff_Corner) at rate 1 + 0.25 clamp((horizontal mover speed - 25) / 20), [cache+0xa8]
  vf+0x50(4), mover flags 0x119e1c0. Setup 0x1342010: line_from / line_to = StartWebLineEvent / StopWebLineEvent
  (0.2 / 0.8 of the clip length when negative), anim_end = AllowEarlyTransitionEvent (1e30 when negative); the clip
  root translation in the BasisFromDir(vel_dir, up) frame gives gain_vel = min(5 / |root . vel_dir|, 5) and gain_dir
  likewise; point = actor + 2.5 up - dir - vel_dir / 2. With the segmented meter [cache+0x180] (not a camera),
  0x10ece70(-config 0x1fb4, 0x1a, "Wall Run Corner"). Event 0x533f85e1 (HeroWallRunCornerSlingEvent).
- Motion 0x1342a50 (batch 0x1341e40): the frame's root translation (graph +0x54c) to world; its part along dir,
  scaled by gain_dir, is turned onto sling with the opposite sign of its dir component; plus its part along vel_dir
  scaled by gain_vel. Facing: 0x28c8f30 turns a copy of sling toward {sling, 100000, 0, 1e30, 1, 1, 1}, and that
  copy and the result go to MoverStandard_Move. Then the arm 0x1342ea0: the web line ([cache+0x2e8]) at point while
  the layer time is in [line_from, line_to], right hand = !(dir.z vel_dir.x - vel_dir.z dir.x > 0); Arm_Angle =
  clamp(0.5 - 2 atan2(up, horizontal) / pi, 0, 1) of the direction from 1.7 m above the actor to point.
- Driver CheckTransitions 0x1343370: done = layer 0 within 1/45 s of its end (0x3673e50); with done or the processor's
  time in phase >= anim_end, TransitionWallRun(0, 0, 0, 0); failing that and done, the jump 0xb245e90: type 0x14,
  anim 0x33c1afdd, flat sling direction, hspeed = max(speed + min(max(speed - OutBoostCap, 0), OutBoost), OutFloor)
  (speed: the horizontal mover speed at the driver's OnEnter), vy = 2h / T, gravity = vy / T, f74 = 1; a platform
  carry 0xf3b8b0 adds its part along the direction (at least a quarter of hspeed kept) and the rest as f40.
  HeroWallRunConfig CornerSlingData (+0x138): OutBoost +0x140, OutBoostCap +0x144, OutFloor +0x148, TimeToPeak +0x14c,
  JumpHeight +0x150; the asset sets OutBoostCap 32, OutFloor 20, TimeToPeak 0.15, JumpHeight 0.5 and not OutBoost
  (wallrun.spec wr_cfg_dd60 'corner' dumps the block).
- Driver OnEnter 0x13431b0 sets camera manager +0xe64, speed; OnExit 0x1343610 clears it, event 0x9b03dc44
  (HeroCornerSlingEvent). Camera batch 0x13436e0: once TimeInState > 0.05, the hint 0x105fce0 {sling, 2000, 450,
  1200 times the layer phase, 3}, then out of the batch.
- Mutants: 41 of 54 caught by the oracle (200000 cases). The 13 others are equivalent: operand swaps of one add or
  multiply (they differ only when both operands are NaN), NaN payloads a min, max or compare drops, and ties with
  the 1e-15 threshold that no unit vector reaches.

## HeroStateWallRunRangedEntry (port/wallrun/rangedentry.cpp)

Requested only by TransitionWallRunLedge TM +0x610 0x112a1f0(tm, &e, radius, height, b4), which TransitionLedgeGrab
0x1110150 calls for a hunter ledge entry `e` (+4 point p, +0x10 out normal n, +0x34 entity handle). 2 entries in
testset.1002-0256 (falls_landings, low_swings). Processor 0xb24c440 (vtable: vf10 HeroState base 0x119deb0, OnEnter
0x1346820, OnExit 0x1346b90), driver 0xb24c540 (OnEnter 0x1348100, CheckTransitions 0x13481a0, OnExit 0x1348260).
- False with tm +0x7c0 bit 22. Filter 0x2bcdee0(3) with the actor excluded. p' = p + radius n; H = hero (tm +0x710);
  `above` = (p' - H) . n > 0 (dot order x, y, z); dy = p'.y - H.y. Capsule radius 0.8 radius, all four sweeps
  sweepNow 0x2c00950 (name "TransitionWallRunLedge").
- above: sweep (H.x, H.y + height, H.z) -> (p'.x, H.y + height, p'.z), a hit is false; from = its end. Then from ->
  q1 = p + (radius + 0.1) n + (0, 1.25, 0): a hit is false. Then q1 -> q1 - 2 n and (y + 1 both) again: each must hit
  with CollResult_HitFlags bit 7, else false.
- Entity id: EntityHandle_Resolve(e +0x34), 0x35357e0, 0x29ba730, else 0. Request (0x50 bytes) ctor 0x1346db0
  (base 0x119e0f0, type [0xb24c4bc], size 0x50, +0x2c handle, +0x34..+0x4c zero, the clips +0x24/+0x28 left); 0x1347960(&q, &(p.x, p.y + 1,
  p.z), &n, id): +0x2c = the entity's handle, +0x34 the point and +0x40 the normal in its frame (0x35361d0,
  0x3535ac0); q +0x4c = b4.
- dy < 3.5 and dot < 0.25: WallRunMove request (0x14204d0, 0x14140a0 same point, 0x14206e0 dir (0, 1, 0), +0x68 =
  1, +0x6d = tm +0x7d0 bit 12, +0x70 = b4; speeds stay the ctor's -1) through RequestTransition 0xb25edc0; taken: [cache+0x60] vf+0x50(0x18,
  2, 0.5), true. Else RangedEntry with q +0x24/+0x28 = dy > 4.5 ? (above ? 0x9da1dc90, 0x61e406e3 : 0xdb5548c5,
  0x99bf0666) : (above ? 0xd541d2f4, 0x31299750 : 0x93b546a1, 0xc97297d5).
- ClassInfo 0xb24c440: batch 1 0x1346c10, batch 2 0x1346d30, ctor 0x1346e70, processor 0x210 bytes. Processor:
  +0x100 entity id, +0x104 M (the entity matrix, rows divided by its scale +0x70/+0x74/+0x78, else the identity),
  +0x144 M^-1 (0x1347230), +0x184/+0x190 launch point world/local, +0x19c/+0x1a8 target, +0x1b4/+0x1c0 normal,
  +0x1cc side, +0x1d0 0, +0x1d8/+0x1e4 target + (0, 1, 0), +0x1f0/+0x1f1 event flags, +0x1f4/+0x1f8 the two clips,
  +0x1fc the playing one, +0x200/+0x204 their lengths, +0x208 end time, +0x20c rate. 0x1347690: the four to
  world through M (each its own operand order).
- OnEnter 0x1346820: State_OnEnter, 0x119e1c0, id, the request's point, normal and clips, rate 1, 0x1347230,
  0x1347690, attach 0x119f190; +0x1d8 = target + (0, 1, 0) and its local; +0x200/+0x204 = 0, +0x208 = 5; clip 2
  found (EntityRegistry_Lookup): its length (+0x400) into +0x204, EntityConfig_Range 0x3bff28c9
  (AllowEarlyTransition) into +0x208, its length when below 0; clip 1 found: its length into +0x200; 0x1346fb0; request clip 1 (blend -1) at rate +0x20c, +0x1fc = clip 1; 0x13473d0; callbacks 0x1347190
  (event [0xba461d0]: +0x1f1 unless value 2, +0x1f0 unless 1) and 0x13471c0 ([0xba461e8]: both 0), flags 0x10101.
- 0x1346fb0: target += 0.5 normal; d = target - actor; side = d . normal > 0; launch = side ? (actor.x + d.x) +
  n.x, actor.y + n.y, (actor.z + d.z) + n.z : 0.15 d.x + actor.x, actor.y, 0.15 d.z + actor.z; launch.y +=
  min(0.25 d.y, 2); rate = 2 - min(max((d.y - 2.5) 0.4, 0), 1).
- Batch 1: with clip 1 playing and the graph clip ended (+0xa0 bit 0 clear or +0xa8 bit 0 set), request clip 2;
  then the motion 0x1347ac0(dt * time scale) and 0x1347f40(dt, 0). Batch 2: 0x1347230, 0x1347690. Done 0x13471e0:
  clip 2 playing and its time >= +0x208. OnExit 0x1346b90: base, 0x119e210, 0x119e140(1), 0x1347f40(0, 1).
- Motion 0x1347ac0(dt): t = 0x28cc750(g, 0); dest = clip 1 playing ? launch : target. Clip 1: graph query
  0x28c7f70(g, &disp, &dir, 0, {dest, -normal, limits 1e30, (1, 1, 1e5, 1e5), 0, 1e30, flags 0x1010100})
  (anim::RequestWarp, port/anim/warp.cpp); facing = its dir when it answers, else -normal; MoverStandard_Move(disp, facing,
  answered, 0). Clip 2 before +0x208: R = 0x28cbd60 root delta, G = graph +0x5c4 (layer 0 root position), k =
  |G| / |R| (robust lengths, 0 for a zero vector); disp = ((dest - launch) k + launch) - actor per axis, facing
  -normal. After +0x208: disp (0, graph +0x54c y, 0), facing -normal.
- 0x1347f40(dt, clear): with [cache+0x50] and [cache+0x2e8] set (0x28cc750 is called, its result unused); with
  clear the event flags go to 0. Event +0x1f1 (+0x1f0) with no line in +0x1d0 (+0x1d4):
  web line start 0xaac7a0(hero web, &line, 3, 1 (0), ...) and target 0xab5290(line, entity +0x100, &(+0x1d8));
  flag clear with a line: release 0xab25e0.
- Driver: OnEnter 0x1348100 (base, the request into +0x140..+0x15d, camera manager +0x80 = 1, +0x84 = 2);
  CheckTransitions 0x13481a0: false until done, then the wall run tm +0x5c8(b4 ? 0x8013 : 0x13, 0, 0, 0.0), else
  the fall tm +0xb0(&zero3, 1, 0);
  OnExit 0x1348260: base, camera +0x3a8 0xf7bfc0(1), WallHunter 0xf5dfe0.
- Driver batch 0x1348300 (ClassInfo 0xb24c540), with +0x25 bit 0 set and bit 1 clear: the wall frame of +0x140
  (0x28a8970 entity matrix, rows divided by its scale, else the identity), n = the local normal +0x150 to world
  ((x r0 + y r1) + z r2); tracker wall info 0xf331d0(actor, &n, &(0, 1, 0), null); with WallHunter [cache+0x288]
  set, 0xf640c0(hunter, &-n).
- Oracle tests/wallrun/wallrun_rangedentry_oracle.cpp: every function above against the exe, 1,000,000 cases, 30 M
  checks, 0 mismatches; 9 of 9 mutants caught (the transition's dot order needs its exact 0.25 gate cases).

## WallRunSteeringAssistant 0xb1f4dc0 (ported, port/wallrun/assist.cpp, exe oracle; hosted in msm2host/wallrun.cpp)

Hero component (0x378 bytes, registered by 0x109460; layout msm2::WallRunSteeringAssistant in wallrun_layout.h). The
wall run reads its pull through 0xf656a0 (f364, dir, f35c, f360) and VolAngle reads f36c / f370; the side step
record 0xf65510 reads its candidates.
- ClassInfo phase table: phase 0 0xf64e80 (per enabled component: +0x36c = 1e30, collect 0xf65b80, out of phase 0
  0x29ba130(this, 1) when +0x374 is clear), phase 3 0xf64f10 (+0x370 = 1e30, +0x374 = HeroMacroState vf+0x60(4);
  clear: 0x29ba130(this, 8) and no candidates; set: 0xf66080, 0xf65150, 0xf65770). vf0 0xf64d70 resets it (+0x368
  untouched); the wake 0xf65ad0 (HeroMacroState vf10 0xf1b350 with bit 4 new; its vf11 does not touch it) sets +0x374
  and schedules phases 0 and 3 (0x29ba9f0).
- Frame order (testset wallrun_assist_replay): phase 0 runs before the hero states and phase 3 after them. Every read
  from the wall run's Motion sees nothing issued (+0x368 clear) and either the collect's records with the pull
  computed from them or the cleared block; the copy 0xf66080 made is the wall run driver after the previous frame's
  batch 0x1423230.
- 0xf66080: from the actor's HeroStateWallRunMoveLocal its +0x24c / +0x35c (the hooked driver's +0x240 / +0x350,
  l_vel_dir / l_normal, on every recorded read) into +0xac / +0x88; flat normal +0x94 = (x, 0, z) normalized
  (max-abs scale, then 1 / sqrt(z z + x x), only with the scale above 0); dir +0xa0 = (-flat z, 0, flat x) normalized
  the same way; then the actor matrix (identity 0xa019980 without one) into +0x48.
- 0xf65150: candidates from the sphere database 0x99e9e78 within 10 m of Driver_ActorPosition (at most 16): an
  entry's box (shape [payload +0x10][0], type +0x5f == 2: rows +0x00 / +0x20, centre +0x30, half sizes +0x50 / +0x54 /
  +0x58) with |local x| <= half x + 1 (strictly below: f370 = min(f370, hero y - box top) when that is above -0.5),
  |local z| <= 0.2 + half z and the box bottom at or above the hero: {handle, half x, local x, bottom - hero y}. Then,
  with TM +0x7ff bit 5 (0x1138980), f370 = min(min(0x35139b0(mover), mover +0x6e0), f370). The same database feeds
  TryAnimToVaultable's inputs (0x1144410 / 0x1143a30 / 0x1145020); no recorded read had a candidate.
- 0xf65770: clears +0x1bc..+0x367, then 13 sphere sweeps 20 m straight up, radius HeroMoverManager +0xd98 - 0.01,
  request type 3 without the hero's actor, collision type 2: from base = hero position + HMM capsule lift +0xd24 +
  (0, 1, 0), and from base -/+ dir * i * 0.11666667 (i = 1..6, the minus sweep first) into +0x29c / +0x1dc + 0x20 (i -
  1); +0x368 = 1.
- 0xf65b80: without +0x368 clears +0x1bc..+0x367. Else +0x368 = 0, reads the 13 results (0xf65b00 for the up sweep,
  then minus and plus per i), f364 = 0, f35c = 100 (up hit: its y - hero y), f360 = 0. Per side and i, for a hit at
  height d above the hero: weight max(w, (0.7 - (i-1) k) (1 - sat((d - 4) / 8))), f36c = min(f36c, d), nearest =
  min(d, nearest), and the side's gap i k once d > max(f36c + 6, 10) while unset; a miss sets the gap when it is unset
  or the last hit opened it. With the up hit: no gap on either side: none; the plus side's gap smaller: f364 =
  max(gap+ + 0.1, w-), f360 = nearest-; else f364 = -max(gap- + 0.1, w+), f360 = nearest+. Without it: f364 = w- with
  f360 = nearest- when only the minus side weighs, else -w+ with nearest+.
- Oracle tests/wallrun/wallrun_assist_oracle.cpp: the phase batches, vf0 and the wake against the exe (engine calls
  stubbed, 0x35139b0 real), 200,000 cases each, 1,600,000 checks (component bytes and call log), 0 mismatches;
  mutants 16/22, the 6 survivors equivalent (NaN-free operand orders: the side weight is never NaN or negative, the
  gaps are never NaN). Recorded: wallrun_assist_replay, testset.1004-0159 (34 sessions, 26 with wall runs): 152,251
  checks, 0 mismatches.
- Host: HostWallRun runs phase 0 in hunterFrame and phase 3 in probeFrame on World::sweep (resolved at issue,
  collected the next frame), wakes it when the probe's wall state (macro bit 4) turns on, no database entries.
  STAND-IN: HeroMoverManager's lifts are not hosted; the host mover's capsule offset and radius stand in for +0xd24
  and +0xd98 (recorded: 0.39999995 / 0.39999998 and lifts up to 0.45 m in wall states).

## TransitionWallRunInnerCorner TM +0x5e0 0x1128a70(tm, &normal, &vel_dir, run_dist) (ported, port/wallrun/innercorner.cpp, exe oracle; hosted)

The wall run's CheckTransitions calls it near its end (`TryWallRunMove` in the port). MSM2 turns the run onto the wall
of an inner corner with it (10 times in 6 sessions of testset.1004-0159).
- 0xf508f0([cache+0x290]): the probe's collect-all, then the lane fan B (issued along 0x1423c00's lane direction
  from the move stick's angle, +0x80): false unless its okA; its point, mean horizontal normal n2 and entity.
- Refused while now < TM f64 +0xac0 and n2 . TM +0xab4 > 0.85, or |n2 . normal| > 0.69. The wall tangent (normal.z,
  0, -normal.x) normalized (1 / max(|x|, max(|z|, 0)), then 1 / sqrt(x x + z z)); s = tangent . (point - hero) on x,
  z; D = the tangent times s / |tangent|^2 (0 at |tangent|^2 <= 1e-15), normalized the same way. Refused when |s| >
  (sat((C . normal + 0.9) * 1.6666667) + 1) * 0.75 (C = TM +0x76c) or D . vel_dir < -0.05.
- Sharp (the up entry, anim 0x4321ca74, up (0, 1, 0), the swing camera's reset 0xf74430): vel_dir.y > 0.75 and D . C
  >= 0.8 (else refused); otherwise max(C . normal, D . C) must reach -0.1, and with run_dist >= 12 sharp means C .
  normal < -0.5 (or NaN); below 12 a ray 16 m out along the normal from 1 m over the hero, and when it meets nothing
  within 10 m a second one from 2 m short of that (16 without a hit) 4 m along -n2: sharp means C . normal < -0.5
  when the second ray is clear, else < 0.65.
- WallRun_Angle (0x28d2a10, 0x4c4ff823); sharp clamps it into [0.501, 1] when n2.x normal.z - n2.z normal.x > 0, else
  [0, 0.499]. Not sharp: anim 0xed140f5d, up = vel_dir rotated by QuatFromTo(-normal, -n2), its n2 part removed,
  Normalize 0x38a3d0.
- TM +0xab4 = normal, +0xac0 = now + 0.6; HeroStateWallRunMove request (ctor 0x14204d0, 0x14140a0 point / n2 / entity,
  0x14206e0 up, +0x5c anim, +0x60 the angle, +0x68 = 1); the result is the request's.
- Oracle tests/wallrun/wallrun_innercorner_oracle.cpp: 200,000 cases (QuatFromTo, the rotation, Normalize and the
  camera reset real; the probe, rays, graph, request stubbed), result, call log, TM and camera bytes, plus the camera
  reset alone: 1,000,000 checks, 0 mismatches; mutants 21/30, the 9 survivors equivalent (sign-symmetric tangent,
  sum orders without a NaN reaching an output, an unreachable 1e-15 tie, x - (-0.9) = x + 0.9).
- Recorded: wallrun.spec wrx_tm_wrmove's inputs and wric_* (from 10-05), wallrun_innercorner_replay (the result,
  ray ends, TM writes and the request's fields; calls across hooks ordered by file position). dev/claude-wallrun-ic1
  (abilities_ground pad, frame + state + wallrun.spec): 960 calls, 4 inner corners (2 sharp), 6 rays, 1,968 checks,
  0 mismatches. The testset.1004-0159 sessions predate the hooks.
- Host (HostWallRun::Impl::TryWallRunMove): the probe's fan B from HostWallProbe, World::ray, the hero graph's
  WallRun_Angle, HostCamera's swing camera, the TM fields; the request re-enters WallRunMove as the jump's landing
  does. The probe's basis now carries the move stick's angle and magnitude (+0x80 / +0x84, 0x144db50 at the start of
  0xf56fe0); without them the lane fan B was never issued on the host.

## TryAnimToVaultable TM +0x618 0x112a780 (not ported; unreachable in Los Santos)

Called by the wall run's and ToLedge's CheckTransitions. False with TM +0x7c0 bit 26. Path 1: the targeting's vault
target (HeroTraversalTargeting +0x14474, valid +0x14489, 0x1148940) with TM +0x7d0 bit 8 clear and vel_dir.y >= 0.3:
a HeroStateWallRunAnimToVaultable 0xb25d2a0 request (0x1cfce1dd). Path 2: the wall vault sweep's clear result
(+0x14458 query, 0x11488f0: Coll_GetResult once per issue, +0x1446d) toward its candidate +0x1445c..+0x14470: HTM
vf148 TransitionZipToPointLaunch (1, 1, 1) when +0x18 and the facing dot > -0.1, else at a dot >= 0.3 a
HeroStateWallRunSyncRelativeAnim 0xb25f3c0 request (ctor 0x142f120, clip 0xd4dc9573 / 0xd0fc60a4 / 0xa706b9fc /
0xd6c66c23). Both inputs come only from the sphere database 0x99e9e78: the issue 0x11512e0 clears +0x1446c..+0x1446e
every frame, then 0x1145020 / 0x1143a30 (the wall vault candidate, the only writers of +0x1446c, which gates the
sweep IssueWallVaultCollision) and 0x1144410 (the target, clearing +0x14489 first) query it. With no entries the
target and the query stay invalid and the function returns false, which the host answers (Los Santos has none of
the database's level boxes). In the test set every recorded call returned false (wrx_tm_vault, wrtlx_vault), no
session entered SyncRelativeAnim or AnimToVaultable, and no steering assistant read had a candidate from the same
database.

## Wall probe object W = cache+0x290

Probe records at `W+0x38c + 0x38*i` (0xf50b40 clamps i to 0..23): `+0x18` normal, `+0x28` flags, `+0x30`
distance, `+0x34` valid. Scalars: 0xf50990 = `W+0x19c8`, 0xf50b70 = constant 0.33. Fields `+0x11b0..+0x1200`,
`+0x1c84` (read by 0x1414020).

Activation: every wall run state's vf10 is HeroStateWallRunBase::vf10 0x1413780 (wall run, jump, ToLedge, Idle,
AnimToWallRun, ...): HeroState_InitProcessor, 0x119e120(1), then HeroMacroState vf10 0xf1b350([cache+0xa8], 4).
That vf10 ORs the bits into macro +0x4c (0x347fff0 returns the new ones); with bit 2 new it calls 0xf53560(W):
`+0x1ca6` (the clearance's first-update flag) = (`+0x89` == 0), `+0x89` = 1, batch enables 0x29ba9f0(1, 8, 0x20).
Per frame 0xf56fe0 sets `+0x89` from HeroMacroState vf 0x60(4) and reads the basis from whichever of these components the
actor has: HeroStateWallRunMoveLocal 0xb25eed0, WallCrawlToWallRunLocal 0xb25cea0, WallCrawlToWallRun 0xb25cda0,
WallRunSyncRelativeAnim 0xb25f3c0, WallRunAnimEntry 0xb25d0a0, WallRunJump 0xb25e260, WallRunLeap 0xb24c240; before
them it sets up (0, 1, 0) and zeroes the offset (+0x74..+0x7c), so ToLedge, Idle, AnimToWallRun, CornerHook,
CornerSling and TopMount run the probe on that default with the normal kept. SyncRelativeAnim and AnimEntry (vf20,
then their normal +0x230 / +0x1bc; wp::state_up): up is the actor's forward ([actor] +0x20, matrix row 2, not its
up) minus its part along the flat normal, normalized, and (0, 1, 0) when that is more than 0.8 along the normal.
wallrun_basis_oracle (0xf56fe0 with one of the two or no component): 500,000 cases, 1,000,000 checks, 0
mismatches; mutations 4/10, 6 equivalent (the 0.8 tie, NaN operand orders that one NaN input makes alike). Without the activation the clearance (`+0x1c8c`) is never measured: the jump
hunt's side rays sit on ray 0 and fan A (clearance > 2) is never issued.

## Recordings

- `dev/wallrun-survey1` (re/specs/wallrun/survey.spec, swing_jump_chain pad): 373 Motion frames, 11 entries;
  every local helper runs except 0x1427620.
- `dev/wallrun-dev1` (first harness/hook/specs/testset/wallrun.spec, same pad): 382 Motion frames, 14 entries;
  0x1427500 and 0x1427620 not called.
- `dev/wallrun-dev6` (wallrun.spec with the receiver hooks wr_recv, wr_ranim, wrx_c590, wrx_volfaces, wr_move;
  same pad): 3,960 frames, 538 Motion frames, 14 OnEnter calls, 11 entries, 391 TransitionJump calls (4 jumps).
  The reference for wallrun_replay and the host snapshot data/gta/tuning/wallrun.tswr8 (TSWR0007 without the
  assistant component, now hosted).
- `dev/wallrun-dev7` (wallrun.spec at f34868c with the wrj_* jump hooks): one HeroStateWallRunJump (26 frames, 123
  TransitionWallRunJump calls with the ledge ok, 3 top crest tries). The reference for wallrun_jump_replay and the
  jump part of the host snapshot (wallrun_tuning.py dev/wallrun-dev6 dev/wallrun-dev7; dev5's configs differ from
  dev6's only in heap pointers, which the tool's equality check rejects).
