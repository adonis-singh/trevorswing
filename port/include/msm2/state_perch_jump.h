// HeroTransitionManager vf91 0x1112620 (TM +0x2d8) and vf92 0x1112830 (TM +0x2e0): the jumps off a wall crawl perch
// (HeroStateWallCrawlPerchLocal CheckTransitions 0x13f2080). Both request HeroStateJump (0xb245e90) with jump data of
// type 0x19: vf91 on the jump button with the SwingJumpData of 0xf3ba60(actor, 0x19) and a speed from
// JumpConfigs.WallAttachJumpSpeed (0xf3c610 maps type 0x19 to the type 0x18 configs), vf92 on the dodge button with
// fixed numbers.
#pragma once
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state.h"
#include "msm2/state_fall_enter.h"
#include "msm2/state_ground_jump.h"

namespace msm2::state {

inline constexpr uint32_t kPerchJumpButton = 0xd69724b0;  // kJump
inline constexpr uint32_t kPerchDropButton = 0x5f911068;  // kRoll (B)

// The engine calls besides 0xf3ba60's (SwingJumpFillEnv; type 0x19 asks only MotionConfig and HeroGravity).
struct PerchJumpEnv : SwingJumpFillEnv {
  virtual bool Pressed(uint32_t action, float window) = 0;  // HeroButtonCache_Pressed 0x1056720([tm+0x60], action, window, 0, 0)
  virtual float RunSpeedMaxMin(uint32_t type) = 0;           // 0xf3c610(actor, type) +0xc
  virtual bool RequestJump(const FallData& d) = 0;           // [tm+0x50] vf+0x50(0xb245e90, &d)
  virtual bool InputHeld() = 0;                              // [tm+0x50] byte +0xe38
  virtual void Consume(uint32_t action) = 0;                 // 0x1056b90([tm+0x60], action, 0.0, 0, 0)
};

// 0x1112620(tm, &dir, window): refused with TM +0x7c0 bit 5 or without the jump press. Speed in the mover plane
// max(c, 4) + max(stick . dir, 0) * f7d4 * (max(max(c, 4) + 1, c) - max(c, 4)), c = RunSpeedMaxMin(0x19). stick =
// TM +0x760, f7d4 = TM +0x7d4; typeId = global 0xb245f0c. The data's bytes +0x1d..+0x20, +0x23, +0x93, +0x9a bits
// 2..7 and +0x9b are not written by the original (zero here).
bool TransitionPerchJump(const TransitionManager& tm, const Vec3& dir, float window, uint32_t typeId,
                         PerchJumpEnv& env);

// 0x1112830(tm, &dir, window): refused with TM +0x7c0 bit 5 or without the dodge press. A hop along dir: vy 2/3,
// speed 2, gravity 20/9, jump gravity the hero's (0xf2fcf0), anim 0xeceab7e2.
bool TransitionPerchDrop(const TransitionManager& tm, const Vec3& dir, float window, uint32_t typeId,
                         PerchJumpEnv& env);

}  // namespace msm2::state
