// FollowCameraMover position chain, vf 0xb8 0x3343510: vf 0xc0 (0x99a0d0 = 0x33435d0 + extra distance) builds
// the pitch-blended local offset and the pivot (vf 0xd8 0x3343c00), vf 0xc8 (0x3343aa0) rotates the placed
// offset or runs the camera collision (0x334ae60 -> CameraCollisionBase vf 0x50 0x3349f90), vf 0xd0
// (0x3343b70) sets the camera position to pivot + offset.
#include "camutil.h"
#include "msm2/camera.h"

extern "C" float msm2cam_wine_acosf(float x);

namespace msm2::camera {
using namespace detail;
namespace {

bool Finite(float v) {
  uint32_t b;
  std::memcpy(&b, &v, 4);
  return (b & 0x7f800000) != 0x7f800000;
}

// (y*m1 + x*m0) + z*m2 per column: the offset rotated by the camera matrix rows.
Vec3 ToWorld(const Mat4& m, float x, float y, float z) {
  return Vec3{(y * m.r[1].x + x * m.r[0].x) + m.r[2].x * z, (y * m.r[1].y + x * m.r[0].y) + m.r[2].y * z,
              (y * m.r[1].z + x * m.r[0].z) + m.r[2].z * z};
}

// Shrinks coll_scale so the placed length does not grow when the offset gets longer.
void KeepLength(FollowCameraMover& mv, float x, float y, float z) {
  float lo = Len(mv.off_world), ln = Len(Vec3{x, y, z});
  if (!(ln >= lo)) mv.coll_scale = fmin_sse(lo * mv.coll_scale / ln, F(0x3f800000));
}

}  // namespace

Vec3 FollowCameraMover_Pivot(const FollowCameraMover& mv, const Vec3& target, const Mat4& cam) {
  const Vec3& o = mv.pivot_off;
  Vec3 p{((o.y * cam.r[1].x + cam.r[0].x * o.x) + cam.r[2].x * o.z) + target.x,
         ((o.y * cam.r[1].y + cam.r[0].y * o.x) + cam.r[2].y * o.z) + target.y,
         ((o.y * cam.r[1].z + cam.r[0].z * o.x) + cam.r[2].z * o.z) + target.z};
  if (!Finite(p.x) || !Finite(p.y) || !Finite(p.z)) return mv.pivot;
  return p;
}

void FollowCameraMover_Offset(FollowCameraMover& mv, const Mat4& look, const Vec3& target, const Mat4& cam) {
  const float one = F(0x3f800000), half = F(0x3f000000);
  const Mat4& m = look;
  float d = (m.r[2].y * mv.basis.r[1].y + m.r[2].x * mv.basis.r[1].x) + m.r[2].z * mv.basis.r[1].z;
  float a0 = F(0x40a00000) * F(0x3c8efa35);
  bool neg = !(d >= 0.0f);
  float r = Ramp(msm2cam_wine_acosf(fabs_bits(d)), a0, F(0x3fc90fdb));
  float e = crt_powf(r, neg ? F(0x3f666666) : F(0x3fc00000));
  float s = (one - Cos(e * F(0x40490fdb))) * half;
  const Vec3& A = neg ? mv.off_neg : mv.off_pos;
  const Vec3& L = mv.off_level;
  float x = (L.x - A.x) * s + A.x;
  float y = (L.y - A.y) * s + A.y;
  float z = (L.z - A.z) * s + A.z;
  mv.pivot = FollowCameraMover_Pivot(mv, target, cam);
  KeepLength(mv, x, y, z);
  mv.off_local = Vec3{x, y, z};
  mv.off_world = ToWorld(m, x, y, z);
  if (fabs_bits(mv.extra_dist) > F(0x38d1b717)) {
    float lz = mv.off_local.z;
    float zz = fmin_sse(fmax_sse(fabs_bits(lz) + mv.extra_dist, mv.dist_min), mv.dist_max);
    float z2 = 0.0f <= lz ? zz : -zz;
    KeepLength(mv, mv.off_local.x, mv.off_local.y, z2);
    mv.off_world = ToWorld(m, mv.off_local.x, mv.off_local.y, z2);
    mv.off_local.z = z2;
  }
}

float CollisionLine_Clamp(const CollisionLine& l, float s, float tgt) {
  const uint32_t n = l.n;
  if (n == 0) return s;
  if (l.lim > F(0x3f59999a)) s = fmin_sse(l.lim - F(0x3a83126f), s);
  for (uint32_t i = 0; i < n - 1; i++) {
    if (l.e[i].hit != 0 || l.e[i + 1].hit != 1) continue;
    float a = l.e[i].v;
    if (a >= s) continue;
    float b = l.e[i + 1].v;
    if (!(b >= s)) continue;
    float next;
    if (!(tgt >= (b + a) * F(0x3f000000)) || b > F(0x3f59999a)) {
      next = a;
    } else {
      if (!(b < s || b > s)) return s;
      next = b;
    }
    return CollisionLine_Clamp(l, next, tgt);
  }
  return s;
}

void CameraCollision_Update(CameraCollision& c, bool snap, const Vec3& from, const Vec3& woff, float min_dist,
                            float lim_a, float lim_b, Vec3& out, float& scale, const CollisionGame& g) {
  const float zero = 0.0f, one = F(0x3f800000);
  c.dt = static_cast<float>(g.gdt);
  c.lim_a = lim_a;
  c.lim_b = lim_b;
  float L = Len(woff);
  float d_target, d_limit;
  const CollisionLine& line = g.query->query(from, woff, c.radius, min_dist, d_target, d_limit);
  float s = one;
  if (snap) {
    if (L < zero || L > zero) s = fmin_sse(fmax_sse(fmin_sse(d_target, d_limit) / L, zero), one);
  } else {
    float inv = one / L;
    float tgt = L >= F(0x38d1b717) ? inv * d_target : zero;
    float prev = scale;
    float t = fmin_sse(fmax_sse((g.speed - F(0x3d4ccccd)) * F(0x40555556), zero), one);
    float k = (c.rate_fast - c.rate_slow) * t + c.rate_slow;
    float cur = scale;
    if (cur > tgt)
      k = crt_powf(Ramp(d_target, c.in_d0, c.in_d1), c.in_exp) * (c.in_rate_far - c.in_rate_near) + c.in_rate_near;
    float ns = fmin_sse(inv * d_limit, ExpDecay(cur, tgt, k, c.dt));
    scale = ns;
    float lo = Len(out);
    float r = ns;
    if (!(prev >= ns) && lo >= ns * L && L > zero) {
      r = inv * lo;
      scale = r;
    }
    s = CollisionLine_Clamp(line, r, tgt);
  }
  scale = s;
  out = SetLen(woff, s * L);
}

void FollowCameraMover_Place(FollowCameraMover& mv, const Vec3& prev_world, bool snap, bool collide,
                             CameraCollision* coll, const CollisionGame& g) {
  if (!collide) {
    mv.offset = Rotate(mv.offset, QuatFromTo(prev_world, mv.off_world));
    return;
  }
  if (!coll) {
    mv.coll_scale = F(0x3f800000);
    mv.offset = mv.off_world;
    return;
  }
  CameraCollision_Update(*coll, snap, mv.pivot, mv.off_world, mv.coll_f364, mv.turn_vx, mv.turn_vy, mv.offset,
                         mv.coll_scale, g);
}

bool FollowCameraMover_Position(FollowCameraMover& mv, float dt, bool snap, bool collide, const MoverPosGame& g,
                                float& lens_fov, Vec3* pos) {
  Vec3 prev = mv.off_world;
  if (g.hero) FollowController_LateUpdate(*g.hero, dt, g.late, lens_fov, mv);
  FollowCameraMover_Offset(mv, g.look, g.target, g.cam);
  FollowCameraMover_Place(mv, prev, snap, collide, g.coll, g.cg);
  Vec3 p{mv.pivot.x + mv.offset.x, mv.pivot.y + mv.offset.y, mv.pivot.z + mv.offset.z};
  if (!Finite(p.x) || !Finite(p.y) || !Finite(p.z)) return false;
  *pos = p;
  return true;
}

}  // namespace msm2::camera
