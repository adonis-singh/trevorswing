// MoveProcessorWaterStandard (ClassInfo 0xc22c880, vtable 0x83cc488, the hero mover's +0x768 processor): the water
// surface under the mover, MoverStandard's recordB (+0x250, valid +0x278), which Publish turns into heightB (+0x444,
// the actor's height above the water) and TransitionSwim 0x112ede0 reads. docs/re/mover.md "Water".
#pragma once
#include <cstdint>

#include "msm2/mover.h"

namespace msm2::mover {

// One hit of the processor's queries (CollResult accessors: position 0x2bf1a40, normal 0x2bf1960, flags 0x2bf1880,
// material 0x2bf1920 the s16 at +0x3a).
struct WaterHit {
  Vec3 pos, normal;
  uint32_t flags;
  int32_t material;
};

// The processor's fields the hero uses. vf0 0x352baa0 sets +0x80 1 (one result buffer: the queries a frame issues are
// read in its job) and +0xa0 1 (the queries are issued); nothing in the hero's code changes them.
struct WaterProc {
  Vec3 pos;  // +0x50 the mover's target less its ground offset and lift (vf13)
  bool sweep = false, ray = false;  // +0x70 / +0x78: the results (a hit list or none)
  WaterHit sweepHit{}, rayHit{};
};

struct WaterWorld {
  virtual ~WaterWorld() = default;
  virtual Mat4 ActorXform() = 0;  // [[proc +0x10]] rows, .data 0xa019980 (identity) without an actor
  virtual MoverStandard* Mover() = 0;  // 0x3522da0
  // The request preset `filter` (0x2bcdee0, mover +0xd4), filter2 `filter2` (0x2bce040, +0xd8), the hit limit 1, then
  // Coll_IssueSweep 0x2c00900 (radius) / Coll_IssueRay 0x2c006d0 (`radius` 0): the nearest hit the request meets.
  virtual bool Query(uint32_t filter, uint32_t filter2, const Vec3& from, const Vec3& to, float radius,
                     WaterHit& hit) = 0;
};

// vf13 0x352bba0 (the collect batch, after the body and ground processors): with a queued move (+0x150) the position
// and, the processor enabled (+0xa0), SubmitRequest 0x352bce0(async): a sphere sweep of radius +0xc8 and (without
// +0x154 0x8000) a ray, from +0xcc above the position to +0xd0 below it (with +0x154 0x10000 |offset y| + 0.5), both
// at the offset +0xbc (actor space unless +0xdc). The hero: radius 0.18, 2 m above to 50 m below, preset 17 (kWater
// 0x100): the water surface under or around him.
// The ocean probe it also places in the water system (.data 0xc1107c0, 0x2e019a0 / 0x2e18590) is not hosted: GTA's
// water is collision (the static ybns' river parts and water.xml), which the queries meet.
void WaterUpdate(WaterProc& p, WaterWorld& w);
// vf11 0x352c080 (the mover job, after the ground processor's vf11), then vf16 0x352b8c0: the first hit not of
// material 0x4e (kWaterfall) of the sweep, its xz moved to the probe's, with the ray's flags when the two are within
// 0.25 in y and the ray's normal when within 0.15 and no less upright, into recordB (0x352b880; entity 0); without one
// recordB is cleared (0x350a900); a valid recordB then moves by the ground offset and the lift along up.
void WaterProcess(WaterProc& p, WaterWorld& w);

}  // namespace msm2::mover
