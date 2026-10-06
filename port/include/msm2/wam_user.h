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
  uint8_t pad64[0xc0 - 0x64];
  uint64_t cfgC0;          // +0xc0 WAMUserConfig +0x3c
  uint64_t cfgC8;          // +0xc8 WAMUserConfig +0x3c
  uint8_t padd0[0xdc - 0xd0];
  uint32_t fdc;            // +0xdc
  Vec3 facing;             // +0xe0 actor forward, blended (rate -6)
  uint32_t flags;          // +0xec WAMUserStateFlags
  uint32_t ff0;            // +0xf0 spider assault slot mask (1 once +0x100 runs out)
  uint8_t padf4[0x100 - 0xf4];
  float f100;              // +0x100 timer (counts down in the pre pass)
  float descentHeight;     // +0x104 mover height while kInAir, else 0 (WAMAttackDescentHeight)
  uint8_t pad108[0x118 - 0x108];
  float parkourTime;       // +0x118 kParkour persist timer
  uint32_t f11c;           // +0x11c
  float f120;              // +0x120 timer
  uint8_t pad124[0x12c - 0x124];
  uint32_t characterTag;   // +0x12c WAMUserConfig CharacterComboTag
  uint32_t comboCount;     // +0x130 finisher storage count (combo mode 0)
  uint32_t lastTarget;     // +0x134
  uint32_t comboDepth;     // +0x138
  float comboTime;         // +0x13c
  uint8_t pad140[0x16c - 0x140];
  uint8_t f16c;            // +0x16c bits (0x40 keeps the combo count, 0x80 in combo)
  uint8_t pad16d[0x190 - 0x16d];
};
static_assert(sizeof(HeroWAMUser) == 0x190 && offsetof(HeroWAMUser, volume) == 0x60 &&
              offsetof(HeroWAMUser, cfgC0) == 0xc0 && offsetof(HeroWAMUser, facing) == 0xe0 &&
              offsetof(HeroWAMUser, flags) == 0xec && offsetof(HeroWAMUser, f100) == 0x100 &&
              offsetof(HeroWAMUser, parkourTime) == 0x118 && offsetof(HeroWAMUser, characterTag) == 0x12c &&
              offsetof(HeroWAMUser, comboTime) == 0x13c && offsetof(HeroWAMUser, f16c) == 0x16c);

// WAM::WAMComboTagTracker ([hero cache +0x200], ClassInfo 0xb216920): tag bits +0x48 (128), blocked +0x58.
struct ComboTagTracker {
  uint8_t pad0[0x48];
  uint64_t tags[2];        // +0x48
  uint64_t blocked;        // +0x58 (the add tests +0x58 + 8 * (tag >> 6))
  double times[128];       // +0x60 per tag (the add zeroes +0x60 + 8 * tag, tag a signed index)
};
static_assert(offsetof(ComboTagTracker, tags) == 0x48 && offsetof(ComboTagTracker, times) == 0x60);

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
};

// Item config asset ids of Peter's graph's WAMHeroHasUpgrade nodes.
constexpr uint64_t kSkillPassiveGroundStrike = 0x82979c700157cb1dull;  // configs/equipment/skill_passive_ground_strike.config
constexpr uint64_t kSkillAirSwap = 0x9b5a4c9f946c2103ull;              // configs/equipment/skill_air_swap.config
constexpr uint64_t kSkillWallThrash = 0x92f41e5962511c54ull;           // configs/equipment/skill_wall_thrash.config
constexpr uint64_t kSkillSwingKickCombo = 0x910776d718787a92ull;       // configs/equipment/skill_swing_kick_combo.config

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
