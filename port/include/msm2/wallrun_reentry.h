// MSM2 HeroStateWallRunBaseLocal vf22 0x1414610, shared by the wall run states (+14 vtables): the request back
// into HeroStateWallRunMove (0xb25edc0) on a wall point and normal, with the velocity direction from the
// options, the transition manager or the wall normal and actor forward. RE notes: docs/re/wallrun.md.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/math.h"
#include "msm2/wallrun_layout.h"

namespace msm2::wallrun {

struct WallRunReentryOptions {  // 0x2c bytes, ctor 0x14155c0
  uint32_t anim = 0;  // +0x00 -> anim_override
  float speed = -1.0f;  // +0x04
  float min_speed = -1.0f;  // +0x08
  uint32_t f0c = 0;  // +0x0c
  float f10 = 1.0f;  // +0x10 with alt_anim: above 0.7 (or NaN) picks the second animation of the pair
  float f14 = 0.0f;  // +0x14
  Vec3 dir = {0, 0, 0};  // +0x18 velocity direction when a component is nonzero (NaN counts as zero)
  uint8_t keep_clip = 0;  // +0x24 -> anim_keep_clip
  uint8_t f25 = 0;  // +0x25 -> request +0x6c
  uint8_t use_dir = 0;  // +0x26 skips the direction from the wall normal and actor forward
  uint8_t f2f2 = 0;  // +0x27 -> f2f2
  uint8_t flatten = 0;  // +0x28 -> flatten
  uint8_t alt_anim = 0;  // +0x29 animation from the direction; head-on limit -0.7 instead of -0.5
  uint8_t pad_2a[2] = {};
};

// The HeroStateWallRunMove request fields 0x1414610 and TransitionWallRunLedge set; the others keep ctor
// 0x14204d0's values.
struct WallRunReentry {
  Vec3 point, normal;  // world: 0x14140a0(&q, &point, &normal, handle) stores them in the wall entity's frame
  uint32_t handle;
  Vec3 vel_dir;  // world: 0x14206e0(&q, &vel_dir)
  float speed, min_speed;  // +0x54, +0x58
  uint32_t anim_override;  // +0x5c
  float timer238;  // +0x64
  uint8_t anim_start, anim_keep_clip, f6a, f6c, f2f2, flatten;  // +0x68, +0x69, +0x6a, +0x6c, +0x6e, +0x6f
  uint8_t f2f0, reverse;  // +0x6d, +0x70 (TransitionWallRunLedge)
};

struct WallRunReentryTm {  // HeroTransitionManager
  Vec3 dir;  // +0xb04 velocity direction while time > 0
  float time;  // +0xb10 -> timer238
};

struct WallRunReentryCalls {
  // Ctor 0x14204d0, the setters, HeroState_RequestTransition 0x119fac0(this, 0xb25edc0, &q).
  virtual bool RequestWallRun(const WallRunReentry& q) = 0;
};

// 0x1414610(this, &point, &normal, handle, &forward, opts); W = [cache+0x290].
bool ReEnter(const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& forward,
             const WallRunReentryOptions* opts, const WallRunProbe& W, const WallRunReentryTm& tm,
             WallRunReentryCalls& c);

static_assert(offsetof(WallRunReentryOptions, f10) == 0x10);
static_assert(offsetof(WallRunReentryOptions, dir) == 0x18);
static_assert(offsetof(WallRunReentryOptions, keep_clip) == 0x24);
static_assert(offsetof(WallRunReentryOptions, alt_anim) == 0x29);
static_assert(sizeof(WallRunReentryOptions) == 0x2c);

}  // namespace msm2::wallrun
