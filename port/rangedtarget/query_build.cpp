// Stage 5 (0x10e6730) and its location check (0x10e8cf0): the pick types each candidate is valid for this frame (+0x21b0, candidate +0x2c) and the query list (+0xa1f4,
// at most 0xc0 records of 0x38 bytes): one record per usable location of a candidate's body (its joints), with the location's world point, joint, pick types and score
// bias (docs/re/ranged-target.md). Conditions are the original's branches in order; comparisons are its vcomiss branches (`jbe` / `jb` take the unordered side).
#include "msm2/ranged_target.h"
#include "internal.h"

namespace msm2::rt {
namespace {
using detail::Abs;
using detail::C;

constexpr uint32_t kBiasHolder = 0xb6c1c40;  // the ClassInfo stage 5 looks up on the actor for pick bit 6
Mat4 LoadMat(const uint8_t* p) { return rd<Mat4>(p, 0); }

// 0x10e8cf0: is the location usable from the hero's position? Writes the location's world point, the joint index and the type index of the location, and returns either
// 1.0 (usable) or one of the processor's invalid constants (+0x10028 no joint, +0x10010 too far, +0x10014 outside the angle cone). `floatOut` takes the location's weight.
float CheckLocation(uint8_t* p, Vec3* point, uint32_t* subOut, uint32_t* bitOut, uint32_t* floatOut, uint64_t loc, uint64_t td, Engine& e) {
  const sf one = C(0x3f800000);
  const auto word = [&](uint32_t off) { return e.ComponentWord(loc, off); };
  const auto real = [&](uint32_t off) { return sf(__builtin_bit_cast(float, e.ComponentWord(loc, off))); };
  const uint32_t kind = e.LocationKind(loc);
  int32_t joint, type;
  sf half, lo, hi;
  uint32_t bone = 0;
  if (kind == 0x573d4889) {
    joint = e.JointOfSlot(td, int32_t(word(0x2c)));
    type = joint;
    half = real(0xc);
    *floatOut = word(0x14);
    half = Abs(half), lo = -half, hi = half;
  } else if (kind == 0x1e50cd41 || kind == 0xc165d0bf) {
    joint = int32_t(uint8_t(word(0x20)));
    type = joint;
    half = real(0xc);
    *floatOut = word(0x14);
    half = Abs(half), lo = -half, hi = half;
  } else if (kind == 0x5e8a0b4f) {
    int32_t slot = int32_t(word(0x28));
    joint = int32_t(uint8_t(word(0x20)));
    half = real(0x38);
    const uint32_t weight = word(0x14);
    if (slot < 0) slot = joint;
    bone = word(0x54);
    lo = real(0x3c), hi = real(0x40);
    half = Abs(half);
    *floatOut = weight;
    const int32_t count = int32_t(uint8_t(e.ComponentWord(td, 0x1b2)));
    type = joint;
    if (slot < count) type = slot;
  } else {
    return rdf(p, 0x10028).v;
  }
  const float tooFar = rdf(p, 0x10010).v, outside = rdf(p, 0x10014).v, noJoint = rdf(p, 0x10028).v;
  if (joint < 0) return noJoint;

  Mat4 m;
  if (bone) {
    const uint64_t actor = e.ComponentQword(td, 0x10);
    if (!actor) return noJoint;
    const uint8_t* xf = e.ActorTransform(actor);
    if (!xf) return noJoint;
    if (xf[0x5f]) return noJoint;
    m = Mul(LoadMat(e.JointMatrix(xf, bone)), LoadMat(xf));
  } else {
    const uint8_t* record = e.JointRecord(td, uint8_t(joint));
    if (!record) return noJoint;
    const uint8_t* owner = rd<const uint8_t*>(record, 0);
    if (owner && record[0xb1]) {
      const uint8_t* xf = rd<const uint8_t*>(owner, 0);
      m = Mul(LoadMat(record + 0x4c), LoadMat(xf ? xf : e.DefaultTransform()));
    } else if (owner && rd<uint32_t>(record, 0xa4) == 1) {
      const uint8_t* xf = rd<const uint8_t*>(owner, 0);
      m = LoadMat(xf ? xf : e.DefaultTransform());
      m.r[3].y = float(sf(m.r[3].y) + rdf(record, 0x90));
      m.r[3].x = float(sf(m.r[3].x) + rdf(record, 0x8c));
      m.r[3].z = float(sf(m.r[3].z) + rdf(record, 0x94));
      m.r[3].w = 1.0f;
    } else {
      m = LoadMat(record + 0xc);
    }
  }
  const sf px = m.r[3].x, py = m.r[3].y, pz = m.r[3].z;
  const sf reach = real(0x10);
  const sf hx = rdf(p, 0x9ef0), hy = rdf(p, 0x9ef4), hz = rdf(p, 0x9ef8);
  if (reach > sf(0.0f)) {
    const sf dx = hx - px, dy = hy - py, dz = hz - pz;
    if (((dx * dx) + (dy * dy)) + (dz * dz) > reach * reach) return tooFar;
  }
  *subOut = uint32_t(type);  // the sub-location (the record's +2 and the bone): the slot, or the lower of the slot and the joint count
  *point = {float(px), float(py), float(pz)};
  *bitOut = uint32_t(joint);  // the bit tested in the collider slot's masks
  const bool wide = !(half >= C(0x43340000));  // setb: below 180 degrees, or unordered
  const bool tall = lo > C(0xc2b40000) || !(hi >= C(0x42b40000));
  if (!wide && !tall) return one.v;
  const sf dy = hy - py, dx = hx - px, dz = hz - pz;
  const sf lx = ((dy * sf(m.r[0].y)) + (dx * sf(m.r[0].x))) + (dz * sf(m.r[0].z));
  const sf ly = ((dy * sf(m.r[1].y)) + (dx * sf(m.r[1].x))) + (dz * sf(m.r[1].z));
  const sf lz = ((dy * sf(m.r[2].y)) + (dx * sf(m.r[2].x))) + (dz * sf(m.r[2].z));
  if (wide) {
    const sf deg = sf(Atan2(lx.v, lz.v)) * C(0x42652ee0);
    if (deg > half) return outside;
    if (deg < -half || !(deg >= -half)) return outside;
  }
  if (!tall) return one.v;
  const sf deg = sf(NegElev({lx.v, ly.v, lz.v})) * C(0xc2652ee0);
  if (deg < lo || !(deg >= lo)) return outside;
  if (deg <= hi || !(deg > hi)) return one.v;
  return outside;
}
}  // namespace

void QueryStage(uint8_t* p, Engine& e) {
  const sf zero(0.0f);
  const uint8_t count = p[off::kCandidateCount];
  std::memset(p + 0x22b0, 0, 0xd0 * size_t(count));
  p[off::kQueryCount] = 0;
  const uint8_t* cache = rd<const uint8_t*>(p, 0x48);
  const uint8_t* collider = rd<const uint8_t*>(cache, 0x130);
  if (!collider) return;
  const bool anyMode = (p[0x9fd8] & 0x4d) || (p[0x9fd9] & 8);
  if (const uint64_t object = rd<uint64_t>(cache, 0xd0)) e.TargetingTick(object);
  const uint8_t f9 = p[0x9fd9];
  const bool recent = (p[0x9fd8] & 1) && !(p[0x9fd8] & 2);
  const uint32_t lowMask = (p[0x1000c] & 8) ? 0xffffe231u : 0xffffffbbu;
  const uint32_t activeCount = rd<uint32_t>(p, 0x9fc0);
  const PickGlobals& globals = e.Globals();

  const uint8_t* slots[0x80] = {};  // the collider slot of each candidate (pass 1 -> pass 2)
  for (uint8_t k = 0; k < count; ++k) {
    uint8_t* cand = p + off::kCandidates + size_t(k) * kCandidateStride;
    const uint16_t flags = rd<uint16_t>(cand, 0x2e);
    if ((flags & 8) && !(flags & 0x60)) {
      wr<uint16_t>(p, 0x21b0 + 2 * size_t(k), 0);
      wr<uint16_t>(cand, 0x2c, 0);
      continue;
    }
    const uint16_t types = rd<uint16_t>(cand, 0x2a);
    uint32_t v = uint16_t(types & rd<uint16_t>(p, 0xa194));
    wr<uint16_t>(p, 0x21b0 + 2 * size_t(k), uint16_t(v));
    const int16_t slotIndex = rd<int16_t>(cand, 0x28);
    if (slotIndex < 0) {
      wr<uint16_t>(cand, 0x2c, 0);
      continue;
    }
    const uint32_t bits = rd<uint32_t>(cand, 0x30);
    const bool bits20 = (bits & 0x20000000) != 0;
    const uint8_t* S = ColliderSlot(collider, rd<uint32_t>(cand, 0x24), slotIndex, e);
    slots[k] = S;
    const bool b5 = S[0xb5], d5 = S[0xd5], n95 = S[0x95], n75 = S[0x75];
    const sf slotF = rdf(S, 0x55c);
    if (!(b5 && d5) && !(b5 && n95)) {
      if (!bits20) v &= 0xfffffef9;
      if ((!d5 || sf(globals.reachGate) > slotF) && !bits20) v &= ~0x1000u;  // btr edi, 0xc
    }
    if (!n75 && sf(globals.reachGate) > slotF) v &= lowMask;
    if (!S[0x115] && !bits20) v &= 0xffffffef;
    if (!rd<uint64_t>(S, 0x140) && bits20) v &= 0xfffffeef;
    if (!S[0x135] && !rd<uint64_t>(S, 0x250)) v &= 0xfffff377;
    if (types == 1 && !n75) v &= ~1u;

    if (v & 0x20) {
      bool found = false;
      if (!(f9 & 0x10) && rd<uint32_t>(cand, 0xc)) {
        if (const uint64_t c = e.ComponentFromHandle(rd<uint32_t>(cand, 0xc)))
          if (e.ComponentReadyA(c, activeCount))
            if (!recent || !e.ComponentActive(c, (p[0x9fd9] >> 1) & 1)) found = true;
      }
      bool readyB = false;  // asked even when the first check already found one
      if (!(f9 & 0x20) && rd<uint32_t>(cand, 0x10))
        if (const uint64_t c = e.ComponentFromHandle(rd<uint32_t>(cand, 0x10))) readyB = e.ComponentReadyB(c, activeCount);
      if (!found && !readyB) v &= ~0x20u;
    }
    if (v && rd<uint32_t>(cand, 0x14))
      if (const uint64_t c = e.ComponentFromHandle(rd<uint32_t>(cand, 0x14))) v &= ~e.ComponentWord(c, 0x48);
    {
      const uint32_t saved = v;
      const bool mode40000 = (bits & 0x40000) != 0;
      if (anyMode) {
        v &= 0xffffffdf;
        if (!mode40000) v = saved;
      } else if (mode40000) {
        if (((p[0x9fd9] & 2) && !((flags >> 8) & 1)) || ((p[0x9fd8] & 0x10) && !((flags >> 9) & 1))) v &= 0xffffffdf;
      }
    }
    if (v & 0x40) {
      bool ok = false;
      const uint64_t actor = e.ActorFromHandle(rd<uint32_t>(cand, 0x24));
      if (const uint64_t c = actor ? e.FindComponent(actor, kBiasHolder) : 0)
        ok = e.ComponentReach(c, e.ActorPosition(rd<uint64_t>(p, 0x10)), rdf(p, 0xa128).v);
      if (!ok) v &= 0xffffffbf;
    }
    if (!((p[0x9fda] & 1) && types == 1) && v == 1) v = 0;  // a lone bit 0 is no pick, unless the aim mode wants exactly that type
    wr<uint16_t>(cand, 0x2c, uint16_t(v));
    if (uint16_t(v)) {
      if (const uint64_t c = e.ComponentFromHandle(rd<uint32_t>(cand, 8))) {
        const uint16_t w = rd<uint16_t>(cand, 0x2e);
        wr<uint16_t>(cand, 0x2e, (e.ComponentFlagWords(c) & 0x4800) ? uint16_t(w | 0x400) : uint16_t(w & 0xfbff));
      }
    }
  }

  // pass 2: the query records
  Vec3 point = {};  // persists across locations and candidates, as the original's stack slot does
  for (uint8_t k = 0; k < count; ++k) {
    uint8_t* cand = p + off::kCandidates + size_t(k) * kCandidateStride;
    if (!rd<uint16_t>(cand, 0x2c)) continue;
    uint32_t accumulated = 0;
    bool found = false;
    const uint64_t td = e.ComponentFromHandle(rd<uint32_t>(cand, 0));
    const uint64_t body = e.ComponentQword(td, 0x178);
    const uint8_t* S = slots[k];
    const uint32_t locations = e.ComponentWord(body, 0x58);
    for (uint32_t j = 0; j < locations; ++j) {
      if (p[off::kQueryCount] >= 0xc0) break;
      if (!e.JointValid(td, j)) continue;
      const uint64_t loc = e.LocationOf(body, j);
      uint32_t sub = 0, bit = 0;
      uint32_t weight = __builtin_bit_cast(uint32_t, -1.0f);
      const float checked = CheckLocation(p, &point, &sub, &bit, &weight, loc, td, e);
      if (!(sf(checked) >= zero)) {
        bool viaBone = false;
        if (rd<uint32_t>(cand, 0x18))
          if (const uint64_t c = e.ComponentFromHandle(rd<uint32_t>(cand, 0x18)))
            if (e.ComponentWord(c, 0x80) & 0xff) {
              found = viaBone = true;
              point = e.ActorBonePosition(e.ComponentQword(td, 0x10), int32_t(sub));
            }
        if (!viaBone && !found) continue;
      }
      uint32_t v = rd<uint16_t>(cand, 0x2c);
      const uint32_t validBefore = v;
      const uint32_t bits = rd<uint32_t>(cand, 0x30);
      const uint32_t slotFlags = rd<uint32_t>(S, 8);
      if ((slotFlags & 0x40) && !found && !((rd<uint64_t>(S, 0x140) >> (bit & 63)) & 1)) {
        v = (bits & 0x20000000 ? 0xfffffecfu : 0xffffffdfu) & validBefore;
        if (!v) continue;
      }
      if ((slotFlags & 0x80) && !found && !((rd<uint64_t>(S, 0x250) >> (bit & 63)) & 1)) {
        v &= 0xffffffdf;
        if (!v) continue;
      }
      if (!(bits & 0x400)) {
        v &= 0xfffffdff;
        if (!v) continue;
      }
      if (e.LocationKind(loc) == 0xc165d0bf) {
        v &= e.ComponentWord(loc, 0x28);
        if (!v) continue;
      }
      if (v == 1 && !S[0x75] && !found) continue;
      sf score = sf(__builtin_bit_cast(float, weight));
      const uint8_t m9fda = p[0x9fda];
      if (m9fda & 1) {
        const uint8_t* aim = rd<const uint8_t*>(p, 0x9fd0);
        if (rd<uint32_t>(p, 0xa0f4) == 2 && (bits & 2))
          score = fmax_sse(rdf(aim, 0x14), score);
        else if ((m9fda & 2) && (bits & 2))
          score = fmax_sse(rdf(aim, 0x10), score);
        else if ((m9fda & 4) && (bits & 2))
          score = fmax_sse(rdf(aim, 0xc), score) * (C(0x3f800000) - fmax_sse(Abs(rdf(p, 0x9f24)) - C(0x3f34fdf4), zero));
      }
      const uint8_t n = p[off::kQueryCount];
      uint8_t* q = p + off::kQueries + size_t(n) * kQueryStride;
      wr<Vec3>(q, 0x14, point);
      Vec3 where;
      if (bits & 0x20000100) {
        where = point;
      } else {
        where = e.ActorPosition(e.ComponentQword(td, 0x10));
      }
      wr<Vec3>(q, 8, where);
      accumulated |= v;
      q[0] = n;
      q[1] = k;
      wr<uint16_t>(q, 2, uint16_t(sub));
      wr<uint16_t>(q, 4, uint16_t(v));
      wr<uint16_t>(q, 6, 0);
      wrf(q, 0x34, score);
      p[off::kQueryCount] = uint8_t(n + 1);
      wr<uint16_t>(cand, 0x2e, rd<uint16_t>(cand, 0x2e) | 2);
    }
    wr<uint16_t>(cand, 0x2c, uint16_t(accumulated));
  }
  // pass 3: a candidate that put records into the list takes its bias component's rating table
  for (uint8_t k = 0; k < count; ++k) {
    const uint8_t* cand = p + off::kCandidates + size_t(k) * kCandidateStride;
    if (!((rd<uint16_t>(cand, 0x2e) >> 1) & 1) || !rd<uint32_t>(cand, 0x18)) continue;
    if (const uint64_t c = e.ComponentFromHandle(rd<uint32_t>(cand, 0x18)))
      std::memcpy(p + 0x22b0 + 0xd0 * size_t(k), e.ComponentData(c, 0xd8), 0xd0);
  }
}
}  // namespace msm2::rt
