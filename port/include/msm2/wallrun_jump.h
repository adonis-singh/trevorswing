// HeroTransitionManager vf88 0x1111680 TransitionJump(vel_dir, normal, force, keep): the jump off a wall run
// (and the other wall states). Requests HeroStateJump (0xb245e90) with jump data of type 0x14.
// docs/re/wallrun.md "TransitionJump 0x1111680".
#pragma once
#include <cstdint>

#include "msm2/math.h"
#include "msm2/state_fall_enter.h"

namespace msm2::wallrun {

#pragma pack(push, 1)
// Wall jump config: 0x107d020(cache+0x80) = the override volume's config (+0x90) at the actor position, else
// [[cache+0x80]+0x48]+0x760.
struct WallJumpConfig {
  uint8_t pad0[0x38];
  float min_gravity;      // +0x38 keep: gravity floor
  float vy_lo, vy_hi;     // +0x3c, +0x40 keep: LinearStep range of the vertical velocity
  float time_lo, time_hi; // +0x44, +0x48 keep: time to apex at the ends of that range
  float push_k, push_max; // +0x4c, +0x50 keep: push off the wall = min(horizontal speed * k, max)
  uint8_t pad54[0xc];
  float rows[3][12];      // +0x60, +0x90, +0xc0 jump-off data blended by vel_dir.y (0x1136720), 9 used each
  float turn_lo;          // +0xf0 0x1136d10: stick angle (deg) LinearStep range start
  float turn_max;         // +0xf4 turn (deg) at the end of the range
  float turn_hi;          // +0xf8
  float turn_cap;         // +0xfc stick angles >= this do not turn
  float up_k;             // +0x100 upward boost along the jump direction
  float elev_lo, elev_hi; // +0x104, +0x108 LinearStep range of the wall run elevation (deg)
  float into_k;           // +0x10c speed scale when jumping into the wall
};
static_assert(sizeof(WallJumpConfig) == 0x110);
#pragma pack(pop)

// HeroTransitionManager fields read by TransitionJump.
struct WallJumpTm {
  Vec3 f700;      // +0x700 hero forward (the turn target when the stick is idle and the run is steep)
  Vec3 cam;       // +0x740 camera forward
  Vec3 stick;     // +0x760 stick direction, world
  Vec3 stick79c;  // +0x79c stick direction for the turn
  uint32_t f7c0;  // bit 5 blocks
  uint32_t f7d0;  // bit 8 blocks the fast anim
  float f7d4;     // stick magnitude
  uint8_t f7ff;   // bit 5: needs force
};

struct WallJumpCalls {
  virtual bool Pressed() = 0;                     // 0x1056720([tm+0x60], 0xd69724b0, 0.2, 0, 0)
  virtual const WallJumpConfig& Config() = 0;     // 0x107dd60 then 0x107d020([tm+0x658]+0x80)
  virtual Vec3 MoverVelocity() = 0;               // [cache+0xf8] vf+0x80(&v, 1)
  virtual float HeroGravity() = 0;                // 0xf2fcf0([tm+0x10])
  virtual float TimeInState() = 0;                // 0x3673d70(0x36742d0([tm+0x50]))
  // 0xf3b8b0's lookup: component 0xc22b320 of the actor whose entity [+0x400] does not resolve
  // (0x35357e0(0x28a8970)), then its vf+0x78 velocity. False when either fails.
  virtual bool PlatformVelocity(Vec3* v) = 0;
  virtual bool RequestJump(const state::FallData& d) = 0;  // [tm+0x50] vf+0x50(0xb245e90, &d)
  virtual bool InputHeld() = 0;                   // [tm+0x50] byte +0xe38
  virtual void Consume() = 0;                     // 0x1056b90([tm+0x60], 0xd69724b0, 0.0, 0, 0)
  virtual void ClearB48() = 0;                    // tm qword +0xb48 = 0
};

// 0x1111680. type_id: the jump data type id (global 0xb245f0c). The data's bytes +0x1d..+0x20, +0x23, +0x93,
// +0x9a bits 2..7 and +0x9b are not written by the original (zero here).
bool TransitionJump(const WallJumpTm& tm, const Vec3& vel_dir, const Vec3& normal, bool force, bool keep,
                    uint32_t type_id, WallJumpCalls& c);

// 0x1136d10(out, cfg+0xe8, vel_dir, normal, stick79c, cam): the run direction off the wall normal, turned about
// up toward the stick.
Vec3 WallJumpDirection(const WallJumpConfig& cfg, const Vec3& vel_dir, const Vec3& normal, const Vec3& stick,
                       const Vec3& cam);

}  // namespace msm2::wallrun
