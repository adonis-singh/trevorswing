# Swing corner (corner tether)

Status: driver ported (`port/abilities/swing_corner.cpp`: OnEnter, update with the SwingCornerCollision path
queries, motion, CheckTransitions and the exit jump), difftest `abilities_swing_corner`; entry 0x111a870 not
ported. Spec: `harness/hook/specs/testset/abilities_swing_corner.spec`. Log: `docs/log/re-traversal.md`.

"Swing corner" and "corner tether" are the same ability: the hero webs a building corner and pivots
around it at speed. Player text (localization): hold Dodge and push the stick toward the building while
passing a corner. It is gated by the CornerTether skill (`CornerTetherPerk`).

## States

| Class | ClassInfo | vtable | size | notes |
|---|---|---|---|---|
| HeroStateSwingCorner (processor) | 0xb253fa0 | 0x5462490 | 0x100 | OnEnter 0x13849e0, OnExit 0x1384a80 (tiny) |
| HeroStateSwingCornerLocal (driver) | 0xb2540a0 | 0x5462550 | 0x1a8 | all logic |

Driver functions:

| RVA | role |
|---|---|
| 0x1384bb0 | OnEnter. Looks up `SwingCornerMarkup` (ClassInfo 0xb21b6d0) on the target; its `AllowBoostCornering` (+8, default 1) goes to `this+0x1a5`. Stores pivot `+0x144`, entry velocity `+0x150`, radius `+0x174`. |
| 0x1385460 | phaseA batch, calls 0x1385fa0 per instance |
| 0x1385fa0 | per-frame update; calls the functions below in order |
| 0x1385d50 | speed boost and momentum (reads HeroSwingCornerConfig via 0x107dd20) |
| 0x10062e0 / 0x10060f0 / 0x10057f0 / 0x10058e0 | SwingCornerCollision (ClassInfo 0xb21b5e0): StartPathCollision, result readers, IssueArcCollision. `+0x180` = free arc distance |
| 0x1386420 | motion: rotate around the pivot, speed `MoveTowards(+0x160, target, accel +0x164)`, Slerp of facing, then mover set 0x3514920 (kinematic) |
| 0x1385530 | target-speed setup (constants 8 / 16 / 30 / 10 / 20) |
| 0x1385b10 | effect through pointer-cache +0x108 (purpose not resolved) |
| 0x1385730 | animation: `Corner_Swing_Intro` 0x7a884251, `Corner_Swing` 0xba7797c6, mirrored variants, `Aim_Vertical` |
| 0x1386ce0 | accessibility "Slow Corner Timescale" (player setting 0x5c) on 0x149f97420 id 0x1a |
| 0x1384e80 | CheckTransitions (see below) |
| 0x13852d0 | OnExit |

## Entry

HTM slot 121 (+0x3c8) `TransitionSwingCorner` 0x111a870. Callers: HeroStateSwingLocal CheckTransitions
0x1330070, HeroStateJumpLocal CheckTransitions 0x12e8950 (Jump, Fall, AirTrick share it), AirTrick2Local
0x12c3cf0, WingsuitGlideLocal 0x14378d0. Conditions, in order:

1. `CornerTetherPerk` (ClassInfo 0xb6b0be0) present on the hero, or debug byte 0xb223c44.
2. `kRoll` (0x5f911068, Dodge) pressed; also input gate bits HTM `+0x802` / `+0x7ff`.
3. HTM `+0x7d4` >= 0.5, horizontal speed >= 12 m/s, vertical speed in [-25, 15] (25 in one branch),
   |dot(stick, velocity)| <= 0.7 (stick has to point sideways).
4. Target: a `HeroSwingCornerTargeting` component (0xb223940) if present, otherwise a fan of 5 sync rays
   of 20 m rotated by ±0.1745 rad (10°) around the velocity (0x2c00950 on world 0x149f57530). A hit must
   be more than 4 m away.
5. RequestState HeroStateSwingCorner with the target actor handle.

0x1138bb0 is the same input test (also perk gated) used by 0x10fea70 / 0x10ff050 for UI and prompts.

## Exit (driver CheckTransitions 0x1384e80)

1. HTM +0x5c8 TransitionWallRun (0x1127070).
2. HTM +0x3b8 TransitionSwing (0x1119d70) if the swing trigger is held.
3. HTM +0xe0 TransitionJump (0x1105420) if time in state < 0.11 s.
4. On release, time > 10 s, or arc collision distance < 50: RequestTransition HeroStateJump
   (0xb245e90) with an ExitData launch (anim `Corner_Swing_Outro` 0x72d0676f, jump id 0x17).

## Config

`configs/hero/hero_swingcornerconfig.config`, class HeroSwingCornerConfig (size 0xd0), getter
0x107dd20 (pointer cache +0x80). Values in `data/msm2/configs/core/swing.txt`.

- SpeedBoostData +0x30: AccelDelayTime +0x38 … DecelSpeed +0x58
- MomentumData +0x60: BuildTimeMin +0x68 … AeroBuildCap +0x88
- ExitData +0x90: ExitSpeedMin +0x98 … ExitBoostTimeMax +0xc8

The asset only overrides ExitData.HeightMax 12, HeightMin 6, SpeedBoostData.DecelDelayTime 4,
DecelSpeed 5. Every other field keeps its C++ default, which has to be read from the HeroSwingCornerConfig
constructor (not done) or from a recording of the config memory (the spec dumps it).

HeroTraversalConfig `ActionRewardData.SwingCornerData.CooldownReduction = 8` (ability cooldown reward).

## World data

- Building collision reachable by sync rays (the fallback path needs nothing else).
- Optional: `SwingCornerMarkup` on actors (disables the speed boost when AllowBoostCornering = 0),
  `HeroSwingCornerTargeting` component (targeting help). Neither is required.

## What Los Santos must provide

Ray casts against building collision (GTA `StartExpensiveSynchronousShapeTestLosProbe` or the async
variant) for the 5-ray fan and the arc collision (SwingCornerCollision issues a path of line tests).
No markup. Works anywhere there is a building corner.

## Port size

`python3 re/statedump.py ability HeroStateSwingCorner 111a870 1138bb0`: 33 functions, 19.9 KB of own
code (plus 50 shared engine functions: math, collision, animation). The collision helpers at
0x10057f0..0x10062e0 are included.
