# Traversal dodge (HeroStateTraversalDodge / HeroStateTraversalDodgeLocal)

An airborne dodge that is a HeroStateJump child: it adds a velocity along a requested direction on top of
the Jump air motion, with air control off. Miles enters it on `web_wings` at frame 7102 (test set 17:27 and
19:57), where the air state tests stopped on its unknown driver vtable. Static RE from the exe (lead,
2026-10-01). Every driver and processor override and the entry vf33 are ported (see Port and tests).

## Classes (RTTI)

| Class | vtable | slots | size | base |
|---|---|---|---|---|
| Hero::HeroStateTraversalDodge (processor) | 0x5462fd0 | 49 | 0x4b8 | HeroStateJump (0x5446ac8) |
| Hero::HeroStateTraversalDodgeLocal (driver) | 0x5463180 | 70 | 0x3d0 | HeroStateJumpLocal (0x5446e00) |
| HeroTraversalDodgeData | 0x57da5f8 | 14 | | |

ClassInfo: processor 0xb2547a0 (vf9 0x1387de0), driver 0xb2548a0 (vf9 0x13883f0).

## Entry

Requested (processor ClassInfo 0xb2547a0) by two HeroTransitionManager functions:

- vf33 0x1106930 (HTM +0x108, 1.8 KB), TransitionTraversalDodge, ported:
  1. Gate: TM +0x802 bit 2 (input bits of 0x1102720), not TM +0x7c0 bits 14/10, not +0x7d0 bit 9.
  2. v = hero velocity +0x7a8, vy = clamp(v.y, -6, 10). cam = camera forward (+0x740, +0x748) as a unit XZ
     vector. When the angle between v's XZ direction and cam is under 50 degrees, the velocity turns onto cam:
     (s cam.x, vy, s cam.z) with s = |v.xz|.
  3. Direction: cam; with the input +0x790 more than 150 degrees off cam, -cam; between 20 and 150 degrees, the
     camera right axis (+0x720, negated when it points away from the input) flattened and normalized. Then
     HeroDodgeManager 0x1085810([cache+0x168]) may replace it: it scans its 0xa0-byte entries (count +0xa58)
     for flags +0xe0 bit 25 with +0xe4 bit 3 and hands the first to 0x1085330.
  4. Chained dodge: web-zip manager +0x4c (dodges) != 0, or the counter sum 0x1161fd0 > 1, or input within 20
     degrees with a counter set. Then vy = min(v.y, 10) (unclamped below) and the jump gravity is the hero's
     0xf2fcf0 (else 8). Gravity = vy * 2.857143 when vy > 0 (at least the jump gravity when chained), else the
     jump gravity.
  5. |v.xz| < 4: false. Velocity XZ direction against the dodge direction below -0.7 (more than ~134 degrees):
     tracker 0xf2ed10([cache+0x250], 0, HeroSwingConfig +0xec8, 1, 0), false.
  6. Request 0x13882d0 (jump data, size 0xc4, type 0x2c, +0x74 = 1, anim 0x307b620("Dodge_Air") = 0xbf687ec9,
     direction = the turned velocity's XZ, +0x58 vy, +0x5c its XZ length, +0x60 gravity, +0x64 jump gravity,
     +0x9c hero handle, +0xa4 dodge direction). Scale k = |sin(angle(velocity, direction))| * 0.95 + 0.05, raised
     toward 1 by 1 - LinearStep(|v.xz|, 8, 15); chained dodges cap it at 0.35 (the original compares the angle in
     radians with 30, so the cap always applies). +0xb0..+0xc0 = k * the five floats at 0x107db10([cache+0x80])
     +0x10c8. RequestState(0xb2547a0); unless SSM +0xe38, HeroButtonCache_Consume(0x5f911068). Returns the
     request's result.
- vf227 0x112f330 (HTM +0x718): only caller is HeroStateWaterSkidLocal vf12 0x1348ee0 (water skid); gated on
  HeroButtonCache_Pressed(0x5f911068, 0.2) or 0x11382a0.

Request fields the states copy (request = OnEnter rdx): +0xa4 Vec3 direction, +0xb0 speed, +0xb4 target
speed, +0xb8 second target, +0xbc rate, +0xc0 second rate, +0x9c entity handle, +0x91 dodge-manager arg.

## Driver overrides (all other slots are HeroStateJumpLocal's)

Fields after the Jump driver (0x3a0): +0x3a0 Vec3 dir, +0x3ac speed, +0x3b0 target, +0x3b4 second target,
+0x3b8 rate, +0x3bc second rate, +0x3c0 Vec3 dodge velocity, +0x3cc u8 first-motion done, +0x3cd u8 two-stage.

| slot | rva | does |
|---|---|---|
| vf11 OnEnter | 0x1388420 | JumpLocal OnEnter 0x12e82d0; copy request +0xa4..+0xc0 to +0x3a0..+0x3bc; +0x3c0..+0x3c8 = 0, +0x3cc = 0, +0x3cd = 1, +0x362 = 1; Tracker_SetFallMode 0xf329f0([cache+0x250], 0, 0, 0); tail 0x11620e0([cache+0x260]) |
| vf13 OnExit | 0x13884f0 | JumpLocal OnExit 0x12e8050; camera [cache+0x108]: +0x14c = 0 (8 B), +0x154 = 0, +0x158 = 0; tail 0xf41820([cache+0x280]) when set |
| vf41 AirMotion | 0x1388630 | first call: +0x144 = +0x150 (12 B, facing = stick dir), +0x3cc = 1; tail JumpLocal vf41 0x12eb300 |
| vf46 AirControl | 0x1388960 | returns false |
| vf49 PlatformDisp | 0x13885d0 | JumpLocal vf49 0x12ed340, then minus +0x3c0 |
| vf50 | 0x1388550 | JumpLocal vf50 0x12ed3b0, then minus 0.5 x +0x3c0 |
| vf56 AirDisplacement | 0x1388670 | below |
| vf60 Gravity | 0x13888e0 | below |
| vf26 | 0x13889a0 | 0x3673dc0(this, 0) ? JumpLocal vf26 0x12e9dc0 : false |
| vf29 | 0x1388970 | +0x250 = 0xf2fcf0(actor), +0x373 = 1; tail JumpLocal vf29 0x12ea620 |
| vf1, vf2, vf5, vf9 | | class plumbing (0x29ba570, destructor size 0x3d0, ClassInfo) |

vf56 0x1388670(this, ret, dir, mag, disp, spd, cp, dt) = r = JumpLocal vf56 0x12ed990(same args), then with
`v = r * (1/dt)` (x, z, y multiplied in that order, one reciprocal):

1. camera [cache+0x108]: +0x14c = v, +0x158 = 1.
2. `dot = (v.x*dir.x + v.y*dir.y) + v.z*dir.z`; if `dot > 25` (ordered): +0x3b0 = minss(+0x3b0, 1),
   +0x3ac = minss(+0x3ac, 1), +0x3b4 = 0.
3. +0x3ac = MoveTowards 0x3113c10(+0x3ac, +0x3b0, +0x3b8, dt); if +0x3cd and the result equals +0x3b0
   (ucomiss, NaN counts as equal): +0x3b0 = +0x3b4, +0x3b8 = +0x3bc.
4. +0x3c0 = +0x3ac x dir (x, y, z).
5. 0xf4a6a0([cache+0x280], &(0.5 x vel + v)) (component x, y, z each `0.5*vel + v`).
6. r += dt x vel per component (`dt*vel.x + r.x`); return r.

vf60 0x13888e0(this, ret, fin, dt) = r = JumpLocal vf60 0x12eea60; then `r = *0x145a970(&tmp, actor, &r, 1)`
with r.xy also passed by value on the stack; if `+0x25c < 0` and the pre-call `r.y < 0` and the new
`r.y == 0` (ucomiss): +0x25c (vy) = -1e-4 (0xb8d1b717).

## Processor overrides (vs HeroStateJump)

| slot | rva | does |
|---|---|---|
| vf11 OnEnter | 0x1387e10 | +0x4a8 = request dir; 0x119ed90(this, +0x4a8, 0, 0, 0.707, 0); HeroStateJump OnEnter 0x12db620; +0x498 = 0x1086810([cache+0x168], request +0x91) (dodge data); [cache+0xa8] vf10(0x400); HeroState_SetProcFlags(1); +0x4a0 = 0xbdd8d0(actor, data +0x10, +0x14, -1) +0x1c; +0x4a4 = entity of request +0x9c; audio 0x2a3eea0(0xb92f03ed) |
| vf13 OnExit | 0x1387ff0 | HeroStateJump OnExit 0x12dc930; release handle +0x4a0; HeroDodgeManager_Continue 0x1089220 when [cache+0x168]; [cache+0xa8] vf11(0x400); entity release; [cache+0x2e8] 0xab2650(7, 0) and (7, 1); audio 0xfefa7741 |
| vf37 DodgeStart | 0x1388160 | if vf39() and dodge manager +0x1d30 == 0: HeroDodgeManager_Start 0x1088d40(mgr, vf39(), 0, +0x4a8, 1) |
| vf39 | 0x1388130 | returns 9 (dodge type) |
| vf30 | 0x1388140 | tail 0x28ce590([cache+0x50], 1.0, 0) |

## Port and tests

Ported: `AirMotionDodge` in port/state/air_motion.cpp (vf41 prologue, vf46, vf49, vf56, vf60; vf50 is not
reached from vf41, JumpVf29 asks for it). Jump's vf47 0x1221550 is `jmp [vtable+0x170]`, so the dodge's vf46 also answers inside
vf56. state_air_motion runs dodge frames in sessions that have both the vf41 `crest` dump of air_crest.spec
(it covers +0x3a0..+0x3d0; state-machine.spec's `drv` is 0x3c0) and the hooks below; other sessions count
them as skipped. vf26 0x13889a0, vf29 0x1388970, vf50 0x1388550, OnEnter 0x1388420 and OnExit 0x13884f0 are ported
(port/state/traversal_dodge.cpp, msm2/state_dodge.h; OnEnter's tail 0x11620e0 is zip::ManagerDodge). Exe oracle
`state_dodge_oracle` (OnEnter, OnExit and vf50 with the Jump bases and the fall mode stubbed, both tails real):
1,000,000 cases, 9,000,000 checks, 0 mismatches, 16/16 mutations caught.

The processor's OnEnter 0x1387e10, OnExit 0x1387ff0, vf37 0x1388160 (vf39 = 9) and vf30 0x1388140 are ported in the
same file (DodgeProcOnEnter, DodgeProcOnExit, DodgeProcStart, DodgeProcRate). OnEnter sets the hero graph's
kDirection tag through the HeroState direction tag 0x119ed90 / 0x119e950 (port/state/direction_tag.cpp,
msm2/state_direction.h; twelve processors call it): the request direction in the actor frame, North within
45 degrees (cos 0.707) of forward, South within 45 degrees of back, else East or West; with the dodge's arguments
there are no diagonals. `state_dodge_oracle` runs the processor functions from the exe with every engine callee
stubbed and 0x119ed90 real: with the driver functions, 1,000,000 cases, 14,000,000 checks, 0 mismatches;
processor mutations 18/19 (survivor: the limit 0.707 one ulp higher). `state_direction_oracle`: 0x119ed90 with
0x119e950 stubbed (the local direction it passes), 0x119ed90 whole, and 0x119e950 alone, 1,000,000 cases,
9,000,000 checks, 0 mismatches, mutations 9/10 (survivor equivalent: `m > 0` vs `m >= 0`, both zero return North
first).

The entry vf33 0x1106930 is `TransitionTraversalDodge` in the same file (TM +0x790 is `dodgeInput`).
`state_dodge_transition_oracle` runs it from the exe with the request constructor, jump data setters, name hash,
counter sum and math real and the other callees stubbed, comparing the result and the call logs with the request
bytes: 1,000,000 cases, 2,000,000 checks, 0 mismatches, mutations 29/30 (survivor equivalent: the zero-length
guard of the XZ length matters only below the 4 m/s floor). The inputs have no denormals: under the game's
flush-to-zero `vminss` returns 0 for a denormal velocity, which the port's `fmin_sse` select does not.

state_air_exit
runs dodge frames (dev/air_dodge 57,893 checks, 0 mismatches). state_fall_update runs them too (the prologue
`DodgeFaceStick` before the hooked base vf41, with +0x3cc tracked per driver from OnEnter 0x1388420, which clears
it): dev/air_dodge 73 Motion and 73 Update dodge calls, 0 mismatches. The prologue is untested in effect: on every
recorded entry +0x144 already equals +0x150 at the first frame, so skipping it changes nothing.

Hooks the recording needs (dodge.spec, names used by tests/state/air_motion_test.cpp):

```
hook DodgeLocal_vf46 1388960
  callers 12eb300-12ec605 12ee9f0-12eea5c 12ed990-12ee4d3
  pre  regs
  post regs
hook DodgeLocal_vf49 13885d0
  callers 12eb300-12ec605
  pre  regs
  pre  drv    rcx 0x3d0
  post drv    @rcx 0x3d0
  post out    @rdx 12
hook DodgeLocal_vf56 1388670
  callers 12eb300-12ec605
  pre  regs
  pre  drv    rcx 0x3d0
  post drv    @rcx 0x3d0
  post out    @rdx 12
hook DodgeLocal_vf60 13888e0
  callers 12ed990-12ee4d3
  pre  regs
  pre  drv    rcx 0x3d0
  pre  fin    rdx 12
  post drv    @rcx 0x3d0
  post fin    @rdx 12
hook JumpLocal_vf49 12ed340
  callers 13885d0-1388669
hook JumpLocal_vf56 12ed990
  callers 1388670-13888df
hook JumpLocal_vf60 12eea60
  callers 13888e0-1388958
hook dodge_push f4a6a0
  callers 1388670-13888df
  pre  regs
  pre  p      rdx 12
hook dodge_floorclamp 145a970
  callers 13888e0-1388958
  pre  regs
  pre  r      r8 12
  post out    @rcx 12
```

Recordings: web_wings (testset) enters the dodge once; dev/air_dodge (dodge.spec) has 73 dodge frames.
