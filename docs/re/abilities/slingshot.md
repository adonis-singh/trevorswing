# Slingshot (charged web catapult)

Status: all of it ported (`port/abilities/slingshot.cpp`): charge, CheckTransitions and launch (difftest
`abilities_slingshot`); the entry TransitionSlingshot 0x111bd60, the driver OnEnter 0x1311330 / update 0x1312880
(aim 0x1312420) / OnExit 0x1311690 and the processor OnEnter 0x130fab0 / update 0x1310b20 / OnExit 0x130ff80
(exe oracle `abilities_slingshot_oracle`, random cases). Behind the env and stubbed in the oracle: the web line
visuals 0x13111f0 / 0x1310fa0, the anchor bone follow 0x13106b0, and the line event lookup (0x3256dd0 always
answers none there). Hosted from the ground (`gta/plugin/src/msm2host/slingshot.{h,cpp}`, Ported's ground check after
the point launch, launch into the air driver's SwingJump type 0x12); STAND-INs listed in slingshot.h. Spec:
`harness/hook/specs/testset/abilities_slingshot.spec`. Log: `docs/log/re-traversal.md`.

The hero plants two web lines on the ground, pulls back while charging, and is launched forward. Player
text: hold Aim + Jump on the ground, release to launch. Gated by the SlingshotLaunch skill.

Not covered here: `HeroStateAutoLaunchSling` / `HeroStateSlingToPoint` (sling off a perch or ledge, HTM
slot 129 +0x408 0x111d9d0, HeroTraversalConfig `SlingDataGround/Air/Fast/SlingFromPerch`). Those are part
of the point-launch family documented in `docs/re/webzip-pointlaunch.md`.

## States

| Class | ClassInfo | vtable | notes |
|---|---|---|---|
| HeroStateSlingshotPlant (processor) | 0xb2492b0 | 0x5458e20 | web visuals, anims |
| HeroStateSlingshotPlantLocal (driver) | 0xb2493b0 | 0x5458ef8 | charge, aim, launch |

| RVA | role |
|---|---|
| 0x130fab0 | processor OnEnter: MovingSurfaceRider, anims `Slingshot_Charge_Ground`, `_Idle_Ground`, `_ChargeToJump_Ground`, `_Perch` variants |
| 0x1310b20 | processor phaseA: BendableLine web visuals (two lines to the anchors) |
| 0x130ff80 | processor OnExit |
| 0x1311330 | driver OnEnter |
| 0x13129f0 | driver phaseA: charge timer. Charge rate × `SlingshotLaunchFastChargePerk` (0xb6b6620, ChargeSpeedModifier 1.5) |
| 0x1312420 | driver phaseA: aim steering from `kMoveX` 0x04453c00 / `kMoveY` 0x73420c96 |
| 0x1311540 | driver CheckTransitions: on release calls 0x1311f20 |
| 0x1311f20 | launch: velocity from 0x1396590 (shared launch-velocity solver, applies `TraversalChargeBoostPerk`), momentum reward via HeroTraversalTracker f37ca0 / f37bf0 / f2d830 (aero), then HTM +0x3c0 TransitionSwingJump with jump id 0x12 |
| 0x1311690 | driver OnExit |

The launch arc itself is HeroStateSwingJump with the TransitionData built by 0x1311f20 (JumpHeight,
TimeToPeak*, SpeedOut* from the config). HeroStateSwingJump belongs to the core swing port.

## Entry

HTM slot 125 (+0x3e8) 0x111bd60. Callers: HeroTransitionManager vf124 0x111b670 and
HeroStateAimModePreFire OnEnter 0x1357b50.

- `kAimMode` 0x514d1888 and `kJump` 0xd69724b0 held, hero on the ground.
- `SlingshotLaunchPerk` (0xb6b6720) required, unless the ground context type is 0x12 (super-slingshot
  pole, see below). Debug byte 0xb223c42 bypasses.

## Exit

CheckTransitions 0x1311540: on release, launch (HTM +0x3c0 → HeroStateSwingJump); cancel paths return to
idle through the normal ground transitions.

## Config

`configs/hero/hero_slingshotconfig_standard.config`, HeroSlingshotConfig (size 0x200), getter 0x107dc30
(pointer cache +0x80). Values in `data/msm2/configs/core/traversal.txt` (line ~2555).

- `SlingshotSetupStandard` +0x30 and `SlingshotSetupSuper` +0xf8, both HeroSlingshotSetup:
  `ChargeTimeZero` (+0x38 / +0x100), `ChargeTimeFull` (+0x3c / +0x104), `ChargeZero`, `ChargeFull`,
  `ChargeFullBoosted` (HeroSlingshotData: JumpHeight, TimeToPeakLevel/Up/Down, SpeedOutLevel/Up/Down),
  `MomentumReward`, `AeroReward`.
- `CameraData` +0x1c0.
- Standard ChargeFull SpeedOutLevel = 57.

## World data

- Flat ground to stand on (normal ground state).
- Super slingshot only: `SuperSlingshotPole` / `SuperSlingshotZone` markup (ground context 0x12).

## What Los Santos must provide

Nothing beyond ground collision for the standard slingshot; the anchors are visual only. Skip the super
variant (no markup in GTA).

## Port size

`python3 re/statedump.py ability HeroStateSlingshotPlant 111bd60 -x HeroStateSwingJump`: 42 functions,
20.1 KB own code. 0x1396590 (launch solver) is shared with point launch.
