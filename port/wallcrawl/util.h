// Helpers shared by the wall crawl sources.
#pragma once
#include <cmath>
#include <cstdint>

#include "msm2/camera.h"
#include "msm2/wallcrawl.h"

namespace msm2::wallcrawl::util {

using camera::MulMat3;

constexpr float F(uint32_t b) { return FloatFromBits(b); }

// (a1*b1 + a2*b2) + a3*b3
inline float D(float a1, float b1, float a2, float b2, float a3, float b3) {
  return float((sf(a1) * b1 + sf(a2) * b2) + sf(a3) * b3);
}
inline Vec3 V(const Vec4& v) { return {v.x, v.y, v.z}; }
inline float Abs(float x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x) & 0x7fffffffu); }
// vmaxss(vmaxss(|z|,|y|),|x|) > 0: the test of the inline Norm.
inline bool Nonzero(const Vec3& v) { return fmax_sse(fmax_sse(Abs(v.z), Abs(v.y)), Abs(v.x)) > 0.0f; }
inline Mat3 Wall(const MoveLocal& d) { return {{V(d.b.wall.r[0]), V(d.b.wall.r[1]), V(d.b.wall.r[2])}}; }
inline bool Eq0(float x) { return !std::islessgreater(x, 0.0f); }

inline const Mat3 kI3 = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
inline Mat3 M3(const Mat4& m) { return {{V(m.r[0]), V(m.r[1]), V(m.r[2])}}; }
// Rotation rows (w = 0) and translation row (pos, 1).
inline Mat4 Rows(const Mat3& b, const Vec3& pos) {
  Mat4 m;
  for (int i = 0; i < 3; ++i) m.r[i] = {b.r[i].x, b.r[i].y, b.r[i].z, 0.0f};
  m.r[3] = {pos.x, pos.y, pos.z, 1.0f};
  return m;
}
// 0x311dec0 (out, pos, dir, up): BasisFromDirY(dir, up) rows (w = 0), translation row (pos, 1).
inline Mat4 BasisYPos(const Vec3& pos, const Vec3& d, const Vec3& u) { return Rows(BasisFromDirY(d, u), pos); }
// 0x1413d20(&v, &up): yaw of v in degrees in BasisFromDir((0,1,0), up).
inline float Yaw(const Vec3& v, const Vec3& up) {
  const Mat3 b = BasisFromDir({0.0f, 1.0f, 0.0f}, up);
  const float y = D(v.x, b.r[0].x, v.y, b.r[0].y, v.z, b.r[0].z);
  const float x = D(v.x, b.r[2].x, v.y, b.r[2].y, v.z, b.r[2].z);
  return float(sf(Atan2(y, x)) * F(0x42652ee0));
}

// D(v.x, r0, v.y, r1, v.z, r2) over the rows of m's 3x3.
inline Vec3 RotRows(const Vec3& v, const Mat4& m) {
  return {D(v.x, m.r[0].x, v.y, m.r[1].x, v.z, m.r[2].x), D(v.x, m.r[0].y, v.y, m.r[1].y, v.z, m.r[2].y),
          D(v.x, m.r[0].z, v.y, m.r[1].z, v.z, m.r[2].z)};
}

// 0x13db530(&q, &pos, &dir, entity): position and direction in the entity's space when it has a transform (then
// +0x24 = the resolved handle), else as given. c: EntityMatrix(h, &m) and ResolveHandle(h).
template <class Q, class C>
void Fill(Q& b, const Vec3& pos, const Vec3& dir, uint32_t ent, C& c) {
  Mat4 W;
  if (!c.EntityMatrix(ent, &W)) {
    b.point = pos;
    b.dir = dir;
    return;
  }
  const Mat4 I = InverseAffine(W);
  const Vec3 r0 = V(I.r[0]), r1 = V(I.r[1]), r2 = V(I.r[2]);
  const float dx = float(sf(pos.x) - W.r[3].x), dz = float(sf(pos.z) - W.r[3].z), dy = float(sf(pos.y) - W.r[3].y);
  b.point = {D(dy, r1.x, dx, r0.x, dz, r2.x), D(dy, r1.y, dx, r0.y, dz, r2.y), D(dy, r1.z, dx, r0.z, dz, r2.z)};
  b.dir = RotRows(dir, I);
  b.entity = c.ResolveHandle(ent);
}

}  // namespace msm2::wallcrawl::util
