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

### Aim mode (the LT that the slingshot needs)

Ported in `port/aimmode/manager.cpp` (`msm2/aim_manager.h`) and `port/state/aim_mode_idle.cpp`
(`msm2/state_aim_mode_idle.h`); exe oracles `aim_manager_oracle`, `state_aim_mode_idle_oracle`; replay
`aim_mode_replay` (spec `aim_mode.spec`); hosted by `HostAimManager` and HostGround (docs/log/claude-aim.md).

- HeroAimManagerLocal ([cache+0x128], ClassInfo 0xb21f680, 0xcab0 bytes; activation vf0 0x10455e0): its batch
  0x10461a0 -> 0x104d500 calls the update 0x104c100 every frame (0x104d500 first writes the RemoteHackManager and
  InvestigationScannerControl handles +0xba78 / +0xba7c). The update sets the SyncField value +0x68 (the aim type every
  `[cache+0x128] +0x68` reader takes): 1 once the aim binding (kAimMode 0x514d1888; 0xff5f38cd with the
  [cache+0x78] selector in mode 4) has been held longer than 0.11 s (0.35 s while RT 0xcd07a28 is also held; 0 with
  byte 0xbb50cf8 and mode 4), when allowed: not +0xc9ae, actor not hidden (0x3362cc0) and alive (0x34711b0), no macro
  0x800000, 0x10471a0 (selector modes 4/6 need a combat action with flag bit 15), the hero camera active (0x105e270)
  or 0x105e100 / macro 0x10000 / a lock-on +0xca74, and a HeroAimModeConfig. +0xc994 holds the hold time, +0xc9ad
  the "let go since the last exit" latch (cleared while the binding is held, by its press edge 0x29df5b0 when
  AimingRequiresRepress). Game setting 0x53 (0xbbc910) switches to the band queries 0x29de910 and [cache+0xb8] +0x7f0.
  The aim control 0x99e7514 (3 in the image) gives type 2 by its analog threshold ([cache+0x328] +0xf0/+0xf4), the
  toggle button 0x80cf9ef5 or a combat action's +0x624. Entry: ability lock 0x2d set 2, 0x1047340 -> 0x104b180 (the
  aim slow motion: TimeScaleData StartDelay into +0xc998), MinAimModeDuration into +0xc990, event 0x5f280337; type 1
  also cuts the camera (0x105bf70, with +0xb9e0) and sets the camera mover's +0x282. Exit: +0xc9ad, 0x1047450,
  event 0x4d18dd01, lock 0x2d released, +0x282 = 0 and the cut.
- TM +0x298 0x110f3c0(anim, force): HeroStateAimModeIdle with IdleData (type id u32 0xb24edbc, anim into +0x2f with
  flags bit 3), unless TM +0x801 bit 4, the aim type 0, +0x7c4 bit 6, +0x84 bit 2, +0x800 bit 1, a combat action with
  vf+0x3d8, the stick past 0x99c1820 (unless force) or already in AimModeIdle. Callers: Idle's vf20 (0x1622dd14),
  TransitionIdle with the aim set, AnimTransition's AimIdle slot (JumpLandIdle's window).
- HeroStateAimModeIdle (0xb24ed40, Idle's 0x170) / Local (0xb24ee40, 0x188): processor vf11 0x1356ed0 (Idle's, then
  HeroWeaponManager +0x888 = 3, +0x87c = 1 / +0x884 frame), vf13 0x1356f10 (graph rate 1, three layer-0 tag pins,
  0x115b440), vf25 0x1356fd0 (0x21fdeac3 while HeroWeaponStateFiring exists, else 0xa75c7bf0 / 0x3d19d259 /
  0xecb475a5 by the actor's clips), vf26 0x1357060 (time scale in [0.1, 1], 1 for mode 3); driver vf11 0x13572f0
  (+0x180 = the weapon manager's handle, 0xfc6450), vf13 = Idle's, vf19 0x1357560 (Idle's, then a combat action's aim
  facing from vf24 0x1357340), vf20 0x1357600 (0x115e000 && Idle's vf20, whose +0x3e0 TransitionWebZip(2) reaches
  TransitionSlingshot), vf21 0x1357640 (TransitionRun(2) or, aim type 0 for over 1 s, TransitionIdle with 0x26d562c7
  / 0x99ffbd0d). Its batches differ from Idle's: 0x13570e0 sets the graph rate only, 0x1357800 builds no message,
  0x1357880 is Idle's phase B.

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
