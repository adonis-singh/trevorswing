// The small shared pieces of the processor's pick machinery: the view projection 0x10e3380, the collider slot lookup 0x10d2f20,
// the per-action config entry 0x10e11a0 and the best-entry search 0x10e1020 over the query list.
#include "msm2/ranged_target.h"

namespace msm2::rt {

Vec4 Project(const uint8_t* m, const Vec3& v) {
  const sf y(v.y), x(v.x), z(v.z);
  const sf w = (y * rdf(m, 0x11c) + x * rdf(m, 0x10c)) + (z * rdf(m, 0x12c) + rdf(m, 0x13c));
  const sf inv = sf(1.0f) / w;
  const sf px = ((y * rdf(m, 0x110) + x * rdf(m, 0x100)) + (z * rdf(m, 0x120) + rdf(m, 0x130))) * inv;
  const sf py = ((y * rdf(m, 0x114) + x * rdf(m, 0x104)) + (z * rdf(m, 0x124) + rdf(m, 0x134))) * inv;
  const sf pz = ((y * rdf(m, 0x118) + x * rdf(m, 0x108)) + (z * rdf(m, 0x128) + rdf(m, 0x138))) * inv;
  return {px.v, py.v, pz.v, w.v};
}

const uint8_t* ColliderSlot(const uint8_t* collider, uint32_t handle, int32_t index, Engine& e) {
  if (index == -1) {
    const uint8_t* found = e.HandleMapFind(collider + 0x2b590, handle);
    if (!found) return nullptr;
    index = *found;
  }
  const size_t slot = size_t(int64_t(index) * 0x568);
  return rd<uint32_t>(collider, slot + 0x64) != handle ? nullptr : collider + 0x58 + slot;
}

void FindPerAction(const uint8_t* p, uint8_t* record, bool adoptStickType) {
  wr<uint64_t>(record, rec::kPerAction, 0);
  const uint8_t* cfg = rd<const uint8_t*>(p, off::kSelection);
  const uint32_t bit = 1u << (record[rec::kType] & 31);
  for (uint32_t i = 0; i < rd<uint32_t>(cfg, 0x4d0); ++i) {
    const uint8_t* entry = DynArrayData(cfg + 0x4c8) + size_t(i) * 0x20;
    if (!(rd<uint32_t>(entry, 8) & bit)) continue;
    wr<const uint8_t*>(record, rec::kPerAction, entry);
    if (!adoptStickType) return;
    uint32_t index;
    switch (record[rec::kInstanceType]) {
      case 0:
        if (!entry[0xd]) return;
        index = rd<uint32_t>(entry, 0x10);
        break;
      case 1:
        if (!entry[0x14]) return;
        index = rd<uint32_t>(entry, 0x18);
        break;
      default: return;
    }
    if (index < rd<uint32_t>(cfg, 0x4c0)) record[rec::kInstanceType] = uint8_t(index);
    return;
  }
}

void BestPick(uint8_t* p, uint8_t* record, uint8_t* out, Engine& e) {
  const uint16_t bit = uint16_t(uint32_t(1) << (record[rec::kType] & 31));
  sf best(1e+30f);
  bool callbackFlag = false;
  const uint8_t count = p[off::kQueryCount];
  for (uint8_t i = 0; i < count; ++i) {
    uint8_t* q = p + off::kQueries + size_t(i) * kQueryStride;
    const size_t cand = off::kCandidates + size_t(q[1]) * kCandidateStride;
    if (!(rd<uint16_t>(q, 4) & bit)) continue;
    if (!(rd<uint32_t>(p, cand + cand::kFlags30) & rd<uint32_t>(p, off::kTargetMask))) continue;
    const uint32_t handle = rd<uint32_t>(p, cand + cand::kActorHandle);
    if (rd<uint32_t>(record, rec::kOwnHandle) == handle) {
      const int32_t sub = rd<int32_t>(record, rec::kOwnSub);
      if (sub == -1 || sub == int32_t(rd<int16_t>(q, 2))) continue;
    }
    ScoreOut s{-1.0f, 0};
    e.Score(rd<uint64_t>(record, rec::kCallback), p, &s, q, record);
    const sf score(s.score);
    if (!(score >= sf(0.0f)) ) continue;  // jb: below zero or unordered
    wr<uint16_t>(q, 6, uint16_t(rd<uint16_t>(q, 6) | bit));
    if (score >= best) continue;
    wr<uint32_t>(out, 0, handle);
    callbackFlag = s.flags & 1;
    wr<int32_t>(out, 8, int32_t(rd<int16_t>(q, 2)));
    wr<uint32_t>(out, 4, q[1]);
    best = score;
  }
  if (callbackFlag) wr<uint32_t>(out, 0, 0);
}

uint8_t PickBySetup(uint8_t* p, uint16_t type, uint32_t kind, const Vec3* direction, uint8_t* r, uint8_t flagByte, uint8_t* out,
                    Engine& e) {
  auto pick = [&] {
    r[0xd8] = uint8_t((r[0xd8] & 0xfe) | flagByte);
    BestPick(p, r, out, e);
  };
  switch (kind) {
    case 1:
    case 2:
      if (!SetupStick(p, r, type, kind == 2)) return 0;
      pick();
      return 1;
    case 4:
      if (!SetupTowardTarget(p, r, type, 1, e)) return 0;
      pick();
      return 0;
    case 5:
    case 7:
      if (!SetupDirected(p, r, type, *direction, kind == 5)) return 0;
      pick();
      return 1;
    case 6:
      if (!SetupDirected(p, r, type, *direction, true)) return 0;
      pick();
      if (rd<uint32_t>(out, 0) == 0 && SetupDirected(p, r, type, rd<Vec3>(p, 0xa040), false)) pick();
      return 1;
    default: return 0;
  }
}

}  // namespace msm2::rt
