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

## Where the kick runs (static, 10-01)

- `MeleeSwingPointHunter` is a hero component (ClassInfo 0xb1f40b0, size 0x1a0, registration 0x108300): batch A
  0xf3d350, batch B 0xf3d2d0, reset 0xf3d780. Batch B runs for enabled instances (+0x25 bit 0 set, bit 1 clear)
  and issues two ray sets every frame:
  - `IssueSwingKickAsync` 0xf3de10, when +0x48 bit 0: 24 rays (6 yaw steps of 0.628 rad × 4 pitch steps), 100 m
    long, from the target position +0x94 (taken from the handle at +0x90, +0x30 of its object) raised 1.5 m;
    handles at +0xa0, count +0x100. These find web anchors around the enemy.
  - `IssueIronWhiplashAsync` 0xf3d9e0, when +0x48 bit 1 or 2: 3 pitches × 5 yaws (±35° around the heading from the
    velocity at +0x10c..+0x114), from the hero +1.5 m, two rays each; handles +0x118 / +0x154, counts +0x194 / +0x190.
- Readers of the component: `WAM::WAMGraphAttackPicker` vf7 0xfc50d0 (caches the hunter's and the
  WAMGraphInstanceManager's component handles, +0x1c, at picker +0x54 / +0x58), `HeroStateMeleeTweakSync`
  vf13 0x1256430 (OnExit: hunter reset 0xf3d7a0) and vf27 0x1257030, `HeroStateMeleeIronWhiplash` vf13 0x124de60,
  `Hero::HeroLocal` vf0 0xf00800, and helpers 0x124e490..0x125b22d of the melee states.
- `HeroStateMeleeTweakSync` vf27 0x1257030 (per frame) sets the warp target +0x50c from mode +0x574 (0: the target
  object's position; 1/2: the hero position plus the heading at +0x144 scaled by +0x5b8, height from the anim root),
  runs the warp 0x1258660 (when +0x57c <= 0) or 0x1258e10, and with +0x570 == 1 points the hunter at the enemy
  (0xf3d8f0 with the target handle +0x13c, or 0xf3d860 with the point +0x524). TweakSync is a general
  motion-warped melee state; the swing kick is the mode with the hunter.
- Input (move list `uimoveslist.config`, text from `loc_en.bin`): "In the air: Hold [ACTION_MELEE]", "Hold
  [ACTION_MELEE] while in the air to swing kick into an enemy." The combo skill (`skill_swing_kick_combo.config`)
  adds "On impact with Swing Kick: [ACTION_WEB_STRIKE]", a follow-up that lifts the enemy higher.
- Range (`heromeleeconfig.config` SwingKickMeleeRange): MaxRangeXZ 9 m, MaxRangeBottom −10 m, snap angle 70° at max
  range and 90° at min range, IgnoreAngleRange 2.
- So the swing kick is a melee attack that the WAM combat graph picks against an enemy (tag `kSwingKick`), and it
  plays in `HeroStateMeleeTweakSync` using an anchor from the hunter. It is not a branch of the swing state
  machine. It needs an enemy target, and no recording so far has one (no session has `sk_issue` calls).

## What Los Santos must provide

GTA peds as targets (position, velocity, a hit reaction). That is combat-port territory: a GTA version
would detect the ped along the swing arc, play the kick clip and apply a ragdoll impulse.

## Port size

Not estimated: the WAM graph and melee states are the combat system (hundreds of KB). A GTA-only kick
(target sweep + clip + impulse) is small and does not need the MSM2 combat code.
