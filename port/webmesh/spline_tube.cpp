// Ports of 0x2b1c760 / 0x2b1f420 and the spline they sample (0x310be30). See msm2/webmesh_tube.h.
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>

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

}  // namespace

// 0x3079ae0: vcvtps2ph, round to nearest even.
uint16_t ToHalf(float f) {
  uint32_t x;
  std::memcpy(&x, &f, 4);
  const uint32_t sign = x >> 16 & 0x8000u, ax = x & 0x7fffffffu;
  if (ax > 0x7f800000u) return uint16_t(sign | 0x7e00u | (ax >> 13 & 0x3ffu));
  if (ax >= 0x477ff000u) return uint16_t(sign | 0x7c00u);
  if (ax < 0x38800000u) {
    if (ax <= 0x33000000u) return uint16_t(sign); //half-min/2 ties to even zero
    const uint32_t shift = 126u - (ax >> 23), mantissa = (ax & 0x7fffffu) | 0x800000u;
    const uint32_t rounded = mantissa >> shift, remainder = mantissa & ((1u << shift) - 1u);
    const uint32_t halfway = 1u << (shift - 1u);
    return uint16_t(sign | (rounded + uint32_t(remainder > halfway || (remainder == halfway && (rounded & 1u)))));
  }
  const uint32_t h = ax - 0x38000000u;
  return uint16_t(sign | (h + 0x0fffu + (h >> 13 & 1u)) >> 13);
}

namespace {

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

uint32_t Crc32Word(uint32_t x, uint32_t c);
uint32_t CacheKey(const SplineTubeDesc& d, const Vec3& center, const Vec3& extent) {
  uint32_t hash = 0xedb88320;
  auto word = [&](float x) { uint32_t bits;std::memcpy(&bits,&x,4);hash=Crc32Word(bits,hash); };
  word(center.x);word(center.y);word(center.z);
  word(extent.x);word(extent.y);word(extent.z);
  hash=Crc32Word(d.sides,hash);
  for(float x:d.scale)word(x);
  const auto& middle=d.points[d.count/2];word(middle.x);word(middle.y);word(middle.z);
  return hash;
}

}  // namespace

uint32_t SplineTubeCacheKey(const SplineTubeDesc& d) {
  Vec3 center,extent;float scale;
  Bounds(d.points,d.count,d.radius,center,extent,scale);
  return CacheKey(d,center,extent);
}

SplineTube BuildSplineTube(const SplineTubeDesc& d, const SplineTubeHistory* previous) {
  SplineTube o{};
  Bounds(d.points, d.count, d.radius, o.center, o.extent, o.scale);
  o.cacheKey=CacheKey(d,o.center,o.extent);
  if (previous) o.scale = std::fmax(previous->scale, o.scale);  // 0x2b1cc34 retained quantization range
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
  o.uvBits = uint16_t(ub[0] | (ub[1] << 4));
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

  // 0x2b1fbc5..0x2b1fd57 resamples the OLD spline on the NEW ring grid.
  // It uses the current radius and {1,1,1} up even when tile2 changes the current basis.
  if (previous) {
    const Spline prior = FitSpline(previous->points, int(previous->count), d.mode);
    o.previousCenter = previous->center;
    o.previousVerts.resize(o.verts.size());
    auto* out = o.previousVerts.data();
    t = 0.0f;
    for (int r = 0; r <= segs; ++r) {
      const Vec3 dir = Direction(prior, t), p = Position(prior, t);
      const Mat4 B = BasisFromDirPos({p.x - previous->center.x, p.y - previous->center.y,
                                     p.z - previous->center.z}, dir, {1,1,1});
      const f32x4 r0 = V4(B.r[0]), r1 = V4(B.r[1]), r2 = V4(B.r[2]), r3 = V4(B.r[3]);
      for (int i = 0; i <= W; ++i) {
        const auto n = simd::add_ps(simd::add_ps(simd::mul_ps(r1, Bc(circle[i].y)),
                                               simd::mul_ps(r0, Bc(circle[i].x))),
                                   simd::mul_ps(r2, Bc(circle[i].z)));
        const auto pv = simd::add_ps(simd::mul_ps(n, rad), r3);
        const auto q = simd::cvtps_epi32(simd::mul_ps(pv, scale4));
        const auto pack = simd::packs_epi32(q, q);
        const auto v = simd::unpacklo_epi64(pack, pack);  // original2b5b540, no normal/tangent/UV
        std::memcpy(out, &v, 16); out += 16;
      }
      t = t + dt;  // native previous loop clamps only inside its spline queries
    }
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

SplineTube BuildRopeTube(const Vec3* points, uint32_t count, float innerRadius, float tileDistance, bool linear,
                         const SplineTubeHistory* previous) {
  count = std::min(count, 128u);
  auto finite = [](const Vec3& p) { return std::isfinite(p.x) && std::isfinite(p.y) && std::isfinite(p.z); };
  if (count < 2 || !finite(points[0]) || !finite(points[count - 1])) return {};
  return BuildSplineTube({points, count, innerRadius, {1, 1, 1, 1}, tileDistance, -1.0f, 6, uint8_t(linear ? 2 : 3)}, previous);
}

namespace {

float Clamp01(float x) { return std::fmin(std::fmax(x, 0.0f), 1.0f); }

// 0x310edf0 (exact = 0, open spline): global t at arc length d. Table entry, then bisection on 0x3109890 (32 samples)
// while the remaining span is >= 0.005, then linear in the last span.
float ParamAt(const Spline& sp, float d) {
  const int segs = sp.count - 1, n = int(sp.table.size()) - 1;
  const float step = 1.0f / float(uint32_t(n) / uint32_t(segs));
  int i = 0;
  while (i < n && d >= sp.table[i + 1]) ++i;
  if (i == n) return 1.0f;
  float lo = float(i) * step, hi = lo + step, rem = d - sp.table[i], span = sp.table[i + 1] - sp.table[i];
  if (sp.mode == 2) return Clamp01((Clamp01(rem / span) * step + lo) / float(segs));
  bool stalled = false;
  if (span >= 0.005f) {
    float prev = FloatFromBits(0x7f7fffff);
    for (;;) {
      if (span >= prev) {
        stalled = true;
        break;
      }
      const float mid = (hi + lo) * 0.5f;
      prev = span;
      const float a = ArcBetween(sp, lo, mid, 32);
      if (!(a >= span * 0.2f) && !(ArcBetween(sp, mid, hi, 32) + a >= span)) return Clamp01(mid / float(segs));
      span = a > rem ? a : span - a;
      if (rem < a) {
        hi = mid;
      } else {
        lo = mid;
        rem = rem - a;
      }
      if (!(span >= 0.005f)) break;
    }
  }
  const float frac = stalled || span >= 0.0001f ? Clamp01(rem / span) : 0.0f;
  return Clamp01(((hi - lo) * frac + lo) / float(segs));
}

// 0x307ec70: the 256 random floats at 0x14a018490, indexed by the low byte.
constexpr uint32_t kRandBits[256] = {
    0x3ef374bc, 0x3c96bb99, 0x3f7089a0, 0x3f627bb3, 0x3ef13405, 0x3f418937, 0x3ea09d49, 0x3eff7cee,
    0x3f45dcc6, 0x3e977319, 0x3f18db8c, 0x3db95810, 0x3e73b646, 0x3f1212d7, 0x3f59eecc, 0x3f174bc7,
    0x3f77bb30, 0x3f64bc6a, 0x3eade00d, 0x3f29ba5e, 0x3f191687, 0x3f0645a2, 0x3f3f8a09, 0x3f4460aa,
    0x3f76dc5d, 0x3eb8793e, 0x3f3c779a, 0x3ec8ce70, 0x3ec985f0, 0x3f4089a0, 0x3f2faace, 0x3f7fdf3b,
    0x3ec8240b, 0x3f1a233a, 0x3eb020c5, 0x3ea85879, 0x3f3dcc64, 0x3e20f909, 0x3f7eecc0, 0x3f63dd98,
    0x3ce48e8a, 0x3f4fec57, 0x3ed4e3bd, 0x3eab9f56, 0x3ec44d01, 0x3f49a6b5, 0x3f5bac71, 0x3dc1205c,
    0x3e875254, 0x3f43f141, 0x3e9e2824, 0x3ee63f14, 0x3d271de7, 0x3eae147b, 0x3f15bc02, 0x3f60068e,
    0x3ed6c8b4, 0x3ebbb2ff, 0x3dc5a1cb, 0x3f450b0f, 0x3f173eab, 0x3ee0c49c, 0x3f7db22d, 0x3eb95810,
    0x3e181062, 0x3f2b98c8, 0x3f4ded29, 0x3f4aacda, 0x3f7a5e35, 0x3f6bb98c, 0x3ef0e560, 0x3f6d288d,
    0x3f74f766, 0x3f4e075f, 0x3d930be1, 0x3f4db8bb, 0x3f685f07, 0x3ccbfb16, 0x3d8ff972, 0x3dad7732,
    0x3cf34d6a, 0x3d2f4f0e, 0x3dc6dc5d, 0x3ec1bda5, 0x3f2c0831, 0x3deb50b1, 0x3f661e4f, 0x3f0d9e84,
    0x3de425af, 0x3eca161e, 0x3ece2eb2, 0x3e5f559b, 0x3d41bda5, 0x3dcb5dcc, 0x3f343958, 0x3e5d4952,
    0x3f439c0f, 0x3f11f8a1, 0x3f17b4a2, 0x3e211340, 0x3e70f27c, 0x3edc01a3, 0x3eaacd9f, 0x3ea18937,
    0x3f08f5c3, 0x3dbc6a7f, 0x3d521ff3, 0x3e906f69, 0x3951b717, 0x3e8978d5, 0x3ec0c49c, 0x3f141893,
    0x3f639581, 0x3eabedfa, 0x3de69ad4, 0x3ea38866, 0x3cded289, 0x3f66f007, 0x3efc9eed, 0x3c51b717,
    0x3f2fb15b, 0x3e70d845, 0x3e570a3d, 0x3e229c78, 0x3d9c779a, 0x3f0afb7f, 0x3f15aee6, 0x3f1a5e35,
    0x3bb78034, 0x3ec19653, 0x3f149ba6, 0x3d3089a0, 0x3ef318fc, 0x3eb9e83e, 0x3d89374c, 0x3e07e282,
    0x3e7c6a7f, 0x3f4a233a, 0x3f763f14, 0x3dff9724, 0x3f1b645a, 0x3e8a3055, 0x3ea3d70a, 0x3f52d0e5,
    0x3efc84b6, 0x3f009d49, 0x3f151eb8, 0x3f4c2268, 0x3f32ca58, 0x3f5ff972, 0x3f38ce70, 0x3ec56d5d,
    0x3f0f34d7, 0x3f03afb8, 0x3e8a9931, 0x3f0902de, 0x3f388ce7, 0x3f3eecc0, 0x3f18f5c3, 0x3f6e353f,
    0x3e00346e, 0x3f6ccccd, 0x3f6d0e56, 0x3f2f9db2, 0x3f7b1c43, 0x3ecc63f1, 0x3f610cb3, 0x3f2dbf48,
    0x3f070a3d, 0x3ee84b5e, 0x3f4cd9e8, 0x3f01bda5, 0x3ec978d5, 0x3e5d6388, 0x3e290ff9, 0x3eb9999a,
    0x3f772474, 0x3ede2824, 0x3eca4a8c, 0x3ebde69b, 0x3f1d1b71, 0x3ef22d0e, 0x3bf27bb3, 0x3f4c2268,
    0x3f32ca58, 0x3ecd0e56, 0x3ea339c1, 0x3f069446, 0x3d6bedfa, 0x3e224dd3, 0x3f34816f, 0x3f2a1cac,
    0x3e9182aa, 0x3f66a7f0, 0x3eefaace, 0x3e7dd97f, 0x3eea233a, 0x3f47d567, 0x3de5fd8b, 0x3f6f3b64,
    0x3cf9db23, 0x3ef46dc6, 0x3f131f8a, 0x3f224745, 0x3e089a02, 0x3f61f8a1, 0x3f0bac71, 0x3ec7ae14,
    0x3eb837b5, 0x3db2ca58, 0x3f5075f7, 0x3c07fcb9, 0x3f3d4952, 0x3ee1cac1, 0x3e7318fc, 0x3f543958,
    0x3d1e83e4, 0x3eb6f007, 0x3e8b0f28, 0x3e3a786c, 0x3d0f5c29, 0x3f07a0f9, 0x3f6c1bda, 0x3dd460aa,
    0x3f3e6320, 0x3e741f21, 0x3e7be76d, 0x3ede00d2, 0x3f77f62b, 0x3f60be0e, 0x3dca57a8, 0x3ef97247,
    0x3e0e075f, 0x3f473190, 0x3f0f1412, 0x3e0b0f28, 0x3d972474, 0x3ebd8adb, 0x3ebfd8ae, 0x3ea0b780,
    0x3eb39c0f, 0x3e056d5d, 0x3d9c432d, 0x3f13fe5d, 0x3f27b4a2, 0x3ea5c91d, 0x3de38866, 0x3ecbd3c3,
    0x3ec624dd, 0x3d178d50, 0x3ed6fd22, 0x3e87ae14, 0x3f36dc5d, 0x3ee18937, 0x3f76f007, 0x3d7837b5,
};
float Rand(int32_t i) { return FloatFromBits(kRandBits[uint32_t(i) & 0xff]); }

// 0x307b370(x, c): CRC-32 (reflected 0xedb88320, table 0x1483783d0) of x's four bytes from c, no final xor.
uint32_t Crc32Word(uint32_t x, uint32_t c) {
  for (int b = 0; b < 4; ++b) {
    uint32_t t = (c ^ (x >> (8 * b))) & 0xff;
    for (int k = 0; k < 8; ++k) t = t & 1 ? (t >> 1) ^ 0xedb88320u : t >> 1;
    c = (c >> 8) ^ t;
  }
  return c;
}

// 0x307eb50 / 0x307f630 seed, 0x307f200's xorshift128 step.
struct XorShift {
  uint32_t s[4];
  explicit XorShift(int32_t seed) {
    const uint32_t u = Crc32Word(uint32_t(seed), 0xedb88320u);
    s[0] = u ^ 0x75bcd15u, s[1] = u ^ 0x159a55e5u, s[2] = u ^ 0x1f123bb5u, s[3] = u ^ 0x5491333u;
  }
  float Next() {
    const uint32_t t = s[0] ^ (s[0] << 11), w = s[3] ^ ((s[3] >> 11 ^ t) >> 8) ^ t;
    s[0] = s[1], s[1] = s[2], s[2] = s[3], s[3] = w;
    return float(w >> 8) * 5.960465e-08f;
  }
};

// 0x307f200 (stride 4): index of the first cumulative weight >= u * w[n - 1], by interpolation search.
uint32_t PickWeighted(XorShift& r, const float* w, uint32_t n) {
  uint32_t lo = 0, hi = n - 1;
  const float f = r.Next() * w[hi];
  while (lo < hi) {
    const float wl = w[lo];
    if (f <= wl) return lo;
    const uint32_t mid = uint32_t(int64_t(float(hi - lo) / (w[hi] - wl) * (f - wl))) + lo;
    const float wm = w[mid];
    if (f <= wm) {
      hi = mid;
      if (wm <= f) return mid;
    } else {
      lo = mid + 1;
    }
  }
  return lo;
}

}  // namespace

bool SplineSphereInFrustum(const std::array<std::array<float,4>,6>& planes,const Vec3& p,float radius) {
  for(const auto& plane:planes) {
    const float z=simd::add_ss(simd::add_ss(radius,plane[3]),simd::mul_ss(p.z,plane[2]));
    const float xy=simd::add_ss(simd::mul_ss(p.y,plane[1]),simd::mul_ss(p.x,plane[0]));
    if(!(simd::add_ss(z,xy)>0))return false;
  }
  return true;
}

std::vector<RopeKnot> BuildRopeKnots(const Vec3* points, uint32_t count, bool linear, const RopeKnots& k, uint32_t seed,
                                     const Vec3& eye,const RopeKnotView* view) {
  if(view&&view->modelSpheres.size()<k.models)throw std::invalid_argument("rope knot model bounds missing");
  const Spline sp = FitSpline(points, int(std::min(count, 128u)), uint8_t(linear ? 2 : 3));
  const float length = sp.table.back(), end = length - k.endOffset;
  std::vector<RopeKnot> out;
  if (k.models == 0 || !(0.0f < end)) return out;
  const float fade2 = k.fadeDistance * k.fadeDistance, pi = FloatFromBits(0x40490fdb);
  const float minStep = std::fmax(std::fmin(k.maxInterval, k.minInterval), 1e-5f);
  const int64_t limit = int(length / minStep + 1.0f);
  float s = k.startOffset;
  if (!(s <= end)) return out;
  int32_t r = int32_t(seed);
  uint32_t prev = k.models;
  do {
    if (int64_t(out.size()) >= limit) break;
    const float t = ParamAt(sp, s);
    const Vec3 p = Position(sp, t), dir = Direction(sp, t);
    float sxy = (k.maxScaleXY - k.minScaleXY) * Rand(++r) + k.minScaleXY;
    const float mirror = k.flags >> 1 & 1 ? (0.5f < Rand(++r) ? 1.0f : -1.0f) : 1.0f;
    const float roll = k.flags >> 2 & 1 ? Rand(++r) * 6.2831855f - pi : pi;
    float sz = (k.maxScaleZ - k.minScaleZ) * Rand(++r) + k.minScaleZ;
    const float interval = (k.maxInterval - k.minInterval) * Rand(r + 1) + k.minInterval;
    r += 2;
    uint32_t m;
    if (k.weights) {
      XorShift g(r);
      m = PickWeighted(g, k.weights, k.models);
      if (m == prev) {
        XorShift g2(++r);
        m = PickWeighted(g2, k.weights, k.models);
      }
    } else {
      m = uint32_t(r) % k.models;
      if (m == prev) m = uint32_t(++r) % k.models;
    }
    prev = m;
    if (k.scales) {
      sxy = sxy * k.scales[2 * m];
      sz = sz * k.scales[2 * m + 1];
    }
    r = int32_t(Rand(r) * float(r) + 65535.0f);
    s = s + interval;
    const float dx = p.x - eye.x, dy = p.y - eye.y, dz = p.z - eye.z;
    if (dx * dx + dy * dy + dz * dz > fade2) continue;
    if(view) {
      const auto& sphere=view->modelSpheres[m];
      const Vec3 centre{simd::add_ss(p.x,sphere[0]),simd::add_ss(p.y,sphere[1]),simd::add_ss(sphere[2],p.z)};
      const float radius=simd::mul_ss(fmax_sse(sxy,sz),sphere[3]);
      if(!SplineSphereInFrustum(view->planes,centre,radius))continue;
    }
    const Mat3 B = BasisFromDir(dir, {0.0f, 1.0f, 0.0f});
    float sn, cs;
    SinCos(&sn, &cs, roll);
    const float ms = mirror * sxy;
    const Vec3 M[3] = {{sxy * cs, sn * sxy, 0.0f}, {ms * -sn, ms * cs, 0.0f}, {0.0f, 0.0f, sz * mirror}};
    RopeKnot knot{m, {},uint16_t(r%65535)};
    for (int i = 0; i < 3; ++i)
      knot.transform.r[i] = {M[i].x * B.r[0].x + M[i].y * B.r[1].x + M[i].z * B.r[2].x,
                             M[i].x * B.r[0].y + M[i].y * B.r[1].y + M[i].z * B.r[2].y,
                             M[i].x * B.r[0].z + M[i].y * B.r[1].z + M[i].z * B.r[2].z, 0.0f};
    knot.transform.r[3] = {p.x, p.y, p.z, 1.0f};
    out.push_back(knot);
  } while (s <= end);
  return out;
}

}  // namespace msm2
