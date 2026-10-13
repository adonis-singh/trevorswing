// 0x10d2330 / 0x10e38c0: the processor's per-candidate requests to the HeroRangedTargetCollider (docs/re/ranged-target.md, stage 6).
#include "msm2/ranged_target.h"

namespace msm2::rt {
namespace {
constexpr uint32_t kTargetData = 0xc24ffc0, kTurretBot = 0xae62560, kMultiTurretBot = 0xae62170;
constexpr size_t kSlotStride = 0x568;
}  // namespace

uint64_t OpenColliderSlot(uint8_t* c, uint32_t handle, uint32_t flags, int32_t slot, Engine& e) {
  if (slot >= 0x80) return 0xffffffffull;
  uint8_t index;
  if (slot != -1) {
    if (rd<uint32_t>(c, size_t(int64_t(slot) * kSlotStride) + 0x64) != handle) return 0xffffffffull;
    index = uint8_t(slot);
  } else {
    const uint8_t* found = e.HandleMapFind(c + 0x2b590, handle);
    if (found) {
      index = *found;
      if (rd<uint32_t>(c, size_t(index) * kSlotStride + 0x64) != handle) return 0xffffffffull;
    } else {
      const int32_t n = e.SlotAllocate(c + 0x2bac0);
      if (n < 0) return 0xffffffffull;
      const uint64_t actor = e.ActorFromHandle(handle);
      if (!actor) return 0xffffffffull;
      index = uint8_t(n);
      const size_t base = size_t(index) * kSlotStride;
      std::memset(c + 0x58 + base, 0, kSlotStride);
      wr<uint32_t>(c, base + 0x64, handle);
      const uint64_t targetData = e.FindComponent(actor, kTargetData);
      wr<uint32_t>(c, base + 0x68, targetData ? e.ComponentWord1c(targetData) : 0);
      wr<uint32_t>(c, base + 0xac, 0x3f800000);
      const uint64_t attached = e.ActorAttached(actor);
      wr<uint32_t>(c, base + 0x5b8, attached ? e.ActorHandle(attached) : 0);
      const uint64_t turret = e.FindComponent(actor, kTurretBot);
      c[base + 0x5bc] = uint8_t((turret != 0) | (c[base + 0x5bc] & 0xfe));
      uint8_t multi = 0;
      if (attached && e.FindComponent(attached, kMultiTurretBot)) multi = 2;
      c[base + 0x5bc] = uint8_t((c[base + 0x5bc] & 0xfd) | multi);
      if (uint8_t* entry = e.HandleMapInsert(c + 0x2b590, handle)) *entry = index;
    }
  }
  const size_t base = size_t(index) * kSlotStride;
  wr<uint32_t>(c, base + 0x58, rd<uint32_t>(c, 0x2b54c));
  wr<uint32_t>(c, base + 0x5c, rd<uint32_t>(c, base + 0x5c) | flags);
  return index;
}

void RequestColliderSlots(uint8_t* p, uint8_t* collider, Engine& e) {
  const uint8_t count = p[off::kCandidateCount];
  if (!count) return;
  const uint8_t aimFlags = p[0x1000c];
  for (uint8_t i = 0; i < count; ++i) {
    const size_t cand = off::kCandidates + size_t(i) * kCandidateStride;
    const uint16_t t = rd<uint16_t>(p, 0x21b0 + size_t(i) * 2);
    const bool carried = (rd<uint32_t>(p, cand + 0x30) & 0x20000000) != 0;
    uint32_t f = 0;
    if (t & 0x102) f = carried ? 0x40u : ((aimFlags & 8) ? 0xa00fu : 0xfu);
    uint32_t g = (t & 4) ? (f | 0xa000) : f;
    if ((t >> 12) & 1) g = (aimFlags & 8) ? (g | 0xa00f) : (g | 0x800f);
    if ((t & 0x40) && (p[0xa194] & 0x40)) g |= 0x2000;
    if (t & 0xc88) g = (aimFlags & 8) ? (g | 0xa0a0) : (g | 0xa0);
    if ((t & 0x10) && (p[0xa194] & 0x10)) g |= carried ? 0x40u : 0x10u;
    if (t & 0x20) {
      if (rd<uint32_t>(p, cand + 0xc) != 0) g |= 0x80;
      if (rd<uint32_t>(p, cand + 0x10) != 0) g |= 0x40;
    }
    if (t == 1 && (p[0x9fda] & 1)) g |= 0x2000;
    const uint64_t slot = OpenColliderSlot(collider, rd<uint32_t>(p, cand + 0x24), g, int32_t(rd<int16_t>(p, cand + 0x28)), e);
    wr<uint16_t>(p, cand + 0x28, uint16_t(slot));
  }
}
}  // namespace msm2::rt
