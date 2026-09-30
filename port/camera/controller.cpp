// FollowController (HeroCameraManager +0x3a8) camera blocks: mode blend 0xf7e8c0, output blend 0xf7fe80 and the
// hand-off to the camera 0xf7be60 (lens FOV, mover offsets, pivot 0xf7c1c0).
#include <cstdio>
#include <cstdlib>

#include "camutil.h"
#include "msm2/camera.h"

namespace msm2::camera {
using namespace detail;
namespace {

uint32_t block_off(int32_t mode) {
  switch (mode) {
    case 1: return 0x1a4;
    case 2: return 0x274;
    case 6:
    case 7: return 0x2a8;
    case 8: return 0x1d8;
    case 0xb: return 0x20c;
    case 0xf: return 0x240;
    case 0x18: return 0x378;
    case 0x19: return 0x2dc;
    case 0x1a: return 0x310;
    case 0x1b: return 0x3ac;
    case 0x1c: return 0x344;
    default: return 0x170;
  }
}

CamBlock lerp(const CamBlock& a, const CamBlock& b, float w) {
  CamBlock r;
  for (int i = 0; i < 13; i++) r.v[i] = (b.v[i] - a.v[i]) * w + a.v[i];
  return r;
}

void scale_offsets(CamBlock& b, const Vec3& s) {
  for (int i = 4; i < 13; i += 3) {
    b.v[i] = s.x * b.v[i];
    b.v[i + 1] = s.y * b.v[i + 1];
    b.v[i + 2] = s.z * b.v[i + 2];
  }
}

bool not_one(float w) {
  const float one = F(0x3f800000);
  return w < one || w > one;
}

// Weight springing toward 1 while the camera query holds and the weight is not 1, else snapped to 1.
float blend_weight(float& w, float& vel, float gain, float damp, float speed, float dt, bool snap, bool query) {
  const float one = F(0x3f800000);
  if (!snap && query && not_one(w)) {
    w = SpringStep(w, one, &vel, gain, damp, speed, dt);
  } else {
    vel = 0.0f;
    w = one;
  }
  return w;
}

}  // namespace

void FollowController_OutBlend(FollowController& c, float dt, bool snap, bool query) {
  float w = blend_weight(c.out_w, c.out_vel, c.out_gain, c.out_damp, c.out_speed, dt, snap, query);
  if (c.override) {
    std::fprintf(stderr, "FollowController_OutBlend: override block path (0xf7ff40) not ported\n");
    std::abort();
  }
  c.out_to = c.blend;
  if (!c.out_hold) c.out_from = c.blend;
  c.out = lerp(c.out_from, c.out_to, w);
  scale_offsets(c.out, c.off_scale);
}

void FollowController_Blend(FollowController& c, float dt, bool snap, bool query_blend, bool query_out) {
  if (c.frozen) return;
  float w = blend_weight(c.blend_w, c.blend_vel, c.blend_gain, c.blend_damp, c.blend_speed, dt, snap, query_blend);
  uint32_t off = block_off(c.mode);
  c.src = off;
  c.blend = lerp(c.from, c.mode_blocks[(off - 0x170) / 0x34], w);
  c.blend_raw = c.blend;
  scale_offsets(c.blend, c.off_scale);
  if (!not_one(c.blend_w) && c.h_dd4) {
    std::fprintf(stderr, "FollowController_Blend: component release 0x29bd730 not ported\n");
    std::abort();
  }
  FollowController_OutBlend(c, dt, snap, query_out);
}

void FollowController_PivotVec(FollowController& c, float dt, bool snap, const Quat& q, const Vec3& target) {
  if (c.pivot_mode != 0) {
    std::fprintf(stderr, "FollowController_PivotVec: pivot mode %d (0xf7f85c) not ported\n", c.pivot_mode);
    std::abort();
  }
  if (!snap && !c.pivot_reset) {
    Vec3 v = Norm(Rotate(c.pivot_vec, q));
    c.pivot_vec = RotToward(v, target, &c.pivot_vel, c.pivot_gain, c.pivot_damp, c.pivot_rate * F(0x3c8efa35), dt);
  } else {
    c.pivot_vel = 0.0f;
    c.pivot_vec = target;
  }
  c.pivot_reset = 0;
}

Vec3 FollowController_Pivot(const FollowController& c, const Mat4& cam) {
  const Vec3& v = c.pivot_vec;
  switch (c.pivot_mode) {
    case 0:
    case 3: {
      Mat3 inv = Inverse(Mat3{{Vec3{cam.r[0].x, cam.r[0].y, cam.r[0].z}, Vec3{cam.r[1].x, cam.r[1].y, cam.r[1].z},
                               Vec3{cam.r[2].x, cam.r[2].y, cam.r[2].z}}});
      float h = c.out.v[1];
      Vec3 o;
      o.y = ((v.x * inv.r[0].y + v.y * inv.r[1].y) + v.z * inv.r[2].y) * h;
      o.z = ((v.x * inv.r[0].z + v.y * inv.r[1].z) + v.z * inv.r[2].z) * h;
      o.x = ((v.x * inv.r[0].x + v.y * inv.r[1].x) + v.z * inv.r[2].x) * h + c.out.v[2];
      return o;
    }
    case 4: {
      float h = c.out.v[1];
      return Vec3{h * v.x, h * v.y, h * v.z};
    }
    case 5:
      std::fprintf(stderr, "FollowController_Pivot: mode 5 not ported\n");
      std::abort();
    case 6: {
      Mat3 inv = Inverse(Mat3{{Vec3{cam.r[0].x, cam.r[0].y, cam.r[0].z}, Vec3{cam.r[1].x, cam.r[1].y, cam.r[1].z},
                               Vec3{cam.r[2].x, cam.r[2].y, cam.r[2].z}}});
      return Vec3{(v.x * inv.r[0].x + v.y * inv.r[1].x) + v.z * inv.r[2].x,
                  (v.x * inv.r[0].y + v.y * inv.r[1].y) + v.z * inv.r[2].y,
                  (v.x * inv.r[0].z + v.y * inv.r[1].z) + v.z * inv.r[2].z};
    }
    default:
      return v;
  }
}

float FollowController_Output(const FollowController& c, const Mat4& cam, float& lens_fov, FollowCameraMover& mv) {
  Camera_SetFov(lens_fov, c.out.v[0] * F(0x3c8efa35));
  mv.off_level = Vec3{c.out.v[4], c.out.v[5], c.out.v[6]};
  mv.off_neg = Vec3{c.out.v[7], c.out.v[8], c.out.v[9]};
  mv.off_pos = Vec3{c.out.v[10], c.out.v[11], c.out.v[12]};
  mv.pivot_off = FollowController_Pivot(c, cam);
  return c.out.v[3];
}

}  // namespace msm2::camera
