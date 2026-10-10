// 0x10dd420: the HeroRangedTargetAction types a target qualifies for, from its TargetData bits (docs/re/ranged-target.md).
#include "msm2/ranged_target.h"

namespace msm2::rt {
namespace {
constexpr uint32_t kInvestigateStimulus = 0xadf8f90, kRangedTargetModifier = 0xae9aca0, kHitReactGame = 0xadf08f0;
}

uint32_t CandidateTypes(const uint8_t* p, const uint8_t* candidate, uint32_t flags, uint64_t actor, Engine& e) {
  uint32_t t = (flags & 0x100) ? 0x21u : 0u;
  if (flags & 2) t |= 0x1fdf;
  if (flags & 1) t |= 0x1fdf;
  if ((flags >> 0x12) & 1) t |= 0x21;
  if ((flags >> 0xe) & 1) t |= 2;
  if ((flags >> 0x11) & 1) t |= 0x10;
  if ((flags >> 0x1d) & 1) t |= 0x100;
  if ((flags >> 0x14) & 1) t |= 0x40;
  if ((flags >> 0x15) & 1) t |= 8;
  if ((flags >> 0x16) & 1) t |= 0x80;
  if ((flags & 0x40) && (p[0x9fda] & 1)) t |= 8;
  if ((flags >> 0x18) & 1) {
    bool gate = false;
    if ((p[0x9fda] & 5) == 5) {
      const uint64_t c = candidate ? e.ComponentFromHandle(rd<uint32_t>(candidate, 4)) : e.FindComponent(actor, kInvestigateStimulus);
      gate = c && e.InvestigateGate(c);
    }
    t = gate ? (t | 8) : (t & ~8u);
  }
  if (flags & 0x80) t |= 2;
  if ((flags >> 10) & 1) t |= 0x200;
  if (flags & 0x20) t |= 1;
  if ((flags >> 0xd) & 1) {
    const uint64_t c = candidate ? e.ComponentFromHandle(rd<uint32_t>(candidate, 0x14)) : e.FindComponent(actor, kRangedTargetModifier);
    if (c && e.RangedModifierEnabled(c)) t |= 0x800;
  }
  if (!t) return 0;
  uint32_t result = t | 1;
  if (t & 4) {
    const uint64_t c = e.FindComponent(actor, kHitReactGame);
    if (c && !e.HitReactAccepts(c)) result = (t & ~4u) | 1;
  }
  return result;
}
}  // namespace msm2::rt
