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
