// The hero's wall impact during an air reaction: HeroTransitionManager vf208 TransitionWallFlop 0x112cdc0 (+0x680),
// which HeroStateAirHitReactLocal's vf12 0x12c1cf0 tries every frame, requesting HeroStateWallFlop (ClassInfo
// 0xb24bc50) when the mover's body touched a wall (contact normal |y| <= 0.3) while flying into it (the horizontal
// move against the normal, dot <= -0.5) at 5 m/s or more. RE notes: docs/re/hit-react.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/mover.h"
#include "msm2/state.h"

namespace msm2::state {

// HeroStateWallFlop transition data (0x133f110 on 0x119e0f0, 0x48 bytes).
#pragma pack(push, 1)
struct WallFlopRequest {
  uint32_t typeId;       // +0x00 global 0xb24bccc
  uint8_t size;          // +0x04 0x48
  uint8_t base05[0x1f];  // +0x05 TransitionData base: zero, except +0x1d..+0x20 and +0x23 not written
  Vec3 pos;              // +0x24 the contact point's x, z at the hero's height (TM +0x714)
  Vec3 normal;           // +0x30 the contact normal (constructor: 0, 0, 1)
  uint8_t handle[8];     // +0x3c EntityHandle of the AirHitReact's attacker id (null)
  float c6;              // +0x44 the AirHitReact's custom value (constructor -1)
};
#pragma pack(pop)
static_assert(offsetof(WallFlopRequest, pos) == 0x24 && offsetof(WallFlopRequest, normal) == 0x30 &&
              offsetof(WallFlopRequest, handle) == 0x3c && offsetof(WallFlopRequest, c6) == 0x44 &&
              sizeof(WallFlopRequest) == 0x48);
// 0x133f110: the defaults.
WallFlopRequest WallFlopRequestBase(uint32_t typeId);

struct WallFlopEnv {
  virtual uint64_t Handle(uint32_t id) = 0;               // 0x34d2ae0(&out, &id): EntityHandle of the id's entity
  virtual bool Request(const WallFlopRequest& r) = 0;     // [tm+0x50] vf+0x50(0xb24bc50, &r)
};
// 0x112cdc0(tm, handle, c6) on the mover [cache+0xf8]. typeId: global 0xb24bccc.
bool TransitionWallFlop(const TransitionManager& tm, const mover::MoverStandard& m, uint32_t handle, float c6,
                        uint32_t typeId, WallFlopEnv& env);

// ---- HeroStateWallFlop (processor, ClassInfo 0xb24bc50, 0x148 bytes) and HeroStateWallFlopLocal (driver, 0xb24bd40,
// 0x158 bytes). The processor plays the wall flop clip 0x23d87c8d (kDirection north when the hero faces into the
// wall, else south), carries the hero onto the contact point (0.4 m out along the wall normal) at the approach speed
// until the clip's AnimScaleTranslationOffEvent (half the clip without one), then pushes him off the wall at 4.5 m/s
// slowing at 20 m/s^2; the driver shakes the camera, points the wall hunter at the wall and falls (TM +0xb0) once
// the clip ends, with the velocity off the wall clamped to 2..3 m/s.
//   processor: OnEnter vf11 0x133ea40, OnExit vf13 0x133f010, batch 0x133f2a0 (0x133f0a0: dt x +0x18 while +0x25
//              bit 0 is set and bit 1 clear).
//   driver:    OnEnter vf11 0x133f5b0, CheckTransitions vf12 0x133f7a0, OnExit vf13 0x133f760.

struct WallFlopProcTail {  // processor +0x100
  Vec3 pos;                // +0x100 request +0x24 (platform-moved by the batch)
  Vec3 normal;             // +0x10c the request normal's x, z normalised, else the actor's forward
  Vec3 forward;            // +0x118 the actor's forward at OnEnter
  Vec3 facing;             // +0x124 -normal when the hero faces into the wall (dot < 0, or unordered), else normal
  float speed;             // +0x130 max(the mover's horizontal speed, 20)
  float c6;                // +0x134 request +0x44
  float flopTime;          // +0x138 the clip's AnimScaleTranslationOffEvent time, else half its duration
  uint32_t handle;         // +0x13c id of request +0x3c (0x34d2e50)
  float push;              // +0x140 4.5, toward 0 at 20 per second after flopTime
  uint8_t pad144[4];
};
static_assert(sizeof(WallFlopProcTail) == 0x148 - 0x100 && offsetof(WallFlopProcTail, speed) == 0x30 &&
              offsetof(WallFlopProcTail, push) == 0x40);

struct WallFlopProcEnterCalls {
  virtual void StateOnEnter() = 0;                   // State_OnEnter 0x3673ab0
  virtual const Mat4& Transform() = 0;               // [actor], the identity 0xa019980 without
  virtual uint32_t HandleId(const uint8_t* handle) = 0;  // 0x34d2e50
  virtual void GraphRestart() = 0;                   // 0x28cb150([cache+0x50], 0)
  virtual void SetGraphVar(uint32_t name, uint32_t value) = 0;  // 0x28ce990([cache+0x50], name, value)
  virtual void GraphRequest(uint32_t cls) = 0;       // AnimGraph_Request 0x28c7080(graph, &h, cls, 0, -1.0, 0)
  virtual float ActorValue(uint32_t hash) = 0;       // 0x3256ed0(actor, hash, 0)
  virtual float LayerDuration() = 0;                 // 0x28cc330([cache+0x50], 0)
  virtual void MoverFlags() = 0;                     // 0x119e1c0(actor): mover +0x77c |= 0xa0
  virtual void MoverSetF5c8(float a, float b, float c) = 0;  // Mover_SetF5c8 0x3514e50
  virtual Vec3 MoverVelocity() = 0;                  // [cache+0xf8] vf+0x80(&v, 0)
  // 0x2a3eea0(0xbb51c20, HeroWallGraspStartEvent 0xaa3f038b, state id, ...) and 0x2ffd8d0(event +0x48, &m, 1): the
  // impact effect at m (BasisFromDirPos of the hero's chest point on the wall normal).
  virtual void ImpactEffect(const Mat4& m) = 0;
  virtual void MacroSet(uint32_t bits) = 0;          // [cache+0xa8] vf+0x50
  // 0x3409830(0xa053210, state id, &normal, &pos, &-normal) with damager `handle`, Type 7 (kKinetic), Amount c6,
  // KnockbackLevel 0: the wall's damage to the hero, when c6 is not below 0.
  virtual void SelfDamage(const Vec3& normal, const Vec3& pos, const Vec3& away, uint32_t handle, float c6) = 0;
};
void WallFlopProcOnEnter(WallFlopProcTail& p, const WallFlopRequest& r, WallFlopProcEnterCalls& c);

struct WallFlopProcExitCalls {
  virtual void BaseOnExit() = 0;                     // StateProcessorBase vf13 0x3674a80
  virtual void MoverFlagsClear() = 0;                // 0x119e210(actor): mover +0x77c &= ~0xa0
  virtual void MacroClear(uint32_t bits) = 0;        // [cache+0xa8] vf+0x58 when it exists
};
void WallFlopProcOnExit(WallFlopProcExitCalls& c);

struct WallFlopBatchCalls {
  virtual Vec3 ActorPosition() = 0;                  // Driver_ActorPosition 0x29ba760
  // 0x3533ae0(rider, &out, pos, &dir): the moving-surface rider's turn of a direction; 0x3533c10 of a point.
  virtual Vec3 PlatformDir(const Vec3& pos, const Vec3& dir) = 0;
  virtual Vec3 PlatformPoint(const Vec3& p) = 0;
  virtual float TimeInPhase() = 0;                   // State_TimeInPhase 0x3673d20
  virtual const Mat4& Transform() = 0;               // [actor], the identity 0xa019980 without
  virtual void HeroMove(const Vec3& disp, const Vec3& facing) = 0;  // HeroState_Move 0x119e880(this, &d, &f, 0)
  // 0x350d190(mm, &v, 1, 0.0, 1, 0), 0x350d2f0(mm, &v, 1, 0.0, 1), 0x350d030(mm, &v, 1, 0.0, 1) on [cache+0xf0]
  // (mover_lift.h WallFeet).
  virtual void WallFeet(const Vec3& v) = 0;
};
// 0x133f2a0(this, dt).
void WallFlopBatch(WallFlopProcTail& p, float dt, WallFlopBatchCalls& c);

struct WallFlopDriverTail {  // driver +0x140
  Vec3 pos;                  // +0x140 request +0x24
  Vec3 normal;               // +0x14c the request normal's x, z normalised, else the actor's forward / its z scale
};
static_assert(sizeof(WallFlopDriverTail) == 0x158 - 0x140);

struct WallFlopDriverEnterCalls {
  virtual void BaseOnEnter() = 0;                    // StateDriverBase vf11 0x3678b70
  // [actor] +0x20 (forward) and +0x78 (z scale); null without an actor.
  virtual const uint8_t* Actor() = 0;
  // HeroCameraManager [cache+0x108] vf+0xc0(&h, HeroCameraConfig +0x1c4 (ShakeWebRushLandWall's asset), "Wall Flop
  // Impact", 1, 0).
  virtual void CameraShake() = 0;
  virtual void HunterWanted(const Vec3& v) = 0;      // 0xf640c0([cache+0x288], &v)
};
void WallFlopDriverOnEnter(WallFlopDriverTail& d, const WallFlopRequest& r, WallFlopDriverEnterCalls& c);

struct WallFlopCheckCalls {
  virtual bool LayerDone() = 0;                      // 0x3673dc0(this, 0)
  virtual Vec3 MoverVelocity() = 0;                  // [cache+0xf8] vf+0x80(&v, 1)
  virtual bool Fall(const Vec3& vel) = 0;            // TM [drv+0x110] vf+0xb0 TransitionFall(&v, 1, 0)
};
// vf12 0x133f7a0: true when it left.
bool WallFlopCheck(const WallFlopDriverTail& d, WallFlopCheckCalls& c);

struct WallFlopDriverExitCalls {
  virtual void BaseLocalOnExit() = 0;                // HeroStateBaseLocal_OnExit 0x119f330
  virtual bool HasHunter() = 0;                      // [cache+0x288] != null
  virtual void HunterExit() = 0;                     // 0xf5dfe0([cache+0x288])
};
void WallFlopDriverOnExit(WallFlopDriverExitCalls& c);

}  // namespace msm2::state
