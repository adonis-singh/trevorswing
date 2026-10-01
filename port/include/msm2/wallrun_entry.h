// MSM2 HeroTransitionManager TransitionWallRun 0x1127070 (HTM slot +0x5c8): attach test against the wall the
// WallHunter finds, the angle, speed and distance gates of the engage config, the entry direction blends, and
// the request of HeroStateWallRunMove (or HeroStateWallCrawlToWallRun when coming from a crawl).
// RE notes: docs/re/wallrun.md.
#pragma once
#include <cstdint>

#include "msm2/math.h"

namespace msm2::wallrun {

// HeroTransitionManager fields and globals TransitionWallRun reads.
struct WallRunEntryInput {
  uint32_t f7c0;       // +0x7c0, bit 22 blocks the transition
  float f7d4;          // +0x7d4
  Vec3 dir;            // +0x784 move direction
  Vec3 vel;            // +0x7a8
  Vec3 wall_dir;       // +0x700, used when the way to the wall point is shorter than 1 mm
  Vec3 pos;            // +0x710
  float cam_x, cam_z;  // +0x740, +0x748 camera forward
  float lane_angle;    // +0x7e0
  uint8_t f7ff;        // +0x7ff, bit 2 is the lane selector
  uint8_t f802;        // +0x802, bit 7 skips the volume test
  Vec3 up_override;    // +0xb04, replaces the entry up direction when min_speed is not <= 0
  float min_speed;     // +0xb10
  float g181c;         // f32 .data 0x99c181c (0.04)
  float g1820;         // f32 .data 0x99c1820 (0.02)
};

// HeroWallRunEngageConfig from +0x30: 0x107e1e0 standard, 0x107e1f0 swing, 0x107e200 wingsuit.
struct WallRunEngageConfig {
  float max_dir_angle;       // +0x30 degrees between the direction and the wall
  float max_wall_angle;      // +0x34 degrees between the direction and the way to the wall point
  float angle_lo, angle_hi;  // +0x38, +0x3c ramp of the angle between the wall and the horizontal velocity
  float ramp_exp;            // +0x40
  float headon_speed;        // +0x44 velocity into the wall
  float headon_angle;        // +0x48 degrees
  float headon_dist;         // +0x4c
  float speed_lo, speed_hi;  // +0x50, +0x54 horizontal speed ramp
  float f58, f5c;
  float dist[8];             // +0x60 distance limits: pairs over the speed ramp
};

// HeroStateWallRunMove request (0xb25edc0, ctor 0x14204d0).
struct WallRunEntryRequest {
  Vec3 point, normal;
  uint32_t handle;   // 0x14140a0(&q, &point, &normal, handle)
  Vec3 up;           // 0x14206e0(&q, &up)
  uint32_t anim;     // +0x5c
  float min_speed;   // +0x64
  uint8_t no_b4;     // +0x68 !(flags bit 4)
  uint8_t b5;        // +0x69
  uint8_t b11;       // +0x6b
  uint8_t crawl;     // +0x6c flags bit 9 (0 on this path)
  uint8_t swing;     // +0x6d flags bit 8
  uint8_t wingsuit;  // +0x70 flags bit 15
};

// Engine calls of TransitionWallRun. hunter = [cache+0x288], mover = [cache+0xf8], requests through
// [tm+0x50] vf+0x50(&classinfo, &q).
struct WallRunEntryCalls {
  // [cache+0x80]: 0 0x107e1e0, 1 0x107e1f0, 2 0x107e200.
  virtual const WallRunEngageConfig& Config(int which) = 0;
  virtual bool ActorF31010() = 0;  // 0xf31010(actor)
  // WallHunter::ImmediateWallRunAttachTest 0xf60490(hunter, &point, &normal, &handle, &dir, &vel, 3.0, b17).
  virtual bool AttachTest(const Vec3& dir, const Vec3& vel, bool b17, Vec3* point, Vec3* normal,
                          uint32_t* handle) = 0;
  virtual Vec3 MoverVelocity() = 0;                  // mover vf+0x80(m, &v, 1)
  // Getters 0xf5f170(hunter, &v) / 0xf5f140(hunter, &d): with the hunter's useDir, *v = dir2 / *d = dirOverride,
  // else unchanged. The result is ignored.
  virtual void HunterDir2(Vec3* v) = 0;
  virtual void HunterDir(Vec3* d) = 0;
  virtual const Mat4& ActorTransform() = 0;          // 0x3967b0(actor, buf), once per use
  virtual float MoverF6e0() = 0;                     // mover f32 +0x6e0
  // 0xf58b20([cache+0x298], i): record of 0x228 bytes; byte +0x226 set, point at +0x194.
  virtual bool Record(int i, Vec3* p) = 0;
  virtual bool LaneMarkup() = 0;                     // [cache+0x2f8] && 0x33ddbe0(c, 0xb262da0)
  // 0x1423c00(out, actor, &normal, angle, sel, 1).
  virtual Vec3 Lane(const Vec3& normal, float angle, uint8_t sel) = 0;
  // ValidateWallRunPositionForSwing 0x113e080(tm, &point, &normal, &vel).
  virtual bool ValidateForSwing(const Vec3& point, const Vec3& normal, const Vec3& vel) = 0;
  virtual void StampA40() = 0;                       // tm u32 +0xa40 = u32 img+0xc10e708
  virtual bool VolumeAllows() = 0;                   // vol = 0x145e650(tm+0x710): vol && 0x145e600(vol)
  // HeroStateWallCrawlToWallRun 0xb25cda0: ctor 0x140bef0, 0x14140a0(&q, &point, &normal, handle),
  // 0x140cf70(&q, &up).
  virtual bool RequestCrawlToWallRun(const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& up) = 0;
  virtual bool RequestWallRun(const WallRunEntryRequest& q) = 0;
  virtual uint8_t RequesterE38() = 0;                // byte [tm+0x50]+0xe38
  virtual void ConsumeJump() = 0;                    // HeroButtonCache_Consume([tm+0x60], 0xd69724b0, 0.0, 0, 0)
};

// 0x1127070(tm, flags, dir_override, anim, min_speed). Flag bits: 0 skip the angle gates, 1 up entry,
// 3 require an up entry, 7 same as 3, 8 from a swing, 9 from a crawl, 10 skip the angle reject,
// 12 fixed anim 0xe01a3c5e at 0.45, 13 never, 14 keep the jump button, 15 wingsuit, 16 require a side-on
// actor, 17 passed to the attach test, 18 skip the gates.
bool TransitionWallRun(const WallRunEntryInput& in, uint32_t flags, const Vec3* dir_override, uint32_t anim,
                       float min_speed, WallRunEntryCalls& c);

}  // namespace msm2::wallrun
