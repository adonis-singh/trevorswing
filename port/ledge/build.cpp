// Loader curve init 0x29e7c90: runtime curve 0x3110b20 and curve transform header 0x2cf5bd0 / 0x3116f10.
#include <cstring>

#include "msm2/ledge.h"

namespace msm2::ledge {
namespace {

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
  // 0x2cf5bd0(R, S, S + 0x80, S + 0x90)
  Mat4 m;
  std::memcpy(&m, S, sizeof(Mat4));
  Vec3 scale;
  const uint8_t cls = MatrixClass(m, &scale);
  x.m = m;
  std::memcpy(&x.center, S + 0x80, 16);
  std::memcpy(&x.half, S + 0x90, 12);
  x.m.r[0].w = x.m.r[1].w = x.m.r[2].w = 0.0f;
  x.m.r[3].w = 1.0f;
  x.scale = scale;
  x.f5c = (x.f5c & ~0x1fu) | cls;
  x.f6c = clock;
}

}  // namespace msm2::ledge
