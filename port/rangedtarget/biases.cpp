// Stage 8 (0x10e43e0): the per-query bias records (docs/re/ranged-target.md). Every query that a PerActionData entry accepts gets three floats added at
// +0xcc00 + 0x18 j: the selection's HeightData entry (selection +0x178 + 0xf8 state, state 0 / 1 / 2 by the hero's mode flags) blended by how far the hero's
// elevation lies in the entry's angle range, for a query that is off screen (+0x88), above / below the hero (+0xd0 / +0xf0) and by the screen-height ramps (+0x70,
// +0xb0). Comparisons are the original's vcomiss branches: a NaN takes the `jb` / `jbe` side, never `ja` / `jae`.
#include "msm2/ranged_target.h"
#include "internal.h"

namespace msm2::rt {
namespace {
using detail::Abs;
using detail::C;

struct Corner {
  sf f[4];
};

// The ramp of a screen-space value inside a corner pair: clamp((v - a) / den, 0, 1), or the step when the pair is degenerate.
sf Clamp01(sf v) { return fmin_sse(fmax_sse(v, sf(0.0f)), C(0x3f800000)); }
sf Step(sf v, sf a, sf den) {
  if (Abs(den) > C(0x38d1b717)) return Clamp01((v - a) / den);
  if (!(v >= a)) return sf(0.0f);
  return a < v ? C(0x3f800000) : C(0x3f000000);
}

void AddBias(uint8_t* p, size_t record, sf scale, const uint8_t* h, size_t at) {
  for (size_t k = 0; k < 12; k += 4) wrf(p, record + k, (scale * rdf(h, at + k)) + rdf(p, record + k));
}
}  // namespace

void BiasStage(uint8_t* p, Engine& e) {
  std::memset(p + 0xcbf8, 0, 0xc00);
  const uint8_t* sel = rd<const uint8_t*>(p, off::kSelection);
  uint32_t actions = 0;  // the pick types some enabled PerActionData entry lists (0x1f6bb50 = the entry array at +0x4c8)
  for (uint32_t i = 0; i < rd<uint32_t>(sel, 0x4d0); ++i) {
    const uint8_t* entry = DynArrayData(sel + 0x4c8) + size_t(i) * 0x20;
    if (entry[0xc]) actions |= rd<uint32_t>(entry, 8);
  }
  const uint8_t* height = sel + 0x178;  // HeightData: three entries of 0xf8 bytes
  uint32_t state;
  if (p[0x9fd8] & 0xd)
    state = 2;
  else if (!(p[0x9fd9] & 2))
    state = 0;
  else
    state = rdf(height, 8) > rdf(p, 0x9f98) ? 0 : 1;
  const uint8_t* h = height + size_t(state) * 0xf8;
  const sf deg = rdf(p, 0x9f50) * C(0x42652ee0);
  sf lo = rdf(h, 0x30), hi;
  const bool above = deg > lo;  // seta
  if (above) {
    hi = rdf(h, 0x34);
  } else {
    hi = rdf(h, 0x2c);
    lo = rdf(h, 0x28);
  }
  sf s;  // how far the hero's elevation is in the range
  if (Abs(hi - lo) > C(0x38d1b717))
    s = Clamp01((deg - lo) / (hi - lo));
  else if (!(deg >= lo))
    s = sf(0.0f);
  else
    s = lo < deg ? C(0x3f800000) : C(0x3f000000);

  // the three corner tables (the original's stack objects of 0x20 bytes: floats at +8 .. +0x14), blends of the entry's +0x58 .. +0x64 and +0x40 .. +0x4c corners
  const sf K = C(0x3f733333);
  const sf A0 = rdf(h, 0x58), A1 = rdf(h, 0x5c), A2 = rdf(h, 0x60), A3 = rdf(h, 0x64);
  const sf B0 = rdf(h, 0x40), B1 = rdf(h, 0x44), B2 = rdf(h, 0x48), B3 = rdf(h, 0x4c);
  Corner t[3];
  if (state != 0) {
    sf a2 = A2, a3;
    if (above) {
      a2 = A2 - (A2 + K) * s;
      a3 = A3 - (A3 + K) * s;
    } else {
      a3 = A3 + (A2 - A3) * s;
    }
    const sf a1 = ((K - A1) * s) + A1, a0 = ((K - A0) * s) + A0;
    t[0] = {{a0, a1, a2, a3}};
    sf b2 = B2, b3;
    if (above) {
      b2 = B2 - (B2 + K) * s;
      b3 = B3 - (B3 + K) * s;
    } else {
      b3 = B3 + (B2 - B3) * s;
    }
    t[1] = {{((K - B0) * s) + B0, ((K - B1) * s) + B1, b2, b3}};
    t[2] = {{a0, ((a1 - a0) * s) + a0, ((a2 - a0) * s) + a0, ((a3 - a0) * s) + a0}};
  } else {
    sf a2, a3;
    if (!above) {
      a2 = A2 + (fmax_sse(A2, sf(0.0f)) - A2) * s;
      a3 = A3 + (a2 - A3) * s;
    } else {
      a2 = A2 - (A2 + K) * s;
      a3 = A3 - (A3 + K) * s;
    }
    t[0] = {{((K - A0) * s) + A0, ((K - A1) * s) + A1, a2, a3}};
    sf b2 = B2, b3;
    if (above) {
      b2 = B2 - (B2 + K) * s;
      b3 = B3 - (B3 + K) * s;
    } else {
      b3 = B3 + (B2 - B3) * s;
    }
    const sf b1 = ((K - B1) * s) + B1, b0 = ((K - B0) * s) + B0;
    t[1] = {{b0, b1, b2, b3}};
    t[2] = {{((b0 - b3) * s) + b3, ((b1 - b3) * s) + b3, ((b2 - b3) * s) + b3, b3}};
  }

  const sf heroY = rdf(p, 0x9ef4);
  for (uint8_t j = 0; j < p[off::kQueryCount]; ++j) {
    const size_t q = off::kQueries + size_t(j) * kQueryStride, record = 0xcc00 + 0x18 * size_t(j);
    if (!(rd<uint16_t>(p, q + 4) & actions)) continue;
    const sf qy = rdf(p, q + 0xc);
    const sf top = rdf(p, q + 0x24) + rdf(p, q + 0x2c), bottom = rdf(p, q + 0x24) - rdf(p, q + 0x2c);
    const sf sx = rdf(p, q + 0x20), sw = rdf(p, q + 0x30);
    if (!((sx + sw) >= C(0xbf800000)) || (sx - sw) > C(0x3f800000) || sf(0.0f) > rdf(p, q + 0x28)) {  // off screen
      for (size_t k = 0; k < 12; k += 4) wrf(p, record + k, rdf(h, 0x88 + k) + rdf(p, record + k));
      continue;
    }
    const size_t cand = off::kCandidates + size_t(p[q + 1]) * kCandidateStride;
    bool flag = (rd<uint16_t>(p, cand + 0x2e) >> 10) & 1;
    sf force = sf(0.0f);
    if (const uint64_t bias = e.ComponentFromHandle(rd<uint32_t>(p, cand + 0x18))) {
      if (e.ComponentFlags(bias, 0x8000)) {
        flag = state != 0;
        force = C(0x3f800000);
      }
    }
    uint32_t table = flag;
    if (h[0x98] && ((state == 0 && flag) || (state == 1 && !flag))) {
      const bool below = !((heroY + rdf(h, 0x9c)) >= qy);  // setb
      if (below == (state == 0)) table = 2;
    }
    const Corner& c = t[table];
    if (h[0xc0] && !above && (s * rdf(h, 0xc4)) + heroY > qy) AddBias(p, record, s, h, 0xd0);
    if (h[0xe0] && above && !(((s * rdf(h, 0xe4)) + heroY) >= qy)) AddBias(p, record, s, h, 0xf0);
    const sf f0 = c.f[0], f1 = c.f[1], f2 = c.f[2], f3 = c.f[3];
    const bool dl = f0 > f1, cl = f2 > f3;
    bool ramp = true;
    if (f1 > f2) {  // inverted pair: the query's screen band [bottom, top] decides whether the ramp applies (the original's jump chain at 0x10e4b2c)
      enum { kRamp, kSkip, k3e, k44 } next;
      if (!(top >= f1))
        next = k3e;
      else if (!(bottom > f2))
        next = kSkip;
      else
        next = top > f1 ? k44 : k3e;
      if (next == k3e) next = top >= f2 ? kSkip : k44;
      if (next == k44) next = (bottom > f1 || !(bottom >= f2)) ? kRamp : kSkip;
      ramp = next == kRamp;
    }
    sf x10 = sf(0.0f);
    if (ramp) {
      const sf mid = (f2 + f1) * C(0x3f000000);
      const sf d1 = f0 - f1, d2 = f3 - f2;
      const sf x4 = top > mid ? Step(top, f1, d1) : Step(top, f2, d2);
      const sf x3 = bottom > mid ? Step(bottom, f1, d1) : Step(bottom, f2, d2);
      sf r = x4;
      if (dl) {
        if (cl) r = fmin_sse(x3, x4);
      } else {
        r = cl ? x3 : C(0x3f800000);
      }
      x10 = r < force ? sf(0.0f) : r;
      AddBias(p, record, x10, h, 0x70);
    }
    if (table == 2) AddBias(p, record, h[0xa0] ? x10 : C(0x3f800000), h, 0xb0);
  }
}
}  // namespace msm2::rt
