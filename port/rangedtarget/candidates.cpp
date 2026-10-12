// Stage 2 (0x10e72b0) and the candidate add 0x10d8de0: the candidate list of the processor (docs/re/ranged-target.md). Candidate records are 0x38 bytes at
// +0x5b0; the handle map is at +0x80; per-candidate arrays: type words +0x21b0 (u16), ratings +0x22b0 (0xd0), screen data +0x8ab0 (0x20), occlusion +0x9ab0 (8).
#include "msm2/ranged_target.h"

namespace msm2::rt {
namespace {
// ClassInfo RVAs of the components the add looks up on an actor.
constexpr uint32_t kAwareness = 0xae7e600, kWam = 0xb2173d0, kHealth = 0xc21e6b0, kInvestigate = 0xadf8f90, kEnviro = 0xaeadbc0, kMelee = 0xae90a30,
                   kRangedModifier = 0xae9aca0, kBias = 0xb1f6500, kMover = 0xc22b320, kSkin = 0xc246160, kTargetData = 0xc24ffc0;

size_t Cand(size_t index) { return off::kCandidates + index * kCandidateStride; }

// cand +0x2e: the 0x100 / 0x200 bits follow the MeleeInteractable of the candidate's +0x10 handle.
void SetMeleeBits(uint8_t* p, size_t cand, Engine& e) {
  const uint64_t melee = e.ComponentFromHandle(rd<uint32_t>(p, cand + 0x10));
  const MeleeBits bits = melee ? e.MeleeBitsOf(melee) : MeleeBits{false, false};
  uint16_t f = rd<uint16_t>(p, cand + 0x2e);
  f = bits.a ? uint16_t(f | 0x100) : uint16_t(f & ~0x100u);
  f = bits.b ? uint16_t(f | 0x200) : uint16_t(f & ~0x200u);
  wr<uint16_t>(p, cand + 0x2e, f);
}

uint32_t FindWord1c(uint64_t actor, uint32_t classInfo, Engine& e) {
  const uint64_t c = e.FindComponent(actor, classInfo);
  return c ? e.ComponentWord1c(c) : 0;
}
}  // namespace

void AddCandidates(uint8_t* p, uint64_t awareness, const uint8_t* entries, int32_t count, Engine& e) {
  const uint8_t* offscreen = rd<const uint8_t*>(p, off::kSelection) + 0x110;  // the selection's OffscreenData: floats at +0x18 / +0x1c
  const sf hero[3] = {rdf(p, off::kHeroPosition), rdf(p, off::kHeroPosition + 4), rdf(p, off::kHeroPosition + 8)};
  for (int32_t n = 0; n < count; ++n) {
    const uint64_t target = e.ComponentFromHandle(rd<uint32_t>(entries, size_t(n) * 8));
    const TargetDataView t = e.TargetDataOf(target);
    const uint64_t actor = t.actor;
    if (!actor || !t.hasBody || !t.valid) continue;
    const uint32_t handle = e.ActorHandle(actor);
    const uint32_t flags = t.flags;
    if (awareness) {
      const uint64_t a = e.FindComponent(actor, kAwareness);
      if (a && !e.AwarenessVisible(awareness, a)) continue;
    }
    if (flags & 2) {  // a target in the hero's ignore list that the hero faces (cos 1.5708 gate) is skipped
      bool skip = false;
      const int32_t listCount = rd<int32_t>(p, 0x9fb0);
      const uint8_t* list = rd<const uint8_t*>(p, 0x9fa8);
      for (int32_t k = 0; k < listCount; ++k) {
        if (rd<uint32_t>(list, size_t(k) * 4) != handle) continue;
        const Vec3 pos = e.ActorPosition(actor);
        const Vec3 d = Norm({float(hero[0] - sf(pos.x)), float(hero[1] - sf(pos.y)), float(hero[2] - sf(pos.z))});
        const ActorFront front = e.ActorFrontOf(actor);
        sf fx, fy, fz;
        if (!front.present) {
          fx = sf(0.0f), fy = sf(0.0f), fz = sf(1.0f);
        } else if (sf(0.0f) < sf(front.scale)) {
          const sf inv = sf(1.0f) / sf(front.scale);
          fx = inv * sf(front.x), fy = inv * sf(front.y), fz = inv * sf(front.z);
        } else {
          fx = sf(0.0f) * sf(front.x), fy = sf(0.0f) * sf(front.y), fz = sf(0.0f) * sf(front.z);
        }
        const sf dot = (fy * sf(d.y) + fx * sf(d.x)) + fz * sf(d.z);
        if (dot > sf(Cos(FloatFromBits(0x3fc90fdb)))) {  // 1.5708
          skip = true;
          break;
        }
      }
      if (skip) continue;
    }
    const uint8_t* known = e.HandleMapFind(p + 0x80, handle);
    const uint64_t wam = known ? e.ComponentFromHandle(rd<uint32_t>(p, Cand(*known) + 8)) : e.FindComponent(actor, kWam);
    uint64_t health;
    if (wam) {
      health = e.ComponentWord(wam, 0x114) ? 0 : e.ComponentFromHandle(e.ComponentWord(wam, 0x54));
    } else {
      health = e.FindComponent(actor, kHealth);
    }
    if (health && e.HealthVf50(health)) continue;

    size_t cand;
    if (known) {
      cand = Cand(*known);
      if (flags != rd<uint32_t>(p, cand + 0x30) || rd<uint32_t>(p, cand + 4) != 0 || (flags & 0x40)) {
        wr<uint32_t>(p, cand + 0x30, flags);
        wr<uint16_t>(p, cand + 0x2a, uint16_t(CandidateTypes(p, p + cand, flags, actor, e)));
        if (rd<uint16_t>(p, cand + 0x2a) == 0) continue;
      }
      wr<uint32_t>(p, cand + 0x10, FindWord1c(actor, kMelee, e));
    } else {
      if (p[off::kCandidateCount] >= 0x80) continue;
      const uint32_t mask = CandidateTypes(p, nullptr, flags, actor, e);
      if (!mask) continue;
      const uint8_t index = p[off::kCandidateCount];
      p[off::kCandidateCount] = uint8_t(index + 1);
      if (uint8_t* slot = e.HandleMapInsert(p + 0x80, handle)) *slot = index;
      cand = Cand(index);
      wr<uint32_t>(p, cand + 0x24, handle);
      wr<uint32_t>(p, cand, t.handle);
      wr<uint32_t>(p, cand + 4, FindWord1c(actor, kInvestigate, e));
      wr<uint32_t>(p, cand + 8, wam ? e.ComponentWord1c(wam) : 0);
      wr<uint32_t>(p, cand + 0xc, FindWord1c(actor, kEnviro, e));
      wr<uint32_t>(p, cand + 0x10, FindWord1c(actor, kMelee, e));
      wr<uint32_t>(p, cand + 0x14, FindWord1c(actor, kRangedModifier, e));
      wr<uint32_t>(p, cand + 0x18, FindWord1c(actor, kBias, e));
      wr<uint32_t>(p, cand + 0x1c, FindWord1c(actor, kMover, e));
      wr<uint32_t>(p, cand + 0x20, FindWord1c(actor, kSkin, e));
      wr<uint16_t>(p, cand + 0x2e, 0);
      wr<uint16_t>(p, cand + 0x28, 0xffff);
      wr<uint32_t>(p, cand + 0x30, flags);
      wr<uint16_t>(p, cand + 0x2a, uint16_t(mask));
      wr<uint32_t>(p, 0x8ab0 + 0x20 * size_t(index) + 0x10, 0x461c4000);  // 10000.0
      wr<uint32_t>(p, 0x8ab0 + 0x20 * size_t(index) + 0xc, rd<uint32_t>(offscreen, (flags & 3) ? 0x18 : 0x1c));
      wr<uint64_t>(p, 0x8ab0 + 0x20 * size_t(index) + 0x18, 0);
      wr<uint64_t>(p, 0x9ab0 + 8 * size_t(index), 0);
      wr<uint16_t>(p, cand + 0x2e, uint16_t(rd<uint16_t>(p, cand + 0x2e) | 8));
      if (e.ActorCarried(actor)) wr<uint16_t>(p, cand + 0x2e, uint16_t(rd<uint16_t>(p, cand + 0x2e) | 0x40));
      SetMeleeBits(p, cand, e);
    }
    // seen this frame
    if ((rd<uint32_t>(p, cand + 0x30) & 2) && !(rd<uint16_t>(p, cand + 0x2e) & 1)) wr<uint32_t>(p, 0xfff4, rd<uint32_t>(p, 0xfff4) + 1);
    wr<uint16_t>(p, cand + 0x2e, uint16_t(rd<uint16_t>(p, cand + 0x2e) | 1));
    wr<uint16_t>(p, cand + 0x2e, uint16_t(rd<uint16_t>(p, cand + 0x2e) & ~2u));
    const uint64_t skin = e.ComponentFromHandle(rd<uint32_t>(p, cand + 0x20));
    const bool flagged = e.ActorFlagged(actor) || (skin && e.SkinFlagged(skin));
    wr<uint16_t>(p, cand + 0x2e, flagged ? uint16_t(rd<uint16_t>(p, cand + 0x2e) | 0x20) : uint16_t(rd<uint16_t>(p, cand + 0x2e) & ~0x20u));
    SetMeleeBits(p, cand, e);
  }
}

void GatherCandidates(uint8_t* p, Engine& e) {
  p[off::kQueryCount] = 0;
  wr<uint32_t>(p, 0xfff4, 0);
  const uint64_t awareness = e.ComponentFromHandle(rd<uint32_t>(p, 0x54));
  for (int i = 0; i < 0x80; ++i) wr<uint16_t>(p, Cand(i) + 0x2e, uint16_t(rd<uint16_t>(p, Cand(i) + 0x2e) & ~1u));
  for (int k = 0; k < 8; ++k) {
    int32_t count = 0;
    const uint8_t* results = e.HaloQueryResults(rd<uint32_t>(p, 0x58 + 4 * size_t(k)), &count);
    AddCandidates(p, awareness, results, count, e);
  }
  if (rd<int32_t>(p, 0xa0f4) == 2) {
    const uint64_t actor = e.ActorFromHandle(e.AimTargetHandle());
    if (actor) {
      if (const uint64_t td = e.FindComponent(actor, kTargetData)) {
        const uint32_t entry[2] = {e.ComponentWord1c(td), 0};
        AddCandidates(p, awareness, reinterpret_cast<const uint8_t*>(entry), 1, e);
      }
    }
  }
  int64_t listCount = 0;
  const uint8_t* list = e.AimTargetList(&listCount);
  for (int64_t k = 0; k < listCount; ++k) {
    const uint64_t actor = e.ActorFromHandle(rd<uint32_t>(list, size_t(k) * 8));
    if (!actor) continue;
    const uint64_t td = e.FindComponent(actor, kTargetData);
    if (!td) continue;
    const uint32_t entry[2] = {e.ComponentWord1c(td), list[size_t(k) * 8 + 4]};
    AddCandidates(p, awareness, reinterpret_cast<const uint8_t*>(entry), 1, e);
  }
  // drop the candidates not seen this frame: the last one takes their place
  uint8_t count = p[off::kCandidateCount];
  uint8_t i = 0;
  if (count) {
    do {
      if (!(rd<uint16_t>(p, Cand(i) + 0x2e) & 1)) {
        count = uint8_t(count - 1);
        p[off::kCandidateCount] = count;
        e.HandleMapRemove(p + 0x80, rd<uint32_t>(p, Cand(i) + 0x24));
        e.HandleMapSetValue(p + 0x80, rd<uint32_t>(p, Cand(count) + 0x24), i);
        std::memmove(p + Cand(i), p + Cand(count), kCandidateStride);
        wr<uint16_t>(p, 0x21b0 + 2 * size_t(i), rd<uint16_t>(p, 0x21b0 + 2 * size_t(count)));
        std::memmove(p + 0x22b0 + 0xd0 * size_t(i), p + 0x22b0 + 0xd0 * size_t(count), 0xd0);
        std::memmove(p + 0x8ab0 + 0x20 * size_t(i), p + 0x8ab0 + 0x20 * size_t(count), 0x20);
        wr<uint64_t>(p, 0x9ab0 + 8 * size_t(i), rd<uint64_t>(p, 0x9ab0 + 8 * size_t(count)));
        i = uint8_t(i - 1);
      }
      count = p[off::kCandidateCount];
      i = uint8_t(i + 1);
    } while (i < count);
  }
}

}  // namespace msm2::rt
