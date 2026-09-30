// FollowController (HeroCameraManager +0x3a8) camera blocks: mode blend 0xf7e8c0, output blend 0xf7fe80 and the
// hand-off to the camera 0xf7be60 (lens FOV, mover offsets, pivot 0xf7c1c0).
#include <array>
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

namespace {

// Module of each mode (0xf7ee30 jump table), as an offset in the controller; 0 = none.
uint64_t module_off(int32_t mode) {
  switch (mode) {
    case 1: return 0x878;
    case 2: return 0x458;
    case 3: return 0x3f8;
    case 5: return 0xd00;
    case 6:
    case 7: return 0x4c0;
    case 8: return 0x8f0;
    case 0xb: return 0xbf8;
    case 0xf: return 0xcc0;
    case 0x18: return 0xc80;
    case 0x19: return 0x5b0;
    case 0x1a: return 0x640;
    case 0x1b: return 0x8c0;
    default: return 0;
  }
}

// Modes whose module update gets active = true unless idle (the module list of 0xf7ee30; SwingCam and 6/7 excluded,
// the 6/7 module 0xf71640 is active in its modes even when idle).
bool other_module_mode(int32_t mode) {
  switch (mode) {
    case 2: case 3: case 0xb: case 0xf: case 0x18: case 0x19: case 0x1a: case 0x1b:
      return true;
    default:
      return false;
  }
}

// 0xf72ea0, mode 1 module (ctrl+0x878), active path.
void Mode1_Update(FollowController& c, float dt, const FollowControllerGame& g) {
  c.m1_h = g.m1_h;
  const float tgt = g.m1_target;
  c.m1_target = tgt;
  const bool up = tgt > c.m1_value;
  float v = SpringStep(c.m1_value, tgt, &c.m1_vel, up ? F(0xc0000000) : F(0xbf333333), up ? F(0xc1f00000) : F(0xc1a00000),
                       up ? F(0x40c00000) : F(0x40000000), dt);
  if (!c.m1_was_active) v = c.m1_target;
  c.m1_fov_add = v * F(0x41700000);
  c.m1_z_add = v * F(0x3fc00000);
  c.m1_value = v;
  CamBlock& b = c.mode_blocks[1];
  b = CamBlock_FromConfig(*g.m1_cfg, nullptr, 0.0f);
  b.v[0] = b.v[0] + c.m1_fov_add;
  b.v[6] = fmin_sse(b.v[6] + c.m1_z_add, F(0xbf800000));
  c.m1_was_active = 1;
}

}  // namespace

CamBlock CamBlock_FromConfig(const CamBlockConfig& a, const CamBlockConfig* b, float t) {
  const CamBlockConfig& e = b ? *b : a;
  const float w = fmin_sse(fmax_sse(t, 0.0f), F(0x3f800000));
  auto flat = [](const CamBlockConfig& s) {
    return std::array<float, 13>{s.fov,          s.height,     s.side,       s.v3,         s.off_level[0],
                                 s.off_level[1], s.off_level[2], s.off_neg[0], s.off_neg[1], s.off_neg[2],
                                 s.off_pos[0],   s.off_pos[1], s.off_pos[2]};
  };
  const std::array<float, 13> fa = flat(a), fe = flat(e);
  CamBlock out;
  for (int i = 0; i < 13; ++i) out.v[i] = (fe[i] - fa[i]) * w + fa[i];
  return out;
}

void FollowController_Update(FollowController& c, bool snap, const FollowControllerGame& g, FollowControllerOut& out) {
  const float zero = 0.0f, one = 1.0f;
  c.snap = snap || g.loading;
  const float dt = g.time_scale > zero ? static_cast<float>(g.clock_dt) / g.time_scale : zero;
  if (c.e68 && c.e58 > zero) {
    if (c.e58 > dt || !(dt >= zero)) {
      c.e58 = c.e58 - dt;
    } else {
      c.e40 = c.e5c;
      c.e68 = 0;
      c.e58 = F(0xbf800000);
      c.e50 = 1;
    }
  }
  if (c.pos_on) {
    if (snap || c.mode != c.pos_mode) {
      c.pos_on = 0;
    } else {
      float dx = g.pos.x - c.pos_ref.x, dz = g.pos.z - c.pos_ref.z;
      float m = fmax_sse(fabs_bits(dz), fabs_bits(dx));
      float s = one / m;
      float a = s * dx, b = s * dz;
      bool left;
      if (!(c.pos_radius >= zero)) {
        left = false;
      } else if (!(c.pos_radius > zero)) {
        left = true;
      } else {
        float len = sqrt_ss(b * b + a * a) * m;
        left = (zero < m ? len : zero) > c.pos_radius;
      }
      bool timed = false;
      if (c.pos_timer >= zero) {
        float t = fmax_sse(c.pos_timer - dt, zero);
        c.pos_timer = t;
        timed = t < F(0x38d1b717);
      }
      if (left || timed) c.pos_on = 0;
    }
  }
  if (c.need_handles) {
    std::fprintf(stderr, "FollowController_Update: need_handles (handle lookups 0xf7f043) not ported\n");
    std::abort();
  }

  const FollowModeSelect& s = g.sel;
  c.cfg = s.cfg;
  c.h_28 = s.h_28;
  c.mode = s.mode;
  c.z_scale = s.z_scale;
  c.height_add = s.height_add;
  c.eb0 = s.eb0;
  c.pos_on = s.pos_on;
  c.eb9 = s.eb9;
  c.ebb = s.ebb;
  c.ebd = s.ebd;
  if (s.changed) {
    c.blend_w = c.inited ? zero : one;
    CamBlock& b = c.mode_blocks[0];
    b = g.b170;
    if (g.dc8_live) {
      b.v[6] = b.v[6] * c.z_scale;
      b.v[9] = b.v[9] * c.z_scale;
      b.v[12] = b.v[12] * c.z_scale;
    }
    b.v[1] = c.height_add + b.v[1];
    c.from = c.inited ? c.blend_raw : b;
    c.inited = 1;
  }

  if (g.ovr.changed) {
    c.out_hold = g.ovr.out_hold;
    c.override = g.ovr.override_;
    c.h_override = g.ovr.h_override;
    c.out_w = zero;
    if (c.out_hold)
      c.out_from = c.out;
    else if (c.override)
      c.out_from = c.blend;
  }
  c.e50 = 0;
  c.e4c = one;
  c.module = module_off(c.mode);

  bool idle = g.q1ac && !c.snap;
  if ((!idle && other_module_mode(c.mode)) || c.mode == 6 || c.mode == 7) {
    std::fprintf(stderr, "FollowController_Update: module of mode 0x%x not ported\n", c.mode);
    std::abort();
  }
  if (c.m19_on) {
    std::fprintf(stderr, "FollowController_Update: inactive mode 0x19 module release (0xf7e040) not ported\n");
    std::abort();
  }
  if (c.mode == 1 && !idle) Mode1_Update(c, dt, g);
  c.m2_4ac[0] = 0;
  c.m2_4ac[1] = 0;
  c.m2_active = 0;
  SwingCam_Update(c.swingcam, dt, c.mode == 8 && !idle, c.snap, *g.swing_cfg, c.mode_blocks[(0x1d8 - 0x170) / 0x34],
                  g.swing, g.swing_world, out.swing);
  c.mf_idle = 1;
  c.m3_active = 0;
  c.m1a_active = 0;
  c.m6_58c = one;
  c.m6_active = 0;
  if (c.mode == 0xf) {
    std::fprintf(stderr, "FollowController_Update: mode 0xf clock dt not ported\n");
    std::abort();
  }
  FollowController_PivotVec(c, dt, c.snap && !c.no_pivot_snap, g.pivot_q, g.pivot_target);
  FollowController_Blend(c, dt, c.snap, g.query_blend, g.query_out);
  c.snap = 0;
  c.no_pivot_snap = 0;

  if (!c.dd8_keep && c.h_dd8) {
    c.h_dd8 = 0;
    out.release_dd8 = true;
  }
  c.dd8_keep = 0;
}

}  // namespace msm2::camera
