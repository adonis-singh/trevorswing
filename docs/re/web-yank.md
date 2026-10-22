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
- OnEnter 0x12763c0: copies the data, registers the target with the hero (0x351f9a0), its own WebLineEventManager
  (AddWebLineManager 0x1032080 / 0x28a42c0 class 0xb21e980: round thirteen; not a camera target list), 0x1276ab0: creates the hero's SyncedAnimManagerGame for the move (0x1c6c910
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
| vf22 0x1298e20 (ported) | the anim graph's flags +0x74 (bit 8 off, bit 2 on); the graph variable 0xb1486cf6 = 0x40db7c52 when the target has the component 0xad6ec60 (a Bot), else 0x9d389f4d when flag bit 3 (the target's MeleeInteractable is Size kLarge: "Round eleven"), else 0x18c9caa8: **the spin / throw variant selector**; the message **HeroWebYankAndThrowIntroEvent 0xd9a79ac8** (0x2a3eea0: .data 0xbb51c20, the hero id, the target id at +0x138); then the base's 0x12a76f0 / 0x12a6fe0 and a tail to vf +0x110 (+0x2ec bit 1), 0x129aa50 (flag bit 2) or vf +0x118 | hero graph, event bus |
| every frame, processor batch 0x1299db0 -> 0x129b110 | HeroButtonCache reads of kWebYankSpecial 0x6f08475b and kWebYankBot 0xb513d2d6 (0x1056430, with 0x381260's table hash): the held-button gates; 0x28a8970 (the target), 0x11606f0 (location), 0x1047b30 / 0x1047870 (the hero's WAM user) | the buttons |
| every frame, Local batch 0x12a3920 | finds the processor component (0xb240010) on the actor and copies its phase byte +0x2fc into the Local's +0x410 (0x3676910 on a change); phase 3: after 0.04 s in the phase 0x17f7f60(.data 0x9a84050, actor, 8, 0) (an effect stop); phases 4 / 5: flag +0x412 bit 0 -> 0x17f98f0(.., 8) + vf +0x98(1); then 0x12a9050 (below); phase 4 after 1.0 s in it: 0x10478d0 / 0x1047850 on [[cache]+0x128] (the WAM target release) | the phase machine |
| every frame, Local batch 0x12a3ae0 -> 0x12a91e0 | State_TimeInState, StateDriver_TimeSinceMessage 0x3678de0, the message field 0xbcb74ebf "Direction" written (0x3505730) and sent (0x3678e20) | the target's messages |
| 0x12a9050 | the HeroStateWebYankBase component, **MovingSurfaceRider** (the platform the target stands on), the hero's position, 0x3533ae0 (platform-corrected), the WAM user's virtuals +0xa8 / +0xb0 / +0xa0 / +0x98, the message "Direction" sent with StateDriver_SendMessageA 0x3678bf0 | the hero / platform |
| Local update 0x12a3070 | the processor's component, the target (0x28a8970), the graph's time 0x28cc750 / rate 0x28cc700, 0x425ee0, 0x28c8f30 (facing), the messages **HeroStateWebYankAndThrowTargetUpdate** and **...TargetAction** (0x3505f00, field writes 0x3133b60 / 0x3505730, sent with 0x3678e20 / StateDriver_SendMessageA), RotateVector 0x31297d0, Normalize, **WebAttachedMotion 0xb21e790 of the target** (its position / carrying), AirCombatMotion 0xb215ce0 and CeilingCushioner of the hero (0xfaa950, 0xafa230), 0xf0cb50 (the hero's displacement), the message field **SnapFacing 0x7a248ff0** | the target's WebAttachedMotion, the hero's motion |
| message handler vf15 0x12989c0 | HeroStateWebYankAndThrowTargetAction: the field TargetActor 0x98554e8c (handle -> entity), flags at +0x410, **WebAttachedMotion of that entity** (0x29bd860 on 0xb21e790), the clip time / rate of the graph, 0x129a670 and LinearStep 0x424bc0 (0x5326004 factor), 0x102f710 | the target's WebAttachedMotion |
| Local CheckTransitions 0x12a2a90 (ported) | the WAM user object [self+0x110]: vf +0x700 (done), +0xc8(0.2 s window), 0x108ac00, +0xf8, the state's own vf +0x80 / +0x88, vf +0x2a8, and, in phases 4 / 5 with the target at +0x3ec not flagged (entity +0x10 bit 10) and without Local flag +0x430 bit 2 or with MeleeInteractable +0x18a clear: vf +0xb0; the transition list 0x11a0de0(+0x344) ends the state | the target's MeleeInteractable |
| Local OnExit 0x12a2c60 | the base's 0x12a7f10, 0xafa4a0, 0x17f98f0, 0x10dab70, 0x10e3490, 0x1047850 / 0x10478d0 / 0x1047870, 0xf26f10, 0x119f3f0; **the launch**: the target's WebAttachedMotion and MeleeInteractable, Driver_ActorPosition of hero and target, Normalize x2 (the throw direction), then 0xafea50 x2 (on the target's MeleeInteractable) and 0x14595b0 | the throw |
| OnExit 0x12987a0 (ported) | the graph flags +0x74 |= 0x104; pose object vf +0x58 (0xa, 5, 6; 2); handle release +0x2f8; SturdyPerk off; 0x10537b0; **HeroWebYankAndThrowFailedEvent 0xe496d789** unless the throw completed (flag bit 0); 0x2be4170 / 0x2bd7490 on the target id; combat camera off; handles +0x2f0 / +0x2f4; the stance 0xfb95f0 / 0xfbb010(0x200000); the mover's +0x77c bits | cleanup |

**Verdict from the code (round four; refined in "Round ten": the state's target, +0x308, is the ped's WEAPON actor, not the ped).** The hero state never touches the target's BotWeapon (0xae07bf0) or WeaponDropHelper (0xae6b390): they are only read by the gate (0x69a910). What the whip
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


## Round ten: the weapon and the ped (2026-10-12, dev/whip-4, the exe, the install)

Marks: [exe] read in the exe (decompile / disassembly / the ports); [install] read in the install; [take] seen in dev/whip-4 (three whips, entries E = 3905, 5732, 6345, 60 Hz; no take with a whip has video:
the lead's plan to record one is at the end); [inferred] not read. Scripts of the analysis are under data/scratch/claude-yankport (deleted); the numbers are reproduced by `tests/host/webwhip_host`.

### Who is who
- [take] The processor's +0x308 is the ped's WEAPON actor (ids 0x11a29b, 0x11a2e5, 0x11ad07 in the three whips), +0x30c the ped (0x11a29a, the same ped in whips 1 and 3 with a new weapon in 3); the Local's +0x3ec is the
  weapon, +0x3f0 the ped. The component batches that ran, WebAttachedMotion (0x102e070 / 0x102e1c0, hook wam_a) and MeleeInteractable (0xafcae0 / 0xafcc80, mi_a / mi_b), both belong to the actor 0x6fffb4df18c0, which
  is 0xc0 bytes after the ped's own actor 0x6fffb4df1800 (the BotWeapon's owner, ww_weapon); the WAM's +0x48 is the HERO (0x11a155) and its +0x1d8 the hero's position. [exe] AtlOnEnter for kind 0x13 takes
  the line location's entity 0x1160180 (a line to the weapon: the clips' web lines say `TargetType kTargetWeapon`) as the target and the location's entity (the ped) as the second one.
- [take] None of BotStateWebYankAndThrow's slots (hooks bwat_vf10 / vf12 / vf14 / exit, 0x8aa3d0 / 0x3bd560 / 0x4940f0 / 0x3bd110), BehaviorWebYankAttached (bhv_11), the WeaponDropHelper's 0x6b0120 / 0x6b0ed0 / 0x6b11a0,
  BehaviorSurrender (0x5afd90) or the Generic's pull (bwy_vf13) ran in any of the three whips: the ped's bot never took part. The ped's AI went on: its speed was 2.6 .. 3.5 m/s (a walk) and its yaw turned
  through the whole spin (the wt_upd track of the actor 0x6fffb4df1800: whip 1 speed 1.6 .. 3.4 m/s from E+36 on).

### MiStart, what the hit test does to the weapon (E, the state's frame of entry)
[exe] 0x1299f50 (AtWeaponHit, ported) -> 0xb00530 (MiStart(mi, hero, duration, clip class)): on the weapon actor it destroys DeleteActor 0xc2063b0, ShotBase 0xc241da0, ShotMotionBase 0xc243410, DodgeableShot 0xb6c9cc0,
Arrow 0xad8a0a0, WebYankToHeroMotion 0xae91470, any earlier WebAttachedMotion and KickableComponent 0xc225640, sets the MI's state, then creates a new
WebAttachedMotion 0xb21e790 (+0x48 hero, +0x6c the duration and +0x70 the clip class the hit test passed: [take] 0.366 s = +0x344 and the throw clip 0x1987511d), calls 0x2be3b40 on the PhysicsComponent 0xbe27550 ([inferred]: it stops the
weapon's own simulation; the take shows the WAM alone moving it) and posts the MI start event. [take] hook mi_a runs once, in E+1.
The ped itself is not touched: no function of its bot ran. `YankAndThrowSecondaryAttachment` (0xb21eb90, added on the ped by AtWeaponHit) has empty slots (vtable 0x5428168: null thunks): a data marker.

### The weapon's path (the take's WAM +0xd0, per frame, in the hero's own axes)
- [take] E and E+1: where the ped's hand held it (10.4 m away). From E+2 to the throw phase: hero-local (-0.40, 1.99, 0.60) (identical in whips 1 and 3; whip 2 drifts from E+5, the hero is turning to the ped there).
- [take] From the third frame of the throw phase (E+13 / E+14 / E+11): 0.087 m from the hero pose's `igLoc_RT_webEnd` (the locator times the actor matrix, as the web hands use it) in whips 1 and 3 up to the release
  (tests/host/webwhip_host.cpp prints the per-frame distance: 0.087 .. 0.088 m in whip 1 for 29 frames; whip 3 0.09 .. 0.25 m; whip 2, where the hero turns toward the ped in the take and not in the host, 0.58 .. 0.68 m and 0.087 m again at
  the end); the left web end is 1.3 .. 1.8 m away. So the WAM carries the weapon on the clip's right web end: [inferred] its +0x6c / +0x70 (duration, clip class) are the clip it samples the joint of.
- [exe] The release: AtThrowStep (port/state/web_yank_and_throw_phase.cpp, exe-oracle checked in round six) when the throw clip's time passes +0x348 (the marker 0xa166aa82 at 0.2369 s of 0x1987511d): flag +0x39c bit 0
  (thrown), then on the weapon actor the BotSpecialInteractReactionComponent (0xad96c60) gets the ped's id (0x609b20) and the MeleeInteractable the ped as its target (0xaffda0(mi, +0x30c, +0x310): the weapon homes on the
  ped it came from; without a ped, a direction built from the state's vector, 0xaffd00), then 0x129a0f0 (below), WAM +0x1fc = 1 and a WebThrowEvent message to the hero. [take] flag bit 0 turns on at E+41, E+41, E+37 = the
  host's release frames exactly (tests/host/webwhip_host.cpp); bit 6 (0x40) is the Y button's release (fight.py's hold), not a hit. The WAM ends that frame (its last wam_a call), the MI is in state 4 (its +0x40) and holds a new entity id in
  +0x254 (0x11acf0 / 0x11ad4b: created at the throw, the projectile).
- [take] The strike: whip 1's MI +0x2a0 turns 1 at E+51 (E+42 of whip 2 stays 1 from the release on: not usable) and the ped's speed jumps from 3.4 to 11.9 m/s between E+52 and E+53 (whip 3, the ped 5 m away:
  E+40 -> E+41 with the release at E+37, so 4 frames of flight; whip 1: 11 frames for 9.8 m). In whip 2 the ped never exceeded 3.7 m/s to E+75: the weapon did not hit it (the throw is a projectile, not a certain hit).

### The ped's reaction to the hit
- [take] Whips 1 and 3: from the strike the ped's speed is 11.2 .. 12.3 m/s along the hero-to-ped line for 20+ frames (whip 1: 11.4 .. 11.9 m/s to E+75), its y a 0.5 m arc (1.21 -> 1.71 -> 1.21 in whip 1 over frames E+51 .. E+95), then
  a slide that decelerates smoothly to rest (whip 1: about 10 m from the strike to rest, at rest by E+130 = the end of the hero's state). The ped's yaw turns about by ~130 degrees in the 10 frames before the strike. What it plays
  (clip names) and its health are not in the take. [take, inferred] A fly back: the flight is the react graph's fly back (BotReactFlyBackNodeDef / BotStateFlung, ported speed 22 m/s at 7 degrees for the kick throw's
  `YankGroundCloseRange` node), here at about half that.
- [exe] 0x129a0f0 (PORTED this round, port/state/web_yank_flyback_mod.cpp, exe oracle 1,000,000 cases, 616,491 reaching the component, 0 mismatches; three hand mutants caught: the two stores swapped 154,339 of 300,000
  checks, the clamp `>= n` -> `> n` at case 245, the perk flag bit 2 -> 4 147,239) puts a FlybackReactionMod (ClassInfo 0xb2624b0) on the weapon actor: +0x4c = ThrowDamageMultiplier, +0x48 = KineticMultiplier (the hero
  config's YankThrowSpinData.PerSpinData, 0x18-byte entries, interpolated between the entry of the spins done before and now by the spin progress +0x390), +0x50 the web whip status perk's value. [install]
  configs/heromeleeconfig/heromeleeconfig.config: PerSpinData = {SpinDamageMultiplier 0.5} | {kinetic 1.5, spin 1, throw 1.5} | {kinetic 2, spin 1.5, throw 2}, DefaultSpinDamage 5, DefaultSpinRate and
  HeavyObjectSpinRate 1.66, MaxSpins 3. [inferred] The component is read by the ped's react graph when the weapon's impact (MI 0xafcf80, which builds the damage and asks the target's HitReactGame 0x69ae40 for its reaction
  record, as the yank's request does) reaches it: the kinetic multiplier scales the fly back's speed, the throw multiplier the damage. Which react node / DamagePacket the hunter's graph answers is not read (ThrownHitReact 0xc5da2c39 is
  the Sandman's own).
- [take, exe] What the ped does when the weapon is taken: nothing from MSM2's side (no bot or drop-helper function ran); GTA's AI would go on.

### What is MSM2's and what is ours in the host (round ten)
| | MSM2's (exact or read) | ours (STAND-IN, named in whipweapon.h / enemy.cpp) |
|---|---|---|
| weapon take | the hit test in the entry frame (the ported state), the weapon actor as the target | the world's prop of the weapon's model, frozen, placed each frame (World::takeWeapon / placeWeapon / dropWeapon) |
| carry | the right web end locator of the hero pose; the release at clip time +0.348 (checked: frames 41 / 41 / 37 equal the take's) | the 0.087 m offset left out; the hold point (-0.40, 1.99, 0.60) in E+2 .. the throw phase (the take's value, WAM not ported); a 2-frame blend into the web end |
| flight | homing on the ped it came from (0xaffda0 on its id) | a straight line at 68 m/s (the take: 4 frames for 5 m, 11 for 9.8 m: the real launch is not read) to the ped's chest; a certain hit |
| the ped | its own AI runs through the spin | held where it stands (World::takePed) from the take to the strike |
| the hit | one reaction, a fly back of the ped | the final blow (GTA lethal damage), GTA's ragdoll launched along the hero-to-ped line at 11.7 m/s x the FlybackReactionMod's KineticMultiplier (read from the install by the ported 0x129a0f0), lift 3.5 m/s; the prop falls with a small velocity |

### The same spin on unarmed targets and vehicles (design note, nothing implemented)
- [take, exe] Unarmed hunter: kind 0x5c (nothing in its reaction set) is HeroStateWebYankGeneric: a BotStateWebYankMarker on the ped at the hero's OnEnter, its bot enters BotStateWebYank ~14 frames later and WebYankToHeroMotion
  (0xae91470) moves it 5 m -> 1.8 m in ~35 frames; no spin. Kind 0x26 (AR_SyncedThrow record) is HeroStateSyncedThrow with the guest clip React_KickThrow and the node's fly back (22 m/s at 7 degrees; hosted already:
  syncedthrow.cpp). The kind-0x1d record (AR_WebThrow / BotReactAttachedToWebNodeDef, the WebThrowEnemiesPerk) sends the SAME HeroStateWebYankAndThrow with the enemy as the carried object: the bot-side states
  (BotStateWebYankAndThrow 0xad859f0, BehaviorWebYankAttached 0xad892b0) would run then; no take has them (a take: web_whip3.spec on an unarmed hunter with the WebThrowEnemies skill).
- MSM2's own data for heavy things: HeroMeleeConfig.YankThrowSpinData has HeavyObjectSpinRate (the host's perk loader reads it) and MaxSpins / PerSpinIncrease / MaxTimeBetweenPresses (more spins by presses): the state is the object spinner of
  MSM2's environment yanks ("WebYankEnviro"): an object with a MeleeInteractable and a WebAttachedMotion is the carried thing, which is what the weapon is.
- A host call on a vehicle needs: (1) a target that is not a ped: `HostWebWhip::requestObject(entity)` beside request(ped) (TransitionWebYank's reaction record is a ped's; kind 0x13 / flags 0x42 forced as the whip does,
  the `armed` gate replaced by "carryable"), its MI / WAM blocks being the host's plain ones as now; (2) the web line fire to the vehicle (HostWebStrike's yank hook calling it where CrossGame::aimedVehicle finds one: today host.cpp's
  0.5 s Y hold calls CrossGame::spinStart without a hero state); (3) WhipWeapon generalised from a prop to an entity: placement by velocity toward the point (as CrossGame::spinFrame follows its circle, so GTA's physics
  meets what is in the way) with the hold point and the web end offset by the entity's half-size (kSpinClear); (4) the release's throw direction from the state's throw vector (+0x388, which the Local's facing sets) at a speed
  of ours scaled by the install's PerSpinData kinetic multiplier, no homing target unless a ped is aimed; (5) the impact: CrossGame's wreck (engine / body health 0, the explosion of weakened ones) and the ped's strike
  through weaponStrike for what it hits; (6) tanks and helicopters: velocity-following moves any GTA entity, but the carried point must stay inside the entity's box (a 12 m helicopter needs the web end far from the hero:
  hold distance = half-size + kSpinClear) and mass makes the hero's own pose a prop only (his root does not move).
  An unarmed ped: the same with a bot as the object: HostEnemies carries it as a Waiting bot posed with the react graph's BotReactAttachedToWeb / BotReactGrabbedAndHeld nodes (enemy.cpp names them) at the web end and
  releases it into the fly back (weaponStrike's route), one more MeleeGuests call (`carry(ped)` / `release`).

### Where the lead should look in GTA, and the take that is missing
Y held on an armed ped: the ped stands still while Trevor spins (it turns about in MSM2; ours does not), the weapon leaves the ped's hand in the first frame, hovers over his head, follows his right hand's web through the throw
clip and flies at the ped as the clip passes 0.237 s (about 0.2 s after the slow motion ends), the ped is flung away from Trevor along the line and dies; the prop drops. A video of a real whip is missing (no take with video):
`MSM2_OWNER=<you> harness/fight.py dev/whip-5 --plan x@0.4*1,wait:2,whip,wait:6,whip,wait:6 --save peter_motorpool --video --spec <the specs of dev/whip-4's session.json>` records two whips with the screen (the plan of dev/whip-4 with `--video`).


## Round eleven: the spin on people and vehicles (2026-10-12; the exe, the install, dev/whip-5)

Marks as in round ten: [exe], [install], [take], [inferred]; [ours] is the host's own. Nothing here ran in a game.

### What Y held + RB does on an UNARMED enemy [take dev/whip-5, exe]
dev/whip-5 (video.mkv, four `whip` steps at video 15.1 / 25.1 / 35.0 / 45.6 s on unarmed and shield hunters, record frames 3816 / 4411 / 5007 / 5638):
- Whips 1, 2 and 4: HeroStateWebLineFire (3850 / 4471 / 5672), 50 frames later HTM +0x268 with **kind 0x5c, flags 3** and HeroStateWebYankGeneric (3900 / 4521 / 5722): the
  plain pull. ww_weapon (0x69a910) answered 0 on every call (no droppable weapon), the Generic Local's 0x1460560 answered 0 in the frame after each entry (no whip, no web
  throw), BotStateWebYank ran from 14 frames after the entry (3914 / 4535 / 5736). The video: the green line goes out to a hunter, he is dragged to Peter's feet, nothing
  is spun or thrown; in whips 2 and 4 Peter is hit out of the pull after 62 / 55 frames (HitReact), in whip 1 the state ends by itself after 88 frames (AlertedIdle).
  Whip 3: the line fire at 5040 is cut by a HitReact 13 frames later (Peter is knocked onto the bonnet of a truck in the video).
- During the line fires of whips 2 and 4 the reaction record was also asked with kind 0x26 (the kick throw's) and found, yet the request was 0x5c: in dev/yank-1, with Y
  alone, the same close target got 0x26. [inferred] RB pressed in the line fire is what turns the kick throw into the Generic, the door to the whip (0x13) and the web throw (0x1d).
- So MSM2 has three answers to a held Y on an unarmed enemy: 0x26 the kick throw (hosted), 0x5c the pull (ported, not hosted), and **0x1d**, the pull followed one frame later by
  HeroStateWebYankAndThrow with the enemy as the thing on the web. Only 0x1d swings an enemy round and throws him: it is "the spin on people". No take has it.

### Kind 0x1d [exe]
0x1460560 (the Generic Local's CheckTransitions 0x12b2490 calls it one frame after a kind-0x5c entry): 0x1d when the hero has the component **WebThrowEnemiesPerk** (0xb6b9af0, the
skill WebThrow), the object 0x1460b40 finds for the pair has a bit of 0x10000401 in its flags (+0x108 | +0x10c) or is absent, 0xfb94e0(.., 10) and the target's HitReactGame accepts a packet of kind 0x1d (0x145fcf0); then
0x25 by other flags; 0x13 (the whip) only with .data 0xb23f385. The request is HTM +0x268 with kind 0x1d, **flags 2** (the line attached), and the ported TransitionWebYank takes
HeroStateWebYankAndThrow when the reaction record is a throw (AR_WebThrow / BotReactAttachedToWebNodeDef 0x1111a067). The saves of the takes do not own the skill.

### One state, three kinds of target [exe: the ports, read again for what they branch on]
| | the whip's weapon (kind 0x13) | a throwable object | a bot (kind 0x1d) |
|---|---|---|---|
| requested by | HTM +0x268, flags 0x42 | **HTM +0x270 0x110dd50** (slot 78: the L1 + R1 target 0x10481a0(.., 5, 1); a MeleeInteractable on the ground: this state, in the air AndThrowDown; a pickup: the Enviro states) with the constructor's data, the location on the entity, +0x84 0, +0x88 the hold 0x11377e0 | HTM +0x268, flags 2 |
| line attached at the entry (data +0x7d bit 0 -> +0x2ec bit 1 clear) | yes | **no**: the state resets to phase 0 and fires the line itself (clip +0x2d0, WebSling 0xc4e9885e) | yes |
| +0x39d bit 1 (data +0x7d bit 2, from flags 0x40) | set: the yank goes straight to the throw | clear: **the spin phase** | clear: the spin phase |
| target test | MeleeInteractable 0xae90a30 | MeleeInteractable; its +0x80 is MeleeInteractablePrius **Size** (enum 0x32b52f24: kStandard 0, kStandardWithPreparation 1, kLarge 2): 1 -> +0x39c bit 2 (the prepare phase), 2 -> bits 2 and 3 | Bot 0xad6ec60 -> +0x2ed bit 1 |
| config block (HeroMeleeConfig) | YankThrowData +0xc00 (or YankThrowFastData +0xc18 with a ShotBase) | YankThrowData | **YankThrowBotData** +0xc30 |
| clip variant tag 0xb1486cf6 | 0x18c9caa8 | 0x9d389f4d for kLarge | 0x40db7c52 |
| hit test 0x1299360 | MiStart on the weapon (0xb00530) | MiStart on the object | the reaction 0xbe0df0(target, kind, hero) and a **BotWebAttachedMarker** (0xad92610: +0x48 the hero, +0x50 the hero's spin clip class, +0x54 the yank duration) |

The hold (0x11377e0, data +0x88 -> +0x358): HeroMeleeConfig YankHoldDuration_Bot (+0x704) for a bot, the MeleeInteractable's OverrideYankHoldDuration (+0xf8) else
YankHoldDuration_LargeThrowables (+0x6fc) for Size != 0 else YankHoldDuration_Throwables (+0x6f8), YankHoldDuration_Enviros (+0x700) for a pickup. [install] 0.3, 1.0, 0.2,
0.4 s. 0x129b110 counts the time a yank button stays down (+0x35c) against it into +0x360; let go before it is full: -1 and the state ends itself (0x1299c90, clip 0x5dd3587e).

### The phases of the spin kinds [exe: port/state/web_yank_and_throw_phase.cpp, oracle-checked in round six]
0 (not attached only): the WebSling clip; when it has ended the prepare phase (+0x39c bit 2) or the yank. 1: WebSling_Spin_Prepare (0x20f58fe3) at a rate that ends it with
the hold (clip length over the hold's rest, at most .data 0x99e80a0 = 1.5). 2: WebSling_Spin_Yank (0x39908058) at a rate that ends it with the yank duration (0x129a2d0: the
data's distance / time block, +0x330 = 2 .. 20 m, 0.3 .. 0.9 s for kLarge, +0x320 = 5 .. 30 m, 0.3 .. 0.6 s else, times YankDurationScale); the line events' hit test falls in
its first frame. 3 (0x129ab90 / 0x129b420): WebSling_Spin_Spin (0x74e2cb33) again and again: the rate +0x364 moves at 5 / s (.data 0x99e80a4) to +0x368, which starts as
**HeavyObjectSpinRate** (+0xd18) when +0x39c bit 3 (Size kLarge) and **DefaultSpinRate** (+0xd14) else and gains **PerSpinIncrease** (+0xd1c) at every loop; +0x38c counts the
loops, +0x390 is the progress in the loop, +0x394 the time since kWebYankBot (or its alternate) was last pressed; it goes to the throw when the count reaches **MaxSpins**
(+0xd24; 1 when +0x39c bit 7 is clear, which only a YankForcedTarget on the target does), or after a first loop when no press came within **MaxTimeBetweenPresses** (+0xd28).
**MaxSpinRate (+0xd20) is not read by the state** (no reference in the ported phase functions). 4: WebSling_Spin_Throw (0x5f20b9f2); the release when its time passes its
0xa166aa82 event (+0x348: 0.6 s in the unperked clip), where 0x129a0f0 (ported) writes the FlybackReactionMod from the PerSpinData entries of the count before and the
count now, mixed by +0x390, and a MeleeInteractable is launched along the vector +0x314 (0xaffd00) or at the entity +0x30c (0xaffda0).
- HeroYankAndThrowSpinData (HeroMeleeConfig +0xd08; data/re/reflect.tsv): +8 DefaultSpinDamage, +0xc DefaultSpinRate, +0x10 HeavyObjectSpinRate, +0x14 PerSpinIncrease,
  +0x18 MaxSpinRate, +0x1c MaxSpins, +0x20 MaxTimeBetweenPresses, +0x28 PerSpinData. [install] 5, 1.66, 1.66, -, 3, 3, -; the two it leaves out are the type's own
  defaults, 0.33 and 0.4 ([exe] the constructors run by tests/wam wam_type_defaults: 5, 1.5, 1, 0.33, 3, 3, 0.4; a PerSpinData entry: 1, 1, 1).
- The throw vector +0x314 starts as the direction to the target at the entry and is set by the message HeroStateWebYankAndThrowTargetAction (0x12989c0: fields 0x98554e8c
  the entity +0x30c, 0x4b3b1694 the vector, 0x82665f99 +0x310); who sends it (the hero's throw targeting) is not read. 0x129a670 (read: the angle about up from the hero's
  facing to +0x314 by 0x3127b50, taken the long way round from pi - pi/4 on for the kinds that spin) is what the Local's update turns the hero by through the throw clip; the
  Local's own +0x388 / +0x37c (the facing it ends with and the clip time of the turn's end) come by a message whose writer is not read either.
- [host run, not MSM2] On the host's graph the count +0x38c is already 1 in the first frame of the spin (the yank clip, run to end exactly with the phase, is still an active
  ended instance in that advance, which is what the ported graph's completion mask 0x28d4560 counts): with the button down the spin clip plays two full loops before
  MaxSpins = 3 is reached, and with it up the throw comes MaxTimeBetweenPresses after the yank. With MaxSpins 1 that reading gives no spin loop at all and PerSpinData
  entry 0 exactly, which fits "0 is for pre-upgrade"; whether MSM2's graph answers the same in that frame needs a take.

### The bot's side of kind 0x1d [exe, install: the hunter's react graph; never recorded]
The hunter's graph (Enm_kraven_melee_reacts) has one BotReactAttachedToWebNodeDef: DefaultDriverName empty, **MatchSourceAnim on**, HeightOffset 0, RadialOffset 0,
DamageWhileAttached on with amount 0, OnThrowAway -> the BotReactFlyBackNodeDef "YankedWhileWebbed" (FlightDriver React_WebSling_Spin_Throw, BaseDirectionType 6,
FlybackModifiedDirectionSpeedBased: OutgoingSpeed 20, OutgoingSpeedMax -1, OutgoingPitch 5, FlightGravity -12, FlightDrag -0.2; DamageOnLand 10), OnThrowDown -> a skill
check, OnAbort unconnected. The hunter's anim graph has **WebSling_Spin_Yank and WebSling_Spin_Spin under the hero's own class hashes** (0x39908058, 0x74e2cb33): [inferred]
MatchSourceAnim plays the bot's class of the hero's clip, which the marker's +0x50 names. BotStateWebYankAndThrow (0xad859f0), BehaviorWebYankAttached (0xad892b0) and the
WebAttachedMotion's path are not ported. The fly back's speed is not scaled by the FlybackReactionMod here: OutgoingSpeedMax ("when damage sets a KineticMultiplier, we'll
lerp between the default value and the max value") is -1. Round ten's "the kinetic multiplier scales the fly back's speed" is therefore a lerp to a node's max where it has one.

### On the host (round eleven)
`HostWebWhip::requestObject(entity)` (gta/plugin/src/msm2host/webwhip.cpp) runs the same ported state for what `World::carryable` answers:
| | MSM2's (exact: the ported state; or read) | ours |
|---|---|---|
| a vehicle: the request | the data HTM +0x270 builds for a MeleeInteractable (read from 0x110dd50, not ported: the ported kind-0x1d branch's data with the two words 0x270 sets), Size kLarge: phases 0 to 4, the hold YankHoldDuration_LargeThrowables read from the install, the heavy tag and durations, HeavyObjectSpinRate | that a vehicle is a large throwable at all; the input: Y on the ground with no ped for the line and a vehicle within 45 m and 20 degrees of the camera (CrossGame::aimedVehicle), where MSM2 uses L1 + R1 and its ranged target |
| an unarmed ped: the request | kind 0x1d through the ported HTM +0x268 with a throw record, the ped a Bot (YankThrowBotData, tag 0x40db7c52), the line the line fire's | by the user's choice (2026-10-12: "real spin, ours on msm animation"): Y with RB down, without the skill test and without the Generic's frame; the reaction record is answered, not asked of a react graph |
| the hero | every clip, rate, phase, the spin's count and rates from the install's config, the release frame, the FlybackReactionMod (0x129a0f0), the turn to the throw vector by the Local's update | the throw vector is the camera's heading each frame (the TargetAction's sender is not ported); the Local's +0x388 / +0x37c are written from the processor's vector and +0x348; 0x129a670 is read, not oracle-checked; the button down counts as the spin's press; the perk's fast throw press (kMelee) is not hosted |
| the target on the web | the hit test's frame; the pose's igLoc_RT_webEnd as the place (the whip's takes) | all of the path (whipcarry.h): the ease over the yank duration, the push out to half size + 2.5 m and up to half height + 0.8 m, a ped's feet 1.1 m under the web end facing the hero, the vehicle moved by velocity with a capped spin |
| the throw of a vehicle | the direction (the state's +0x314), the kinetic multiplier (PerSpinData by the loops done) | 42 m/s times the multiplier, 0.165 rad up; engine and body health 0 as it leaves; a weakened one explodes at its landing (CrossGame's fuse); what it hits is GTA's physics |
| the throw of a ped | the fly back of the react node's OnThrowAway: 20 m/s at 5 degrees along the throw vector | GTA's ragdoll flies it (BotStateFlung not ported: gravity 12, drag 0.2 and the flight driver are not applied); the hit's lethal damage: the final blow |
| the ped's pose on the web | its own class of the hero's clip (MatchSourceAnim) when the hunter's graph and bake have it | the bake of 2026-10-12 has neither WebSling_Spin_Yank nor WebSling_Spin_Spin for the hunter: until then React_Carry_Idle, a held pose of the hunter's graph (our choice) |

### The takes that are missing
- Kind 0x1d: a save that owns WebThrow (data/re/skilltree.txt r3c4: WebThrowEnemiesPerk, after WebWhip): `MSM2_OWNER=<you> harness/fight.py dev/webthrow-1 --plan x@0.4*1,wait:2,whip,wait:6,whip,wait:6 --save <that save> --video --spec <dev/whip-5's specs>`
  (the `whip` step is Y held with RB 0.9 s in; wygl_whip_kind's post rax must read 0x1d, wat_* then record the spin phase: wat_p_cfg, wat_p_pressed, wat_p_wam fire only there),
  plus hooks on the bot: BotStateWebYankAndThrow's slots (bwat_vf10 / vf12 / vf14 are in web_whip2.spec), the marker's creation (0x28a42c0 with callers 1299360-1299810), wam_a
  on the bot and the react pick 0x4c58c0.
- An object (HTM +0x270): fight.py has no step for it; one that holds LB + RB 1.6 s facing a throwable (`live(buttons=B["LB"] | B["RB"])`), with a hook on 0x110dd50 (pre regs, the data at [rsp+0x30] after
  the call) and the wat_* hooks; it would also settle the spin count's first frame.


## Round twelve: the carried bot's clips, the state's web lines (2026-10-13; the install's clips, nothing recorded)

### The clip pair of the web throw [install: the classes evaluated with anim/bake_swing.py's evaluator, joints by forward kinematics, model space]
| class | hero (peter) | bot (hunter) |
|---|---|---|
| WebSling_Spin_Yank 0x39908058 | aggro_sling_toss_intro_spiderman (15 frames; the heavy variant aggro_sling_toss_heavy_intro, 20), root still; RT_webEnd from 10.14 m ahead to 3.28 m, 0.91 .. 0.98 m up; "sync" at his root | react_sling_toss_intro_thug_unamred (15 frames), root motion 6.68 m forward; "sync" from 10.02 m ahead of the bot to 3.38 m; pelvis 0.91 .. 0.99 m over the root |
| WebSling_Spin_Spin 0x74e2cb33 | aggro_sling_spin_spiderman (32 frames), root turns once round; RT_webEnd 3.2 .. 3.3 m from him, 0.94 m up; "sync" at his root | react_sling_toss_fwd_thug (32 frames), root turns once round; "sync" 3.0 .. 3.4 m ahead of the bot; pelvis 0.94 .. 0.95 m over the root, the head sinking from 1.46 m to 1.02 m half a metre toward the hero: the body lies in the air along the web |
| the throw | WebSling_Spin_Throw 0x5f20b9f2: aggro_sling_throw_spiderman (71 frames); RT_webEnd round behind him and out to 9 m; WebThrowEvent at 0.6 s | no class of that hash; React_WebSling_Spin_Throw 0x5101b2f0 = react_sling_throw_outro_thug_unarmed (79 frames, root motion 20.8 m) is the fly back's FlightDriver |
- Aligned as a synced pair (the bot's "sync" joint on the hero's, rotations included) the bot's pelvis is on the hero's RT_webEnd: 7 samples of the yank within 2 cm
  (e.g. halfway: web end (-0.27, 0.93, 8.84), pelvis (-0.27, 0.94, 8.86)), the spin's ends within 1 cm; the bot's sync joint is straight ahead of it within 4 degrees. So
  the web end holds the bot by the pelvis, the bot faces the hero, its root is on his ground under the web end, and its own classes of the hero's clips run at his phase:
  that is what BotReactAttachedToWebNodeDef's MatchSourceAnim with HeightOffset 0 / RadialOffset 0 has to produce. [inferred: the bot's states are not read]
- The hunter's bake (anim/bake_classes.py --actor hunter) took React_* and a list; WebSling_Spin_Yank and WebSling_Spin_Spin are layer 0, playable, not additive, their
  clips exported: added to the list. They bake in 0.6 s into a staging directory (15 and 32 frames, roundtrip 0.015 degrees).

### The hero clips' web line events [install]
| clip (phase) | events |
|---|---|
| aggro_sling_fwd_spiderman (WebSling, phase 0) | StartWebLineEvent kRightHand at 0.227 s |
| aggro_sling_toss_heavy_prepare_spiderman (prepare, phase 1) | StartWebLineEvent kLeftHand 0.200 s, kRightHand 0.365 s, kLeftHand 0.563 s |
| aggro_sling_toss_heavy_intro_spiderman (the heavy yank) | the same three |
| aggro_sling_toss_intro_spiderman (the light yank) | none (a TimeScaleStartEvent that is not enabled) |
| aggro_sling_spin_spiderman | none; YankAndThrowAttachEvent 0.106 s, 0xcef60b1a 0.198 s |
| aggro_sling_throw_spiderman | none; YankAndThrowAttachEvent 0.432 s, WebThrowEvent 0.600 s |
No clip of the unperked family stops a line (the whip's aggro_sling_spin_throw_whip has StopWebLineEvent kBothHands at 0.416 s); none of the starts overrides the
location: the far end is the manager's entity. The state owns the managers (0x129aa50: 0x1032080 / 0x28a42c0 class 0xb21e980 / 0x1032f00 with the location +0x100) and
line objects per location (0x12a7180: class 0xb21ea90, 0x1033900, 0x1034080; handles +0x144 / +0x148), which are not ported: the hit test waits for them.

### On the host (round twelve)
- The carried ped (enemy.cpp carryClass / carryPlace, whipcarry.h): its own class of the hero's clip at the hero's clip phase, its pelvis (the joint of the pose it shows)
  on the point HostWebWhip's web holds, its forward toward the hero. MSM2's: the classes, the phase rule, the pelvis on the web end. Ours: the path of the hold in the
  pull (the ease from where the ped stood, never outward), facing the hero instead of the sync joints' rotations (within 4 degrees), the spin class left running on its
  own clock through the hero's throw clip, React_Carry_Idle for a bake without the two classes.
- The web (ported.cpp whipWebFrameStep): one HostMeleeWebLines on the state's target with the hero clips' own StartWebLineEvents from the install. Ours, each for an
  unported part of the state: a ped's web out from the state's first frame (a right-hand start at the first clip's time 0: the line fire's line carried over), the
  lines' end at the release and at the state's exit, the far end one point (the vehicle's origin, the ped's pelvis). The drawn stand-in line of round eleven is deleted.
- The graph record the state reads ([[cache]+0x50] +0xa0 / +0xa8, HostWebWhip::graphRecord): clips that were on the layer before the state entered are left out. In
  the takes the whip is taken in the middle of the line fire's clip; on the host the line fire's clip has ended when the yank is asked, and that ended clip, blending
  out, made the yank phase "done" in the entry frame (0x129be90 without a WebAttachedMotion yet). Ours; it brings the traversal's whip to the takes' 9 .. 12 frames of yank.

## Round thirteen: the kick throw's clip pair, the line managers, the camera in a yank (2026-10-13)

### The kick throw's 120 frames are its clip variant, not a pause [install, takes dev/whip-3, dev/yank-3]
- The hero class KickThrow resolves through a clip group (key 0xe37d45b5) keyed by the graph tag kDirection 0x4548da6: North 0x3444af63 ->
  aggro_dodge_flipover_kickthrow_bk_spiderman (2.0 s), South 0xa97bead5 -> ..._fwd (1.8 s, also the default), East -> ..._right, West -> ..._left (2.0 s). The
  guest class React_KickThrow (group 0x4f0ede58) is keyed alike (North: react_dodge_flipover_kickthrow_bk_thug, 1.4 s).
- The tag is set before the class request: the manager setup 0x1276ab0 calls 0x1276f10 (FaceThrow), which faces the entity of the data's +0x110 (0x119eb30) or, without
  one, the data's direction +0x114 (0x119ed90, cos limit 0.707): st::DirectionTag(st::DirectionLocal(dir, the hero's rows), false, false, 0.707).
- The takes (hook st_manager, post, the state's bytes; five throws of dev/whip-3, two of dev/yank-3): +0x110 = 0, +0x114 = the hero's forward (local (0.00, 0,
  1.00)), +0x138 = 2.0 (the clip's length), +0x130 = 0.5, +0x12c = 0.0. So the tag is North and the clip the 2.0 s one. The throws' game time is 2.006 .. 2.016 s
  with a constant frame time: no frame is slow, there is no hit pause in it.
- The host had no tag (the default, South: 1.8 s = 108 frames). It now sets the tag on the hero graph in FaceDir and on the guest before its class request
  (MeleeGuests::syncBegin's direction); the data's direction is the hero's forward as in the takes.

### Which state keeps the line fire's web [exe]
- Line fire's OnExit (WlfOnExit 0x1288350) keeps its WebLineEventManager only when the next state is-a HeroStateWebYankBase 0xb2404b0, WebYankStruggle 0xb241cf0 or
  WebLinePullReact 0xb24c970. HeroStateSyncedThrow derives from HeroStateBase directly (RTTI), so the kick throw does NOT keep it: the two lines of the line fire
  end, and the throw's OnEnter makes its own manager (above), which the hero clip's events drive: StartWebLineEvent right and left hand at 0, StopWebLineEvents at
  0.467 s.
- HeroStateWebYankAndThrow is a yank base state: the line fire's two lines (right hand to the bounds centre, left hand to the neck) stay on the target until the
  state ends them. Hosted for the web throw of a ped (kind 0x1d). For the whip MSM2 re-attaches the kept lines to the weapon; not hosted (the whip's weapon has no
  drawn web, as before).

### The camera in a yank [take dev/yank-1 nav_cam2; the GTA sessions' combat.csv]
- MSM2: camera to hero 7.53 -> 6.75 m through the line fire, 7.0 .. 7.3 m through the throw; from frame 59 of the throw it moves in to 3.3 .. 3.5 m within about 15
  frames (the largest step 1.32 m in a frame). Never a close-up at the start. The wide framing is MSM2's combat camera, which the host does not run.
- The feedback's close-up was the host's line fire: every session before 2026-10-13 (fb-kick at 1.8 m, yank-gta at 3 and 5 m, reg-yank, whip) brought the camera
  from 4.56 m to 2.14 m by the line fire's last frame (at most 0.26 m a frame). rt7-yhold-20261013-000134 (the build with the ranged pick's type 1) stays at
  4.48 m or more: the traversal strike's camera module no longer starts for a yank's line fire. Offline now: 4.51 .. 5.44 m (ped at 5 m), 4.51 .. 4.95 m (1.8 m).

## Round fourteen: the released lines, and whose camera a yank has (2026-10-13)

### A released line stays on its entity [take dev/enemyreact-3 video 47.5 .. 49.5 s; the ported rope]
- MSM2's kick throw on video (the yank of frame 5733): the line fire's two lines hand to enemy; the flip under the enemy with the lines still on it; after the kick
  thin slack strands run from the flying enemy back to the ground near the hero and are gone about 0.5 s later. A let-go line keeps its far end on the enemy.
- The ported rope does the same as long as its far entity resolves. The host's kick throw answered the far end only while the ped was the manager's guest, so after
  the kick the two let-go lines stayed where the ped had stood: 0.6 m pieces from the ground up, dissolving for 1.4 s (session k13-yhold-20261013-014650,
  combat_webs.csv ropes 2 and 3). The far end now follows the thrown ped until the state ends.

### The camera around a yank is the combat camera, not the throw's [takes dev/yank-1, dev/yank-3; exe]
- dev/yank-1 (throw at 5857): 7.5 m for the four seconds BEFORE the throw, 6.8 .. 7.3 m through it, 3.3 .. 3.7 m from 72 frames in. dev/yank-3 throw 2
  (10103): 7.0 .. 7.6 m before, through and after (8.6 m at +108), no move-in at all. dev/yank-3 throw 1 (5335): 1.2 .. 2.4 m before and through, OUT to 7.3 m
  from 60 frames in. So the distance does not belong to the throw: it is the hero's combat camera (about 7.5 m) coming and going with the fight, here at the kick.
- The throw's own camera calls [exe]: OnEnter 0x103a110 and OnExit 0x103c0f0 on the CombatCameraManager only start and end the CombatCameraHitEffects (0xae768b0)
  on the two main cameras. The local state's "CameraThrow" 0x10dacc0 is a call on the HeroRangedTargetProcessor (cache +0x138), not a camera, and its "camera on /
  off" handlers answer the clip events AnimDodgeStart / AnimDodgeEnd / AnimLockHitReact.. (keys 0xba46220 / 0xba46230 / 0xba46240 / 0xba45db8): the port's names
  for them are wrong.
- What hosting it needs: `Camera2::CombatCameraMover` (vtable 0x5380020, 32 slots; with Camera2::CombatCamera 0x537e7d8 and CombatCameraFramingTarget 0x537ebc8)
  and its configs (configs/camera/camera_combat_context_blender.config, camera_combatstandard_stick.config, camera_combat_animatedsettings.config), the rule that
  switches the hero camera manager between it and the follow camera (cm +0x1a8 / +0x1ac) with the hero's combat state, and a take that dumps the mover's state per
  update beside nav_cam2. docs/re/swing-camera.md counts its frames as "not hosted". It is one camera for every fight, not a piece of the yank.

### Round fifteen: no camera in the yank itself (2026-10-22, claude-helicam; the user's "I can't fucking see anything in 19")
- [exe, IDA] StateUpdateCameraCallbackEvent (the key at .data 0xba5b4d0, qword 0x14ba5b4d0) is read in 30 places of 29 functions (re/ida.sh xrefs ba5b4d0), the states' camera
  registrations: HeroStateDeathLocal 0x11c54d0, ScaledAnimToLedgeLocal 0x121f490, the Melee*Local family (0x124a8c0, vtable slot 22 of MeleeBase / IntoCollision /
  Synced / IronWhiplash / SyncedToPerch / Unsynced), ParkourPivotLocal 0x12512c0, the web line fire's Local (0x128bb20, hosted), HeroStateWebYankCollectibleLocal 0x12ab5e0
  (a collectible's yank), the jump / fall family 0x12e7c20, the web zip 0x1394260, the launch states 0x13a9650, swim 0x1323c80, vault dismount 0x133de80, and sixteen more
  at 0x13cbc90 .. 0x14325b0 and two at 0x21ebe60 / 0x21ec7d0 whose classes were not named. **None lies in the yank family's code (0x1276ab0 .. 0x12a4f70: the manager, the processor, the Local, the base):
  HeroStateWebYankAndThrow has no camera callback of its own.** Its OnEnter's "camera / aim call" 0x1053810 on [cache+0x228] is a call on the ranged-target
  processor, not a camera. The WebWhip perk (skill_web_whip_pitch.config) has no camera field. So MSM2's camera in a throw is the follow camera (the player's) or the
  combat camera (docs/re/combat-camera.md: its target place takes a yanked bot, BotStateWebYank), whichever the manager has selected; for a vehicle MSM2 has no yank.
- The hosted camera for a far or high vehicle is therefore ours: gta/plugin/src/msm2host/grabcam.h, docs/log/claude-helicam.md.
