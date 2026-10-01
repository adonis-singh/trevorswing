#include "msm2/wallprobe.h"

#include <cstring>
#include <utility>

#include "../math/sse.h"

namespace msm2::wallprobe {

using msm2::detail::V3s;
using msm2::detail::S;
using msm2::detail::V3;

namespace {

constexpr Filter kTapFilter = {0xf, 0x202, 3};

// Hero position minus the wall state's offset.
V3s hero(const WallContourProbe& p, World& w) {
  const Vec3 a = w.actorPosition();
  return {sf(a.x) - p.offset.x, sf(a.y) - p.offset.y, sf(a.z) - p.offset.z};
}

float cfg(World& w, int off) {
  float v;
  std::memcpy(&v, w.heroConfig() + off, 4);
  return v;
}

// Hero config reach: +0xbc when sin(+0xc0 degrees) > up.y, else +0xb8.
float reach(const WallContourProbe& p, World& w) {
  const float c = crt_sinf(float(sf(cfg(w, 0xc0)) * sf(0.0174532924f)));
  return c > p.up.y ? cfg(w, 0xbc) : cfg(w, 0xb8);
}

void issue_column(TapRay* rays, const WallContourProbe& p, World& w, auto start_of) {
  for (uint32_t i = 1; i <= 24; i++) {
    TapRay& r = rays[i - 1];
    r.start = start_of(sf(float(int64_t(i))));
    r.dir = {float(-sf(p.normal.x)), float(-sf(p.normal.y)), float(-sf(p.normal.z))};
    r.pending = 1;
    const Vec3 to = {float(sf(r.start.x) - sf(10.0f) * p.normal.x), float(sf(r.start.y) - sf(10.0f) * p.normal.y),
                     float(sf(r.start.z) - sf(10.0f) * p.normal.z)};
    r.handle = w.ray(r.start, to, kTapFilter, 0);
  }
}

void copy_hit(TapHit& h, HitList& r) {
  const Hit& a = r.hits[0];
  h.pos = a.pos;
  h.normal = a.normal;
  h.part = a.part;
  h.flags = a.flags;
}

}  // namespace

void activate(WallContourProbe& p) {
  p.x88 = 0;
  p.active = 0;
  p.up = {0.0f, 1.0f, 0.0f};
  p.rawNormal = {0.0f, 0.0f, 1.0f};
  p.normal = p.rawNormal;
  p.offset = {};
  p.x80 = 0;
  p.x84 = 0;
  reset(p);
}

void reset(WallContourProbe& p) {
  p.fanAPending = 0;
  p.fanBPending = 0;
  p.wallPending = 0;
  p.capPending = 0;
  p.capHit = 0;
  p.upPending = 0;
  p.upHit = 0;
  p.valid = 0;
  p.valid1 = 0;
  p.valid2 = 0;
  std::memset(p.tap, 0, sizeof p.tap);
  std::memset(p.tapHit, 0, sizeof p.tapHit);
  std::memset(p.tap2, 0, sizeof p.tap2);
  std::memset(p.tap2Hit, 0, sizeof p.tap2Hit);
  std::memset(p.contour, 0, sizeof p.contour);
  std::memset(p.range, 0, sizeof p.range);
  std::memset(p.clearHandle, 0, sizeof p - offsetof(WallContourProbe, clearHandle));
  std::memset(p.fanA, 0, sizeof p.fanA);
  std::memset(p.fanB, 0, sizeof p.fanB);
}

void sort_hits(HitList& r) {
  const uint32_t n = r.count;
  if (n <= 1) return;
  Hit* h = r.hits;
  auto t = [h](uint64_t i) { return h[i].t; };
  uint32_t res = 0;
  uint64_t cmp = 0;
  uint32_t i = 1;
  if (n >= 5) {
    uint64_t base = 0, chain = 0;
    for (; int(i) < int(n - 3); i += 4) {
      float b = t(base);
      bool be = !(b > t(i));
      if (!(t(i) >= b)) base = i;
      const uint64_t c1 = be ? chain : i;
      const uint32_t r1 = be ? res : i;
      b = t(base);
      be = !(b > t(i + 1));
      if (!(t(i + 1) >= b)) base = i + 1;
      const uint32_t r2 = be ? r1 : i + 1;
      uint64_t c2 = be ? c1 : i + 1;
      b = t(base);
      if (!(t(i + 2) >= b)) base = i + 2, c2 = i + 2;
      be = !(b > t(i + 2));
      const uint32_t r3 = be ? r2 : i + 2;
      b = t(base);
      be = !(b > t(i + 3));
      if (!(t(i + 3) >= b)) base = i + 3;
      chain = be ? c2 : i + 3;
      res = be ? r3 : i + 3;
    }
    cmp = chain;
  }
  for (; int(i) < int(n); i++) {
    if (t(cmp) > t(i)) res = i, cmp = i;
  }
  if (res) std::swap(h[0], h[res]);
}

void issue_taps(WallContourProbe& p, World& w) {
  const float r = reach(p, w);
  const V3s a = hero(p, w);
  const sf s = fmin_sse(sf(r) - p.heightBase, fmax_sse(sf(p.clearRaw) - sf(0.2f), sf(0.0f)));
  p.tapBase = {float(a.x + s * p.normal.x), float((s * p.normal.y + a.y) + sf(0.3f)), float(s * p.normal.z + a.z)};
  issue_column(p.tap, p, w, [&](sf k) {
    const sf u = k * sf(0.33f);
    return Vec3{float(u * p.up.x + p.tapBase.x), float(u * p.up.y + p.tapBase.y), float(u * p.up.z + p.tapBase.z)};
  });
  p.tap2Base = p.tapBase;
  issue_column(p.tap2, p, w, [&](sf k) {
    return Vec3{p.tap2Base.x, float(k * sf(1.25f) + p.tap2Base.y), p.tap2Base.z};
  });
}

void collect_taps(WallContourProbe& p, World& w) {
  if (!p.tap[0].pending) return;
  const V3s a = hero(p, w);
  for (int i = 0; i < 24; i++) {
    TapRay& q = p.tap[i];
    TapHit& h = p.tapHit[i];
    h.start = q.start;
    h.hit = 0;
    if (HitList* r = w.result(q.handle)) {
      sort_hits(*r);
      copy_hit(h, *r);
      const sf px = h.pos.x, py = h.pos.y, pz = h.pos.z;
      h.up = float(((py - a.y) * p.up.y + (px - a.x) * p.up.x) + (pz - a.z) * p.up.z);
      h.dist = float(((a.x - px) * q.dir.x + (a.y - py) * q.dir.y) + (a.z - pz) * q.dir.z);
      h.hit = 1;
      const uint32_t n = r->count;
      bool wall = (h.flags >> 7) & 1;
      for (uint32_t k = 1; k < n && !wall; k++) {
        const Vec3& b = r->hits[k].pos;
        const sf dx = sf(b.x) - px, dy = sf(b.y) - py, dz = sf(b.z) - pz;
        const sf m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
        const sf inv = sf(1.0f) / m;
        const sf y = dy * inv, z = dz * inv, x = dx * inv;
        const sf len = sqrt_ss((y * y + x * x) + z * z) * m;
        const sf d = sf(0.0f) < m ? len : sf(0.0f);
        if (!(d >= sf(0.5f))) {
          wall = (r->hits[k].flags >> 7) & 1;
          if (wall) h.flags |= 0x80;
        }
      }
    }
    q.pending = 0;
  }
  for (int i = 0; i < 24; i++) {
    TapRay& q = p.tap2[i];
    TapHit& h = p.tap2Hit[i];
    h.start = q.start;
    h.hit = 0;
    if (HitList* r = w.result(q.handle)) {
      copy_hit(h, *r);
      const sf px = h.pos.x, py = h.pos.y, pz = h.pos.z;
      const sf dx = px - a.x;
      h.up = float(((py - a.y) * p.up.y + dx * p.up.x) + (pz - a.z) * p.up.z);
      h.dist = float(((a.y - py) * q.dir.y - dx * q.dir.x) + (a.z - pz) * q.dir.z);
      h.hit = 1;
    }
    q.pending = 0;
  }
}

}  // namespace msm2::wallprobe
