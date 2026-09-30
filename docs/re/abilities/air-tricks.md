# Air tricks

Status: located. Mostly animation: the motion is the HeroStateJump air motion. Spec:
`re/specs/abilities/air_tricks.spec`.

Player text: hold ACTION_TRICKMODE and push the left stick in the air.

## Input

HTM input update 0x113d250 (runs every frame, reads kTrickMode, kMelee, kWallRun, kSprint, kWingsuit,
kJump, kRoll, kSwing, kAimMode, kMoveX/Y):

- `kTrickMode` 0xf73d4998 held: `+0xaf8` = held time, `+0xafc` = released time.
- `+0xb02` (trick requested) = held time > 0.07 s, kept for a short release grace (`+0xafc` < limit).
- Accessibility setting 0x5e (player settings 0xb6c9270): toggle mode, `+0xb00` flips on each press.
- While trick mode is active `kMelee` 0x2221b6d3 is disabled and re-enabled after (the buttons overlap),
  `+0xb01` tracks that.

## Entry

HTM slot 257 (+0x808) TransitionAirTrick 0x1133780. Callers: `HeroStateJumpLocal::vf32` 0x12ea7a0 (shared
by the Jump family), HeroStateWingsuitGlideLocal CheckTransitions 0x14378d0, 0x143d520 (wingsuit).

- Not when HTM `+0x7c0` bit 5 or `+0x7c4` bit 11 is set; needs `+0xb02` (or the force argument).
- Direction from the stick (`+0x7a8`, `+0x7b0`, normalised), `+0x700`, `+0x708`; or from a given trick
  descriptor (`param_2+0x10..0x54`).
- Builds a Jump TransitionData (0x12c2aa0, 0x12ded50) with jump type 0x38 and id 0x11 (default) and
  requests HeroStateAirTrick2.

## States

| Class | ClassInfo | vtable | notes |
|---|---|---|---|
| HeroStateAirTrick2 | 0xb242f10 | 0x5453038 | child of HeroStateJump, size 0x4e8 |
| HeroStateAirTrick2Local | 0xb243000 | 0x54531e0 | child of HeroStateJumpLocal |

| RVA | role |
|---|---|
| 0x12c2680 / 0x12c25f0 | processor OnEnter / OnExit |
| 0x12c3750, 0x12c3350 | processor phaseA (trick chain and animation selection) |
| 0x12f0380 / 0x12f08d0 | inherited Jump motion / update (the actual movement) |
| 0x12c3ba0 | driver OnEnter (CameraTargetBlender) |
| 0x12c3cf0 | driver CheckTransitions: AirDash +0x118, WebZip +0x3e0, power jump +0x130, venom dash +0x128, SwingCorner +0x3c8, PointLaunch +0x400, … and the shared air checks |
| 0x12c4040 | driver vf29: landing / wall perch (+0x190), Fall (+0xb0) |
| 0x12c3ee0 | driver OnExit |

## Config

- `configs/hero/hero_trickconfig_peter.config` and `configs/hero/hero_trickconfig_miles.config`,
  HeroTrickConfig (size 0x4b0): `UpChain` +0x30, `DownChain` +0xf0, `LeftChain` +0x1b0, `RightChain`
  +0x270, `ReverseFallChain` +0x330, `FastFallChain` +0x3f0. Each TrickModeData holds `PoseName`,
  `TransitionIntoPose` and `ChainTricks.{Up,Down,Left,Right}Name(+Loop)` animation names, for example
  `Trick_Back`, `Trick_Mode_to_Back`, `Trick_Back_to_Left_Loop`. Peter and Miles differ only in these
  names.
- `configs/hero/hero_trickrewardconfig.config` (TrickRewardConfig): focus/cooldown rewards per trick.
- Perks: TrickCooldowns (`skill_perk_traversalability_trickcooldowns`, Multiplier 1.5),
  TraversalAbilityTrickChargePerk (consumer 0x1163800), AerialEscapadesPerk (0x10ece70).
- Swing-kick variants of the trick clips exist (`Trick_*_ReSwing_Kick`), see `swing-kick.md`.

## What Los Santos must provide

Nothing. The clips come from MSM2's animsets (retargeting workstream).

## Port size

`ability HeroStateAirTrick2 1133780 -x HeroStateJump`: 32 functions, 10.6 KB beyond the Jump state.
