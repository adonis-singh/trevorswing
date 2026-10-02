#include "msm2/wallprobe.h"

#include <bit>
#include <cstring>
#include <utility>

#include "../math/sse.h"

namespace msm2::wallprobe {

using msm2::detail::V3s;
using msm2::detail::S;
using msm2::detail::V3;
using msm2::detail::F;

namespace {

constexpr Filter kTapFilter = {0xf, 0x202, 3};

// Hero position minus the wall state's offset.
V3s hero(const WallContourProbe& p, World& w) {
  const Vec3 a = w.actorPosition();
  return {sf(a.x) - p.offset.x, sf(a.y) - p.offset.y, sf(a.z) - p.offset.z};
}

// Hero config reach: +0xbc when sin(+0xc0 degrees) > up.y, else +0xb8.
float reach(const WallContourProbe& p, World& w) {
  const uint8_t* hc = w.heroConfig();
  float angle, v;
  std::memcpy(&angle, hc + 0xc0, 4);
  const float c = crt_sinf(float(sf(angle) * sf(0.0174532924f)));
  std::memcpy(&v, hc + (c > p.up.y ? 0xbc : 0xb8), 4);
  return v;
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

uint32_t entity_of(World& w, const Hit& h) { return hit_entity(w, h); }

// Projection parameter of `q` on the line start + t * dir; 0 when |dir|^2 <= 1e-15.
sf line_t(sf dot, sf dd) { return sf(1e-15f) < fabs_bits(dd) ? dot / dd : sf(0.0f); }
void copy_hit(TapHit& h, HitList& r) {
  const Hit& a = r.hits[0];
  h.pos = a.pos;
  h.normal = a.normal;
  h.part = a.part;
  h.flags = a.flags;
}

// (x, 0, z) of `n` normalized, scaled by the larger of |x| and |z| first; `n` flattened when both are 0.
Vec3 flat_normal(const Vec3& n) {
  sf x = n.x, z = n.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  if (m > sf(0.0f)) {
    const sf inv = sf(1.0f) / m;
    const sf sx = inv * x, sz = inv * z;
    const sf r = sf(1.0f) / sqrt_ss(sz * sz + sx * sx);
    x = r * sx, z = r * sz;
  }
  return {float(x), 0.0f, float(z)};
}

}  // namespace

void activate(WallContourProbe& p) {
  p.x88 = 0;
  p.active = 0;
  p.up = {0.0f, 1.0f, 0.0f};
  p.rawNormal = {0.0f, 0.0f, 1.0f};
  p.normal = p.rawNormal;
  p.offset = {};
  p.laneAngle = 0.0f;
  p.x84 = 0;
  reset(p);
}

void macro_enter(WallContourProbe& p) {
  p.clearFirst = !p.active;
  p.active = 1;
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
  std::memset(&p.hunt, 0, sizeof p.hunt);
  std::memset(p.clearHandle, 0, sizeof p - offsetof(WallContourProbe, clearHandle));
  std::memset(&p.fanA, 0, sizeof p.fanA);
  std::memset(&p.fanB, 0, sizeof p.fanB);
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

void issue_ground(WallContourProbe& p, World& w) {
  Filter f = {0xf, 0x200, 4};
  const Vec3 a = w.actorPosition();
  const sf az = sf(a.z) - p.offset.z, ay = sf(a.y) - p.offset.y, ax = sf(a.x) - p.offset.x;
  const sf s = fmin_sse(fmax_sse(sf(p.clearRaw) - sf(0.3f), sf(0.0f)), sf(0.75f));
  p.wallStart = {float(s * p.normal.x + ax), float((s * p.normal.y + ay) + sf(0.3f)), float(s * p.normal.z + az)};
  const sf dx = -sf(p.normal.x), dy = -sf(p.normal.y), dz = -sf(p.normal.z);
  p.wallDir = {float(dx), float(dy), float(dz)};
  sf sz = dx, sx = p.normal.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(dx), sf(0.0f)), fabs_bits(sx));
  if (m > sf(0.0f)) {
    const sf inv = sf(1.0f) / m;
    const sf z = dx * inv, x = inv * sx;
    const sf r = sf(1.0f) / sqrt_ss(x * x + z * z);
    sz = r * z, sx = r * x;
  }
  const sf ten = 10.0f;
  const Vec3& S = p.wallStart;
  Vec3 from = S;
  Vec3 to = {float(ten * p.wallDir.x + from.x), float(sf(from.y) + dy * ten), float(sf(from.z) + dz * ten)};
  p.wallHandle[0] = w.sweep(from, to, 0.2f, f);
  p.wallHandle[3] = w.ray(from, to, f, 0);
  f.maxHits = 1;
  auto issue = [&](const Vec3& o) {
    from = o;
    to = {float(ten * p.wallDir.x + o.x), float(ten * p.wallDir.y + o.y), float(ten * p.wallDir.z + o.z)};
    return w.ray(from, to, f, 0);
  };
  auto sweep = [&](const Vec3& o) {
    from = o;
    to = {float(ten * p.wallDir.x + o.x), float(ten * p.wallDir.y + o.y), float(ten * p.wallDir.z + o.z)};
    return w.sweep(from, to, 0.2f, f);
  };
  const Vec3 up5 = {S.x, float(sf(S.y) + sf(0.5f)), S.z};
  p.wallHandle[1] = sweep(up5);
  p.wallHandle[4] = issue(up5);
  const Vec3 up10 = {S.x, float(sf(1.0f) + S.y), S.z};
  p.wallHandle[2] = sweep(up10);
  p.wallHandle[5] = issue(up10);
  p.wallHandle[6] = issue({S.x, float(sf(0.15f) + S.y), S.z});
  p.wallHandle[7] = issue({S.x, float(sf(S.y) - sf(0.15f)), S.z});
  sz = sz * sf(0.15f), sx = sx * sf(0.15f);
  p.wallHandle[8] = issue({float(sx + S.x), S.y, float(sz + S.z)});
  p.wallHandle[9] = issue({float(sf(S.x) - sx), S.y, float(sf(S.z) - sz)});
  p.wallPending = 1;
}

void collect_ground(WallContourProbe& p, World& w) {
  if (!p.wallPending) return;
  p.wallPending = 0;
  HitList* R[10];
  for (int i = 0; i < 10; i++) {
    R[i] = w.result(p.wallHandle[i]);
    if (R[i]) sort_hits(*R[i]);
  }
  if (!R[0]) {
    p.valid = p.valid1 = p.valid2 = 0;
    return;
  }
  const Vec3 P = R[0]->hits[0].pos;
  const Vec3& S = p.wallStart;
  const Vec3& D = p.wallDir;
  {
    const sf dxx = sf(D.x) * D.x;
    const sf dd = (sf(D.y) * D.y + dxx) + sf(D.z) * D.z;
    const sf px = (sf(P.x) - S.x) * D.x;
    const sf dot = ((sf(P.y) - S.y) * D.y + px) + (sf(P.z) - S.z) * D.z;
    const sf t = line_t(dot, dd);
    p.point = {float(t * D.x + S.x), float(t * D.y + S.y), float(t * D.z + S.z)};
    const sf dd2 = (sf(D.y) * D.y + dxx) + sf(D.z) * D.z;
    const sf dot2 = ((sf(P.y) - S.y) * D.y + px) + (sf(P.z) - S.z) * D.z;
    const sf t2 = line_t(dot2, dd2);
    p.point2 = {float(sf(D.x) * t2 + S.x), float(sf(D.y) * t2 + S.y), float(sf(D.z) * t2 + S.z)};
  }
  p.wallEntity = entity_of(w, R[0]->hits[0]);
  p.wallPart = R[0]->hits[0].part;
  p.valid = 1;
  for (int i = 0; i < 3; i++) {
    p.wallFlags[i] = 0;
    HitList* r = R[i];
    if (!r) continue;
    p.wallFlags[i] = r->hits[0].flags;
    if (!(p.wallFlags[i] & 0x280)) continue;
    for (uint32_t k = 1; k < r->count; k++) {
      const Vec3& q = r->hits[k].pos;
      const sf dy = sf(q.y) - P.y, dz = sf(q.z) - P.z, dx = sf(q.x) - P.x;
      const sf m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
      const sf inv = sf(1.0f) / m;
      const sf x = inv * dx, y = inv * dy, z = inv * dz;
      if (!(r->hits[k].flags & 0x280)) continue;
      const sf len = sqrt_ss((y * y + x * x) + z * z) * m;
      const sf d = sf(0.0f) < m ? len : sf(0.0f);
      if (!(d >= sf(0.45f))) p.wallFlags[i] |= r->hits[k].flags;
    }
  }
  sf best = ((sf(P.x) - S.x) * D.x + (sf(P.y) - S.y) * D.y) + (sf(P.z) - S.z) * D.z;
  Vec3 side[2] = {};
  for (int j = 0; j < 2; j++) {
    HitList* r = R[1 + j];
    if (!r) continue;
    p.sidePoint[j] = r->hits[0].pos;
    const Vec3 q = r->hits[0].pos;
    const sf dq = ((sf(q.x) - S.x) * D.x + (sf(q.y) - S.y) * D.y) + (sf(q.z) - S.z) * D.z;
    if (!(dq >= best)) {
      const sf dd = (sf(D.x) * D.x + sf(D.y) * D.y) + sf(D.z) * D.z;
      const sf t = line_t(dq, dd);
      p.point = {float(sf(D.x) * t + S.x), float(sf(D.y) * t + S.y), float(sf(D.z) * t + S.z)};
      p.wallEntity = entity_of(w, r->hits[0]);
      best = dq;
    }
    const Vec3 na = r->hits[0].normal;
    const Vec3 nb = R[4 + j] ? R[4 + j]->hits[0].normal : na;
    if (fabs_bits(sf(na.y) - nb.y) > sf(0.05f)) {
      side[j] = fabs_bits(sf(na.y)) >= fabs_bits(sf(nb.y)) ? nb : na;
    } else {
      const sf mx = -sf(D.x), my = -sf(D.y), mz = -sf(D.z);
      const sf db = (mx * nb.x + sf(nb.y) * my) + sf(nb.z) * mz;
      const sf da = (mx * na.x + sf(na.y) * my) + sf(na.z) * mz;
      side[j] = db > da ? nb : na;
    }
  }
  {
    const Vec3 na = R[0]->hits[0].normal;
    const Vec3 nb = R[3] ? R[3]->hits[0].normal : na;
    const sf mx = -sf(D.x), my = -sf(D.y), mz = -sf(D.z);
    const sf da = (my * na.y + mx * na.x) + mz * sf(na.z);
    const sf db = (my * nb.y + mx * nb.x) + mz * sf(nb.z);
    sf face = fmax_sse(db, da);
    p.wallNormal = db > da ? nb : na;
    if (!(face >= sf(0.9f))) {
      for (int i = 6; i < 10; i++) {
        if (!R[i]) continue;
        const Vec3 n = R[i]->hits[0].normal;
        const sf d = -(((sf(n.x) * D.x) + sf(n.y) * D.y) + sf(n.z) * D.z);
        if (d > face) p.wallNormal = n, face = d;
      }
    }
  }
  auto nonzero = [](float v) { return v < 0.0f || v > 0.0f; };
  for (const Vec3& n : side)
    if (nonzero(n.x) || nonzero(n.y) || nonzero(n.z)) p.wallNormal = SlerpDir(p.wallNormal, n, 0.33f);
  p.valid1 = R[1] ? uint8_t((p.wallFlags[1] >> 7) & 1) : 0;
  p.valid2 = R[2] ? uint8_t((p.wallFlags[2] >> 7) & 1) : 0;
}

void issue_body(WallContourProbe& p, World& w) {
  const Vec3 a = w.actorPosition();
  const sf az = sf(a.z) - p.offset.z, ay = sf(a.y) - p.offset.y;
  const sf s = fmin_sse(sf(p.clearance), fmax_sse((sf(p.clearRaw) - p.radius) - sf(0.05f), sf(0.0f)));
  const sf nx = p.normal.x;
  p.capStart = {float(nx * s + (sf(a.x) - p.offset.x)), float(s * p.normal.y + ay), float(s * p.normal.z + az)};
  p.capDir = p.up;
  const sf wy = p.wallNormal.y;
  if (p.valid && !(wy >= sf(0.0f)) && wy > sf(-0.1f) && !(sf(0.95f) >= sf(p.up.y))) {
    bool flat = true;
    for (int i = 0; i < 4 && flat; i++) {
      const TapHit& h = p.tap2Hit[i];
      if (!h.hit) {
        flat = false;
        break;
      }
      const Vec3& wn = p.wallNormal;
      const sf d = (sf(h.normal.y) * wn.y + sf(h.normal.x) * wn.x) + sf(wn.z) * h.normal.z;
      if (!(d >= sf(0.98f))) flat = false;
    }
    if (flat) {
      sf sz = nx, sx = -sf(p.normal.z);
      const sf m = fmax_sse(fabs_bits(sx), fmax_sse(fabs_bits(sz), sf(0.0f)));
      if (m > sf(0.0f)) {
        const sf inv = sf(1.0f) / m;
        const sf z = inv * sz, x = inv * sx;
        const sf r = sf(1.0f) / sqrt_ss(x * x + z * z);
        sz = r * z, sx = r * x;
      }
      const Vec3& wn = p.wallNormal;
      const sf k = sz * wn.z + sx * wn.x;
      const Vec3 v = {float(sf(wn.x) - sx * k), wn.y, float(sf(wn.z) - sz * k)};
      p.capDir = Rotate(p.capDir, QuatFromTo(p.normal, v));
    }
  }
  const sf r = p.radius;
  const Vec3 top = {p.capStart.x, float((sf(p.capStart.y) + r) + sf(0.3f)), p.capStart.z};
  const Vec3 bottom = {p.capStart.x, float(sf(p.capStart.y) + (sf(1.6f) - r)), p.capStart.z};
  const sf thirty = 30.0f;
  const Vec3 move = {float(thirty * p.capDir.x), float(thirty * p.capDir.y), float(thirty * p.capDir.z)};
  p.capHandle = w.capsule(bottom, top, p.radius, move, {3, 0, 1});
  p.capPending = 1;
}

void issue_fan(Fan& f, World& w, const Vec3& dir, const Vec3& o, const Filter& flt, bool raised, bool single) {
  const sf r = single ? sf(0.35f) : sf(0.4f);
  sf sx = dir.z, sz = -sf(dir.x);
  const sf m = fmax_sse(fmax_sse(fabs_bits(sz), sf(0.0f)), fabs_bits(sx));
  if (m > sf(0.0f)) {
    const sf inv = sf(1.0f) / m;
    const sf z = inv * sz, x = inv * sx;
    const sf l = sf(1.0f) / sqrt_ss(z * z + x * x);
    sx = l * x, sz = l * z;
  }
  sf loY = (sf(o.y) + r) + sf(0.25f);
  sf hiY = (sf(1.8f) - r) + o.y;
  if (raised) {
    hiY = sf(o.y) + sf(0.5f);
    loY = sf(o.y) - sf(0.5f);
  }
  const Vec3 lo = {o.x, float(loY), o.z}, hi = {o.x, float(hiY), o.z};
  const sf L = sf(1e-4f) < sf(f.range) ? sf(f.range) : sf(6.5f);
  const sf s1x = sx * sf(0.1f), s1z = sz * sf(0.1f);
  const sf Dx = sf(dir.x) * L, Dy = sf(dir.y) * L, Dz = sf(dir.z) * L;
  f.ray[0].start = lo;
  f.ray[0].end = {float(sf(lo.x) + Dx), float(loY + Dy), float(sf(lo.z) + Dz)};
  const sf s2x = sx * sf(0.35f), s2z = sz * sf(0.35f);
  f.ray[0].hit = 0;
  f.ray[0].handle = w.sweep(lo, f.ray[0].end, float(r), flt);
  f.ray[1].hit = 0;
  if (single) {
    f.ray[1].handle = kNoProbe;
    f.dir = dir;
    return;
  }
  f.ray[1].start = hi;
  f.ray[1].end = {float(Dx + hi.x), float(Dy + hiY), float(Dz + hi.z)};
  f.ray[1].handle = w.sweep(hi, f.ray[1].end, float(r), flt);
  const float md = f.minDist;
  if (f.sweepsOnly && !(md < 1e30f || md > 1e30f)) {
    f.dir = dir;
    return;
  }
  auto ray = [&](FanRay& q, const Vec3& s, const Vec3& e) {
    q.start = s;
    q.end = e;
    q.hit = 0;
    q.handle = w.ray(s, e, flt, 0);
  };
  Vec3 s = {float(s2x + lo.x), lo.y, float(s2z + lo.z)};
  ray(f.ray[2], s, {float(Dx + s.x), float(Dy + loY), float(Dz + s.z)});
  s = {float(s1x + lo.x), lo.y, float(s1z + lo.z)};
  ray(f.ray[3], s, {float(sf(s.x) + Dx), float(Dy + loY), float(sf(s.z) + Dz)});
  s = {float(sf(lo.x) - s1x), lo.y, float(sf(lo.z) - s1z)};
  ray(f.ray[4], s, {float(sf(s.x) + Dx), float(Dy + loY), float(sf(s.z) + Dz)});
  s = {float(sf(lo.x) - s2x), lo.y, float(sf(lo.z) - s2z)};
  ray(f.ray[5], s, {float(sf(s.x) + Dx), float(Dy + loY), float(sf(s.z) + Dz)});
  s = {float(s2x + hi.x), hi.y, float(s2z + hi.z)};
  ray(f.ray[6], s, {float(sf(s.x) + Dx), float(Dy + hiY), float(sf(s.z) + Dz)});
  s = {float(s1x + hi.x), hi.y, float(s1z + hi.z)};
  ray(f.ray[7], s, {float(sf(s.x) + Dx), float(Dy + hiY), float(sf(s.z) + Dz)});
  s = {float(sf(hi.x) - s1x), hi.y, float(sf(hi.z) - s1z)};
  ray(f.ray[8], s, {float(sf(s.x) + Dx), float(Dy + hiY), float(sf(s.z) + Dz)});
  s = {float(sf(hi.x) - s2x), hi.y, float(sf(hi.z) - s2z)};
  ray(f.ray[9], s, {float(Dx + s.x), float(Dy + hiY), float(Dz + s.z)});
  f.dir = dir;
}

void collect_fan_ray(FanRay& r, World& w) {
  HitList* h = w.live(r.handle) ? w.result(r.handle) : nullptr;
  if (!h) {
    r.dist = 100.0f;
    r.solid = r.wall = r.flag9 = r.hit = 0;
    return;
  }
  sf dx = sf(r.end.x) - r.start.x, dy = sf(r.end.y) - r.start.y, dz = sf(r.end.z) - r.start.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
  if (m > sf(0.0f)) {
    const sf inv = sf(1.0f) / m;
    const sf y = inv * dy, z = inv * dz, x = inv * dx;
    const sf l = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
    dx = l * x, dy = l * y, dz = l * z;
  }
  const Hit& a = h->hits[0];
  r.entity = entity_of(w, a);
  r.pos = a.pos;
  sf fx = a.normal.x, fz = a.normal.z;
  const sf m2 = fmax_sse(fmax_sse(fabs_bits(fz), sf(0.0f)), fabs_bits(fx));
  if (m2 > sf(0.0f)) {
    const sf inv = sf(1.0f) / m2;
    const sf x = inv * fx, z = inv * fz;
    const sf l = sf(1.0f) / sqrt_ss(z * z + x * x);
    fx = l * x, fz = l * z;
  }
  r.flat = {float(fx), 0.0f, float(fz)};
  r.normal = a.normal;
  const sf sq = (fx * fx + sf(0.0f) * sf(0.0f)) + fz * fz;
  if (!(sq >= sf(0.001f))) r.flat = r.normal;
  r.dist = float(((sf(r.pos.y) - r.start.y) * dy + (sf(r.pos.x) - r.start.x) * dx) + (sf(r.pos.z) - r.start.z) * dz);
  r.hit = 1;
  r.wall = (a.flags >> 7) & 1;
  r.flag9 = (a.flags >> 9) & 1;
  r.solid = (a.flags & 3) != 0;
  r.part = a.part;
}

void collect_fan(Fan& f, World& w, float limit) {
  for (FanRay& r : f.ray) collect_fan_ray(r, w);
  FanRay* R = f.ray;
  f.part = R[0].part;
  f.okA = f.okB = 0;
  f.minDist = 1e30f;
  sf md = 1e30f;
  if (R[0].hit) md = fmin_sse(sf(R[0].dist), md), f.minDist = float(md);
  if (R[1].hit) md = fmin_sse(sf(R[1].dist), md), f.minDist = float(md);
  bool a = false;
  if (R[0].hit && R[1].hit && !(fabs_bits(sf(R[0].dist) - R[1].dist) >= sf(1.05f))) {
    a = R[3].wall && R[4].wall && R[7].wall && R[8].wall;
    if (a) f.okA = 1;
    if (R[3].flag9 && R[4].flag9 && R[7].flag9 && R[8].flag9) f.okB = 1;
  }
  if (!(md >= sf(limit))) f.okA = 0;
  auto clear = [](const FanRay& q, uint8_t bit) { return !(q.hit && !bit); };
  const bool wallLo = clear(R[2], R[2].wall) && clear(R[5], R[5].wall);
  const bool wallHi = clear(R[6], R[6].wall) && clear(R[9], R[9].wall);
  const bool f9Lo = clear(R[2], R[2].flag9) && clear(R[5], R[5].flag9);
  const bool f9Hi = clear(R[6], R[6].flag9) && clear(R[9], R[9].flag9);
  const sf nearLo = fmin_sse(sf(R[4].dist), sf(R[3].dist)), farLo = fmin_sse(sf(R[5].dist), sf(R[2].dist));
  const bool openLo = farLo > nearLo - sf(0.4f);
  const sf farHi = fmin_sse(sf(R[9].dist), sf(R[6].dist)), nearHi = fmin_sse(sf(R[8].dist), sf(R[7].dist));
  const bool openHi = farHi > nearHi - sf(0.4f);
  if (!((wallLo || openLo) && (wallHi || openHi))) f.okA = 0;
  if (!((f9Lo || openLo) && (f9Hi || openHi))) f.okB = 0;
  const Vec3 s1 = SlerpDir(R[3].flat, R[4].flat, 0.5f), s2 = SlerpDir(R[7].flat, R[8].flat, 0.5f);
  const Vec3 s3 = SlerpDir(R[3].normal, R[4].normal, 0.5f), s4 = SlerpDir(R[7].normal, R[8].normal, 0.5f);
  sf ax = sf(s1.x) + s2.x, ay = sf(s1.y) + s2.y, az = sf(s1.z) + s2.z;
  sf bx = sf(s3.x) + s4.x, by = sf(s3.y) + s4.y, bz = sf(s3.z) + s4.z;
  sf n = 2.0f;
  auto add = [&](const FanRay& q) {
    ax = ax + q.flat.x, ay = ay + q.flat.y, az = az + q.flat.z;
    bx = bx + q.normal.x, by = by + q.normal.y, bz = bz + q.normal.z;
  };
  if (R[2].wall || R[2].flag9) add(R[2]), n = 3.0f;
  if (R[5].wall || R[5].flag9) add(R[5]), n = n + sf(1.0f);
  if (R[6].wall || R[6].flag9) add(R[6]), n = n + sf(1.0f);
  if (R[9].wall || R[9].flag9) add(R[9]), n = n + sf(1.0f);
  const sf inv = sf(1.0f) / n;
  const Vec3 n1 = Norm(Vec3{float(ax * inv), float(ay * inv), float(az * inv)});
  sf x = bx * inv, y = inv * by, z = bz * inv;
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (m > sf(0.0f)) {
    const sf i2 = sf(1.0f) / m;
    y = i2 * y, z = i2 * z, x = i2 * x;
    const sf l = sf(1.0f) / sqrt_ss((y * y + x * x) + z * z);
    x = l * x, y = l * y, z = l * z;
  }
  if (fabs_bits(y) > sf(0.68f)) f.okA = 0;
  auto agrees1 = [&](const Vec3& v) {
    return ((sf(n1.y) * v.y + sf(n1.x) * v.x) + sf(n1.z) * v.z) >= sf(0.95f);
  };
  auto agrees2 = [&](const Vec3& v) { return ((y * v.y + x * v.x) + z * v.z) >= sf(0.95f); };
  if (agrees1(R[3].flat) && agrees1(R[4].flat) && agrees1(R[7].flat) && agrees1(R[8].flat) &&
      agrees2(R[3].normal) && agrees2(R[4].normal) && agrees2(R[7].normal) && agrees2(R[8].normal)) {
    const float d = R[0].dist > R[1].dist ? R[1].dist : R[0].dist;
    f.dist = d;
    f.point = {float(sf(d) * f.dir.x + R[0].start.x), float(sf(d) * f.dir.y + R[0].start.y),
               float(sf(d) * f.dir.z + R[0].start.z)};
    f.normal = n1;
    f.normal2 = {float(x), float(y), float(z)};
    f.entity = R[0].entity;
  } else {
    f.okA = f.okB = 0;
  }
}

void issue_lane_fan(WallContourProbe& p, World& w) {
  std::memset(&p.fanB, 0, sizeof p.fanB);
  const Vec3 v = w.lane(p.normal, p.laneAngle);
  if (sf(v.y) > sf(0.9f)) return;
  const Vec3& n = p.normal;
  const sf vy = sf(v.y) - v.y;
  const sf d = (sf(v.x) * n.x + vy * n.y) + sf(v.z) * n.z;
  sf tz = sf(v.z) - d * n.z, ty = vy - d * n.y, tx = sf(v.x) - d * n.x;
  const sf m = fmax_sse(fabs_bits(tx), fmax_sse(fabs_bits(tz), fabs_bits(ty)));
  if (m > sf(0.0f)) {
    const sf inv = sf(1.0f) / m;
    const sf z = inv * tz, y = inv * ty, x = tx * inv;
    const sf l = sf(1.0f) / sqrt_ss((x * x + y * y) + z * z);
    tz = z * l, ty = y * l, tx = x * l;
  }
  const Vec3 dir = {float(tx), float(ty), float(tz)};
  const Vec3 a = w.actorPosition();
  const sf k = 0.2f;
  const Vec3 o = {float((sf(a.x) - p.offset.x) + k * n.x), float((sf(a.y) - p.offset.y) + k * n.y),
                  float((sf(a.z) - p.offset.z) + k * n.z)};
  issue_fan(p.fanB, w, dir, o, {3, 0x280, 1}, false, false);
  p.fanB.dir = dir;
  p.fanBPending = 1;
}

void update_clearance(WallContourProbe& p, World& w, float dt) {
  if (!p.clearFirst && !p.clearPending) return;
  p.clearPending = 0;
  const uint8_t* hc = w.heroConfig();
  std::memcpy(&p.height, hc + 0xb4, 4);
  std::memcpy(&p.heightBase, hc + 0xb0, 4);
  p.radius = w.moverRadius();
  const sf k = p.wallTimeOn ? fmin_sse(fmax_sse((sf(p.wallTime) - sf(0.1f)) * sf(F(0x409fffff)), sf(0.0f)), sf(1.0f))
                            : sf(1.0f);
  const Vec3 a = w.actorPosition();
  const sf az = sf(a.z) - p.offset.z, ay = sf(a.y) - p.offset.y, ax = sf(a.x) - p.offset.x;
  const sf hk = k * sf(0.95f), hk2 = k * sf(F(0x3f0ccccc)) + sf(0.75f);
  const sf H = (sf(p.height) - p.heightBase) + sf(0.05f);
  const float rad = float(sf(p.radius) * sf(0.5f));
  const sf nx = p.normal.x, ny = p.normal.y, nz = p.normal.z;
  sf sz = -nx, sx = nz;
  const sf m = fmax_sse(fabs_bits(nz), fmax_sse(fabs_bits(sz), sf(0.0f)));
  if (m > sf(0.0f)) {
    const sf inv = sf(1.0f) / m;
    const sf z = inv * sz, x = inv * nz;
    const sf r = sf(1.0f) / sqrt_ss(x * x + z * z);
    sz = r * z, sx = r * x;
  }
  const sf ozr = sz * rad, oxr = sx * rad;
  const sf d = sf(rad) + H;
  const sf yd = ny * d, zc = nz * d + az, xc = nx * d + ax;
  // Pill sweeps on either side of the hero, 4 m out along the wall normal.
  const Vec3 A = {float(oxr + xc), float(((ay + hk) + yd) - sf(0.25f)), float(ozr + zc)};
  const Vec3 B = {float(xc - oxr), float(yd + (ay + hk2)), float(zc - ozr)};
  const sf four = 4.0f;
  const sf fz = nz * four, fy = four * ny, fx = four * nx;
  const Vec3 A2 = {float(fx + A.x), float(fy + A.y), float(fz + A.z)};
  const Vec3 B2 = {float(fx + B.x), float(fy + B.y), float(fz + B.z)};
  const Filter f = {3, 0, 1};
  HitList* r[4] = {};
  if (p.clearFirst) {
    r[0] = w.sweepNow(A, A2, rad, f);
    r[1] = w.sweepNow(B, B2, rad, f);
  } else {
    for (int i = 0; i < 4; i++) r[i] = w.result(p.clearHandle[1 + i]);
  }
  sf clear = four;
  for (HitList* h : r) {
    if (!h) continue;
    const Vec3& q = h->hits[0].pos;
    const sf c = ((sf(q.x) - ax) * p.normal.x + (sf(q.y) - ay) * p.normal.y) + (sf(q.z) - az) * p.normal.z;
    clear = fmin_sse(c, clear);
  }
  sf lift = 0.25f;
  if (w.live(p.clearHandle[0])) {
    if (HitList* h = w.result(p.clearHandle[0])) {
      const Vec3& q = h->hits[0].pos;
      const sf u = ((sf(q.x) - ax) * p.up.x + (sf(q.y) - ay) * p.up.y) + (sf(q.z) - az) * p.up.z;
      lift = fmin_sse(fmax_sse((u - p.radius) - sf(0.05f), sf(0.0f)), sf(0.75f));
    } else {
      lift = 0.75f;
    }
  }
  // Up sweep from in front of the hero; its hit lifts the pill sweeps of the next frame.
  const sf d2 = sf(0.25f) + H;
  const sf yb = ay + d2 * p.normal.y;
  const Vec3 C = {float(d2 * p.normal.x + ax), float(yb + sf(1.0f)), float(az + d2 * p.normal.z)};
  const Vec3 E = {float(four * p.up.x + C.x), float((four * p.up.y + yb) + sf(1.0f)), float(four * p.up.z + C.z)};
  p.clearHandle[0] = w.sweep(C, E, 0.25f, f);
  p.clearHandle[1] = w.sweep(A, A2, rad, f);
  p.clearHandle[2] = w.sweep(B, B2, rad, f);
  p.clearPending = 1;
  const sf lz = lift * p.up.z, ly = lift * p.up.y, lx = lift * p.up.x;
  auto lifted = [&](const Vec3& v) { return Vec3{float(lx + v.x), float(ly + v.y), float(lz + v.z)}; };
  p.clearHandle[3] = w.sweep(lifted(A), lifted(A2), rad, f);
  p.clearHandle[4] = w.sweep(lifted(B), lifted(B2), rad, f);
  const sf r0 = p.radius;
  const sf hr = (sf(p.height) - p.heightBase) + r0;
  const sf target = fmin_sse(fmax_sse(hr, sf(0.0f)), fmax_sse((clear - r0) - sf(0.05f), sf(0.0f)));
  p.clearRaw = float(clear);
  p.clearTarget = float(target);
  if (!p.clearFirst && !(sf(p.clearance) > target)) {
    p.clearTimer = float(sf(dt) + p.clearTimer);
    if (sf(p.clearTimer) > sf(0.1f)) p.clearance = MoveTowards(p.clearance, float(target), 3.0f, dt);
  } else {
    p.clearance = float(target);
    p.clearTimer = 0.0f;
  }
  p.clearFirst = 0;
}


namespace {

// Ladder handles sit at unaligned offsets.
HitList* result_at(World& w, uint32_t* slot) {
  uint32_t h;
  std::memcpy(&h, slot, 4);
  HitList* r = w.result(h);
  std::memcpy(slot, &h, 4);
  return r;
}
uint32_t ray_to(World& w, const Vec3& from, const Vec3& to, const Filter& f) { return w.ray(from, to, f, 0); }
void store(uint32_t* slot, uint32_t h) { std::memcpy(slot, &h, 4); }

bool finite(float v) { return (std::bit_cast<uint32_t>(v) & 0x7f800000u) != 0x7f800000u; }

}  // namespace

void issue_jump_hunt(WallContourProbe& p, World& w) {
  JumpHunt& h = p.hunt;
  const Filter f1 = {3, 0, 1};
  const float r = reach(p, w);
  const sf lift = (sf(1.0f) - fabs_bits(sf(p.up.y))) * sf(1.5f);
  const sf c = fmax_sse(sf(p.clearRaw) - sf(0.25f), sf(0.0f));
  const sf s = fmin_sse((sf(p.height) - p.heightBase) - sf(0.02f), c);
  const V3s a = hero(p, w);
  const Vec3& n = p.normal;
  h.start = {float(s * n.x + a.x), float(s * n.y + a.y), float(s * n.z + a.z)};
  h.dir = p.up;
  const sf t = 30.0f;
  Vec3 from = h.start;
  Vec3 to = {float(t * h.dir.x + from.x), float(sf(from.y) + t * h.dir.y), float(sf(from.z) + t * h.dir.z)};
  h.handle[0] = ray_to(w, from, to, f1);
  const sf s2 = fmin_sse(fmax_sse(sf(r) - p.height, sf(0.0f)), c);
  const sf ex = s2 * n.x, ey = s2 * n.y, ez = s2 * n.z;
  from = {float(ex + from.x), float(ey + from.y), float(ez + from.z)};
  to = {float(ex + to.x), float(ey + to.y), float(ez + to.z)};
  h.handle[1] = ray_to(w, from, to, f1);
  h.handle[2] = ray_to(w, {from.x, float(lift + from.y), from.z}, {to.x, float(lift + to.y), to.z}, f1);
  h.pending = 1;
  if (h.miss || !h.clear) return;
  const Filter f2 = {3, 0x80, 1};
  const sf k = sf(h.range) + sf(0.05f);
  const sf bx = k * p.up.x + from.x, by = k * p.up.y + from.y, bz = k * p.up.z + from.z;
  const sf ten = 10.0f;
  const Vec3 o = {float(bx), float(by + sf(0.2f)), float(bz)};
  const Vec3 e = {float(bx - ten * n.x), float(sf(o.y) - ten * n.y), float(bz - ten * n.z)};
  store(&h.ladder[0], ray_to(w, o, e, f2));
  const sf lift2 = lift + sf(0.2f);
  store(&h.ladder[1], w.sweep({o.x, float(lift2 + o.y), o.z}, {e.x, float(lift2 + e.y), e.z}, 0.2f, f2));
  for (uint32_t j = 1; j < 4; j++) {
    const sf u = sf(float(int64_t(j))) * sf(0.5f);
    const Vec3 q = {float(u * p.up.x + bx), float(by + u * p.up.y), float(bz + u * p.up.z)};
    const Vec3 qe = {float(sf(q.x) - ten * n.x), float(sf(q.y) - ten * n.y), float(sf(q.z) - ten * n.z)};
    store(&h.ladder[2 * j], ray_to(w, q, qe, f2));
    store(&h.ladder[2 * j + 1], w.sweep({q.x, float(lift + q.y), q.z}, {qe.x, float(lift + qe.y), qe.z}, 0.2f, f2));
  }
  h.ladderPending = 1;
}

void collect_jump_hunt(WallContourProbe& p, World& w) {
  JumpHunt& h = p.hunt;
  if (!h.pending) return;
  h.pending = 0;
  const sf reachV = reach(p, w);
  const V3s a = hero(p, w);
  const sf oldRange = h.range;
  const Vec3 oldPoint = h.point;
  h.range = 1e30f;
  h.clear = 1;
  h.miss = 1;
  h.maxDist = 0.0f;
  h.minDist2 = 0.0f;
  h.ok = 0;
  auto along_up = [&](const Vec3& q) {
    return ((sf(q.y) - a.y) * p.up.y + (sf(q.x) - a.x) * p.up.x) + (sf(q.z) - a.z) * p.up.z;
  };
  if (HitList* r = w.result(h.handle[0])) {
    h.point = r->hits[0].pos;
    h.range = float(along_up(h.point));
    if (finite(h.point.x) && finite(h.point.y) && finite(h.point.z)) h.miss = 0;
  }
  if (HitList* r = w.result(h.handle[1])) {
    const sf d = along_up(r->hits[0].pos);
    h.minDist = float(fmin_sse(sf(h.minDist), d));
    h.clear = h.clear && d - sf(8.0f) > sf(h.range);
  }
  if (HitList* r = w.result(h.handle[2])) {
    const sf d = along_up(r->hits[0].pos);
    h.minDist = float(fmin_sse(d, sf(h.minDist)));
    h.clear = h.clear && d - sf(8.0f) > sf(h.range);
  }
  if (!h.ladderPending || h.miss || !h.clear) {
    h.ladderPending = 0;
    h.ok = 0;
    return;
  }
  h.ladderPending = 0;
  h.ok = 1;
  {
    const sf dx = sf(oldPoint.x) - h.point.x, dy = sf(oldPoint.y) - h.point.y, dz = sf(oldPoint.z) - h.point.z;
    const sf m = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
    const sf inv = sf(1.0f) / m;
    const sf y = inv * dy, z = inv * dz, x = inv * dx;
    const sf len = sqrt_ss((y * y + x * x) + z * z) * m;
    const sf moved = sf(0.0f) < m ? len : sf(0.0f);
    if (moved > sf(1.0f) || fabs_bits(oldRange - h.range) > sf(2.0f)) h.ok = 0;
  }
  const Vec3& n = p.normal;
  const sf hb = p.heightBase;
  Vec3 pts[8] = {};
  for (int i = 0; i < 2 && h.ok; i++) {
    for (int j = 0; j < 4; j++) {
      HitList* r = result_at(w, &h.ladder[2 * j + i]);
      if (!r || !((r->hits[0].flags >> 7) & 1)) {
        h.ok = 0;
        break;
      }
      const Hit& hit = r->hits[0];
      const Vec3 N = hit.normal, P = hit.pos;
      const sf dx = sf(P.x) - a.x, dz = sf(P.z) - a.z, dy = sf(P.y) - a.y;
      const sf ndx = sf(n.x) * dx;
      const sf wd = (sf(n.z) * dz + hb) + (sf(n.y) * dy + ndx);
      pts[4 * i + j] = P;
      if (!(sf(N.y) >= sf(-0.5f))) {
        h.ok = 0;
        break;
      }
      if (i == 1) {
        const Vec3& q = pts[j];
        const sf e = ((sf(P.x) - q.x) * n.x + (sf(P.y) - q.y) * n.y) + (sf(P.z) - q.z) * n.z;
        if (e > hb) {
          h.ok = 0;
          break;
        }
      } else {
        h.maxDist = float(fmax_sse(sf(h.maxDist), wd));
        h.minDist2 = float(fmin_sse(wd, sf(h.minDist2)));
      }
      if (!(wd >= sf(-2.0f)) || wd > reachV) {
        h.ok = 0;
        break;
      }
      if (i != 0) continue;
      bool update = j == 0;
      if (!update) {
        const sf cur = (dy * n.y + ndx) + dz * n.z;
        const Vec3& hp = h.point2;
        const sf prev = ((sf(hp.y) - a.y) * n.y + (sf(hp.x) - a.x) * n.x) + (sf(hp.z) - a.z) * n.z;
        update = cur - prev > sf(0.2f);
      }
      if (update) {
        const Vec3& u = h.dir;
        const sf dd = (sf(u.x) * u.x + sf(u.y) * u.y) + sf(u.z) * u.z;
        const sf t = line_t((sf(u.x) * dx + dy * u.y) + dz * u.z, dd);
        const sf k = sf(h.range) + sf(0.25f);
        const sf tx = t * u.x, ty = t * u.y, tz = t * u.z;
        const sf q = (ty * ty + tx * tx) + tz * tz;
        const sf sc = k / sqrt_ss(q);
        const bool tiny = q < sf(1e-15f);
        const sf Bx = (tiny ? k : sc * tx) + a.x;
        const sf By = (tiny ? sf(0.0f) : sc * ty) + a.y;
        const sf Bz = (tiny ? sf(0.0f) : sc * tz) + a.z;
        const sf Nx = N.x, Ny = N.y, Nz = N.z;
        const sf ex = sf(P.x) - Bx, ey = sf(P.y) - By, ez = sf(P.z) - Bz;
        const sf dot = (ey * Ny + ex * Nx) + ez * Nz;
        sf Qx = (ex - Nx * dot) + Bx, Qy = (ey - dot * Ny) + By, Qz = (ez - Nz * dot) + Bz;
        const sf back = ((Qx - P.x) * Nx + (Qy - P.y) * Ny) + (Qz - P.z) * Nz;
        if (!(back >= sf(0.0f))) {
          const sf f = line_t(back, (Ny * Ny + Nx * Nx) + Nz * Nz);
          Qz = Qz - Nz * f, Qx = Qx - Nx * f, Qy = Qy - f * Ny;
        }
        h.point2 = {float(Qx), float(Qy), float(Qz)};
        h.normal2 = N;
        h.entity = entity_of(w, hit);
      } else if (j == 1) {
        const sf A = (sf(N.y) * n.y + sf(n.x) * N.x) + sf(N.z) * n.z;
        const Vec3& hn = h.normal2;
        const sf B = (sf(n.y) * hn.y + sf(n.x) * hn.x) + sf(n.z) * hn.z;
        if (A > B) h.normal2 = N;
      }
      h.lastPoint = P;
      h.lastNormal = N;
      h.lastEntity = entity_of(w, hit);
    }
  }
  const Vec3 &q1 = h.point2, &q2 = h.lastPoint;
  const sf d1 = ((sf(q1.y) - a.y) * n.y + (sf(q1.x) - a.x) * n.x) + (sf(q1.z) - a.z) * n.z;
  const sf d2 = ((sf(q2.y) - a.y) * n.y + (sf(q2.x) - a.x) * n.x) + (sf(q2.z) - a.z) * n.z;
  if (d1 - d2 > sf(2.0f)) {
    h.ok = 0;
    return;
  }
  if (!h.ok) return;
  const sf rg = h.range;
  if (rg >= sf(7.92f)) return;
  for (const TapHit& t : p.tapHit) {
    if (!t.hit || sf(t.up) + sf(0.05f) > rg) return;
    const sf d = ((sf(t.pos.y) - a.y) * n.y + (sf(t.pos.x) - a.x) * n.x) + ((sf(t.pos.z) - a.z) * n.z + (sf(0.25f) + hb));
    if (d > sf(h.maxDist)) {
      h.ok = 0;
      return;
    }
  }
}

void issue_frame(WallContourProbe& p, World& w) {
  if (!p.active) {
    reset(p);
    return;
  }
  issue_ground(p, w);
  issue_body(p, w);
  {
    const Vec3 a = w.actorPosition();
    const sf az = sf(a.z) - p.offset.z, ay = sf(a.y) - p.offset.y;
    const sf c = p.clearance;
    const Vec3& n = p.normal;
    p.upStart = {float((sf(a.x) - p.offset.x) + c * n.x), float((c * n.y + ay) + sf(1.0f)), float(az + c * n.z)};
    p.upDir = {0.0f, 1.0f, 0.0f};
    const Vec3 to = {p.upStart.x, float(sf(p.upStart.y) + sf(10.0f)), p.upStart.z};
    p.upHandle = w.sweep(p.upStart, to, float(sf(p.radius) - sf(0.1f)), {3, 0, 1});
    p.upPending = 1;
  }
  issue_taps(p, w);
  std::memset(&p.fanA, 0, sizeof p.fanA);
  if (!(sf(0.7f) >= sf(p.up.y)) && !(sf(2.0f) >= sf(p.clearRaw))) {
    const Vec3& n = p.normal;
    const sf s = fmin_sse(fmax_sse(sf(p.clearRaw) - sf(0.25f), sf(0.0f)), sf(1.0f));
    const sf sz = s * n.z, sy = s * n.y, nx = n.x;
    const Vec3 a = w.actorPosition();
    const sf az = sf(a.z) - p.offset.z, ay = sf(a.y) - p.offset.y;
    const Vec3 o = {float(s * nx + (sf(a.x) - p.offset.x)), float((ay + sy) + sf(20.0f)), float(az + sz)};
    const Vec3 dir = {float(-sf(n.x)), float(-sf(n.y)), float(-sf(n.z))};
    issue_fan(p.fanA, w, dir, o, {0xf, 0, 1}, false, false);
    p.fanA.dir = dir;
    p.fanAPending = 1;
  }
  issue_lane_fan(p, w);
  issue_jump_hunt(p, w);
}

namespace {

// Hit projected onto start + t * dir, with its part, distance from start and normal.
void line_hit(const Hit& h, const Vec3& S, const Vec3& D, Vec3& point, int32_t& part, float& dist, Vec3& normal) {
  const sf dd = (sf(D.x) * D.x + sf(D.y) * D.y) + sf(D.z) * D.z;
  const sf dot = ((sf(h.pos.y) - S.y) * D.y + (sf(h.pos.x) - S.x) * D.x) + (sf(h.pos.z) - S.z) * D.z;
  const sf t = line_t(dot, dd);
  point = {float(sf(D.x) * t + S.x), float(sf(D.y) * t + S.y), float(sf(D.z) * t + S.z)};
  part = h.part;
  dist = Dist(point, S);
  normal = h.normal;
}

}  // namespace

void collect_contour(WallContourProbe& p, World& w, int i) {
  ContourSearch& s = p.contour[i].search;
  ContourResult& r = p.contour[i].result;
  if (!s.pending) return;
  s.pending = 0;
  r.id = s.id, r.x4 = s.x8, r.x8 = s.xc;
  r.pos = s.pos, r.dir = s.dir;
  r.height = 10.0f;
  r.ok = 1, r.ok2 = 1;
  auto request = [&](int off) {
    uint8_t* b = reinterpret_cast<uint8_t*>(&s) + off;
    uint32_t h;
    std::memcpy(&h, b, 4);
    HitList* l = w.result(h);
    std::memcpy(b, &h, 4);
    return l;
  };
  for (int off : {0x36, 0x3a, 0x3e})
    if (request(off)) r.ok = 0;
  HitList* a = request(0x42);
  HitList* b = request(0x46);
  r.d28 = r.d2c = 1e30f;
  const bool platform = !s.noPlatform && w.contourPlatform(s.platform);
  auto along = [&](const Vec3& q) {
    return ((sf(q.y) - s.pos.y) * s.dir.y + (sf(q.x) - s.pos.x) * s.dir.x) + (sf(q.z) - s.pos.z) * s.dir.z;
  };
  if (b) {
    r.d2c = float(-along(b->hits[0].pos));
    if (!platform) r.ok = 0;
  }
  if (a) {
    r.d28 = float(-along(a->hits[0].pos));
    if (s.noPlatform) r.ok = 0;
  }
  for (int off : {0x4a, 0x4e, 0x52})
    if (!request(off)) r.ok2 = 0;
  const uint8_t* hc = w.heroConfig();
  float maxDist = s.maxDist;
  if (!(maxDist > 0.0f)) std::memcpy(&maxDist, hc + 0xc8, 4);
  sf first = 1e30f, nearest = 1e30f;
  bool reach = true;
  for (int k = 0; k < 8; k++) {
    HitList* l = request(0x5a + 4 * k);
    const sf y = sf(float(k)) * sf(0.75f) + sf(2.0f);
    if (l) {
      first = 1e30f;
      const Vec3& q = l->hits[0].pos;
      const sf d = ((sf(s.pos.y) - q.y) * s.dir.y + (sf(s.pos.x) - q.x) * s.dir.x) + (sf(s.pos.z) - q.z) * s.dir.z;
      nearest = fmin_sse(d, nearest);
      if (d > sf(maxDist)) reach = false;
    } else {
      if (y < sf(6.25f)) reach = false;
      if (first == sf(1e30f)) first = y;
    }
  }
  const bool gap = !(s.needGap && first == sf(1e30f));
  const bool ledge = reach && (!gap || (nearest > sf(1.0f) && !(nearest >= first * sf(0.66f)))) && !s.x90;
  r.ok = r.ok && !ledge;
  if (HitList* h = request(0x56)) r.height = float(sf(s.pos.y) - h->hits[0].pos.y);
}

void collect_all(WallContourProbe& p, World& w) {
  collect_ground(p, w);
  if (p.capPending) {
    p.capPending = 0;
    HitList* r = w.result(p.capHandle);
    p.capHit = r != nullptr;
    if (r) {
      line_hit(r->hits[0], p.capStart, p.capDir, p.capPoint, p.capPart, p.capDist, p.capNormal);
      p.capFlag9 = (r->hits[0].flags >> 9) & 1;
      p.capFlag7 = (r->hits[0].flags >> 7) & 1;
    }
  }
  if (p.upPending) {
    p.upPending = 0;
    HitList* r = w.result(p.upHandle);
    p.upHit = r != nullptr;
    if (r) line_hit(r->hits[0], p.upStart, p.upDir, p.upPoint, p.upPart, p.upDist, p.upNormal);
  }
  collect_taps(p, w);
  if (p.fanAPending) {
    Fan& f = p.fanA;
    collect_fan(f, w, 0.0f);
    if (f.okA) {
      const float d = f.dist;
      if (sf(d) > sf(5.0f)) {
        f.okA = 0;
      } else {
        const sf thr = sf(Ramp(d, 2.0f, 4.0f)) * sf(4.0f) + sf(2.0f);
        const Vec3 a = w.actorPosition();
        const sf top = sf(f.point.y) - a.y, low = top - thr;
        for (const TapHit& t : p.tap2Hit) {
          const sf u = t.up;
          if (!(u >= low)) continue;
          if (u >= top) {
            if (!t.hit || !(t.flags & 0x80) || !(sf(5.0f) >= sf(t.dist))) {
              f.okA = 0;
              break;
            }
            if (u > top + thr) break;
            continue;
          }
          if (!t.hit) continue;
          const Vec3 &q = f.point, &m = f.normal;
          const sf off = ((sf(t.pos.y) - q.y) * m.y + (sf(t.pos.x) - q.x) * m.x) + (sf(t.pos.z) - q.z) * m.z;
          if (off > sf(1.0f)) {
            f.okA = 0;
            break;
          }
        }
      }
    }
    p.fanAPending = 0;
  }
  if (p.fanBPending) {
    collect_fan(p.fanB, w, 0.0f);
    p.fanBPending = 0;
  }
  for (int i = 0; i < 3; i++) collect_contour(p, w, i);
  ContourResult &c1 = p.contour[1].result, &c2 = p.contour[2].result;
  if (c2.ok && c1.ok && c1.id == c2.id) {
    const Vec3 a = w.actorPosition();
    if (sf(c2.pos.y) - a.y > sf(4.0f)) c2.ok = 0;
  }
  collect_jump_hunt(p, w);
}

void set_wall_normal(WallContourProbe& p, const Vec3& normal, const Vec3& offset, bool timed) {
  p.rawNormal = normal;
  p.normal = flat_normal(normal);
  p.offset = offset;
  p.wallTimeOn = timed;
  p.wallTime = 0.0f;
}

bool ledge_point(WallContourProbe& p, World& w, Vec3& out) {
  collect_all(p, w);
  bool ok = p.valid && (p.wallFlags[0] & 0x200);
  out = p.point;
  const sf lim = p.capHit ? sf(p.capDist) : sf(1e30f);
  const sf stop = lim - sf(0.01f);
  for (uint32_t i = 0, n = 5; i < n; i++) {
    const TapHit& t = p.tapHit[i];
    if (sf(t.up) > stop) break;
    if (!t.hit || !(t.flags & 0x200)) return false;
    if (i != 0 && (fabs_bits(sf(t.dist)) > sf(1.5f) || fabs_bits(sf(t.dist) - p.tapHit[i - 1].dist) > sf(0.35f)))
      return false;
    if (!(sf(t.up) >= lim - sf(0.4f)) && i <= 3) {
      out = t.pos;
      ok = true;
      n++;
    }
  }
  return ok;
}

bool leap_target(WallContourProbe& p, World& w, Vec3& point, Vec3& normal, uint32_t& entity) {
  collect_all(p, w);
  if (p.capHit && sf(30.0f) > sf(p.capDist)) return false;
  if (!p.fanA.okA) return false;
  point = p.fanA.point;
  normal = p.fanA.normal;
  entity = p.fanA.entity;
  return true;
}

void set_wall(WallContourProbe& p, const WallBasis& b, float dt) {
  p.offset = b.offset;
  p.laneAngle = b.laneAngle;
  p.x84 = b.x84;
  if (!b.active) {
    p.active = 0;
    return;
  }
  p.active = 1;
  p.up = b.up;
  p.rawNormal = b.rawNormal;
  p.normal = flat_normal(b.rawNormal);
  if (b.timed) {
    p.wallTime = p.wallTimeOn ? float(sf(dt) + p.wallTime) : 0.0f;
    p.wallTimeOn = 1;
  }
}

Vec3 state_up(const Vec3& actorForward, const Vec3& rawNormal) {
  const Vec3 n = flat_normal(rawNormal);
  const sf ax = actorForward.x, ay = actorForward.y, az = actorForward.z, nx = n.x, ny = n.y, nz = n.z;
  const sf d = (nx * ax + ay * ny) + az * nz;
  sf ux = ax - nx * d, uy = ay - d * ny, uz = az - d * nz;
  const sf m = fmax_sse(fmax_sse(fabs_bits(uz), fabs_bits(uy)), fabs_bits(ux));
  if (m > sf(0.0f)) {
    const sf inv = sf(1.0f) / m;
    uy = uy * inv, uz = uz * inv, ux = ux * inv;
    const sf r = sf(1.0f) / sqrt_ss((uy * uy + ux * ux) + uz * uz);
    ux = r * ux, uy = r * uy, uz = r * uz;
  }
  if (fabs_bits((ny * uy + nx * ux) + uz * nz) > sf(0.8f)) return {0.0f, 1.0f, 0.0f};
  return {float(ux), float(uy), float(uz)};
}

void frame(WallContourProbe& p, World& w, const WallBasis& b, float dt) {
  if (p.active) {
    update_clearance(p, w, dt);
    collect_all(p, w);
  }
  set_wall(p, b, dt);
  issue_frame(p, w);
}

uint32_t hit_entity(World& w, const Hit& h) { return h.entity >> 24 ? w.entity(h.entity & 0xffffff) : 0; }

float wall_top(const WallContourProbe& p, const uint8_t* hc) {
  float b0, c8;
  std::memcpy(&b0, hc + 0xb0, 4);
  std::memcpy(&c8, hc + 0xc8, 4);
  const float drop = -(b0 + c8);
  float prev = 0.0f;
  for (const TapHit& t : p.tap2Hit) {
    if (!t.hit || !(t.dist - prev >= drop)) return t.start.y;
    prev = t.dist;
  }
  return std::bit_cast<float>(0x7149f2cau);
}

}  // namespace msm2::wallprobe
