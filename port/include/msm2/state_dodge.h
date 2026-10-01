// HeroStateTraversalDodgeLocal (vtable 0x5463180) driver overrides outside the air motion
// (docs/re/abilities/traversal-dodge.md); the motion overrides are AirMotionDodge in state_air_motion.h.
#pragma once
#include <cstdint>

#include "msm2/state_air.h"
#include "msm2/state_air_motion.h"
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

}  // namespace msm2::state
