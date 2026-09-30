// HeroPerchTargeting resolve: picks the launch / perch target from the swept candidates.
// 0x10c4190 (resolve), 0x14582a0 (swept candidate filter), 0x10c0f10 (resolve + result).
// docs/re/pointlaunch.md section 6.
#pragma once
#include <cstddef>
#include <cstdint>

#include "msm2/launch_tm.h"

namespace msm2::launch {

struct PerchTargeting {  // first 0xfc0 bytes
  uint8_t pad00[0x68];
  PerchRecord Target;         // +0x68
  PerchRecord* Ranked[10];    // +0x198 candidates in rank order (point into Records)
  PerchRecord Records[10];    // +0x1e8
  uint32_t Count;             // +0xdc8
  uint8_t padDcc[0x1e8];
  uint32_t IssueFrame;        // +0xfb4 frame the sweeps were issued, 0 = none pending
  uint8_t padFb8;
  uint8_t Found;              // +0xfb9
  uint8_t padFba[6];
};
static_assert(offsetof(PerchTargeting, Target) == 0x68 && offsetof(PerchTargeting, Ranked) == 0x198 &&
              offsetof(PerchTargeting, Records) == 0x1e8 && offsetof(PerchTargeting, Count) == 0xdc8 &&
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

// 0x14582a0: copies the candidates whose sweeps are done and clear to out (at most max), returns the count.
uint32_t CollectSwept(PerchRecord* const* ranked, uint32_t n, PerchRecord* out, uint32_t max, bool debugHits,
                      SweepQueries& q);

// 0x10c4190. frame: the frame counter 0xc10e708; debugHits: the byte 0xb223da3.
void Resolve(PerchTargeting& t, uint32_t frame, bool debugHits, SweepQueries& q);

// 0x10c0f10.
const PerchRecord* ResolvedTarget(PerchTargeting& t, uint32_t frame, bool debugHits, SweepQueries& q);

}  // namespace msm2::launch
