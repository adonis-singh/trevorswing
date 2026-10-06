// Dodge to wall: the traversal targeting's wall probes (HeroTraversalTargeting +0x14b60 and +0x14d10, "DodgeToWall
// collision" in the exe's query names) and TM +0xd0 TransitionDodgeToWall 0x11050c0, which requests
// HeroStateDodgeToWall (0xb244c70) at the best probed wall. Block +0x14d10 is armed while targeting +0x1503e is set
// (HeroStateMeleeTweakSync vf21 0x12565b0 sets it for the swing kick, its OnExit 0x1256430 clears it). Per frame:
// 0x1151b60 evaluates the last frame's verification probes (0x114d8f0), arms the block from the hero's velocity
// (0x1142eb0) and issues 18 sweeps along it (0x114a9b0); 0x11520c0 turns their wall hits into candidates and issues
// 4 verification probes per candidate (0x114add0). docs/re/abilities/swing-kick.md "Dodge to wall".
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::state {

// HeroTraversalTargeting +0x14b60 / +0x14d10 (0x1b0 bytes).
struct DodgeWallBlock {
  Vec3 dir;            // +0x00 unit probe direction (0x1142eb0)
  Vec3 pos[6];         // +0x0c candidate wall hit positions
  uint32_t id[6];      // +0x54 their hit entity ids ((u16 +8 & 0x7ff) << 20 | (+0xc & 0xfffff)), 0 without one
  Vec3 normal[6];      // +0x6c their hit normals
  int32_t material[6]; // +0xb4 their hits' +0x38 (0x2bf18c0, sign-extended)
  float range;         // +0xcc probe length
  float angle;         // +0xd0 fan half angle (degrees)
  float raise;         // +0xd4 height of the upper fan row (0.75)
  float maxDot;        // +0xd8 wall normal . dir (XZ) at most this
  uint32_t count;      // +0xdc candidates
  uint32_t fan[18];    // +0xe0 0x114a9b0's sweeps
  uint32_t verify[24]; // +0x128 0x114add0's probes, 4 per candidate
  uint32_t selId;      // +0x188 the best candidate: entity id
  Vec3 selPos;         // +0x18c its wall point (on the probe line from the hero, or the hit)
  Vec3 selNormal;      // +0x198 its normal
  int32_t selMaterial; // +0x1a4
  uint32_t stamp;      // +0x1a8 the frame time (.data 0xc10e708 bits) of the last evaluation
  uint8_t flags;       // +0x1ac bit 0 a candidate needs its centre sweep (arm's +0x14ee4), 1 armed (the actor
                       // check 0xb0e430, else 0xb0e410), 2 a candidate passed, 3 armed this frame
  uint8_t pad1ad[3];
};
static_assert(offsetof(DodgeWallBlock, id) == 0x54 && offsetof(DodgeWallBlock, normal) == 0x6c &&
              offsetof(DodgeWallBlock, material) == 0xb4 && offsetof(DodgeWallBlock, range) == 0xcc &&
              offsetof(DodgeWallBlock, count) == 0xdc && offsetof(DodgeWallBlock, fan) == 0xe0 &&
              offsetof(DodgeWallBlock, verify) == 0x128 && offsetof(DodgeWallBlock, selId) == 0x188 &&
              offsetof(DodgeWallBlock, selNormal) == 0x198 && offsetof(DodgeWallBlock, stamp) == 0x1a8 &&
              offsetof(DodgeWallBlock, flags) == 0x1ac && sizeof(DodgeWallBlock) == 0x1b0);

// HeroTraversalTargeting +0x14ec0..+0x14ee7: what the arming state asks for (vf21 0x12565b0 writes zero / -1: the
// defaults below).
struct DodgeWallConfig {
  Vec3 dir;          // +0x14ec0 all zero (or NaN): the hero velocity (targeting +0x148)
  float maxRange;    // +0x14ecc > 0, else 2.0
  float baseRange;   // +0x14ed0 > 0, else 0.25
  float maxAngle;    // +0x14ed4 > 0: maxDot = Cos((180 - it) deg), else -0.5
  float angle;       // +0x14ed8 > 0, else 10
  float minSpeed;    // +0x14edc >= 0, else 3.0 (targeting +0x178 below it: not armed)
  float lookAhead;   // +0x14ee0 > 0, else 2 * State_Dt 0x29ba820(targeting)
  uint8_t flag0;     // +0x14ee4 bit 0 -> block flags bit 0
  uint8_t pad[3];
};
static_assert(sizeof(DodgeWallConfig) == 0x28);

// HeroAirDodgeToWallData (HeroDodgeConfig +0x10f8 AirDodgeToWallData, +0x1118 JumpDodgeToWallData; defaults vf10
// 0x1f1e030: 10, 4, 2, 0, 20, 3).
struct DodgeToWallRange {
  float maxRange;          // +0x08 MaxRange
  float initialExtra;      // +0x0c InitialExtraRange
  float finalExtra;        // +0x10 FinalExtraRange
  float lookAhead;         // +0x14 LookAheadTime
  float maxAngle;          // +0x18 MaxAngleDeviation
  float minSpeed;          // +0x1c MinSpeed
};

// The targeting words the probes read: the hero matrix's up row (+0x64) and position (+0x84), the velocity (+0x148)
// and speed (+0x178) of the context snapshot.
struct DodgeWallHero {
  Vec3 up, pos, vel;
  float speed;
};

// A collision hit (Coll_GetResult hit 0, 0x40 bytes).
struct DodgeWallHit {
  float fraction;   // +0x00 0x2bf1a80
  uint32_t flags;   // +0x04 0x2bf1880 (bit 0: solid)
  uint32_t entity;  // +0x08 (24 bits + table tag)
  Vec3 normal;      // +0x0c 0x2bf1960
  Vec3 pos;         // +0x18 0x2bf1a40
  uint8_t pad24[0x38 - 0x24];
  int16_t material; // +0x38 0x2bf18c0
  uint8_t pad3a[6];
};
static_assert(offsetof(DodgeWallHit, normal) == 0xc && offsetof(DodgeWallHit, pos) == 0x18 &&
              offsetof(DodgeWallHit, material) == 0x38 && sizeof(DodgeWallHit) == 0x40);

struct DodgeWallEnv {
  // Coll_GetResult 0x2beea10(&handle): the first hit, null without one; consumes the handle.
  virtual const DodgeWallHit* Result(uint32_t* handle) = 0;
  // Coll_IssueSweep 0x2c00900 / Coll_IssueRay 0x2c006d0 (the hero's query filter, type byte, query name).
  virtual uint32_t Sweep(const Vec3& from, const Vec3& to, float radius, uint8_t type) = 0;
  virtual uint32_t Ray(const Vec3& from, const Vec3& to, uint8_t type) = 0;
  // 0x2bf1720(hit, 0): the hit entity's actor, 0 without one.
  virtual uint64_t HitActor(const DodgeWallHit& h) = 0;
  // Actor_FindComponent 0x29bd860 / 0x29bea20 by ClassInfo: 0xc225640 present; 0xbe27550's u16 +0x3d6, -1 without
  // the component; 0xae918a0 present.
  virtual bool ActorHasC225640(uint64_t actor) = 0;
  virtual int32_t ActorBe27550Type(uint64_t actor) = 0;
  virtual bool ActorHasAe918a0(uint64_t actor) = 0;
  virtual bool Ae918a0B0e430(uint64_t actor) = 0;  // 0xb0e430 on that component
  virtual bool Ae918a0B0e410(uint64_t actor) = 0;  // 0xb0e410 on that component
  virtual uint32_t ActorId(uint64_t actor) = 0;    // (u16 +8 & 0x7ff) << 20 | (+0xc & 0xfffff)
};

// 0x114d8f0(targeting, block): once per frame time `stamp` (.data 0xc10e708 bits), the best candidate whose 4
// verification probes pass.
void DodgeWallEvaluate(DodgeWallBlock& b, const DodgeWallHero& h, uint32_t stamp, DodgeWallEnv& env);
// 0x1142eb0(targeting): arms block +0x14d10 from the config while `armed` (targeting +0x1503e). stateDt:
// 0x29ba820(targeting), the game dt times the targeting's time scale +0x18.
void DodgeWallArm(DodgeWallBlock& b, const DodgeWallConfig& c, bool armed, const DodgeWallHero& h, float stateDt);
// 0x1151b60 0x1151d9a..0x1151e3e: block +0x14b60 armed for this frame by the dodge button (HeroButtonCache_Pressed
// 0x1056720(0x5f911068, 1.0, 0, 1) or the queued input 0x11382a0): along dir (the targeting stick +0x184 when its
// magnitude +0x1d8 is above 0.05, else HeroDodgeManager 0x1087220's hint), range HeroDodgeConfig DodgeToWallData
// MaxRange (+0x10f0), fan 10 deg, raise 0.5, maxDot -0.2.
void DodgeWallButtonArm(DodgeWallBlock& b, bool pressed, const Vec3& dir, float range);
// 0x114a9b0(targeting, filterA, filterB, block): the 18 fan sweeps of an armed block.
void DodgeWallIssue(DodgeWallBlock& b, const DodgeWallHero& h, DodgeWallEnv& env);
// 0x114add0(targeting, ..., block): the candidates from the fan's hits and their verification probes.
void DodgeWallCandidates(DodgeWallBlock& b, DodgeWallEnv& env);
// 0x1148660(targeting): block +0x14d10 after DodgeWallEvaluate, when a candidate passed.
const DodgeWallBlock* DodgeWallTarget(DodgeWallBlock& b, const DodgeWallHero& h, uint32_t stamp, DodgeWallEnv& env);

// HeroStateDodgeToWall transition data (0x12cfc60: base 0x119e0f0, size 0x54).
#pragma pack(push, 1)
struct DodgeToWallData {
  uint8_t base[0x24];  // +0x00 type id u32 .data 0xb244cec, +0x04 0x54
  Vec3 pos;            // +0x24 the wall point
  Vec3 normal;         // +0x30 the wall normal, XZ unit (y 0)
  uint64_t handle;     // +0x3c 0x34d2ae0(&id): the wall entity's handle
  uint32_t id;         // +0x44 the wall entity id
  uint32_t stance;     // +0x48 0xfb9650([cache+0x1f0]) (constructor 0x28320e0e)
  int32_t material;    // +0x4c (constructor -1)
  uint8_t f50;         // +0x50 1 (constructor 0)
  uint8_t pad51[3];
};
#pragma pack(pop)
static_assert(offsetof(DodgeToWallData, pos) == 0x24 && offsetof(DodgeToWallData, handle) == 0x3c &&
              offsetof(DodgeToWallData, stance) == 0x48 && sizeof(DodgeToWallData) == 0x54);

struct DodgeToWallEnv {
  virtual bool TrackerTarget() = 0;  // [cache+0x250] non-null and 0xf310a0 on it
  virtual const DodgeWallBlock* Target() = 0;  // 0x1148660([cache+0x258])
  virtual const DodgeWallBlock* ButtonTarget() = 0;  // 0x1148620([cache+0x258]): block +0x14b60
  virtual uint32_t Stance() = 0;     // 0xfb9650([cache+0x1f0])
  virtual uint64_t Handle(uint32_t id) = 0;  // 0x34d2ae0(&out, &id)
  virtual bool Request(const DodgeToWallData& d) = 0;  // HeroState_RequestTransition([tm+0x50] vf+0x50, 0xb244c70)
};
// TM +0xd0 TransitionDodgeToWall 0x11050c0: nothing while TM +0x7c0 bit 12 or 10, or with a tracker target.
bool TransitionDodgeToWall(uint32_t tm7c0, uint32_t typeId, DodgeToWallEnv& env);
// TM +0xd8 0x1105280(tm, flags): the dodge button's wall (block +0x14b60): nothing with flags bit 7, TM +0x7c0 bit 12
// or 10, the stick (+0x7d4) at most 0.01 (NaN goes on), or a tracker target. The data's normal goes through Normalize 0x38a3d0 and
// its +0x50 stays 0.
bool TransitionDodgeWallButton(uint32_t tm7c0, float stick, uint8_t flags, uint32_t typeId, DodgeToWallEnv& env);

}  // namespace msm2::state
