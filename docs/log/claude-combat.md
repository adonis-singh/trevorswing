# claude-combat log

Owner: claude-combat (Claude), worktree data/worktrees/claude-combat (branch claude-combat), scratch
data/scratch/claude-combat. Workstream: step 2 of the agreed order, ground combat: MSM2's ground melee
(HeroStateMeleeSynced and what the WAM picks) with GTA peds as targets, the combat words MSM2 derives from enemies,
and no fatal on X near peds. RE notes: docs/re/melee-synced.md.

User decision (via the coordinator, verbatim): "bro gta peds are also enemies, i wanna be able to attack anyone".
Every living human ped counts as an MSM2 enemy (animals do not; a ped in or on a vehicle is a rider).

## 10-06 Ported (exact, oracle-gated)

- HeroStateMeleeSynced (port/state/melee_synced.cpp): vf10, the vf11 chain (vf21..vf28), batches A / B / C, vf13,
  vf36, the gravity events vf40 / vf41, vf43, the finisher event. state_melee_synced_oracle: 30000 cases (210000
  checks) at the commit, 1.4 M checks on the default run now, 0 mismatches.
- The melee edge guard toward a target 0x1458a50 (port/state/ground_motion.cpp GroundMotionBlockedToward):
  state_ground_motion_oracle 200000 cases, 0 mismatches.
- wamtarget: the ground hold 0xfb0f90, the finisher pick 0xfaded0 and lock refresh 0xfb56d0 (targeting kind 6), the
  ground-to-air check 0xfb7de0, the ground reach test 0xfb7f70, the knock-up / finisher filter flags 0x40 / 0x80 and
  their bias blocks (wamtarget_oracle 40000 cases, 0 mismatches; dev/wamtgt-3 replay 283 checks, 0 mismatches), and
  the target picker's activation vf0 0xfacb00 (wamtarget_picker_activate_oracle, 2000 images, 0 mismatches). The
  "not ported: targeting kind 6" and "filter flag 0x80" throws are gone (merged bbd05ccdf).
- CombatTracker 0xa596f0 (port/state/combat_tracker.cpp): state_combat_tracker_oracle 300000 cases, 0 mismatches,
  three mutants caught.
- RateScaleToMatchIncomingSpeed 0x1248fc0 (port/state/rate_scale.cpp): state_rate_scale_oracle 300000 cases,
  0 mismatches, three mutants caught.

## Hosted (gta/plugin/src/msm2host)

- melee.h / melee.cpp HostMeleeSynced: the ground combo (combo_ground_1/2/3, enders), launchers, ground pound
  landings, and every WAM move whose HeroStateType is Synced. CheckTransitions 0x1249e80 through KickHost.
  STAND-INs (named in melee.h): the SyncedAnimManagerGame (motion = the hero clip's root motion in the attack
  heading plus a horizontal warp to 0.56 m from the target at SyncedAnimImpactEvent, the dev/combat-1 contact
  distance; facing kept from the clip start; participant tag 0x93c5124a = 0x7ad14d6d), and the bots' synced
  reaction (the move start's hit packet, HostWam::takeStartHits, applied as World::hitPed at the impact time: the
  seam step 3 replaces).
- ported.cpp: the combat words. World::enemies = living human peds within 50 m; HTM vf12's loop sets +0x7ec,
  +0x801 bits 6 / 7 and +0x802 bit 4 (20 m while bit 3 was set, riders excluded); the CombatTracker runs per frame
  (CombatTrackerPrius defaults = MSM2's live values). The jump configs' override entries 0xf3c0d0 / 0xf3c610 (dumped
  from dev/combat-1) apply while +0x801 bit 6 is set. TM +0x170 (melee) is wired in idle, run, land and roll.
- TweakSync for every TweakSync move (SwingKick, AirToGround = the air punch into a ped, OffWallAttack,
  PerchAttack): the clip from the hero graph (KickClip); the root component window STAND-IN = the hero clip's
  SyncedAnimStartEvent .. SyncedAnimImpactEvent (matches MSM2 on Peter's 0x5d236361 and Miles' 0x40077f22); the
  WebLineLocationOffset offsets; a StartWebLineEvent's rope type other than kSwing (566169ab7); the warp end with
  f56c 2 takes HeroMoverManager vf22 0x350b810 = the mover history's average velocity (de34cb419).
- Air melee: MeleeAir's rate scale through the port; the combat jump overrides switch per call.
- Plugin log columns tm801, tm802, combat, melee_move, melee_targets, melee_state, pick_*, wam_peds. The rebase
  had doubled them (the row shifted and printf read past its arguments); one set since c8ae9fcf7. Sessions combat1-6
  have the first tm801 / tm802 / combat right and the later columns wrong.
- GTA peds carry kAwareOfHero 0x200000 always (ea2c37ddc; every ped is an enemy fighting the hero). Before, a ped
  not in GTA combat was stealthable from behind (WAMIsTargetStealthableNode 0xfd8450: behind, not aware, hit react),
  X picked StealthKill / StealthKillFront, and the host threw "a move without a HeroStateType" (GTA fuzz seed 12007
  legion; reproduced in combat8 behind_ped and on a downed ped in down_taps_ped). 19 of Peter's 82 action nodes have
  no HeroStateType in the asset (finishers, ParryAttack, BackAttack, WebYankAttack, StealthKill*, BlockBreaker);
  0x1108c30 dereferences it without a test (1108e52), so MSM2 starts those moves outside TM +0x168. Ground stealth
  takedowns are not hosted.
- Not hosted: HeroEmoteManager's passive lock 3 (with every ped an enemy the combat state is 2 near peds, so the
  lock is never held; the host has no avoid component either).

## Verified in GTA (gta5b, combat.py segments, mazebank)

combat7-20261006-194608 (de34cb419), no fatal in any segment:
- ground_taps_ped: the WAM picks the ped, combo_ground_1 -> 2 -> 3; three hits of 10 damage, knockback 3 (ragdoll).
- launch_ped: opener then the launcher: 10 damage knockback 3, 10 damage knockback 9. The ped is knocked down, not
  launched (step 3).
- ground_taps_crowd (3-4 peds): combo plus ender (20 damage, knockback 6).
- jump_x_ped: X in the air near a ped picks AirToGround (swing_kick state) twice, each hits the ped (10 damage).
  Before: fatal "WebLineLocationOffset offset" (combat4), "rope type other than kSwing", then "melee velocity
  (f56c 2 warp end)" (combat6).
- downtown_travel (60 s of swinging, zipping, wall running from Maze Bank, heading 180): combat state 2 in 3393 of
  3681 hosted frames; +0x802 bit 4 (X is melee) in 1351 of 1851 airborne frames (73.0%) and 1364 of 1830 ground
  frames (74.5%); bit 3 (X is an air trick) in 352 airborne frames (19.0%). So downtown X becomes melee about three
  times out of four.

combat9-20261006-204244 (ea2c37ddc), no fatal: behind_ped (X behind a ped facing away: the ground combo, not
StealthKill), down_taps_ped, run_x_behind, ground_taps_ped, y_taps_ped.

Fuzz (gta/harness/freeplay_fuzz.py offline, tse_game of cfd2c3c72, 60 scripts each): seed 12000: 1 finding (below
all geometry, air_pillbox); seed 13001: 2 (below all geometry, air_pillbox; stuck run/wall_crawl, air_integrity). No
wamtarget, kind 6, flag 0x80 or web rope throws.
GTA fuzz (freeplay_fuzz.py gta, gta5b, 20 scripts each, 1800 frames): seed 12000 on de34cb419: 4 findings (3 below
all geometry at air_low_strawberry, 1 "a move without a HeroStateType" at 12007 legion, fixed by ea2c37ddc); seed
13001 on de34cb419: 0 findings; seed 12000 on ea2c37ddc: 0 findings. No kind 6 / flag 0x80 / web rope throws in any.

## Videos (~/Desktop/trevorswing-videos/combat on the Mac, each with a .txt)

ground_taps_ped.mp4, launch_ped.mp4, ground_taps_crowd.mp4, jump_x_ped.mp4 (combat7), sbs_ground_combo.mp4 (MSM2
dev/combat-1 27-34 s next to GTA ground_taps_ped; a diagnostic side-by-side, not a timing match).

## Left

- MSM2 enemy reactions (step 3): MSM2 sends the hit packet to each guest's HitReactGame, whose synced reaction plays
  the guest clip the SyncedAnimManager anchors to; launchers put the enemy in the air, air combos juggle. The host
  peds get GTA damage plus ragdoll. Step 3 needs the bot hit-react clips, the bot side of the synced pairs, and
  then the full SyncedAnimManagerGame (anchor solve 0x36a25d0 from the guests' clips) instead of the warp STAND-IN.
- MeleeAir with a target (SyncedAnimCreate throws), TM +0x140 jump-to-air (needs HitReactGame and
  HeroStateJumpToAirTarget).
- HeroStateMeleeIntoCollision: not ported; the WAM only picks it with WAMCollisionFinder records, which GTA has
  none of.
- Dodge-at-target and the spline dodge: need a threat source for the dodge manager (enemy attacks).
- Parry and counters: need attack telegraphs from enemies (HeroStateParry runs on B with an incoming attack).
- Stealth takedowns, finishers, BackAttack, BlockBreaker, WebYankAttack, ParryAttack: actions without a
  HeroStateType; MSM2's route for them (outside TM +0x168) is not found yet.
- TweakSync: the warp window and target modes are STAND-IN beyond the two recorded clips.
- With every ped an enemy, the jump override entries are in force near any ped downtown (lower sprint / parkour
  jumps, slower swing jump speeds), and the passive lock is never held.
