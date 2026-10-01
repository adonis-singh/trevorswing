// HeroStateTraversalDodgeLocal (vtable 0x5463180) driver overrides outside the air motion
// (docs/re/abilities/traversal-dodge.md); the motion overrides are AirMotionDodge in state_air_motion.h.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/state_air.h"
#include "msm2/state_air_motion.h"
#include "msm2/state_direction.h"
#include "msm2/zip_manager.h"

namespace msm2::state {

// The overrides of the AirExitEnv slots +0xd0 and +0xe8.
struct DodgeExitCalls {
  virtual bool AnimDone() = 0;      // 0x3673dc0(this, 0)
  virtual float JumpGravity() = 0;  // 0xf2fcf0(actor)
  virtual bool JumpVf26() = 0;      // JumpLocal vf26 0x12e9dc0
  virtual bool JumpVf29() = 0;      // JumpLocal vf29 0x12ea620
};
// vf26 0x13889a0.
bool DodgeVf26(DodgeExitCalls& c);
// vf29 0x1388970: +0x250 = jump gravity, +0x373 = 1, then JumpLocal vf29.
bool DodgeVf29(JumpLocal& d, DodgeExitCalls& c);
// vf50 0x1388550, the velocity JumpVf29 hands to the Fall: JumpLocal vf50 0x12ed3b0 minus 0.5 x +0x3c0.
Vec3 DodgeVf50(const Vec3& jumpVelocity, const DodgeTail& t);

struct DodgeEnterCalls {
  virtual void JumpOnEnter() = 0;                // 0x12e82d0(this, request)
  virtual void TrackerFallMode0() = 0;           // 0xf329f0([cache+0x250], 0, 0, 0)
  virtual zip::WebZipManager& ZipManager() = 0;  // [cache+0x260] +0x48
};
// OnEnter 0x1388420: JumpLocal OnEnter, then the tail from the request's +0xa4..+0xc3, +0x3c0..+0x3cb = 0,
// +0x3cc = 0, +0x3cd = 1, +0x362 = 1 (no start phase), fall mode 0, ManagerDodge.
void DodgeOnEnter(uint8_t& f362, DodgeTail& t, const uint8_t* request, DodgeEnterCalls& c);

struct DodgeLeaveCalls {
  virtual void JumpOnExit() = 0;              // 0x12e8050(this, next)
  virtual void CameraHintClear() = 0;         // with a camera [cache+0x108]: +0x14c..+0x158 = 0
  virtual void HunterVelocityOverride() = 0;  // with a SwingPointHunter [cache+0x280]: 0xf41820, +0xfa84 = 1
};
// OnExit 0x13884f0.
void DodgeOnExit(DodgeLeaveCalls& c);

// ---- Processor HeroStateTraversalDodge (vtable 0x5462fd0; HeroStateJump's 0x498 bytes, then the tail) ----

// HeroTraversalDodgeData (vtable 0x57da5f8, class hash 0xc5043bf2).
struct DodgeData {
  uint8_t pad0[0x10];
  float modA, modB;  // +0x10, +0x14 the damage modifier's arguments
};

struct DodgeProcTail {
  uint64_t data;      // +0x498 DodgeData from 0x1086810
  uint32_t modifier;  // +0x4a0 damage modifier component handle
  uint32_t entity;    // +0x4a4 the request's entity, ignored by the actor's collision during the dodge
  Vec3 dir;           // +0x4a8 the request's direction
};
static_assert(sizeof(DodgeProcTail) == 0x4b8 - 0x498 && offsetof(DodgeProcTail, dir) == 0x10);

constexpr uint32_t kDodgeType = 9;  // vf39 0x1388130

struct DodgeProcCalls {
  virtual Mat3 ActorRows() = 0;                         // rows of [[this+0x10]] (0xa019980 without a transform)
  virtual void SetTag(uint32_t var, uint32_t tag) = 0;  // 0x28ce990([cache+0x50], var, tag)
  virtual void JumpOnEnter() = 0;                       // HeroStateJump OnEnter 0x12db620(this, request)
  virtual uint64_t DodgeDataOf(uint8_t type) = 0;       // 0x1086810([cache+0x168], type)
  virtual void MacroSet(uint32_t bits) = 0;             // [cache+0xa8] vf +0x50
  virtual void ProcFlags(uint32_t flags) = 0;           // HeroState_SetProcFlags 0x119e120
  virtual uint32_t DamageModifier(float a, float b, float duration) = 0;  // 0xbdd8d0(actor, a, b, duration) +0x1c
  virtual uint32_t HandleId(const uint8_t* handle) = 0;  // 0x34d2e50
  virtual bool EntityExists(uint32_t handle) = 0;       // 0x28a8970(&handle) != null
  virtual bool CollisionObject() = 0;                   // 0x2be4170(actor) != null
  virtual void Ignore(uint32_t handle) = 0;             // 0x2bd6dd0(collision object, handle)
  virtual bool HasGraph() = 0;                          // [cache+0x50] != null
  // The graph's layer instance (Handle_Get 0x28d2480(graph+0x70), EntityRegistry_Lookup 0x28b6720(0xba9da60));
  // with one, 0x28daca0(inst, var, 1).
  virtual void PinTag(uint32_t var) = 0;
  virtual void Sound(uint32_t hash) = 0;                // 0x2a3eea0(0xbb51c20, hash, 0x29ba730(this))
};
// OnEnter 0x1387e10. f458 is HeroStateJump's +0x458; request is the transition data (+0x91 type, +0x9c entity
// handle, +0xa4 direction).
void DodgeProcOnEnter(uint32_t& f458, DodgeProcTail& t, const uint8_t* request, DodgeProcCalls& c);

struct DodgeProcExitCalls {
  virtual void JumpOnExit() = 0;                        // HeroStateJump OnExit 0x12dc930
  virtual void Release(uint32_t handle) = 0;            // 0x29bd7b0(&handle); found: 0x29ba570(component, 0)
  virtual bool HasDodgeManager() = 0;                   // [cache+0x168] != null
  virtual void DodgeContinue() = 0;                     // HeroDodgeManager_Continue 0x1089220
  virtual bool HasMacro() = 0;                          // [cache+0xa8] != null
  virtual void MacroClear(uint32_t bits) = 0;           // [cache+0xa8] vf +0x58
  virtual bool CollisionObject() = 0;                   // 0x2be4170(actor) != null
  virtual bool EntityExists(uint32_t handle) = 0;       // 0x28a8970(&handle) != null
  virtual void Unignore(uint32_t handle) = 0;           // 0x2bd7490(collision object, handle)
  virtual bool HasRope() = 0;                           // [cache+0x2e8] != null
  virtual void ExitChannel(uint32_t a, uint32_t b) = 0;  // 0xab2650([cache+0x2e8], a, b)
  virtual void Sound(uint32_t hash) = 0;                // 0x2a3eea0(0xbb51c20, hash, 0x29ba730(this))
};
// OnExit 0x1387ff0.
void DodgeProcOnExit(const DodgeProcTail& t, DodgeProcExitCalls& c);

struct DodgeStartCalls {
  virtual uint32_t DodgeManagerActive() = 0;               // [[cache+0x168]+0x1d30]
  virtual void DodgeStart(uint32_t type, const Vec3& dir) = 0;  // HeroDodgeManager_Start 0x1088d40(mgr, type, 0, &dir, 1)
};
// vf37 0x1388160 (vf39 is kDodgeType).
void DodgeProcStart(const DodgeProcTail& t, DodgeStartCalls& c);

struct DodgeRateCalls {
  virtual void SetGraphSpeed(float s) = 0;  // 0x28ce590([cache+0x50], s, 0)
};
// vf30 0x1388140, HeroStateJump's per-frame anim rate (Fall: FallVf30): always 1.
void DodgeProcRate(DodgeRateCalls& c);

}  // namespace msm2::state
