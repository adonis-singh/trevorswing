// The processor's construction: the constructor 0x10d8490 and the component's first virtual (0x10d7e90, the activation) with the reset 0x10dcfc0 (docs/re/ranged-target.md).
// The image comes out as the original's: the score constants (+0x10010 ..), the pick modes per type (+0xd7f8 / +0xd82c / +0xd860), the default allowed types and target
// mask (+0xa194 / +0xa198), the hold timer (+0x9fe0), the cleared candidates, results and pick records, the yank scoring's defaults (+0xe570). NOT written: the vtable
// pointers (the component's at +0, the ranges' at +0xa1a0, the bias records' at +0xcbf8 + 0x18 i, the yank scoring's at +0xe570 and its remap's at +0xe598: the ports never call
// a virtual), the handle map's header and tables (+0x80 .. +0x5b0: the host keeps the map in its own container, Engine::HandleMap*), the component base's registration
// (+0x1c .. +0x4c) and the engine objects the activation creates (the cache lookup 0xf230a0, the collider component 0x28a42c0, the default selection 0x1f6dc10, the batch
// registration 0x29b9ef0): the caller makes those and passes the HeroPointerCache.
#include <cstring>

#include "msm2/ranged_target.h"
#include "msm2/ranged_target_config.h"
#include "internal.h"

namespace msm2::rt {
namespace {
constexpr size_t kYankScoring = 0xe570;  // HeroRangedTargetYankAttackScoring (0x40 bytes), its StickForwardRemap at +0x28

int StructIndex(const char* name) {
  for (int i = 0; i < int(sizeof cfg::kSelectionStructs / sizeof cfg::kSelectionStructs[0]); ++i)
    if (std::strcmp(cfg::kSelectionStructs[i].name, name) == 0) return i;
  return -1;
}
// A struct's defaults function (vf10): the words it writes, at `at`.
void WriteDefaults(uint8_t* at, int type) {
  for (const cfg::DefaultWord& w : cfg::kSelectionDefaults)
    if (w.type == type) std::memcpy(at + w.offset, &w.value, w.width);
}
}  // namespace

void ResetCandidates(uint8_t* p, bool full) {  // 0x10dcfc0 (without the handle map's clear 0x3096cd0)
  for (size_t k = 0; k < 0x80; ++k) {
    uint8_t* c = p + off::kCandidates + k * kCandidateStride;
    if (full) {
      wr<uint32_t>(c, 0, 0);
      wr<uint64_t>(c, 8, 0);
      wr<uint32_t>(c, 0x10, 0);
      wr<uint64_t>(c, 0x18, 0);
      wr<uint64_t>(c, 0x20, 0);
      wr<uint16_t>(c, 0x28, 0xffff);
    }
    wr<uint16_t>(c, 0x2e, uint16_t(rd<uint16_t>(c, 0x2e) & ~1u));
  }
}

void InitProcessor(uint8_t* p, uint8_t* cache, Engine& e) {
  // the constructor 0x10d8490
  wr<uint32_t>(p, 0x1c, 0);
  wr<uint32_t>(p, 0x44, 0);
  std::memset(p + 0x50, 0, 0x28);
  wr<uint32_t>(p, 0x78, 0);
  for (size_t k = 0; k < 0x80; ++k) std::memset(p + off::kCandidates + k * kCandidateStride, 0, 0x28);
  wr<uint64_t>(p, 0x9f9c, 0);
  wr<uint32_t>(p, 0x9fa4, 0);
  wr<uint64_t>(p, 0x9fe4, 0);
  wr<uint16_t>(p, 0x9fe1, 255);
  p[0x9fe0] = 0xff;
  detail::TimerSet(p + 0x9fe0, 0xff, e);
  for (size_t k = 0; k < 13; ++k) {  // the 13 pick records' leading fields
    const size_t r = 0xd898 + 0xe0 * k;
    wr<uint32_t>(p, r + 8, 0);
    wr<uint64_t>(p, r + 0x10, 0);
    wr<uint32_t>(p, r + 0x1c, 0);
  }
  for (size_t k = 0; k < 27; ++k) wr<uint32_t>(p, 0xe3f8 + 0xc * k, 0);  // the result slots (this frame's and the previous frame's)
  wr<uint32_t>(p, 0xe568, 0);
  for (size_t k = 0; k < 0x80; ++k) wr<uint32_t>(p, off::kOccluders + kOccluderStride * k, 0);
  // the score constants the callbacks return for a rejected candidate (all negative)
  static constexpr uint32_t kRejected[12] = {0xc0400000, 0xc0800000, 0xc0a00000, 0xc0c00000, 0xc0e00000, 0xc1000000,
                                             0xc1100000, 0xc1200000, 0xc1300000, 0xc1400000, 0xc1500000, 0xc1600000};  // -3 .. -14
  for (size_t k = 0; k < 12; ++k) wr<uint32_t>(p, 0x10010 + 4 * k, kRejected[k]);

  // the activation 0x10d7e90
  wr<uint64_t>(p, 0x48, reinterpret_cast<uint64_t>(cache));
  wr<uint64_t>(cache, 0x138, reinterpret_cast<uint64_t>(p));
  std::memset(p + 0xe3f8, 0, 0x90);
  wr<uint64_t>(p, 0xe488, 0);
  wr<uint32_t>(p, 0xe490, 0);
  std::memset(p + 0xd898, 0, 0xb60);
  std::memset(p + 0xa0f8, 0, 0x60);
  wr<uint64_t>(p, 0xa158, 0);
  std::memset(p + 0xa160, 0, 0x30);
  wr<uint32_t>(p, 0xa190, 0);
  std::memset(p + 0x9fe0, 0, 0x90);
  wr<uint64_t>(p, 0xe5b0, 0);
  wr<uint32_t>(p, 0xe5b8, 0);
  // pick modes per type: A (+0xd7f8 + 4 type) and B (+0xd82c) pick how the stick and held directions are searched (0x10d8bf0 kinds), the third table (+0xd860) is the latched stick's
  for (size_t t = 0; t < 13; ++t) {
    wr<uint32_t>(p, 0xd7f8 + 4 * t, 5);
    wr<uint32_t>(p, 0xd82c + 4 * t, 7);
    wr<uint32_t>(p, 0xd860 + 4 * t, 0);
  }
  wr<uint32_t>(p, 0xd7f8 + 4 * 7, 6);
  wr<uint32_t>(p, 0xd7f8 + 4 * 11, 6);
  wr<uint32_t>(p, 0xd82c + 4 * 1, 4);
  wr<uint32_t>(p, 0xd82c + 4 * 8, 4);
  wr<uint32_t>(p, 0xd82c + 4 * 12, 4);
  ResetCandidates(p, true);
  p[0x1000c] &= 0xf0;
  wr<uint16_t>(p, 0xa194, 0x1fff);
  p[0x7c] = 0;
  p[0xa1f0] = 0;
  wr<uint32_t>(p, 0xa198, 7742851);
  wr<uint32_t>(p, 0xa0f4, 0);
  p[0xa1e0] = 0;
  wr<uint64_t>(p, 0xfff8, 0);
  wr<uint64_t>(p, 0x10000, 0);
  wr<uint32_t>(p, 0x10008, 0);
  p[0xffbc] = 0;
  wr<uint32_t>(p, 0xfff4, 0);
  wr<uint64_t>(p, 0xe538, 0);
  wr<uint64_t>(p, 0xe540, 0);
  wr<uint32_t>(p, 0xe548, 0);
  WriteDefaults(p + kYankScoring, StructIndex("HeroRangedTargetYankAttackScoring"));
  WriteDefaults(p + kYankScoring + 0x28, StructIndex("HeroRangedTargetStickForwardRemap"));
  p[0x9fe2] = uint8_t((p[0x9fe2] & 0xf5) | 4);  // the hold timer reads the second game clock
  wr<uint32_t>(p, 0x9fe8, 0);
  detail::TimerSet(p + 0x9fe0, 0, e);
  wr<uint64_t>(p, 0xa09c, 0);
  wr<uint16_t>(p, 0xa194, uint16_t(rd<uint16_t>(p, 0xa194) & ~0x10u));
  wr<uint64_t>(p, 0xa0a4, 0x3f800000);
  wr<uint32_t>(p, 0xa0ac, 0);
  wr<uint64_t>(p, 0xa0b0, 0x3f800000);
}
}  // namespace msm2::rt
