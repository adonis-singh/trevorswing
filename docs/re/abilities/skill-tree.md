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

## For the port

Treat every perk as unlocked (fully upgraded hero) unless the demo wants progression. Then the port needs
only the perk constants above, not the progression system. The recorder should be run on a save with all
traversal skills unlocked so the recorded behaviour matches.
