// Camera system blend node update 0x2987f60 and its matrix blend 0x311b520.
#include "msm2/camera_blend.h"

#include "camutil.h"

namespace msm2::camera {

using detail::F;

namespace {

Vec3 Xyz(const Vec4& v) { return {v.x, v.y, v.z}; }

// 0x311c170 (axis, ang): AxisAngleToMat rows as Mat4 (w = 0), translation (0,0,0,1).
Mat4 AxisAngleToMat4(const Vec3& axis, float ang) {
  const Mat3 r = AxisAngleToMat(axis, ang);
  Mat4 out;
  for (int i = 0; i < 3; i++) out.r[i] = {r.r[i].x, r.r[i].y, r.r[i].z, 0.0f};
  out.r[3] = {0.0f, 0.0f, 0.0f, F(0x3f800000)};
  return out;
}

float Lerp(float from, float to, float w) { return float((sf(to) - from) * w + from); }

}  // namespace

Mat4 MatBlend4(const Mat4& a, const Mat4& b, float t) {
  const Quat qa = MatToQuat(Xyz(a.r[0]), Xyz(a.r[1]), Xyz(a.r[2]));
  const Quat qb = MatToQuat(Xyz(b.r[0]), Xyz(b.r[1]), Xyz(b.r[2]));
  Mat4 out = QuatToMat4(QuatSlerp(qa, qb, Sat(t)));
  out.r[3] = {Lerp(a.r[3].x, b.r[3].x, t), Lerp(a.r[3].y, b.r[3].y, t), Lerp(a.r[3].z, b.r[3].z, t),
              Lerp(a.r[3].w, b.r[3].w, t)};
  return out;
}

bool CameraBlend_Update(CameraNode& n) {
  const float eps = F(0x38d1b717), one = F(0x3f800000);
  n.elapsed = float(sf(n.dt) + n.elapsed);
  const float t = n.duration > eps ? fmin_sse(fmax_sse(float(sf(n.elapsed) / n.duration), 0.0f), one) : one;
  const float w = Ease(t, n.easeIn, n.easeOut);
  CameraNode& from = *n.from;
  const CameraNode& to = *n.to;

  if ((n.flags & 0x40) && !(eps >= n.dt)) n.flags = (n.flags & ~0x40u) | 0x20u;
  if ((n.flags & 0x10000) && n.dt > eps) {
    from.m.r[3].x = float(sf(n.dt) * from.vel.x + from.m.r[3].x);
    from.m.r[3].y = float(sf(n.dt) * from.vel.y + from.m.r[3].y);
    from.m.r[3].z = float(sf(n.dt) * from.vel.z + from.m.r[3].z);
    from.m.r[3].w = one;
  }
  if (n.type == 1) {
    if (!(n.flags & 0x8000)) {
      from.m = Mul(from.local, to.m);
    } else if (!(eps >= n.dt)) {
      from.local = Mul(from.m, Inverse(to.m));
      n.flags &= ~0x8000u;
    }
  }

  if (AngleBetween(Xyz(from.m.r[1]), Xyz(to.m.r[1])) >= F(0x4042a975)) {
    n.m = Mul(AxisAngleToMat4(Xyz(from.m.r[2]), float(sf(w) * F(0x40490fdb))), from.m);
    n.m = MatBlend4(n.m, to.m, w);
  } else {
    n.m = MatBlend4(from.m, to.m, w);
  }

  n.f8 = to.f8;
  n.nearZ = Lerp(from.nearZ, to.nearZ, w);
  n.farZ = Lerp(from.farZ, to.farZ, w);
  n.fov = Lerp(from.fov, to.fov, w);
  for (int i = 0; i < 4; i++) n.lens[i] = Lerp(from.lens[i], to.lens[i], w);
  return !(w < one) && !(w > one);
}

}  // namespace msm2::camera
