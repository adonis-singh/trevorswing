# Dive

Status: located. Spec: `re/specs/abilities/dive.spec`.

MSM2 has two different "dives". Neither is a separate state for the player dive.

## 1. Player dive (ACTION_FALL_DIVE, `kFallDive`)

A mode of HeroStateFall (and Jump states that share its driver code), not its own state.

`HeroStateFallLocal::vf45` 0x12d3750, called every frame while falling:

- Reads the input action `kFallDive` (0xce39bb4c) from the HeroButtonCache (ClassInfo 0xb21fc70):
  pressed with 0.25 s tolerance (0x1056720), held 0.35 s (0x1056430, two modes), or held longer than 0.6 s.
  Skipped when `+0x3b6` is set or tracker 0xf30fc0 is true.
- When the dive starts or continues (`vf19 (+0x98)` true or `+0x3a8`):
  - `+0x36c = 1` (blocks the wall-run check in the air CheckTransitions), hero flag `+0x4d1 = 1`
  - fall speed caps `+0x24c` and `+0x250` rise by 5·dt, capped at 30 (they start from the
    HeroTraversalConfig fall values)
  - `+0x3a9 = 1`, jump type `+0x354 = 0xc`, then 0x12d4e10 (dive enter: pose and animation)
- Otherwise, while falling (`vy < 0` and tracker 0xf30e80 false) the caps rise by 3·dt up to 30 and
  `+0x3a9 = 0`.

Jump type 0xc matters elsewhere:
- Air CheckTransitions 0x12e8950 passes it to TransitionSwing as `p+0x32` (dive swing, see
  `loop-de-loop.md`).
- 0x12e8950 skips HTM +0xf8 (TransitionParry) when the type is 0xc or 0x38, and ORs 4 into the
  TransitionWingsuitGlide flags when the type is 0xc (deploy from a dive keeps tracker `+0x3f8`).
- HeroTraversalConfig `DiveDodgeRollDistance` (+0x1fe0), `DiveImpact` (+0x1cd8, DiveImpactSetup),
  `ActionRewardData.DiveData.CooldownPerSecond = 4`.

## 2. Swing-fail dive (HeroStateAirDive)

Played when the swing trigger is held but no anchor is found for a while.

| Class | ClassInfo | notes |
|---|---|---|
| HeroStateAirDive | 0xb2427f0 | processor, small |
| HeroStateAirDiveLocal | 0xb2428f0 | OnEnter 0x12bd2e0 (`AllowEarlyTransitionEvent`), CheckTransitions 0x12bd530 |

Entry: HTM slot 126 (+0x3f0) 0x111c4e0, called from `HeroStateJumpLocal::vf34` 0x12ea910 (not while
`+0x36d`/`+0x374`, not when tracker state is 2 or 4) and HeroStateAimModePreFire OnEnter.
Conditions:
- `HTM+0xab0 == 0` (once per airtime; set to 2 on entry), `HTM+0xb54 >= 0.0001`, `HTM+0xad8` time gate,
  HTM `+0x7d0` bit 8 clear
- `HTM+0xb54` (time without an anchor while holding swing) >= `SwingFailDiveData.FailTime` (+0x7b8)
- mover `+0x6e0` >= `SwingFailDiveData.MinGroundHeight` (+0x7bc) and height above ground >= that + 4
- 0x1453e60 on `HTM+0x710` false, 0x11491b0 on pointer-cache+0x258 true
- anim `Air_ToDive` 0x5601bf52

Exit: CheckTransitions 0x12bd530 → HTM +0xb0 TransitionFall with jump id 0xb once the early-transition
event time (`+0x144`) passes.

Config: HeroTraversalConfig (`configs/herotraversalconfigsunsetoverdrive/...`, the main hero's
traversal config despite the name) `SwingFailDiveData` +0x7b0: FailTime +0x7b8 (C++ default),
MinGroundHeight +0x7bc = 40. Getter 0x107e070.

## What Los Santos must provide

Ground height below the hero (a downward probe) for the height gates. Nothing else.

## Port size

- Player dive: `ability 12d3750 12d4e10 12d4a10 -x HeroStateJump`: 3 functions, 0.8 KB, on top of the
  Fall state port.
- Swing-fail dive: `ability HeroStateAirDive 111c4e0`: 12 functions, 2.8 KB.
