# WAM user side: HeroWAMUser and the user inputs of the WAM context (static + dev/wamuser-1, dev/wamuser-2, 10-06)

Owner: claude-wam-user. Port: port/wamuser/user.cpp, header port/include/msm2/wam_user.h (interface WamUserHost).
Tests: tests/wamuser (wamuser_oracle, wamuser_replay). Scratch: data/scratch/claude-wam-user (specs in take/).
Parent notes: docs/re/wam.md (picker, graph VM, handlers).

## Objects

| Object | Where | Notes |
|---|---|---|
| `WAM::HeroWAMUser` (ClassInfo 0xb216130, 0x190 bytes, vtable 0x541f698) | [cache+0x1f0] | ctor 0xfb8380 (flags = kNone, registers 7 message handlers), OnActivate vf7 0xfb8700, update hooks ClassInfo +0x18 0xfb8b10 -> 0xfbc640 and +0x10 0xfb8b80 -> 0xfbc870 (each with dt * +0x18) |
| `WAM::WAMComboTagTracker` (0xb216920) | [cache+0x200] | created by the user ctor; tags +0x48 (128 bits), blocked +0x58, times +0x60 + 8 tag |
| `Hero::HeroSpiderAssaultManager` | [cache+0x188] | focus bars: fill/max pairs +0xe8, count +0x108 (+0x10c with +0xd9 bit 5), used +0x114, reserved +0xa0, combo count +0x118 |
| `CombatTracker` | [cache+0x148] | +0x48 combat state: 1 out of combat (dev/wamuser-1), 2 / 3 in combat |
| MoverStandard | [cache+0xf8] | +0x6e0 height above ground, +0x6dc contact time, GetVelocity vf16 0x350f0e0 |

## WAMUserStateFlags (+0xec, enum 0x9acdd30)

kNone 1, kOnGround 2, kInAir 4, kNearGround 8, kTimedDodge 0x10, kRushToMelee 0x20, kSprinting 0x40, kSpiderAssault 0x80,
kEasyAirYank 0x100, kBeam 0x200, kPerch 0x400, kParkour 0x800, kWall 0x1000, kInvisible 0x2000, kBeingDodged 0x4000,
kRageMode 0x8000, kHoldingEnemy 0x10000, kIsVenom 0x20000, kStealthTakedown 0x40000, kInvulnerable 0x80000,
kOnStairs 0x100000, kWebYankAndThrow 0x200000. Every write clears kNone and sets it when nothing else is left
(set 0xfb8c80, clear 0xfbb010, test 0xfb94e0; by actor 0xfb8ca0 / 0xfbb030 / 0xfb94f0).

WAMHeroLocationType 0xfd80f0 reads [ctx+0x10]+0xec: kWall -> output +0x34, kBeam|kPerch -> +0x38, kOnGround -> +0x28,
kInAir -> +0x30, kNearGround -> +0x2c, none -> no signal. ctx +0x54 is a copy (WAMHeroMacroAttackType reads ctx +0x34,
the query's +0x18, not this).

Writers (hardware watch on +0xec in dev/wamuser-1, plus every call of the set / clear leaves in the exe):

| Bits | Producer | State |
|---|---|---|
| kOnGround, kInAir, kNearGround | 0xfbc870 location pass, every frame | mover +0x6e0 h, +0x6dc contact, GetVelocity(1).y vy (below) |
| kSprinting | 0xfbc870 | HeroTraversalTracker +0x770 bit 1 sets it; else it stays only while h <= 0 and the flat speed of mover move +0x2bc / dt +0x450 off up +0x2ec is >= 8 m/s |
| kInvulnerable | 0xfbc870 | HeroHealth (0xb1e53f0): +0x48 interface vf0 or 0xee6050 > 0 |
| kParkour | 0xfbadc0 (parkour states) on; 0xfbad50 on leaving (ParkourPersistDuration WAMUserConfig +0x68 to +0x118, else off); 0xfbc870 counts +0x118 down and clears it |
| kBeingDodged | enemy attack states 0x728d70 / 0x7dfea0 / 0x813b80 / 0x826bd0 set it; 0xfbc640 clears it every frame |
| kPerch, kBeam, kWall | HeroMacroState vf10 0xf1b350 / clear 0xf1b620 when macro bits 19 / 20 / 17 change (newly set: 0x347fff0 returns bits & ~prior; cleared: 0x3480010 returns bits & prior) |
| kTimedDodge | HeroDodgeManager_Start 0x1088d40 (clears, sets on a timed dodge), 0x108dde0, 0x1083d30, 0x1086073 clear |
| kRushToMelee | 0x10adbc0, melee states 0x126e530 / 0x128f2f0 set; 0x10b0080, 0x126eb50 / 0x128fa30 clear |
| kSpiderAssault | message handlers 0xfba2e0 / 0xfba300 |
| kRageMode | 0x10d0f60 set, 0x10cf9f0 / 0x10d0ab0 clear |
| kHoldingEnemy | 0xf18880 set, 0xf183a0 / 0xf18ab0 clear |
| kStealthTakedown | 0x10f87d0 set, 0x10f83c0 clear |
| kWebYankAndThrow | 0x1298330 set, 0x12987a0 clear |
| kOnStairs | 0x1095330 (cache+0x2f8 stairs check) via 0xfb8c80 / 0xfbb010 every frame, 0x10966c0 inline |
| kIsVenom | 0xfbaf00 when the character combo tag is 0x15 |

### Location pass 0xfbc870 (ported: LocationUpdate)

    h = mover +0x6e0; contact = mover +0x6dc; vy = GetVelocity(mover, 1).y
    ratio = 0, lim = 0.5; if !(vy >= -1e-4) && h > 1e-4: ratio = |h / vy|, lim = 1.5
    kNearGround = !(vy > 0.5) && h > 1e-4 && !(h > 1.5)
    if no kWall / kBeam / kPerch and (h > lim or (h > 0.5 and ratio > 0.3)): kInAir, +0x104 = h
    else: kInAir off, +0x104 = 0
    kOnGround = no kWall / kBeam / kPerch and contact >= 0 (also after kInAir)
    h > 0: +0x120 counts down (at 0: +0x11c = 0); else +0x11c = 0. +0x118 counts down; at 0 kParkour off.
    kSprinting, kInvulnerable as in the table.

Comparisons are the original's (NaN fails every ordered test; the countdowns subtract when dt < 0 or NaN).

### Pre pass 0xfbc640 (ported: PreUpdate)

+0x100 counts down (at 0: +0xf0 = 1); +0x60 = WAM volume id at the actor (0xfda370(0x99c9ba0, pos) entry +0x1c, 0
outside); +0xe0 = Norm(BlendDir 0x3113950(+0xe0, Norm(actor forward / scale), -6, dt)); kBeingDodged off; +0xdc = 0;
+0x130 = 0 when it is not 0, +0x16c bit 6 is clear and CombatTracker +0x48 == 1.

## Combo count and depth

- Mode global 0x1499c9b50 (1 in the image and in dev/wamuser-2): 0xfb9c00 ComboCount = mode 0 +0x130, mode 1
  SpiderAssault +0x118, else 0xff. ctx +0x50 = max(+0x138, ComboCount).
- 0xfba480 InCombo, 0xfb9cf0 cap (mode 0: 0x106d3f0([cache+0x160]) +0x3c or 1, +1 with ExtraFinisherStoragePerk;
  mode 1 the bar count), 0xfb8c40 add (mode 0 only).
- Move start 0xfba4f0(user, move handle), from MeleeManager 0x10b87a0 (ported: MoveStarted): +0x16c |= 0xc, the
  move's first min(+0x68, 2) targets (+0x60) to +0x158 / +0x160; once, 0xf10c30([cache+0x150]) (+0x16c bit 5); per
  target with an actor: level = max WAMFinisherStateTracker 0xfc4500, message 0xa8b23d43 to the target (byte
  0xfb9c30(move)+0x5c) and 0x259ccc86 to the hero (the target); level 0 with move +0xd0 bit 18 unless +0xac == 6,
  spent = move +0xd0 bit 32 ? 0 : level. Unless +0x16c bit 6: with a depth, spent <= 1 and the first target not
  +0x134, depth - 1 (at 0 the combo effect 0xa96b90(actor, 4) ends, +0x16c bit 4); else depth 0 (effect ends), 1 with
  ChainFinisherPerk (0xb6b01e0), and the finisher storage pays `spent` (mode 0: +0x130 -= spent, capped; mode 1:
  0x10f1ed0(SpiderAssault, spent * -100, 10, "Used Finisher")). +0x134 = the first target; 0x338b410(actor, 0xab, 0).
- User update 0xfbade0 (from 0xf07e30, dt = 0x28a5370(actor); ported: Update): with a depth and +0x13c > 0 (and not
  +0x16c bit 2 with CombatCameraManager 0x103a550(cam, 0)), +0x13c counts down by dt / (global f32 0x9f97430 * +0x18)
  when that product is > 0; at 0 depth 0, +0x13c = -1, effect end. Then the lock-on update 0xfbbe70.
- Lock-on update 0xfbbe70 (ported: LockUpdate): blocked when HeroAbilityLock [cache+0x60] holds lock 0x38 or 3
  (0xfba430) or not InCombo; gated by +0x16c bit 3, [cache+0x128] 0x1049190(3 / 10) and +0x168 <= TM +0xb60. Query
  0xfc7740([cache+0x208], q, 0, 0, 0, 0x2c4, 0) on q from 0xfc5590: on success +0x164 = q +0x84 and the first
  min(q +0x14, 2, then 1) targets less the finisher-locked ones (0xfc4cc0) are kept; markers +0x170 (target, effect,
  effect2; count +0x188 = 2) not kept are stopped (0xdf7820), new ones spawned (0xdf59d0(actor, 0xc, (0, WAMTarget
  0xfdd7f0 or 2, 0))); with global 0x99c9b74 a marker's second effect stops unless the lock move's +0x194 /
  [+0x90]+0x2c4 byte is set. +0x140 / +0x148 = q +0xc.. / min(q +0x14, 2) (whatever the query left, also on failure),
  +0x14c / +0x154 the kept list, +0x16c bit 1 = locked with messages 0xf1d2f487 / 0x2f70cc77 on the change and the
  HUD 0x17f7f60 / 0x17f98f0. The target picker 0xfc8320 reads +0x140 / +0x148 / +0x164.
- In the recorded sessions (no enemy) the depth, the counts and the lock stay 0; 0xfba4f0 runs on each attack start.

## Combo tags (ctx +0x28, WAMHasComboTag 0xfd7dd0)

ctx +0x28 = 0xfc33d0([cache+0x200]) = +0x48 | +0x50, ORed with the current move's +0xc8 when 0xfc9d90 (picker side).
The node tests bit `tag` of ctx +0x28 + 8 (tag >> 6) for the hero, ctx +0x90 for the target. Peter's tracker holds bit
20 = his CharacterComboTag 0x14 (WAMUserConfig +0x74), added by 0xfbaf00 at activation (0xfc2f60 add: tags -1 / 0
ignored, blocked bits +0x58 skip the set; 0xfc36d0 remove).

## Other user inputs of the context and the user nodes

| ctx / node | Producer | Host |
|---|---|---|
| +0x18 config | 0x10b7370([cache+0x178]) = [[[x+0x48]+0x80]+0x48]+0x558 (melee manager config; WAMStickInput reads +0x708) | the host's melee config object |
| +0x4c | 0x10f2b60([cache+0x188]) FocusAvailable: max(sum of the first count - used bar fills - reserved, 0). 16.22 in dev/wamuser-1/2 (Peter's save) | WamUserHost::Assault() |
| +0x58 | mover +0x6e0 (GroundState vf26 0x350ff60, docs/re/mover.md; ported port/mover/standard.cpp) | the host's mover byte image (ported.cpp reads mover_ + 0x6e0) |
| +0x6c bits 0 / 1 | CombatTracker +0x48 == 3 / == 2 | WamUserHost::CombatState() |
| WAMAttackDescentHeight 0xfd6e10 | HeroWAMUser +0x104 (the location pass) | ported |
| WAMHeroHasUpgrade 0xfd8050 | def +0x94 asset id (bit 63 set = valid); 0xf06f50(0x99c9160) -> +0x108 -> [+0xc8] -> 0x14b4290 (GameEquipInventory at +0x2118) vf47 0x34c01a0(id, 1) = count >= 1 | WamUserHost::HasItem(id). Peter's graph: kSkillPassiveGroundStrike, kSkillAirSwap, kSkillWallThrash (2 nodes), kSkillSwingKickCombo. The peter_tower save owns all four (its inventory in slot1-autosave.save section 0x65f6fa6e lists each ItemConfigHash with ItemCount 1; data/scratch/claude-wam-user/save4.py): kPeterTowerSkills. Not reached without an enemy (dev/wamuser-2 hooked 0x34c01a0: no call) |
| WAMParryPowerSetType 0xfd8870 | [cache+0x168] null -> +0x38; else 0x10872c0 -> 0..3 (+0x28..+0x34), other values +0x38 | ported ParryPowerSetType over the host's character / game mode answers |
| WAMStickInput 0xfd88f0 | ctx +0x68 magnitude (0 -> +0x28); dir ctx +0x5c..+0x64 . ctx +0xa0..+0xa8 >= cos(config +0x708 deg) -> +0x2c. ctx +0x5c..+0x68 = the src of 0xfc9460 +4..+0x10 = picker +0x7c..+0x84 and the stick magnitude (0xfc7b30 at 0xfc7c61; written by the picker update 0xfcb280 from HeroButtonCache) | picker port (claude-wam) |
| WAMCollisionFeature 0xfd78e0 | ctx +0x98 = target part 0xfc97e0: the target's HeroWAMTargetPicker entry +0xa0 (0xfbe970), 4 without an entry; no target: 0 (0xfcc590), or with picker +0xf0 bit 5 the hero's own entry | target picker (claude-wam-targets) |
| WAMDoesDriverExist 0xfd7ab0 | 0x3258070(actor, driver id, 1) on Self | hero states |
| WAMFindPerch 0xfd7b90 | perch search on Self (SearchRadius 3, SearchHeightUp 0.5), result to out +0x268 | not ported |

## The GTA host: WamUserHost

The host owns one `HeroWAMUser` (0x190 bytes, ctor values: flags kNone, +0x13c -1, +0x188 2) and one
`ComboTagTracker` (0x130), runs `ApplyConfig` once with Peter's WAMUserConfig (CharacterComboTag 0x14), then per frame
`PreUpdate` and `LocationUpdate` (dt * +0x18) after the mover's move, `Update` (actor dt), `MoveStarted` on each WAM
move start, the macro bridge (`MacroSet` / `MacroCleared` with the bits newly set / cleared in its macro word) and the
other setters where the hosted hero states call them. Answers, with the dev/wamuser-2 values (no enemy):

| Method | MSM2 value | Host source |
|---|---|---|
| MoverHeight / ContactTime / Dt / Move / Up | MoverStandard +0x6e0 / +0x6dc / +0x450 / +0x2bc / +0x2ec | the host's ported mover (`moverFull()` in msm2host/ported.cpp: heightAbove, contactTime) |
| MoverVelocity | GetVelocity 0x350f0e0(mover, 1) | `moverVel(true)` in ported.cpp |
| TrackerSprint | HeroTraversalTracker +0x770 bit 1 (0) | the host tracker image (camera_world reads +0x770) |
| HasHealth / HealthVf0 / HealthEe6050 | HeroHealth present, vf0 false, 0xee6050 = 0 every frame | not hosted: Peter has HeroHealth; these values until a hit system exists |
| HasTransform / TransformForward / TransformScale | [actor] +0x20 / +0x78 (scale 1) | the hosted hero matrix (forward row) |
| WamVolume | 0xfda370 volume id (0) | no WAM volume in the GTA world: 0 |
| CombatState | CombatTracker +0x48 (1) | not hosted (no combat tracker): 1 out of combat; 2 / 3 in a fight (next section) |
| ComboMode | global 0x99c9b50 (1, the image's value) | constant 1 |
| Assault | HeroSpiderAssaultManager (bars 16.22 / 100, 0 / 100, 0 / 100, count 3, used 0) | not hosted: the save's bars |
| HasItem | GameEquipInventory | kPeterTowerSkills (all four owned) |
| AbilityLocked | HeroAbilityLock vf14 0x33cf2b0 | the hosted ability lock (port/include/msm2/ability_lock.h) |
| FinisherStorageBase / HasExtraFinisherStoragePerk / HasChainFinisherPerk | 0x106d3f0, perk components | perk set (msm2host/perks.h) |
| Target* / Post* / SpawnMarker / StopEffect / HudLock / ComboEffect / SpendFocus / ActorEvent / FirstAttackHook | target components, messages, effects | the target side (claude-wam-targets) and the host's message / effect layer; the finisher side (TargetFinisherLevel / Locked, SpendFocus = AddFocus, PostFinisherHit*, LockQuery) is HostFinisher / HostWam (docs/re/finisher.md round two), the messages and markers are no-ops |
| LockQuery | 0xfc7740(picker, q, .., 0x2c4) | the picker port (claude-wam) |
| CharacterType / CharacterFlags15d / GameMode / SuitPowerBit / CharacterCheck10688b0 | ParryPowerSetType inputs | recorded: see the next section (result 1) |

## Tests (10-06)

- `wamuser_oracle` (tests/wamuser/user_oracle.cpp): 0xfb8c80, 0xfbb010, 0xfb94e0, 0xfba2e0, 0xfba300, 0xfbadc0,
  0xfbad50, 0xfbaf00, 0xf1b350 / 0xf1b620 (with 0x347fff0 / 0x3480010), 0xfbc640, 0xfbc870, 0xfb9c00, 0xfba480,
  0xfb9cf0, 0xfb8c40, 0xfc2f60, 0xfc36d0, 0xfc33d0, 0x10f2b60, 0x10872c0 on 200000 random states: 5159811 checks,
  0 mismatches.
- `wamuser_combo_oracle` (combo_oracle.cpp): 0xfba4f0, 0xfbade0 (with 0xfbbe70), 0xfbbe70, 0xfba430, side effects
  logged in order: 1319898 checks, 0 mismatches.
- Mutants (data/scratch/claude-wam-user/mutants.py, 20 one-line changes of user.cpp): 18 fail an oracle; the two that
  pass are equivalent (FocusAvailable `r > 0` vs `r >= 0`: -0 is unreachable; the commuted sum in the sprint test only
  changes a NaN payload that the compare ignores).
- `wamuser_replay` (user_replay.cpp, ctest on dev/wamuser-3, take/wu3.spec): 0xfbc640 / 0xfbc870 / 0xfbade0 (with
  0xfbbe70: actor dt, ability locks 0x38 / 3, lock gate) pre -> post on 3745 frames each, 0xfbadc0 / 0xfbad50, 3749
  flag set / clear calls (22 by actor), 4710 macro calls, and the flags chained through every +0xec writer of the
  session: 30936 checks, 0 mismatches. On dev/wamuser-2 (take/wu2.spec) it also checks 356 user contexts of 0xfc9460
  (+0x28, +0x4c, +0x50, +0x54, +0x58, +0x6c): 30061 checks, 1 mismatch, the chained flags at frame 4476 gaining
  kParkour from 0xfbadc0, which take 2 did not hook.
- Not reached without an enemy (dev/wamuser-3 hooks them: no call): the move start 0xfba4f0, the lock query, the
  config apply 0xfbaf00 (runs at activation, before the recording), HasItem. A write watch on CombatTracker +0x48 saw
  no write (1 the whole session).

## Recorded host answers (Peter; dev/wamuser-3 peter_tower no enemy, dev/wamuser-4 / -5 peter_motorpool fight)

dev/wamuser-4 (take/wu4.spec + claude-wam-targets' nav specs, fight.py 2 rounds) is readable to frame 5621 (the game
exited during the second "away" air combo; rec_stop never ran). dev/wamuser-5 (take/wu5.spec, fight.py 1 round)
completed. In both Peter dies once (respawn on the perch: 4189 in -4, 4950 in -5).

| Method | Value |
|---|---|
| FinisherStorageBase | never called: 0x106d3f0 is read only by the cap 0xfb9cf0 in combo mode 0, and the mode is 1 |
| HasExtraFinisherStoragePerk, HasChainFinisherPerk | false: no config in the game's assets (data/msm2/asset_list.txt) carries these perks, so no save owns them; never looked up in the takes (the chain perk is read only by MoveStarted) |
| CombatCameraHold | never asked: read only with +0x16c bit 2, which MoveStarted sets |
| ComboDecayScale (f32 0x9f97430) | the game time scale: 1.0; 0.5 during slow motion (wamuser-4 frames 3885-3978), 0.95 for one frame after |
| HasLockGate | true ([cache+0x128] present) |
| LockGate(3) / LockGate(10) | 3: true on 248 frames between 3349 and 4525 in the fight, else false; 10: always false |
| TmFrame / lockFrame | TM +0xb60 counts up (0xc0c..0x1335 in the fight, 0 again after the respawn); user +0x168 stays 0 (written only by the message handlers 0xfba340 / 0xfba2a0 with frame counter 0xc10e708 + 1), so the frame gate always passes |
| AbilityLocked(0x38) / (3) | 0x38 never; 3 never in the fight, held on 2174 frames from 3958 on in the no-enemy take |
| MarkerRule (byte 0x99c9b74) | 1 |
| FirstAttackHook | [cache+0x150] is present: it would run 0xf10c30 and return true; never reached |
| CharacterType / CharacterFlags15d | 1 / 0x08 (0x01 on the respawn frame); character index [cm+0x98] 0 |
| GameMode (setting 100) | 0: settings 0xb6c9270 entry 100 = {0.0, 0.0, use the second 1}, 164 entries |
| SuitPowerBit | false ([cache+0xc8] 0x14b4380 +0x24dd = 0x01, 0x03 on the respawn frame) |
| CharacterCheck10688b0 | false every call |
| ParryPowerSetType | 1 (type 1, mode 0, +0x15d bit 3 set, 0x10688b0 false), [cache+0x168] present: output +0x2c |
| HasHealth / HealthVf0 / HealthEe6050 | true / false / 0.0 on every frame of the fights, also while Peter is hit and dies |
| CombatState (CombatTracker +0x48) | wamuser-4: 2 from the start on the perch (2926), 3 from 3539 (on the ground among the hunters, 24 frames before the first air punch) to 4100, 2 to the death, 0 on the respawn frame 4189, 1 for 82 frames, 2 from 4272, 3 from 4524 to the end. wamuser-5: 2, 3 at 4132-4859 (the kick and combo at the low-roof hunter), 0 / 1 at the respawn (4950, 76 frames), then 2. Enum 0xa79ea80 is Passive / Searching / Engaged, so probably 1 Passive, 2 Searching, 3 Engaged (not confirmed in code; the writer was not caught: the watch arms but its changes are reported only through ctl `watch`, which fight.py does not call). ctx +0x6c bit 1 while 2, bit 0 while 3 |
| WamVolume | 0 everywhere (tower, motorpool) |
| SpiderAssault (peter_motorpool) | bars {fill, max} = {10.38, 100}, {0, 100}, {0, 100}; count +0x108 3, +0x10c 0, used 0, reserved 0, +0x118 0, +0xd9 0x18. Bar 0 rises with hits (12.78, 16.38), 8.3 after the respawn, then 10.7, 13.1. ctx +0x4c follows it |
| MoveStarted (0xfba4f0) | did not run (hooked in wamuser-4: 0 calls). MeleeManager 0x10b87a0 calls it only for moves with +0xd0 bit 0 (finishers); the fights (and wamtgt-3, same driver) had no finisher, so no TargetExists / TargetFinisherLevel answers were asked |
| Lock-on query | never ran: InCombo is false (SpiderAssault +0x118 0, depth 0, +0x16c bit 7 clear), so +0x140 / +0x148 / +0x164 stay 0 and no TargetFinisherLocked / TargetMarkerHeight is asked |
| WAMUserConfig | ParkourPersistDuration 0.1, CharacterComboTag 20 (0xfbaf00 runs at the respawn, 3 calls at 4189-4190) |

## Not ported

- 0xfb8d00(user, move handle, kind, packet, flag) and 0xfbcc30: the attack's DamagePacket from the move data and the
  hero's perks (AirDamagePerk 0xb6aebf0, the attack damage modifier, WAMTarget 0xfc4440); read by the pick 0xfc7b30
  (follow-up graphs) and WAMCanFinisherKillTarget 0xfd8cc0. Needs a target and the damage system.
- WAMFindPerch 0xfd7b90 (a perch search around Self) and WAMDoesDriverExist 0xfd7ab0 (0x3258070 on Self).
- The other flag writers' own logic (the dodge manager, the melee states, rage, stealth takedown, web yank, the
  stairs check 0x10966c0): the port gives them SetFlags / ClearFlags; their callers belong to those systems.
