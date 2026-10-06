// HeroStateMeleeAir processor OnEnter vf11 0x1242f30 (the processor is a HeroStateJump processor, 0x4e8 bytes, with the
// MeleeAir fields from +0x498) and the post callback it registers, 0x1244140. HeroStateJump_OnEnter 0x12db620 and the
// melee manager's move start 0x10b87a0 are env calls (ported as state::JumpOnEnter with kHeroStateMeleeAir and
// melee::StartMove). Notes: docs/re/melee-start.md.
#pragma once
#include <cstddef>
#include <cstdint>
#include <vector>

#include "msm2/math.h"
#include "msm2/wam_user.h"

namespace msm2::state {

// The processor's MeleeAir fields (offsets in the 0x4e8-byte processor image):
//   +0x498 the SyncedAnimManagerGame component's handle (with a target)
//   +0x49c targets[2], +0x4a4 count (min(move +0x68, 2)), +0x4a8 the first target (0 without)
//   +0x4ac the move handle (request +0x9c), +0x4b0 the target space (0x28 bytes, 0x2afae80 / 0x2afa600)
//   +0x4d8 the sub-location (request +0xa4; 0 unless exactly one target), +0x4dc the variety's anim class
//   +0x4e0 -1, or the clip time 0x1248fc0 accepted, +0x4e4 bit 0 the 0x65f62a4b damage application (no request
//   +0xb6), bit 1 collision setup done, bit 2 an involved attack's target, bit 3 request +0xb5, bit 4 the target's
//   WAMTarget flag (0xfdde50), bit 5 HeroStateType +0x40, bit 6 the move stopped (vf56; kept), bit 7 kept.
// The request (MeleeAirData, 0x1243f30): +0x9c move, +0xa0 bit 0 rate 0, +0xa4 sub-location, +0xa8 direction,
// +0xb5 RateScaleToMatchIncomingSpeed, +0xb6 the WAMTarget flag, +0xb7 stance (u32, unaligned).

// SyncedAnimManagerGamePrius (the init data of the SyncedAnimManagerGame 0xb87e080 component, ctor 0x1c6c910, init
// 0x1c6c9e0): what 0x1242f30 writes into it.
struct SyncedAnimInit {
  uint32_t animClass = 0;  // +0x08 [move+0x98]+0x14
  uint32_t f20 = 0;        // +0x20 HeroStateType +0x44
  uint32_t f24 = 0;        // +0x24 HeroStateType +0x48
  bool clear28 = false;    // +0x28 set to 0 (request +0xb6)
  int32_t mode = 0;        // +0x2c 1 with the 0x65f62a4b damage application, else 7
  uint8_t f30 = 0;         // +0x30 processor +0x4e4 bit 0
  int32_t f48 = 0;         // +0x48 HeroStateType +0x4c, else 1 for an involved attack (def +0x1f2), else 2
  struct Target {
    uint32_t target, anim, subLocation;  // 0x369cf80(init, target, [move+0x98]+0x24, processor +0x4d8)
  };
  std::vector<Target> targets;
};

class MeleeAirEnterEnv {
 public:
  virtual ~MeleeAirEnterEnv() = default;
  virtual const uint8_t* MoveOf(uint32_t handle) = 0;   // 0xfbe2c0
  virtual uint64_t Actor(uint32_t handle) = 0;          // 0x28a8970 (0 none)
  virtual const uint8_t* Transform(uint64_t actor) = 0; // [actor], null without
  virtual uint64_t HeroActor() = 0;                     // processor +0x10
  virtual uint32_t HeroHandle() = 0;                    // 0x29ba730(processor)
  virtual Vec3 HeroPosition() = 0;                      // Driver_ActorPosition 0x29ba760(processor)
  virtual bool IsA(const void* object, uint32_t typeHash) = 0;  // the def image's object vf+0x40(hash)
  // 0x2afae80(proc+0x4b0, transform, identity 0xa019980, 0) / 0x2afa600(proc+0x4b0, transform, sub, "", "").
  virtual void TargetSpace(uint8_t* space, const uint8_t* transform) = 0;
  virtual void TargetSpaceSub(uint8_t* space, const uint8_t* transform, uint32_t subLocation) = 0;
  // The hero's anim component [cache+0x50].
  virtual void AnimReset(uint32_t layer) = 0;           // 0x28cb150(anim, layer)
  virtual uint32_t& AnimFlags() = 0;                    // anim +0x74
  virtual void AnimRate(float rate, uint32_t layer) = 0;  // 0x28ce590(anim, rate, layer)
  virtual uint32_t AnimHandle() = 0;                    // Handle_Get(anim+0x70, 0)
  virtual uint64_t AnimAsset(uint32_t handle) = 0;      // 0x28b6720(0xba9da60, handle)
  virtual void ConfigBegin(uint64_t asset) = 0;         // EntityConfig_Begin 0x3256630(cfg, actor, asset, 0, 1e30)
  virtual float ConfigFloat(uint32_t hash) = 0;         // EntityConfig_Float 0x3256e90(cfg, hash)
  virtual float AnimLength() = 0;                       // 0x28cc330(anim, 0): the clip's +0x400
  // HeroWAMUser [cache+0x1f0].
  virtual wamuser::HeroWAMUser& User() = 0;
  virtual void UserStance(uint32_t stance) = 0;         // 0xfbb0a0(user, stance)
  // 0xfbb590(user, target actor, &request+0xa8, move, noStance).
  virtual void UserAttack(uint64_t target, const uint8_t* dir, uint32_t move, bool noStance) = 0;
  virtual void JumpOnEnter() = 0;                       // HeroStateJump_OnEnter 0x12db620(processor, request)
  // 0x3674330([proc+0x48], 0) non-null and ClassInfo_IsA HeroStateWebRushToMelee 0xb23f8f0.
  virtual bool FromWebRush() = 0;
  virtual bool RateScale(uint64_t target, float time, const uint8_t* space) = 0;  // 0x1248fc0(hero, target, time, space)
  virtual void MoveDataFlag(uint32_t bits) = 0;         // 0x35206b0(hero, bits): CVCMoveData +0xa0 |= bits
  virtual void CollisionScale(float v) = 0;             // 0x3520520(hero, v): CVCCollData +0x1bc / CVCMoveData +0x9c
  virtual void IgnoreTarget(uint64_t target) = 0;       // 0x351f9a0(hero, target) (0: nothing)
  virtual void IgnoreTargetAll(uint64_t target) = 0;    // 0x351fa10(hero, target) (0: nothing)
  // BotStateKnockUpCommunicator 0xae3caf0 on the target (added by 0x28a42c0 when missing): 0x848f20.
  virtual void TargetKnockUp(uint64_t target) = 0;
  virtual void PostJumpToAir() = 0;                     // 0x2a3eea0(.., 0xdefc3ae9, hero, none, 0, .., a9 1)
  virtual void Cache228Move(uint32_t move, uint32_t self) = 0;           // 0x10536a0([cache+0x228], move, proc+0x1c)
  virtual void Cache228NoTarget(uint32_t self, bool notTargetless) = 0;  // 0x1053560([cache+0x228], proc+0x1c, ..)
  virtual bool TargetWamFlag(uint64_t target) = 0;      // WAMTarget 0xb2173d0: 0xfdde50; false without
  // 0x28a42c0(hero, SyncedAnimManagerGame 0xb87e080, init): the component's handle (+0x1c).
  virtual uint32_t SyncedAnimCreate(const SyncedAnimInit& init) = 0;
  virtual void SyncedAnimUser(const uint8_t* list, uint32_t count) = 0;  // 0xfb9900(user, component, list, count)
  virtual void SyncedAnimHero(uint32_t hero) = 0;       // 0x369cc80(component, hero)
  virtual void SyncedAnimAction(uint32_t name) = 0;     // 0x16ed1a0(component, name): +0xc98
  virtual void SyncedAnimAirCombo(uint32_t hero) = 0;   // 0x369e3f0(component, hero)
  virtual void MeleeStart(uint32_t move, uint32_t flags) = 0;  // 0x10b87a0([cache+0x178], move, flags)
  virtual void DodgeStart(uint32_t target, const Vec3& dir) = 0;  // HeroDodgeManager_Start([cache+0x168], 0xe, target, &dir, 1)
  virtual void ImpactWindow() = 0;                      // AnimImpactEventManager 0xae905c0: 0xaf7d50(c, 1); none: nothing
  virtual void RegisterCallback() = 0;                  // 0x29b9ef0(processor, {0x1244140, 0..}): MeleeAirCallback
  // 0x1244140's call: 0x369e170(0x29bd7b0(proc+0x498), hero); nothing when the handle does not resolve.
  virtual void SyncedAnimFinisher(uint32_t component, uint32_t hero) = 0;
};

// 0x1242f30(processor, request).
void MeleeAirEnter(uint8_t* proc, const uint8_t* request, MeleeAirEnterEnv& e);
// 0x1244140(processor): the post callback.
void MeleeAirCallback(const uint8_t* proc, MeleeAirEnterEnv& e);

}  // namespace msm2::state
