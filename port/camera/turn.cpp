// FollowCameraMover turn velocity: vf 0x98 0x3342c50 (turn speed vector +0x2d4/+0x2d8 toward the stick target
// speed with TurnAccel / TurnDecel) and its deceleration rate 0x33462d0. docs/re/swing-camera.md.
#include <immintrin.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/camera.h"

namespace msm2::camera {
namespace {

float F(uint32_t b) {
  float f;
  std::memcpy(&f, &b, 4);
  return f;
}

float sqrt_ss(float x) { return _mm_cvtss_f32(_mm_sqrt_ss(_mm_set_ss(x))); }
float floor_ss(float x) { return _mm_cvtss_f32(_mm_round_ss(_mm_setzero_ps(), _mm_set_ss(x), 1)); }

// Robust 2D length as inlined in 0x3342c50: m = max(|x|, max(|y|, 0)); sqrt((x/m)^2 + (y/m)^2) * m, 0 if m <= 0.
struct Len2 {
  float m, nx, ny, l, len;
};
Len2 len2(float x, float y) {
  Len2 r;
  r.m = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(y), 0.0f));
  r.nx = x / r.m;
  r.ny = y / r.m;
  r.l = sqrt_ss(r.nx * r.nx + r.ny * r.ny);
  r.len = 0.0f < r.m ? r.l * r.m : 0.0f;
  return r;
}

// Same with the reciprocal taken first and y squared first (the scaled-vector form after a change).
float len2_recip(float x, float y) {
  float m = fmax_sse(fmax_sse(fabs_bits(y), 0.0f), fabs_bits(x));
  float k = 1.0f / m;
  float a = y * k, b = x * k;
  float s = sqrt_ss(a * a + b * b);
  return 0.0f < m ? s * m : 0.0f;
}

}  // namespace

float FollowCameraMover_TurnDecel(const FollowCameraMover& mv, float decel, const Vec3& vel, const Vec3&) {
  if (!mv.moved || F(0x38d1b717) > mv.look_w) return decel;
  float mag = mv.stick_mag;
  bool drop = true;
  if (mag >= F(0x3c23d70a)) {
    int i = (mv.ring_idx + 3) % 4;
    drop = mv.ring_mag[i] - mag > F(0x3e4ccccd);
  }
  float l = Len(vel);
  if (!(l > F(0x3a83126f)) || !drop) return decel;
  if (mv.look_pt.x == 0.0f && mv.look_pt.y == 0.0f && mv.look_pt.z == 0.0f) return decel;
  std::fprintf(stderr, "FollowCameraMover_TurnDecel: look-at point branch (0x33463c8) not ported\n");
  std::abort();
}

void FollowCameraMover_TurnVel(FollowCameraMover& mv, float tx, float ty, float dt) {
  if (mv.f39a) {
    mv.turn_vx = tx;
    mv.turn_vy = ty;
    return;
  }
  const float eps = F(0x38d1b717), one = 1.0f;
  int idx = mv.ring_idx;
  int prev = idx != 0 ? idx - 1 : 3;
  float m0 = mv.ring_mag[prev];
  float avg = ((m0 + m0) + mv.ring_mag[prev]) * F(0x3eaaaaab);
  float vx = mv.turn_vx, vy = mv.turn_vy;

  Len2 t = len2(tx, ty);  // target speed
  Len2 v = len2(vx, vy);  // current speed
  float tlen = t.len;
  float V[3] = {vx, vy, 0.0f};
  float T[3] = {tx, ty, 0.0f};

  float da = mv.stick_angle - mv.ring_angle[prev];
  float dw = fabs_bits(da - floor_ss(da * F(0x3e22f983) + 0.5f) * F(0x40c90fdb));
  float cur;
  if (dw > F(0x3fb2b8c2) && tlen > eps) {
    // Stick direction reversed: drop the velocity component along the new target direction.
    float dx = tx, dy = ty;
    if (t.m > 0.0f) {
      float k = one / t.l;
      dx = k * t.nx;
      dy = k * t.ny;
    }
    float dot = vx * dx + dy * vy;
    float nvx = vx - dot * dx;
    float nvy = vy - dy * dot;
    V[0] = nvx;
    V[1] = nvy;
    cur = len2_recip(nvx, nvy);
    mv.turn_acc = mv.turn_acc * F(0x3f51eb85);
  } else {
    cur = v.len;
    if (cur > eps && tlen > eps) {
      float ux = vx, uy = vy;
      if (v.m > 0.0f) {
        float k = one / v.l;
        ux = k * v.nx;
        uy = k * v.ny;
      }
      float dx = tx, dy = ty;
      if (t.m > 0.0f) {
        float k = one / t.l;
        dx = k * t.nx;
        dy = k * t.ny;
      }
      float dot = dx * ux + dy * uy;
      float f = fmin_sse(fmax_sse(dot, 0.0f), one) * F(0x3f400000) + F(0x3e800000);
      float nvy = f * vy, nvx = f * vx;
      V[0] = nvx;
      V[1] = nvy;
      cur = len2_recip(nvx, nvy);
    }
  }

  float rate;
  if (tlen >= cur) {
    float acc = fmax_sse(mv.stick_cfg.TurnAccelMin, mv.turn_acc);
    mv.turn_acc = acc;
    acc = MoveTowards(acc, mv.stick_cfg.TurnAccel, mv.stick_cfg.TurnAccelAccel, dt);
    mv.turn_acc = acc;
    rate = acc;
  } else {
    if (!(avg >= F(0x3d4ccccd))) mv.turn_acc = 0.0f;
    rate = FollowCameraMover_TurnDecel(mv, mv.stick_cfg.TurnDecel, Vec3{V[0], V[1], V[2]}, Vec3{T[0], T[1], T[2]});
    tx = T[0];
    ty = T[1];
  }
  float nl = MoveTowards(cur, tlen, rate * F(0x3c8efa35), dt);

  float n3 = fmax_sse(fmax_sse(fabs_bits(T[2]), fabs_bits(ty)), fabs_bits(tx));
  float k = one / n3;
  float zz = k * T[2], xx = tx * k, yy = ty * k;
  float s = (yy * yy + xx * xx) + zz * zz;
  float tl = 0.0f < n3 ? sqrt_ss(s) * n3 : 0.0f;
  const float* p = tl >= F(0x3b03126f) ? T : V;
  bool keep = one > mv.mod_w;
  float px = p[0], py = p[1], pz = p[2];
  float s2 = (px * px + py * py) + pz * pz;
  float q = nl / sqrt_ss(s2);
  bool tiny = s2 < F(0x26901d7d);
  mv.turn_vx = tiny ? nl : q * px;
  mv.turn_vy = tiny ? 0.0f : q * py;
  if (!keep) mv.turn_acc = 0.0f;
}

namespace {

float WrapAngle(float a) { return a - floor_ss(a * F(0x3e22f983) + F(0x3f000000)) * F(0x40c90fdb); }

// 0x8a2460: row-vector product a*b, out[i][j] = (a[i].x*b[0][j] + a[i].y*b[1][j]) + a[i].z*b[2][j].
Mat3 MulMat3(const Mat3& a, const Mat3& b) {
  Mat3 o;
  for (int i = 0; i < 3; i++) {
    const Vec3& r = a.r[i];
    o.r[i].x = (r.x * b.r[0].x + r.y * b.r[1].x) + r.z * b.r[2].x;
    o.r[i].y = (r.x * b.r[0].y + r.y * b.r[1].y) + r.z * b.r[2].y;
    o.r[i].z = (r.x * b.r[0].z + r.y * b.r[1].z) + r.z * b.r[2].z;
  }
  return o;
}

}  // namespace

void FollowCameraMover_Integrate(FollowCameraMover& mv, float dt, bool gyro_setting) {
  const float one = F(0x3f800000);
  if (mv.f39a && one > mv.mod_w) {
    mv.yaw = WrapAngle(mv.turn_vx + mv.yaw);
    mv.pitch = WrapAngle(mv.turn_vy + mv.pitch);
  } else {
    float w = mv.mod_w;
    if (!(w < one) && !mv.mod_keep) {
      mv.turn_vx = mv.mod_vx;
      mv.turn_vy = mv.mod_vy;
    }
    float vx = (mv.mod_vx - mv.turn_vx) * w + mv.turn_vx;
    mv.mod_keep = 0;
    mv.yaw = WrapAngle(vx * dt + mv.yaw);
    float vy = (mv.mod_vy - mv.turn_vy) * w + mv.turn_vy;
    mv.pitch = WrapAngle(vy * dt + mv.pitch);
  }
  mv.yaw = fmin_sse(fmax_sse(mv.yaw_min, mv.yaw), mv.yaw_max);
  mv.pitch = fmin_sse(fmax_sse(mv.pitch_min, mv.pitch), mv.pitch_max);
  if (gyro_setting && mv.gyro_on) {
    std::fprintf(stderr, "FollowCameraMover_Integrate: gyro path (0x33461ac) not ported\n");
    std::abort();
  }
}

Mat3 FollowCameraMover_Rotation(const FollowCameraMover& mv) {
  Quat qy = AxisAngle(mv.basis.r[1], mv.yaw);
  Quat qp = AxisAngle(mv.basis.r[0], mv.pitch);
  return MulMat3(MulMat3(mv.basis, QuatToMat(qp)), QuatToMat(qy));
}

}  // namespace msm2::camera
