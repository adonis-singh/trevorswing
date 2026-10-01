// MSM2 wall run lane jumps, HeroStateWallRunBaseLocal vf23 0x1414990 (HeroStateWallRunLaneJump to the next
// WallRunShaftLane) and vf24 0x1414cb0 (HeroStateWallRunLaneJumpDodge). CheckTransitions calls both with the
// driver's stick_dir (+0x3f8), point (+0x32c) and normal (+0x35c). RE notes: docs/re/wallrun.md.
#pragma once
#include <cstdint>

#include "msm2/math.h"

namespace msm2::wallrun {

struct WallRunDodgeRequest {  // HeroStateWallRunLaneJumpDodge request fields (constructor 0x141e5b0)
  Vec3 point, normal;          // +0x2c, +0x38
  Vec3 target;                 // +0x44 actor position + t * actor up (t from 0x145e620)
  uint32_t a, b;               // +0x50, +0x54 from 0x145e620
  float speed;                 // +0x58 |transition manager velocity|
};

// Engine calls of the lane jumps. "The volume" is the override volume the last FindVolume found.
struct WallRunLaneCalls {
  virtual Vec3 ActorPosition() = 0;                       // 0x29ba760(driver)
  virtual const Mat4& ActorMatrix() = 0;                  // [[driver+0x10]], or the identity .data 0xa019980
  virtual bool FindVolume(const Vec3& p) = 0;             // 0x145e650(&p) != null
  virtual void Tm113df60() = 0;                           // 0x113df60(tm), result unused
  // The volume's shape [[vol+0x10]]: its matrix and +0x50. The game reads it without checks (shape type 2).
  virtual const Mat4& VolumeBox(float* half_width) = 0;
  virtual uint32_t VolumeLane(bool positive) = 0;         // vol +0x4c (positive side) / +0x50
  virtual bool VolumeDodge(uint32_t* a, uint32_t* b, float* t) = 0;  // 0x145e620(vol, a, b, t)
  virtual void Volume29ba730() = 0;                       // 0x29ba730(vol, &tmp), result unused
  virtual bool HasButtons() = 0;                          // [cache+0x68] != null
  virtual bool Pressed(uint32_t hash) = 0;                // HeroButtonCache_Pressed([cache+0x68], hash, 0.2, 0, 0)
  virtual bool DodgeAllowed() = 0;                        // [cache+0x198] null or its +0x3a0 set
  virtual bool LaneComponent(uint32_t handle) = 0;        // 0x28a8970(&handle) -> WallRunShaftLane component
  virtual void LaneEnds(const Vec3& p, Vec3* a, Vec3* b) = 0;  // 0x145e760(component, &p, a, b)
  virtual Vec3 TmVelocity() = 0;                          // 0x1136cd0(tm, &v)
  // Constructor 0x141d840, +0x2c point, +0x38 normal, +0x44 handle of the lane entity (0x34d2ea0), +0x4c a,
  // +0x58 b; RequestTransition 0x119fac0 of HeroStateWallRunLaneJump 0xb25e860.
  virtual bool RequestLaneJump(const Vec3& point, const Vec3& normal, const Vec3& a, const Vec3& b) = 0;
  // +0x24 handle 0x34d2ae0(driver+0x140), then the fields; RequestTransition of 0xb25e960.
  virtual bool RequestDodge(const WallRunDodgeRequest& q) = 0;
};

// f7c0 = transition manager +0x7c0 (bits 10 and 14 block the lane jump, bit 5 the dodge).
bool LaneJump(uint32_t f7c0, const Vec3& stick, const Vec3& point, const Vec3& normal, WallRunLaneCalls& c);
bool LaneJumpDodge(uint32_t f7c0, const Vec3& point, const Vec3& normal, WallRunLaneCalls& c);

}  // namespace msm2::wallrun
