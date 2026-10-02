// HeroPerchTargeting resolve: picks the launch / perch target from the swept candidates.
// 0x10c4190 (resolve), 0x14582a0 (swept candidate filter), 0x10c0f10 (resolve + result).
// docs/re/pointlaunch.md section 6.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/launch_tm.h"

namespace msm2::launch {

struct PerchTargeting {  // first 0xfc0 bytes
  uint8_t pad00[0x58];
  uint64_t TargetingConfig;   // +0x58 0x107e2d0 result (set by 0x10c5a60)
  uint64_t CommonConfig;      // +0x60 TargetingConfig + 0x58 (PerchCommon)
  PerchRecord Target;         // +0x68
  PerchRecord* Ranked[10];    // +0x198 candidates in rank order (point into Records)
  PerchRecord Records[10];    // +0x1e8
  uint32_t Count;             // +0xdc8
  uint8_t padDcc[0x15c];
  uint64_t View;  // +0xf28 TargetingView*
  // +0xf30 limits from ZipToPerchTargetingRangeData / AngleData (set by 0x10c5a60).
  float RangeInner, RangeOuter, RangeBreak;                     // +0xf30
  float PriorityRangeInner, PriorityRangeOuter, PriorityRangeBreak;  // +0xf3c
  float PriorityFalloffAngle, PriorityFalloffValue;             // +0xf48
  float HorzInner, HorzOuter, HorzBreak;                        // +0xf50
  float UpInner, UpOuter, UpBreak;                              // +0xf5c
  float DownInner, DownOuter, DownBreak;                        // +0xf68
  float BreakTime;                                              // +0xf74
  float CullRange;    // +0xf78 segment view test: sphere radius beyond the half length
  float CullCosHorz;  // +0xf7c segment view test: cosine of the horizontal limit
  float CullCosVert;  // +0xf80 segment view test: cosine of the vertical limit
  float OverrideScale;  // +0xf84 scale of the PerchTargetingOverride angles
  uint8_t OnlyFlag22;  // +0xf88 the gather takes only LedgePaths with flag bit 22
  uint8_t padF89[3];
  uint32_t ExcludeId;  // +0xf8c entity id the gather skips
  uint32_t LockId;    // +0xf90
  float LockF94;      // +0xf94
  float LockDelay;    // +0xf98 >= 0: counts down by dt, then LockReady (0x10c5a60)
  uint8_t Lock;       // +0xf9c
  uint8_t LockReady;  // +0xf9d
  uint8_t padF9e[2];
  uint32_t LastTargetId;  // +0xfa0 target id at the last 0x10c5520 update (0 = none)
  float TargetTime;   // +0xfa4 age of the current target
  uint8_t PriorityPosted;  // +0xfa8 message 0xbcb32d6a posted for the current target
  uint8_t padFa9[3];
  float MinAimAngle;  // +0xfac degrees, > 0: minimum angle to the view aim direction
  uint32_t ForcedId;  // +0xfb0 entity id the gather adds as a type-2 record with score 10000
  uint32_t IssueFrame;        // +0xfb4 frame the sweeps were issued, 0 = none pending
  uint8_t AltBuilder;         // +0xfb8 the gather uses builder 0x10c2ca0; no aim sweep
  uint8_t Found;              // +0xfb9
  uint8_t padFba[6];
};
static_assert(offsetof(PerchTargeting, Target) == 0x68 && offsetof(PerchTargeting, Ranked) == 0x198 &&
              offsetof(PerchTargeting, Records) == 0x1e8 && offsetof(PerchTargeting, Count) == 0xdc8 &&
              offsetof(PerchTargeting, View) == 0xf28 && offsetof(PerchTargeting, BreakTime) == 0xf74 &&
              offsetof(PerchTargeting, LockId) == 0xf90 && offsetof(PerchTargeting, MinAimAngle) == 0xfac &&
              offsetof(PerchTargeting, IssueFrame) == 0xfb4 && offsetof(PerchTargeting, Found) == 0xfb9 &&
              offsetof(PerchTargeting, Target.Selected) == 0x18b && sizeof(PerchTargeting) == 0xfc0);

// Collision result hit entry (0x2bf1720 result).
struct CollHitInfo {
  uint8_t pad00[8];
  uint16_t Index;  // +0x8, low 11 bits
  uint16_t padA;
  uint32_t Serial;  // +0xc, low 20 bits
};

// Collision query results, in call order. Results are opaque nonzero tokens.
struct SweepQueries {
  virtual bool Ready(uint32_t sweep) = 0;               // 0x2beead0
  virtual uint64_t Result(uint32_t sweep) = 0;          // Coll_GetResult 0x2beea10, 0 = none; the caller's
                                                        // handle becomes 0xffff (released)
  virtual uint32_t HitKind(uint64_t result) = 0;        // 0x2bf1920(result, 0)
  virtual const CollHitInfo* Hit(uint64_t result) = 0;  // 0x2bf1720(result, 0), null = none
  virtual Vec3 HitPos(uint64_t result) = 0;             // CollResult_HitPosition 0x2bf1a40(result, 0)
};

// 0x14582a0: out->Type = 0, then copies the candidates whose sweeps are done and clear to out (at most max);
// returns the count.
uint32_t CollectSwept(PerchRecord* const* ranked, uint32_t n, PerchRecord* out, uint32_t max, bool debugHits,
                      SweepQueries& q);

// 0x10c4190. frame: the frame counter 0xc10e708; debugHits: the byte 0xb223da3.
void Resolve(PerchTargeting& t, uint32_t frame, bool debugHits, SweepQueries& q);

// 0x10c0f10.
const PerchRecord* ResolvedTarget(PerchTargeting& t, uint32_t frame, bool debugHits, SweepQueries& q);

// 0x10c1e10 (the launch TM's "clear target"): with a target set, LockId = its Id, Lock = 1, LockF94 = 0.5.
void LockTarget(PerchTargeting& t);
// 0x10bfb90 (the launch's lock delay on exit): LockReady = !(v > 0); LockDelay = v when v > 0, else -1.
void SetLockDelay(PerchTargeting& t, float v);
// 0x10c4590.
inline void SetForcedId(PerchTargeting& t, uint32_t id) { t.ForcedId = id; }

}  // namespace msm2::launch
