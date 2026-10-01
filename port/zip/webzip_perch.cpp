// HeroTraversalTargeting perch and zip-point candidates. docs/re/webzip.md section 1.4.
#include <cassert>
#include <cmath>
#include <cstring>
#include <utility>

#include "msm2/launch_gather.h"
#include "msm2/zip_perch.h"

namespace msm2::zip {
namespace {

sf F(int32_t i) { return sf(float(i)); }
sf Floor(sf x) { return sf(__builtin_floorf(x.v)); }
sf Fma(sf a, sf b, sf c) { return sf(__builtin_fmaf(a.v, b.v, c.v)); }
bool Looping(const ledge::Curve& c) { return c.flags & 1; }

}  // namespace

float SplineSegLength(const ledge::Spline& s, int32_t seg, float u0f, float u1f, int32_t steps) {
  if (steps == 0) return 0.0f;
  const int32_t n = ((steps + 5) & ~3) - 2;
  const sf u0 = u0f, h = (sf(u1f) - u0) / F(n);
  const sf offs[4] = {sf(0.0f), h, h + h, h * sf(3.0f)};
  const Vec3* blk = s.coef + seg * 4;
  const Vec3 b = blk[1], c = blk[2], d = blk[3];
  sf acc[4], sq[4];
  auto speed = [&](sf base, int lane) {
    const sf x = base + offs[lane];
    const sf t2 = x + x, t3 = (x * x) * sf(3.0f);
    const sf dy = Fma(sf(d.y), t3, Fma(sf(c.y), t2, sf(b.y)));
    const sf dz = Fma(sf(d.z), t3, Fma(sf(c.z), t2, sf(b.z)));
    const sf dx = Fma(sf(d.x), t3, Fma(sf(c.x), t2, sf(b.x)));
    return sqrt_ss(Fma(dx, dx, Fma(dy, dy, dz * dz)));
  };
  static constexpr float kFirst[4] = {1.0f, 4.0f, 2.0f, 4.0f}, kNext[4] = {2.0f, 4.0f, 2.0f, 4.0f},
                         kLast[4] = {0.0f, 0.0f, -1.0f, -4.0f};
  for (int k = 0; k < 4; ++k) {
    sq[k] = speed(u0, k);
    acc[k] = sq[k] * sf(kFirst[k]);
  }
  for (int32_t i = 4; i <= n; i += 4) {
    const sf base = F(i) * h + u0;
    for (int k = 0; k < 4; ++k) {
      sq[k] = speed(base, k);
      acc[k] = Fma(sq[k], sf(kNext[k]), acc[k]);
    }
  }
  for (int k = 0; k < 4; ++k) acc[k] = Fma(sq[k], sf(kLast[k]), acc[k]);
  return float(((((acc[0] + acc[1]) + acc[2]) + acc[3]) * h) * sf(0.33333334f));
}

float SplineArc(const ledge::Spline& s, float u0, float u1, int32_t steps) {
  const ledge::SegU a = ledge::SplineSegment(s, u0);
  ledge::SegU b = ledge::SplineSegment(s, u1);
  if (b.seg > a.seg && !(b.u >= 0.0001f)) {
    b.seg -= 1;
    b.u = 1.0f;
  }
  if (b.seg == a.seg) return SplineSegLength(s, a.seg, a.u, b.u, steps);
  auto L = [&](int32_t i) { return sf(s.seg[2 * i]); };
  sf sum = 0.0f;
  int32_t i = a.seg + 1;
  const int32_t cnt = b.seg - i;
  if (i < b.seg && uint32_t(cnt) >= 8) {
    sf lo[4] = {0.0f, 0.0f, 0.0f, 0.0f}, hi[4] = {0.0f, 0.0f, 0.0f, 0.0f};
    for (const int32_t end = b.seg - cnt % 8; i < end; i += 8)
      for (int k = 0; k < 4; ++k) {
        lo[k] = lo[k] + L(i + k);
        hi[k] = hi[k] + L(i + 4 + k);
      }
    sf q[4];
    for (int k = 0; k < 4; ++k) q[k] = hi[k] + lo[k];
    sum = (q[2] + q[0]) + (q[3] + q[1]);
  }
  for (; i < b.seg; ++i) sum = sum + L(i);
  sum = sum + sf(SplineSegLength(s, a.seg, a.u, 1.0f, steps));
  return float(sum + sf(SplineSegLength(s, b.seg, 0.0f, b.u, steps)));
}

float CurveArc(const ledge::Curve& c, float x0, float x1, int32_t steps) {
  if (!(x0 < x1) && !(x0 > x1)) return 0.0f;
  if (c.flags & 0x80) return float(sf(Len(c.pts[1] - c.pts[0])) * (sf(x1) - sf(x0)));
  if (!c.spline || c.spline->n == 0) return 0.0f;
  const sf segs = F(Looping(c) ? c.npts : c.npts - 1);
  return SplineArc(*c.spline, float(Sat(sf(x0) / segs)), float(Sat(sf(x1) / segs)), steps);
}

float CurveArcAt(const ledge::Curve& c, float tf, bool exact, int32_t steps) {
  sf t = tf;
  if (!(t >= sf(0.0f)) || t > sf(1.0f)) t = Sat(t);
  const int32_t n = c.npts, m = int32_t(c.nsamples) - 1;
  const int32_t segs = Looping(c) ? n : n - 1;
  const uint32_t per = uint32_t(m) / uint32_t(int64_t(float(segs)));
  const sf perF = F(int32_t(per));
  const sf x = F(segs) * t;
  const sf fl = Floor(x);
  const sf fr = (x - fl) * perF;
  const sf fl2 = Floor(fr);
  const int32_t k = int32_t(fl.v) * int32_t(per) + int32_t(fl2.v);
  const int32_t j = int64_t(k) + 1 < int64_t(m) ? k + 1 : m;
  if (c.ctype != 2 && !exact) return float(sf(CurveArc(c, float(F(k) / perF), x.v, steps)) + sf(c.samples[k]));
  sf s = c.samples[k];
  if (j < int32_t(c.nsamples)) s = (sf(c.samples[j]) - s) * (fr - fl2) + s;
  return s.v;
}

float CurveParamAtArc(const ledge::Curve& c, float sv, bool exact) {
  const sf s = sv;
  const int32_t n = c.npts, m = int32_t(c.nsamples) - 1;
  const int32_t segs = Looping(c) ? n : n - 1;
  const uint32_t per = uint32_t(m) / uint32_t(int64_t(float(segs)));
  const sf h = sf(1.0f) / F(int32_t(per));
  int32_t i = 0;
  while (i < m && s >= sf(c.samples[i + 1])) ++i;
  if (i == m) return 1.0f;
  const sf segsF = F(segs);
  sf x0 = F(i) * h, r = s - sf(c.samples[i]), x1 = x0 + h, seg = sf(c.samples[i + 1]) - sf(c.samples[i]);
  if (c.ctype == 2) return float(Sat((Sat(r / seg) * h + x0) / segsF));
  if (exact) return float(Sat((Sat(r / seg) * (F(i + 1) * h - x0) + x0) / segsF));
  auto frac = [&] { return seg >= sf(0.0001f) ? Sat(r / seg) : sf(0.0f); };
  sf f;
  if (!(seg >= sf(0.005f))) {
    f = frac();
  } else {
    sf prev = 3.40282347e+38f;
    for (;;) {
      if (seg >= prev) {
        f = Sat(r / seg);
        break;
      }
      const sf mid = (x1 + x0) * sf(0.5f);
      prev = seg;
      const sf a = CurveArc(c, x0.v, mid.v, 0x20);
      if (!(a >= seg * sf(0.2f))) {
        const sf b = CurveArc(c, mid.v, x1.v, 0x20);
        if (!(b + a >= seg)) return float(Sat(mid / segsF));
      }
      seg = a > r ? a : seg - a;
      const bool lower = r < a;
      x1 = lower ? mid : x1;
      x0 = lower ? x0 : mid;
      r = lower ? r : r - a;
      if (!(seg >= sf(0.005f))) {
        f = frac();
        break;
      }
    }
  }
  return float(Sat(((x1 - x0) * f + x0) / segsF));
}

float CurveAdvance(const ledge::Curve& c, float t0, float dist, bool exact, float* moved) {
  const sf a0 = CurveArcAt(c, t0, exact, 0x40);
  const sf s = a0 + sf(dist);
  const sf total = c.samples ? sf(c.samples[c.nsamples - 1]) : sf(0.0f);
  sf at, mv;
  if (Looping(c)) {
    const sf ak = CurveArcAt(c, float(Sat(F(c.k0) / F(c.npts))), exact, 0x40);
    if (c.k0 == 0 || s > ak) {
      const sf len = total - ak, r = s - ak;
      at = (r - Floor(r / len) * len) + ak;
      mv = dist;
    } else {
      at = fmax_sse(s, sf(0.0f));
      mv = at - a0;
    }
  } else {
    at = fmin_sse(fmax_sse(s, sf(0.0f)), total);
    mv = at - a0;
  }
  if (moved) *moved = mv.v;
  return CurveParamAtArc(c, at.v, exact);
}

bool PickLedgePoint(float* t, uint8_t* flag, const ledge::CurveXform& x, const Vec3& P, const Vec3& d,
                    uint32_t mode) {
  assert((mode & ~8u) == 1);
  const bool keepSide = mode & 8;
  *flag = 0;
  const XZ dh = NormXZ_MaxZ0X(d.x, d.z);
  const Vec3 A0{P.x, 0.0f, P.z};
  const Vec3 A1{float(dh.x * sf(250.0f) + sf(P.x)), 0.0f, float(dh.z * sf(250.0f) + sf(P.z))};
  const Vec3 B1{float(sf(d.x) * sf(250.0f) + sf(P.x)), float(sf(250.0f) * sf(d.y) + sf(P.y)),
                float(sf(d.z) * sf(250.0f) + sf(P.z))};
  const ledge::Curve& c = x.curve;
  const int32_t n = c.npts, segs = (c.flags & 1) ? n : n - 1;
  const float* m = &x.m.r[0].x;
  sf best = -1e+30f, bestD2 = 1e+30f, arc = 0.0f;
  for (int32_t i = 0; i < segs; ++i) {
    const Vec3 a = launch::ControlPointWorld(x, i), b = launch::ControlPointWorld(x, (i + 1) % n);
    const sf len = Len_MaxYZX(a - b);
    if (len >= sf(0.001f)) {
      const Vec3 ah{a.x, 0.0f, a.z}, bh{b.x, 0.0f, b.z};
      Vec3 o0{}, o1{}, q{};
      float sh = 0.0f, s1 = 0.0f, sr = 0.0f;
      if (!ledge::ClosestSegmentSegment(&o0, &o1, &sh, &s1, ah, bh, A0, A1))
        ledge::ClosestOnSegment(ah, bh, A0, nullptr, &sh);
      if (!ledge::ClosestSegmentSegment(&q, &o1, &sr, &s1, a, b, P, B1))
        q = ledge::ClosestOnSegment(a, b, P, nullptr, &sr);
      const sf ex = sf(b.x) - sf(a.x), ez = sf(b.z) - sf(a.z);
      const XZ e = NormXZ_MaxZ0X(ex, ez);
      const sf px = ex * sf(sh) + sf(a.x), py = (sf(b.y) - sf(a.y)) * sf(sh) + sf(a.y),
               pz = ez * sf(sh) + sf(a.z);
      const sf w = Sat((sf(fabs_bits(e.x * dh.x + e.z * dh.z)) - sf(0.88f)) * sf(12.500003f));
      const sf sb = (sf(sr) - sf(sh)) * w + sf(sh);
      const sf qx = (sf(q.x) - px) * w + px, qy = (sf(q.y) - py) * w + py, qz = (sf(q.z) - pz) * w + pz;
      const sf vx = qx - sf(P.x), vy = qy - sf(P.y), vz = qz - sf(P.z);
      if ((vy * sf(d.y) + sf(d.x) * vx) + sf(d.z) * vz >= sf(0.0f)) {
        const Vec3 vn = Norm_MaxYZX({vx.v, vy.v, vz.v});
        const XZ vh = NormXZ_MaxZ0X(vx, vz);
        const sf c3 = (sf(vn.x) * sf(d.x) + sf(vn.y) * sf(d.y)) + sf(d.z) * sf(vn.z);
        const sf c2 = vh.x * dh.x + vh.z * dh.z;
        const sf score = (c3 - c2) * w + c2;
        if (score >= sf(0.0f)) {
          const sf d2 = vz * vz + vx * vx;
          if (score > best + sf(0.001f) || (!(d2 >= bestD2) && score + sf(0.002f) > best)) {
            const float tt = CurveAdvance(c, 0.0f, float(sb * len + arc), false, nullptr);
            const Vec3 tan = ledge::Tangent(c, tt);
            const sf twx = (sf(tan.y) * sf(m[4]) + sf(tan.x) * sf(m[0])) + sf(tan.z) * sf(m[8]);
            const sf twz = (sf(tan.y) * sf(m[6]) + sf(tan.x) * sf(m[2])) + sf(tan.z) * sf(m[10]);
            const XZ tw = NormXZ_MaxZ0X(twx, twz);
            const XZ side = NormXZ_MaxZ0X(-tw.x, tw.z);
            sf sd = side.z * sf(d.x) + side.x * sf(d.z);
            uint8_t fl = 0;
            if (!keepSide && !(sd >= sf(0.0f))) {
              sd = -sd;
              fl = 1;
            }
            if (sd > sf(0.0f)) {
              *t = tt;
              best = score;
              *flag = fl;
              bestD2 = d2;
            }
          }
        }
      }
    } else if (segs == 1) {
      *t = 0.5f;
      *flag = 0;
      break;
    }
    arc = arc + len;
  }
  return best < sf(-1e+30f) || best > sf(-1e+30f);
}

bool LedgeAt(ledge::Entry& out, const ledge::Entry& src, const launch::LedgePathComponent& comp,
             const ledge::CurveXform& x, const Vec3& P, const Vec3& d, uint32_t mode, PathQueries& q) {
  const uint8_t fl = uint8_t(comp.Flags);
  bool flip;
  if (!(fl & 4) && comp.Kind == 0 && !(mode & 4))
    flip = false;
  else if (mode & 8)
    flip = false;
  else
    flip = (mode & 2) ? (fl >> 3) & 1 : true;
  if (comp.Kind == 4) {
    ledge::SetRef(out, q.PathHandle(x), 0.5f, src.flag, nullptr, q);
    return true;
  }
  float t = 0.0f;
  uint8_t flag = 0;
  if (!PickLedgePoint(&t, &flag, x, P, d, (flip ? 0u : 8u) | (mode & 0x31))) return false;
  ledge::SetRef(out, q.PathHandle(x), t, flag, nullptr, q);
  return true;
}

bool LedgeAtRef(ledge::Entry& out, const ledge::Entry& src, const Vec3& P, const Vec3& d, uint32_t mode,
                PathQueries& q) {
  const launch::LedgePathComponent* comp = nullptr;
  const ledge::CurveXform* x = q.Path(src.handle, &comp);
  return x && LedgeAt(out, src, *comp, *x, P, d, mode, q);
}

namespace {

// Inline normalize with s*v and k*v products: m = vmaxss(vmaxss(|z|,|y|),|x|), sum (y^2 + x^2) + z^2.
Vec3 NormSV(sf x, sf y, sf z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (!(m > sf(0.0f))) return {float(x), float(y), float(z)};
  const sf s = sf(1.0f) / m;
  const sf xs = s * x, ys = s * y, zs = s * z;
  const sf k = sf(1.0f) / sqrt_ss((ys * ys + xs * xs) + zs * zs);
  return {float(k * xs), float(k * ys), float(k * zs)};
}
// Inline length, m = vmaxss(vmaxss(|y|,|z|),|x|), s*v products, sum (y^2 + x^2) + z^2.
sf LenSV_MaxYZX(sf x, sf y, sf z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(y), fabs_bits(z)), fabs_bits(x));
  const sf s = sf(1.0f) / m;
  const sf xs = s * x, ys = s * y, zs = s * z;
  const sf r = sqrt_ss((ys * ys + xs * xs) + zs * zs) * m;
  return sf(0.0f) < m ? r : sf(0.0f);
}
// Inline XZ length, m = vmaxss(|x|,|z|), v*s products, sum z^2 + x^2.
sf LenXZ_VS(sf x, sf z) {
  const sf m = fmax_sse(fabs_bits(x), fabs_bits(z));
  const sf s = sf(1.0f) / m;
  const sf xs = x * s, zs = z * s;
  const sf r = sqrt_ss(zs * zs + xs * xs) * m;
  return sf(0.0f) < m ? r : sf(0.0f);
}

Vec3 Pos(const Mat4& m) { return {m.r[3].x, m.r[3].y, m.r[3].z}; }

}  // namespace

ledge::Entry LoadEntry(const launch::PerchRecord& r) {
  ledge::Entry e;
  std::memcpy(&e, reinterpret_cast<const uint8_t*>(&r) + offsetof(launch::PerchRecord, LedgeData), sizeof e);
  return e;
}
void StoreEntry(launch::PerchRecord& r, const ledge::Entry& e) {
  std::memcpy(reinterpret_cast<uint8_t*>(&r) + offsetof(launch::PerchRecord, LedgeData), &e, sizeof e);
}

Vec4 Bounds(const ledge::CurveXform* x) {
  if (!x) return {0.0f, FloatFromBits(0xc9800000u), 0.0f, 0.0f};
  const Mat4& m = x->m;
  const Vec3& o = x->center;
  const sf r = fmax_sse(fmax_sse(fabs_bits(sf(x->scale.z)), fabs_bits(sf(x->scale.y))), fabs_bits(sf(x->scale.x))) *
               x->radius;
  return {float(((sf(o.y) * m.r[1].x + sf(o.x) * m.r[0].x) + sf(o.z) * m.r[2].x) + m.r[3].x),
          float(((sf(o.y) * m.r[1].y + sf(o.x) * m.r[0].y) + sf(o.z) * m.r[2].y) + m.r[3].y),
          float(((sf(o.y) * m.r[1].z + sf(o.x) * m.r[0].z) + sf(o.z) * m.r[2].z) + m.r[3].z), float(r)};
}

bool InsertRecord(launch::PerchRecord** list, uint32_t& n, uint32_t max, launch::PerchRecord* r) {
  bool changed = false;
  for (uint32_t i = 0; i < n; ++i) {
    if (sf(r->Score) > list[i]->Score) {
      std::swap(list[i], r);
      changed = true;
    }
  }
  if (n < max) {
    list[n++] = r;
    return true;
  }
  return changed;
}

bool SwingReach(const PerchCtx& c, const Vec3& p) {
  const Vec3 H = Pos(c.hero);
  const sf hy = sf(p.y) - H.y;
  const sf k = Sat((LenXZ_VS(c.vel.x, c.vel.z) - sf(16.0f)) * sf(FloatFromBits(0x3daaaaabu)));
  const sf dx = sf(p.x) - H.x, dz = sf(p.z) - H.z;
  const sf horiz = LenXZ_MaxXZ(dx, dz);
  if (LenSV_MaxYZX(dx, hy, dz) > k * sf(3.0f) + sf(12.0f)) return false;
  if (horiz > k * sf(4.0f) + sf(8.0f)) return false;
  if (!(hy >= sf(0.0f)) || hy > sf(12.0f)) return false;
  const sf T = sf(c.speedXZ) >= sf(0.01f) ? horiz / c.speedXZ : sf(1000.0f);
  const Vec3& A = c.attach;
  const sf apx = sf(A.x) - p.x, apy = sf(A.y) - p.y, apz = sf(A.z) - p.z;
  const sf L1 = LenSV_MaxYZX(apx, apy, apz);
  const sf L0 = Len(H - A);
  if (L1 > (sf(2.0f) - Ramp(float(T), 0.33f, 1.0f)) + L0) return false;
  const sf h1 = LenXZ_MaxZX(apx, apz);
  const sf drop = sqrt_ss(fmax_sse(L0 * L0 - h1 * h1, sf(0.0f)));
  if (drop - (sf(A.y) - p.y) > sf(10.0f)) return false;
  if (sf(p.y) - sf(0.5f) >= c.swingY) return true;
  const sf lim = fmin_sse(L0 - sf(25.0f), T * sf(2.5f));
  return !(L1 > L0 - lim);
}

bool BuildNear(const PerchCtx& c, PerchPool& pool, launch::PerchRecord& rec, const ledge::Entry& src,
               PathQueries& q) {
  ledge::Entry e = LoadEntry(rec);
  const Vec3 H = Pos(c.hero);
  const bool hit = LedgeAtRef(e, src, H, c.stick, 1, q);
  StoreEntry(rec, e);
  if (!hit) return false;
  const sf dx = sf(e.point.x) - H.x, dy = sf(e.point.y) - H.y, dz = sf(e.point.z) - H.z;
  const Vec3& s = c.side;
  const sf a = (sf(s.y) * dy + sf(s.x) * dx) + sf(s.z) * dz;
  const sf px = dx - sf(s.x) * a, pz = dz - sf(s.z) * a, py = dy - sf(s.y) * a;
  const Vec3& k = c.stick;
  const sf dist = (dy * k.y + sf(k.x) * dx) + sf(k.z) * dz;
  const XZ h = NormXZ_MaxZ0X(dx, dz);
  const sf facing = sf(k.z) * h.z + sf(k.x) * h.x;
  const Vec3 n = NormSV(px, py, pz);
  if (dist >= sf(20.0f) || a >= sf(0.5f) || !(dy > sf(-1.0f)) || dy >= sf(3.0f) || !(facing > sf(0.998f)) ||
      !((sf(n.y) * k.y + sf(k.x) * n.x) + sf(k.z) * n.z > sf(0.93f)))
    return false;
  rec.Target = e.point;
  rec.Normal = e.side;
  rec.Adjusted = e.point;
  rec.Dist = float(dist);
  rec.Score = float(facing);
  rec.Type = 1;
  return InsertRecord(pool.near, pool.nNear, 2, &rec);
}

bool BuildAlt(const PerchCtx& c, PerchPool& pool, launch::PerchRecord& rec, const ledge::Entry& src,
              const launch::LedgePathComponent& comp, const PerchEntity& ent, PathQueries& q) {
  if (comp.Kind > 9 || !((0x24eu >> comp.Kind) & 1)) return false;
  if (sf(6.0f) > c.speed && !c.hasZipComp) return false;
  const Vec3 H = Pos(c.hero);
  const Vec4 b = Bounds(ent.xform);
  const Vec3 C{b.x, b.y, b.z};
  const sf lim = sf(b.w) + sf(28.0f);
  if (sf(Len(C - c.eye)) > lim && sf(Len(C - H)) > lim) return false;
  ledge::Entry e = LoadEntry(rec);
  const bool hit = LedgeAtRef(e, src, c.eye, c.velDir, 9, q);
  StoreEntry(rec, e);
  if (!hit) return false;
  if (comp.Kind == 4) {
    e.t = 0.5f;
    ledge::UpdateRef(e, q);
    StoreEntry(rec, e);
  }
  const Vec3 p = e.point;
  const sf dx = sf(p.x) - H.x, dy = sf(p.y) - H.y, dz = sf(p.z) - H.z;
  const Vec3 n = NormSV(dx, dy, dz);
  if (!(dy >= sf(-4.0f))) return false;
  const sf horiz = LenXZ_MaxZX(dx, dz);
  if (dy > sf(12.0f) || horiz > sf(16.0f)) return false;
  const bool across = !(fabs_bits(dz * c.velSide.z + dx * c.velSide.x) >= sf(0.45f));
  bool facing = !(fabs_bits(dz * c.side2.z + dx * c.side2.x) >= sf(0.45f));
  if (!(horiz >= sf(3.0f)) && !(fabs_bits(dy) >= sf(3.0f)) && !facing) {
    const Vec3 o = Norm({float(dx), 0.0f, float(dz)});
    facing = (sf(o.y) * c.stick2.y + sf(o.x) * c.stick2.x) + sf(o.z) * c.stick2.z > sf(0.5f);
  }
  if (!facing || !across) return false;
  Vec3 s = e.side;
  if ((sf(s.x) * dx + sf(s.y) * dy) + sf(s.z) * dz > sf(0.0f)) {
    e.flag = e.flag == 0;
    ledge::UpdateRef(e, q);
    StoreEntry(rec, e);
    s = -s;
  }
  if ((sf(s.y) * c.velDir.y + sf(s.x) * c.velDir.x) + sf(s.z) * c.velDir.z > sf(-0.5f)) return false;
  if (c.hasZipComp && !SwingReach(c, p)) return false;
  if (c.hasGravComp) {
    const sf sxz = c.speedXZ;
    if (!(sxz >= sf(6.0f)) || !(sf(c.elev) >= sf(-45.0f)) || sf(c.elev) > sf(45.0f)) return false;
    const sf hx = sf(p.x) - H.x, hz = sf(p.z) - H.z, hy = sf(p.y) - H.y;
    const sf horiz2 = LenXZ_MaxXZ(hx, hz);
    if (LenSV_MaxYZX(hx, hy, hz) > sf(12.0f) || horiz2 > sf(10.0f)) return false;
    if (!(hy >= sf(-2.0f)) || hy > sf(6.0f)) return false;
    const sf vy = c.vel.y;
    const sf T = (horiz2 + sf(0.5f)) / sxz;
    const sf up = vy > sf(0.0f) ? vy / c.gravUp : sf(0.0f);
    const sf t1 = fmin_sse(T, up);
    sf y = (vy * t1 + H.y) - (t1 * t1) * (sf(0.5f) * c.gravUp);
    if (!(up >= T)) {
      const sf dt = T - up;
      y = y - (dt * dt) * (sf(c.gravDown) * sf(-0.5f));
    }
    if (y > sf(p.y) + sf(1.0f) || !(y >= sf(p.y) - sf(7.0f))) return false;
  }
  const Vec3 f{c.cam.r[2].x, c.cam.r[2].y, c.cam.r[2].z};
  rec.Target = e.point;
  rec.Normal = e.side;
  rec.Adjusted = e.point;
  rec.Id = (uint32_t(ent.index & 0x7ff) << 20) | (ent.serial & 0xfffff);
  rec.Dist = float((dy * f.y + dx * f.x) + dz * f.z);
  rec.Facing = float((sf(n.x) * f.x + sf(n.y) * f.y) + sf(n.z) * f.z);
  rec.Type = 2;
  rec.Kind = comp.Kind;
  rec.PathFlags[0] = comp.Flags;
  rec.PathFlags[1] = comp.Flags2;
  rec.Score = PerchAltScore(rec, (comp.Flags >> 20) & 1);
  return InsertRecord(pool.alt, pool.nAlt, 4, &rec);
}

void IssueAltSweeps(PerchPool& pool, PerchPick& pick, const Vec3& o, launch::IssueQueries& q) {
  constexpr float kRadius = FloatFromBits(0x3ecccccdu);
  pick.issued = true;
  pick.count = 0;
  for (uint32_t i = 0; i < pool.nAlt; ++i) {
    launch::PerchRecord& r = *pool.alt[i];
    r.SweepCount = 0;
    const Vec3 T = r.Target;
    const Vec3 P{T.x, float(sf(T.y) + sf(1.25f)), T.z};
    uint64_t cpl = 0, ign = 0;
    if (const uint64_t ent = q.Entity(r.Id)) cpl = q.Component(ent, launch::kClassCustomPointLaunch);
    if (cpl) {
      ign = q.CustomLaunchIgnore(cpl);
      if (ign) q.Ignore(ign);
    } else {
      launch::IssueDirectTest(r, T, FloatFromBits(0x3f0ccccdu), q);
    }
    const sf dx = sf(P.x) - o.x, dz = sf(P.z) - o.z;
    const sf adx = fabs_bits(dx), adz = fabs_bits(dz);
    const sf m = fmax_sse(adz, adx);
    const sf qz = dz / m, qx = dx / m;
    const sf h = sf(0.0f) < m ? sqrt_ss(qz * qz + qx * qx) * m : sf(0.0f);
    const sf ang = sf(Atan2(float(sf(P.y) - o.y), float(h))) * sf(FloatFromBits(0xc2652ee0u));
    const sf w = fmin_sse(sf(1.5f) - Sat((ang - sf(20.0f)) * sf(0.04f)), fmax_sse(h, sf(0.5f)));
    const sf m2 = fmax_sse(adx, fmax_sse(adz, sf(0.0f)));
    sf nx = dx, nz = dz;
    if (m2 > sf(0.0f)) {
      const sf s = sf(1.0f) / m2;
      const sf zs = s * dz, xs = s * dx;
      const sf k = sf(1.0f) / sqrt_ss(zs * zs + xs * xs);
      nz = k * zs;
      nx = k * xs;
    }
    const sf ux = nx * w, uz = nz * w;
    const sf k2 = Sat((h - sf(4.0f)) * sf(FloatFromBits(0x3e2aaaabu)));
    const sf Ax = sf(P.x) - ux, Az = sf(P.z) - uz, Bx = sf(o.x) + ux, Bz = sf(o.z) + uz;
    const sf Mx = (sf(P.x) - o.x) * sf(0.5f) + o.x, Mz = (sf(P.z) - o.z) * sf(0.5f) + o.z;
    const sf my = ((sf(P.y) - o.y) + k2) * sf(0.5f);
    Vec3 Q;
    if (ang > sf(0.0f)) {
      const sf f = sf(1.0f) - Sat((ang - sf(5.0f)) * sf(0.1f));
      Q = {float((Mx - Bx) * f + Bx), float(my * f + o.y), float((Mz - Bz) * f + Bz)};
    } else {
      const sf f = sf(1.0f) - Sat((fabs_bits(ang) - sf(10.0f)) * sf(0.05f));
      Q = {float((Mx - Ax) * f + Ax), float(((my + o.y) - P.y) * f + P.y), float((Mz - Az) * f + Az)};
    }
    launch::IssueSweepTest(r, o, Q, kRadius, true, false, q);
    launch::IssueSweepTest(r, Q, P, kRadius, false, false, q);
    const sf ax = sf(T.x) - nx * sf(3.0f), az = sf(T.z) - nz * sf(3.0f);
    const sf bx = nx * sf(6.0f) + ax, bz = nz * sf(6.0f) + az;
    for (const float drop : {1.0f, 2.0f, 3.0f}) {
      const float y = float(sf(T.y) - sf(drop));
      launch::IssueSweepTest(r, {float(ax), y, float(az)}, {float(bx), y, float(bz)}, kRadius, false, true, q);
    }
    if (ign) q.Unignore(ign);
  }
}

const launch::PerchRecord* SelectPerch(PerchPool& pool, PerchPick& pick, launch::SweepQueries& q) {
  if (pick.issued) {
    pick.rec.Type = 0;
    pick.count = launch::CollectSwept(pool.alt, pool.nAlt, &pick.rec, 1, false, q);
    pick.issued = false;
  }
  return pick.count ? &pick.rec : nullptr;
}

void GatherPerches(const PerchCtx& c, PerchPool& pool, const ledge::Entry* list, uint32_t n, PerchWorld& w) {
  const bool aligned =
      (sf(c.stick.y) * c.camFwd.y + sf(c.stick.x) * c.camFwd.x) + sf(c.stick.z) * c.camFwd.z > sf(0.7f);
  const PerchEntity* standing = w.Standing();
  for (uint32_t i = 0; i < n; ++i) {
    if (pool.count == 0x80) return;
    const ledge::Entry& e = list[i];
    const launch::LedgePathComponent* comp = nullptr;
    const PerchEntity* ent = w.Entity(e.handle, &comp);
    if (!ent || !comp || ent == standing) continue;
    if ((comp->Kind < 4 || comp->Kind == 9) && !c.noPerch && BuildNear(c, pool, pool.rec[pool.count], e, w)) {
      if (++pool.count == 0x80) return;
    }
    if (!c.noPerch && aligned && c.alt && BuildAlt(c, pool, pool.rec[pool.count], e, *comp, *ent, w)) {
      if (++pool.count == 0x80) return;
    }
  }
}

}  // namespace msm2::zip
