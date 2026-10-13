// HeroEmoteManager's passive state (ClassInfo 0xb220580, [cache+0x2e8]'s neighbour of the avoid list): the hero is "passive" while people he steers around are near,
// he stands on the ground out of combat and no enemy is close; the manager then holds ability lock 3 (set 2), which HTM +0x170 0x1108b50 tests through TM +0x7c0
// bit 3: the X press is no melee attack (MSM2 plays an emote on it instead, 0x1091f40). Two component batches: 0x1090400 -> 0x1092690 (the passive word from the
// avoid list, the combat tracker and the mover, then the emote prompt's timer) and 0x1090480 -> 0x1090660 (the enemy halos, then the lock).
// docs/log/claude-combatfix.md "Row 20".
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"

namespace msm2::emote {

struct EmoteManager {
  uint8_t pad0[0xf0];
  float promptTime;  // +0xf0 the seconds the emote prompt has been allowed (0 when it is not)
  uint8_t prompt;    // +0xf4 the emote prompt is allowed this frame
  uint8_t locked;    // +0xf5 ability lock 3 is held (the passive word as the lock last saw it)
  uint8_t passive;   // +0xf6
  uint8_t padf7;
};
static_assert(offsetof(EmoteManager, promptTime) == 0xf0 && offsetof(EmoteManager, passive) == 0xf6 && sizeof(EmoteManager) == 0xf8);

constexpr uint32_t kPassiveLock = 3, kPassiveLockSet = 2;
constexpr float kHaloFar = 10.0f;    // .rdata 0x52f9bec: an enemy this near ends the passive state
constexpr float kHaloNear = 2.0f;    // .rdata 0x52f9598: the melee halo's radius
constexpr float kAheadDot = 0x1.333334p-2f;  // .rdata 0x52f7dec 0.3: "ahead" of the stick or the facing

struct PassiveEnv {
  virtual ~PassiveEnv() = default;
  // ---- 0x1092690
  virtual int32_t AvoidCount() = 0;          // [[cache+0x2c0]+0x184]: the avoid list's entries
  virtual bool CombatState(int8_t* s) = 0;   // [cache+0x148] CombatTracker +0x48; false without the tracker
  virtual int32_t MoverMode() = 0;           // MoverStandard [cache+0xf8] vf18 0x350ec00 (0 standing)
  virtual int32_t EmoteCount() = 0;          // [[mgr+0x48]+0xdc0]: the emote list of the manager's config
  virtual uint32_t GraphTag() = 0;           // 0x28cc260([cache+0x50], 0x6341694)
  virtual bool HasCharacter() = 0;           // [cache+0x78]
  virtual bool CharacterIs(uint32_t hash) = 0;  // 0x1069890([cache+0x78], hash)
  virtual uint64_t CurrentState() = 0;       // 0x11377b0(TM): the current hero state's class, 0 none
  virtual bool StateIsA(uint64_t cls, uint32_t classInfo) = 0;  // ClassInfo_IsA 0x29ba530(cls, .data classInfo)
  virtual uint64_t WeaponState() = 0;        // 0x36743d0([[cache+0xd0]+0x8e0], 0): the weapon state's class, 0 none
  virtual bool RunFlag17e() = 0;             // 0x36743a0([TM+0x50], 0) +0x17e (asked when the current state is HeroStateRun)
  virtual bool HasTm() = 0;                  // [cache+0xb8]
  virtual uint32_t TmF7d0() = 0;             // TM +0x7d0
  virtual void EmotePick() = 0;              // 0x1092950: the next emotes of the list (the function's tail call)
  // ---- 0x1090660
  virtual bool HasHalo() = 0;                // [cache+0x2c8]
  virtual uint64_t HaloA() = 0;              // 0x29bd7b0(halo +0x1ac): the enemies' halo, 0 none
  virtual uint64_t HaloB() = 0;              // 0x29bd7b0(halo +0x1b0): the melee targets' halo, 0 none
  virtual bool HaloAny(uint64_t halo, float radius) = 0;  // 0x347fab0(halo, &out, radius, 0, 0)
  virtual Vec3 Forward() = 0;                // the actor transform's row 2 (.data 0xa019980's without a transform)
  virtual float StickAmount() = 0;           // 0x1136cb0(TM)
  virtual Vec3 StickDirection() = 0;         // 0x1136c70(TM)
  // HeroEnemyHalo_Query 0x347f8b0(halo, &count, radius, 0, 0, out, 32): the actors, at most 32; returns their number.
  virtual uint32_t HaloQuery(uint64_t halo, float radius, uint64_t out[32]) = 0;
  virtual bool ActorLive(uint64_t actor) = 0;  // 0x34711b0(the actor's handle)
  virtual bool HeroPosition(Vec3* p) = 0;    // the hero's transform +0x30; false without a transform
  virtual bool ActorPosition(uint64_t actor, Vec3* p) = 0;  // the actor's transform +0x30; false without
  virtual void LockAdd(uint32_t index, uint32_t set, float time) = 0;  // HeroAbilityLock [cache+0x60] vf10 0x33cf040
  virtual void LockRelease(uint32_t index, uint32_t set) = 0;          // vf11 0x33cf200
};

// 0x1092690(mgr, dt): dt is the batch's time step times the component's +0x18.
void PassiveStart(EmoteManager& m, float dt, PassiveEnv& e);
// 0x1090660(mgr); stickMin is .data 0x99c181c (0.04).
void PassiveLock(EmoteManager& m, float stickMin, PassiveEnv& e);

}  // namespace msm2::emote
