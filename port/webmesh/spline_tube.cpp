// Ports of 0x2b1c760 / 0x2b1f420 and the spline they sample (0x310be30). See msm2/webmesh_tube.h.
#include <algorithm>
#include <cmath>
#include <cstring>

#include "msm2/webmesh_tube.h"

namespace msm2 {
namespace {

using simd::f32x4;
using simd::i32x4;

f32x4 V4(const Vec3& v, float w) { return simd::setr_ps(v.x, v.y, v.z, w); }
f32x4 V4(const Vec4& v) { return simd::setr_ps(v.x, v.y, v.z, v.w); }
f32x4 Bc(float x) { return simd::set1_ps(x); }
float Lane(f32x4 v, int i) {
  float f[4];
  simd::storeu_ps(f, v);
  return f[i];
}

// 0x31111b0's segment record (0x30 bytes): p(t) = p + t*c1 + t^2*c2 + t^3*c3 on t in [0, 1].
struct Seg {
  Vec3 p, c1, c2, c3;
};

// The open spline 0x310be30 builds (outer +0x00..0x37, inner 0x31111b0 at outer+0x10).
struct Spline {
  std::vector<Seg> seg;      // inner +0x00: one record per point, the last one with zero coefficients
  std::vector<float> len;    // inner +0x10 pairs (+0): Simpson length of each segment
  std::vector<float> start;  // inner +0x10 pairs (+4): sum of the lengths before it
  std::vector<float> table;  // outer +0x20: arc length every 1/8 segment (0x310b590)
  int count;                 // outer +0x32 / inner +0x20
  uint8_t mode;              // outer +0x37
};

// 0x310ba40 (n = samples): Simpson's rule on |p'(t)| over [t0, t1], four samples per step.
float SegLength(const Seg& s, float t0, float t1, int n) {
  if (n == 0) return 0.0f;
  const int m = int((uint32_t(n) + 5u) & ~3u) - 2;
  const float h = (t1 - t0) / float(m);
  const f32x4 T = simd::setr_ps(0.0f, h, h + h, h * 3.0f);
  auto speed = [&](f32x4 t) {
    const f32x4 t2 = simd::add_ps(t, t), t3 = simd::mul_ps(simd::mul_ps(t, t), Bc(3.0f));
    const f32x4 dz = simd::fmadd_ps(Bc(s.c3.z), t3, simd::fmadd_ps(t2, Bc(s.c2.z), Bc(s.c1.z)));
    const f32x4 dy = simd::fmadd_ps(Bc(s.c3.y), t3, simd::fmadd_ps(Bc(s.c2.y), t2, Bc(s.c1.y)));
    const f32x4 dx = simd::fmadd_ps(Bc(s.c3.x), t3, simd::fmadd_ps(Bc(s.c2.x), t2, Bc(s.c1.x)));
    f32x4 q = simd::mul_ps(dz, dz);
    q = simd::fmadd_ps(dy, dy, q);
    q = simd::fmadd_ps(dx, dx, q);
    return simd::sqrt_ps(q);
  };
  f32x4 v = speed(simd::add_ps(Bc(t0), T));
  f32x4 acc = simd::mul_ps(v, simd::setr_ps(1.0f, 4.0f, 2.0f, 4.0f));
  for (int k = 4; k <= m; k += 4) {
    v = speed(simd::add_ps(Bc(float(k) * h + t0), T));
    acc = simd::fmadd_ps(v, simd::setr_ps(2.0f, 4.0f, 2.0f, 4.0f), acc);
  }
  acc = simd::fmadd_ps(v, simd::setr_ps(0.0f, 0.0f, -1.0f, -4.0f), acc);
  return (Lane(acc, 0) + Lane(acc, 1) + Lane(acc, 2) + Lane(acc, 3)) * h * 0.33333334f;
}

// 0x3108f30 with all three knot spacings 1: the Catmull-Rom segment through b, c with neighbours a, d.
void CatmullRom(Seg& s, const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d) {
  const float k1 = 1.0f, d0 = -1.0f, k2 = k1 + 1.0f, k7 = k1 - k2;
  const float f15 = (k1 * k1) / ((k1 - d0) * d0), f16 = -(k1 / (k2 * d0)), f17 = 1.0f / ((d0 - k1) * 1.0f),
              f18 = (k1 * k1) / (k2 * 1.0f), f5 = k1 / d0 + 1.0f;
  const float f8 = ((d0 + k1) - k2) - k2, f9 = -f15 - f15, f14 = d0 - k2, f4 = f14 - k2;
  auto c1 = [&](float A, float B, float C) { return (f15 * A - f5 * B) - k7 * C * d0 * f17; };
  auto c2 = [&](float A, float B, float C, float D) { return (f4 * B * f16 + f9 * A + f8 * C * k1 * f17) - f18 * D; };
  auto c3 = [&](float A, float B, float C, float D) {
    return ((f15 * A - f14 * B * f16) - f14 * C * k1 * f17) + f18 * D;
  };
  s.c1 = {c1(a.x, b.x, c.x), c1(a.y, b.y, c.y), c1(a.z, b.z, c.z)};
  s.c2 = {c2(a.x, b.x, c.x, d.x), c2(a.y, b.y, c.y, d.y), c2(a.z, b.z, c.z, d.z)};
  s.c3 = {c3(a.x, b.x, c.x, d.x), c3(a.y, b.y, c.y, d.y), c3(a.z, b.z, c.z, d.z)};
}

// 0x31102b0 (open spline): segment index and local t of the global t.
std::pair<int, float> Locate(const Spline& sp, float t) {
  const float tc = std::fmin(std::fmax(t, 0.0f), 1.0f);
  const float f = tc * float(sp.count - 1), fl = std::floor(f);
  if (t == 1.0f) return {int(fl - 1.0f), 1.0f};
  return {int(fl), f - fl};
}

// 0x310f440: position at global t.
Vec3 Position(const Spline& sp, float t) {
  const auto [i, f] = Locate(sp, std::fmin(std::fmax(t, 0.0f), 1.0f));
  const Seg& s = sp.seg[i];
  return {(f * s.c3.x * f + f * s.c2.x) * f + (f * s.c1.x + s.p.x), (f * s.c3.y * f + f * s.c2.y) * f + (f * s.c1.y + s.p.y),
          (f * s.c3.z * f + f * s.c2.z) * f + (f * s.c1.z + s.p.z)};
}

// 0x310f410: Normalize 0x38a3d0 of the derivative 0x310de00.
Vec3 Direction(const Spline& sp, float t) {
  const auto [i, f] = Locate(sp, std::fmin(std::fmax(t, 0.0f), 1.0f));
  const Seg& s = sp.seg[i];
  const float f3 = f * 3.0f * f, f2 = f + f;
  return Norm({f2 * s.c2.x + s.c1.x + f3 * s.c3.x, f2 * s.c2.y + s.c1.y + f3 * s.c3.y, f2 * s.c2.z + s.c1.z + f3 * s.c3.z});
}

// 0x3109890: arc length between lo and hi, in segment units.
float ArcBetween(const Spline& sp, float lo, float hi, int n) {
  if (lo == hi) return 0.0f;
  const float segs = float(sp.count - 1);
  const auto [i0, f0] = Locate(sp, std::fmin(std::fmax(lo / segs, 0.0f), 1.0f));
  auto [i1, f1] = Locate(sp, std::fmin(std::fmax(hi / segs, 0.0f), 1.0f));
  if (i0 < i1 && f1 < 0.0001f) {
    i1 -= 1;
    f1 = 1.0f;
  }
  if (i1 == i0) return SegLength(sp.seg[i0], f0, f1, n);
  float sum = 0.0f;
  int j = i0 + 1;
  if (j < i1 && i1 - j > 7) {
    const int rem = (i1 - j) % 8;
    float a[8] = {};
    for (; j < i1 - rem; j += 8)
      for (int l = 0; l < 8; ++l) a[l] = a[l] + sp.len[j + l];
    const float s0 = a[4] + a[0], s1 = a[5] + a[1], s2 = a[6] + a[2], s3 = a[7] + a[3];
    sum = (s2 + s0) + (s3 + s1);
  }
  for (; j < i1; ++j) sum = sum + sp.len[j];
  sum = sum + SegLength(sp.seg[i0], f0, 1.0f, n);
  return sum + SegLength(sp.seg[i1], 0.0f, f1, n);
}

// 0x310eab0 (exact = 0): arc length from the start to global t.
float ArcAt(const Spline& sp, float t, int n) {
  if (t < 0.0f || t > 1.0f) t = std::fmin(std::fmax(t, 0.0f), 1.0f);
  const int tc = int(sp.table.size()), segs = sp.count - 1;
  const int per = (tc - 1) / int(float(segs));
  const float x = float(segs) * t, fl = std::floor(x), g = (x - fl) * float(per), gl = std::floor(g);
  const int i = int(fl) * per + int(gl);
  const int next = i + 1 < tc - 1 ? i + 1 : tc - 1;
  if (sp.mode != 2) return ArcBetween(sp, float(i) / float(per), x, n) + sp.table[i];
  float a = sp.table[i];
  if (next < tc) a = (sp.table[next] - a) * (g - gl) + a;
  return a;
}

// 0x310be30 (arc-length samples 16) and 0x310b590 (8 entries per segment, samples 16).
Spline FitSpline(const Vec3* pts, int count, uint8_t mode) {
  Spline sp;
  sp.count = count;
  sp.mode = mode;
  sp.seg.resize(count);
  for (int i = 0; i < count; ++i) sp.seg[i] = {pts[i], {}, {}, {}};
  const int segs = count - 1;
  for (int i = 0; i < segs; ++i) {
    const auto P = [&](int k) { return sp.seg[k < 0 ? 0 : k > count - 1 ? count - 1 : k].p; };
    if (mode == 3)
      CatmullRom(sp.seg[i], P(i - 1), P(i), P(i + 1), P(i + 2));
    else
      sp.seg[i].c1 = {P(i + 1).x - P(i).x, P(i + 1).y - P(i).y, P(i + 1).z - P(i).z};
  }
  sp.len.assign(count, 0.0f);
  sp.start.assign(count, 0.0f);
  float run = 0.0f;
  for (int i = 0; i < segs; ++i) {
    sp.len[i] = SegLength(sp.seg[i], 0.0f, 1.0f, 16);
    sp.start[i] = run;
    run = run + sp.len[i];
  }
  sp.table.assign(segs * 8 + 1, 0.0f);
  float acc = 0.0f;
  if (mode == 2) {
    for (int i = 0; i < segs; ++i) {
      const Vec3 &a = pts[i], &b = pts[(i + 1) % count];
      const float dx = a.x - b.x, dy = a.y - b.y, dz = a.z - b.z;
      const float m = std::fmax(std::fmax(std::fabs(dz), std::fabs(dy)), std::fabs(dx)), k = 1.0f / m;
      const float L = 0.0f < m ? std::sqrt(k * dy * (k * dy) + k * dx * (k * dx) + k * dz * (k * dz)) * m : 0.0f;
      for (int j = 0; j < 8; ++j) sp.table[i * 8 + 1 + j] = acc = acc + L * (1.0f / 8.0f);
    }
  } else {
    for (int idx = 1; idx <= segs * 8; ++idx)
      sp.table[idx] = acc = acc + ArcBetween(sp, float(idx - 1) * (1.0f / 8.0f), float(idx) * (1.0f / 8.0f), 16);
  }
  return sp;
}

// 0x2b5af00 for one value: bits of the 16384-scaled integer part beyond 15.
uint16_t UvBits(float v) {
  const int n = int(std::round(std::fabs(v) * 16384.0f)) >> 15;
  if (n == 0) return 0;
  uint64_t x = uint64_t(int64_t(n)) | 1;
  uint16_t b = 0;
  while (x) x >>= 1, ++b;
  return b;
}

// 0x3079ae0: vcvtps2ph, round to nearest even.
uint16_t ToHalf(float f) {
  uint32_t x;
  std::memcpy(&x, &f, 4);
  const uint32_t sign = x >> 16 & 0x8000u, ax = x & 0x7fffffffu;
  if (ax > 0x7f800000u) return uint16_t(sign | 0x7e00u | (ax >> 13 & 0x3ffu));
  if (ax >= 0x477ff000u) return uint16_t(sign | 0x7c00u);
  if (ax < 0x38800000u) {
    float a;
    std::memcpy(&a, &ax, 4);
    return uint16_t(sign | uint32_t(std::nearbyint(a * 0x1p24f)));
  }
  const uint32_t h = ax - 0x38000000u;
  return uint16_t(sign | (h + 0x0fffu + (h >> 13 & 1u)) >> 13);
}

// 0x2b5b350: packs position (scaled, rounded), normal and tangent into 16 bytes (words 6, 7 left to the caller).
i32x4 PackVertex(f32x4 p, f32x4 n, f32x4 t, f32x4 scale) {
  const i32x4 sign = simd::castps_si128(Bc(-0.0f));
  const i32x4 lane1 = simd::set_epi32(0, 0, 0x03ff0000, 0);
  const f32x4 zz = simd::shuffle_ps<0xaa>(n, t);
  const i32x4 q = simd::cvtps_epi32(simd::mul_ps(p, scale));
  const i32x4 pk = simd::packs_epi32(q, q);
  const i32x4 x8 = simd::blend_epi16<0xc0>(pk, simd::castps_si128(n));
  const i32x4 pos = simd::andnot_si128(simd::castps_si128(zz), sign);
  const i32x4 x9 = simd::or_si128(simd::srli_epi32<1>(pos), simd::castps_si128(simd::shuffle_ps<0>(simd::castsi128_ps(pos), simd::castsi128_ps(pos))));
  const f32x4 az = simd::castsi128_ps(simd::andnot_si128(sign, simd::castps_si128(zz)));
  const f32x4 den = simd::add_ps(simd::mul_ps(az, Bc(4.0f)), Bc(4.0f));
  const f32x4 xy = simd::shuffle_ps<0x44>(n, t);
  f32x4 e = simd::add_ps(simd::mul_ps(simd::rsqrt_ps(den), xy), Bc(0.5f));
  e = simd::min_ps(simd::max_ps(e, simd::setzero_ps()), Bc(1.0f));
  const i32x4 c = simd::cvtps_epi32(simd::mul_ps(e, Bc(1023.0f)));
  const f32x4 cf = simd::castsi128_ps(c);
  const i32x4 w = simd::castps_si128(simd::shuffle_ps<0xff>(cf, cf));
  const i32x4 wn = simd::sub_epi32(simd::setzero_si128(), w);
  const i32x4 ws = simd::castps_si128(simd::blendv_ps(simd::castsi128_ps(w), simd::castsi128_ps(wn), simd::castsi128_ps(x8)));
  const i32x4 x6 = simd::and_si128(lane1, simd::slli_epi32<16>(ws));
  const i32x4 y10 = simd::slli_epi32<10>(simd::castps_si128(simd::shuffle_ps<0x55>(cf, cf)));
  const i32x4 x0 = simd::castps_si128(simd::shuffle_ps<0>(cf, cf));
  const i32x4 code = simd::or_si128(simd::slli_epi32<20>(c), simd::or_si128(y10, x0));
  const i32x4 lo = simd::or_si128(x6, simd::andnot_si128(lane1, x8));
  return simd::blend_epi16<0x30>(lo, simd::or_si128(x9, code));
}

// 0x2b1fdd0: box of the points padded by max(radius, 0.75); scale = |extent| / 32767.
void Bounds(const Vec3* pts, uint32_t count, float radius, Vec3& center, Vec3& extent, float& scale) {
  Vec3 lo{3.4028235e+38f, 3.4028235e+38f, 3.4028235e+38f}, hi{-3.4028235e+38f, -3.4028235e+38f, -3.4028235e+38f};
  for (uint32_t i = 0; i < count; ++i) {
    lo = {std::fmin(lo.x, pts[i].x), std::fmin(lo.y, pts[i].y), std::fmin(lo.z, pts[i].z)};
    hi = {std::fmax(hi.x, pts[i].x), std::fmax(hi.y, pts[i].y), std::fmax(hi.z, pts[i].z)};
  }
  const float pad = std::fmax(radius, 0.75f);
  const float hx = hi.x + pad, hy = hi.y + pad, hz = hi.z + pad;
  center = {((lo.x - pad) + hx) * 0.5f, ((lo.y - pad) + hy) * 0.5f, ((lo.z - pad) + hz) * 0.5f};
  extent = {hx - center.x, hy - center.y, hz - center.z};
  const float m = std::fmax(std::fmax(std::fabs(extent.z), std::fabs(extent.y)), std::fabs(extent.x)), k = 1.0f / m;
  const float ey = k * extent.y, ex = k * extent.x, ez = k * extent.z;
  const float L = std::sqrt(ey * ey + ex * ex + ez * ez);
  scale = (0.0f < m ? L * m : 0.0f) * 3.051851e-05f;
}

}  // namespace

SplineTube BuildSplineTube(const SplineTubeDesc& d) {
  SplineTube o{};
  Bounds(d.points, d.count, d.radius, o.center, o.extent, o.scale);
  const Spline sp = FitSpline(d.points, int(d.count), d.mode);

  // 0x2b1f340: 24 rings per metre up to 10 m, 8 from 16 m; fewer while the vertex count exceeds 0xffff.
  const float total = sp.start[d.count - 2] + sp.len[d.count - 2];
  const float f = std::fmin(std::fmax((total - 10.0f) / 6.0f, 0.0f), 1.0f);
  float dens = f * (8.0f - 24.0f) + 24.0f, segsF;
  uint32_t nv;
  do {
    segsF = std::floor(dens * total);
    dens = dens * 0.9f;
    nv = (d.sides + 1) * uint32_t(int(segsF) + 1);
  } while (nv > 0xffff);
  if (int(segsF) + 1 <= 1) return o;
  const int segs = int(segsF), W = int(d.sides);
  o.rings = uint32_t(segs + 1);
  o.sides = d.sides;

  const uint16_t h[4] = {ToHalf(d.scale[0]), ToHalf(d.scale[1]), ToHalf(d.scale[2]), ToHalf(d.scale[3])};
  o.color.resize(size_t(nv) * 4);
  for (uint32_t i = 0; i < nv; ++i) std::memcpy(&o.color[i * 4], h, 8);

  // 0x2b1f420.
  const float arcTotal = sp.table.back(), invTotal = 1.0f / arcTotal;
  const float a = d.tile > 0.0f ? (d.tile < 2.0f ? arcTotal / d.tile : d.tile) : 1.0f;
  const float b = d.tile2 > 0.0f ? (d.tile2 < 2.0f ? arcTotal / d.tile2 : d.tile2) : 1.0f;
  const uint16_t ub[2] = {UvBits(a), UvBits(b)};
  o.uvScale[0] = float(1 << ub[0]) * 6.1035156e-05f;
  o.uvScale[1] = float(1 << ub[1]) * 6.1035156e-05f;
  const float su = 1.0f / o.uvScale[0], sv = 1.0f / o.uvScale[1];

  std::vector<Vec3> circle(W + 1);
  std::vector<int16_t> around0(W + 1), around1(W + 1);
  const float inv = 1.0f / float(W), step = inv * 6.2831855f;
  for (int i = 0; i < W; ++i) {
    circle[i] = AxisAngleToMat({0.0f, 0.0f, 1.0f}, float(i) * step).r[1];
    const float fr = float(i) * inv;
    around0[i] = int16_t(int(std::round(fr * su)));
    around1[i] = int16_t(int(std::round(fr * sv)));
  }
  around0[W] = int16_t(int(std::round(su)));
  around1[W] = int16_t(int(std::round(sv)));
  circle[W] = circle[0];

  const Vec3 up = d.tile2 > 0.0f ? Vec3{0.0f, 1.0f, 0.0f} : Vec3{1.0f, 1.0f, 1.0f};
  const f32x4 scale4 = simd::setr_ps(1.0f / o.scale, 1.0f / o.scale, 1.0f / o.scale, 1.0f), rad = Bc(d.radius);
  const float dt = 1.0f / segsF;
  o.verts.resize(size_t(nv) * 16);
  o.uv1.resize(size_t(nv) * 2);
  uint8_t* vo = o.verts.data();
  int16_t* uo = o.uv1.data();
  float t = 0.0f;
  for (int r = 0; r <= segs; ++r) {
    const Vec3 dir = Direction(sp, t), p = Position(sp, t);
    const Mat4 B = BasisFromDirPos({p.x - o.center.x, p.y - o.center.y, p.z - o.center.z}, dir, up);
    const f32x4 tan4 = V4(dir, 1.0f);
    int u1 = int(std::round(t * sv));
    float x = t;
    if (d.tile > 0.0f) x = ArcAt(sp, t, 0x40) / d.tile;
    int u0 = int(std::round(x * su));
    if (d.tile2 > 0.0f) {
      const float s = std::fmin(ArcAt(sp, t, 0x40) * invTotal, 1.0f);
      u0 = int(std::round(s * d.tile * su));
      u1 = int(std::round(s * d.tile2 * sv));
    }
    const f32x4 r0 = V4(B.r[0]), r1 = V4(B.r[1]), r2 = V4(B.r[2]), r3 = V4(B.r[3]);
    for (int i = 0; i <= W; ++i) {
      uo[0] = int16_t(u1);
      uo[1] = around1[i];
      uo += 2;
      const f32x4 n = simd::add_ps(simd::add_ps(simd::mul_ps(r1, Bc(circle[i].y)), simd::mul_ps(r0, Bc(circle[i].x))),
                                   simd::mul_ps(r2, Bc(circle[i].z)));
      const f32x4 pv = simd::add_ps(simd::mul_ps(n, rad), r3);
      const i32x4 uv = simd::set_epi32(int(uint16_t(u0)) | int(uint16_t(around0[i])) << 16, 0, 0x4000 << 16, 0);
      const i32x4 v = simd::or_si128(simd::blend_epi16<0xc0>(PackVertex(pv, n, tan4, scale4), simd::setzero_si128()), uv);
      std::memcpy(vo, &v, 16);
      vo += 16;
    }
    t = std::fmin(t + dt, 1.0f);
  }

  o.idx.reserve(size_t(segs) * W * 6);
  for (int r = 0; r < segs; ++r) {
    const uint16_t base = uint16_t(r * (W + 1));
    for (int q = 0; q < W; ++q) {
      const uint16_t tri[6] = {uint16_t(q), uint16_t(q + 1), uint16_t(W + 1 + q),
                               uint16_t(q + 1), uint16_t(W + 2 + q), uint16_t(W + 1 + q)};
      for (uint16_t k : tri) o.idx.push_back(uint16_t(base + k));
    }
  }
  return o;
}

SplineTube BuildRopeTube(const Vec3* points, uint32_t count, float innerRadius, float tileDistance, bool linear) {
  count = std::min(count, 128u);
  auto finite = [](const Vec3& p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); };
  if (count < 2 || !finite(points[0]) || !finite(points[count - 1])) return {};
  return BuildSplineTube({points, count, innerRadius, {1, 1, 1, 1}, tileDistance, -1.0f, 6, uint8_t(linear ? 2 : 3)});
}

}  // namespace msm2
