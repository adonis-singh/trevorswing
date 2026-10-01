// FollowController late update 0xf7f6d0 (HeroCameraManager vf31), run by the mover offset step 0x33435d0, and
// the mode 3 (WallPerch, vtable 0x54293f8) module late update 0xf7ab40.
#include <cstdio>
#include <cstdlib>

#include "camutil.h"
#include "msm2/camera.h"

namespace msm2::camera {
using namespace detail;
namespace {

float sat(float x) { return fmin_sse(fmax_sse(x, 0.0f), F(0x3f800000)); }

}  // namespace

void Mode3_LateUpdate(FollowController& c, float dt, const Mat4& view, const PerchLateGame& g) {
  const float zero = 0.0f, one = F(0x3f800000), deg = F(0x42652ee0), k45 = F(0x3cb60b61);
  Mat4 frame = BasisFromDirPos(g.a, g.b, Vec3{zero, one, zero});
  Mat3 inv = Inverse(Mat3{{Vec3{frame.r[0].x, frame.r[0].y, frame.r[0].z}, Vec3{frame.r[1].x, frame.r[1].y, frame.r[1].z},
                           Vec3{frame.r[2].x, frame.r[2].y, frame.r[2].z}}});
  const float vx = view.r[2].x, vy = view.r[2].y, vz = view.r[2].z;
  const float lx = (vx * inv.r[0].x + vy * inv.r[1].x) + vz * inv.r[2].x;
  const float ly = (vx * inv.r[0].y + vy * inv.r[1].y) + vz * inv.r[2].y;
  const float lz = (vx * inv.r[0].z + vy * inv.r[1].z) + vz * inv.r[2].z;
  const float yaw = Atan2(lx, lz) * deg;
  const float m = fmax_sse(fabs_bits(lz), fabs_bits(lx));
  const float k = one / m;
  const float a = lz * k, b = lx * k;
  const float h = sqrt_ss(a * a + b * b) * m;
  const float pitch = Atan2(ly, zero < m ? h : zero) * deg;

  Vec3 dir{zero, zero, one};
  if (g.posed) {
    const bool flip = c.m3_side ? !(yaw >= F(0xc25c0000)) : yaw > F(0x425c0000);
    if (flip) {
      c.m3_w = F(0x43110000) < fabs_bits(yaw) ? one : zero;
      c.m3_side = c.m3_side ? 0 : 1;
      c.m3_w_vel = zero;
    }
    float t;
    if (pitch > F(0x42340000))
      t = sat((pitch - F(0x42340000)) * k45);
    else if (pitch > zero)
      t = sat(pitch * k45);
    else if (pitch > F(0xc2340000))
      t = sat((pitch - F(0xc2340000)) * k45);
    else
      t = sat((pitch - F(0xc2b40000)) * k45);
    dir = Slerp(g.pose[0], g.pose[1], t);
  }

  float w = SpringStep(c.m3_w, one, &c.m3_w_vel, F(0xc0800000), F(0xc1200000), F(0x406a3d71), dt);
  w = F(0x3f7eb852) < w ? one : w;
  c.m3_w = w;
  if (c.m3_first || w >= one) {
    c.m3_first = 0;
    c.m3_dir = dir;
    c.m3_w_vel = zero;
    c.m3_w = one;
  } else {
    dir = Slerp(c.m3_dir, dir, w);
  }

  float tgt = one, c1 = F(0xc0800000), c2 = F(0xc1200000), rate = F(0x406a3d71);
  if (g.stand) {
    if (c.m3_5c) c.m3_58 = zero;
    tgt = F(0x3fd9999a);
    c1 = F(0xc0400000);
    c2 = F(0xc1400000);
    rate = F(0x40200000);
  } else if (!c.m3_5c) {
    c.m3_58 = zero;
  }
  c.m3_5c = g.stand ? 0 : 1;
  const float w2 = SpringStep(c.m3_54, tgt, &c.m3_58, c1, c2, rate, dt);
  c.m3_54 = w2;
  CamBlock& blk = c.mode_blocks[0];
  for (int i = 0; i < 3; i++) {
    blk.v[4 + 3 * i] = w2 * dir.x;
    blk.v[5 + 3 * i] = dir.y;
    blk.v[6 + 3 * i] = w2 * dir.z;
  }
}

void FollowController_LateUpdate(FollowController& c, float dt, const FollowLateGame& g, float& lens_fov,
                                 FollowCameraMover& mv) {
  if (c.mode == 5) {
    std::fprintf(stderr, "FollowController_LateUpdate: mode 5 module late update (+0xd00 vf 0x10) not ported\n");
    std::abort();
  }
  if (c.mode != 3) return;
  Mode3_LateUpdate(c, dt, g.view, g.m3);
  FollowController_Blend(c, 0.0f, false, g.query_blend, g.query_out);
  FollowController_Output(c, g.out_cam, lens_fov, mv);
}

}  // namespace msm2::camera
