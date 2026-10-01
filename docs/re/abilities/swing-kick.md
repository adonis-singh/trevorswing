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
- `HeroStateMeleeTweakSync` vf27 0x1257030 (the kick start, once) sets the warp target +0x50c from mode +0x574 (0: the target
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
  machine. It needs an enemy target.

## Recording dev/swingkick-1 (10-01)

peter_tower save, a Hunter Patrol crime, driven live (`.agent/volumes/live.py`), specs `swing_kick.spec` +
`state-machine.spec`, 4439 frames. Jump (melee held in the air) → `sk_tm_melee` 0x1108c30 returns 1 →
HeroStateMeleeTweakSync + Local OnEnter → OnExit ~100 frames later → Fall/Jump.

| frame | +0x570 | +0x574 | target +0x13c | frames to OnExit |
|---|---|---|---|---|
| 14375 | 1 | 0 (target object) | 0x308d15 | 107 |
| 15664 | 1 | 2 (hero + heading) | 0 | 102 |
| 15987 | 1 | 2 | 0 | 50 |

The first is a kick on an enemy; the other two came after the fight with no enemy. The hunter issued 288
anchor searches (0xf3de10) while enemies were near.

## Motion (static, 10-01)

- vf30 0x1257310 is the motion step. Phase byte +0x560: 0 windup (0x125b7c0, until anim time >= +0x57c, then
  warp setup 0x1258660), 1 warp (0x125b330, until anim time >= +0x578), 2/3/4 recovery (0x125bb60). Each writes
  the frame displacement to rdx.
- Warp setup 0x1258660: distance from the hero to the target +0x50c picks a row of a 0x40-byte table (distance
  range +0x28/+0x2c, rate range +0x30/+0x34, cap +0x38); samples the clip root motion over [+0x57c, +0x578]
  (0x28cbd60) and sets the playback rates +0x5a8/+0x5ac so the root motion covers the distance; the anim rate
  setter is 0x28ce590.
- Phase 1 displacement: the motion warp at +0x45c (init 0x32d1340, basis 0x32d1dc0, position 0x32d2100 =
  context 0x32d16f0 + solve 0x32d22b0) moves the hero toward +0x50c by the end time +0x578; with +0x5c4 bit 3 a
  height clamp toward +0x528; plus the integrator 0x125aa10 (horizontal velocity +0x580/+0x588 MoveTowards
  +0x5a4 at +0x58c per second, vertical +0x584 += +0x590·dt, trapezoid displacement).
- Per-frame hooks for all of these are in `swing_kick.spec` (tws_update, tws_motion*, tws_integrate, warp_*,
  tws_anim_*), for the second recording.

## Port (`port/abilities/swing_kick.cpp`, 10-01)

All of the state's motion is ported and checked against the exe by `swingkick_motion_oracle` (the originals run
in-process with every engine call patched to a recorder; 5 x 1M random cases, 0 mismatches, 599340d):

- `Begin` = vf27 0x1257030: melee base start, warp target by mode (0: root locator; 1/2: hero + SetLen(heading,
  remaining root XZ travel) * scale, y + remaining root height), `WarpSetup` when startTime <= 0, else
  `WindupSetup` 0x1258e10 (frame alignment, approach point 0x125a920, mover velocity with the anim-tag damping and
  move bit 11 target speed; phase 0), then the hunter aim (0xf3d8f0 at the target object or 0xf3d860 at start).
- `Step` = vf30 0x1257310: phase 0 runs `WarpSetup` once anim time >= startTime; phase 1 sets flags bit 2 once anim
  time >= endTime, and on the next frame ends the warp: `EndWarp` 0x12593b0 (f56c 2: melee end, state vf36, mover
  flags, mover vertical speed limited by the last 0.066 s of root height, root state reset, phase 2), `EndWarpAir`
  0x1259180 (f56c 4: in the air the limit from the next 0.033 s, anim request 0x17ea5606 with a 0.2 s anchor blend,
  phase 4; on the ground f56c = 2 and `EndWarp`), or the plain melee end into phase 3. Then the phase's motion:
  `Phase0` 0x125b7c0 / `Phase1` 0x125b330 after `UpdateTarget` 0x1259840, `Phase2` 0x125bb60 for phases 2-4; phase 4
  on the ground first plays the land clip 0x28320e0e and returns to phase 2.
- `WarpSetup` 0x1258660 with `AlignFrame` 0x1259d80 and `KickFrame` 0x1257bf0 (target object, TargetSpaceChecker
  free direction, locator), `Integrate` 0x125aa10, `CollisionAvoidance` 0x125a3a0, `WarpPos` 0x32d2100.
- Every engine read and write is a virtual of `swingkick::Engine` (`msm2/abilities_swing_kick.h`); a host
  implements those.
- `Exit` = vf13 0x1256430: melee base exit, anim rate 1, melee end, CeilingCushioner release, channel 7 (0xab2650),
  attack end 0x10b6c30, hunter reset 0xf3d7a0, [cache+0xa8] vf11(+0x5c0), targeting +0x1503e = 0, vertical reset
  0x10537b0, root component handle +0x458 released and zeroed.

## What Los Santos must provide

GTA peds as targets (position, velocity, a hit reaction). That is combat-port territory: a GTA version
would detect the ped along the swing arc, play the kick clip and apply a ragdoll impulse.

## Port size

The kick motion is about 1,500 decompiled lines (vf27, vf30 and its three phases, the warp setup, the motion
warp, the integrator) plus the hunter and the melee clip's root motion. The WAM graph pick is not needed: the
host triggers the kick itself (in the air, ped within SwingKickMeleeRange, melee held).
