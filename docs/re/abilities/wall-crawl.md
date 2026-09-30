# Wall crawl

Status: located at summary level (entry, states, per-frame, mover processors, config). Spec:
`re/specs/abilities/wall_crawl.spec`.

The hero sticks to any wall or ceiling and walks on it. Entered by jumping or dodging into a wall,
running into a wall, landing on one from the air, or zipping to a wall.

## Entry

HTM slot 160 (+0x500) 0x1122ad0 (TransitionWallCrawlEnter, 1.5 KB):
1. Surface check 0x146ad80(point, normal) and the current wall target (pointer cache +0x288,
   `WallHunter`, 0xf5f120).
2. Branches on the current state: InteractWallTunnelEnter goes to HTM +0x538 (WallCrawlMove) / +0x530
   instead; BeamBase, WallCrawlPerch, CeilingHang and WallGrasp have their own cases.
3. `kJump` / `kRoll` held checks and consumption (jump-into-wall and dodge-into-wall entries, inside the
   state-specific branches).
4. Builds the enter data (0x13e14b0, 0x13e22e0) and requests HeroStateWallCrawlEnter (0xb25a3d0).

Other entries: WallCrawlPerch (+0x190 from Fall/Run/AirTrick), WallRunToWallCrawl (+0x520),
ZipToWall, PerchToWallCrawl. Wall probes: `WallHunter::ImmediateWallCrawlAttachTest` 0xf60c40,
`ValidatePointForWallCrawl` 0xf64b70.

## States

| Class | ClassInfo | vtable | notes |
|---|---|---|---|
| HeroStateWallCrawlBase / Local | 0xb259ed0 / 0xb259fe0 | 0x5442818 / 0x5442a00 | base; Local phaseB 0x13dca40 |
| HeroStateWallCrawlEnter / Local | 0xb25a3d0 / 0xb25a4e0 | 0x5468a30 / 0x5468b00 | transition onto the wall: OnEnter 0x13e0cd0, phaseA 0x13e2380, Local phaseA 0x13e38e0, CheckTransitions 0x13e2ac0 → Move +0x538 / SplineMove / Perch |
| HeroStateWallCrawlIdle / Local | | | idle on wall, CheckTransitions 0x13e7f10 |
| HeroStateWallCrawlMove / Local | 0xb25ac30 / 0xb25ad40 | 0x5469078 / 0x5469198 | moving |
| HeroStateWallCrawlCorner, Perch, ToJump, ToStand, ToFall, Spline* | | | sub-states |

WallCrawlMoveLocal:

| RVA | role |
|---|---|
| 0x13e9ff0 | OnEnter |
| 0x13ee5e0 | phaseA: movement input |
| 0x13dca40 | phaseB (shared with base): surface tracking |
| 0x13eb1f0 | vf19 (5.4 KB): main per-frame move on the surface (WallCrawlTracker, WallCrawlSurfaceProbe, WallCornerHunter) |
| 0x13ea460 | CheckTransitions: +0x5a0 (Perch/Enter/ToFall), +0x68 Idle, +0x5a8 ToStand, +0x598 ToJump, +0x2a8 ground jump, WallRun +0x5c8, … |
| 0x13eadf0 | OnExit |

Mover: the hero mover switches to `MoveProcessorGroundWallCrawl` (IssueProbes 0x152db90) and
`MoveProcessorBodyWallCrawl`, i.e. the engine mover follows the surface normal. That is engine code
shared with the Lizard boss (`LizardWallCrawlMoveProcessorGround`).

## Config

No dedicated asset. Tuning comes from:
- HeroTraversalConfig: `WallClimbConfig` (+0x90: TurnSpeedGain -1.5, TurnSpeedDamp -15, TurnSpeedMax 300,
  Lean*), `WallClimbSearchData` (+0xc0), `WallGraspConfig` (+0x78: FallDelay 1).
- HeroMoverConfig (`heromoverconfig_peterparker` / `_firsthero`): `GroundOverrideWallCrawl` (+0x90:
  GoodGroundSlope 80, OrientGain -7, OrientDamp -20, Step heights -100), BodySizeList `kWallCrawl`.
- UniqueHeroConfig speed tables (shared with ground movement).
- Camera: `AimContextWallCrawl`, `AimContextWallCrawlCeiling`, `AimContextWallCrawlGround` in
  SharedHeroConfig.

## What Los Santos must provide

Collision on walls and ceilings that probes can walk: the surface probe casts short rays around the hero
along the current normal every frame and needs continuous surfaces with usable normals. GTA building
collision is coarse and often has gaps, slanted proxies or missing undersides, so crawling will follow
the collision shell, not the visual building. Corners work if the probes find the next face.

## Port size

`ability HeroStateWallCrawlBase HeroStateWallCrawlEnter HeroStateWallCrawlIdle HeroStateWallCrawlMove
HeroStateWallCrawlCorner HeroStateWallCrawlPerch 1122ad0 -x HeroStateIdle HeroStateRun HeroStateJump`:
247 functions, 138 KB (includes combat and interaction checks reachable from Idle). The mover processors
(MoveProcessorGroundWallCrawl / BodyWallCrawl) come on top and are engine code; a GTA port would replace
them with its own surface-following using GTA shape tests.
