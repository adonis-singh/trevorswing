# Web yank and the synced throw (hold Y on an enemy)

MSM2 1.131.0.0. Source: take dev/enemyreact-3 (fight.py's `yank` at frames 5733, 7148, 8753), data/re/htm_slots.tsv,
data/re/vtables.tsv, re/classinfo.py. Recon only so far (2026-10-10); nothing here is ported unless a port is named.

## What ran in MSM2 (dev/enemyreact-3, state_enter 0x3673ab0)

| frame | hero state |
|---|---|
| 5738 | HeroStateWebLineFire (+ Local): the line to the enemy, as for the Y web strike (ported, port/state/web_line_fire*.cpp) |
| 5788 | HeroStateSyncedThrow (+ Local): the yank into the spin and the throw (50 frames after the line fire) |
| 5870 | HeroStateRun (82 frames later) |

The `finisher` presses of the same take (5458, 6890, 8482) started no state: Peter had no focus. No finisher or
takedown reference exists yet.

## Entry

- HeroStateWebLineFireLocal CheckTransitions 0x128a460 (ported) takes TM +0x268 for a yank (YankButton 0x128c250,
  YankKind 0x128cde0, the yank location 0x1289db0).
- TM +0x268 = HTM slot 77, 0x110d4b0, 2193 bytes: requests one of HeroStateWebYankStruggle, HeroStateWebYankAndThrow,
  HeroStateWebYankAndThrowDown, HeroStateSyncedThrow, HeroStateWebYankAirSlam, HeroStateWebYankLiftAndSlam,
  HeroStateWebYankGeneric (the target's kind and state pick it). Not ported.
- TM +0x480 = HTM slot 144, 0x1120e60, 263 bytes: requests HeroStateSyncedThrow (ClassInfo 0xb23e310) with data built
  by 0x12769a0: the target handle packed from the argument's +8 / +0xc (0x34d2ae0), the target's velocity over its
  +0x78 (1 / +0x78 times +0x20..+0x28; (0, 0, 1) without an object), constants 0x6eaee50 and 0x55, two 1s. Not ported.

## HeroStateSyncedThrow (ClassInfo 0xb23e310, 0x148 bytes, vtable 0x544d648)

| slot | RVA | bytes | |
|---|---|---|---|
| vf5 | 0x12766d0 | 62 | |
| vf10 | 0x1276370 | 77 | |
| vf11 | 0x12763c0 | 469 | OnEnter |
| vf13 | 0x12765a0 | 297 | OnExit |
| batch A | 0x1276710 | | ClassInfo +0x00 |
| batch B | 0x12767b0 | | ClassInfo +0x10 |

## HeroStateSyncedThrowLocal (ClassInfo 0xb23e410, 0x188 bytes, vtable 0x544d708)

| slot | RVA | bytes | |
|---|---|---|---|
| vf5 | 0x1277b50 | 62 | |
| vf10 | 0x1277670 | 49 | |
| vf11 | 0x12776b0 | 903 | OnEnter |
| vf12 | 0x1277a40 | 35 | CheckTransitions |
| vf13 | 0x1277a70 | 210 | OnExit |
| batch | 0x1277b90 | | ClassInfo +0x00 |

Own code of the two classes: 2164 bytes plus the batches.

## What the state does (decompile, not ported)

- Data (0x12769a0, defaults): +0x04 0x50, +0x24 the target handle, +0x2c..+0x34 the throw direction (zero: the actor's
  facing), +0x38 the hero's anim class (default 0x1b63de2e), +0x3c 0x26, +0x40 1, +0x44 2, +0x48, +0x4c bit 0.
- OnEnter 0x12763c0: copies the data, registers the target with the hero (0x351f9a0), a camera target list of one
  (0x1032080 / 0x28a42c0 class 0xb21e980), 0x1276ab0: creates the hero's SyncedAnimManagerGame for the move (0x1c6c910
  / 0x1c6c9e0, its handle at +0x100), requests the hero's class (AnimGraph_Request), starts the manager with the
  target (0x369cc80), and reads the clip's entity config floats 0x737a70ab (else 0x5c8c0ec0) -> +0x12c, 0x7452c742
  (>= 0) -> +0x130, 0xf7b9026f -> +0x134, 0x57180d87 (else the clip length 0x28cc330) -> +0x138; HeroAbilityLock
  0x10baf60(…, 1); the combat camera when vf6 answers.
- Batch A 0x1276710: per instance 0x1276d30(dt x rate) and 0x1277180. Batch B 0x12767b0 (while +0x110 is 0): the
  throw direction +0x114 from the actor's position / facing, handed to the held object's component (0x369bbf0 for
  class 0xc24e950, else 0x369a930 with the point 10 m along it for class 0xc24e750).
- OnExit 0x12765a0: unregisters the target (0x3520050), ends the web line's kind 7 (0xab2650), releases the three
  handles (+0x100, +0x104, +0x108), clears the mover's +0x77c bits when +0x122 was set.

So the throw is a synced animation between the hero and the target: it runs on MSM2's SyncedAnimManagerGame
(0x369c… / 0x36a0…: start 0x369cc80, add 0x369cf80, join 0x369d2e0, motion 0x369f210, rate 0x36a0970, participant time
0x369e370, started 0x36a1040), which the host only stands in for today (HostMeleeSynced's guest-anchored alignment).
The same manager carries the finishers, the takedowns and MeleeAir with a target (claude-enemyreact's WIP b52464b9f).
It is the next port: everything in this file waits on it.

## The enemy's side (not looked at yet)

ClassInfos by name: BotStateWebYank 0xad6fa10, BotStateWebYankAndThrow 0xad859f0, BehaviorWebYankAttached 0xad892b0,
BotStateWebYankMarker 0xae3dbd0, WebYankToHeroMotion 0xae91470, SyncedPickupWebYank 0xaeae5e0 (objects),
SyncedPickupWebYankBomb 0xaeae6f0. The hunter's react graph has BotReactYankFly, BotReactGrabbedAndHeld,
BotReactYankedByGadget and BotReactAttachedToWeb nodes (gta/plugin/src/msm2host/enemy.cpp names them).

## Plan

1. TM +0x268 and TM +0x480 with an oracle (as state_web_line_fire_tm_oracle).
2. HeroStateSyncedThrow processor and Local with an oracle.
3. Host: HostWebStrike's line fire into the throw; the ped's side through HostEnemies (the react graph's yank nodes);
   the hero and guest clips baked (anim/bake_classes.py).
4. Ours, not MSM2's (user 2026-10-10): the same throw on a vehicle (cars, tanks, helicopters) with GTA physics on the
   vehicle; the weapon yank (MSM2's disarm path, to be located: WebYankGeneric or the SyncedPickup classes).
