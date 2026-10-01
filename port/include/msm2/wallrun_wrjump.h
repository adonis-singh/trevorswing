// MSM2 HeroTransitionManager TransitionWallRunJump 0x1129240 (HTM slot +0x5e8), the wall run's jump toward the
// ledge above: with the ledge contour of the wall probe (W+0x1b74, contour 1's result) far enough above, a
// HeroStateWallRunJump request with the launch velocity; with it near, TransitionWallRunTopCrest (slot +0x608).
// RE notes: docs/re/wallrun.md.
#pragma once
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallprobe.h"

namespace msm2::wallrun {

// HeroTransitionManager fields TransitionWallRunJump reads.
struct WallRunJumpTm {
  uint8_t f7c3;  // +0x7c3, bit 0 blocks
  uint8_t f7ff;  // +0x7ff, bit 2 blocks
  Vec3 f76c;     // +0x76c
  float f7d4;    // +0x7d4 stick magnitude
  Vec3 pos;      // +0x710 hero position
  uint8_t fb1e;  // +0xb1e counts as a press
};

// HeroStateWallRunJump request (0xb25e260, ctor 0x141a320).
struct WallRunJumpRequest {
  Vec3 point, normal;
  uint32_t handle;  // 0x14140a0(&q, &point, &normal, handle)
  Vec3 vel;         // 0x141a690(&q, &vel)
  uint32_t anim;    // +0x44
  float f58;        // +0x58 and +0x5c
};

// Engine calls of TransitionWallRunJump. cache = [tm+0x658].
struct WallRunJumpCalls {
  virtual float JumpWindow() = 0;               // f32 [cache+0x250] +0x128
  virtual bool Pressed(float window) = 0;       // 0x1056720([tm+0x60], 0xd69724b0, window, 0, 1)
  // 0xf508b0([cache+0x290]): collect-all 0xf4fd90, then the probe's +0x1b74.
  virtual const wallprobe::ContourResult& LedgeContour() = 0;
  virtual void StampA44() = 0;                  // tm u32 +0xa44 = u32 img+0xc10e708
  // 0x34d2ae0(&h, &c) (handle of the entity 0x28a8970(&c.id)), LedgeRef_Build 0xfa5300(&ref, h, t = f32 c.x4,
  // c.x8 != 0, 0), then tm vf+0x608(tm, &ref, speed, 1).
  virtual bool TopCrest(const wallprobe::ContourResult& c, float speed) = 0;
  // 0x28a8970([cache+0x100] + 0x88): entity key (u16 +8 & 0x7ff) << 20 | (u32 +0xc & 0xfffff), 0 without one.
  virtual uint32_t WallEntityKey() = 0;
  virtual bool RequestJump(const WallRunJumpRequest& q) = 0;  // [tm+0x50] vf+0x50(0xb25e260, &q)
};

// 0x1129240(tm, &normal, &vel_dir, speed).
bool TransitionWallRunJump(const WallRunJumpTm& tm, const Vec3& normal, const Vec3& vel_dir, float speed,
                           WallRunJumpCalls& c);

}  // namespace msm2::wallrun
