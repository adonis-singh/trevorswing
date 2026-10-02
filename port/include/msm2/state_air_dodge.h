// HeroStateAirDodgeLocal (vtable 0x5452900, 0x3d8 bytes), the driver of the air dodge (docs/re/abilities/dodge.md).
// The motion overrides vf22, vf52, vf56, vf57 and vf60 run inside AirMotionAirDodge (state_air_motion.h).
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/state_air.h"
#include "msm2/state_air_motion.h"
#include "msm2/state_jump_exit.h"
#include "msm2/state_transition_jump.h"
#include "msm2/wallrun.h"

namespace msm2::state {

// +0x3d0 bits.
constexpr uint8_t kAirDodgeTarget = 1;  // the request's volume target exists: OnEnter faced it, vf57 turns toward it
constexpr uint8_t kAirDodgeAlign = 2;   // vf41 aligns the facing with the clip's root motion; vf57 reports a turn
constexpr uint8_t kAirDodgeEarly = 4;   // vf25 may leave before the clip ends
constexpr uint8_t kAirDodgeTmExit = 8;  // vf12 tries HeroTransitionManager vf26 once the intro is over

// The driver after its HeroStateJumpLocal record (+0x3a0). Set by OnEnter 0x12bee30.
struct AirDodgeTail {
  uint32_t target;              // +0x3a0 handle of the request's +0x9c (request +0xa4 bit 2)
  uint8_t pad3a4[4];
  const DodgeAirEntry* data;    // +0x3a8 0x10862b0([cache+0x168], type)
  float introEnd;               // +0x3b0 actor value 0xf7b9026f (vf39): clip time the intro ends
  float riseRate;               // +0x3b4 rate at which vf56 moves introVel.y to 0 (vf41)
  float faceEnd;                // +0x3b8 actor value 0x654cd1bc, 0.25 when negative; -1 before vf39
  float dragTime;               // +0x3bc time since the intro ended (vf56)
  uint8_t pad3c0[4];
  Vec3 introVel;                // +0x3c4 the request's +0x40
  uint8_t flags;                // +0x3d0 kAirDodge*
  uint8_t f3d1;                 // +0x3d1 OnExit calls 0x10b6c30([cache+0x178])
  uint8_t pad3d2[6];
};
static_assert(sizeof(AirDodgeTail) == 0x3d8 - 0x3a0 && offsetof(AirDodgeTail, data) == 0x8 &&
              offsetof(AirDodgeTail, introVel) == 0x3c4 - 0x3a0 && offsetof(AirDodgeTail, flags) == 0x3d0 - 0x3a0);

struct AirDodgeEnterCalls {
  virtual uint32_t HandleId(const uint8_t* handle) = 0;  // 0x34d2e50
  virtual void JumpOnEnter() = 0;                        // HeroStateJumpLocal OnEnter 0x12e82d0(this, request)
  virtual const DodgeAirEntry* DataOf(uint32_t type) = 0;  // 0x10862b0([cache+0x168], type)
  virtual uint64_t Entity(uint32_t handle) = 0;          // 0x28a8970(&handle), 0 when gone
  virtual uint32_t TargetKind(uint32_t type) = 0;        // 0xf3c9d0(type)
  // 0x12fb650(&out, &facing, &tmp, &dir, actor, &stickDir, kind, entity): faces the target.
  virtual void FaceTarget(Vec3& facing, const Vec3& dir, const Vec3& stickDir, uint32_t kind, uint64_t entity) = 0;
  virtual Vec3 Forward() = 0;                            // actor transform row 2 (default 0xa019980)
  virtual void Cache1e8Enter() = 0;                      // 0xfb7150([cache+0x1e8])
  virtual void TrackerFallMode0() = 0;                   // 0xf329f0([cache+0x250], 0, 0, 0)
  virtual void Cache208Enter() = 0;                      // 0xfc6630([cache+0x208], 1, 0, 0)
};
// OnEnter 0x12bee30. request: the AirDodge request (JumpDodgeRequest, +0x34 direction, +0x40 velocity).
void AirDodgeOnEnter(AirMotionDriver& d, AirDodgeTail& t, const uint8_t* request, AirDodgeEnterCalls& c);

struct AirDodgeExitCalls {
  virtual void Cache1e8Exit() = 0;   // 0xfb6360([cache+0x1e8]) when set
  virtual void Cache258Clear() = 0;  // [cache+0x258] +0x1503e = 0 when set
  virtual void Cache208Exit() = 0;   // 0xfc5da0([cache+0x208]) when set
  virtual void Cache178Exit() = 0;   // 0x10b6c30([cache+0x178]) when set
  virtual void JumpOnExit() = 0;     // HeroStateJumpLocal OnExit 0x12e8050(this, next)
};
// OnExit vf13 0x12bf060.
void AirDodgeOnExit(const AirDodgeTail& t, AirDodgeExitCalls& c);

struct AirDodgeCheckCalls {
  virtual float AnimTime() = 0;  // 0x28cc750([cache+0x50], 0)
  virtual bool TmVf26() = 0;     // [drv+0x110] vf +0xd0
};
// vf12 0x12bf100 before the base CheckTransitions 0x12e8950: true when it left through HeroTransitionManager vf26.
bool AirDodgeVf12(const AirDodgeTail& t, float f268, AirDodgeCheckCalls& c);

struct AirDodgeEarlyCalls {
  virtual float TimeInState() = 0;   // 0x3673d70(drv)
  virtual float AnimDuration() = 0;  // 0x28cc330([cache+0x50], 0)
  virtual float AnimTime() = 0;      // 0x28cc750([cache+0x50], 0)
};
// vf25 0x12bfa90: the clip is still before min(+0x270, its duration) while early exits are allowed.
bool AirDodgeVf25(AirDodgeTail& t, float f270, AirDodgeEarlyCalls& c);

// vf26 0x12bfd90: false while the hero graph's layer 0 plays (g+0xa0 bit 0 without g+0xa8 bit 0), else jumpVf26().
template <class F>
bool AirDodgeVf26(const HeroObj50& g, F jumpVf26) {
  if ((g.fa0 & 1) && !(g.fa8 & 1)) return false;
  return jumpVf26();
}

// vf27 0x12bfd30: moverF6dc is [cache+0xf8]+0x6dc.
bool AirDodgeVf27(const AirDodgeTail& t, float moverF6dc, const HeroObj50& g);

struct AirDodgeVf33Calls {
  virtual float TimeInState() = 0;  // 0x3673d70(drv)
  virtual float AnimTime() = 0;     // 0x28cc750([cache+0x50], 0)
  virtual bool CacheB8Vf678() = 0;  // [cache+0xb8] vf +0x678
};
// vf33 0x12bfa10.
bool AirDodgeVf33(const AirDodgeTail& t, AirDodgeVf33Calls& c);

struct AirDodgeVf39Calls {
  virtual void LoadEntityConfig() = 0;         // HeroStateJumpLocal_LoadEntityConfig 0x12eac20
  virtual float ActorValue(uint32_t hash) = 0;  // 0x3256ed0(actor, hash, 0)
};
// vf39 0x12bf1a0 (once, while +0x360 is clear).
void AirDodgeVf39(AirDodgeTail& t, uint8_t f360, float& f278, AirDodgeVf39Calls& c);

// vf29 0x12bfb70: TransitionFall with the mover's velocity (env.Velocity is not called).
bool AirDodgeVf29(const JumpLocal& d, const AirMover& m, JumpFallEnv& env);

// What the AirDodge overrides inside the air motion obtain beyond AirMotionEnv.
struct AirDodgeMotionCalls {
  virtual Vec3 LayerRootTranslation() = 0;  // 0x28ccad0([cache+0x50], &out): out +0x14
  virtual float AnimTime() = 0;             // 0x28cc750([cache+0x50], 0)
  virtual float TimeInPhase() = 0;          // 0x3673d20(drv, 0)
  virtual void RequestFacing(Vec3* facing, const wallrun::FacingRequest& r) = 0;  // 0x28c8f30([cache+0x50], facing, &r)
  virtual Vec3 FloorClamp(const Vec3& r) = 0;  // *0x145a970(&out, actor, &r, 1)
};

// vf41 0x12bf220's prologue before the base vf41 0x12eb300: with kAirDodgeAlign, turns the facing +0x144 by the
// rotation from the clip's root motion to the stick direction +0x150 (with AlignMotionJointWithTravelDirection),
// and sets riseRate so introVel.y reaches 0 by the end of the intro.
void AirDodgeAlign(AirMotionDriver& d, AirDodgeTail& t, const Mat4& xf, AirDodgeMotionCalls& c);

// vf56 0x12bf7b0 before its vf60 call: the displacement. phaseTime: 0x3673d20(drv, 0).
Vec3 AirDodgeDisplacement(AirMotionDriver& d, AirDodgeTail& t, const Vec3& dir, float dt, float phaseTime);

// vf57 0x12bf600: the facing (+0x144, or turned toward it by the hero graph); *turned = 1 when reported.
Vec3 AirDodgeFacing(const AirMotionDriver& d, const AirDodgeTail& t, const Mat4& xf, uint8_t* turned,
                    AirDodgeMotionCalls& c);

// vf41 0x12bf220 of a HeroStateAirDodgeLocal: `d` is the start of a 0x3d8-byte driver, its AirDodgeTail at +0x3a0.
// Overrides: vf22 0x12bf5c0, vf52 0x12bf5f0, vf56 0x12bf7b0, vf57 0x12bf600, vf60 0x12bf730.
void AirMotionAirDodge(AirMotionDriver& d, float dt, const Mat4& xf, AirMotionGlobals& g, AirMotionEnv& env,
                       AirDodgeMotionCalls& calls);

}  // namespace msm2::state
