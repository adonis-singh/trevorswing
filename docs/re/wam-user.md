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
- Depth +0x138 / timer +0x13c: written by the hit handler 0xfba4f0 (chunks 0xfba50a..0xfba8e0: on a landed attack,
  per target WAMFinisherStateTracker 0xfc4500, messages 0xa8b23d43 / 0x259ccc86; depth reset to 0 or 1 with
  ChainFinisherPerk, or decremented) and decayed by the HeroWAMUser update 0xfbade0 (+0x13c -= dt / (k * +0x18), at 0
  depth 0). 0xfbade0 also runs the lock-on query 0xfc7740(q, 0x2c4) and fills +0x140..+0x148 (lock list), +0x14c..+0x154,
  +0x164 and the lock markers +0x170 (3 x 0xc, count +0x188). Not ported (needs the picker query and enemies; no
  enemy in the recorded sessions, depth and count stay 0).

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
| WAMHeroHasUpgrade 0xfd8050 | def +0x94 asset id (bit 63 set = valid); 0xf06f50(0x99c9160) -> +0x108 -> [+0xc8] -> 0x14b4290 (GameEquipInventory at +0x2118) vf47 0x34c01a0(id, 1) = count >= 1 | WamUserHost::HasItem(id). Peter's graph: kSkillPassiveGroundStrike, kSkillAirSwap, kSkillWallThrash (2 nodes), kSkillSwingKickCombo |
| WAMParryPowerSetType 0xfd8870 | [cache+0x168] null -> +0x38; else 0x10872c0 -> 0..3 (+0x28..+0x34), other values +0x38 | ported ParryPowerSetType over the host's character / game mode answers |
| WAMStickInput 0xfd88f0 | ctx +0x68 magnitude (0 -> +0x28); dir ctx +0x5c..+0x64 . ctx +0xa0..+0xa8 >= cos(config +0x708 deg) -> +0x2c. ctx +0x5c..+0x68 = the src of 0xfc9460 +4..+0x10 = picker +0x7c..+0x84 and the stick magnitude (0xfc7b30 at 0xfc7c61; written by the picker update 0xfcb280 from HeroButtonCache) | picker port (claude-wam) |
| WAMCollisionFeature 0xfd78e0 | ctx +0x98 = target part 0xfc97e0: the target's HeroWAMTargetPicker entry +0xa0 (0xfbe970), 4 without an entry; no target: 0 (0xfcc590), or with picker +0xf0 bit 5 the hero's own entry | target picker (claude-wam-targets) |
| WAMDoesDriverExist 0xfd7ab0 | 0x3258070(actor, driver id, 1) on Self | hero states |
| WAMFindPerch 0xfd7b90 | perch search on Self (SearchRadius 3, SearchHeightUp 0.5), result to out +0x268 | not ported |
