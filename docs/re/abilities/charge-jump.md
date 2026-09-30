# Charged jump

Status: charge build-up 0xf34cb0 and IsChargeReady 0xf30f00 ported (`port/abilities/charge_jump.cpp`), difftest
`abilities_charge_jump`; the launch (TransitionGroundJump 0x110f620) not ported yet. The per-charge launch arc
is the normal HeroStateJump motion with ChargeJump data. Spec: `harness/hook/specs/testset/abilities_charge_jump.spec`.

Player text: hold Swing + Jump and release (standing), or hold and release Jump while sprinting.

## Pieces

| RVA | role |
|---|---|
| 0xf348e0 | HeroTraversalTracker per-frame update (from 0xf2d190); calls 0xf34cb0 |
| 0xf34cb0 | charge update. Charge amount at tracker `+0x2fc`, timers `+0x300` / `+0x304`. Builds only while the current state is HeroStateIdle, Run, Roll, BeamBase, SprintMount or VaultDismount and the HTM input tests 0x1138660(tm,0/1), 0x1138590, 0x1138aa0, 0x11389c0 pass. Charge rate × `ChargeJumpFastChargePerk` (ChargeSpeed 1.5, ChargeTime 0.667). Events `HeroJumpChargeStart` 0x23a215dc, `HeroJumpChargeEnd` 0x1ba4fc2e, `HeroJumpChargeFull` 0x52d6ed37. Zeroes the charge when the input is released or HTM `+0x7c0` bit 5 is set. |
| 0xf30f00 | IsChargeReady: `+0x2fc > MinCharge - 0.0001`, MinCharge from ChargeJumpIndoors (+0x1d94) when 0x11389b0 (indoors) else ChargeJumpStandard (+0x1cf4) |
| 0x1103080 | HTM slot 13 (+0x68) TransitionIdle: when tracker `+0x2fc > 0.0001` it requests HeroStateIdleChargeJump (ClassInfo 0xb2504c0, anim `Stand_ChargeJump_Intro` 0xf6231f8b) instead of HeroStateIdle (0xb2503d0) or AlertedIdle (0xb24f340) |
| 0x110f620 | HTM slot 85 (+0x2a8) TransitionGroundJump: `kJump` release (not with `kAimMode`, which is the slingshot), `HeroSprintJumpStartEvent`, and `HeroChargeJumpTriggered` 0x03ec7a17 when 0xf30f00 is true. Requests HeroStateJump (or SplineDodge) with the charge data. Called from every ground state's CheckTransitions (Idle vf20 0x1363bf0, Run vf45 0x1305920, Roll, JumpLand…) |

HeroStateIdleChargeJump (processor 0xb2504c0, vtable 0x545f0a0; driver 0xb2505c0, vtable 0x545f1c8) is
HeroStateIdle with a crouch pose: OnEnter 0x1362c10, phaseA 0x1362960, driver phaseA 0x1364850 (facing,
HTM +0x6a8), driver vf22 0x1362f40 (HTM +0x68 back to Idle).

## Config

HeroTraversalConfig (`configs/herotraversalconfigsunsetoverdrive/...`, getter 0x107e070):

- `ChargeJumpStandard` +0x1ce8 and `ChargeJumpIndoors` +0x1d88, HeroChargeJumpSetup:
  ChargeTime +0x08, MinCharge +0x0c, VertZero / VertFull / VertFullBoosted (JumpHeight, TimeToPeak,
  TimeToFall), HorzZero / HorzFull / HorzFullBoosted (plus HorzSpeed).
- Standard values: VertFull 40 m / 1.5 s / 2.0 s, VertFullBoosted 50 / 1.7 / 2.5, HorzFull 28 m/s
  10 m, HorzFullBoosted 32 m/s 12 m. ChargeTime and MinCharge are C++ defaults (not in the asset).
- "Boosted" is selected by `TraversalChargeBoostPerk` (0x1135770 / 0x1396590).
- `SprintJumpMomentum` +0x1cb8: BuildSpeed 1.5, JumpValueMax 0.85.

## What Los Santos must provide

Ground under the hero, and (optional) an indoor flag for the Indoors setup. For the port, "indoors" can
be taken from GTA interior ids.

## Port size

`ability HeroStateIdleChargeJump 1103080 f34cb0 -x HeroStateIdle`: 21 functions, 8.2 KB. The launch uses
the HeroStateJump motion (see `ground-entry.md`); 0x110f620 is 2.9 KB of its own.
