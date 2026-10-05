// Override cameras of HeroCameraManager: the FollowModifierTargetSettle 0x105fa00 builds for a slot (Prius
// defaults 0x1a69f60 / 0x1a6a100, component init 0x9b03d0 over the FollowModifierTargetFacing init 0x9ad000), the
// FollowController forced mode 0xf7df50 / 0xf7bfc0, SwingCam's Z override 0xf745f0, and the camera re-aim of
// HeroStateWebZipLocal vf19 0x1394c10.
#include <cstring>

#include "camutil.h"
#include "msm2/camera.h"

namespace msm2::camera {
using namespace detail;
namespace {

const float kBig = F(0x7149f2ca), kEps = F(0x38d1b717), kD2R = F(0x3c8efa35), kR2D = F(0x42652ee0);

// The FollowModifierTargetFacingPrius fields the inits read, as 0x105fa00 fills them over the defaults.
struct Prius {
  int32_t priority = 10;    // +0x8
  int32_t type = 0;         // +0xc
  Vec3 dir{};               // +0x30
  uint32_t h40 = 0, h44 = 0;  // +0x40, +0x44
  int32_t bone = -1;        // +0x48
  float yaw_target = F(0x461c3c00), pitch_target = F(0x461c3c00);  // +0x4c, +0x50 (9999: none)
  float tolerance = 0, yaw_off_max = 0, pitch_off_max = 0, off_rate = F(0x41a00000);  // +0x54..+0x60
  float acc = F(0x41f00000), dec = F(0x41000000), vmax = F(0x41a00000);  // +0x64..+0x6c
  float min_active = 0, f180 = 0, breakout = 0, complete = 0, fade = 0;  // +0x70..+0x80
  uint8_t b84 = 1, destroy_on_input = 0, destroy_on_complete = 0, f1ba = 1;  // +0x84..+0x87
  uint8_t t8_align = 0;     // +0x88
  float delay = F(0xbf800000);  // +0xa8 (0x1a6a100)
  int32_t mode = 0;         // +0xac
};

// |v| < 1000 ? v : 1e30 (vcmpss lt / vblendvps; NaN gives 1e30).
float Target(float v) { return fabs_bits(v) < F(0x447a0000) ? v : kBig; }

// 0x9ad000 (after the base init 0x9a4720, whose priority 10 it overwrites).
void TargetFacingInit(FollowModTF& m, const Prius& p, double time) {
  const float zero = 0.0f, one = F(0x3f800000);
  m.vel_dir = p.dir;
  m.t8_off_far = p.dir;
  m.t8_near = m.t8_far = F(0xbf800000);
  m.t8_w_lo = m.t8_w_hi = m.yaw_bias = m.pitch_bias = zero;
  m.t8_handle = p.h40;
  std::memcpy(m.pad_58, &p.h44, 4);
  m.t8_bone = p.bone;
  m.type = p.type;
  m.priority = p.priority;
  m.yaw_target = Target(p.yaw_target);
  m.pitch_target = Target(p.pitch_target);
  m.tolerance = fmax_sse(p.tolerance, kEps);
  m.yaw_acc = m.pitch_acc = p.acc;
  m.yaw_dec = m.pitch_dec = p.dec;
  m.yaw_vmax = m.pitch_vmax = p.vmax;
  m.vel_yaw = m.vel_pitch = zero;
  m.min_active = p.min_active;
  m.start_time = static_cast<float>(time);
  m.pad_1b8[0] = p.b84 != 0;
  m.destroy_on_input = p.destroy_on_input != 0;
  m.destroy_on_complete = p.destroy_on_complete != 0;
  m.f1ba = p.f1ba != 0;
  m.weight_lo = m.weight_hi = m.timer = zero;
  std::memcpy(m.pad_178, &kBig, 4);
  std::memcpy(m.pad_178 + 4, &kBig, 4);
  m.f180 = p.f180;
  m.f1bc = m.loading = 0;
  m.input_time = zero;
  m.breakout_time = fmax_sse(p.breakout, zero);
  m.complete_acc = zero;
  m.complete = m.moved = 0;
  m.complete_time = fmax_sse(p.complete, zero);
  m.prev_yaw = m.prev_pitch = kBig;
  m.yaw_vend = m.pitch_vend = zero;
  m.frame = 0;
  m.fade_time = p.fade;
  m.t8_align = p.t8_align;
  m.pitch_lo = F(0xc0490fdb);
  m.pitch_hi = F(0x40490fdb);
  m.weight = zero;
  m.dir = m.fc8 = Vec3{zero, zero, zero};
  // +0x78..+0xb7: an identity matrix, +0xb8 = 0.
  std::memset(m.pad_78, 0, sizeof m.pad_78);
  for (int i = 0; i < 4; i++) std::memcpy(m.pad_78 + i * 0x14, &one, 4);
  m.rotate_dir = m.t8_keep_up = 0;
  m.use_vend = 1;
  m.pitch_curve_lo = zero;
  m.pitch_curve_hi = kEps;
  m.pitch_curve_exp = one;
  m.yaw_dead_pos = m.yaw_dead_neg = m.pitch_dead_neg = m.pitch_dead_pos = m.t8_ylo = zero;
  m.t8_yhi = kEps;
  m.yaw_off_prev = m.pitch_off_prev = zero;
  m.pitch_off_max = p.pitch_off_max * kD2R;
  m.yaw_off_max = p.yaw_off_max * kD2R;
  m.off_rate = p.off_rate * kD2R;
  m.yaw_off_vel = m.pitch_off_vel = m.yaw_off = m.pitch_off = zero;
}

}  // namespace

void FollowController_ForceMode(FollowController& c, int32_t mode, int slot) {
  c.mode_req[slot] = mode;
  c.forced_mode = -1;
  for (int32_t r : c.mode_req)
    if (r != -1) {
      c.forced_mode = r;
      return;
    }
}

void FollowController_ClearMode(FollowController& c, int slot) { FollowController_ForceMode(c, -1, slot); }

void FollowController_BlendSpring(FollowController& c, float gain, float damp, float speed) {
  c.e40 = {gain, damp, speed};
  c.e50 = 1;
}

void FollowController_PushBlock(FollowController& c, const CamBlock& b) {
  c.mode_blocks[9] = b;
  c.e68 = 1;
}

void FollowController_PopBlock(FollowController& c, float gain, float damp, float speed, float delay) {
  if (!c.e68) return;
  if (delay > 0.0f) {
    c.e58 = delay;
    c.e5c = {gain, damp, speed};
    return;
  }
  c.e40 = {gain, damp, speed};
  c.e68 = 0;
  c.e50 = 1;
}

void SwingCam_Init(SwingCam& m, float now) {
  uint8_t* b = reinterpret_cast<uint8_t*>(&m);
  auto u8 = [&](uint32_t o, uint8_t v) { b[o] = v; };
  auto u16 = [&](uint32_t o, uint16_t v) { std::memcpy(b + o, &v, 2); };
  auto u32 = [&](uint32_t o, uint32_t v) { std::memcpy(b + o, &v, 4); };
  auto u64 = [&](uint32_t o, uint64_t v) { std::memcpy(b + o, &v, 8); };
  u16(0x38, 0);
  u32(0x1d8, 0);
  for (uint32_t o : {0x1fcu, 0x214u, 0x21cu, 0x2b8u, 0x258u, 0x2b0u, 0x2f4u, 0x2c0u, 0x2d4u, 0x2e4u, 0x2ecu, 0x11cu,
                     0x224u, 0x284u})
    u64(o, 0);
  for (uint32_t o : {0x260u, 0x2fcu, 0xd0u, 0x1acu, 0x44u, 0x108u, 0x29cu}) u32(o, 0);
  for (uint32_t o : {0x22cu, 0x48u, 0x300u, 0x43u, 0x40u}) u8(o, 0);
  u16(0x1cc, 0);
  u16(0x3e, 0);
  u32(0x2dc, 0x7149f2ca);
  for (uint32_t o : {0x1d0u, 0x1d4u, 0x2acu, 0x1c8u, 0x1c4u, 0x1c0u}) u32(o, 0xbf800000);
  u64(0x148, 0x3f800000);
  for (uint32_t o : {0x1b0u, 0x1b4u, 0x1b8u, 0x270u, 0x1f0u}) u32(o, 0x3f800000);
  u32(0x1bc, 0x7149f2ca);
  u32(0x1a4, 0x7149f2ca);
  u8(0x1ce, 1);
  u64(0x27c, 0x3f800000);
  u32(0x1ec, 0x7149f2ca);
  u64(0x1f4, 0x3f800000);
  // StateValue_Set 0x3676910(+0x20, 0xff) on the constructor's 0xff value with the actor clock (flags bit 3).
  m.sub = 0xff;
  m.sub_prev = 0xff;
  m.sub_flags = uint8_t((m.sub_flags & 0xf9) | 9);
  m.sub_time = now;
  for (uint32_t o : {0x124u, 0x12cu, 0x134u, 0x13cu, 0x174u, 0x18cu, 0x168u}) u64(o, 0);
  for (uint32_t o : {0x144u, 0x15cu, 0x184u}) u32(o, 0);
  for (uint32_t o : {0x160u, 0x17cu, 0x194u, 0x19cu}) u64(o, 0x3f800000);
  u32(0x188, 0x3f800000);
  u32(0x170, 0x3f800000);
}

void SwingCam_SetZOverride(SwingCam& m, const float (&p)[8]) {
  m.ovr_flags |= 0x13;
  m.f230 = p[0];
  m.zo_delay = p[1];
  m.zo_gain = p[2];
  m.zo_damp = p[3];
  m.zo_speed = p[4];
  std::memcpy(m.f244, &p[5], 12);
  m.z_ovr = p[0];
  m.z_gain_ovr = p[5];
  m.z_damp_ovr = p[6];
  m.z_speed_ovr = p[7];
  m.zo_state = 0;
  m.zo_timer = 0.0f;
}

FollowModSettle FollowModifierTargetSettle_Create(const CameraSettleDesc& d, int slot, double time) {
  Prius p;
  p.priority = slot == 5 ? 9 : slot == 4 || slot == 1 ? 8 : slot == 3 ? 7 : slot == 2 ? 6 : 5;
  p.type = static_cast<int32_t>(d.flags & 1) + 1;
  p.dir = d.dir;
  p.acc = d.acc;
  p.dec = d.dec;
  p.vmax = d.vmax;
  p.tolerance = d.tolerance;
  p.yaw_off_max = d.yaw_off_max;
  p.pitch_off_max = d.pitch_off_max;
  p.off_rate = d.off_rate;
  p.min_active = d.min_active;
  p.b84 = (d.flags >> 3) & 1;
  p.destroy_on_input = (d.flags >> 2) & 1;
  p.destroy_on_complete = ~(d.flags >> 1) & 1;
  p.f1ba = ((d.flags >> 5) & 1) ^ 1;
  p.delay = d.delay;
  p.mode = d.mode;
  FollowModSettle s{};
  TargetFacingInit(s.tf, p, time);
  s.mode = p.mode;
  s.start = s.block_until = 0.0f;
  s.delay = p.delay;
  s.tf.min_active = 0.0f;
  s.moving_time = F(0x40000000);
  if (kEps < d.timer) {
    s.tf.f1ba = 1;
    s.tf.timer = d.timer;
  }
  if (d.flags & 0x40) s.tf.rotate_dir = 1;
  return s;
}

void FollowModifierTargetFacing_Retarget(FollowModTF& m, const Vec3& dir, float a, float b, float c) {
  m.vel_dir = dir;
  m.yaw_acc = m.pitch_acc = a;
  m.yaw_dec = m.pitch_dec = b;
  m.yaw_vmax = m.pitch_vmax = c;
}

WebZipReaimOut WebZip_CameraReaim(const WebZipReaimIn& in) {
  const float zero = 0.0f, one = F(0x3f800000);
  Vec3 dir = in.to_entity ? Norm(in.target - in.actor_pos) : in.dir;
  const Vec3 cf{in.camera.r[2].x, in.camera.r[2].y, in.camera.r[2].z};
  float x = dir.x, z = dir.z;
  const float m = fmax_sse(fabs_bits(x), fabs_bits(z));
  const float k = one / m;
  const float zk = z * k, xk = x * k;
  const float hl = zero < m ? sqrt_ss(zk * zk + xk * xk) * m : zero;
  if (!(hl >= F(0x3c23d70a))) {
    x = cf.x;
    z = cf.z;
  }
  const float a_cam = Atan2(cf.x, cf.z);
  const float p_cam = NegElev(cf);
  const float a_dir = Atan2(x, z);
  float p_tgt = in.default_pitch * kD2R;
  const float yaw_deg = fabs_bits(WrapAngle(a_dir - a_cam)) * kR2D;
  const bool yaw_big = yaw_deg > F(0x40a00000);
  bool pitch_big = fabs_bits(WrapAngle(p_tgt - p_cam)) * kR2D > F(0x40a00000);
  WebZipReaimOut o{};
  o.f310 = yaw_deg > F(0x43070000);
  if (in.swing_flag && pitch_big && !(yaw_deg >= F(0x42480000)) && kEps < in.sc_w) {
    p_tgt = in.sc_pitch * kD2R;
    // The original subtracts the SwingCam pitch in degrees from the camera pitch in radians.
    pitch_big = fabs_bits(WrapAngle(p_cam - in.sc_pitch)) * kR2D > F(0x42700000);
  }
  o.add = pitch_big || yaw_big;
  if (!o.add) return o;
  const Vec3 v = FromYawNegPitch(yaw_big ? a_dir : a_cam, pitch_big ? p_tgt : p_cam, one);
  const float s = fmax_sse(AngleBetween(cf, v) * F(0x3f22f983), F(0x3d4ccccd));
  CameraSettleDesc& d = o.desc;
  d.dir = v;
  d.acc = (in.f305 ? F(0x4428c000) : F(0x44610000)) * s;
  d.dec = (in.f305 ? F(0x43ac8000) : F(0x43e60000)) * s;
  d.vmax = (in.f305 ? F(0x447d2000) : F(0x44a8c000)) * s;
  d.tolerance = one;
  d.yaw_off_max = d.pitch_off_max = d.off_rate = zero;
  d.min_active = d.delay = d.timer = F(0xbf800000);
  d.flags = 0x4c;
  d.mode = 0;
  return o;
}

}  // namespace msm2::camera
