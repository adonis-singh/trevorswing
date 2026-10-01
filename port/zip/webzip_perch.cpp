// HeroTraversalTargeting perch and zip-point candidates. docs/re/webzip.md section 1.4.
#include <cassert>
#include <cmath>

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

}  // namespace msm2::zip
