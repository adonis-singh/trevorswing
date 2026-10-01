#include "msm2/wallprobe.h"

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

uint32_t entity_of(World& w, const Hit& h) { return h.entity >> 24 ? w.entity(h.entity & 0xffffff) : 0; }

// Projection parameter of `q` on the line start + t * dir; 0 when |dir|^2 <= 1e-15.
sf line_t(sf dot, sf dd) { return sf(1e-15f) < fabs_bits(dd) ? dot / dd : sf(0.0f); }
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

void update_clearance(WallContourProbe& p, World& w, float dt) {
  if (!p.clearFirst && !p.clearPending) return;
  p.clearPending = 0;
  p.height = cfg(w, 0xb4);
  p.heightBase = cfg(w, 0xb0);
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

}  // namespace msm2::wallprobe
