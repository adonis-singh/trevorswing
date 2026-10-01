// Curve queries on LedgePath curves (0x31102b0, 0x310f440, 0x310de00, 0x310f410, 0x30d4560, 0x30d4880,
// 0x310ce70, 0x310c8d0, 0x310d2d0) and their world-space wrappers (0x29e7400, 0x29e7250, 0x29e75a0).
#include "msm2/ledge.h"

namespace msm2::ledge {
namespace {

// vroundss mode 1.
sf Floor(sf x) {
  float r;
  __asm__("vroundss $1, %1, %1, %0" : "=x"(r) : "x"(x.v));
  return r;
}
sf F(int32_t i) { return sf(float(i)); }
// jne after vucomiss: unordered counts as equal.
bool Ne(sf a, sf b) { return a < b || a > b; }
// ((a.y-b.y)^2 + (a.x-b.x)^2) + (a.z-b.z)^2
sf Dist2(const Vec3& a, const Vec3& b) {
  sf dy = sf(a.y) - b.y, dx = sf(a.x) - b.x, dz = sf(a.z) - b.z;
  return (dy * dy + dx * dx) + dz * dz;
}
bool Looping(const Curve& c) { return c.flags & 1; }
// Segment count as a divisor: looping n, else n - 1.
int32_t Spans(const Curve& c) { return Looping(c) ? c.npts : c.npts - 1; }
// Index of the point after i.
int32_t Next(const Curve& c, int32_t i) {
  const int32_t n = c.npts, k0 = c.k0, b = i + 1, m = b > 0 ? b : 0;
  if (!Looping(c)) return m < n - 1 ? m : n - 1;
  if (k0 == 0) return (b % n + n) % n;
  if (b <= k0) return m;
  return (m - k0) % (n - k0) + k0;
}
// row-vector transform: (p.y*r1 + p.x*r0) + (p.z*r2 + r3)
Vec3 Xform(const Mat4& m, const Vec3& p) {
  return {float((sf(p.y) * m.r[1].x + sf(p.x) * m.r[0].x) + (sf(p.z) * m.r[2].x + m.r[3].x)),
          float((sf(p.y) * m.r[1].y + sf(p.x) * m.r[0].y) + (sf(p.z) * m.r[2].y + m.r[3].y)),
          float((sf(p.y) * m.r[1].z + sf(p.x) * m.r[0].z) + (sf(p.z) * m.r[2].z + m.r[3].z))};
}
Vec3 Mid(const Vec3& a, const Vec3& b) {
  return {float((sf(b.x) - a.x) * sf(0.5f) + a.x), float((sf(b.y) - a.y) * sf(0.5f) + a.y),
          float((sf(b.z) - a.z) * sf(0.5f) + a.z)};
}
Vec3 Lerp(const Vec3& a, const Vec3& b, sf s) {
  return {float((sf(b.x) - a.x) * s + a.x), float((sf(b.y) - a.y) * s + a.y), float((sf(b.z) - a.z) * s + a.z)};
}

}  // namespace

SegU SplineSegment(const Spline& s, float tf) {
  const sf t = tf;
  const int32_t n = s.n;
  if (n == 0) return {0, 0.0f};
  if (s.loop & 1) {
    const sf x = s.k0 == 0 ? t - Floor(t) : fmax_sse(t, sf(0.0f));
    const sf y = F(n) * x;
    const sf fy = Floor(y);
    SegU r{int32_t(fy.v), float(y - fy)};
    if (r.seg >= s.k0) {
      const int32_t m = r.seg > 0 ? r.seg : 0;
      const int32_t nn = n < 1 ? 1 : n;
      r.seg = (m - s.k0) % (nn - s.k0) + s.k0;
    }
    return r;
  }
  const sf y = Sat(t) * F(n - 1);
  const sf fy = Floor(y);
  const bool one = t == sf(1.0f);
  return {int32_t((one ? fy - sf(1.0f) : fy).v), float(one ? sf(1.0f) : y - fy)};
}

Vec3 Eval(const Curve& c, float tf) {
  const sf t = Sat(sf(tf));
  if (c.flags & 0x80) return Lerp(c.pts[0], c.pts[1], t);
  if (!c.spline || c.spline->n == 0) return {0.0f, 0.0f, 0.0f};
  const SegU su = SplineSegment(*c.spline, t.v);
  const Vec3* k = c.spline->coef + 4 * su.seg;
  const sf u = su.u;
  auto axis = [&](float a, float b, float cc, float d) {
    return float((((u * d) * u + u * cc) * u) + (u * b + a));
  };
  return {axis(k[0].x, k[1].x, k[2].x, k[3].x), axis(k[0].y, k[1].y, k[2].y, k[3].y),
          axis(k[0].z, k[1].z, k[2].z, k[3].z)};
}

Vec3 Deriv(const Curve& c, float tf) {
  if (c.flags & 0x80) {
    const Vec3 &p0 = c.pts[0], &p1 = c.pts[1];
    return {float((sf(p1.x) - p0.x) * sf(0.5f)), float((sf(p1.y) - p0.y) * sf(0.5f)),
            float((sf(p1.z) - p0.z) * sf(0.5f))};
  }
  if (!c.spline || c.spline->n == 0) return {0.0f, 0.0f, 1.0f};
  const SegU su = SplineSegment(*c.spline, Sat(sf(tf)).v);
  const Vec3* k = c.spline->coef + 4 * su.seg;
  const sf u = su.u, u3 = (u * sf(3.0f)) * u, u2 = u + u;
  auto axis = [&](float b, float cc, float d) { return float((u2 * cc + b) + u3 * d); };
  return {axis(k[1].x, k[2].x, k[3].x), axis(k[1].y, k[2].y, k[3].y), axis(k[1].z, k[2].z, k[3].z)};
}

Vec3 Tangent(const Curve& c, float t) { return Norm(Deriv(c, t)); }

Vec3 ClosestOnSegment(const Vec3& a, const Vec3& b, const Vec3& p, float* s, float* sClamped) {
  const sf dx = sf(b.x) - a.x, dy = sf(b.y) - a.y, dz = sf(b.z) - a.z;
  const sf wx = sf(p.x) - a.x, wy = sf(p.y) - a.y, wz = sf(p.z) - a.z;
  const sf dot = (wy * dy + wx * dx) + wz * dz;
  const sf len2 = (dy * dy + dx * dx) + dz * dz;
  const sf r = dot / fmax_sse(len2, sf(1e-16f));
  if (s) *s = r.v;
  const sf sc = Sat(r);
  *sClamped = sc.v;
  return {float(dx * sc + a.x), float(dy * sc + a.y), float(dz * sc + a.z)};
}

bool ClosestSegmentSegment(Vec3* outA, Vec3* outB, float* sA, float* sB, const Vec3& a0, const Vec3& a1,
                           const Vec3& b0, const Vec3& b1) {
  const sf rx = sf(a0.x) - b0.x, ry = sf(a0.y) - b0.y, rz = sf(a0.z) - b0.z;
  const sf d1x = sf(a1.x) - a0.x, d1y = sf(a1.y) - a0.y, d1z = sf(a1.z) - a0.z;
  const sf d2x = sf(b1.x) - b0.x, d2y = sf(b1.y) - b0.y, d2z = sf(b1.z) - b0.z;
  const sf e = (d2y * d2y + d2x * d2x) + d2z * d2z;
  const sf b = (d2y * d1y + d2x * d1x) + d2z * d1z;
  const sf a = (d1y * d1y + d1x * d1x) + d1z * d1z;
  const sf den = a * e - b * b;
  if (!(fabs_bits(den) >= sf(1e-4f)) || !(fabs_bits(e) >= sf(1e-4f))) return false;
  const sf f = (ry * d2y + rx * d2x) + rz * d2z;
  const sf c = (d1y * ry + rx * d1x) + d1z * rz;
  const sf s = (f * b - c * e) / den;
  const sf t = (s * b + f) / e;
  *sA = Sat(s).v;
  *sB = Sat(t).v;
  *outA = Lerp(a0, a1, *sA);
  *outB = Lerp(b0, b1, *sB);
  return true;
}

Vec3 ClosestPolyline(const Curve& c, const Vec3& p, float* t, float* dist) {
  const int32_t nseg = Spans(c);
  sf best = 1e30f, bestS = 1e30f, prevS = 1e30f;
  int32_t bestI = 0;
  for (int32_t i = 0; i < nseg; ++i) {
    float s;
    const Vec3 q = ClosestOnSegment(c.pts[i], c.pts[Next(c, i)], p, nullptr, &s);
    const sf d2 = Dist2(p, q);
    if (fabs_bits(d2 - best) > sf(0.01f) || Ne(prevS, 1.0f) || Ne(s, 0.0f)) {
      if (d2 < best) {
        bestS = s;
        best = d2;
        bestI = i;
      }
    } else {
      const sf tv = fmin_sse(F(i) / F(Spans(c)), sf(1.0f));
      const Vec3 A = Eval(c, float(tv - sf(0.001f))), B = Eval(c, float(tv + sf(0.001f)));
      const sf dB = Dist2(B, p), dA = Dist2(A, p);
      if (dB < dA) {
        bestS = s;
        best = dB;
      }
      if (dA > dB) bestI = i;
    }
    prevS = s;
  }
  const sf tt = Sat((F(bestI) + bestS) / F(Spans(c)));
  const Vec3 out = Eval(c, tt.v);
  if (t) *t = tt.v;
  if (dist) *dist = Len(out - p);
  return out;
}

Vec3 ClosestSpline(const Curve& c, const Vec3& p, float* t, float* dist, int32_t iters) {
  const int32_t nseg = Spans(c);
  sf best = 1e30f, prevS = 1e30f;
  int32_t bestI = 0;
  for (int32_t i = 0; i < nseg; ++i) {
    float s;
    const Vec3 q = ClosestOnSegment(c.pts[i], c.pts[Next(c, i)], p, nullptr, &s);
    const sf d2 = Dist2(p, q);
    if (fabs_bits(d2 - best) > sf(0.01f) || Ne(prevS, 1.0f) || Ne(s, 0.0f)) {
      if (d2 < best) {
        bestI = i;
        best = d2;
      }
    } else {
      const sf tv = fmin_sse(F(i) / F(Spans(c)), sf(1.0f));
      const Vec3 A = Eval(c, float(tv - sf(0.001f))), B = Eval(c, float(tv + sf(0.001f)));
      const sf dB = Dist2(B, p), dA = Dist2(A, p);
      if (dA > dB) bestI = i;
      if (dB < dA) best = dB;
    }
    prevS = s;
  }
  const uint32_t steps = 8u * (uint32_t(iters) > 1u ? uint32_t(iters) : 1u);
  const int32_t np = Spans(c);
  sf tc = fmin_sse(F(bestI) / F(np), sf(1.0f));
  const sf dt = sf(1.0f) / (F(np) * sf(float(steps)));
  const sf tEnd = (sf(float(steps - 1)) * dt + tc) + sf(1e-4f);
  sf bestT = 0.0f, bestD = 1e30f;
  if (!(tc > tEnd)) {
    Vec3 prev = Eval(c, tc.v);
    for (;;) {
      const Vec3 A = prev;
      const sf t1 = tc + dt;
      prev = Eval(c, t1.v);
      float s;
      const Vec3 q = ClosestOnSegment(A, prev, p, nullptr, &s);
      const sf d2 = Dist2(p, q);
      if (d2 < bestD) bestT = sf(s) * dt + tc;
      tc = t1;
      bestD = fmin_sse(d2, bestD);
      if (!(t1 <= tEnd)) break;
    }
  }
  const sf tt = Sat(bestT);
  const Vec3 out = Eval(c, tt.v);
  if (t) *t = tt.v;
  if (dist) *dist = Len(out - p);
  return out;
}

Vec3 ClosestToSegment(const Curve& c, const Vec3& a, const Vec3& b, float* t, float* dist, int32_t iters) {
  const int32_t nseg = Spans(c);
  Vec3 L = Mid(a, b);  // closest point on a-b so far
  sf best = 1e30f, prevS = 1e30f;
  int32_t bestI = 0;
  // One chord of the curve against a-b: closest points (Qc on the chord, Ql on a-b) and the chord parameter.
  auto chord = [&](const Vec3& p0, const Vec3& p1, Vec3* Qc, Vec3* Ql) {
    float sA, sB;
    if (ClosestSegmentSegment(Qc, Ql, &sA, &sB, p0, p1, a, b)) return sf(sA);
    *Ql = Mid(a, b);
    float s;
    *Qc = ClosestOnSegment(p0, p1, *Ql, nullptr, &s);
    return sf(s);
  };
  for (int32_t i = 0; i < nseg; ++i) {
    Vec3 Qc, Ql;
    const sf s = chord(c.pts[i], c.pts[Next(c, i)], &Qc, &Ql);
    const sf d2 = Dist2(Ql, Qc);
    if (fabs_bits(d2 - best) > sf(0.01f) || Ne(prevS, 1.0f) || Ne(s, 0.0f)) {
      if (d2 < best) {
        L = Ql;
        best = d2;
        bestI = i;
      }
    } else {
      const sf tv = fmin_sse(F(i) / F(Spans(c)), sf(1.0f));
      const Vec3 A = Eval(c, float(tv - sf(0.001f))), B = Eval(c, float(tv + sf(0.001f)));
      const sf dB = Dist2(B, L), dA = Dist2(A, L);
      if (dB < dA) L = Ql;
      if (dA > dB) bestI = i;
      if (dB < dA) best = dB;
    }
    prevS = s;
  }
  const uint32_t steps = 8u * (uint32_t(iters) > 1u ? uint32_t(iters) : 1u);
  const int32_t np = Spans(c);
  sf tc = fmin_sse(F(bestI) / F(np), sf(1.0f));
  const sf dt = sf(1.0f) / (F(np) * sf(float(steps)));
  const sf tEnd = (sf(float(steps - 1)) * dt + tc) + sf(1e-4f);
  sf bestT = 0.0f, bestD = 1e30f;
  if (!(tc > tEnd)) {
    Vec3 prev = Eval(c, tc.v);
    for (;;) {
      const Vec3 A = prev;
      const sf t1 = tc + dt;
      prev = Eval(c, t1.v);
      Vec3 Qc, Ql;
      const sf s = chord(A, prev, &Qc, &Ql);
      const sf d2 = Dist2(Ql, Qc);
      if (d2 < bestD) {
        bestT = s * dt + tc;
        L = Ql;
      }
      tc = t1;
      bestD = fmin_sse(d2, bestD);
      if (!(t1 <= tEnd)) break;
    }
  }
  const sf tt = Sat(bestT);
  const Vec3 out = Eval(c, tt.v);
  if (t) *t = tt.v;
  if (dist) *dist = Len(out - L);
  return out;
}

Vec3 ClosestPolylineWorld(const CurveXform& x, const Vec3& p, float* t, float* dist) {
  return Xform(x.m, ClosestPolyline(x.curve, Xform(InverseAffine(x.m), p), t, dist));
}
Vec3 ClosestSplineWorld(const CurveXform& x, const Vec3& p, float* t, float* dist, int32_t iters) {
  return Xform(x.m, ClosestSpline(x.curve, Xform(InverseAffine(x.m), p), t, dist, iters));
}
Vec3 ClosestToSegmentWorld(const CurveXform& x, const Vec3& a, const Vec3& b, float* t, float* dist,
                           int32_t iters) {
  const Mat4 inv = InverseAffine(x.m);
  return Xform(x.m, ClosestToSegment(x.curve, Xform(inv, a), Xform(inv, b), t, dist, iters));
}
Vec3 PointWorld(const CurveXform& x, float t) { return Xform(x.m, Eval(x.curve, t)); }

}  // namespace msm2::ledge
