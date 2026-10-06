// FollowController (HeroCameraManager +0x3a8) camera blocks: mode blend 0xf7e8c0, output blend 0xf7fe80 and the
// hand-off to the camera 0xf7be60 (lens FOV, mover offsets, pivot 0xf7c1c0).
#include <stdexcept>
#include <string>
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
    throw std::runtime_error("FollowController_OutBlend: override block path (0xf7ff40) not ported");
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
    throw std::runtime_error("FollowController_Blend: component release 0x29bd730 not ported");
  }
  FollowController_OutBlend(c, dt, snap, query_out);
}

namespace {

// 0xf7e4b0(c, false) as called when the pivot blend of modes 1 / 2 is done: pivot mode 0 with its default
// spring. It also sets pivot_vec (Norm(pivot) * camera matrix), which that caller overwrites at once.
void PivotFinish(FollowController& c) {
  c.pivot_mode = 0;
  c.pivot_gain = F(0xbfb33333);
  c.pivot_damp = F(0xc1f00000);
  c.pivot_rate = F(0x42b40000);
  c.pivot_reset = 0;
}

Mat3 Rot3(const Mat4& m) {
  return Mat3{{Vec3{m.r[0].x, m.r[0].y, m.r[0].z}, Vec3{m.r[1].x, m.r[1].y, m.r[1].z},
               Vec3{m.r[2].x, m.r[2].y, m.r[2].z}}};
}

}  // namespace

void FollowController_PivotVec(FollowController& c, float dt, bool snap, const PivotGame& g) {
  const float zero = 0.0f, one = F(0x3f800000);
  const Vec3& t = g.target;
  const int32_t pm = c.pivot_mode;
  if (pm == 0) {
    if (!snap && !c.pivot_reset) {
      Vec3 v = Norm(Rotate(c.pivot_vec, g.q));
      c.pivot_vec = RotToward(v, t, &c.pivot_vel, c.pivot_gain, c.pivot_damp, c.pivot_rate * F(0x3c8efa35), dt);
    } else {
      c.pivot_vel = zero;
      c.pivot_vec = t;
    }
    c.pivot_reset = 0;
    return;
  }
  c.pivot_vel = zero;
  if (pm == 1 || pm == 2) {
    float w = SpringStep(c.pivot_w, one, &c.pivot_w_vel, c.pivot_gain, c.pivot_damp, c.pivot_rate, dt);
    if (snap || w > F(0x3f7eb852)) {
      c.pivot_w = one;
      PivotFinish(c);
      c.pivot_vec = t;
    } else if (pm == 2) {
      c.pivot_w = w;
      const Mat3 inv = Inverse(Rot3(g.cam));
      const float h = c.blend.v[1];
      const Vec3 f = c.pivot_from;
      float x = ((t.x * inv.r[0].x + t.y * inv.r[1].x) + t.z * inv.r[2].x) * h;
      float y = ((t.x * inv.r[0].y + t.y * inv.r[1].y) + t.z * inv.r[2].y) * h;
      float z = ((t.x * inv.r[0].z + t.y * inv.r[1].z) + t.z * inv.r[2].z) * h;
      c.pivot_vec = Vec3{(x - f.x) * w + f.x, (y - f.y) * w + f.y, (z - f.z) * w + f.z};
    } else {
      c.pivot_w = w;
      if (c.pivot_from_follow) {
        const Vec3 &p = g.comp_pos, &a = g.comp_a, &b = g.comp_b;
        Vec3& f = c.pivot_from;
        f = Vec3{((p.x - a.x) - b.x) + f.x, ((p.y - a.y) - b.y) + f.y, ((p.z - a.z) - b.z) + f.z};
      }
      if (g.xform_live) c.pivot_from = g.xform;
      const Mat3 inv = Inverse(Rot3(g.cam));
      const Vec4 &P = g.cam.r[3], &r0 = g.cam.r[0];
      const float h = c.blend.v[1], s = c.blend.v[2];
      const Vec3 f = c.pivot_from;
      float x = ((((h * t.x + P.x) + s * r0.x) - f.x) * w + f.x) - P.x;
      float y = ((((h * t.y + P.y) + s * r0.y) - f.y) * w + f.y) - P.y;
      float z = ((((h * t.z + P.z) + s * r0.z) - f.z) * w + f.z) - P.z;
      c.pivot_vec = Vec3{(x * inv.r[0].x + y * inv.r[1].x) + z * inv.r[2].x,
                         (x * inv.r[0].y + y * inv.r[1].y) + z * inv.r[2].y,
                         (x * inv.r[0].z + y * inv.r[1].z) + z * inv.r[2].z};
    }
  } else if (pm == 5) {
    c.pivot_e18 = g.e18_xf;
    c.pivot_vec = FollowController_Pivot(c, g.out_cam);
  } else if (pm == 3) {
    c.pivot_vec = Rotate(c.pivot_vec, snap ? Quat{zero, zero, zero, one} : g.q);
  }
  c.pivot_reset = 0;
}

void FollowController_PivotUp(FollowController& c, const Vec3& up, bool b) {
  c.pivot_vec = Norm(up);
  c.pivot_mode = 3 + int32_t(b);
}

void FollowController_PivotPoint(FollowController& c, const Vec3& p, const Mat4& cam) {
  c.pivot_mode = 5;
  c.pivot_e18 = p;
  c.pivot_vec = FollowController_Pivot(c, cam);
}

void FollowController_PivotRelease(FollowController& c, const Mat4& cam, float gain, float damp, float rate) {
  c.pivot_from = FollowController_Pivot(c, cam);
  c.pivot_vec = c.pivot_from;
  c.pivot_gain = gain;
  c.pivot_damp = damp;
  c.pivot_rate = rate;
  c.pivot_w_vel = c.pivot_w = 0.0f;
  c.pivot_mode = 2;
}

void FollowController_PivotRelease(FollowController& c, const Mat4& cam) {
  FollowController_PivotRelease(c, cam, F(0xbfb33333), F(0xc1f00000), F(0x40400000));
}

void FollowController_PivotFromWorld(FollowController& c, const Mat4& cam, const Mat4& world, bool follow) {
  const Vec3 v = c.pivot_vec = FollowController_Pivot(c, cam);
  const Mat4& m = world;
  c.pivot_from = Vec3{((v.x * m.r[0].x + v.y * m.r[1].x) + v.z * m.r[2].x) + m.r[3].x,
                      ((v.x * m.r[0].y + v.y * m.r[1].y) + v.z * m.r[2].y) + m.r[3].y,
                      ((v.x * m.r[0].z + v.y * m.r[1].z) + v.z * m.r[2].z) + m.r[3].z};
  c.pivot_from_follow = follow;
  c.pivot_mode = 1;
  c.pivot_w_vel = c.pivot_w = 0.0f;
  c.pivot_gain = F(0xbfb33333);
  c.pivot_damp = F(0xc1f00000);
  c.pivot_rate = F(0x40400000);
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
    case 5: {
      Mat3 inv = Inverse(Mat3{{Vec3{cam.r[0].x, cam.r[0].y, cam.r[0].z}, Vec3{cam.r[1].x, cam.r[1].y, cam.r[1].z},
                               Vec3{cam.r[2].x, cam.r[2].y, cam.r[2].z}}});
      const float x = c.pivot_e18.x - cam.r[3].x, y = c.pivot_e18.y - cam.r[3].y, z = c.pivot_e18.z - cam.r[3].z;
      return Vec3{(y * inv.r[1].x + x * inv.r[0].x) + z * inv.r[2].x, (y * inv.r[1].y + x * inv.r[0].y) + z * inv.r[2].y,
                  (y * inv.r[1].z + x * inv.r[0].z) + z * inv.r[2].z};
    }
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
    case 0x18: case 0x19: case 0x1a: case 0x1b:
      return true;
    default:
      return false;
  }
}

// A mode module's config from the game inputs; the world leaves it null for modes it does not host.
const CamBlockConfig& cfg_of(const CamBlockConfig* cfg, const char* mode) {
  if (!cfg) throw std::runtime_error(std::string("FollowController_Update: no config for camera ") + mode);
  return *cfg;
}

// 0xf79c10: the aim context along the entity -> target direction (a live one retargeted, else a new
// "AimContextTraversalStrike" settle in override slot 0).
void ModeB_Aim(FollowController& c, const ModeBGame& g) {
  const sf x = sf(g.target_pos.x) - g.entity_pos.x, y = sf(g.target_pos.y) - g.entity_pos.y,
           z = sf(g.target_pos.z) - g.entity_pos.z;
  const float m = fmax_sse(fmax_sse(fabs_bits(float(z)), fabs_bits(float(y))), fabs_bits(float(x)));
  Vec3 dir{float(x), float(y), float(z)};
  if (m > 0.0f) {
    const sf k = sf(F(0x3f800000)) / m;
    const sf Y = k * y, Z = k * z, X = k * x;
    const sf s = sqrt_ss(float((Y * Y + X * X) + Z * Z));
    const sf r = sf(F(0x3f800000)) / s;
    dir = {float(r * X), float(r * Y), float(r * Z)};
  }
  if (c.mb_aim && g.calls->aimLive(c.mb_aim)) {
    g.calls->aimUpdate(c.mb_aim, dir, F(0xc0400000), F(0xc0400000), F(0x44340000));
    return;
  }
  CameraSettleDesc d{};
  d.dir = dir;
  d.acc = F(0xc0400000), d.dec = F(0xc0400000), d.vmax = F(0x44340000);  // -3, -3, 720
  d.tolerance = F(0x3f000000);                                           // 0.5
  d.yaw_off_max = 0.0f, d.pitch_off_max = 0.0f, d.off_rate = 0.0f;
  d.min_active = F(0xbf800000), d.delay = F(0xbf800000), d.timer = F(0xbf800000);
  d.flags = 0xa;
  d.mode = 0;
  c.mb_aim = g.calls->aimCreate(d);
}

}  // namespace

// 0xf798d0, mode 0xb module (ctrl+0xbf8): the strike camera's block from the config, mirrored to the hero's side of the
// camera -> target line and (timed) closing in, and the aim context.
void ModeB_Update(FollowController& c, float dt, bool active, const ModeBGame& g) {
  if (!active) return;
  if (!g.target) return;  // f79905: no target leaves the fresh flag
  c.mb_cam = g.cam;
  if (c.mb_fresh) {
    const float mx = c.mb_cam.r[3].x, mz = c.mb_cam.r[3].z;
    const float a = (g.hero_pos.x - mx) * (g.target_pos.z - mz);
    const float b = (g.hero_pos.z - mz) * (g.target_pos.x - mx);
    c.mb_sign = 0.0f <= a - b ? F(0x3f800000) : F(0xbf800000);
  }
  CamBlock& blk = c.mode_blocks[(0x20c - 0x170) / 0x34];
  blk = CamBlock_FromConfig(cfg_of(g.cfg, "mode 0xb (web strike)"), nullptr, 0.0f);
  blk.v[7] = c.mb_sign * blk.v[7];
  blk.v[10] = c.mb_sign * blk.v[10];
  blk.v[4] = c.mb_sign * blk.v[4];
  if (c.mb_timed) {
    float w = F(0x3f800000);
    if (c.mb_dur > 0.0f) w = fmin_sse(fmax_sse(c.mb_time / c.mb_dur, 0.0f), F(0x3f800000));
    const float k = (w * w) * F(0x40400000);
    blk.v[9] = blk.v[9] - k;
    blk.v[12] = blk.v[12] - k;
    blk.v[6] = blk.v[6] - k;
  }
  ModeB_Aim(c, g);
  if (c.mb_timed) c.mb_time = dt + c.mb_time;
  c.mb_fresh = 0;
}

namespace {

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
  b = CamBlock_FromConfig(cfg_of(g.m1_cfg, "mode 1"), nullptr, 0.0f);
  b.v[0] = b.v[0] + c.m1_fov_add;
  b.v[6] = fmin_sse(b.v[6] + c.m1_z_add, F(0xbf800000));
  c.m1_was_active = 1;
}

bool nonzero(const Vec3& v) {
  const float e = F(0x38d1b717);
  return fabs_bits(v.x) > e || fabs_bits(v.y) > e || fabs_bits(v.z) > e;
}

// 0xf7a640, mode 2 module (ctrl+0x458), active path.
void Mode2_Update(FollowController& c, float dt, bool snap, const Mode2Game& g) {
  const float zero = 0.0f, one = F(0x3f800000);
  Vec3 a = g.a_actor;
  if (nonzero(c.m2_a_local)) {
    if (!snap) c.m2_a_local = g.a_xf;
    a = c.m2_a_local;
  }
  Vec3 b = g.b_comp;
  if (nonzero(c.m2_b_local)) {
    if (!snap) c.m2_b_local = g.b_xf;
    b = c.m2_b_local;
  }
  c.m2_req = b;
  float up = zero;
  Vec3 hit;
  if (!(b.y >= F(0x3f400000)) && g.calls->upHit(c.m2_probe, a, b, hit) && hit.y - a.y < F(0x40000000)) up = one;

  const float fx = g.m1[6], fy = g.m1[7], fz = g.m1[8];
  const float m = fmax_sse(fabs_bits(fx), fabs_bits(fz));
  const float s = one / m;
  const float hx = s * fx, hz = s * fz;
  const float len = sqrt_ss(hz * hz + hx * hx) * m;
  const float pitch = -Atan2(fy, zero < m ? len : zero);
  const float d = (b.y * g.m2[4] + b.x * g.m2[3]) + b.z * g.m2[5];
  float down = zero;
  if (d > zero && pitch > zero) {
    const float r = fmin_sse(F(0x3fc90fdb) - crt_acosf(one), pitch) * F(0x3f22f983);
    down = fmin_sse(fmax_sse(r, zero), one);
  }
  if (g.cm_307 || c.m2_disable) {
    down = zero;
    up = zero;
  }
  if (c.m2_enable) {
    if (c.m2_active == 1 && !snap) {
      c.m2_w1 = SpringStep(c.m2_w1, up, &c.m2_w1_vel, F(0xbf800000), F(0xc2c80000), F(0x40000000), dt);
      c.m2_w2 = SpringStep(c.m2_w2, down, &c.m2_w2_vel, F(0xbf800000), F(0xc2c80000), F(0x40000000), dt);
    } else {
      c.m2_w1 = up;
      c.m2_w2 = down;
    }
  }
  CamBlock& blk = c.mode_blocks[(0x274 - 0x170) / 0x34];
  blk = CamBlock_FromConfig(cfg_of(g.cfg_a, "mode 2"), g.cfg_b, c.m2_w1);
  blk.v[1] = blk.v[1] * c.m2_w2 + blk.v[1];
  c.m2_probe = g.calls->upIssue(a, b);
  c.m2_active = 1;
  c.h_dd8 = g.h_dd8;
  c.dd8_keep = g.dd8_keep;
}

// 0xf71740: queries (host) and m6_dir turning toward m6_target, then the vf 0x80 matrix and the component flag.
void Mode6_Dir(FollowController& c, float dt, const Mode6Game& g) {
  c.m6_68 = g.v68;
  c.m6_74 = g.v74;
  c.m6_target = g.target;
  const float ang = AngleBetween(c.m6_dir, c.m6_target) * F(0x42652ee0);
  if (!c.m6_active) {
    c.m6_dir = c.m6_target;
    c.m6_dir_vel = 0.0f;
  } else if (ang > F(0x43070000)) {
    c.m6_dir = c.m6_target;
    c.m6_side_from = c.m6_side;
    c.m6_side_w = 0.0f;
    c.m6_side_w_vel = 0.0f;
  } else if (!(ang >= F(0x3dcccccd))) {
    c.m6_dir = c.m6_target;
    c.m6_dir_vel = 0.0f;
  } else {
    const float step = ProfileStep(0.0f, ang, &c.m6_dir_vel, F(0x44870000), F(0x44070000), F(0x44610000), dt, 0.0f,
                                   nullptr);
    const Vec3 t = c.m6_target, d = c.m6_dir;
    float x = t.z * d.y - t.y * d.z;
    float y = t.x * d.z - t.z * d.x;
    float z = t.y * d.x - t.x * d.y;
    Vec3 axis{x, y, z};
    const float m = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
    if (m > 0.0f) {
      const float s = F(0x3f800000) / m;
      y = s * y;
      z = s * z;
      x = s * x;
      const float inv = F(0x3f800000) / sqrt_ss((y * y + x * x) + z * z);
      axis = {inv * x, inv * y, inv * z};
    }
    c.m6_dir = Rotate(c.m6_dir, AxisAngle(axis, step * F(0x3c8efa35)));
  }
  c.m6_mat = g.mat;
  if (c.m6_active) {
    if (c.m6_e8 && !g.e8) {
      c.m6_dir = c.m6_target;
      c.m6_e8 = 0;
    }
  } else {
    c.m6_e8 = c.m6_ea ? 0 : g.e8;
  }
}

// 0xf71e50: side and sign springs, m6_scale.
void Mode6_Side(FollowController& c, float dt) {
  const float zero = 0.0f, one = F(0x3f800000);
  if (c.m6_eb) {
    c.m6_sign_vel = zero;
    c.m6_side_w_vel = zero;
    return;
  }
  float hz = c.m6_mat.r[2].z, hx = c.m6_mat.r[2].x;
  const float m = fmax_sse(fmax_sse(fabs_bits(hz), zero), fabs_bits(hx));
  if (m > zero) {
    const float s = one / m;
    hz = s * hz;
    hx = s * hx;
    const float inv = one / sqrt_ss(hz * hz + hx * hx);
    hx = inv * hx;
    hz = inv * hz;
  }
  c.m6_side_to = -(hz * c.m6_dir.z + hx * c.m6_dir.x);
  const float dot = (c.m6_68.y * c.m6_74.y + c.m6_74.x * c.m6_68.x) + c.m6_68.z * c.m6_74.z;
  const float thr = zero < c.m6_sign_to ? F(0x3c23d70a) : F(0xbc23d70a);
  c.m6_sign_to = dot < thr ? one : F(0xbf800000);
  if (c.m6_e8) {
    c.m6_side_to = F(0xbf800000);
    c.m6_sign_to = one;
    c.m6_side_w = one;
  } else if (c.m6_e9) {
    c.m6_side_from = c.m6_sign_to * c.m6_sign < zero ? -c.m6_side : c.m6_side;
    c.m6_sign = c.m6_sign_to;
    c.m6_side_w = zero;
  }
  c.m6_side_w = SpringStep(c.m6_side_w, one, &c.m6_side_w_vel, F(0xbfeccccd), F(0xc1100000), F(0x42340000), dt);
  c.m6_side = (c.m6_side_to - c.m6_side_from) * c.m6_side_w + c.m6_side_from;
  c.m6_sign = ProfileStep(c.m6_sign, c.m6_sign_to, &c.m6_sign_vel, F(0x42480000), F(0x41900000), F(0x41a00000), dt,
                          zero, nullptr);
  if (!c.m6_active) {
    c.m6_sign = c.m6_sign_to;
    c.m6_side = c.m6_side_to;
    c.m6_side_w = one;
  }
  c.m6_scale = c.m6_sign * c.m6_side;
}

// 0xf71640, modes 6 / 7 module (ctrl+0x4c0), active path.
void Mode6_Update(FollowController& c, float dt, const Mode6Game& g) {
  Mode6_Dir(c, dt, g);
  Mode6_Side(c, dt);
  CamBlock& b = c.mode_blocks[(0x2a8 - 0x170) / 0x34];
  const CamBlockConfig* cfg = g.cfg[c.mode - 6];
  b = CamBlock_FromConfig(cfg_of(cfg, "mode 6 / 7"), cfg, 0.0f);
  b.v[4] = c.m6_scale * b.v[4];
  b.v[10] = c.m6_scale * b.v[10];
  b.v[7] = c.m6_scale * b.v[7];
  c.m6_e9 = c.m6_e8;
  c.m6_active = 1;
}

// 0xf71040: blends mode_blocks[4] toward the chosen config's block (0xf7b8b0 with no second config), the weight
// springing to 1 and restarting at 0 when the choice changes.
void ModeF_Update(FollowController& c, float dt, bool active, const ModeFGame& g) {
  const float one = F(0x3f800000);
  if (!active) {
    c.mf_idle = 1;
    return;
  }
  CamBlock b = CamBlock_FromConfig(cfg_of(g.cfg, "mode 0xf"), nullptr, 0.0f);
  if (c.mf_idle) {
    c.mf_w = one;
    c.mf_idle = 0;
  } else if (g.cfg_addr != c.mf_cfg) {
    c.mf_w = 0.0f;
  }
  float w = one;
  if (c.mf_w > F(0x3f7fbe77))
    c.mf_w_vel = 0.0f;
  else
    w = SpringStep(c.mf_w, one, &c.mf_w_vel, g.heavy ? F(0xbf800000) : F(0xbdcccccd), F(0xc0a00000),
                   g.heavy ? one : F(0x3f000000), dt);
  c.mf_w = w;
  CamBlock& d = c.mode_blocks[(0x240 - 0x170) / 0x34];
  for (int k : {0, 1, 2, 4, 5, 6, 7, 8, 9, 10, 11, 12}) d.v[k] = (b.v[k] - d.v[k]) * w + d.v[k];
  c.mf_cfg = g.cfg_addr;
}

}  // namespace

CamBlock CamBlock_Copy(const CamBlockConfig& s) {
  return {{s.fov, s.height, s.side, s.v3, s.off_level[0], s.off_level[1], s.off_level[2], s.off_neg[0], s.off_neg[1],
           s.off_neg[2], s.off_pos[0], s.off_pos[1], s.off_pos[2]}};
}

CamBlock CamBlock_FromConfig(const CamBlockConfig& a, const CamBlockConfig* b, float t) {
  const float w = fmin_sse(fmax_sse(t, 0.0f), F(0x3f800000));
  const CamBlock fa = CamBlock_Copy(a), fe = CamBlock_Copy(b ? *b : a);
  CamBlock out;
  // The down offsets (v[7..9]) blend from b's level offsets: 0xf7b8b0 drops b's +0x70 read and uses its +0x40 Vec3
  // there (with b null, b is a copy of a's block).
  for (int i = 0; i < 13; ++i) out.v[i] = (fe.v[uint32_t(i - 7) < 3 ? i - 3 : i] - fa.v[i]) * w + fa.v[i];
  return out;
}

// 0xf7a420 IssueUpCheck: the segment it hands to the ray query.
void Mode2_UpCheckSegment(const Vec3& a, const Vec3& b, Vec3& from, Vec3& to) {
  const float zero = 0.0f, one = F(0x3f800000), half = F(0x3f000000);
  if (!(fabs_bits(b.y) >= F(0x3f400000))) {
    float x = b.x, z = b.z;
    const float m = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), zero));
    if (m > zero) {
      const float s = one / m;
      const float sz = s * z, sx = s * x;
      const float r = one / sqrt_ss(sx * sx + sz * sz);
      z = sz * r;
      x = sx * r;
    }
    from = {x * half + a.x, a.y, z * half + a.z};
    to = {from.x, a.y + F(0x40000000), from.z};
    return;
  }
  from = {a.x, (zero <= b.y ? half : -half) + a.y, a.z};
  to = {a.x, a.y + F(0x40000000), a.z};
}

void FollowController_Update(FollowController& c, bool snap, const FollowControllerGame& g, FollowControllerOut& out) {
  const float zero = 0.0f, one = 1.0f;
  c.snap = snap || g.loading;
  float dt = g.time_scale > zero ? static_cast<float>(g.clock_dt) / g.time_scale : zero;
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
    throw std::runtime_error("FollowController_Update: need_handles (handle lookups 0xf7f043) not ported");
  }

  if (FollowController_ModeSelect(c, dt, g.hold, g.sel)) {
    c.blend_w = c.inited ? zero : one;
    CamBlock& b = c.mode_blocks[0];
    b = CamBlock_Copy(g.configs->config(c.cfg));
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
  if (!idle && other_module_mode(c.mode)) {
    throw std::runtime_error("FollowController_Update: module of mode " + std::to_string(c.mode) + " not ported");
  }
  if (c.m19_on) {
    throw std::runtime_error("FollowController_Update: inactive mode 0x19 module release (0xf7e040) not ported");
  }
  if (c.mode == 1 && !idle) Mode1_Update(c, dt, g);
  if (c.mode == 2 && !idle) {
    Mode2_Update(c, dt, c.snap, g.m2);
  } else {
    c.m2_w1 = 0;
    c.m2_w1_vel = 0;
    c.m2_w2 = 0;
    c.m2_w2_vel = 0;
    c.m2_active = 0;
  }
  SwingCam_Update(c.swingcam, dt, c.mode == 8 && !idle, c.snap, *g.swing_cfg, c.mode_blocks[(0x1d8 - 0x170) / 0x34],
                  g.swing, g.swing_world, out.swing);
  ModeB_Update(c, dt, c.mode == 0xb && !idle, g.mb);
  ModeF_Update(c, dt, c.mode == 0xf && !idle, g.mf);
  if (c.mode == 3 && !idle) {
    if (!c.m3_active) {
      c.m3_54 = g.m3.perch_ok ? F(0x3fd9999a) : one;
      c.m3_58 = zero;
      c.m3_5c = g.m3.perch_ok ? 0 : 1;
    }
    c.m3_active = 1;
    out.m3_volume = true;
    c.h_dd8 = g.m3.h_dd8;
    c.dd8_keep = g.m3.dd8_keep;
  } else {
    c.m3_active = 0;
  }
  c.m1a_active = 0;
  if (c.mode == 6 || c.mode == 7) {
    Mode6_Update(c, dt, g.m6);
  } else {
    c.m6_side_w = one;
    c.m6_active = 0;
  }
  if (c.mode == 0xf) dt = static_cast<float>(g.clock_ui);
  FollowController_PivotVec(c, dt, c.snap && !c.no_pivot_snap, g.pivot);
  FollowController_Blend(c, dt, c.snap, g.query_blend, g.query_out);
  c.snap = 0;
  c.no_pivot_snap = 0;

  if (!c.dd8_keep && c.h_dd8) {
    c.h_dd8 = 0;
    out.release_dd8 = true;
  }
  c.dd8_keep = 0;
}

void ModeB_SetTarget(FollowController& c, uint32_t target, bool resolves) {
  c.mb_target = target;
  c.mb_timed = 0;
  c.mb_time = 0.0f;
  c.mb_sign = F(0x3f800000);
  c.mb_fresh = resolves ? 1 : 0;
}

void ModeB_SetTimer(FollowController& c, float duration) {
  c.mb_dur = duration;
  c.mb_timed = 1;
  c.mb_time = 0.0f;
}

void ModeB_Release(FollowController& c, SwingCamCalls& calls) {
  if (c.mb_aim && calls.aimLive(c.mb_aim)) calls.aimRelease(c.mb_aim);
  c.mb_aim = 0;
  c.mb_target = 0;
}

}  // namespace msm2::camera
