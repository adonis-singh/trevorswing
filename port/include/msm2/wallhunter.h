// WallHunter (hero component at [cache+0x288], 0x2550 bytes, class info 0xb1f4cd0): the wall run entry test
// ImmediateWallRunAttachTest 0xf60490 and the per-frame fans it scores. docs/re/wall-probe.md.
#pragma once
#include "msm2/wallprobe.h"

namespace msm2::wallprobe {

#pragma pack(push, 1)
struct WallHunter {
  uint8_t _component[0x48];  // +0x00 component header (+0x10 actor)
  uint64_t cache;            // +0x48 HeroPointerCache
  // +0x50 issued by 0xf61e90 from `origin` along dirA, dirA + dirB, dirA - dirB, -(dirA - dirB), -(dirA + dirB),
  // dir5, dir6 (fan 6 is the forward reference of the attach test).
  Fan fan[7];
  uint8_t fansPending;       // +0x195c
  uint8_t _195d[3];
  Fan fan7;                  // +0x1960
  uint8_t fan7Pending;       // +0x1cf4
  uint8_t fan7Done;          // +0x1cf5
  uint8_t _1cf6[2];
  // Side test: a ray, then four rays on either side of it (0xf64790 picks the side of the tested point).
  FanRay side;               // +0x1cf8
  FanRay sideA[4];           // +0x1d4c point on the positive side
  FanRay sideB[4];           // +0x1e9c
  uint8_t sidePending;       // +0x1fec
  uint8_t sideDone;          // +0x1fed
  uint8_t _1fee[0x23c8 - 0x1fee];
  uint32_t clearHandle[2];   // +0x23c8
  uint8_t clearPending;      // +0x23d0
  uint8_t clear;             // +0x23d1 no hit on the last clear test (always set while x2549 is 0)
  uint8_t _23d2[2];
  uint32_t platform;         // +0x23d4 actor handle: the fan origin is in its space
  uint32_t exclude;          // +0x23d8 actor handle left out of the tests
  uint8_t _23dc[0x2510 - 0x23dc];
  Vec3 posOverride;          // +0x2510 used instead of the actor position when useOverride
  uint8_t _251c[4];
  uint8_t useOverride;       // +0x2520
  uint8_t _2521[0x2549 - 0x2521];
  uint8_t x2549;             // +0x2549 other mode: the fans come from 0xf61a20, the clear test gates the attach test
  uint8_t _254a;
  uint8_t x254b;             // +0x254b
  uint8_t _254c[4];
};
#pragma pack(pop)
static_assert(offsetof(WallHunter, fansPending) == 0x195c && offsetof(WallHunter, fan7) == 0x1960);
static_assert(offsetof(WallHunter, side) == 0x1cf8 && offsetof(WallHunter, sidePending) == 0x1fec);
static_assert(offsetof(WallHunter, clearHandle) == 0x23c8 && offsetof(WallHunter, exclude) == 0x23d8);
static_assert(offsetof(WallHunter, useOverride) == 0x2520 && offsetof(WallHunter, x2549) == 0x2549);
static_assert(sizeof(WallHunter) == 0x2550);

void collect_fans(WallHunter& h, World& w);   // 0xf63a60
void collect_clear(WallHunter& h, World& w);  // 0xf639a0
void collect_side(WallHunter& h, World& w);   // 0xf63da0
// 0xf64790: false when the side rays show a wall corner or an obstacle between the side ray and `q`.
bool side_ok(const WallHunter& h, const Vec3& q);

struct AttachHit {
  Vec3 point;       // hit of the final sweep; (0, 0, 0) without a hit
  Vec3 normal;      // the chosen fan's mean horizontal normal
  uint32_t entity;  // CollResult_HitEntityId of the sweep hit; 0 without a hit
};
// WallHunter::ImmediateWallRunAttachTest 0xf60490(h, &point, &normal, &entity, dir, vel, range, force): runs the
// three collects, scores the wall-runnable fans within `range` (2 when negative) by angle to the velocity and to
// `dir`, and sweeps 0.25 m along the best one. `out` is written only once a fan is chosen (point/entity even when
// the sweep misses, normal only on a hit).
bool attach_test(WallHunter& h, World& w, AttachHit& out, const Vec3& dir, const Vec3& vel, float range, bool force);

}  // namespace msm2::wallprobe
