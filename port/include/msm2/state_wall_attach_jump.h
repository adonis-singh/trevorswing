// HeroTransitionManager vf90 0x1112330 (TM vf+0x2d0): the jump off a wall crawl (HeroStateWallCrawlToJump's end).
// Requests HeroStateJump (0xb245e90) with jump data of type 0x18 from JumpConfigs.WallAttachJumpConfig and
// JumpConfigs.WallAttachJumpSpeed, and 0xf3ba60, the SwingJumpData fill those configs drive.
#pragma once
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_fall_enter.h"

namespace msm2::state {

// HeroJumpMotionData +0x20..+0x2b (0xf3c0d0(actor, type) returns the data's StandardData or an override).
struct JumpMotionConfig {
  float jumpHeight;  // +0x20
  float timeToPeak;  // +0x24
  float timeToFall;  // +0x28
};

// 0xf3ba60(actor, type, &d, height) after its per-type anim switch: d.anim = anim, then the release speed and
// gravities from the type's motion config. Writes d +0x00, +0x14, +0x18, +0x1c only.
void JumpSwingData(SwingJumpData& d, uint32_t type, uint32_t anim, const JumpMotionConfig& c, float height,
                   float heroGravity);

// The anim 0xf3ba60 picks for type 0x18.
inline constexpr uint32_t kWallAttachJumpAnim = 0x0a07cde0;

// HeroJumpSpeedData +0xc and +0x28 (0xf3c610(actor, type)).
struct JumpSpeedConfig {
  float runSpeedMaxMin;  // +0x0c
  float minLaunchSpeed;  // +0x28
};

struct WallAttachJumpEnv {
  virtual JumpMotionConfig MotionConfig() = 0;  // 0xf3c0d0(actor, 0x18): WallAttachJumpConfig
  virtual float HeroGravity() = 0;              // 0xf2fcf0(actor), inside 0xf3ba60
  virtual JumpSpeedConfig SpeedConfig() = 0;    // 0xf3c610(actor, 0x18): WallAttachJumpSpeed
  virtual bool RequestJump(const FallData& d) = 0;  // [tm+0x50] vf+0x50(0xb245e90, &d)
  virtual bool InputHeld() = 0;                     // [tm+0x50] byte +0xe38
  virtual void Consume() = 0;                       // 0x1056b90([tm+0x60], 0xd69724b0, 0.0, 0, 0)
};

// 0x1112330(tm, &up). stick = tm +0x760, f7d4 = tm +0x7d4 (stick magnitude), stickMin = global 0x99c181c,
// typeId = global 0xb245f0c (the jump data type id). SwingJumpData_Ctor 0xf3b840 runs first; the env's config calls
// come in the original's order (motion config, gravity, speed config). The data's bytes +0x1d..+0x20, +0x23, +0x93,
// +0x9a bits 2..7 and +0x9b are not written by the original (zero here).
bool TransitionWallAttachJump(const Vec3& up, const Vec3& stick, float f7d4, float stickMin, uint32_t typeId,
                              WallAttachJumpEnv& env);

}  // namespace msm2::state
