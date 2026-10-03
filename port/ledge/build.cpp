// Curve init: the loader's 0x29e7c90 (runtime curve 0x3110b20) and Curve::SetFromPoints 0x29e8140, both
// ending in the curve transform header 0x2cf5bd0 / 0x3116f10.
#include <cstring>

#include "msm2/ledge.h"

namespace msm2::ledge {
namespace {

// One lane of vfmadd231ps: a * b + c, rounded once.
sf Fma(sf a, sf b, sf c) { return sf(__builtin_fmaf(a.v, b.v, c.v)); }

// 0x3109290 then 0x3108f30: the centripetal Catmull-Rom cubic of segment B-C (k = a, b, c, d; a = B), knot
// intervals the square roots of the chord lengths A-B, B-C, C-D.
void CatmullRom(Vec3* k, const Vec3& A, const Vec3& B, const Vec3& C, const Vec3& D) {
  const sf d0 = sqrt_ss(fmax_sse(sf(Len(A - B)), sf(0.0f)));
  const sf d1 = sqrt_ss(fmax_sse(sf(Len(B - C)), sf(0.0f)));
  const sf d2 = sqrt_ss(fmax_sse(sf(Len(C - D)), sf(0.0f)));
  k[0] = B;
  // ucomiss / jne: d1 zero or NaN gives a constant segment.
  if (!(d1 < sf(0.0f) || d1 > sf(0.0f))) {
    k[1] = k[2] = k[3] = {0.0f, 0.0f, 0.0f};
    return;
  }
  const sf t0 = d0 == sf(0.0f) ? d1 : d0, t2 = d2 == sf(0.0f) ? d1 : d2;
  const sf s9 = d1 + t2, s10 = -t0;
  const sf s7 = d1 - s9;
  const sf s4 = d1 * d1;
  const sf s12 = s4 / ((d1 - s10) * s10);
  const sf s13 = -(d1 / (s9 * s10));
  const sf s14 = sf(1.0f) / ((s10 - d1) * t2);
  const sf s15 = s4 / (s9 * t2);
  const sf s6 = d1 / s10 + sf(1.0f);
  const sf c8 = ((s10 + d1) - s9) - s9, c7 = -s12 - s12;
  const sf r10 = s10 - s9;
  const sf c6 = r10 - s9;
  auto axis = [&](float a, float b, float c, float d, float* ob, float* oc, float* od) {
    *ob = float((s12 * a - s6 * b) - ((s7 * c) * s10) * s14);
    *oc = float((((c6 * b) * s13 + c7 * a) + ((c8 * c) * d1) * s14) - s15 * d);
    *od = float(((s12 * a - (r10 * b) * s13) - ((r10 * c) * d1) * s14) + s15 * d);
  };
  axis(A.x, B.x, C.x, D.x, &k[1].x, &k[2].x, &k[3].x);
  axis(A.y, B.y, C.y, D.y, &k[1].y, &k[2].y, &k[3].y);
  axis(A.z, B.z, C.z, D.z, &k[1].z, &k[2].z, &k[3].z);
}

// 0x310ba40 (0x310c5e0 is the same on [0, 1]): length of segment k over [u0, u1] by Simpson's rule on
// |p'(u)|, 258 intervals (from the step count 0x100: ((0x100 + 5) & ~3) - 2) evaluated four lanes at a time
// with weights 1 4 2 4 ... 2 4 1, the lanes summed at the end.
sf SegmentLength(const Vec3* k, sf u0, sf u1) {
  constexpr int kIntervals = 258;
  const sf h = (u1 - u0) / sf(float(kIntervals));
  const sf off[4] = {0.0f, h, h + h, h * sf(3.0f)};
  const Vec3 &b = k[1], &c = k[2], &d = k[3];
  auto speed = [&](sf u) {
    const sf u2 = u + u, u3 = (u * u) * sf(3.0f);
    const sf x = Fma(d.x, u3, Fma(c.x, u2, b.x));
    const sf y = Fma(d.y, u3, Fma(c.y, u2, b.y));
    const sf z = Fma(d.z, u3, Fma(c.z, u2, b.z));
    return sqrt_ss(Fma(x, x, Fma(y, y, z * z)));
  };
  static const float kFirst[4] = {1.0f, 4.0f, 2.0f, 4.0f}, kMid[4] = {2.0f, 4.0f, 2.0f, 4.0f},
                     kEnd[4] = {0.0f, 0.0f, -1.0f, -4.0f};
  sf acc[4], last[4];
  for (int j = 0; j < 4; ++j) {
    last[j] = speed(u0 + off[j]);
    acc[j] = last[j] * sf(kFirst[j]);
  }
  for (int i = 4; i <= kIntervals; i += 4) {
    const sf base = sf(float(i)) * h + u0;
    for (int j = 0; j < 4; ++j) {
      last[j] = speed(base + off[j]);
      acc[j] = Fma(last[j], sf(kMid[j]), acc[j]);
    }
  }
  for (int j = 0; j < 4; ++j) acc[j] = Fma(last[j], sf(kEnd[j]), acc[j]);
  return ((((acc[0] + acc[1]) + acc[2]) + acc[3]) * h) * sf(FloatFromBits(0x3eaaaaab));
}

// 0x310b840 on the sampler's spans of 1/8 segment: a span ending on a segment boundary ends at u = 1 of the
// previous segment, so both ends lie on one segment (the original sums the whole segments between the ends
// otherwise).
sf ArcLength(const Spline& s, sf a, sf b) {
  const SegU p = SplineSegment(s, a.v);
  SegU q = SplineSegment(s, b.v);
  if (q.seg > p.seg && !(sf(q.u) >= sf(FloatFromBits(0x38d1b717)))) {
    q.seg--;
    q.u = 1.0f;
  }
  if (q.seg != p.seg) __builtin_trap();
  return SegmentLength(s.coef + 4 * p.seg, p.u, q.u);
}

template <class T>
T rd(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof(T));
  return v;
}
// Baked arrays: u16 offset from S, 0xffff = none.
const uint8_t* arr(const uint8_t* S, size_t off) {
  const uint16_t o = rd<uint16_t>(S, off);
  return o == 0xffff ? nullptr : S + o;
}

}  // namespace

uint32_t SetHeader(CurveXform& x, const Mat4& m, const Vec3& center, float radius, const Vec3& half, float clock) {
  Vec3 scale;
  const uint8_t cls = MatrixClass(m, &scale);
  return SetHeaderClassified(x,m,center,radius,half,cls,scale,clock);
}

uint32_t SetHeaderClassified(CurveXform& x,const Mat4& m,const Vec3& center,float radius,const Vec3& half,
                            uint8_t cls,const Vec3& scale,float clock) {
  x.m = m;
  x.m.r[0].w = x.m.r[1].w = x.m.r[2].w = 0.0f;
  x.m.r[3].w = 1.0f;
  x.center = center;
  x.radius = radius;
  x.half = half;
  x.scale = scale;
  x.f5c = (x.f5c & ~0x1fu) | cls;
  x.f6c = clock;
  return x.f64;
}

uint8_t MatrixClass(const Mat4& M, Vec3* scale) {
  const float* m = &M.r[0].x;
  const sf m0 = m[0], m1 = m[1], m2 = m[2], m3 = m[3], m4 = m[4], m5 = m[5], m6 = m[6], m7 = m[7], m8 = m[8],
           m9 = m[9], m10 = m[10], m11 = m[11];
  const sf det = (((((m5 * m0) * m10 + (m6 * m1) * m8) + (m4 * m2) * m9) - (m6 * m0) * m9) - (m4 * m1) * m10) -
                 (m5 * m2) * m8;
  const uint8_t neg = det >= sf(0.0f) ? 0 : 4;
  const sf L0 = (m3 * m3 + m2 * m2) + (m1 * m1 + m0 * m0);
  const sf L1 = (m7 * m7 + m6 * m6) + (m5 * m5 + m4 * m4);
  const sf L2 = (m11 * m11 + m10 * m10) + (m9 * m9 + m8 * m8);
  const sf mx = fmax_sse(fmax_sse(L1, L0), L2), mn = fmin_sse(fmin_sse(L1, L0), L2);
  uint8_t cls = mn * sf(0.01f) > fabs_bits(mx - mn) ? uint8_t(neg | 0x10) : neg;
  const sf mid = (((L1 + L0) + L2) - mn) - mx;
  cls |= !(L0 < mid || L0 > mid) ? 0 : !(L1 < mid || L1 > mid) ? 1 : 2;
  if (scale)
    *scale = {float(sqrt_ss(fmax_sse(L0, sf(0.0f)))), float(sqrt_ss(fmax_sse(L1, sf(0.0f)))),
              float(sqrt_ss(fmax_sse(L2, sf(0.0f))))};
  return cls;
}

void InitFromBaked(CurveObject& o, const uint8_t* S, float clock) {
  CurveXform& x = o.x;
  Curve& c = x.curve;
  const int n = rd<uint16_t>(S, 0x9c);
  if (n > 1) {
    const uint8_t* pts = S + rd<uint16_t>(S, 0x9e);
    const uint8_t* up = arr(S, 0xa0);
    const uint8_t* coef = rd<uint16_t>(S, 0xaa) ? S + rd<uint16_t>(S, 0xa2) : nullptr;
    const uint8_t* lens = rd<uint16_t>(S, 0xac) ? S + rd<uint16_t>(S, 0xa4) : nullptr;
    const uint8_t* smp = S + rd<uint16_t>(S, 0xa6);
    const int nsmp = rd<uint16_t>(S, 0xa8);
    const uint8_t loop = S[0xae];
    const int8_t ctype = int8_t(S[0xaf]);
    // The loader's arrays come from the baked counts; the original builds coefficients (0x310bf90) and
    // segment lengths (0x310c5e0) when they are missing, which no baked LedgePath needs.
    if (!coef || !lens) __builtin_trap();

    o.pts.resize(n);
    std::memcpy(o.pts.data(), pts, n * sizeof(Vec3));
    c.pts = o.pts.data();
    if (up) {
      o.up.resize(n);
      std::memcpy(o.up.data(), up, n * sizeof(Vec3));
    }
    c.up = up ? o.up.data() : nullptr;
    c.k0 = 0;
    c.npts = uint16_t(n);
    c.ctype = ctype;
    c.flags = loop;
    bool straight = false;
    if (n == 2 && !(loop & 1)) {
      straight = true;
      if (c.up && ctype == 1) {
        const Vec3 d = Norm(o.pts[1] - o.pts[0]);
        auto across = [&](const Vec3& u) {
          return fabs_bits((sf(d.y) * u.y + sf(d.x) * u.x) + sf(d.z) * u.z) > sf(0.01f);
        };
        straight = !across(o.up[0]) && !across(o.up[1]);
      }
    }
    c.flags = straight ? uint8_t(c.flags | 0x80) : uint8_t(c.flags & 0x7f);
    if (straight) {
      c.f28 = 0;
      c.length = Len(o.pts[1] - o.pts[0]);
      o.samples = {0.0f, c.length};
      c.samples = o.samples.data();
      c.nsamples = 2;
    } else {
      Spline& s = o.spline;
      s.n = uint16_t(n);
      s.loop = loop;
      s.k0 = 0;
      o.coef.resize(4 * n);
      std::memcpy(o.coef.data(), coef, n * 4 * sizeof(Vec3));
      s.coef = o.coef.data();
      const int nseg = (loop & 1) ? n : n - 1;
      o.seg.resize(2 * nseg);
      sf cum = 0.0f;
      for (int i = 0; i < nseg; ++i) {
        const float len = rd<float>(lens, 4 * i);
        o.seg[2 * i] = len;
        o.seg[2 * i + 1] = cum.v;
        cum = cum + len;
      }
      s.seg = o.seg.data();
      if (up) {
        o.splineUp = o.up;
        s.up = o.splineUp.data();
      }
      c.spline = &s;
      o.samples.resize(nsmp);
      std::memcpy(o.samples.data(), smp, nsmp * sizeof(float));
      c.samples = o.samples.data();
      c.nsamples = uint16_t(nsmp);
    }
  }
  SetHeader(x, rd<Mat4>(S, 0), rd<Vec3>(S, 0x80), rd<float>(S, 0x8c), rd<Vec3>(S, 0x90), clock);
}

void InitFromPoints(CurveObject& o, const Vec3* pts, int n, float clock) {
  if (n < 3) __builtin_trap();
  Vec3 lo = pts[0], hi = pts[0];
  for (int i = 1; i < n; ++i) {
    lo = {fmin_sse(pts[i].x, lo.x), fmin_sse(pts[i].y, lo.y), fmin_sse(pts[i].z, lo.z)};
    hi = {fmax_sse(pts[i].x, hi.x), fmax_sse(pts[i].y, hi.y), fmax_sse(pts[i].z, hi.z)};
  }
  const sf half = 0.5f;
  const Vec3 center{float((sf(hi.x) + lo.x) * half), float((sf(hi.y) + lo.y) * half),
                    float((sf(hi.z) + lo.z) * half)};
  const Vec3 ext = hi - center;
  static const Mat4 kIdentity = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  SetHeader(o.x, kIdentity, center, Len(ext), ext, clock);

  Curve& c = o.x.curve;
  o.pts.assign(pts, pts + n);
  o.up.clear();
  c.pts = o.pts.data();
  c.up = nullptr;
  c.npts = c.f34 = uint16_t(n);
  c.flags = 0;
  c.ctype = 0;
  c.k0 = 0;

  Spline& s = o.spline;
  s = Spline{};
  s.n = s.f22 = uint16_t(n);
  o.coef.assign(4 * n, Vec3{0.0f, 0.0f, 0.0f});
  for (int i = 0; i < n; ++i) o.coef[4 * i] = pts[i];
  for (int i = 0; i + 1 < n; ++i) {
    auto at = [&](int j) -> const Vec3& { return pts[j < 0 ? 0 : j < n ? j : n - 1]; };
    CatmullRom(&o.coef[4 * i], at(i - 1), pts[i], at(i + 1), at(i + 2));
  }
  s.coef = o.coef.data();
  o.seg.assign(2 * n, 0.0f);
  sf cum = 0.0f;
  for (int i = 0; i + 1 < n; ++i) {
    const sf len = SegmentLength(&o.coef[4 * i], 0.0f, 1.0f);
    o.seg[2 * i] = len.v;
    o.seg[2 * i + 1] = cum.v;
    cum = cum + len;
  }
  s.seg = o.seg.data();
  o.splineUp.clear();
  c.spline = &s;

  // 0x310b590: 8 samples per segment, each the arc length of 1/8 of a segment (0x3109890 maps segment units
  // to the spline parameter), accumulated.
  const int nseg = n - 1;
  const int nsmp = nseg * 8 + 1;
  o.samples.assign(nsmp, 0.0f);
  const sf step = sf(1.0f) / sf(8.0f), segs = sf(float(nseg));
  sf acc = 0.0f;
  for (int i = 1; i < nsmp; ++i) {
    const sf a = Sat((sf(float(i - 1)) * step) / segs), b = Sat((sf(float(i)) * step) / segs);
    acc = acc + ArcLength(s, a, b);
    o.samples[i] = acc.v;
  }
  c.samples = o.samples.data();
  c.nsamples = uint16_t(nsmp);
}

}  // namespace msm2::ledge
