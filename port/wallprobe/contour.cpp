#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/launch_gather.h"
#include "msm2/wallprobe_contour.h"

namespace msm2::wallprobe {

namespace {

[[noreturn]] void NotPorted(const char* what) {
  std::fprintf(stderr, "wall probe contour: %s not ported\n", what);
  std::abort();
}

constexpr float kBig = 3.4028235e38f;

template <class T>
T rd(const void* p, size_t off) {
  T v;
  std::memcpy(&v, static_cast<const uint8_t*>(p) + off, sizeof(T));
  return v;
}
template <class T>
void wr(void* p, size_t off, T v) {
  std::memcpy(static_cast<uint8_t*>(p) + off, &v, sizeof(T));
}

// vcvttss2si r64.
int64_t trunc64(sf x) {
  int64_t r;
  __asm__("vcvttss2si %1, %0" : "=r"(r) : "x"(x.v));
  return r;
}
sf to_float(uint32_t u) { return float(int64_t(u)); }

// Ramp of the two query thresholds: Sat((x - a) / (b - a)) unless |b - a| <= 1e-4, then 0 below a, 0.5 at a,
// 1 above.
sf ramp(sf x, sf a, sf b) {
  const sf d = b - a;
  if (fabs_bits(d) > sf(0.0001f)) return fmin_sse(fmax_sse((x - a) / d, sf(0.0f)), sf(1.0f));
  if (!(x >= a)) return 0.0f;
  return a < x ? sf(1.0f) : sf(0.5f);
}

// ucomiss against 0 with jne: NaN counts as zero.
bool nonzero(sf v) { return v < sf(0.0f) || v > sf(0.0f); }

bool mask_pass(uint64_t f, const LedgeQuery& q) {
  bool in = q.include == 0;
  if (!in) {
    if (q.includeMode == 0) in = (f & q.include) != 0;
    else if (q.includeMode == 1) in = (q.include & f) == q.include;
    else if (q.includeMode == 2) in = f == q.include;
  }
  if (!in) return false;
  if (q.exclude == 0) return true;
  if (q.excludeMode == 0) return (f & q.exclude) == 0;
  if (q.excludeMode == 1) return (q.exclude & f) != q.exclude;
  if (q.excludeMode == 2) return f != q.exclude;
  return true;
}

}  // namespace

LedgeQuery default_query() {
  LedgeQuery q{};
  q.basis.r[0] = {1.0f, 0.0f, 0.0f, 0.0f};
  q.basis.r[1] = {0.0f, 1.0f, 0.0f, 0.0f};
  q.basis.r[2] = {0.0f, 0.0f, 1.0f, 0.0f};
  q.basis.r[3] = {0.0f, 0.0f, 0.0f, 1.0f};
  q.includeMode = 1;
  q.snapBehind = 1;
  q.maxAhead = 1e30f;
  q.maxLateral = 1e30f;
  q.align0 = 0.1f;
  q.align1 = 0.1f;
  q.fwd0 = 0.5f;
  q.fwd1 = 2.0f;
  q.minFacing = 0.1f;
  q.minDy = -1e30f;
  q.minDyBehind = -1e30f;
  q.maxDy = 1e30f;
  q.side0 = 1e30f;
  q.side1 = 1e30f;
  q.face0 = 0.1f;
  q.face1 = 0.98f;
  return q;
}

bool next_segment(const ledge::CurveXform& x, SegmentStep& s, ledge::Entry& e, const Vec3& P, ContourWorld& c) {
  const uint32_t n = x.curve.npts;
  const uint32_t segs = (x.curve.flags & 1) ? n : n - 1;
  uint32_t seg;
  for (;;) {
    if (s.ahead >= 2) return false;
    if (s.back > s.ahead) {
      ++s.ahead;
      seg = s.base + s.ahead;
      if (seg < segs) break;
    } else {
      ++s.back;
      if (s.base < s.back) continue;
      seg = s.base - s.back;
      break;
    }
  }
  s.p0 = launch::ControlPointWorld(x, int32_t(seg));
  s.p1 = launch::ControlPointWorld(x, int32_t(seg + 1));
  s.seg = seg;
  float u;
  ledge::ClosestOnSegment(s.p0, s.p1, P, nullptr, &u);
  e.t = launch::SegmentParam(x.curve, float(to_float(seg) + u));
  c.refresh(e);
  return true;
}

bool query(const LedgeQuery& q, int list, ContourWorld& c, const uint64_t* skip, uint32_t nskip, LedgeHit* out) {
  int n = 0;
  const ledge::Entry* entries = c.list(list, &n);
  const Vec3 P = {q.basis.r[3].x, q.basis.r[3].y, q.basis.r[3].z};
  const sf Px = P.x, Py = P.y, Pz = P.z;
  const Vec4& F = q.basis.r[2];
  const Vec4& R0 = q.basis.r[0];
  sf bestDist = kBig, bestDy = kBig;
  uint64_t best = 0;
  LedgeHit h{};
  // 0x30d4880 leaves it untouched for parallel segments; the original's stack slot starts undefined.
  float sA = 0.0f;
  ledge::Entry e{};
  for (int i = 0; i < n; i++) {
    c.assign(e, entries[i]);
    const uint64_t ent = c.resolve(e.handle);
    if (!ent) continue;
    const uint8_t* lp = c.ledgePath(ent);
    if (!lp || ent == q.skipEntity) continue;
    bool skipped = false;
    if (skip && nskip)
      for (uint32_t k = 0; k < nskip && !skipped; k++) skipped = skip[k] == ent;
    if (skipped) continue;
    const uint64_t flags = rd<uint64_t>(lp, 0x78);
    if (!mask_pass(flags, q)) continue;
    const bool orient = (flags >> 2 & 1) || (q.flipBit3 && (flags >> 3 & 1));
    const bool towardP = q.include == 0 || lp[0x87] == 4;
    const ledge::CurveXform* x = c.xform(ent);
    if (!x) NotPorted("LedgeRef entity without a curve transform (the original reads address 0xb2)");
    const uint32_t npts = x->curve.npts;
    const bool closed = x->curve.flags & 1;
    const sf fseg = to_float(closed ? npts : npts - 1) * sf(e.t);
    const bool guided = (flags >> 23 & 1) && c.guide(ent);
    const uint32_t last = (closed ? npts : npts - 1) - 1;
    const uint32_t ti = uint32_t(trunc64(fseg));
    const uint32_t seg = ti < last ? ti : last;
    SegmentStep s{seg, 0, 0, seg, launch::ControlPointWorld(*x, int32_t(seg)),
                  launch::ControlPointWorld(*x, int32_t(seg + 1))};
    bool first = true, firstFacing = false;
    for (;;) {
      const sf ex = e.point.x, ey = e.point.y, ez = e.point.z;
      sf dx, dy, dz;
      {
        const sf sx = e.side.x, sz = e.side.z;
        const sf m = fmax_sse(fmax_sse(fabs_bits(sf(0.0f)), fabs_bits(sz)), fabs_bits(sx));
        if (m > sf(0.0f)) {
          const sf inv = sf(1.0f) / m;
          const sf z = inv * sz, xx = inv * sx, y = inv * sf(0.0f);
          const sf k = sf(1.0f) / sqrt_ss((y * y + xx * xx) + z * z);
          dz = k * z, dx = k * xx, dy = k * y;
        } else {
          dx = sx, dy = 0.0f, dz = sz;
        }
      }
      const sf rx = ex - Px, ry = ey - Py, rz = ez - Pz;
      if (towardP) {
        sf ux = rx, uz = rz;
        const sf m = fmax_sse(fmax_sse(fabs_bits(rz), sf(0.0f)), fabs_bits(rx));
        if (m > sf(0.0f)) {
          const sf inv = sf(1.0f) / m;
          const sf z = inv * rz, xx = rx * inv;
          const sf k = sf(1.0f) / sqrt_ss(z * z + xx * xx);
          ux = k * xx, uz = k * z;
        }
        dx = -ux, dy = -sf(0.0f), dz = -uz;
      } else if (orient) {
        const sf dot = q.flipByForward ? (dy * F.y + dx * F.x) + dz * F.z : (rx * dx + dy * ry) + dz * rz;
        if (dot > sf(0.0f)) {
          e.flag = e.flag == 0;
          c.refresh(e);
          dx = e.side.x, dy = e.side.y, dz = e.side.z;
        }
      }
      const sf fwd = -((dz * rz) + (rx * dx));
      const bool behind = !(fwd >= sf(0.0f));
      if (guided && behind) NotPorted("LedgeTargetingGuide 0xfa4a70");
      const sf ax = fabs_bits(rx), az = fabs_bits(rz);
      sf nx = rx, nz = rz;
      {
        const sf m = fmax_sse(fmax_sse(az, sf(0.0f)), ax);
        if (m > sf(0.0f)) {
          const sf inv = sf(1.0f) / m;
          const sf xx = inv * rx, z = inv * rz;
          const sf k = sf(1.0f) / sqrt_ss(z * z + xx * xx);
          nx = xx * k, nz = z * k;
        }
      }
      sf dist;
      if (q.flat) {
        const sf m = fmax_sse(ax, az);
        const sf inv = sf(1.0f) / m;
        const sf z = inv * rz, xx = inv * rx;
        const sf r = sqrt_ss(z * z + xx * xx) * m;
        dist = sf(0.0f) < m ? r : sf(0.0f);
      } else {
        const sf m = fmax_sse(fmax_sse(fabs_bits(ry), az), ax);
        const sf inv = sf(1.0f) / m;
        const sf y = inv * ry, xx = inv * rx, z = inv * rz;
        const sf r = sqrt_ss((y * y + xx * xx) + z * z) * m;
        dist = sf(0.0f) < m ? r : sf(0.0f);
      }
      sf tx = dz, tz = -dx;
      {
        const sf ndx = -dx;
        const sf m = fmax_sse(fmax_sse(fabs_bits(ndx), sf(0.0f)), fabs_bits(dz));
        if (m > sf(0.0f)) {
          const sf inv = sf(1.0f) / m;
          const sf a = inv * ndx, b = inv * dz;
          const sf k = sf(1.0f) / sqrt_ss(a * a + b * b);
          tx = k * b, tz = k * a;
        }
      }
      const sf lateral = rx * tx + rz * tz;
      sf yMin = q.minDy;
      if (behind && !(sf(q.minDyBehind) == sf(-1e30f))) yMin = q.minDyBehind;
      const sf facing = (dx * nx + sf(0.0f) * dy) + dz * nz;
      const bool facingP = !(facing >= sf(0.0f));
      bool test = true;
      if (first) {
        first = false;
        firstFacing = facingP;
      } else if (firstFacing && !facingP) {
        test = false;
      }
      if (test && !(fabs_bits(lateral) > sf(q.maxLateral)) && !(fwd > sf(q.maxAhead)) &&
          fwd >= -sf(q.maxBehind) && !(ry > sf(q.maxDy)) && ry >= yMin) {
        sf align = (nx * F.x + sf(0.0f) * F.y) + nz * F.z;
        const sf face = -((sf(F.y) * dy + dx * F.x) + dz * F.z);
        if (behind) align = fabs_bits(align);
        const sf minAlign = (sf(q.align1) - q.align0) * ramp(fwd, q.fwd0, q.fwd1) + q.align0;
        bool ok = align >= minAlign && face >= sf(q.minFacing);
        if (ok) {
          bool keep, snap;
          if (behind) {
            snap = q.snapBehind != 0;
            keep = !snap;
          } else {
            keep = q.keepT != 0;
            snap = !keep || sf(q.side0) < sf(1e30f) || sf(q.side0) > sf(1e30f);
          }
          if (snap && align > sf(0.01f)) {
            const Vec4 V = behind ? Vec4{float(-sf(F.x)), float(-sf(F.y)), float(-sf(F.z)), 0.0f} : F;
            const sf hundred = 100.0f;
            const Vec3 b0 = {P.x, 0.0f, P.z};
            const Vec3 b1 = {float(sf(V.x) * hundred + Px), float(sf(V.y) * hundred), float(hundred * V.z + Pz)};
            const Vec3 a0 = {s.p0.x, 0.0f, s.p0.z}, a1 = {s.p1.x, 0.0f, s.p1.z};
            Vec3 outA, outB;
            float sB;
            ledge::ClosestSegmentSegment(&outA, &outB, &sA, &sB, a0, a1, b0, b1);
            const sf cx = (sf(s.p1.x) - s.p0.x) * sA + s.p0.x;
            const sf cy = (sf(s.p1.y) - s.p0.y) * sA + s.p0.y;
            const sf cz = (sf(s.p1.z) - s.p0.z) * sA + s.p0.z;
            const sf s0 = q.side0;
            if (s0 < sf(1e30f) || s0 > sf(1e30f)) {
              const sf off = fabs_bits(((cx - Px) * R0.x + (cy - Py) * R0.y) + (cz - Pz) * R0.z);
              const sf maxSide = (sf(q.side1) - s0) * ramp(face, q.face0, q.face1) + s0;
              ok = !(off > maxSide);
            }
            if (ok && !keep) {
              const sf ddx = ex - cx, ddy = ey - cy, ddz = ez - cz;
              const sf m = fmax_sse(fmax_sse(fabs_bits(ddz), fabs_bits(ddy)), fabs_bits(ddx));
              const sf inv = sf(1.0f) / m;
              const sf xx = ddx * inv, y = ddy * inv, z = ddz * inv;
              const sf r = sqrt_ss((y * y + xx * xx) + z * z) * m;
              const sf d2 = sf(0.0f) < m ? r : sf(0.0f);
              const sf near = d2 >= sf(1.5f) ? sf(1.5f) / d2 : sf(1.0f);
              const sf hm = fmax_sse(ax, az);
              const sf hinv = sf(1.0f) / hm;
              const sf hz = rz * hinv, hx = rx * hinv;
              const sf hr = sqrt_ss(hz * hz + hx * hx) * hm;
              const sf hd = sf(0.0f) < hm ? hr : sf(0.0f);
              const sf k = fmin_sse(fmax_sse((hd - sf(0.25f)) * sf(0.8f), sf(0.0f)), sf(1.0f));
              const sf wgt = (align * k) * near;
              const sf tt = launch::SegmentParam(x->curve, float(to_float(s.seg) + sA));
              e.t = float((tt - e.t) * wgt + e.t);
              c.refresh(e);
            }
          }
        }
        if (ok) {
          bool better = bestDist > dist;
          if (!(fabs_bits(dist - bestDist) >= sf(0.5f))) better = fabs_bits(bestDy) > fabs_bits(ry);
          if (better) {
            best = ent;
            h.t = e.t;
            h.point = e.point;
            h.dir = {float(dx), float(dy), float(dz)};
            h.flag = e.flag;
            bestDist = dist;
            bestDy = ry;
          }
          break;
        }
      }
      if (!next_segment(*x, s, e, P, c)) break;
    }
  }
  if (!best) return false;
  out->entity = best;
  out->t = h.t;
  out->point = h.point;
  out->dir = h.dir;
  out->flag = h.flag;
  return true;
}

void issue_ledge_test(WallContourProbe& p, World& w, ContourWorld& c, ContourSearch& s, const ledge::Entry& e,
                      const uint8_t* ledgePath) {
  const sf r = w.moverRadius();
  const Vec3 a = w.actorPosition();
  const Filter f3 = {3, 0, 1};
  const sf px = e.point.x, py = e.point.y, pz = e.point.z;
  const sf sx = e.side.x, sy = e.side.y, sz = e.side.z;
  const sf k = r + sf(0.35f);
  const sf bx = sx * k + px, by = py + sy * k, bz = k * sz + pz;
  const sf by1 = by + sf(1.0f);
  const sf ax = a.x, ay = sf(a.y) + c.mover_height(), az = a.z;
  wr(&s, 0x7c, Vec3{float(ax), float(ay), float(az)});
  s.id = c.entity_id(e.handle);
  s.platform = rd<uint32_t>(ledgePath, 0x1c);
  s.x8 = rd<uint32_t>(&e.t, 0);
  s.xc = e.flag;
  s.pos = e.point;
  s.dir = e.side;
  s.pending = 1;
  const sf nx = p.normal.x, ny = p.normal.y, nz = p.normal.z;
  const sf r1 = r + sf(0.1f);
  sf d = ((bx - ax) * nx + ny * (by1 - ay)) + (nz * (bz - az) + r1);
  const Vec3 L = rd<Vec3>(&s, 0x28);
  if (nonzero(L.x) || nonzero(L.y) || nonzero(L.z)) {
    const sf d2 = ((sf(L.x) - ax) * nx + ny * (sf(L.y) - ay)) + (nz * (sf(L.z) - az) + r1);
    d = fmax_sse(d2, d);
  }
  const sf out = fmax_sse(r * sf(0.5f), d);
  const sf cz = nz * out + az, cy = ny * out + ay, cx = nx * out + ax;
  const sf top = sf(1.0f) + by;
  const Vec3 c0 = {float(cx), float(cy), float(cz)};
  const Vec3 c1 = {float(cx), float(top), float(cz)};
  const Vec3 b1 = {float(bx), float(top), float(bz)};
  const Vec3 h0 = {float(nx * r + ax), float(ny * r + ay), float(nz * r + az)};
  const Vec3 h1 = {float(cx), float(fmax_sse(top - sf(1.5f), ay)), float(cz)};
  const float rad = float(r * sf(0.8f));
  auto put = [&](size_t off, uint32_t h) { wr(&s, off, h); };
  put(0x36, w.sweep(c0, c1, rad, f3));
  put(0x3a, w.sweep(c1, b1, rad, f3));
  put(0x3e, w.sweep(h0, h1, rad, f3));
  const sf h8 = rd<uint8_t>(&s, 0x8c) == 0 ? sf(-1.0f) : sf(-0.25f);
  const sf h7 = rd<uint8_t>(&s, 0x8d) == 0 ? sf(2.3f) : sf(FloatFromBits(0x40899999));  // 4.3 - 1 ulp
  const float rs = float(fmin_sse(sf(rad), sf(0.2f)));
  const sf half = 0.5f;
  Vec3 from = {float(sx * half + px), float((py + sf(1.0f)) + sy * half), float(half * sz + pz)};
  Vec3 to = {float(sx * h8 + px), float((py + sf(1.0f)) + sy * h8), float(h8 * sz + pz)};
  put(0x42, w.sweep(from, to, rs, f3));
  const sf lift = h7 - sf(1.0f);
  from.y = float(lift + from.y);
  to.y = float(lift + to.y);
  put(0x46, w.sweep(from, to, rs, f3));
  const Vec3 hs = {float(sx * h8 + px), float((py + h7) + sy * h8), float(h8 * sz + pz)};
  put(0x56, w.sweep(hs, {hs.x, float(sf(hs.y) - sf(10.0f)), hs.z}, rs, f3));
  const sf ddx = sf(c1.x) - c0.x, ddy = by - cy, ddz = sf(c1.z) - c0.z;
  const sf four = 4.0f;
  const float frac[3] = {0.5f, 0.7f, 0.9f};
  for (int i = 0; i < 3; i++) {
    const Vec3 q = {float(ddx * frac[i] + cx), float(ddy * frac[i] + cy), float(ddz * frac[i] + cz)};
    const Vec3 qe = {float(sf(q.x) - four * p.normal.x), float(sf(q.y) - four * p.normal.y),
                     float(sf(q.z) - four * p.normal.z)};
    put(0x4a + 4 * i, w.ray(q, qe, f3, 0));
  }
  const Filter f15 = {0xf, 0, 1};
  const sf ten = 10.0f;
  for (uint32_t i = 0; i < 8; i++) {
    const sf y = to_float(i) * sf(0.75f) + sf(2.0f);
    const Vec3 q = {float(px), float(py + y), float(pz)};
    const Vec3 qe = {float(px - sx * ten), float(sf(q.y) - sy * ten), float(pz - ten * sz)};
    put(0x5a + 4 * i, w.ray(q, qe, f15, 0));
  }
}

void search_contour(WallContourProbe& p, World& w, ContourWorld& c, Contour& k, int list, LedgeQuery& q, bool multi) {
  ContourSearch& s = k.search;
  const Vec3 a = w.actorPosition();
  q.basis = BasisFromDirPos(a, -p.normal, {0.0f, 1.0f, 0.0f});
  if (!c.hasHunter()) return;
  LedgeHit cur;
  if (!query(q, list, c, nullptr, 0, &cur)) return;
  const sf y0 = q.basis.r[3].y;
  sf lx = cur.point.x, ly = cur.point.y, lz = cur.point.z;
  uint64_t skip[15];
  uint32_t i = 0;
  for (;;) {
    q.basis.r[3].y = float(sf(cur.point.y) + sf(0.05f));
    q.maxDy = float(fmax_sse(sf(q.maxDy) - sf(1.5f), sf(1.0f)));
    q.minDy = 0.1f;
    LedgeHit next;
    if (!query(q, list, c, skip, i, &next)) break;
    const sf dy = sf(next.point.y) - cur.point.y;
    const sf d = ((sf(next.point.x) - cur.point.x) * cur.dir.x + dy * cur.dir.y) +
                 (sf(next.point.z) - cur.point.z) * cur.dir.z;
    if (dy >= (multi ? sf(1e30f) : sf(0.5f))) break;
    if (!(d > fmin_sse(-dy, sf(-0.5f)))) break;
    if (d > sf(-0.2f)) {
      const sf t = fmax_sse(d, sf(0.0f));
      lx = lx + sf(cur.dir.x) * t;
      lz = lz + sf(cur.dir.z) * t;
      ly = sf(cur.dir.y) * t + next.point.y;
    }
    wr(&s, 0x28, Vec3{float(lx), float(ly), float(lz)});
    cur = next;
    if (!multi || i >= 15) break;
    skip[i++] = next.entity;
  }
  if (sf(cur.point.y) - y0 > sf(q.maxDy)) return;
  ledge::Entry e{};
  c.from_hit(e, cur);
  const sf reach = sf(w.moverRadius()) + sf(0.25f);
  float walked = 0.0f;
  if (!c.walk(e, 0, float(reach), &walked)) c.walk_on(e, float(sf(walked) - reach));
  if (!c.walk(e, 1, float(reach), &walked)) c.walk_on(e, float(reach - sf(walked)));
  const uint8_t* lp = c.ledgePath(c.resolve(e.handle));
  const Vec4& f = q.basis.r[2];
  const sf facing = (sf(f.y) * e.side.y + sf(f.x) * e.side.x) + sf(f.z) * e.side.z;
  if (facing > sf(-0.6f)) return;
  issue_ledge_test(p, w, c, s, e, lp);
}

void issue_contours(WallContourProbe& p, World& w, ContourWorld& c) {
  if (!p.active) return;
  auto tail = [](ContourSearch& s, float maxDist, uint32_t bytes) {
    s.maxDist = maxDist;
    wr(&s, 0x8c, bytes);
    s.x90 = 0;
  };
  const sf upy = p.up.y;
  if (upy >= sf(0.4f)) {
    LedgeQuery q = default_query();
    q.include |= 1;
    q.maxBehind = 1.25f;
    q.maxDy = float(fabs_bits(upy) * sf(FloatFromBits(0x3ecccccc)) + sf(1.85f));  // 0.4 - 1 ulp
    q.keepT = 1;
    q.maxAhead = 1.5f;
    q.maxLateral = 0.2f;
    q.minDy = 0.0f;
    q.side0 = q.side1 = 0.6f;
    q.flipByForward = q.flat = 1;
    search_contour(p, w, c, p.contour[0], 1, q, true);
    if (!p.contour[0].search.pending) p.contour[0].result.ok = 0;
    tail(p.contour[0].search, -1.0f, 0x01010000);
  }
  {
    LedgeQuery q = default_query();
    q.include |= 1;
    q.exclude |= 0x8000000;
    q.maxAhead = 2.75f;
    q.maxDy = 24.0f;
    q.maxBehind = 1.5f;
    q.maxLateral = 0.2f;
    q.minDy = 0.0f;
    q.side0 = q.side1 = 0.6f;
    q.keepT = 1;
    q.flipByForward = q.flat = 1;
    search_contour(p, w, c, p.contour[1], 4, q, true);
    if (!p.contour[1].search.pending) p.contour[1].result.ok = 0;
    tail(p.contour[1].search, -1.0f, 0x01000100);
  }
  LedgeQuery q = default_query();
  ContourSearch& s = p.contour[2].search;
  q.include |= 1;
  q.maxBehind = 3.0f;
  q.maxLateral = 0.35f;
  q.maxDy = c.wall_top_dy();
  wr(&s, 0x8c, uint32_t(1));
  s.x90 = 1;
  s.maxDist = 1.0f;
  q.maxAhead = 0.1f;
  q.minDy = 1.0f;
  q.side0 = q.side1 = 0.6f;
  q.keepT = q.snapBehind = 1;
  q.flipByForward = 1;
  q.flat = 0;
  search_contour(p, w, c, p.contour[2], 7, q, false);
  if (!s.pending) {
    q.include |= 0x400;
    s.maxDist = 0.5f;
    q.maxAhead = 0.5f;
    search_contour(p, w, c, p.contour[2], 7, q, false);
  }
  if (!s.pending) p.contour[2].result.ok = 0;
}

}  // namespace msm2::wallprobe
