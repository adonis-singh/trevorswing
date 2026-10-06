// The hero's hit reactions: HeroTransitionManager TransitionHitReact 0x1115bc0 (TM vf109, +0x368; HTM vf263 0x1133fd0
// calls it from TM vf12 0x1102720, before the current state's CheckTransitions) over the HeroHealth [cache+0x90]
// record of the last applied DamagePacket, requesting HeroStateHitReact (0xb231600, ground), HeroStateAirHitReact
// (0xb242c00, a HeroStateJump of type 0xe) or, on a wall, the crawl's release (TM vf+0x5a0). RE notes:
// docs/re/hit-react.md.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstring>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_fall_enter.h"

namespace msm2::state {

// ---- DamagePacket (reflect 0xe4db3046, 0x298 bytes) ------------------------------------------------------
// The fields the reactions read; a DDLVector3 member holds its value at +0x20 (0x2ffe460 / 0x2ffe480).
enum : uint32_t {
  kPktDamager = 0x138,         // u32 handle of the attacking actor
  kPktType = 0x13c,            // i32 Type (enum 0xc1e511be: kMelee 1, kBullet 2, kFire 3, kExplosion 4, kKinetic 7, ...)
  kPktCategory = 0x140,        // i32 Category
  kPktAmount = 0x144,          // f32
  kPktKnockback = 0x150,       // i32 KnockbackLevel (kNone 0, kTwitch, kStagger, kKnockback, kHeavyKnockback,
                               // kKnockdown, kFlyBack, kHeavyKnockdown, kAirborne, kPopUp, kSuperFlyBack 10)
  kPktKnockbackAmount = 0x154,  // f32: HeroHealth's stagger accumulator adds it (0xee5460)
  kPktRequestFlags = 0x160,    // u32 (enum 0x65d7dac2): bit 2 kNoHeroKnockback, bit 17 kForceReact, bit 21 Bit21
  kPktCustomData = 0x180,      // CustomDamageArrayContainer (0x40 bytes)
  kPktDamageHash = 0x1cc,      // u32
  kPktHitDirection = 0x208,    // Vec3 HitDirection's value (member +0x1e8)
  kPktHitPosition = 0x238,     // Vec3 HitPosition's value (member +0x218)
  kPktResponseFlags = 0x288,   // u32 (enum 0x677185a8): bits 4..7 kIgnore*
  kPktSize = 0x298,
};

// HeroHealth (ClassInfo 0xb1e53f0, vtable 0x5412a30, 0x238 bytes) on SegmentedHealth on Health: the fields the
// reaction reads. Health::RecordPacket 0x346ffc0 copies each applied packet to [+0x68] and stamps +0x80 with the
// clock; HeroHealth's override 0xee5460 then adds the packet's KnockbackAmount to +0x1f8 (restarting it from that
// amount when the last applied hit is older than the HeroHealthConfig window).
struct HeroHealthView {
  uint8_t pad0[0x60];
  const uint8_t* packet;     // +0x60 the last recorded packet (any response)
  const uint8_t* applied;    // +0x68 the last applied packet (response bits 4..7 clear); 0x3470e20(h, 1)
  uint8_t pad70[0x80 - 0x70];
  double appliedTime;        // +0x80 clock of the last applied packet (0x3470f90(h, 1))
  uint8_t pad88[0x100 - 0x88];
  uint8_t f100;              // +0x100 bit 1: no reactions (invulnerable)
  uint8_t pad101[0x1f0 - 0x101];
  double reactedTime;        // +0x1f0 clock of the last reaction a hit started (0xee6a10)
  float stagger;             // +0x1f8 KnockbackAmount accumulated
  float staggerThreshold;    // +0x1fc > 0 and <= +0x1f8: the hit is at least kStagger (100 from the constructor 0xee49da)
  uint8_t pad200[0x220 - 0x200];
  uint64_t immunities;       // +0x220 bit per KnockbackLevel (0xee6940 sets, 0xee5d60 clears; HeroStateHitReact 2 and 3)
  uint8_t pad228[0x238 - 0x228];
};
static_assert(offsetof(HeroHealthView, applied) == 0x68 && offsetof(HeroHealthView, appliedTime) == 0x80 &&
              offsetof(HeroHealthView, f100) == 0x100 && offsetof(HeroHealthView, reactedTime) == 0x1f0 &&
              offsetof(HeroHealthView, staggerThreshold) == 0x1fc && offsetof(HeroHealthView, immunities) == 0x220 &&
              sizeof(HeroHealthView) == 0x238);

// HeroHealth vf11 0xee4c00's knockback rule (its damage scaling, invulnerability and death branches are GTA's: the
// host's amounts are GTA's): a packet whose KnockbackLevel has its immunity bit set becomes kTwitch with no
// KnockbackAmount (the qword store 1 at +0x150), unless the hit is lethal (vf15 0x3470240), which on the host GTA
// decides before the traversal steps (a lethal GTA hit hands the ped to GTA).
void HeroHealthImmunity(uint8_t* packet, uint64_t immunities);
// HeroHealth vf12 0xee5460 after Health::RecordPacket applied `packet` (the same update as 0xee7620): the stagger meter
// restarts from the packet's KnockbackAmount when the previous applied hit (`previousApplied`, +0x80 before the record)
// is more than `consecutiveHitTime` old (SharedHeroConfig Health.ConsecutiveHitTime +0x880 +0x48, or UniqueHeroConfig
// UniqueHealth +0x38 +0x74 when its UseUniqueConsecutiveHitTime +0x70 is set), else adds it.
void HeroHealthStagger(HeroHealthView& h, const uint8_t* packet, double previousApplied, double now,
                       float consecutiveHitTime);
// 0xee6260: seconds since the last applied hit (0x3470f90(h, 1), at least 0), 1e30 once a reaction started after it
// (+0x1f0) or when the last recorded packet (+0x60) has ResponseFlags bit 2 or custom data 0xfa935c55
// (`packetCustomFa935c55`, 0x3426850).
float HeroHealthTimeSinceHit(const HeroHealthView& h, double now, bool packetCustomFa935c55);

// HeroReactConfig (reflect 0xa93c6743) at HeroConfig +0x9c8 (0x107df20([cache+0x80])).
struct HeroReactLevelData {
  uint8_t hdr[8];
  float distanceScale;         // +0x08
  float animRateScale;         // +0x0c
  float reReactCooldown;       // +0x10
  float reReactCooldownMelee;  // +0x14
};
struct HeroAirReactData {
  uint8_t hdr[0x28];
  float speedHorizontal;       // +0x28
  float speedUp;               // +0x2c
  float gravityUp;             // +0x30
  float gravityDown;           // +0x34
  float reReactCooldown;       // +0x38
  float reReactCooldownMelee;  // +0x3c
  float defaultAirReactCounterBreakoutTime;  // +0x40
  float defaultAirReactBreakoutTime;         // +0x44
};
static_assert(sizeof(HeroReactLevelData) == 0x18 && sizeof(HeroAirReactData) == 0x48);
struct HeroReactConfig {
  uint8_t hdr[8];
  HeroReactLevelData knockback;          // +0x08 (levels 2..4 on the ground)
  HeroReactLevelData knockdown;          // +0x20 (5..7 on the ground)
  HeroAirReactData airKnockback;         // +0x38 (3, 4 in the air)
  HeroAirReactData airKnockbackTraversal;  // +0x80 (3, 4 in the air while traversing)
  HeroAirReactData airKnockdown;         // +0xc8 (5, 7)
  HeroAirReactData flyback;              // +0x110 (6)
  HeroAirReactData popUp;                // +0x158 (9)
  HeroAirReactData airborne;             // +0x1a0 (8)
  HeroAirReactData superFlyback;         // +0x1e8 (10)
};
static_assert(offsetof(HeroReactConfig, knockdown) == 0x20 && offsetof(HeroReactConfig, airKnockback) == 0x38 &&
              offsetof(HeroReactConfig, flyback) == 0x110 && offsetof(HeroReactConfig, superFlyback) == 0x1e8);

// ---- the requests -----------------------------------------------------------------------------------------

// HeroStateHitReact transition data (0x11c8890 on 0x119e0f0, 0x4f bytes).
#pragma pack(push, 1)
struct HitReactRequest {
  uint32_t typeId;       // +0x00 global 0xb23167c
  uint8_t size;          // +0x04 0x4f
  uint8_t base05[0x1e];  // +0x05 TransitionData base: zero, except +0x1d..+0x20 not written
  uint8_t attacker[8];   // +0x23 EntityHandle of the attacker (0x34d2b10), or null
  uint8_t motion[12];    // +0x2b Vec3 0 (custom data 0xae3c4f31)
  uint8_t anim[4];       // +0x37 the reaction's class (React_Knockback 0x30812e58, React_Knockdown 0x41b07f54, ...)
  uint8_t dirTag[4];     // +0x3b kDirection of the hit (0x11c8970)
  uint8_t dir[12];       // +0x3f Vec3 the hit's direction (0x11c8b80)
  uint8_t f4b;           // +0x4b 0xff
  int8_t elevation;      // +0x4c index of graph var kElevation's value in table 0x9e9ba70 (0x30bcfd0)
  uint8_t flags;         // +0x4d bit 0 macro 0xf1bb20(-1), bit 1 attacker has an EnviroInteractBase, bit 2 TM +0x7d0
                         //       bit 19, bit 3 knockdown / flyback
  int8_t level;          // +0x4e the knockback level
};
#pragma pack(pop)
static_assert(offsetof(HitReactRequest, attacker) == 0x23 && offsetof(HitReactRequest, anim) == 0x37 &&
              offsetof(HitReactRequest, dir) == 0x3f && offsetof(HitReactRequest, level) == 0x4e &&
              sizeof(HitReactRequest) == 0x4f);
// 0x11c8890: the defaults.
HitReactRequest HitReactRequestBase(uint32_t typeId);

// HeroStateAirHitReact transition data (0x12c0e30 on JumpData_Ctor 0x12dec80, 0xd2 bytes): a HeroStateJump request.
struct AirHitReactRequest {
  FallData jump;         // +0x00..+0x9b jump data base (FallData's fields up to +0x9b); +0x9c.. below overlay it
};
// The fields past the jump base, at their offsets in the 0xd2-byte request.
enum : uint32_t {
  kAhrFacing = 0x9c,     // Vec3 the hit's direction tagged (0x11c8970)
  kAhrA8 = 0xa8,         // Vec3 (knockdown target data)
  kAhrRecover = 0xb4,    // u32 the landing's class (React_Recover 0x77cee457, ...)
  kAhrDirTag = 0xb8,     // u32 kDirection
  kAhrBc = 0xbc,         // u32 0xfb9650([cache+0x1f0])
  kAhrDir = 0xc0,        // u16 UnitVectorPack of the hit direction (0x12c0f60)
  kAhrFlags = 0xc2,      // u16 bits 1, 2 (knockdown), 3, 4 (knockback), 6 (traversal speed), 7, 8, 9
  kAhrDirection = 0xc4,  // i8 the graph's Direction (TransitionHitReact never writes it: stack bytes in MSM2, 0 here)
  kAhrLevel = 0xc5,      // i8 knockback level
  kAhrC6 = 0xc6,         // f32 custom data 0xcf9b0169
  kAhrHandle = 0xca,     // EntityHandle (8) with +0xc6
  kAhrSize = 0xd2,
};
using AirHitReactBytes = uint8_t[kAhrSize];
// 0x12c0e30: the defaults (JumpData_Ctor with typeId, size 0xd2, +0x9c..+0xb7, +0xbc..+0xc3 and +0xc6..+0xc9
// zero, +0xca null handle).
void AirHitReactRequestBase(AirHitReactBytes& b, uint32_t typeId);

// The custom data objects 0x3426570 fills from the packet's CustomDataArray.
struct CustomOverrideHeroReact {   // CustomDamageOverrideHeroReact (0x38)
  uint32_t airReactInAirAnimHash;  // +0x28
  uint32_t airReactLandAnimHash;   // +0x2c
  uint32_t groundReactAnimHash;    // +0x30
};
struct CustomDamagedAirHang {      // CustomDamageHeroDamagedAirHang (0x80)
  uint32_t hitAnimHash;            // +0x28
  HeroAirReactData overridenAirReactData;  // +0x30
  uint8_t resetCurrentVelocity;    // +0x78
};

// ---- TransitionHitReact 0x1115bc0 ----------------------------------------------------------------------------

// MoverStandard [cache+0xf8] fields read.
struct HitReactMover {
  uint8_t pad0[0x60c];
  Vec3 up;          // +0x60c JumpData_SetDirection's plane normal
  uint8_t pad618[0x6dc - 0x618];
  float groundGap;  // +0x6dc < 0: off the ground
  float f6e0;       // +0x6e0 time on the ground? The air test clears when it is at most 0 (rising) / 0.5
};
static_assert(offsetof(HitReactMover, up) == 0x60c && offsetof(HitReactMover, groundGap) == 0x6dc &&
              offsetof(HitReactMover, f6e0) == 0x6e0);

struct HitReactWorld {
  const HeroHealthView* health;  // [cache+0x90]
  const HitReactMover* mover;    // [cache+0xf8]
  const HeroReactConfig* config;  // 0x107df20([cache+0x80])
  double now;                    // 0xc10e6e0
  bool cache1c0;                 // [cache+0x1c0] != null
  bool wallCrawlVolumeGate;      // .data 0x99e7af8 == 0: WallCrawlHitReact may play (1 in the shipped image)
  uint32_t hitReactTypeId;       // global 0xb23167c
  uint32_t airHitReactTypeId;    // global 0xb242c7c
};

// Every callee; true answers mean a state accepted the request.
struct HitReactEnv {
  virtual bool HealthDead() = 0;                       // [cache+0x90] vf+0x50
  virtual float TimeSinceHit() = 0;                    // 0xee6260(health): 1e30 once reacted to, or blocked
  virtual bool Invulnerable(const uint8_t* packet) = 0;  // 0xee5bd0(health, packet)
  virtual void Reacted() = 0;                          // 0xee6a10(health): +0x1f0 = now
  virtual void ClearStagger() = 0;                     // health +0x1f8 = 0
  virtual Vec3 NormalVelocity() = 0;                   // 0x1137ac0(mover +0x2bc, &v, 0, 1)
  virtual uint32_t StateClass() = 0;                   // 0x36743d0([tm+0x50], 0): the current state's ClassInfo
  virtual bool StateIsA(uint32_t cls, uint32_t base) = 0;  // ClassInfo_IsA 0x29ba530
  // 0x16ed3a0(actor id, &out, 0x14, -1): the synced attacker that holds the hero (none on the host).
  virtual bool SyncedAttacker() = 0;
  virtual const void* Entity(uint32_t handle) = 0;     // 0x28a8970(&handle)
  virtual Vec3 EntityPos(const void* e) = 0;           // 0x378800(e)
  virtual bool EntityEnviroInteract(const void* e) = 0;  // its EnviroInteractBase (0xaeadbc0) component
  virtual bool EntityTrainCar(const void* e) = 0;      // its TrainCar (0xba103f0) component
  virtual Vec3 TrackerUp() = 0;                        // [cache+0x250] +0x64 (TM +0x7d0 bit 20)
  // 0x3426610(out, size, packet, hash): the packet's custom data entry `hash`, `size` bytes.
  virtual bool CustomData(uint32_t hash, void* out, uint32_t size) = 0;
  // 0x3426570(obj, packet) for the DDL custom data types.
  virtual bool CustomOverride(CustomOverrideHeroReact* out) = 0;
  virtual bool CustomAirHang(CustomDamagedAirHang* out) = 0;
  virtual bool CustomStuckToAttacker() = 0;
  virtual bool CustomThrowTarget() = 0;
  virtual bool CustomKnockdownTarget() = 0;
  // TM vf+0x160 0x1108820(attacker, &dir, level): the auto dodge (an attacker with HeroAutoDodgeDamage).
  virtual bool AutoDodge(const void* attacker, const Vec3& dir, int32_t level) = 0;
  virtual bool MacroActive() = 0;                      // 0xf1bb20([cache+0xa8], -1)
  virtual int8_t ElevationIndex() = 0;                 // 0x30bcfd0(*0x9e9ba70, 0x28cc260([cache+0x50], 0x6341694))
  virtual bool Coop() = 0;                             // 0x344f670(): no cooldowns
  virtual uint64_t Handle(const void* e) = 0;          // 0x34d2b10(&h, e)
  virtual uint32_t WebF1f0() = 0;                      // 0xfb9650([cache+0x1f0])
  virtual bool RequestHitReact(const HitReactRequest& r) = 0;     // [tm+0x50] vf+0x50(0xb231600, &r)
  virtual bool RequestAirHitReact(const AirHitReactBytes& r) = 0;  // [tm+0x50] vf+0x50(0xb242c00, &r)
  // The crawl: WallCrawlSplineHitReact / WallCrawlVentHitReact (not hosted), WallCrawlHitReact (0xb25a7d0 with
  // 0x13e61a0's data, +0x54 the level), and the crawl's release TM vf+0x5a0 0x1126250(1, 0, 0).
  virtual bool EnvironmentVentVolume() = 0;            // [cache+0x2f8] 0x33ddbe0(env, WallCrawlHitReactVolume)
  virtual bool RequestWallCrawlHitReact(int8_t level) = 0;
  virtual bool WallRelease() = 0;
};

// 0x1115bc0. True when a reaction was requested.
bool TransitionHitReact(TransitionManager& tm, const HitReactWorld& w, HitReactEnv& env);

// 0x11c8970(&out, &tag, dir, forward): the hit's direction and its kDirection tag: forward within 45 degrees (dot
// >= 0.707) South with dir, behind North with -dir, else East / West (by the y of forward x dir) with dir and -dir
// turned 90 degrees (0x3128d80).
Vec3 HitDirectionTag(const Vec3& dir, const Vec3& forward, uint32_t* tag);

}  // namespace msm2::state
