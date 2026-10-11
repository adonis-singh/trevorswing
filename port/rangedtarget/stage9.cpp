// Stage 9 (0x10e4e90) and the small drivers around the per-type pick: the traversal strike pick 0x10dce10 (type 2 reuses the web strike's pick) and the takedown pick
// 0x10dc620 (type 6), docs/re/ranged-target.md stage 9.
#include "msm2/ranged_target.h"

namespace msm2::rt {

void PickTraversalStrike(uint8_t* p, Engine& e) {
  if (!(p[0xa194] & 4)) return;
  std::memcpy(p + 0xd898 + 2 * 0xe0, p + 0xd898 + 0xe0, 0xe0);  // the type 1 record becomes the type 2 record
  if (rd<uint32_t>(p, 0xe3f8 + 12) == 0) return;             // the web strike pick found nothing
  const size_t cand = off::kCandidates + size_t(int64_t(rd<int32_t>(p, 0xe3f8 + 12 + 4))) * kCandidateStride;
  if (!(p[cand + 0x2c] & 4)) return;
  if (!e.ActorFromHandle(rd<uint32_t>(p, cand + 0x24))) return;
  const uint64_t component = e.ComponentFromHandle(rd<uint32_t>(p, cand + 8));
  if (!component) return;
  const uint32_t words = e.ComponentFlagWords(component);
  if (((words >> 0x15) & 1) && !((words >> 0x17) & 1)) return;
  std::memcpy(p + 0xe3f8 + 24, p + 0xe3f8 + 12, 12);  // the type 1 result becomes the type 2 result
}

void PickTakedown(uint8_t* p, Engine& e) {
  if (!(p[0xa194] & 0x40)) return;
  uint8_t* record = p + 0xd898 + 6 * 0xe0;
  if (rd<int32_t>(p, 0xa0f4) == 1)
    NotPorted("the aim-mode pick setup 0x10e1bd0");
  else
    SetupAimView(p, record, 6, e.Globals().viewCone);
  BestPick(p, record, p + 0xe3f8 + 6 * 12, e);
}

void PickAll(uint8_t* p, Engine& e) {
  // the previous frame's results sit one slot array up (+0xe494), the new ones start empty
  std::memcpy(p + 0xe494, p + 0xe3f8, 13 * 12);
  std::memset(p + 0xe3f8, 0, 13 * 12);
  std::memset(p + 0xd898, 0, 0xb60);
  const int32_t aimMode = rd<int32_t>(p, 0xa0f4);
  if (aimMode == 1) NotPorted("the aim mode 1 picks 0x10daec0");
  if (aimMode == 2) NotPorted("the aim mode 2 picks 0x10dba30");
  const uint8_t flags = p[0x1000c];
  const uint8_t b = uint8_t((flags >> 1) & 1), a = uint8_t(~(flags >> 1) & 1);  // the gadget-vs-melee byte and its complement
  PickType(p, 0, 0, 1, 1, e);
  PickType(p, 1, a, b, 1, e);
  PickTraversalStrike(p, e);
  PickType(p, 3, a, b, 1, e);
  PickThrownObject(p, e);
  PickType(p, 5, 1, 1, 1, e);
  PickTakedown(p, e);
  for (uint16_t type : {7, 10, 11, 12, 8, 9}) PickType(p, type, a, b, 1, e);
}

}  // namespace msm2::rt
