# WAM targets: the melee target pick (claude-wam-targets, 10-06)

Owner: claude-wam-targets (Claude), worktree data/worktrees/claude-wam-targets, scratch data/scratch/claude-wam-targets.
Parent: claude-wam ([wam.md](wam.md)): the WAM attack query 0xfc7740 -> 0xfc7b30 calls the target pick 0xfc8320 and
the context's target part 0xfc97e0; this file is those two and everything below them.

## References with enemies

- Save `data/saves/peter_motorpool`: Peter perched at the start of the Motorpool hunter base (Harlem), made with
  Missions > Hunter Bases > Motorpool > X (replay) > A, then a manual save on the start perch. It boots into the
  base with "Take out all Hunters in the base" (hero at (-689.1, 33.5, -2444.0)); the hunters spawn when Peter leaves
  the perch: a hunter on a low roof at (-700.1, 10.5, -2386.8), the courtyard at z -2390..-2300 (hunters, their
  beasts, mounted guns). The other hunter bases (Arsenal, Garden, Aviary) replay the same way. Open-world crimes
  ("Hunter Spying" had rooftop hunters, "Tanker Strike" and "Arson" are fires) are random and do not survive a load.
- Live driving: data/scratch/claude-wam-targets/fight.py (closed loop on the recorded hero matrix, the camera basis
  of 0x999a50 and every WAMTarget's update 0xfde4b0, read from the growing rec.bin by tail.py): perch jump, run to
  the nearest WAMTarget actor, then in the air an X tap (air punch), X held 45 frames (swing kick), three X taps (air
  combo) next to it, back to the street 50+ m away and the same moves with no enemy in range.
- Sessions (data/recordings/dev):
  - `wamtgt-3` (rp.spec + wam3 / wamtgt / state / input / abilities_swing_kick, msm2b): swing kicks with a target at
    11382 and 11848 (query kind 3 type 1, HeroStateMeleeTweakSync mode 0, hunter aimed at the target 0xf3d8f0, the
    kick's damage 0x10b7ff0 at 11400 / 11864), air punches and combos with targets (TweakSync, MeleeSynced), Peter
    killed at 12190, then from the restarted perch MeleeAir and a swing kick with no target (13029, 13620). The
    replay test's session.
  - `wamtgt-live2`: the same moves on the low-roof hunter: swing kick into him at 4463 (target 0x0011a28f, mode 0,
    damage at 4479), air combo into a courtyard hunter (4750, MeleeIntoCollision), no-target MeleeAir / swing kick at
    5439 / 5652. Its pad (data/scratch/claude-wam-targets/peter_wam_targets.pad, recorded pad states with their game
    ms) does not reproduce from the save: `wamtgt-2` (msm2.py record --video of that pad) kicked a different target
    (a mounted gun, 0x0011a28c at 4097) and Peter died at 4230. So no test set json.
  - `wamtgt-2` (video): contact sheets data/scratch/claude-wam-targets/sheet_wamtgt2_kick*.jpg: Peter in the air in the
    overgrown courtyard with hunters and a beast below, the spider-sense ring on him, the kick at 4097-4128 goes into
    the mounted gun next to a jeep, then he is shot and knocked down (4150-4200).
  - `wamtgt-1`: the first fight (swing kick query with a target, 0xfb1a70, at 21129).

## What MSM2 runs (static: data/scratch/claude-wam-targets/re_notes.md; checked by the oracle)

Target pick 0xfc8320(amp = WAMGraphAttackPicker, &handle, &dir, &resultId, &flags, query, &point, override):
- The target: `override`, else the amp's single lock entry (+0x78c handle, +0x790 type, +0x794 kind, count +0x798)
  when its type and kind are the query's. The direction: toward that target ((x, 0, z) robust-normalized), else the
  query's +0x04 when any |component| > 1e-4, else toward the amp's lock actor (+0x64), else 0. Then
  HeroTraversalTracker's adjustment 0xf31670(hero, dir, 1.0, 1, 0.7, 0, 0).
- Dispatch on the targeting type (query +0x20, 0xfca4b0: the action type, else WAMUser +0xec bit 4 = in the air ->
  1) and the action kind (+0x14). The air melee and the swing kick carry type 1: kind 1 (X tap) -> 0xfaf920, kind 3
  (X held) -> 0xfb1a70. On the ground type 0 -> 0xfb0580 then 0xfb0020; type 5 (perch) -> 0xfb12f0; type 8 none.
- Outputs: the best entry's actor handle, flags byte and point, the picker's +0x3170 as the result id.

Selections (each builds a 0x3d0 filter, ctor 0xfacd70: lead 0.4, key -1, one range):
- 0xfaf920 air: HeroMeleeConfig AirMeleeRange (+0x58), flags 0x2806 (not on the ground unless kGiant, current
  melee target's range cut to max(XZ/2, XZ-3), aim modes); nothing found -> AirToGroundMeleeRange (+0x80), flags
  0x215 (on the ground or near it within the WAMTarget's DefaultNearGroundHeight, downward velocity lead).
- 0xfb1a70 swing kick: SwingKickMeleeRange (+0xf8), flags 0x104 (suggested target first, aim modes).
- 0xfb12f0 perch: PerchMeleeRange (+0x1c0), flags 0x205, halo A and halo B (TargetData kMeleeTarget).
- Without stick input (picker +0x68 bit 0) ranges with IgnoreSnapAngleOnNoInput get 180/180 and the air filters
  +0x100. A given target (lock / override) goes to 0xfb7ce0: taken as is when valid, or scored alone (query +0x2c
  bit 12).

Candidates, 0xfad550: the hero's HeroEnemyHalo (picker +0x50: TargetTypeMask kHero|kBot, standard line of sight and
path test; +0x54: kMeleeTarget|kThrowTarget) queried with 0x347f8b0 at (max over the filter's ranges of XZ, |top|,
|bottom|) * 1.415 + 3, up to 32 hits in halo order; each actor at its position, plus one candidate per WAMTarget
sub-location (MSM2 gives those the actor of the j-th halo hit, and adds them past the 32 without a check).

Pick, 0xfb44e0: opens the next of 16 ring slots (generation + 1, result id gen << 4 | slot), origin = hero position,
drops invalid candidates (0xfb51d0: the picker's excluded handle, dead / dying Health, TargetData untargetable,
WAMTargetExclude, the awareness visibility test 0xa3a0c0, the ground rules), scores along the direction (0xfb4910:
the query's, else the stick, else by aim mode +0x318c: 5 toward an actor, 2/3 the mover's direction, 4 a stored
one, 1/3 the hero forward), then the fallback search (+0x3178: 1 an actor, 2 stepping the origin toward a point by
0.5 m). Ties keep the first.

Score, 0xfb57e0: in range when the height above the hero (or the bounds' centre difference) is inside
(bottom, top) and the XZ distance plus lead is below MaxRangeXZ; in angle when within the snap angle interpolated
from min to max range or closer than IgnoreAngleRange. score = (1 - D/max(D, XZ)) + (1 - max(cos(max(pi/2 -
max(A - inner, 0), 0)), 0)) + 1.6 (* the height term with 0x4000), D and A the distance and angle scaled by 1.333
for targets that are not heroes / bots, softened by the input accuracy (HeroMeleeConfig +0x720..+0x734). The
HeroSuggestedCombatTarget's target gets distance and angle 0 with flag 0x100 (the swing kick's).

MSM2 reads the filter's +0xc4 (the ground reach test 0xfb7f70 switch) uninitialized in these selections; the port
takes 0, the oracle runs the originals on a zeroed stack, and the 42 replayed picks of wamtgt-3 agree.

0xfc97e0 context target (ctx +0x70): handle, actor, WAMTarget, entry flags, result id, the WAMCollisionFinder
location type (4 none), the HeroRangedTargetCollider state 0..3 (not for halo picks), MoverStandard +0x6e0,
WAMTarget flags +0x108 | +0x10c (kOnGround without one), hit react bit, combo tags (WAMComboTagTracker, the current
move's), the XZ direction / distance and height to the entry point, the target's facing toward the hero (signed
degrees), the stair-volume bit.

The stick: the attack picker's update 0xfcb280 calls 0xfb7c80 every frame (+0x5c the stick's world direction,
+0x68 bit 0 magnitude > 0), and runs 0xfc8320 itself twice and the vault pick 0xfada70 (HeroFreeRunTargeting,
VaultMeleeRange, candidates from HeroRangedTargetProcessor); 0xfada70 takes ring slots, so result ids depend on it.

## Port (port/wamtarget, msm2/wam_target.h)

TargetPick, SelectAir / SelectSwingKick / SelectPerch, PickGiven, Fill, Pick, UpdateStick, FillContext; the picker
is the MSM2 object (Picker, 0x31a8, the same layout). Throw (not ported): type 0 on the ground (0xfb0580 / 0xfb0020),
type 0 kind 3 (0xfb0f90), kind 6 (0xfaded0 / 0xfb56d0), types 2-4, 6, 7, 9-16, filter flags 0x40 / 0x80, sub-location
overflow; the vault pick 0xfada70.

The host implements `World` (and `ContextWorld` for 0xfc97e0):
- Hero(), TransformOf(actor) (matrix rows and row lengths at +0x70), HandleOf / ActorOf.
- Halo(halo, radius, needC, needD, out, max): the targetable characters (MSM2 halo A: heroes and bots) within radius
  of the hero that passed the line-of-sight / path test, in a stable order. For GTA: peds (enemies); MSM2's air melee
  and swing kick only query halo A, so no vehicles or props.
- Info(actor): per component: WAMTarget (state flags kInAir / kNearGround / kOnGround / kGiant / kKnockedUp /
  kHovering, DefaultNearGroundHeight, sub-locations, its ground provider and mover), TargetData (type mask: 1 hero,
  2 bot; targetable), Health (dead, dying), WAMTargetExclude, AwarenessTargetability, WAMTargetOnGround, MoverStandard
  (+0x6dc on-ground value, +0x6e0 height above ground), MoverManager.
- Visible(actor) (awareness visibility), HeroAwareness(), GroundProvider(actor, x), SubLocation(actor, j),
  Velocity(actor, dir), BoundsCenterY(actor), SuggestedTarget, MeleeTarget, MoveDirection, TraversalAdjust(dir).
- MeleeConfig: Peter's HeroMeleeConfig ranges (AirMelee, AirToGround, SwingKick, Perch) and InputAccuracy.

## Tests

- `wamtarget_oracle` (tests/wamtarget/target_oracle.cpp): the originals from Spider-Man2.exe next to the port on
  random states (fake actors with every component, the engine calls patched to stubs answering from the same
  objects): fill, air / swing kick / perch selections, the pick on filters with any flags but 0x40 / 0x80, the target
  pick, the context, the stick. 1,000,000 cases (default), 0 mismatches; seeds 1-4: 4,000,000 cases (about 500k per
  function, 103k picks with a target per million), 0 mismatches. Compared:
  the whole picker, filter candidates, slot, outputs, context bytes, the argument logs of the halo, awareness,
  ground provider, sub-location and traversal calls. Mutants: 17 of 18 caught (data/scratch/claude-wam-targets/
  mutate.py); the survivor (the aim actor test without the no-input condition) is equivalent.
- `wamtarget_replay` (tests/wamtarget/target_replay.cpp) on dev/wamtgt-3: 42 target picks inside the attack query
  (39 type 1 kind 1, 23 with a target; 3 kind 3 swing kick, 2 with a target), every engine answer served from the
  take: 283 checks, 0 mismatches (picker after the call, handle, direction, point, the query's id and flags as
  0xfc9460 reads them). 88 picks on the ground (type 0 without the in-air flag) are not ported and are skipped.

## Left

- Type 0 on the ground (0xfb0580 / 0xfb0020 with 0xfb7de0 and the ground reach test 0xfb7f70), the perch / lock
  paths' finishers (0xfaded0, 0xfb56d0), the vault pick 0xfada70 (ring ids).
- The context replay: wamtgt-3 does not record 0xfc97e0's engine answers (location record, ranged collider, combo
  tags, hit react, stairs); the oracle covers it.
- A reproducible enemy test set: the base's AI diverges between runs of the same pad.
