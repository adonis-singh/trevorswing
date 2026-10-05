// hknpCylinderShape's vertices (0x4a6d320) and hkMath sin / cos (0x4784e90 / 0x4784c20), instruction for
// instruction in SSE lanes (tse/simd.h).
#include "msm2/cylinder.h"

#include <bit>
#include <cstdint>

#include "tse/simd.h"

namespace msm2::coll {

namespace {

using simd::f32x4;
using simd::i32x4;

f32x4 F(float x) { return simd::set1_ps(x); }
f32x4 FB(uint32_t u) { return simd::set1_ps(std::bit_cast<float>(u)); }  // .rdata 0x8ac5630..0x8ac5700
i32x4 I(int x) { return simd::set1_epi32(x); }

// The shared reduction and polynomials of 0x4784e90 / 0x4784c20: |x| reduced by j * pi / 4 (j even), the sine
// polynomial where `useSin`, else the cosine one, min 1, then the sign bits xored in.
f32x4 Poly(f32x4 ax, f32x4 jf, i32x4 useSin, f32x4 sign) {
  f32x4 y = simd::mul_ps(jf, FB(0xbf490000));
  y = simd::add_ps(y, ax);
  y = simd::add_ps(y, simd::mul_ps(jf, FB(0xb97da000)));
  y = simd::add_ps(y, simd::mul_ps(jf, FB(0xb3222169)));
  const f32x4 z = simd::mul_ps(y, y);
  f32x4 c = simd::mul_ps(FB(0x37ccf5ce), z);
  const f32x4 h = simd::mul_ps(z, F(0.5f));
  c = simd::add_ps(c, FB(0xbab6061a));
  c = simd::mul_ps(c, z);
  c = simd::add_ps(c, FB(0x3d2aaaa5));
  c = simd::mul_ps(c, z);
  c = simd::mul_ps(c, z);
  c = simd::sub_ps(c, h);
  c = simd::add_ps(c, F(1.0f));
  const f32x4 m = simd::castsi128_ps(useSin);
  const f32x4 r0 = simd::andnot_ps(m, c);
  f32x4 s = simd::mul_ps(FB(0xb94ca1f9), z);
  s = simd::add_ps(s, FB(0x3c08839e));
  s = simd::mul_ps(s, z);
  s = simd::add_ps(s, FB(0xbe2aaaa3));
  s = simd::mul_ps(s, z);
  s = simd::mul_ps(s, y);
  s = simd::add_ps(s, y);
  s = simd::and_ps(s, m);
  return simd::xor_ps(simd::min_ps(simd::or_ps(r0, s), F(1.0f)), sign);
}

f32x4 AbsPs(f32x4 x) { return simd::andnot_ps(F(-0.0f), x); }

// j = (int(|x| * 4 / pi) + 1) & ~1.
i32x4 Octant(f32x4 ax) {
  i32x4 j = simd::cvttps_epi32(simd::mul_ps(ax, FB(0x3fa2f983)));
  j = simd::add_epi32(j, I(1));
  return simd::andnot_si128(I(1), j);
}

// The perpendicular of 0x4a6d320: p = (-y, x) when x^2 + y^2 > x^2 + z^2 (integer compare), else (-z, 0, x),
// scaled by 1 / |(x, y)| or 1 / |(x, z)| from rsqrtps and one Newton step.
f32x4 Rsqrt(f32x4 s) {
  const f32x4 r = simd::rsqrt_ps(s);
  const f32x4 sr = simd::mul_ps(simd::mul_ps(s, r), r);
  const f32x4 v = simd::mul_ps(simd::sub_ps(F(3.0f), sr), simd::mul_ps(r, F(0.5f)));
  return simd::andnot_ps(simd::cmple_ps(s, simd::setzero_ps()), v);
}

Vec3 Store3(f32x4 v) {
  alignas(16) float f[4];
  simd::storeu_ps(f, v);
  return {f[0], f[1], f[2]};
}
float L0(f32x4 v) { return simd::cvtss_f32(v); }

}  // namespace

float HkSin(float x) {
  const f32x4 v = simd::set_ss(x);
  const f32x4 ax = AbsPs(v);
  const f32x4 sx = simd::and_ps(v, F(-0.0f));
  const i32x4 j = Octant(ax);
  const i32x4 sign = simd::slli_epi32<29>(simd::and_si128(I(4), j));
  const i32x4 useSin = simd::cmpeq_epi32(simd::and_si128(j, I(2)), simd::setzero_si128());
  return L0(Poly(ax, simd::cvtepi32_ps(j), useSin, simd::xor_ps(sx, simd::castsi128_ps(sign))));
}

float HkCos(float x) {
  const f32x4 ax = AbsPs(simd::set_ss(x));
  const i32x4 j = Octant(ax);
  const i32x4 j2 = simd::sub_epi32(j, I(2));
  const i32x4 sign = simd::slli_epi32<29>(simd::andnot_si128(j2, I(4)));
  const i32x4 useSin = simd::cmpeq_epi32(simd::and_si128(j2, I(2)), simd::setzero_si128());
  return L0(Poly(ax, simd::cvtepi32_ps(j), useSin, simd::castsi128_ps(sign)));
}

Cylinder BuildCylinder(const Vec3& a, const Vec3& b, float radius, int n, float convexRadius) {
  n = n < 2 ? 2 : n > 0x40 ? 0x40 : n;  // 0x4a6def0
  const f32x4 A = simd::setr_ps(a.x, a.y, a.z, 0.0f), B = simd::setr_ps(b.x, b.y, b.z, 0.0f);
  const f32x4 d = simd::sub_ps(B, A);
  const f32x4 d2 = simd::mul_ps(d, d);
  const f32x4 center = simd::add_ps(A, simd::mul_ps(d, F(0.5f)));
  const f32x4 len2 = simd::add_ps(simd::shuffle_ps<0xaa>(d2, d2),
                                  simd::add_ps(simd::shuffle_ps<0x55>(d2, d2), simd::shuffle_ps<0x00>(d2, d2)));
  const f32x4 inv = Rsqrt(len2);
  const f32x4 axis = simd::mul_ps(d, inv);
  const float half = L0(simd::mul_ss(simd::mul_ps(len2, inv), F(0.5f)));
  // Perpendicular and bitangent.
  const f32x4 a2 = simd::mul_ps(axis, axis);
  const f32x4 sums = simd::add_ps(simd::shuffle_ps<0x00>(a2, a2), a2);  // x2+x2, x2+y2, x2+z2, x2+w2
  const f32x4 invs = Rsqrt(sums);
  const i32x4 m = simd::cmpgt_epi32(simd::castps_si128(simd::shuffle_ps<0x55>(sums, sums)),
                                    simd::castps_si128(simd::shuffle_ps<0xaa>(sums, sums)));
  const f32x4 mf = simd::castsi128_ps(m);
  const f32x4 a3 = simd::castsi128_ps(simd::srli_si128<4>(simd::slli_si128<4>(simd::castps_si128(axis))));
  f32x4 p = simd::or_ps(simd::and_ps(simd::shuffle_ps<0xf1>(a3, a3), mf),
                        simd::andnot_ps(mf, simd::shuffle_ps<0xce>(a3, a3)));
  p = simd::xor_ps(p, simd::setr_ps(-0.0f, 0.0f, 0.0f, 0.0f));
  const f32x4 k = simd::or_ps(simd::and_ps(mf, simd::shuffle_ps<0x55>(invs, invs)),
                              simd::andnot_ps(mf, simd::shuffle_ps<0xaa>(invs, invs)));
  const f32x4 perp = simd::mul_ps(k, p);
  f32x4 c = simd::sub_ps(simd::mul_ps(axis, simd::shuffle_ps<0xc9>(p, p)),
                         simd::mul_ps(p, simd::shuffle_ps<0xc9>(axis, axis)));
  const f32x4 bitan = simd::mul_ps(simd::shuffle_ps<0xc9>(c, c), k);
  // Convex radius: min(min(convex radius, half), radius), minss order.
  auto minss = [](float x, float y) { return L0(simd::min_ss(simd::set_ss(x), simd::set_ss(y))); };
  const float cr = minss(minss(convexRadius, half), radius);
  const float h = half - cr, r = radius - cr;
  Cylinder out;
  out.convexRadius = cr;
  out.vertices.resize(2 * n);
  // 0x4781410: x * axis + y * perp + z * bitan + center, as ((y * c1 + x * c0) + z * c2) + c3.
  auto put = [&](float x, float y, float z) {
    f32x4 v = simd::add_ps(simd::mul_ps(F(y), perp), simd::mul_ps(F(x), axis));
    v = simd::add_ps(v, simd::mul_ps(F(z), bitan));
    return Store3(simd::add_ps(v, center));
  };
  const float twoPi = std::bit_cast<float>(0x40c90fdbu), fn = float(n);
  for (int i = 0; i < n; ++i) {
    const float ang = L0(simd::div_ss(simd::mul_ss(simd::set_ss(float(i)), simd::set_ss(twoPi)),
                                                     simd::set_ss(fn)));
    const float s = HkSin(ang), co = HkCos(ang);
    const float y = L0(simd::mul_ss(simd::set_ss(co), simd::set_ss(r)));
    const float z = L0(simd::mul_ss(simd::set_ss(s), simd::set_ss(r)));
    const float nh = L0(simd::xor_ps(simd::set_ss(h), simd::set_ss(-0.0f)));
    out.vertices[i] = put(nh, y, z);
    out.vertices[n + i] = put(L0(simd::mul_ss(simd::set_ss(nh), simd::set_ss(-1.0f))), y, z);
  }
  return out;
}

}  // namespace msm2::coll
