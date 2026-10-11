// The user side of the WAM combat context: HeroWAMUser (ClassInfo 0xb216130, [hero cache +0x1f0]) and the other
// user-side values the WAM attack pick reads (user context 0xfc9460, the graph's user nodes). Notes:
// docs/re/wam-user.md. The GTA host implements WamUserHost and runs the two update passes each frame.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::wamuser {

// WAMUserStateFlags (enum descriptor 0x9acdd30), HeroWAMUser +0xec. kNone is set whenever no other bit is.
enum : uint32_t {
  kNone = 0x1,
  kOnGround = 0x2,
  kInAir = 0x4,
  kNearGround = 0x8,
  kTimedDodge = 0x10,
  kRushToMelee = 0x20,
  kSprinting = 0x40,
  kSpiderAssault = 0x80,
  kEasyAirYank = 0x100,
  kBeam = 0x200,
  kPerch = 0x400,
  kParkour = 0x800,
  kWall = 0x1000,
  kInvisible = 0x2000,
  kBeingDodged = 0x4000,
  kRageMode = 0x8000,
  kHoldingEnemy = 0x10000,
  kIsVenom = 0x20000,
  kStealthTakedown = 0x40000,
  kInvulnerable = 0x80000,
  kOnStairs = 0x100000,
  kWebYankAndThrow = 0x200000,
};

// HeroWAMUser, 0x190 bytes (ctor 0xfb8380). Only the fields the port reads or writes are named.
struct HeroWAMUser {
  uint8_t pad0[0x18];
  float timeScale;         // +0x18 component time scale (the update passes get dt * timeScale)
  uint8_t pad1c[0x60 - 0x1c];
  uint32_t volume;         // +0x60 WAM volume id at the hero (0xfda370 entry +0x1c, 0 outside)
  uint32_t damageModifier; // +0x64 the damage modifier component's handle (0xfb8d00 runs 0xf104c0 on it)
  uint8_t f68[0x28];       // +0x68 copied into the hit packet (custom 0x96f689f2) when its first word is nonzero
  uint8_t pad90[0xc0 - 0x90];
  uint64_t cfgC0;          // +0xc0 WAMUserConfig +0x3c
  uint64_t cfgC8;          // +0xc8 WAMUserConfig +0x3c
  uint8_t padd0[0xd8 - 0xd0];
  uint32_t moveHandle;     // +0xd8 the last started move (0xfbacb0)
  uint32_t fdc;            // +0xdc
  Vec3 facing;             // +0xe0 actor forward, blended (rate -6)
  uint32_t flags;          // +0xec WAMUserStateFlags
  uint32_t ff0;            // +0xf0 spider assault slot mask (1 once +0x100 runs out)
  uint8_t padf4[0xf8 - 0xf4];
  double moveTime;         // +0xf8 its start time (0xc10e6f8, 0xfbacb0)
  float f100;              // +0x100 timer (counts down in the pre pass)
  float descentHeight;     // +0x104 mover height while kInAir, else 0 (WAMAttackDescentHeight)
  float targetDistance;    // +0x108 distance to the move's target at a melee start (0x1242f30, 0x1247e20)
  uint8_t pad10c[0x118 - 0x10c];
  float parkourTime;       // +0x118 kParkour persist timer
  uint32_t f11c;           // +0x11c
  float f120;              // +0x120 timer
  uint8_t pad124[0x12c - 0x124];
  uint32_t characterTag;   // +0x12c WAMUserConfig CharacterComboTag
  uint32_t comboCount;     // +0x130 finisher storage count (combo mode 0)
  uint32_t lastTarget;     // +0x134
  uint32_t comboDepth;     // +0x138
  float comboTime;         // +0x13c
  uint32_t lock[2];        // +0x140 lock-on query targets (the target picker 0xfc8320 reads +0x140 / +0x148 / +0x164)
  int32_t lockCount;       // +0x148
  uint32_t lockKept[2];    // +0x14c the lock targets left after the finisher-locked ones
  int32_t lockKeptCount;   // +0x154
  uint32_t moveTargets[2]; // +0x158 targets of the last started move
  int32_t moveTargetCount; // +0x160
  uint32_t lockHandle;     // +0x164 lock query result +0x84
  uint32_t lockFrame;      // +0x168 no lock query while TM +0xb60 is below it
  uint8_t f16c;            // +0x16c 2 locked, 4 / 8 set by a move start, 0x10 combo effect on, 0x20 first-attack hook
                           //   ran, 0x40 keeps the combo count, 0x80 in combo
  uint8_t pad16d[0x170 - 0x16d];
  struct Marker {
    uint32_t target, fx, fx2;
  } markers[2];            // +0x170 lock markers
  int32_t markerCount;     // +0x188 (2 from the ctor)
  uint8_t pad18c[0x190 - 0x18c];
};
static_assert(sizeof(HeroWAMUser) == 0x190 && offsetof(HeroWAMUser, volume) == 0x60 &&
              offsetof(HeroWAMUser, cfgC0) == 0xc0 &&
              offsetof(HeroWAMUser, f68) == 0x68 && offsetof(HeroWAMUser, moveHandle) == 0xd8 &&
              offsetof(HeroWAMUser, moveTime) == 0xf8 && offsetof(HeroWAMUser, facing) == 0xe0 &&
              offsetof(HeroWAMUser, flags) == 0xec && offsetof(HeroWAMUser, f100) == 0x100 &&
              offsetof(HeroWAMUser, parkourTime) == 0x118 && offsetof(HeroWAMUser, characterTag) == 0x12c &&
              offsetof(HeroWAMUser, comboTime) == 0x13c && offsetof(HeroWAMUser, lockCount) == 0x148 &&
              offsetof(HeroWAMUser, moveTargets) == 0x158 && offsetof(HeroWAMUser, lockHandle) == 0x164 &&
              offsetof(HeroWAMUser, f16c) == 0x16c && offsetof(HeroWAMUser, markers) == 0x170 &&
              offsetof(HeroWAMUser, markerCount) == 0x188);

// WAM::WAMComboTagTracker ([hero cache +0x200], ClassInfo 0xb216920, 0x130 bytes): tag bits +0x48 (128), blocked +0x58,
// per-tag times +0x60 (26 of them: the tags in use are below 26).
struct ComboTagTracker {
  uint8_t pad0[0x48];
  uint64_t tags[2];        // +0x48
  uint64_t blocked;        // +0x58 (the add tests +0x58 + 8 * (tag >> 6))
  double times[26];        // +0x60 per tag (the add zeroes +0x60 + 8 * tag, tag a signed index)
};
static_assert(sizeof(ComboTagTracker) == 0x130 && offsetof(ComboTagTracker, times) == 0x60);

// Hero::HeroSpiderAssaultManager ([hero cache +0x188]): the focus bars.
struct SpiderAssault {
  uint8_t pad0[0xa0];
  float reserved;          // +0xa0
  uint8_t pada4[0xd9 - 0xa4];
  uint8_t fd9;             // +0xd9 bit 0x20: count from +0x10c instead of +0x108
  uint8_t padda[0xe8 - 0xda];
  struct Bar {
    float fill, max;
  } bars[4];               // +0xe8
  uint32_t barCount;       // +0x108
  uint32_t barCountAlt;    // +0x10c
  uint8_t pad110[0x114 - 0x110];
  uint32_t used;           // +0x114
  uint32_t comboCount;     // +0x118 (combo mode 1)
};
static_assert(offsetof(SpiderAssault, reserved) == 0xa0 && offsetof(SpiderAssault, bars) == 0xe8 &&
              offsetof(SpiderAssault, used) == 0x114 && offsetof(SpiderAssault, comboCount) == 0x118);

// WAMUserConfig (UniqueHeroConfig +0x228; 0x107e1c0: [[cache+0x80]+0x48]+0x598).
struct WAMUserConfig {
  uint8_t pad0[0x3c];
  uint32_t f3c[2];            // +0x3c (inside the WAMNodeGraph reference), copied as one u64
  uint8_t pad44[0x68 - 0x44];
  float parkourPersist;       // +0x68 ParkourPersistDuration
  uint8_t pad6c[0x74 - 0x6c];
  uint32_t characterComboTag; // +0x74 CharacterComboTag
};
static_assert(offsetof(WAMUserConfig, parkourPersist) == 0x68 && offsetof(WAMUserConfig, characterComboTag) == 0x74);

// What the GTA host supplies. Each method names the MSM2 value it stands for.
class WamUserHost {
 public:
  virtual ~WamUserHost() = default;
  // MoverStandard [cache+0xf8] after this frame's move (the host's ported mover answers all of these).
  virtual float MoverHeight() = 0;       // +0x6e0 height above ground (GroundState vf26 0x350ff60)
  virtual float MoverContactTime() = 0;  // +0x6dc ground contact time (> 0 standing, < 0 airborne)
  virtual Vec3 MoverVelocity() = 0;      // GetVelocity 0x350f0e0(mover, out, excludePlatform 1)
  virtual float MoverDt() = 0;           // +0x450
  virtual Vec3 MoverMove() = 0;          // +0x2bc
  virtual Vec3 MoverUp() = 0;            // +0x2ec
  // HeroTraversalTracker [cache+0x250] +0x770 bit 1 (sprinting).
  virtual bool TrackerSprint() = 0;
  // HeroHealth (ClassInfo 0xb1e53f0) on the hero: present, its +0x48 interface vf0, 0xee6050(health).
  virtual bool HasHealth() = 0;
  virtual bool HealthVf0() = 0;
  virtual float HealthEe6050() = 0;
  // The hero actor's transform object ([actor]); null in MSM2 gives the forward (0, 0, 1).
  virtual bool HasTransform() = 0;
  virtual Vec3 TransformForward() = 0;   // object +0x20
  virtual float TransformScale() = 0;    // object +0x78
  // WAMGraphSystem volume at the actor position (0xfda370(0x99c9ba0, pos)): entry +0x1c, 0 without one.
  virtual uint32_t WamVolume() = 0;
  // CombatTracker [cache+0x148] +0x48 (1 out of combat, 2 / 3 in combat); -1 without a CombatTracker.
  virtual int CombatState() = 0;
  // Finisher storage: global 0x1499c9b50 combo mode (0 counts in the user, 1 in the SpiderAssault manager).
  virtual uint32_t ComboMode() = 0;
  // Mode 0 cap (0xfb9cf0): 0x106d3f0([cache+0x160]) entry +0x3c, 1 without one; ExtraFinisherStoragePerk adds 1.
  virtual int FinisherStorageBase() = 0;
  virtual bool HasExtraFinisherStoragePerk() = 0;
  virtual SpiderAssault& Assault() = 0;  // [cache+0x188]
  // GameEquipInventory vf47 HasItem(asset id, 1) (0x34c01a0: item count >= 1), reached by WAMHeroHasUpgrade 0xfd8050
  // through 0xf06f50(0x99c9160) and 0x14b4290. Ids are crc64 asset ids of the ItemConfig paths.
  virtual bool HasItem(uint64_t itemConfig) = 0;
  // ParryPowerSetType 0x10872c0 inputs: HeroCharacterManager [cache+0x78] character type (0x1069210) and +0x15d,
  // the game mode query 0x1630de0(0xb6c9270), [cache+0xc8] 0x14b4380 +0x24dd bit 3, and 0x10688b0(manager).
  virtual int CharacterType() = 0;
  virtual uint8_t CharacterFlags15d() = 0;
  virtual int GameMode() = 0;
  virtual bool SuitPowerBit() = 0;
  virtual bool CharacterCheck10688b0() = 0;

  // HeroAbilityLock [cache+0x60] vf14 0x33cf2b0(index) (port/include/msm2/ability_lock.h); 0xfba430 asks 0x38 and 3.
  virtual bool AbilityLocked(uint32_t index) = 0;
  // Targets by handle (0x28a8970): the actor exists; its WAMFinisherStateTracker (0xb216a40) finisher level 0xfc4500
  // (false without a tracker) and its finisher lock 0xfc4cc0 (false without a tracker); its WAMTarget (0xb2173d0)
  // marker height 0xfdd7f0 (2.0 without one).
  virtual bool TargetExists(uint32_t target) = 0;
  virtual bool TargetFinisherLevel(uint32_t target, uint32_t* level) = 0;
  virtual bool TargetFinisherLocked(uint32_t target) = 0;
  virtual float TargetMarkerHeight(uint32_t target) = 0;
  // Messages 0x2a3eea0 / 0x2a3f080 (0xbb51c20): 0xa8b23d43 to the target with byte +0x138 = b; 0x259ccc86 to the hero
  // with +0x138 = target; 0xf1d2f487 / 0x2f70cc77 to the hero (lock on / off).
  virtual void PostTargetFinisher(uint32_t target, uint8_t b) = 0;
  virtual void PostSelfTarget(uint32_t target) = 0;
  virtual void PostSelf(uint32_t hash) = 0;
  // Side effects on the hero: 0xf10c30([cache+0x150]) when the cache has it (returns whether it ran), 0x338b410(actor,
  // id, 0), 0xa96b90(actor, n), 0x10f1ed0(SpiderAssault, amount, 10, "Used Finisher"), the HUD 0x17f7f60(0x9a84050,
  // actor, 0x2f, 0) / 0x17f98f0(0x9a84050, actor, 0x2f).
  virtual bool FirstAttackHook() = 0;
  virtual void ActorEvent(uint32_t id) = 0;
  virtual void ComboEffect(int n) = 0;
  virtual void SpendFocus(float amount) = 0;
  virtual void HudLock(bool on) = 0;
  // ChainFinisherPerk (0xb6b01e0) on the hero.
  virtual bool HasChainFinisherPerk() = 0;
  // Combo depth decay: CombatCameraManager (0xb21eef0) 0x103a550(cam, 0); global f32 0x9f97430.
  virtual bool CombatCameraHold() = 0;
  virtual float ComboDecayScale() = 0;
  // Lock query gate: [cache+0x128] present and 0x1049190([cache+0x128], 3 / 10); HeroTransitionManager [cache+0xb8]
  // +0xb60 (frame count against +0x168).
  virtual bool HasLockGate() = 0;
  virtual bool LockGate(int id) = 0;
  virtual uint32_t TmFrame() = 0;
  // The lock-on query 0xfc7740([cache+0x208], q, 0, 0, 0, 0x2c4, 0) on q set up by 0xfc5590 (picker port). Returns
  // its result and fills the q fields the user reads: +0xc / +0x10 targets, +0x14 count, +0x84 lock handle, and
  // `special` = the result move's (0xfbe2c0(q)) +0x194 byte (+0x1b8 bit 2) or [+0x90]+0x2c4 byte (false without one).
  struct LockResult {
    uint32_t targets[2];
    int32_t count;
    uint32_t handle;
    bool special;
  };
  virtual bool LockQuery(LockResult* r) = 0;
  // Global byte 0x99c9b74: drop a marker's second effect unless the lock move is special.
  virtual bool MarkerRule() = 0;
  // Effects: 0xdf59d0(&fx, target actor, 0xc, {0, height, 0}, 0, 0, 0) -> fx; 0xdf7820(fx, 0).
  virtual uint32_t SpawnMarker(uint32_t target, float height) = 0;
  virtual void StopEffect(uint32_t fx) = 0;
  // The move's end 0xfbabf0: the attack picker's 0xfca0b0([cache+0x208]); the move's damage source (0xfbe2c0, 0xfbda90:
  // [cache+0x1d8] +0x48 when the damage type +0x38 is 1, else the move's hero +0x04) and its AnimDamageHandlerGame
  // (0xad684b0): 0x324b490(c, [0x5301270]).
  // The finisher's hit window 0xfba930 and end 0xfba8e0: message 0xfbcbf4a2 to the hero with the target's handle at +0x138 (flags
  // 0x200), message 0xe1f35ae4 to the target (no payload); 0xf10b70([cache+0x150], 0.0, 0) when the cache has that component
  // (the first-attack hook's end; true when it ran).
  virtual void PostFinisherHitSelf(uint32_t target) = 0;
  virtual void PostFinisherHitTarget(uint32_t target) = 0;
  virtual bool FirstAttackHookEnd() = 0;
  virtual void PickerMoveEnd() = 0;
  virtual void MoveDamageSourceEnd(uint32_t move) = 0;
};

// The started WAM move as 0xfba4f0 reads it (0xfbe2c0(handle), MeleeManager 0x10b87a0).
struct MoveStart {
  uint32_t targets[2];  // move +0x60 (the first min(count, 2))
  int32_t targetCount;  // +0x68
  uint64_t flags;       // +0xd0
  int32_t fac;          // +0xac
  uint8_t finisherByte; // 0xfb9c30(move) +0x5c: (+0x1b8 bit 2 ? move +0x138 : [move +0x90] +0x268) +0x5c
};

// Item config asset ids of Peter's graph's WAMHeroHasUpgrade nodes.
constexpr uint64_t kSkillPassiveGroundStrike = 0x82979c700157cb1dull;  // configs/equipment/skill_passive_ground_strike.config
constexpr uint64_t kSkillAirSwap = 0x9b5a4c9f946c2103ull;              // configs/equipment/skill_air_swap.config
constexpr uint64_t kSkillWallThrash = 0x92f41e5962511c54ull;           // configs/equipment/skill_wall_thrash.config
constexpr uint64_t kSkillSwingKickCombo = 0x910776d718787a92ull;       // configs/equipment/skill_swing_kick_combo.config
// The peter_tower save (test set swing_kick) owns all four: its inventory (slot1-autosave.save section 0x65f6fa6e,
// PerkItemPrius entries) lists each ItemConfigHash with ItemCount 1, so HasItem answers true for them.
constexpr uint64_t kPeterTowerSkills[] = {kSkillPassiveGroundStrike, kSkillAirSwap, kSkillWallThrash, kSkillSwingKickCombo};

// ---- HeroWAMUser state flags --------------------------------------------------------------------------------------
// 0xfb8c80 (also 0xfb8ca0 by actor): flags = (flags | bits) & ~kNone, kNone when that is 0.
void SetFlags(HeroWAMUser& u, uint32_t bits);
// 0xfbb010 (also 0xfbb030 by actor): flags = flags & ~bits & ~kNone, kNone when that is 0.
void ClearFlags(HeroWAMUser& u, uint32_t bits);
// 0xfb94e0 (also 0xfb94f0 by actor).
bool HasFlags(const HeroWAMUser& u, uint32_t bits);
// Message handlers registered in the ctor: 0xfba2e0 sets kSpiderAssault, 0xfba300 clears it.
void SpiderAssaultOn(HeroWAMUser& u);
void SpiderAssaultOff(HeroWAMUser& u);
// 0xfbadc0: kParkour on, parkour timer 0 (parkour hero states).
void ParkourOn(HeroWAMUser& u);
// 0xfbad50: leaving parkour: with kParkour, the timer gets the config's ParkourPersistDuration when > 0, else
// kParkour is cleared.
void ParkourOff(HeroWAMUser& u, const WAMUserConfig& cfg);
// HeroMacroState vf10 0xf1b350 / clear 0xf1b620 (the WAM user part): macro bits newly set / cleared (the macro set
// returns them): bit 19 kPerch, bit 20 kBeam, bit 17 kWall, in that order.
// HeroMacroState vf10 0x347fff0 returns the newly set bits (bits & ~prior), vf11 0x3480010 the cleared ones (bits & prior).
inline uint32_t MacroNewBits(uint32_t prior, uint32_t bits) { return bits & ~(prior & bits); }
inline uint32_t MacroClearedBits(uint32_t prior, uint32_t bits) { return bits & prior; }
void MacroSet(HeroWAMUser& u, uint32_t setBits);
void MacroCleared(HeroWAMUser& u, uint32_t clearedBits);
// 0xfbaf00 (OnActivate vf7 0xfb8700 and the config message 0xfba0a0): character combo tag, kIsVenom.
void ApplyConfig(HeroWAMUser& u, ComboTagTracker* tags, const WAMUserConfig* cfg);

// ---- update passes (ClassInfo update hooks 0xfb8b10 / 0xfb8b80, each with dt * timeScale) ------------------------
// 0xfbc640: +0x100 timer, WAM volume, blended facing, kBeingDodged cleared, the combo count reset out of combat.
void PreUpdate(HeroWAMUser& u, WamUserHost& h, float dt);
// 0xfbc870: kOnGround / kInAir / kNearGround from the mover, descent height, timers, kParkour expiry, kSprinting,
// kInvulnerable.
void LocationUpdate(HeroWAMUser& u, WamUserHost& h, float dt);

// ---- combo count / depth ----------------------------------------------------------------------------------------
// 0xfb9c00: mode 0 +0x130, mode 1 SpiderAssault +0x118, else 0xff.
uint32_t ComboCount(const HeroWAMUser& u, WamUserHost& h);
// 0xfba480: false when the count, the depth and +0x16c bit 7 are all clear (true for modes other than 0 / 1).
bool InCombo(const HeroWAMUser& u, WamUserHost& h);
// 0xfb9cf0: the finisher storage cap.
int ComboCap(WamUserHost& h);
// 0xfb8c40 (mode 0 only): count = min(count + 1, cap).
void AddCombo(HeroWAMUser& u, WamUserHost& h);
// 0xfba430: neither ability lock 0x38 nor 3 held (the picker update 0xfcb280 and the lock update test it).
bool FreeToFight(const HeroWAMUser& u, WamUserHost& h);
// 0xfba4f0 (MeleeManager 0x10b87a0 on a move start): the move's targets, their finisher messages, the combo depth
// (+0x138 kept and decremented while the same fight goes on, else reset; 1 with ChainFinisherPerk) and the finisher
// storage spend, +0x134 = the first target.
void MoveStarted(HeroWAMUser& u, const MoveStart& m, WamUserHost& h);
// 0xfba930 (MeleeManager 0x10b85f0, the hit window of a finisher move): with +0x16c bit 2 (a move started), for each of the
// move's targets (+0x158, count +0x160) the two hit messages; then +0x16c bit 3 off, the combo depth reset unless the hero has
// the ChainFinisherPerk. A depth left over with the perk (the combo timer from the perk and the screen effect 0xa95f00) is not
// ported and throws.
void FinisherHit(HeroWAMUser& u, WamUserHost& h);
// 0xfba8e0 (MeleeManager 0x10b81f0, a finisher move's end): bit 5 of +0x16c (the first-attack hook ran) ends the hook, then
// +0x16c bits 5, 3 and 2 are cleared.
void FinisherEnd(HeroWAMUser& u, WamUserHost& h);
// 0xfbabf0 (MeleeManager 0x10b81f0 at a move's end): the picker's move end, the damage source's end, +0xdc = +0xd8,
// +0xd8 = 0, +0x68 = 0.
void MoveEnded(HeroWAMUser& u, WamUserHost& h);
// 0xfbade0 (the HeroWAMUser update from 0xf07e30, dt = the actor's 0x28a5370): the combo depth timer +0x13c runs down
// (scaled by 1 / (0x9f97430 * +0x18)), at 0 the depth ends; then the lock-on update 0xfbbe70 with the same dt.
void Update(HeroWAMUser& u, WamUserHost& h, float dt);
// 0xfbbe70: the lock-on query (when free to fight, in combo and the gate allows), finisher-locked targets dropped,
// markers, +0x140..+0x16c.
void LockUpdate(HeroWAMUser& u, WamUserHost& h);

// ---- combo tags ---------------------------------------------------------------------------------------------------
// 0xfc2f60: sets the tag unless blocked, zeroes its time (tags -1 and 0 ignored; negative tags only zero the time).
void AddTag(ComboTagTracker& t, uint32_t tag);
// 0xfc36d0
void RemoveTag(ComboTagTracker& t, uint32_t tag);
// 0xfc33d0: +0x48 | +0x50.
uint64_t Tags(const ComboTagTracker& t);

// ---- other context inputs -----------------------------------------------------------------------------------------
// 0x10f2b60: available focus = max(sum of the first (count - used) bar fills - reserved, 0).
float FocusAvailable(const SpiderAssault& s);
// 0x10872c0 (WAMParryPowerSetType 0xfd8870 with [cache+0x168]): 0..5.
int ParryPowerSetType(WamUserHost& h);

// ---- the attack's graph tags ------------------------------------------------------------------------------------
// 0xfbb590's callees; the graph is the hero's [[user+0x58]+0x50].
struct AttackTagsEnv {
  virtual ~AttackTagsEnv() = default;
  virtual const uint8_t* Move(uint32_t move) = 0;          // 0xfbe2c0 (the move image), null without
  virtual bool IsA(const void* object, uint32_t hash) = 0; // the def's HeroStateType object's vf+0x40(hash)
  virtual Vec3 HeroPosition() = 0;                         // Driver_ActorPosition 0x29ba760(user)
  virtual Vec3 TargetPosition(uint64_t target) = 0;        // 0x378800(target)
  // [target]: the transform (+0x20 the forward row, +0x78 its scale), null without one.
  virtual const uint8_t* TargetTransform(uint64_t target) = 0;
  // The target's component 0xad6ec60: 0x3eef60(it) (its kind's tag); false without the component.
  virtual bool TargetTag(uint64_t target, uint32_t* tag) = 0;
  virtual void SetTag(uint32_t key, uint32_t value) = 0;   // 0x28ce990(graph, key, value)
  virtual void SetFloat(uint32_t key, float value) = 0;    // 0x28cebc0(graph, key, value)
  // 0xfb9650's reads (the combat location; msm2/state_dodge_to_wall.h CombatLocationCalls).
  virtual bool Macro(uint32_t mask) = 0;                   // [cache+0xa8] vf+0x60(mask)
  virtual const uint8_t* BeamIdle() = 0;                   // the hero's HeroStateBeamIdle (0xb237840), null without
  virtual bool WallGrasp() = 0;                            // the hero's HeroStateWallGrasp (0xb24be40) exists
  virtual float MoverContactTime() = 0;                    // [cache+0xf8] +0x6dc
  virtual void TrackerFallMode0() = 0;                     // Tracker_SetFallMode 0xf329f0([cache+0x250], 0, 0, 0)
  virtual void TrackerF146() = 0;                          // 0xf32b40([cache+0x250]): +0x146 = 1
};
// 0xfbb590(user, target, &dir, move, stance): the attack's graph tags on the hero graph: the direction toward the target
// (dir without one) in the hero's facing basis (+0xe0) -> 0x4548da6; with a target, its facing toward the hero ->
// 0xd2af81f0; unless the move is a web strike / traversal strike (+0xd0 bits 12, 13), its distance against the def's
// +0x198 / +0x19c (2.5 without a move) -> 0x7e41973b and 0xe69327f1; with stance (not a WebStrikeIntro move) the
// combat location (0xfb9650) -> 0x3b8958d4 and user +0x124; 0xd86b4289 (a target), 0x1f389aec (its kind), 0xb3fcf4f3
// (user +0x128); the tracker's fall mode 0 and +0x146.
void AttackTags(HeroWAMUser& u, uint64_t target, const float dir[3], uint32_t move, bool stance, AttackTagsEnv& e);
// 0xfbb0a0(user, stance): the graph tag 0x3b8958d4 and user +0x124.
void SetStance(HeroWAMUser& u, uint32_t stance, AttackTagsEnv& e);

// The user part of the WAM context 0xfc9460 (ctx offsets), apart from the query's fields and the current move's tags.
struct UserContext {
  uint64_t tags;        // +0x28 0xfc33d0([cache+0x200])
  float focus;          // +0x4c 0x10f2b60([cache+0x188])
  uint32_t comboDepth;  // +0x50 max(+0x138, ComboCount)
  uint32_t flags;       // +0x54 HeroWAMUser +0xec
  float height;         // +0x58 mover +0x6e0
  uint8_t combatBits;   // +0x6c bits 0 / 1: CombatTracker +0x48 == 3 / == 2 (bits 2..7 kept from the ctx)
};
UserContext ReadUserContext(const HeroWAMUser& u, const ComboTagTracker& tags, WamUserHost& h);

}  // namespace msm2::wamuser
