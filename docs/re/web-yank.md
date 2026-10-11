# Web yank and the synced throw (hold Y on an enemy)

MSM2 1.131.0.0. Sources: takes dev/enemyreact-3 (fight.py's `yank` at frames 5733, 7148, 8753) and dev/yank-1 (WebYankGeneric at 4521,
5189, 6557, 7222 and SyncedThrow at 5857; the hero's states only), data/re/htm_slots.tsv, data/re/vtables.tsv, re/classinfo.py. Recon
of 2026-10-10 / 11; nothing here is ported unless a port is named (docs/log/claude-yankport.md lists the ports).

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
  HeroStateWebYankGeneric. PORTED (port/state/web_yank_tm.cpp, exe oracle): the choice table is the next section.
- TM +0x480 = HTM slot 144, 0x1120e60, 263 bytes: requests HeroStateSyncedThrow (ClassInfo 0xb23e310) with data built
  by 0x12769a0: the target handle from the argument's id (+8 / +0xc through 0x34d2ae0), the target's velocity over its
  +0x78 (1 / +0x78 times +0x20..+0x28 of its physics object; (0, 0, 1) without an object; a scale that is not > 0
  gives 0), +0x38 = 0x6eaee50, +0x3c = 0x55, +0x44 = +0x48 = 1, +0x4c bit 0. No take called it. PORTED
  (port/state/synced_throw_tm.cpp, exe oracle).

## What picks the state (TM +0x268, ported 2026-10-11)

Arguments: `(tm, target actor, kind r8d, flags r9d, location, byte)` as HeroStateWebLineFireLocal's CheckTransitions 0x128a460
calls it: kind is the target's yank type (0x1460ac0, -1 for "ask the target"), flags bit 1 = side attached, bit 2 = air, bit 3 /
bit 6 = data flag bits, bit 4 = refuse on "no kind", bit 5 = generic kind byte 0, bit 7 = the other button (0x381260(7)); the
location is the WebLineFireLocal's line location (null: a fresh one on the target); the byte is the Local's +0x170.
"The target's kind and state" are, in this order:

1. Refused: no target, TM +0x7c4 bit 17 (a yank is not allowed).
2. The kind. A given kind stays only if the target's HitReactGame (class 0xadf08f0) accepts a DamagePacket of that kind
   (0x69a3d0 on its reaction manager at +0x330) and its 0x69bec0 agrees; else 0xa (none). Kind -1: 0x69b000 asks the reaction
   manager for it. The target's Health (class 0xc21e6b0): dead / down (vf +0x50) or +0x100 bit 1 turns the kind into 0xa. The
   argument kinds 0x5d and 0x8d are then restored and forced whatever the reaction said. Kind 0xa with flags bit 4: refused.
3. The reaction record (0x69ae40(hitReact, record, kind, hero id), unless forced): the reaction manager's answer for that kind
   as two descriptors, tagged by hash: AR_WebThrow 0xec2adfff, AR_WebThrowDown 0x38ef69e, BotReactAttachedToWebNodeDef
   0x1111a067 = "throw" (0x696fa0); AR_SyncedThrow 0x9656fe42, BotReactSyncedThrowNodeDef 0xd684e308 = "synced throw" (0x697120).
   The yank configuration of the enemy type is therefore data in the reaction sets, not in the hero.
4. Only when the record was found (or forced, or the kind is the struggle 0x12) and the hero holds nothing ([cache+0x1c0] == 0)
   are the specific states tried, in this order, each falling through to the next when the state machine refuses it:

| test | state (ClassInfo) | data (size) |
|---|---|---|
| kind 0x12 (0x99e80b8 != 0 and flags bit 2 clear; else it becomes 0xd): TM +0x7c4 bit 18 refuses everything | HeroStateWebYankStruggle 0xb241cf0 | 0x7a |
| kind 0x13, bit 18 clear | HeroStateWebYankAndThrow 0xb240010 | 0xb4 |
| the record is a throw: kind 0x1d | HeroStateWebYankAndThrow | 0xb4 |
| the record is a throw: any other kind | HeroStateWebYankAndThrowDown 0xb240150 | 0x94 |
| the record is a synced throw | HeroStateSyncedThrow 0xb23e310 | 0x50 |
| kind 9 | HeroStateWebYankAirSlam 0xb23fc50 | 0x80 |
| kind 0x8d | HeroStateWebYankLiftAndSlam 0xb241ab0 | 0x80 |
| anything else, or every request refused | HeroStateWebYankGeneric 0xb2418a0 | 0x90 |

The synced throw's data takes its anim class (+0x38), mode (+0x40) and +0x48 from the descriptor that matched (+0x2c8 with the
0xd684e308 tag: fields +0xdc / +0xac, +0xe0, +0xe4; else +0x2b8: +0x54 / +0x34, +0x40 = 0 and +0x48 = 1 for kind 0x5b, else
+0x48 = 2) and its direction from TM +0x784. On success the press is consumed (HeroButtonCache_Consume, unless the state
machine's +0xe38 byte is set). In yank-1: kind 0x5c (four times: nothing in the reaction set for it) -> Generic; kind 0x26 (once, on
the same actor that got 0x5c 670 frames earlier) -> SyncedThrow with +0x38 = 0xe57b1f84, +0x40 = 1, +0x44 = 2, +0x48 = 1.
Ours to decide for GTA peds: which kind each ped state gets (the host's yankType), and the reaction record per type.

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

## What the state does (decompile; the processor's vf10 / OnEnter / OnExit and the Local's vf10 / CheckTransitions / OnExit are ported)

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

The anim events the clip carries name the move: 0x737a70ab AnimMeleeDamageEvent (else 0x5c8c0ec0 SyncedAnimImpactEvent) -> +0x12c, 0x7452c742 AnimScaleRotationOnEvent -> +0x130 (and 0x654cd1bc ...Off), 0xf7b9026f StartJumpEvent -> +0x134, 0x57180d87 StopJumpEvent -> +0x138, 0xf31c709e SyncedAnimReleaseEvent, HeroWebYankKickOutEvent 0x429a6e23 (kind 0x5b) and HeroWebYankGroundSlamEvent 0xfdaccd56 (kind 0x37) sent from batch A. The Local's batch 0x1277180 creates at the clip times the synced anim modifiers on the manager: SAAMSyncJointTravelDir (0xc24e950, mode 1, direction +0x114) or SAAMAlignSyncJointPos (0xc24e750, mode 2); batch B hands the direction on. The enemy is the thing thrown (nothing in the state touches a weapon).

So the throw is a synced animation between the hero and the target: it runs on MSM2's SyncedAnimManagerGame
(0x369c… / 0x36a0…: start 0x369cc80, add 0x369cf80, join 0x369d2e0, motion 0x369f210, rate 0x36a0970, participant time
0x369e370, started 0x36a1040), which the host only stands in for today (HostMeleeSynced's guest-anchored alignment).
The same manager carries the finishers, the takedowns and MeleeAir with a target (claude-enemyreact's WIP b52464b9f).
It is the next port: everything in this file waits on it.

## HeroStateWebYankGeneric (ClassInfo 0xb2418a0, 0x330 bytes, vtable 0x5451248) and its Local (0xb2419a0, 0x3f8, vtable 0x5451410)

Located 2026-10-11 from classinfo.tsv / vtables.tsv, decompile level only (the take has no hook inside them; nothing ported). Both
derive from HeroStateWebYankBase (ClassInfo 0xb2404b0, OnEnter 0x12a4f70) and HeroStateWebYankBaseLocal (OnEnter 0x12a7a40), the base
of the whole yank family (AndThrow, AirSlam, Struggle ... share its 0x50-byte target-location records at +0x100, count at +0x290).

| slot | RVA | |
|---|---|---|
| vf10 | 0x12b0940 | processor init |
| vf11 | 0x12b09b0 | OnEnter (1008 bytes) |
| vf13 | 0x12b0ea0 | OnExit |
| vf15 | 0x12a5930 | message (shared with the base) |
| ClassInfo +0x00 | 0x12b2090 | 18 bytes, an empty batch: the processor has no per-frame work of its own |
| Local vf10 / vf11 / vf12 / vf13 | 0x12b22e0 / 0x12b2300 / 0x12b2490 / 0x12b23c0 | init / OnEnter / CheckTransitions (the largest, 0xb71 bytes) / OnExit |
| Local ClassInfo +0x00 / +0x18 | 0x12b2d70, 0x12b2e30 | the Local batches (the per-frame work lives here) |

Data (the 0x90 bytes TM +0x268 builds, 0x12b2110): +0x64 stance -> processor +0x2f0 (through 0x12886f0, 1 = the ground mode), +0x80 /
+0x84 a clip class pair (0x56f1c641, 0x885c162d when the hero holds something) -> +0x300 / +0x304, +0x88 the yank kind (0x5c in the take) ->
+0x31c, +0x89 -> +0x31d, +0x8d (the Local's +0x170) -> +0x328. OnEnter: for kind 0x5d a threshold test on the target's WAMTarget
(0xb2173d0) and the hero's config sets +0x32c bit 0; the base's OnEnter; then **for every target location the state creates a
BotStateWebYankMarker (ClassInfo 0xae3dbd0, 0x160 bytes) on the target actor** (0x28a42c0(target, class, descriptor) with the hero's id
and the speed row of the hero's config at +0xf14 / +0xf2c; flag +0x158 bit 6 in mode 1) and keeps its handle at +0x308 + 4 i; then
(mode not 1) the mover's +0x77c |= 0xa0, a camera / aim call (0x1053810 on cache +0x228) and the base's two virtual calls. The Local's
OnEnter sets the mover mode (+0x3e8), copies kind / +0x89, and for kind 0x5d plays the web-yank grip request (0x26 / 0x20 / 0x22 via
0xf26e90 on cache +0x1a8, the alternate directional control 0x99e8081).

Ported (round seven, docs/log/claude-yankport.md; port/state/web_yank_generic.cpp, exe oracle + takes dev/yank-2, dev/whip-1 .. 4): vf10, OnEnter (with the 0xd0-byte marker descriptor), OnExit,
the Local's vf10, OnEnter, OnExit and CheckTransitions (0xb71 bytes: the ask for the whip, kind 0x13 / flags 0x42, happens only when .data 0x99e8081 is nonzero) and its batch 0x12b2d70; the Local's
second batch 0x12b2e30 is AtlBatchB. Round eight ported the Generic's own slots (port/state/web_yank_generic_virtuals.cpp: vf20 .. vf22, vf23, vf28, vf29, vf31 the hit test that sends the target its reaction, vf32, vf34, vf35, vf37 the clip event list, vf42, vf43, vf44, and the base's vf22, vf26, vf35 and 0x12a6f60; vf24 / vf25 / vf36 jump to ported base functions, vf38 is `ret 0`). The whip's instance virtuals
(AndThrow +0xb8 .. +0x158, the hit test 0x1299360 with 0x1299f50 and the yank duration 0x129a2d0 that writes +0x344) are ported in port/state/web_yank_virtuals.cpp.

So **Generic yanks the enemy: Peter's line pulls the target to him** (inferred from the class names, not observed: the marker puts the
target's bot FSM into BotStateWebYank, whose motion is WebYankToHeroMotion 0xae91470); nothing in the state is about a weapon. In yank-1 the hero stays in it ~88 frames (4521 ->
4609 AlertedIdle, 5189 -> 5277, 6557 -> 6590 HitReact, 7222 -> 7310) and the target comes to him.

**Which state is the weapon disarm with the spin: not identified.** Neither of the two taken states is: SyncedThrow is the enemy
thrown by a synced anim (events above, modifiers on the manager), Generic is the pull. The enemy weapon side has class names: SyncedPickupWebYank
0xaeae5e0 and SyncedPickupWebYankBomb 0xaeae6f0 (an object yanked by the web: collectible), HeroStateWebYankCollectible 0xb2407a0
(+Local), HeroStateSyncedWebYankToMe 0xb23e510 (+Local / Remote), BotStateWebYankAndThrow 0xad859f0 and the reaction descriptors named
AR_* in the reaction sets (hashnames.tsv). The disarm is most likely a reaction-set entry for a yank kind of an armed enemy that the
reaction record of step 3 maps to one of these; the hunter's yank-1 kinds (0x5c, 0x26) are not it. A next take must record the kind
and the reaction record (HTM +0x268's arguments already are; the record is at the 0x69ae40 hook of re/specs/enemyreact/web_yank_generic.spec)
on a target that holds a weapon in an AlertedIdle / shooting state, and the bot-side state enters.

What the take cannot show: the state_enter hook (0x3673ab0) records only the hero's states (all 108 calls are the hero's actor), so the
enemies' and the weapon objects' states at the five yanks are not in dev/yank-1 at all. The bot states do not enter through it.

## What the pull does (dev/yank-2: WebYankGeneric at record frames 3848, 4502, 6455; hooks of web_yank_generic.spec)

All three requests were kind 0x5c, flags 3, HTM +0x268 returned 1 and HeroStateWebYankGeneric (+ Local) entered the same frame (wyg_data, wyg_enter, wyb_enter, wygl_enter
once each per yank, wyg_marker once). Timeline per yank (hero states from state_enter, enemy side from the bwy_* / bwm_* hooks, positions: the hero's nav_hero matrix and
the enemy position the BotStateWebYank instance keeps at +0x304 (its copy of the hero's position is at +0x32c)):

| yank | hero state | marker (BotStateWebYankMarker, bwm_batch_a per frame) | BotStateWebYank (bwy_vf10 / vf12 per frame, vf14 ~7 per frame) | what followed |
|---|---|---|---|---|
| 3848 (target 5.1 m away, 1.4 m below) | WebYankGeneric 3848 .. 3904 (56 frames, ends in Fall at 3904: Peter was airborne, mode 1) | created at the hero's OnEnter (3848, once: bwm_batch_b), alive to 3899 | batch 0x3eb6f0 (the bot state's creation) at 3862, vf10 / vf12 from 3863 to 3899 (37 frames; 14 frames after the marker) | the enemy was pulled 5.1 m -> 1.8 m in ~35 frames, rising to 0.5 m ABOVE Peter's origin; Peter landed (JumpLandIdle 3923) |
| 4502 (target 0.4 m away) | WebYankGeneric 4502 .. 4590 (88 frames), then AlertedIdle | 4502 .. 4630 (129 frames: it outlives Peter's state by 40) | batch at 4516, vf10 / vf12 4517 .. 4630 (114 frames) | the enemy stays 0.77 .. 0.91 m in front of Peter the whole time (already at the end of the pull); at 4626 Peter is in HitReact (the enemy hit him) |
| 6455 | WebYankGeneric 6455 .. 6464 (9 frames), then AirHitReact (Peter was hit and the state was left) | 6455 .. 6514 (60 frames) | none (the marker never put the bot in BotStateWebYank: no bwy_* record) | nothing: the pull did not happen |

So: **the pull is Peter's state creating a BotStateWebYankMarker on the target at OnEnter (descriptor: the hero's id twice and two 1.0 values)**; the marker lives on the
bot; **the bot's FSM enters BotStateWebYank ~14 frames later** (the clip's start of the yank, it did not enter at all when Peter was interrupted) and its per-frame vf10 / vf12
move the enemy toward the hero (distance 5.1 -> 1.8 m, ending ~1.6 m ahead along Peter's forward and slightly above his origin: the enemy is dragged to a spot in front
of him, flying, not run). The bot state is left on its own clock (marker and bot state end 0 to 40 frames after Peter's state). What follows is not a throw: the hero's
own FSM falls back to AlertedIdle / Fall, and the enemy is next to him ready to be hit (the next press is the combo). No weapon object appears in any hook (none of the
weapon-side candidate hooks ran).

## The weapon disarm: the Web Whip (WebWhipPitchPerk), verdict 2026-10-11

Hypothesis of the coordinator (the unlockable skill "Web Whip" gates it; this save does not own it): **confirmed in part, with a second
gate**. Evidence from the disassembly (docs from data/re/skilltree.txt, classinfo.tsv, hashnames.tsv, xref.py):

- skilltree.txt: WebWhip (r2c4, prerequisite SlingshotLaunch) = configs/equipment/skill_web_whip_pitch.config, WebWhipPitchPerkPrius, fields
  DriverOverride "WebSling_Spin_Throw_Fast", EarlyThrowOverride "WebSling_Spin_Throw_Whip", LateThrowOverride, YankOverride
  "WebSling_Spin_Yank_Whip", YankAttachScale 0.55, RateScale 1.55 (the spin). Next skills: WebThrow (WebThrowEnemiesPerk), DirectionalYank
  (DirectionalWebYankPerk), DirectionalYankSlam (LiftAndSlamWebYankPerk). hashnames: "Applies web status with web whip pitch weapon throw"
  (WebWhipPitchWebStatusPerk 0xb6b9cf0). The perks are components on the hero actor (WebWhipPitchPerk ClassInfo 0xb6b9bf0, registration 0x19a7f0,
  vtable 0x5499a68); the skill is owned <=> the component exists, so the gate is a component lookup (0x29bd860 / 0x29bea20 on the hero with the
  class), not a function reading an upgrade id (WAMHeroHasUpgrade / GameEquipInventory are not on the path).
- The resolver 0x69b000 / 0x1460ac0 is not where the disarm is chosen: its answers in dev/yank-2 were 8 (default, 94+ calls), 0x26 (22) and 0xa. The
  kind HTM +0x268 gets comes from HeroStateWebLineFireLocal's YankKind 0x128cde0 (+0x168 = 0x1460ac0's type, +0x16c = the kind it passes): kind 0x5c when the
  target is within the hero config's reach (0x10b7370 +0x6d0 / +0x6d4 / +0x6d8), else 8, unless the **directional picker 0x1460790** answers (global byte
  0x99e8081 = 1 in the image: only readers, a config default).
- **The gate.** 0x1460790(out, target desc, window, ...) reads kUseGadget (0x9d43c80f = RB) with HeroButtonCache_Pressed(since the yank state began) and
  kWebYankLeft / Right (LT / RT) and calls the allowed-directions mask **0x1460360** (returns bits): bits 1 and 2 (6) when the hero has
  DirectionalWebYankPerk 0xb6b0fe0, bit 3 (8) with LiftAndSlamWebYankPerk 0xb6b35c0, bit 4 (0x10) when ALL of: byte 0xb23f385 == 0 (0 in the image) and the
  caller's flag bit 4 clear (RB was pressed: r9d = (!pressed) << 4), the combat-location component present, the hero has **WebWhipPitchPerk**, bit 0 of
  [[heroPointerCache +0x220] +0x90] clear (the whip not already in use) and **0x69a910(target's HitReactGame, ...) != 0** (the target holds a droppable
  weapon: its WeaponDropHelper 0xae6b390 exists with +0x53 clear, its weapon manager slot has a BotWeapon 0xae07bf0). The picker then answers direction 4 when RB
  was pressed and the mask has bit 4. Direction -> kind: 1 / 2 -> 0x5d, 3 -> 0x8d, **4 -> 0x13**. (The older non-directional resolver reaches the same
  test through 0x14601f0, only when 0x99e8081 == 0, and 0x1460560 with 0xb23f385 != 0.) In yank-2 and yank-1 RB was never pressed (fight.py's yhold is Y only) and the
  perk's presence is not recorded: the take cannot say which of the gates failed.
- So the verdict: the weapon yank needs (1) WebWhipPitchPerk on the hero (skill owned), (2) **RB pressed during the yank** (a pad plan `y+rb`), (3) a target that
  holds a weapon (0x69a910), (4) the install's defaults 0x99e8081 = 1, 0xb23f385 = 0 (as in the image). The coordinator's hypothesis is right that the skill
  gates it; RB is the second input Y-hold alone never gives. To check which gate failed in the next take: ww_mask's post rax (bit 4 = weapon yank allowed, 6 / 8 =
  the directional perks) and ww_press (re/specs/enemyreact/web_whip.spec). Forcing it: the perk is a component, so a `copy` cannot create it; grant the skill
  (WebWhip needs SlingshotLaunch) in the save, or see whether the take's mask has bits 6 / 8 (then the perk system works for the directional skills and only WebWhip
  is missing).
- **The states.** Kind 0x13 -> HTM +0x268 -> HeroStateWebYankAndThrow (ClassInfo 0xb240010, 0x3a0 bytes, vtable 0x544f5a0; data 0xb4 bytes built by 0x1299ea0) and
  its Local (0xb240360, 0x438 bytes, vtable 0x544faf8). Slots: processor vf10 0x1298260, vf11 OnEnter 0x1298330, vf13 OnExit 0x12987a0, vf15 0x12989c0,
  vf20 0x1295a00, **vf21 0x1298c00 (reads the WebWhipPitchPerk: sets the anim overrides 0x20f58fe3 / 0x74e2cb33 / 0x39908058 / 0x5f20b9f2 ... for the whip)**, vf22
  0x1298e20, ClassInfo +0x00 batch 0x1299db0; Local vf10 0x12a27e0, vf11 0x12a28c0, vf12 CheckTransitions 0x12a2a90, vf13 0x12a2c60, vf20 0x12a3040, vf22 0x12a3070,
  batches 0x12a3920 / 0x12a3ae0. Enemy side: BotStateWebYankAndThrow (0xad859f0, 0x210 bytes, vtable 0x531a4a8, ClassInfo batch 0x493eb0), BehaviorWebYankAttached,
  the target's WeaponDropHelper (vtable 0x537b428, 0x528 bytes) and BotWeapon (vtable 0x534e698, 0x4b0 bytes), the dropped weapon actor DroppedWeapon 0xc25c4e0 /
  DroppedWeaponGame 0xae6b290. The same state serves kind 0x1d (WebThrowEnemiesPerk 0xb6b9af0: the enemy thrown, record AR_WebThrow) and kind 0x13 only
  differs by the data (+0x80 = kind); whether the thrown object is the weapon or the enemy is decided by the bot side, not read here.
- The weapon "spin" is the perk's YankOverride / ThrowOverride clips (WebSling_Spin_*), played by HeroStateWebYankAndThrow; "to take weapons and spin them on
  people and vehicles" for the host means: this state's clips with a GTA weapon object instead of the BotWeapon.

## The Web Whip, call list (round four: from the ported and the read code of HeroStateWebYankAndThrow)

Ported (exe oracles, docs/log/claude-yankport.md rounds four and five): port/state/web_yank_and_throw.cpp: the processor's vf10 0x1298260, vf21 0x1298c00, vf22 0x1298e20, vf13
0x12987a0 and the Local's vf10 0x12a27e0 and CheckTransitions 0x12a2a90; port/state/web_yank_and_throw_local.cpp: the Local's OnEnter 0x12a28c0, OnExit 0x12a2c60 (the launch), update
0x12a3070 and batches 0x12a3920 / 0x12a3ae0 with 0x12a9050 / 0x12a91e0; port/state/web_yank_and_throw_proc.cpp: the processor's OnEnter 0x1298330, message handler 0x12989c0,
batch 0x1299db0 with 0x129b110 / 0x12a7930, and the yank base's 0x12a4ef0, 0x12a5990, 0x12a57c0, 0x12a76f0, 0x12a6fe0, 0x12a7530, 0x12a7180, 0x12a5930 (+ HeroStateBase::vf15
0x119dfd0); the data constructor 0x1299ea0 is in TransitionWebYank. Round six ported (docs/log/claude-yankport.md): the base's OnEnter 0x12a4f70 with its handlers 0x12a73d0 / 0x12a7420, the Local base's 0x12a79b0 / 0x12a7a40 / 0x12a7f10, the four phase
virtuals 0x12a7930 calls (+0xd0 0x12991d0 and the phase functions it reaches, +0xd8 0x12a5e70, +0xf0 0x12a6070, +0x108 0x12a6310). Still read only: the instance's vf +0xb8 / +0xc0 / +0xc8 / +0xf8 / +0x140 / +0x150.

**What the state does, by call (the weapon is not among them):**

| when | call | on what |
|---|---|---|
| OnEnter 0x1298330 (after the base's 0x12a4f70) | locations 0x1161030 / 0x1160180 / 0x11602a0 (the WebLineLocation of the target), Entity 0x28a8970 of the target id (+0x308), components **MeleeInteractable 0xae90a30** and **ShotBase 0xc241da0** of the target, SturdyPerk 0x1595e50 and ThrowingMomentumPerk 0xb6b8110 (0x1598cc0) on the hero, the stance 0xfbbe60 / 0xfb8c80, two handles 0x29bd7b0 -> 0x1160220 / 0x1161030, a message handler registered with 0x29b9ef0 | the target entity |
| vf21 0x1298c00 (ported) | the perk: yank clip +0x2d4 (WebSling_Spin_Yank_Whip 0x58ca5330 from 0x15a08f0, else 0x39908058), throw clip +0x354 (WebSling_Spin_Throw_Whip 0x1987511d from 0x15a08b0, else 0x5f20b9f2), rate +0x37c (0x15a0890) when the throw override is absent, speed +0x378 (0x15a0910) else the hero config +0xc10 / 0xc28 / 0xc40 by flag, intro class +0x2d0 0x47a89bf8 / 0xc4e9885e by +0x2ed bit 1, +0x384 0x20f58fe3, +0x388 0x74e2cb33 | the hero's instance |
| vf22 0x1298e20 (ported) | the anim graph's flags +0x74 (bit 8 off, bit 2 on); the graph variable 0xb1486cf6 = 0x40db7c52 when the target has the component 0xad6ec60, else 0x9d389f4d when flag bit 3 (airborne), else 0x18c9caa8: **the spin / throw variant selector**; the message **HeroWebYankAndThrowIntroEvent 0xd9a79ac8** (0x2a3eea0: .data 0xbb51c20, the hero id, the target id at +0x138); then the base's 0x12a76f0 / 0x12a6fe0 and a tail to vf +0x110 (+0x2ec bit 1), 0x129aa50 (flag bit 2) or vf +0x118 | hero graph, event bus |
| every frame, processor batch 0x1299db0 -> 0x129b110 | HeroButtonCache reads of kWebYankSpecial 0x6f08475b and kWebYankBot 0xb513d2d6 (0x1056430, with 0x381260's table hash): the held-button gates; 0x28a8970 (the target), 0x11606f0 (location), 0x1047b30 / 0x1047870 (the hero's WAM user) | the buttons |
| every frame, Local batch 0x12a3920 | finds the processor component (0xb240010) on the actor and copies its phase byte +0x2fc into the Local's +0x410 (0x3676910 on a change); phase 3: after 0.04 s in the phase 0x17f7f60(.data 0x9a84050, actor, 8, 0) (an effect stop); phases 4 / 5: flag +0x412 bit 0 -> 0x17f98f0(.., 8) + vf +0x98(1); then 0x12a9050 (below); phase 4 after 1.0 s in it: 0x10478d0 / 0x1047850 on [[cache]+0x128] (the WAM target release) | the phase machine |
| every frame, Local batch 0x12a3ae0 -> 0x12a91e0 | State_TimeInState, StateDriver_TimeSinceMessage 0x3678de0, the message field 0xbcb74ebf "Direction" written (0x3505730) and sent (0x3678e20) | the target's messages |
| 0x12a9050 | the HeroStateWebYankBase component, **MovingSurfaceRider** (the platform the target stands on), the hero's position, 0x3533ae0 (platform-corrected), the WAM user's virtuals +0xa8 / +0xb0 / +0xa0 / +0x98, the message "Direction" sent with StateDriver_SendMessageA 0x3678bf0 | the hero / platform |
| Local update 0x12a3070 | the processor's component, the target (0x28a8970), the graph's time 0x28cc750 / rate 0x28cc700, 0x425ee0, 0x28c8f30 (facing), the messages **HeroStateWebYankAndThrowTargetUpdate** and **...TargetAction** (0x3505f00, field writes 0x3133b60 / 0x3505730, sent with 0x3678e20 / StateDriver_SendMessageA), RotateVector 0x31297d0, Normalize, **WebAttachedMotion 0xb21e790 of the target** (its position / carrying), AirCombatMotion 0xb215ce0 and CeilingCushioner of the hero (0xfaa950, 0xafa230), 0xf0cb50 (the hero's displacement), the message field **SnapFacing 0x7a248ff0** | the target's WebAttachedMotion, the hero's motion |
| message handler vf15 0x12989c0 | HeroStateWebYankAndThrowTargetAction: the field TargetActor 0x98554e8c (handle -> entity), flags at +0x410, **WebAttachedMotion of that entity** (0x29bd860 on 0xb21e790), the clip time / rate of the graph, 0x129a670 and LinearStep 0x424bc0 (0x5326004 factor), 0x102f710 | the target's WebAttachedMotion |
| Local CheckTransitions 0x12a2a90 (ported) | the WAM user object [self+0x110]: vf +0x700 (done), +0xc8(0.2 s window), 0x108ac00, +0xf8, the state's own vf +0x80 / +0x88, vf +0x2a8, and, in phases 4 / 5 with the target at +0x3ec not flagged (entity +0x10 bit 10) and without Local flag +0x430 bit 2 or with MeleeInteractable +0x18a clear: vf +0xb0; the transition list 0x11a0de0(+0x344) ends the state | the target's MeleeInteractable |
| Local OnExit 0x12a2c60 | the base's 0x12a7f10, 0xafa4a0, 0x17f98f0, 0x10dab70, 0x10e3490, 0x1047850 / 0x10478d0 / 0x1047870, 0xf26f10, 0x119f3f0; **the launch**: the target's WebAttachedMotion and MeleeInteractable, Driver_ActorPosition of hero and target, Normalize x2 (the throw direction), then 0xafea50 x2 (on the target's MeleeInteractable) and 0x14595b0 | the throw |
| OnExit 0x12987a0 (ported) | the graph flags +0x74 |= 0x104; pose object vf +0x58 (0xa, 5, 6; 2); handle release +0x2f8; SturdyPerk off; 0x10537b0; **HeroWebYankAndThrowFailedEvent 0xe496d789** unless the throw completed (flag bit 0); 0x2be4170 / 0x2bd7490 on the target id; combat camera off; handles +0x2f0 / +0x2f4; the stance 0xfb95f0 / 0xfbb010(0x200000); the mover's +0x77c bits | cleanup |

**Verdict from the code.** The hero state never touches the target's BotWeapon (0xae07bf0) or WeaponDropHelper (0xae6b390): they are only read by the gate (0x69a910). What the whip
carries and throws is **the target entity itself**, through its WebAttachedMotion (0xb21e790, 0x208 bytes, batches 0x102e070 / 0x102e1c0) and MeleeInteractable (0xae90a30,
batches 0xafcae0 / 0xafcc80), driven by the messages HeroStateWebYankAndThrowTargetUpdate / Action (field TargetActor, Direction) and ended by the Local's CheckTransitions /
OnExit (launch direction from Normalize of the hero-target vector, 0xafea50 on the MeleeInteractable). If a weapon leaves the enemy's hands, the target's bot reacts to being
yanked / thrown (the bot's surrender / drop paths use WeaponDropHelper: BehaviorSurrender 0x5afd90, HumanBot::vf49 0x6af4c0, 0x6b0120 / 0x6b0ed0 / 0x6b11a0): the bot side that
runs is found with re/specs/enemyreact/web_whip3.spec (WebAttachedMotion and MeleeInteractable per frame, the messages, BehaviorWebYankAttached, the drop helper's users).
The phase byte +0x2fc of the processor drives the clips; where it is written (the base's per-frame, 0x12a7930's virtuals +0xd0 / +0xd8 / +0xf0, driven by the graph's events) is the
next thing to read for the exact clip timeline.

## The Web Whip, one run (dev/whip-1, record frames 3916 / 5232 / 5926; hooks of web_whip.spec, web_yank_generic.spec, synced_throw.spec)

What the take shows (the enemy / weapon side did not record: see the end):
- **Gate hit as predicted.** ww_mask returned 0x1e (all four directions) three times, 0xe 384 times (the whip bit missing while RB is up or no weapon) and 0x6 seven
  times; ww_pick answered direction 4 / kind 0x13 three times, one per whip; ww_weapon (0x69a910, the target holds a droppable weapon) returned 1 three times (first
  frame of each whip; out[0] = a pointer to the target's BotWeapon: 0x261f1340, 0x26227c40, 0x2571fe80) and 0 for the other 32 calls (unarmed targets: 4578 .. 4591, 8601 ..
  8617 the plain pulls).
- **Order.** Line fire, then HeroStateWebYankGeneric at 3916 with kind 0x5c (HTM +0x268 flags 3: the marker is created on the target, wyg_marker, bwm_batch_b), and ONE FRAME
  LATER the Generic Local's CheckTransitions (0x12b2490, which calls HTM +0x268 through 0x12b2b1d) asks again with kind 0x13, flags 0x42 (bit 1 and bit 6: side attached and
  the whip's own data flag) and the hero enters HeroStateWebYankAndThrow (3917). So the whip is the pull plus a switch of the hero's state; the marker made by the Generic
  state stays on the target.
- **Hero clips.** HeroStateWebYankAndThrow's vf21 0x1298c00 (the perk) fills the clip classes in the processor instance (wat_perk): +0x2d0 = 0x47a89bf8 (ground; 0xc4e9885e
  otherwise, chosen by +0x2ed bit 1), **+0x2d4 the yank clip = 0x58ca5330 = WebSling_Spin_Yank_Whip** (the perk's YankOverride; the unperked default is 0x39908058
  WebSling_Spin_Yank), **+0x354 the throw clip = 0x1987511d = WebSling_Spin_Throw_Whip** (default 0x5f20b9f2 WebSling_Spin_Throw; the perk's fast variant 0x49b364aa
  WebSling_Spin_Throw_Fast), +0x384 = 0x20f58fe3 and +0x388 = 0x74e2cb33, rates +0x378 / +0x37c = 1.0. The first whip (3917) got 0x8e5b4c22 / 0xeae8b14a instead: the
  variants the perk picks when the data flag bit 3 is set (the hero was airborne, flags 0xa vs 0x2; names not in the animset). None of the WebSling_Spin_* classes is in
  data/msm2/anim/peter/animset_classes.json: **they must be baked** (0x58ca5330, 0x1987511d, 0x39908058, 0x5f20b9f2, 0x49b364aa, 0x8e5b4c22, 0xeae8b14a, 0x47a89bf8,
  0xc4e9885e) with their sync joints.
- **Timeline** (whip 2, 5232; the other two agree in shape): 5232 Generic enter, marker on the target; 5233 AndThrow enter (kind 0x13, perk classes set, 127 frames);
  the marker (bwm_batch_a) lives 75 frames (5232 .. 5306 / 3916 .. 3990 / 5926 .. 6000) and ends well before the hero's state (5360); the Local's instance changes once at
  +11 frames (5244: a block of floats +0x344 .. +0x36c set to 0.74 / 0.87 and +0x370 = 1, not identified) and once at +99 frames (5332: +0x34), the exit at
  +127. Whip 1 ran 131 frames, whip 3 76 (ended by a HitReact at 6003). The hero hardly moves (y 3.08 .. 2.98 over the run): the whip is a stationary spin. The BotStateWebYank
  (the plain pull's bot state) never ran for the whips (bwy_* fired only in the pulls at 4592); the take has no record of the target's states, of the weapon object, of
  where the weapon is during the spin or of what it hits. Not in the take: **when the weapon leaves the hands, which object carries it, where it is thrown**.
- Next take: re/specs/enemyreact/web_whip2.spec (the hooks to add, with web_whip.spec etc.): the bot state of the whip BotStateWebYankAndThrow's own slots (vtable 0x531a4a8:
  vf10 0x8aa3d0, vf12 0x3bd560, vf14 0x4940f0; the earlier bwat hook was on a ClassInfo constructor, not a per-frame function), the target's BotWeapon dumped at ww_weapon, the
  hero's AndThrow processor and Local instances every frame (batches 0x1299db0 / 0x12a3920 / 0x12a3ae0) and the clip requests / component creations made from inside the whip's states
  (AnimGraph_Request 0x28c7080 and 0x28a42c0 with `callers` on the state code): the clip class of each phase and the thrown object's creation. Run the same `whip` plan.

## The enemy's side

ClassInfos by name: BotStateWebYank 0xad6fa10 (0x398 bytes; the vtable's slots 10 / 12 / 13 / 14 are 0x8a6580 / 0x8a6830 / 0x3bd110 /
0x3eff80, batch 0x3eb6f0), BotStateWebYankAndThrow 0xad859f0, BehaviorWebYankAttached 0xad892b0, BotStateWebYankMarker 0xae3dbd0
(0x160 bytes, batches 0x8a20a0 / 0x8a2960), WebYankToHeroMotion 0xae91470, SyncedPickupWebYank 0xaeae5e0 (objects),
SyncedPickupWebYankBomb 0xaeae6f0. The hunter's react graph has BotReactYankFly, BotReactGrabbedAndHeld, BotReactYankedByGadget,
BotReactAttachedToWeb and BotReactSyncedThrowNode nodes (gta/plugin/src/msm2host/enemy.cpp names them). The reaction descriptors the TM
reads (AR_WebThrow, AR_WebThrowDown, AR_SyncedThrow, ...) are what the host's react graph must answer per ped (step 3 above).

## Plan

1. Done 2026-10-11: TM +0x268 and +0x480 (exe oracles), the processor's vf10 / OnEnter / OnExit and the Local's vf10 /
   CheckTransitions / OnExit. Left of HeroStateSyncedThrow: the manager setup 0x1276ab0 (+ 0x1276f10), batch A's per-instance 0x1276d30 and
   0x1277180, batch B 0x12767b0, the Local's OnEnter 0x12776b0, batch 0x1277b90 with 0x1277da0 and the four message handlers it registers
   (0x1277c5f .. 0x1277da0). See docs/log/claude-yankport.md.
2. Host: HostWebStrike's line fire into the throw; the ped's side through HostEnemies (the react graph's yank nodes); the hero and
   guest clips baked (anim/bake_classes.py).
3. Ours, not MSM2's (user 2026-10-10): the same throw on a vehicle (cars, tanks, helicopters) with GTA physics on the vehicle; the weapon
   yank (find the MSM2 original with the take of re/specs/enemyreact/web_yank_generic.spec).

## The Web Whip on the host (round eight)

gta/plugin/src/msm2host/webwhip.{h,cpp} runs HeroStateWebYankAndThrow (kind 0x13) and its Local from the ports, requested by the web line fire's yank on an armed ped
(`Ported`'s WebStrikeHooksImpl::yank, Move::WebWhip), with the Env stand-ins listed in webwhip.h. The takes' whips go LineFire -> AndThrow directly (dev/whip-4: frames
5732) or LineFire -> Generic (one frame) -> AndThrow (3904): the host takes the direct path, so the Generic's pull (WygEnv / WgvEnv) is ported and oracle-checked but not
hosted. The weapon leaves the ped at the state's hit test in the entry frame (AtVfF8 -> AtWeaponHit -> MiStart), which the takes agree with: their target batch (hook mi_a)
starts the frame after. Where it flies, the ped's reaction and the hero's pose are not recorded (no target-side take reaches the weapon: wdh_* never fired); tests/host/webwhip_host.cpp
compares the phase sequence (yank 2, throw 4), the frames in each, the clip pair's slots and the weapon frame with dev/whip-2 .. whip-4.
