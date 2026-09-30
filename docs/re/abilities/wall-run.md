# Wall run

Status: located at summary level (entry, states, per-frame, configs); the steering and speed code is
not decompiled in detail. Spec: `re/specs/abilities/wall_run.spec`.

Player text: push the stick toward a wall and hold ACTION_WALL_RUN (`kWallRun` 0x74465ea1, read in the
HTM input update 0x113d250); also entered from swings and web wings when hitting a wall.

## Entry

HTM slot 185 (+0x5c8) TransitionWallRun 0x1127070 (≈3.5 KB). Callers (`slotcallers 5c8`): Run vf28
0x1304730, the shared air CheckTransitions 0x12e8950 (not while diving), Swing 0x1330070, SwingCorner
0x1384e80, WingsuitGlide 0x14378d0, ZipToWall, DodgeToWall, Swim, WallGrasp, WallCrawlMove, the wall-run
sub-states (Leap, CornerSling, CornerHook, RangedEntry, FallReact) and HTM vf205–207.

Steps:
1. Pick the HeroWallRunEngageConfig by context: 0x107e1e0 (holder+0x6e0), 0x107e1f0 (+0x700) or
   0x107e200 (+0x720) = standard / swing / wingsuit engage configs.
2. Wall probe `WallHunter::ImmediateWallRunAttachTest` 0xf60490 (range 3.0 m) → wall point and normal;
   0xf5f170 / 0xf5f140 store the result.
3. Angle and speed gates from the engage config (DirectionData HorzMomentumAngle*/Speed*, DistanceData).
4. Optional `WallRunHorizontalLane` markup (ClassInfo 0xb262da0) found through 0x33ddbe0 → lane setup
   0x1423c00.
5. From a swing: `ValidateWallRunPositionForSwing` 0x113e080.
6. Request HeroStateWallCrawlToWallRun (0xb25cda0) when coming from a crawl, else HeroStateWallRunMove
   (0xb25edc0), consume `kJump`.

`TryWallCrawlTransition` 0x1427930 and `WallRunSteeringAssistant::IssueVerticalClearanceTests` 0xf65770
are the related probes.

## States

| Class | ClassInfo | vtable | notes |
|---|---|---|---|
| HeroStateWallRunBase / Local | 0xb25d6a0 / 0xb25d7a0 | 0x546b1f0 / 0x546b370 | base; Local vf19 0x14142d0 (lane jumps, WallRunToWallCrawl +0x520); input helpers vf23–25 0x1414990 / 0x1414cb0 / 0x1414f90 |
| HeroStateWallRunMove / Local | 0xb25edc0 / 0xb25eed0 | 0x546d0a8 / 0x546d1b8 | main run |
| HeroStateWallCrawlToWallRun | 0xb25cda0 | | crawl → run |
| HeroStateWallRunLeap, CornerSling, CornerHook, FallReact, RangedEntry, ToWallCrawl, Jump, LaneJump, Idle | | | sub-states |

WallRunMoveLocal:

| RVA | role |
|---|---|
| 0x14211e0 | OnEnter (3.9 KB): speed transfer from the entry velocity (VerticalImpactSpeedRetention, HorizontalOffset*) |
| 0x1428000 | phaseA per-frame (4.1 KB): WallRunSteeringAssistant, speed, wall following |
| 0x1422150 | CheckTransitions (3.6 KB): Swim +0x700, WallRunJump +0x5e8, WallRunLeap +0x5d0, PointLaunch +0x400, ZipToVent +0x3f8, Jump +0x2c0, +0x618 …; RequestTransition CornerHook, Idle, EnterPortal |
| 0x1422f60 | OnExit |

## Config

- `configs/hero/hero_wallrunconfig.config` (HeroWallRunConfig, 0x1d8): SpeedSetupConfig,
  SteeringSetupStandard / Indoor, JumpSetupDefault refs; SpeedStickMin/Max, VerticalImpactSpeedRetention,
  VerticalOffsetSpeedRetention, HorizontalOffsetAngle/Retain Min/Max, IdealWallOffset, StepUpHeight,
  JumpUpHeight(Horz), StepDownHeight, FallDownHeight, FallLandHeight, WallFall*, CornerSlingData,
  CrestVaultData, camera fields.
- `hero_wallrunengage_{standard,swing,wingsuit}` (HeroWallRunEngageConfig),
  `hero_wallrunspeedsetup_standard` (WallRunSpeedSetupConfig), `hero_wallrunsteeringsetup_{standard,indoor}`
  (WallRunSteeringSetupConfig), `hero_wallrunjumpsetup_standard` (WallRunJumpSetupConfig),
  `ropeconfig_wallruncrest` (HeroRopeConfig).
- Values: `data/msm2/configs/core/wallrun_wings.txt`.
- HeroTraversalConfig `LedgeGrabEngage.VertToleranceWallRun`, `ActionRewardData.WallRunCornerData`.
- Volumes: `WallRunSpeedOverrideVolume`, `WallRunCameraUpVolume` (optional).

## What Los Santos must provide

- Building walls as collision the wall probes can hit (shape tests against GTA map collision). GTA
  building collision is coarse but vertical faces are there.
- Ledge/top detection (StepUp/JumpUp/Fall heights) needs probes along the wall; corners need probes
  around the edge. These are all ray/sphere casts, no markup.
- Lanes (`WallRunHorizontalLane`, `WallRunShaftLane`) and override volumes are optional authored data.

## Port size

`ability HeroStateWallRunBase HeroStateWallRunMove HeroStateWallCrawlToWallRun HeroStateWallRunLeap
HeroStateWallRunCornerSling HeroStateWallRunCornerHook HeroStateWallRunFallReact HeroStateWallRunToWallCrawl
1127070`: 215 functions, 131 KB. A first port with only WallRunMove + entry + jump-off is roughly
WallRunMoveLocal (73 functions, 56 KB) plus 0x1127070.
