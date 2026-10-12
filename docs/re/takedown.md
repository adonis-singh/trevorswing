# Stealth takedowns: the actions, the path from the button to the move, the gates (recon, 2026-10-12)

MSM2 1.131.0.0, Peter. Static recon only: no game, no take. Parents: docs/re/finisher.md ("Stealth takedown (an hour's reading)" is
superseded by this file), docs/re/wam.md, docs/re/wam-targets.md, docs/re/wam-user.md, docs/re/melee-synced.md.
Tags: **[twam]** read in the install's WAM graph (data/gta/tuning/wam_peter.twam, react_hunter.twam, read with
gta/plugin/tools/wam_graph_dump.py), **[data]** read in the install's other data (configs, anim class tables), **[disasm]** read in the
decompilation / disassembly (RVAs), **[host]** read in this repo's port / host code, **[inferred]** not seen, reasoned.
**No take contains a takedown** (section "Takes"), so nothing here was seen running.

## 1. Which action nodes are takedowns [twam]

Peter's graph has 82 WAMAction nodes (indices 34..115). Those with the selector tag kStealth (mask bit 10; kTraversalStrike is bit 12):

| Node | ActionName | Tags | HeroStateType | Hero class (frames @30 fps) | Guest class (frames) | Reachable |
|---|---|---|---|---|---|---|
| 96 | StealthKill | kStealth | **none** | Stealth_Kill_v1 (89), v2 (132), v3 (136), v4 (129) | React_Stealth_Kill_v1 (89), v2 (112), v3 (136), v4 (129) | yes: ground / perch target, hero without tag SpiderMiles (= Peter), no collision feature |
| 105 | StealthKill (restricted space) | kStealth | none | Stealth_Kill_v2, v3, v4 | React_Stealth_Kill_v2..v4 | yes: same chain, CollisionFeature Wall / Railing / Ledge (comment in the node: "near wall/railing/ledge") |
| 98 | StealthKill (Miles set) | kStealth | none | Aggro_Stealth_Back_2 (141), _3 (88), _4 (86), Aggro_Stealth_InPlace_Back_1 (121) | React_Stealth_Back_2 (161), _3 (88), _4 (86), React_Stealth_InPlace_Back_1 (121) | only with hero tag SpiderMiles (index 19); Peter's character tag is SpiderPeter (20, kCharacterComboTag 0x14 in wam.cpp) |
| 86 | StealthKillFront | kStealth | none | Stealth_Kill_Front_Miles_v1 (151) | React_Stealth_Kill_Front_Miles_v1 (151) | IsBehindTarget False after IsTargetStealthable True: only when the hero is invisible (kInvisible skips the behind test, section 2) |
| 71 | StealthKillPerchToPerch | kStealth, kPerch | SyncedToPerch (0x30ae4bd3) | StealthStrike_WebPopUp (142) | React_StealthStrike_WebPopUp: **no hunter class** | **dead branch**: its entry IsTargetStealthable #312 has no input connection in the loaded graph |
| 91, 102 | TraversalStrikePerch | kTraversalStrike, kStealth, kTraversalStrikePerch, kPerch | SyncedToPerch | TraversalStrike_Perch (106) | React_TraversalStrike_Perch: **no hunter class** (RequireReactAnimExists is set on the variety) | via the web strike (below) |
| 94 | TraversalStrikeGround | kTraversalStrike, kStealth | Synced | TraversalStrike_Ground (45) | React_TraversalStrike_Ground (56) | web strike, target on the ground |
| 95 | TraversalStrikeAir | kTraversalStrike, kStealth | Air | TraversalStrike_Air (55) | React_TraversalStrike_Air (55) | web strike, target in the air or on a perch |
| 99, 43 | DoubleParryDefault | kChainedParryAttack | Synced | MultiKill_2RL_v2 (99, no entry), DoubleParry_v01 (43) | React_* | not a takedown (parry chain; 99 is unreachable) |

All kill: DamageProperties KillsTarget, DamageAmount 10 (the ground ones) / 100 (perch, traversal), DamageApplicationType Synced, FXProperties
VibrationLevel kImpact_Heavy (ground) / kImpact_Medium (perch), CameraProperties ForceAnimatedCamera + EnableCameraJointTracking +
DoPriorityTrackTarget (the camera is the hero class's camera clip: the install has aggro_stealthkill_back_{cartwheel,legkick,takedownthrow,
vanilla,sleeper,webface}_camera*.animclip and aggro_stealthkill_spinkick_camera*; which clip belongs to which v1..v4 is not read).
AnimProperties AnimFilterShortRangeMax / LongRangeMin 2.5 (ground), 5.5 / 20 (traversal strikes). ActionProperties IsInvolvedAttack: the hero
is immune to damage for the move [from the property's description in reflect.tsv].
The guest classes exist in react-hunter's baked tables (data/anim/graph/hunter_classes.tsv / hunter_clips.tsv), the hero classes in
peter_classes.tsv / peter_clips.tsv: **all nine ground classes and TraversalStrike_Ground / _Air are already baked on both sides** [data].

Other takedown-named hero classes exist in the anim tables but no graph node of the WAM graph names them (their users are HeroState classes
or scripts, not read): Ledge_Perch_StealthKill_01..03, Ledge_Perch_Low_StealthKill_01, LedgePerch_StealthKill_AgainstWall,
Stealth_Kill_LedgePerch_v1..v3 / _NoOverhang_v1 / _SwingGrab_v1, Ceiling_StealthTakedown_1/2/4, Stealth_Kill_Ceiling_v1 / _Vent(_v1),
WC_StealthTakedown_1/2/2_Low/3, Stealth_Kill_Wall_v1 / _Wall_Under(_v1), StealthStrike_Wall, Stealth_Kill_WebFace / _LegKick /
_TakedownThrow / _Vanilla / _Cocoon, Webline_DoubleTakedown_1(_low), Webzip_Takedown_*, Car_/Truck_/SUV_ Takedown (vehicle),
MultiKill_2FF_v1 / 2RL_v1 / 2RL_v2, WAM_MultiKill_2F_Kick_MJTest. The double takedown is the skill WebLineDoubleTakedown
(data/re/skilltree.txt: TwoTargetStealthPerchTakedownPerk, needs HeavyLifting and WallThrash) [data], a two-target case of the perch route (section 3).

## 2. The ground route: X (melee tap) to the move [twam + disasm]

The takedown is **not a button of its own and not a state of its own**. It is a WAM move on the melee tap, picked by the same graph machinery
as the finisher (docs/re/finisher.md "The path"), and it is the same case as the finisher for the state: no HeroStateType.

1. X / Square = kMelee, picker slot 1, buffered kind 1 (docs/re/finisher.md step 2). TM vf46 0x1108b50 -> attack query 0xfc7740 (callers list
   in docs/re/finisher.md; also 0x11225d0 / 0x1122670 for the web strike) -> graph [twam]:
   StartSelection #206 -> HeroMacroAttackType #230 [Default] -> ButtonType #304 [MeleeTap] -> HeroLocationType #229 [Ground = user flag
   kOnGround, not NearGround / Air / Wall / Perch] -> TargetLocationType #29 [Ground or Perch target] -> OrSignal #199 ->
   **IsTargetStealthable #311** [True] -> TargetState #10 [NoneMatch kProneOnGround] -> CompareFloats #314 (TargetDistanceXZ #309 **<
   FloatOut #366 = 3.1 m**) [LessThan; EqualTo / GreaterThan fall through to the combo chain] -> **IsBehindTarget #118** [True ->
   HasComboTag #329 (Self against ComboTagOut SpiderMiles): NoneMatch -> CollisionFeature #0 [None -> StealthKill #96; Wall / Railing / Ledge ->
   OrSignal #175 -> StealthKill #105] ; AnyMatch -> StealthKill #98 (Miles)] [False -> StealthKillFront #86].
   Everything but IsTargetStealthable's False output and the not-prone / distance fall-throughs ends in the ground combo chain (ComboGround1 ..).
   So with a stealthable, standing target within 3.1 m XZ **only a stealth action is a candidate**; otherwise the combo.
2. **IsTargetStealthable 0xfd8450** [disasm; already ported: port/wam/nodes.cpp IsTargetStealthable]. ctx = [[0x2bbed00()]+0xa8]. True (slot
   +0x28) when: not hero-invisible (ctx+0x54 & 0x2000 clear; with it the behind test is skipped: ported as NotPorted), hero character kind
   (0x1069280([cache+0x78])) not 4 (kind 4 has its own test, NotPorted), the facing angle ctx+0xb4 is behind: `180 - HeroMeleeConfig+0x70c <= a`
   or `a <= lim - 180` (BehindTargetHalfAngle +0x70c is **95.0** in data/gta/tuning/hero_meleeconfig.bin [data], so the test is |angle| >= 85 degrees), **ctx+0xbc bit 21 (kAwareOfHero) clear**, and
   **ctx+0xc0 bit 0** set. ctx+0xc0 bit 0 is built by 0xfc97e0: the target has a HitReactGame (0xadf08f0) and its +0x310 object's byte +0x95 is
   set (0x69a2d0). The host already answers it true for peds (wam.cpp `HitReact`).
   Sign convention of ctx+0xb4 (which side is behind) is the port's; it is oracle-checked there, not re-derived here.
3. **Where "unaware" comes from: WAMTarget::update 0xfde4b0** (every WAMTarget every frame) is the only writer found of bit 21 [disasm]:
   - global .data 0xc1e5a60 (the CombatTracker mode, ported_Mode): **1** -> aware (all enemies; scripted combat), **3** -> not aware (stealth
     sections: forced unaware), otherwise:
   - when WAMTarget+0x60 resolves to a component (the awareness component of the actor, probably AwarenessTargetability, inferred): aware =
     `component+0x150 & (1 << hero index)` (0xa47830; the hero index is read from the hero component +0xe8): a per-player mask of "noticed
     this player"; when it does not exist: the Bot component (handle +0x4c) is asked through vf+0x50 for a state byte (key global 0x1499c92c0);
     **3 or 4 = aware** (inferred to be the bot awareness levels alerted / combat).
   Which AI event sets the mask or the byte (a bot noticing the hero, hit, alarmed by a neighbour) is **unknown** (needs cross-references).
   MSM2's hunters in dev/finisher-4 are 0x43000 (unaware) until they notice, then 0x243000 [docs/re/wam-targets.md].
4. The graph runs inside the query; then the generic route: 0xfbdc20 builds the move (variety pick 0xfdb4d0: the AnimVariety exclusions
   RequiredSpace -1 with RequiredSpaceChecksGround, v3 ExcludeUnevenGround), TM vf45 0x1108c30 starts the state. In vf45 [disasm]:
   `if (!(move+0x1b8 & 2) && (move+0xd0 & 0x400 /*kStealth*/) && TM+0x7c4 bit 22 /*ability lock 54 kStealthAttack*/) return false` -
   Peter's MoveAbilities.StealthAttack is true and kStealthAttack is in his CombatActions [data], so only a script lock closes it. Then
   `type = [[[move+0x90]+0x258]+0] vf+8` **unguarded**, and the switch (ported: port/state/melee_transition.cpp) sends every hash that is not
   a special state (ThrowHeldBot, GroundPound, SyncedToPerch, VaultIntro, SymbioteStrike, WebLineFire, Jump, TweakSync, Air, IronWhiplash,
   IntoCollision, WebStrikeIntro, GroundPoundLand, Pivot, Unsynced) to **HeroStateMeleeSynced** (RequestSynced), the state the host runs.
5. **The HeroStateType puzzle** (same as the finisher's): def+0x258 is null in the asset for 96, 98, 105 and 86 (and the finishers, BackAttack,
   ParryAttack, WebYankAttack, BlockBreaker) [twam; the constructor 0x2881ad0 of WAMActionNodeDef stores 0 at +0x258 / +0x260, and
   SetDefaults vf 0x288a490 does not touch them: disasm], yet vf45 reads it unguarded and dev/finisher-4 shows MSM2 entering
   HeroStateMeleeSynced for FinisherGround. So either something installs an object after the load, or the real route does not pass
   vf45. **Not known.** The host's finisher stand-in is a Synced object with the class defaults (AnchorPosType 1, AnchorRotType 2,
   SnapOnImpactFrames 1: wam.cpp, found from dev/finisher-feel-4's cc_solve images). For the stealth moves nothing says the same
   anchor settings hold: the take must show them (section 6).
6. The melee manager's StartMove 0x10b87a0 [disasm + host: port/melee/manager.cpp already ported]: for a kStealth move it posts the
   CombatAction event (action 0x12 kStealthAttack, stealthType 1, isDuplicate for the second target) and calls
   **0x10f87d0 (takedown begin) on [cache+0x1a0]** with the target list and the variety's class (+0x14); at the end 0x10f83c0.
   Begin: sets +0x15a0 bit 0, a random word (+0x1588), the hero ability lock [cache+0x60] vf+0x50(1, 3, 0), the hero's invulnerable
   byte ([cache+0x160]+0x94 = 1), the spider-assault manager's +0xd8 bit 0, the user flag **kStealthTakedown 0x40000**, per target two events
   (0xeba99188 with the target handle and a victim-side byte, 0x4d3b426b), the target's component 0xae7ecb0 reset (0xa49560 false), a StealthMarker
   component (0xae986a0) on the victim when the event flag asks; end undoes it and posts 0x1cbdecf8 / 0xd4a37b61. The reflected events
   StealthTakedownStartedVictimSideEvent / FinishedVictimSideEvent / HeroStealthTakedownEvent are its names [data]. The host's hooks
   `StealthTakedownStart` / `End` are no-ops (wam.cpp 1047, 1123) [host].
7. The guest side [host + twam]: the hunter's react graph (react_hunter.twam) has two BotReactStealthKill nodes, #56 ("kPerch kStealth": a
   CheckActionSwitch entry for WAM attacks that have both tags) and #57 ("StealthKill (Non-Melee)", a special react); the ground
   StealthKill (tag kStealth only) matches **none of the CheckActionSwitch entries**, so its guest reaction is the generic synced one
   (BotReactSynced via the move's ReactAnimName) - the same path as the finishers' Kill_vN / React_Kill_vN, which the host has. Nothing was
   traced in the bot graph beyond that [inferred].

## 3. The other routes

- **HTM slots (perch / wall / ceiling / vent), a hero-state request, not a WAM move** [disasm, htm_slots.tsv]: slot 152 TM+0x4c0 0x1121d50
  (HeroStateStealthKillPerchPullUp, ClassInfo 0xb23d7e0, from BeamIdle, BeamMove, PerchEnter, DynamicSplineMove), 153 +0x4c8 0x1121ef0
  (WallPullToSurface 0xb23dde0 / WallFromBelow 0xb23dae0 / CeilingVentPullUp 0xb23d4e0, from the WallCrawl locals), 154 +0x4d0 0x11221d0
  (WallPullToSurface), 155 +0x4d8 0x11222d0 (HeroStateStealthCeilingTakeDown 0xb23d1e0, from HeroStateCeilingHangLocal). Common gate:
  TM+0x7c4 bit 22 clear (lock 54), the **picker has a kind-1 (X) press buffered** (0xfc9430(picker, 1): `[picker+0x320] && [picker+0x314] == 1`; the
  slots take a flag to skip it), and the stealth POI manager's finder **0x10f79f0([cache+0x1a0], 1)** returns a record (+0x08 target count,
  +0x10 type 2 / 4 / 8 / 0x10 / 0x20 / 0x40) that its resolver 0x10f7700 maps to the hero's StealthAttack config entry (reflected
  StealthAttackAnimData / StealthAttackPerchOnOverhangAnimData / StealthAttackCeilingAnimData: BotType, AllowWebline, ReqVertClearance,
  HeroAnimName, BotAnimName, BotAnimSettleName / BotAnimThrownName, HeroTravelsToBot). The manager keeps one slot per type and "mode"
  (+0x68, 0..5; the hero's stealth mode [cache+0x120]+0x68) and is fed by something that scans enemies (not found). The enemy side is
  BotStateStealthKillPerchPullUp (0xae3d3a0, ~4.3 kB of vtable code), BehaviorStealthKill (0xad89230), StealthAttackTarget (0xad99370,
  a marker component on takedown-able enemies), BotStateRequestTakedownYank (0xad93320, the web-line takedown yank).
  Sizes of the hero side (all unique vtable functions, shared base code counted): PerchPullUp 2.4 kB + Local 0.7, WallFromBelow 1.8 + 1.8,
  WallPullToSurface 1.9 + 2.5, CeilingVentPullUp 3.5 + 1.8, CeilingTakeDown 3.1 + 0.7, VehicleTakedown 2.4 + 3.0.
  Two-target records (+0x08 == 2) are the WebLineDoubleTakedown skill's case.
- **Web-strike takedown (Y toward an unaware target)** [docs/log/claude-gadgets.md + disasm + twam]: Y = kWebStrike -> TM+0x260 0x110c8a0 ->
  HeroStateWebLineFire -> (line arrived) TM+0x4f0 0x1122670 (picker query kind 1, type 2, flag 0x20) -> HeroStateTraversalStrikeFlight ->
  TM+0x4f8 -> HeroStateMeleeSynced with the **TraversalStrike*** move (macro attack type TraversalStrike, tag kStealth; the melee
  manager also posts HeroStealthTakedownEvent and HeroTraversalStrikeTakedownEvent for it). The ranged-target pick type 2
  (kTraversalStrike) and 6 (kRequestTakedown) are docs/re/ranged-target.md's; WAMTarget flag 23 kTraversalStrikeVulnerable (0x800000)
  presumably marks eligible targets (writer unknown). The host has the air web strike (HostWebStrike, TraversalStrikeIds {0,0}); its
  strike tracker (0x10f9020 on [cache+0x1a0]) and TimedTraversalStrikeTarget are stubbed. Which condition makes MSM2 take the
  TraversalStrike action instead of WebStrikeIntro (an unaware target?) is **unknown**; "Web-strike Takedown" in shots is that prompt.
- **Vehicle takedown**: slot 237 TM+0x768 0x1130fa0 HeroStateVehicleTakedown (docs/re/finisher.md); GTA vehicles are the user's "spin / wreck vehicles"
  item, not this one.

## 4. What the host has to stand on [host]

- HostWam: the graph, the picker, IsTargetStealthable / IsBehindTarget / TargetState / CompareFloats / HasComboTag / CollisionFeature / ComboTagOut
  are ported with oracles (port/wam/nodes.cpp; FindPerch is the only unported node near, and it is on the dead branch; the invisible and kind-4
  cases throw). `Location()` answers 0 = CollisionFeature "None" for every ped (the collision finder is not ported), so the restricted-space
  node #105 is never chosen; Peter's tag set has SpiderPeter, so #96 is the one. PedTargetFlags gives every ped kAwareOfHero (0x200000)
  always (wam.cpp, by the user's decision "every ped is an enemy"), which is what closes the takedown today.
- HostMeleeSynced + MeleeManager over HostSyncedAnim + HostEnemies synced guests (syncBegin by the variety's ReactAnimName class): the finisher
  proves the whole path (hero clip, guest clip, anchor, kill, anim camera, slow motion, rumble not). The melee manager's stealth branch
  (CombatAction, StealthTakedownStart / End calls) is ported; the host's two callbacks are empty.
- Finisher press path / HostFinisher: not needed (no bars, no tracker); the takedown has no ActiveFinisher cost.
- GTA state for "unaware" (**a labelled design choice for the lead**; GTA peds have no MSM2 awareness): `GtaWorld::enemies` already computes
  `fighting` (IS_PED_IN_COMBAT on the player, struck and not fleeing, police while wanted) and WorldPed has `visible` (clear line chest to
  chest). Candidate rule: **aware = fighting || fleeing || (visible && within ~12 m && the ped faces the hero within +-70 degrees) || hit
  within the last N seconds**; unaware otherwise. This answers the user's "attack anyone" (the ped is still a target and an enemy) and keeps
  MSM2's behaviour: from behind within 3.1 m a tap becomes the stealth kill, from the front it stays the combo. Rule ours, not MSM2's; MSM2's
  own signal is the bot's awareness byte (3 / 4) or the awareness component's per-player mask.

## 5. What is missing, in build order (sizes: S under a day, M a day or two, L several days)

1. **Take** (section 6) - the anchor settings, the type object, the camera clip, the guest's events. Blocks 3 and 6. (lead, one session)
2. **Awareness stand-in** (host, S): PedTargetFlags drops kAwareOfHero for unaware peds by the rule above; test = enemy_host with a ped in
   front of / behind the hero. Low risk; changes X near non-fighting peds from combo to stealth kill from behind.
3. **HeroStateType stand-in for nodes 96, 98, 105, 86** (host, S): the finisher's loop in wam.cpp extended; anchor kind / mode from the take
   (class default 1 / 2 is a GUESS until seen). Then the existing path plays Stealth_Kill_v1..v4 with React_Stealth_Kill_v1..v4 (**S-M** to
   look right: guest clips v2 112 frames against 136 on the hero side, guest height queries, anim camera clip choice).
4. **Takedown begin / end** (port with oracle, M): 0x10f87d0 / 0x10f83c0 (flags, invulnerability, victim events, user flag 0x40000). The
   host side effects (freeze the ped's GTA tasks, mark it as being killed) are S wiring.
5. **Camera / feel** (S-M): ForceAnimatedCamera with the stealth camera clips through the finisher's anim camera mover; vibration kImpact_Heavy;
   sounds from the clip events. Needs the take's camera hooks.
6. **Web-strike takedown** (M): TraversalStrikeGround / Air are Synced / Air types (hosted states); needs the answer to what selects them (IDA
   question 2) and the strike tracker 0x10f9020 / TimedTraversalStrikeTarget (unhosted); perch variant needs SyncedToPerch (unhosted).
7. **Perch / wall / ceiling / vent pull-ups** (L, 5 states + the POI manager 0x10f79f0 / 0x10f7700 + the finder that feeds it + the bot
   side BotStateStealthKillPerchPullUp): needs MSM2 perches / ledges as the target position; GTA has none of MSM2's WAMCollisionFinder or perch
   volumes, so the target would be a ped standing on a ledge we detect ourselves (ours). Defer until 1-6 are accepted.
8. Front kill with invisibility (the suit power is out of scope), double takedown (a skill, not unlocked), Miles sets: not Phase 1.

## 6. Takes

**None contains a takedown.** Searched: all hook definitions of data/recordings/dev and testset (the HTM slot 152 hook exists in the 16 peter_*_ref
sessions, no enemies, never fired as a takedown; no session hooks 0x10f87d0, 0x10f83c0, 0x10f79f0, 0xfd8450 or slots 153-158); dev/enemyreact-8's
fight.log has a line "perch takedown frame 2912", a step name that the current harness/fight.py no longer has, before the first melee hook
(state_enter starts at 3495, TM vf45 at 4126): not usable. harness/fight.py has no stealth step; finisher-3/4 hunters were aware by the time Peter
reached them.

**The take to record** (lead; one MSM2 session, dev/takedown-1, peter_motorpool, the Motorpool hunters spawn unaware: 0x43000):
- Specs: picks.spec + finisher_gates.spec + state.spec + syncanim_host.spec + enemyreact's re_/ru_ react hooks + **re/specs/takedown/stealth_gates.spec**
  (written in this round, never loaded: td_tm168 + td_move/td_def/td_hst answer the HeroStateType puzzle; td_wt the aware bit and the global
  mode; td_begin/td_end the component; td_poi_*/td_htm* the POI route).
- fight.py plan (new steps to add, then): `sneak` = approach the nearest WAMTarget **with flags lacking 0x200000** until within 2.5 m, walk
  to the hunter's back (angle behind: hero opposite to his facing, |angle| >= 100), tap X once; `sneak@wall` = the same with a wall / railing within
  1 m of him (restricted space #105); `sneak@front` is not reachable without invisibility. Plan: `sneak*4` (four takedowns on four hunters, the
  variety pick is random: v1..v4 need several), `wait:3`, `sneak@wall*2`, then `perchx` = from a ledge perch above an unaware hunter, X
  (slot 152; needs the perch target found by hand: the roof hunter at (-700.1, 10.5, -2386.8) of docs/re/wam-targets.md is on a low roof), then
  `y` (web strike) at an unaware hunter in view for the TraversalStrike branch. Video on.
- Anything that can alert them (running, fighting first, jumping from a perch within their sight) ends the opportunity: approach along the
  walls, no combat before the first takedown.

## 7. Open questions for the IDA database (cross-references the disassembly-only tools cannot give)

1. Who calls **0x10f87d0** besides the melee manager and the five states (and who sets +0x68 mode and feeds the POI slots at +0x142c..+0x154c): the writers
   of the stealth POI manager's entries (what scans enemies; the classes StealthAttackTarget 0xad99370, StealthMarker, StealthCoverChecker 0xb21b2d0).
2. Who sets **macro attack type TraversalStrike** (query +0x18) and who passes the strike flag 0x20 / kind 1 type 2 at 0x1122670: what makes the web
   strike a takedown, and which targets get WAMTarget flag 0x800000 (kTraversalStrikeVulnerable).
3. Writers of the awareness byte that 0xfde4b0 reads (vf+0x50 of the Bot component with key 0x1499c92c0; component at WAMTarget+0x60 and its mask at
   +0x150): who posts "noticed the hero" (BotAwareness / Behavior* classes), and what clears it.
4. Who creates the HeroStateType object for the loaded WAMActionNodeDef (post-load fixup?), or whether 0x1108e52 is reached with null: every reference to
   +0x258 of a WAMActionNodeDef, and the loader's handling of an absent polymorphic member (0x30a3510).
5. Callers of 0x10ae140 and 0x1410aef10 (the invisible hero test) and of 0x1069280 (character kind 4: which character).
6. Posters of the events 0xeba99188 / 0x4d3b426b / 0x1cbdecf8 / 0xd4a37b61 (victim-side takedown events) and their listeners (the bot's AI reaction to
   being taken down; BehaviorStealthKill 0xad89230).
7. The caller list of 0xfc9430 (buffered-kind test) beyond the four HTM slots, and of 0x104eaa0 (the prompt update that calls the finder and the
   query): the "Web-strike Takedown" / "Takedown" prompt logic.
