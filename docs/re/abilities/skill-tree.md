# Skill tree and upgrades that change traversal

Status: located (data side complete; code consumers located for every perk that has one).
Dumps: `data/re/skilltree.txt`, `data/re/traversal_perks.txt` (from the config dumps).

## System

- `configs/system/system_progression.config`: `SkillSections` (Shared, Peter, Miles) with skill nodes
  (row, column, prerequisites, PerkItemConfig asset), and `StatTracks` (level-gated upgrades; the
  traversal track is "HERO_STATS_TRAVERSAL_TITLE").
- `system_progression_rewards`: RewardLists that grant perks at story or level points.
- A skill is a `PerkItemConfig` (`configs/equipment/skill_*.config`, `skill_perk_*.config`) whose
  `PerkPrius.Type` names a perk component class (`<Name>PerkPrius` → `<Name>Perk` component on the
  hero actor). Code tests for the perk with the component lookup `0x29bea20(actor+0x58, ClassInfo)` (or
  0x29bd860) and reads tuning from the component.
- Several perks have no parameters; their effect is hard-coded or reads `HeroWingsuitConfig.PerkData`.

## Peter vs Miles

All traversal skills are in the Shared section and available to both. The Peter and Miles sections are
combat only (Iron/Symbiote abilities vs Venom abilities). Traversal differences between the heroes are in
per-hero configs, not skills: `hero_uniqueheroconfig_peterparker` / `_basemiles` (run speeds, turn
rates, mover config), `hero_freerunconfig` / `_basemiles`, `hero_trickconfig_peter` / `_miles` (trick
clip names only), `hero_aimmode_miles`.

## Traversal skills (Shared section)

| Skill (node) | Perk class | Effect | Code consumer |
|---|---|---|---|
| SlingshotLaunch (r1c7, root) | SlingshotLaunchPerk 0xb6b6720 | unlocks slingshot | TransitionSlingshot 0x111bd60 |
| LoopDeLoop (r2c7) | SwingLoopPerk 0xb6b7810 (+ CornerTetherPerkPrius in PerkLevels[0]) | loop from a dive | TransitionSwing 0x1119d70 |
| CornerTether (r3c7) | CornerTetherPerk 0xb6b0be0 | unlocks swing corner | 0x111a870, 0x1138bb0 |
| PowerLeap (r4c8) / PowerJump (r4c6) | slotted abilities `slottedability_traversalvenomdash` / `_traversalvenomjump` (cooldown 90, focus 100) | venom dash / venom jump traversal | HTM +0x128 0x11076e0, +0x130 0x1107910 |
| AerialEscapades (r5c7) | AerialEscapadesPerk | air trick extras | 0x10ece70 |
| BounceUp, AirSwap, LeapOffBounce (r2c2–r4c2) | none (flags) | bounce / air swap moves | not traced |
| WebSwingCombo (r5c2) | none (`skill_swing_kick_combo`) | swing kick combo (see `swing-kick.md`) | WAM combat graph |

## Traversal stat track and rewards (tuning changes)

| Upgrade | Level | Perk | Changes |
|---|---|---|---|
| WingsuitLift "Longer Glide" | 0 | WingsuitLiftPerk | HeroWingsuitConfig.PerkData.LiftData.LiftFactor [0.85 → 1.0]; consumers 0x14395e0 / 0x143cbd0 |
| PointLaunchBoost | 0 | PointLaunchBoostPerk | point launch boost; 0x13a5ae0 |
| SwingMomentumBoost_1 | 9 | SwingMomentumBoostPerk 0xb6b7910 | raises the momentum cap; HeroTraversalTracker f2fe00 / f30000 |
| WingsuitSteering | 13 | WingsuitSteeringPerk | Accel/Decel/SpeedScale 1.05; 0x143cc50 / 0x1441c70 |
| WingsuitDiveBoost | 29 | WingsuitDiveBoostPerk | AeroScale 0.8, BoostAccel 30, BoostCap 60, BoostTime 5, DiveTime 1.5 / 3 / 4, 0.85; 0x143a690 / 0x143f7d0 |
| SwingMomentumBoost_2 | 32 | SwingMomentumBoostPerk (second level) | momentum cap again |
| Acrobat mod | – | PointLaunchExitSpeedPerk | BaseSpeedBump 0.5, CapBump 5, InputSpeedBump 4; 0x13a5ae0, 0x13a90d0 |
| SwingJumpBoost (reward) | – | SwingJumpBoostPerk 0xb6b7710 | MomentumBoostScale 1.25, SpeedBoostScale 1.33 on swing release; 0x1338550, Swing_ComputeRelease 0x1338830 |
| SlingshotLaunch_FastCharge (reward) | – | SlingshotLaunchFastChargePerk 0xb6b6620 | ChargeSpeedModifier 1.5; 0x13129f0 |
| TrickCooldowns (reward) | – | TraversalAbilityTrickChargePerk | Multiplier 1.5; 0x1163800 |
| WingsuitDrag (reward) | – | WingsuitDragPerk | DragFactor [1.15 → 1.0]; 0x14395e0 / 0x143cb40 |
| ChargeJump_FastCharge (reward) | – | ChargeJumpFastChargePerk | ChargeSpeed 1.5, ChargeTime 0.667; 0xf34cb0 |
| perk_swing_kick_damage | – | damage modifier on WAM tag kSwingKick | ×1.1 damage |
| – | – | TraversalAbilityBoostPerk | 0x107e0e0 / 0x107e150 |
| – | – | TraversalChargeBoostPerk | selects the "Boosted" charge data; 0x1135770 / 0x1396590 |
| – | – | ChargeJumpPerk | registered, no consumer found |

## Host perk set (selectable)

`gta/plugin/src/msm2host/perks.{h,cpp}`: `PerkSet::parse(spec)` with spec = optional preset (`save`, `all`,
`none`) then perk names, `-Name` removing one (e.g. `save,SwingJumpBoost,-WingsuitLift`); unknown names throw.
`Perks()` is the host's selection (`save` until `SelectPerks`). Each perk's data is its prius object in MSM2 layout
(8-byte header, reflected fields at their `data/re/reflect.tsv` offsets, config values), which is what MSM2's data
getters return.

The recording save owns `SlingshotLaunch, SwingLoop, CornerTether, SwingMomentumBoost ×2, WingsuitDiveBoost,
WingsuitLift, WingsuitSteering, PointLaunchBoost, TraversalChargeBoost, AerialEscapades` (the `save` preset) and
none of the reward perks (SlingshotFastCharge, SwingJumpBoost, WingsuitDrag, ChargeJumpFastCharge,
PointLaunchExitSpeed, TrickCharge). Evidence, `perks` test (`tests/perks/perks_test.cpp`):

- every hero component table in the 18 test-set sessions (`ctab` of HeroStateFall_OnEnter, `comps` of
  zip_launchvel; one entry per class) holds exactly the `save` classes;
- SwingMomentumBoost: 26,420 `trk_bonus` reads on dev/tracker-1 all return (0.5, 0.5) (the class defaults; both
  configs are empty), and each frame's +8 / +0xc sums read a multiple of 2 components;
- WingsuitDiveBoost / Steering data (`ww_perkdata` / `ww_perkdata2`) on dev wings1 and wings7: 9,908 reads equal
  the built prius bytes (DiveTime 1.5 / 3 / 4, 0.85, BoostTime 5, Accel 30, Cap 60, AeroScale 0.8; scales 1.05);
- no `perk_mod` (fast charge) or `pl_speedperk` (exit speed) data read in any session, and `fn_1596290`
  (SwingJumpBoost) never returned data.

Not recorded (the save lacks them), so built from the configs and reflection only: SwingJumpBoost (+8
SpeedBoostScale 1.33, +0xc MomentumBoostScale 1.25), PointLaunchExitSpeed (Base 0.5, Input 4, Cap 5), and the two
fast-charge `PerkSimpleModifier`s (type +0x20, value +0x24 at prius +8: slingshot ChargeSpeedModifier 1.5,
charge jump ChargeTimeModifier 0.667; the config's ChargeJump ChargeSpeedModifier is not a reflected member). Their
type is not in the configs; it is taken as kMultiply (2), since configs name kSet / kAdd when they use them and no
config names kMultiply. For the slingshot (base 1.0) the type makes no difference.

| Env call (port header) | Perk | PerkSet answer | Host answer before the perk set |
|---|---|---|---|
| `WingsEnv::HasPerk(ci)` (abilities_web_wings.h) | Wingsuit DiveBoost / Drag / Lift / Steering | `hasClass(ci)` | snapshot `owned[]` (= save) |
| `WingsEnv::PerkData(ci)` | DiveBoost, Steering | `wingsData(ci)` | snapshot bytes (= save) |
| `SwingReleaseWorld::jumpBoostPerk` (state.h) | SwingJumpBoost | `swingJumpSpeed()` | tuning snapshot (null) |
| `SwingOnExitEnv::MomentumPerk` (state_swing_proc.h) | SwingJumpBoost | `swingJumpMomentum()` | tuning snapshot (1) |
| `TrackerHost/UpdateHost::BonusSum(off)` (tracker.h) | SwingMomentumBoost ×2 | `momentumBonusSum(off)` | 1.0 |
| `AirCheckEnv::DivePerk` (state.h) | SwingLoop | `has(Perk::SwingLoop)` | false (MSM2: true) |
| zip launch 0x1396590 setup (zip.cpp) | TraversalChargeBoost | `has(Perk::TraversalChargeBoost)` | standard setup (MSM2: boosted) |
| `SlingshotEnv::FastChargePerk / ChargeBoostPerk` | SlingshotFastCharge / TraversalChargeBoost | `slingshotFastCharge()` / `has` | not hosted |
| slingshot unlock (TransitionSlingshot 0x111bd60) | SlingshotLaunch | `has` | not hosted |
| `SwingCornerEnv::Perk` | CornerTether | `has(Perk::CornerTether)` | not hosted |
| `ChargeJumpEnv::FastChargePerk / BoostPerk` | ChargeJumpFastCharge / TraversalChargeBoost | `chargeJumpFastCharge()` / `has` | not hosted |
| launch `SpeedPerk / BoostPerk` (launch.h) | PointLaunchExitSpeed / PointLaunchBoost | `exitSpeed()` / `has` | not hosted |
| trick cooldowns 0x1163800, AerialEscapades 0x10ece70 | TrickCharge, AerialEscapades | `has` | not ported |

## For the port

Treat every perk as unlocked (fully upgraded hero) unless the demo wants progression. Then the port needs
only the perk constants above, not the progression system. The recorder should be run on a save with all
traversal skills unlocked so the recorded behaviour matches.
