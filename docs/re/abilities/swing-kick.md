# Swing kick

Status: partial. It is a combat attack run by the WAM combat graph, not a traversal state. Target search
and data are located; the hand-off from the swing into the attack is not traced. Spec:
`re/specs/abilities/swing_kick.spec`.

Player text: hold Melee while swinging to kick an enemy at the end of the swing.

## What is known

- Target search: `MeleeSwingPointHunter::IssueSwingKickAsync` 0xf3de10 (async sweep for an enemy along
  the swing arc), called from 0xf3d2d0 and 0xf3f3e0 (virtual functions of the hunter).
- Range: `HeroMeleeConfig.SwingKickMeleeRange` (+0xf8).
- The attack is picked by the WAM graph (`WAM::WAMGraphAttackPicker` 0xfc4d70) with tag `kSwingKick`;
  combos counted by `WAMSwingKickComboMoveCounter`, `WAMComboTagHelperSwingKickCombo`,
  `WAMTarget.OverideSwingKickComboMaxInARow`.
- The swing CheckTransitions 0x1330070 has no melee slot. The melee states (HeroStateMeleeAir, Synced,
  Unsynced …) are reached through HTM +0x168 0x1108c30, which the Jump-family motion 0x12f0380 calls.
  So the kick probably starts from the combat system once the swing releases into a jump.
- Kick-to-re-swing clips from air tricks: `Trick_*_ReSwing_Kick` (Back, Fwd × Back/Front/Left/Right).
- Upgrades: `skill_swing_kick_combo` (WebSwingCombo node, flag only), `perk_swing_kick_damage` (×1.1 on
  kSwingKick), `LeadSolesPerk.SwingKickFlybackMult`, `KickFlipPerk` (0x12f1fd0).

## What Los Santos must provide

GTA peds as targets (position, velocity, a hit reaction). That is combat-port territory: a GTA version
would detect the ped along the swing arc, play the kick clip and apply a ragdoll impulse.

## Port size

Not estimated: the WAM graph and melee states are the combat system (hundreds of KB). A GTA-only kick
(target sweep + clip + impulse) is small and does not need the MSM2 combat code.
