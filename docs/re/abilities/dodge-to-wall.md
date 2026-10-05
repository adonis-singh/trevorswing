# Dodge to wall (HeroStateDodgeToWall / HeroStateDodgeToWallLocal)

The hero dodges onto a wall a probe found, holds there and falls off. Requested by TM +0xd0 TransitionDodgeToWall
0x11050c0 (the targeting's probe block +0x14d10; HeroStateMeleeTweakSyncLocal vf27 0x125c110 for the swing kick,
HeroStateAirDodgeLocal vf12 for the air dodge) and TM +0xd8 0x1105280 (the dodge button's block +0x14b60, e.g. from
JumpLandIdle). The probes and 0x11050c0 are in [swing-kick.md](swing-kick.md) "Dodge to wall". Port:
port/state/dodge_to_wall_state.cpp (msm2/state_dodge_to_wall.h); host: gta/plugin/src/msm2host/dodgewall.{h,cpp}.

## Classes

| class | ClassInfo | vtable | size | base |
|---|---|---|---|---|
| Hero::HeroStateDodgeToWall (processor) | 0xb244c70 (registration 0x14b2c0) | 0x5454ab0 | 0x158 | HeroStateBase |
| Hero::HeroStateDodgeToWallLocal (driver) | 0xb244d70 (0x14b400) | 0x5454b70 | 0x160 | HeroStateBaseLocal |
| HeroDodgeToWallData / HeroAirDodgeToWallData / HeroDodgeOnWallData | | 0x57da670 / 0x57da6e8 / 0x57da760 | | |

Both derive from the base state classes: no driver motion vf. Processor overrides vf11 OnEnter 0x12cf4b0, vf13 OnExit
0x12cfa80; batches ClassInfo +0x00 0x12cfbf0 (motion 0x12d0700, its dt unused) and +0x28 0x12cfb80 (the entity follow
0x12d02a0). Driver overrides vf11 OnEnter 0x12d0ce0, vf12 CheckTransitions 0x12d0ed0, vf13 OnExit 0x12d0e20; batch
ClassInfo +0x00 0x12d1190 (0x12d1290). Request: the data constructor 0x12cfc60 (0x54 bytes, `DodgeToWallData`): +0x24
wall point, +0x30 normal (XZ unit), +0x3c the wall entity's handle, +0x44 its id, +0x48 the combat location
(0xfb9650), +0x4c the hit's +0x38 (a bone of the entity), +0x50 1 from TM +0xd0.

## Processor

Fields +0x100.. (`DodgeToWallProc`): +0x100 the web line handle, +0x104 entity id, +0x108 point, +0x114 normal, +0x120 /
+0x12c both in the entity's frame, +0x138 target = point + 0.3 normal, +0x144 bone (-1: the entity's transform),
+0x148 t0 = max(actor value 0x3425fd39, 0), +0x14c t1 = actor value 0xa2db0e32 (the clip's duration when negative),
+0x150 the mover's speed toward the target, +0x154 flags (0 the clip ended, 1 rate set, 2 request +0x50, 3 warp, 4 near).

- OnEnter 0x12cf4b0: State_OnEnter; the request's fields; flags = request +0x50 in bit 2, bits 0, 1, 3, 4 cleared;
  macro 0x20000; the local frame 0x12cfd10 (the inverse of the entity's transform, or of bone * transform; the point
  as is without the entity); the kDirection tag of the flat direction to the point (0x119ed90(dir, 0, 1, 0.707, null));
  0xfbb0a0 sets kCombatLocation 0x3b8958d4 to request +0x48; clip 0xe3458129 (blend -1); t0, t1; the speed: the target
  direction . HeroMoverManager vf27 0x350b910(0.2 s window, off platform) (its direction times its length); warp when
  bit 2 or speed > 4: the clip jumps (0x28ce660) to ((1 - k)(t1 - t0)) + t0, k = Sat(|point - hero| / |root motion
  t0..t1|); mover +0x77c |= 0xa0; facing rates (-8, -15, 4 pi); HeroDodgeManager +0x1cf4 = 0 and, without bit 2,
  HeroDodgeManager_Start(0x13, dir); the body size override 0x10bb290(0x107c610(config, 8)); the web line to the point
  (WebLineEventManager 0x28a42c0, 0x10330e0); the rate 0x12d0080.
- Rate 0x12d0080 (once, flag 1, while the clip has not ended): with the clip at t0 or later, the rate that makes the
  window end as the hero arrives: (t1 - t) / (distance / speed) with the warp and a speed toward the target, else
  ((Sat(distance / 3.5) 5.5) + 1) / (distance / (t1 - t)); clamped to [0.7, 1.15]. Past t1 with flag 1: rate 1.
- Motion 0x12d0700: facing = -normal flattened; until the clip ends (graph +0xa0 bit 0 clear or +0xa8 bit 0 set,
  flag 0) the rate and the warp 0x28c7f70 {target, facing, 1e30 from / forward, rates 5, max 1e5, [t0, t1), flip =
  facing . forward > 0, scaled}; its displacement while in the window, then the error to the target. The step keeps
  its part along the flat direction to the target in [0, distance]; within 0.5 m once: 0x13daca0 (z bias -81).
  HeroState_Move(step, facing, the warp's return); the feet lifted 0.2 normal (0x350d190 / 0x350d2f0 / 0x350d030 with
  world 1, rate 0); HeroTargetTrackerGame 0xf2b370(0.5 normal).
- Follow 0x12d02a0: the point and normal from the entity's frame each frame; the target.
- OnExit 0x12cfa80: macro off, HeroDodgeManager_Continue, 0xf2b220, 0x10ba890, mover +0x77c &= ~0xa0, z bias 0, the
  line released (0x29bd730).

## Driver

Fields +0x140.. (`DodgeToWallDriver`): +0x140 entity id, +0x144 normal, +0x150 (double) the actor clock when the hold
started, -1 before, +0x158 actor value 0x3bff28c9 (read once, flag +0x15c).

- OnEnter 0x12d0ce0: the fields; TM +0x9c = max(0.2, .data 0x99e7ab4 0.4) (0x113a470); camera manager +0x80 = 1,
  +0x84 = 2; 0x9d87f0(0x9d89b0(actor)); [cache+0x110] 0x10391f0(-normal); CVC collision scale 1.01 (0x3520520).
- Batch 0x12d1290: the hold starts (+0x150 = clock) once the processor's clip ended or the time in phase passes
  0x3bff28c9; every frame the normal = the processor's flattened (the actor's forward when it is 0), handed to the wall
  hunter [cache+0x288] 0xf640c0(-n), [cache+0x138] +0xa1e4, [cache+0x1e8] 0xfb7110, HeroDodgeManager +0x1d3c
  (0x108a800), [cache+0x110] 0x10391f0(-n).
- CheckTransitions 0x12d0ed0: nothing before the hold; then TM +0x2b0(0, 0), +0x5c8(0x80, 0, 0, 0), +0x1c0,
  +0xf8(0), +0x1f8, +0x170(0.2), +0x260(0, 1), +0x688(mover +0x6e0 >= 0.5 ? 2 : 0, 0, 0), +0xc8(0, 0, 0x82),
  +0x158(&normal, 0x21, 0.2, 0) (the jump press: HeroStateJumpDodge off the wall when DodgeJumpFromWall is enabled);
  then after HeroDodgeConfig +0x1140 (DodgeOnWallData.MaxTimeOnWall, default 0.33, vf10 0x1f1efa0) since the hold
  started, or any time once the entity is gone: TransitionFall(3 normal - (0, 0.01, 0), forced).
- OnExit 0x12d0e20: CVC scale reset, the hunter's wanted direction cleared (0xf5dfe0), +0xa1e4 = 0, 0xfb6360,
  HeroDodgeManager +0x1d3c = 0 (0x1085cb0), 0x10391c0.

## Combat location 0xfb9650

`CombatLocation`: the value kCombatLocation takes ([cache+0x1f0]): with macro 0x100000 (perch) 0xcebd9429 when
BeamIdle's +0x1a8 bit 3, else 0xa037459e; macro 0x1c000 or a WallGrasp processor 0x2500434; macro 0x80000
0xcebd9429; else 0x17ea5606 when mover +0x6dc <= 0, 0x28320e0e otherwise (HeroMacroState vf12 0x3480020 tests any
bit).

## Recorded

dev/air_dodge (dodge.spec union, 1503 frames) enters it twice: 5197 (script 750, TM +0xd0 from AirDodge, left by TM
+0x158's TransitionJump into AirDodge at 5205) and 5354 (907, TM +0xd8 0x1105280 from JumpLandIdle, left by Roll at
5372). Hook order (qpc): the request and both OnEnters (driver first) before HeroLocal's update, then every frame the
driver batch (its TimeInPhase) and the processor's motion (rate, layer time, HeroState_Move). The hold started at 5201
(clip 0.409 s past 0x3bff28c9 0.367 s). 0x28c7f70 ran with the clip's previous time past t1 (0x28cbf10 writes nothing)
on 12 frames (5201-5204, 5364-5371): it returned false on all (HeroState_Move turn 0), as the port answers there.

## Tests

`state_dodge_to_wall_state_oracle` (tests/state): the eight overrides and 0xfb9650 from the exe, Mat4_Mul / Inverse
real, every other callee and the TM / macro / mover manager virtuals logging stubs; 200,000 cases, 8,000,001 checks
(call logs, results, processor / driver bytes, camera manager +0x80, [cache+0x138] +0xa1e4, the actor's transform
object), 0 mismatches. `history_oracle` adds vf27 0x350b910 (with vf23 0x350b700): 1,000,000 cases, 0 mismatches.
`warp_oracle` checks 0x28c7f70's unwritten case outside the window (all but the return value). `kick_host`
kick_wall: the kick meets the wall, the hero dodges to 0.3 m off it, holds and falls off at 3 m/s.
