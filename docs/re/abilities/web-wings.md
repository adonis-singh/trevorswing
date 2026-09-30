# Web wings (wingsuit), wind tunnels, slipstreams, updrafts

Status: located (states, entry, per-frame integrator and its sub-steps, configs); the individual
sub-step functions are not decompiled yet. Spec: `re/specs/abilities/web_wings.spec`.

Player text: Web Strike in the air toggles web wings, or hold Swing and tap Web Strike (hold mode).

## Input and entry

HTM slot 141 (+0x468) TransitionWingsuitGlide 0x1120960. Callers: HeroStateJumpLocal CheckTransitions
0x12e8950, HeroStateSwingLocal CheckTransitions 0x1330070, CombatChoreoBaseLocal, WingsuitTunnelLocal
0x1445280, 0x14483f0.

- Input test 0x1138ee0: `kSwing` 0xcd07a28 held and `kWingsuit` 0xa8f5e0e4 pressed (tolerance 0.2 s), or
  `kWingsuit` alone when accessibility setting 0x5a (toggle mode) is on. `+0xb01` must be clear.
- Height gate in 0x1138ee0: min(height above ground, mover `+0x6e0`) > 12 m, or > 24 m when HTM
  `+0x801` bit 6 is set and speed `+0x7ec` > 16. Not while HTM `+0x802` bit 0 is set unless speed > 30.
- 0x1120960 itself: not when HTM `+0x7c4` bit 30, `+0xb1d`, or `+0x7ff` bits 4 set and 8 clear; a
  normalised value ≥ 0.75 (or a forced deploy); flag bits from the caller: 0x4 dive deploy (keeps tracker
  `+0x3f8`), 0x8 no ground probe, 0x10 ignores `+0xae5`, 0x20 anim 0xecdcf64e `Wingsuit_Slipstream_Outro`.
- Requests HeroStateWingsuitGlide (0xb25ffc0), consumes `kRoll` and `kWingsuit`. With setting 0x5a it
  sets `+0xae6 = 1` and `+0xaec = 0.7`.

## States

| Class | ClassInfo | notes |
|---|---|---|
| HeroStateWingsuitBase / Local | 0xb25fdc0 / – | common base |
| HeroStateWingsuitGlide | 0xb25ffc0 | processor: OnEnter 0x14368f0, OnExit 0x1436940, phaseA batch 0x1436c20 (WingsuitEngagePerk) |
| HeroStateWingsuitGlideLocal | 0xb2600d0 | driver, all flight logic |
| HeroStateWingsuitStop / Local | 0xb2601c0 / 0xb2602c0 | stall/stop: OnEnter 0x1442f00, phaseA 0x14435b0, CheckTransitions 0x1443030 → Fall |
| HeroStateWingsuitTunnel / Local | 0xb2603c0 / 0xb2604c0 | flight inside a WebTunnel actor: OnEnter 0x1443810, phaseA 0x1444700 / 0x1444d60, CheckTransitions 0x1445280 → Glide or Fall |
| HeroStateSlipstream / Local | 0xb24e750 / 0xb24e850 | riding a slipstream spline, LedgePath-based driver (0x1219370 / 0x12193c0), CheckTransitions 0x1354940 → +0x2a8 |

Glide driver:

| RVA | role |
|---|---|
| 0x14370c0 | OnEnter (2 KB): deploy drag transfer, CameraTargetBlender |
| 0x143fbe0 | phaseA per-frame (2.1 KB). Four unrolled sub-steps of: 0x143a690 (WingsuitDiveBoostPerk dive boost), 0x1439110, 0x14395e0 (aero drag and lift; WingsuitDragPerk / WingsuitLiftPerk), 0x143b1f0 (4.5 KB, largest; not decompiled, probably the velocity/gravity integration), 0x1441c70 (steering; WingsuitSteeringPerk), 0x143a9e0. Then 0x14387d0 (2.3 KB), 0x143ed00, 0x1442920, 0x143e620 (animation: `Wingsuit_Stall`, `Wingsuit_Slipstream_Intro/Idle`), 0x143c3a0, 0x14414f0 (wind/slipstream sampling, calls 0x102c870 in the slipstream generator code). Also camera leveling 0x143dd00, deploy shake 0x143dec0, glide shake 0x1440c10, audio 0x143f280, WingsuitDiveIntensity 0x1440430. |
| 0x14378d0 | CheckTransitions: +0x7a0, Swing +0x3b8, WingsuitStop +0x470, WebZip +0x3e0, web line +0x260, SwingCorner +0x3c8, AirTrick +0x808, drag +0x490, WallRun +0x5c8, … |
| 0x1437f10 | OnExit (WingsuitTunnelLocal clean-up, `kRoll`) |

Collision look-ahead: `WingsuitCollider::IssueLookAheadTests` 0x146ca60 (async line tests ahead of the
flight path).

## Config

- `configs/hero/hero_wingsuitconfig.config` (HeroWingsuitConfig): DefaultWingsuitActor
  `characters/hero/hero_spiderman_webwings/hero_spiderman_webwings.actor`, DeployDragData (TimeMax 1.5,
  TransferPercentFast 0.55 / Slow 0.66, TransferSpeedFast 50 / Slow 25), DamageData, PerkData
  (DragData.DragFactor [1.15, 1.0], LiftData.LiftFactor [0.85, 1.0]), UpdraftData (ApplyDuration 0.8,
  GravityBump 27, GravityTimeMin 0.35 / Max 1.25, LiftAccel 125, LiftSpeedMax 40), and the setup refs.
- `configs/hero/hero_wingsuitsetupstandard.config` (WingsuitSetupConfig): AeroDragData, BarrelRollData,
  glide/dive/steer tables (~150 values). Other setups: `_openwater`, `_sandman_*` (story).
- `configs/hero/hero_wingsuitslipstreamsetup_*.config` (WingsuitSlipstreamSetupConfig): standard, emf,
  highway, superstrong, talonchase.
- All values in `data/msm2/configs/core/wallrun_wings.txt`.
- HeroTraversalConfig `ActionRewardData.WingsuitData` (cooldown reduction 2–5).

## Wind tunnels and what they depend on

"Wind tunnels" in MSM2 are three separate placed-content systems, none of which exists in GTA:

1. **Slipstreams** (`WingsuitSlipstream` actors, `WingsuitSlipstreamGenerator` with SpawnPath 0x1028db0,
   ring handles 0x1026ed0, ping spline 0x1027340, ambient sound 0x1024070): authored splines through
   the city with rings. The glide samples them (0x14414f0 → 0x102c870) and can enter HeroStateSlipstream
   (HTM slot 145 +0x488 0x1120f70). Tuning per slipstream from WingsuitSlipstreamSetupConfig.
2. **Updrafts** (`WingsuitUpdraftVolume`): volumes that apply HeroWingsuitConfig.UpdraftData lift.
3. **Wind** (`HeroWindManager` component 0xb224620, `WindGenerator` / `WindReceiver`): directional wind
   fields from placed generators.
   Also `WebTunnel` actors (HeroStateWebTunnel / WingsuitTunnel, HTM slot 138 +0x450) for authored tunnels.

Web wings themselves (glide, dive, steer, stall) need none of these.

## What Los Santos must provide

- Plain gliding: nothing beyond ground height and look-ahead collision (async line tests against the
  world).
- Slipstreams / updrafts / wind: have to be authored for Los Santos (spline paths along avenues, updraft
  volumes over rooftops) in the MSM2 formats, or dropped. Recommended: port plain web wings first, leave
  the three wind systems out.

## Port size

`ability HeroStateWingsuitBase HeroStateWingsuitGlide HeroStateWingsuitStop 1120960 1120c40`: 190
functions, 87 KB. Slipstream + wingsuit tunnel on top: 42 functions, 17 KB (not counting the placed
actor classes).
