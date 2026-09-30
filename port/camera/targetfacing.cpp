// Camera2::FollowModifierTargetFacing vf 0x50 0x9ad3c0 with its target step 0x9ae260 (target types 0 and 1)
// and move step 0x9af8d0. Also used by FollowModifierFollower and FollowModifierTargetSettle.
#include <cstdio>
#include <cstdlib>

#include "camutil.h"
#include "msm2/camera.h"

namespace msm2::camera {
using namespace detail;
namespace {

const float kBig = F(0x7149f2ca), kEps = F(0x38d1b717), kD2R = F(0x3c8efa35);

bool IsNone(float v) { return !(v < kBig || v > kBig); }

[[noreturn]] void Unported(const char* what) {
  std::fprintf(stderr, "FollowModifierTargetFacing: unported path %s\n", what);
  std::abort();
}

// 0x9ad700: keeps a when the wrapped error b - a is inside the dead zone (neg for negative errors, pos
// otherwise), else returns b pulled back to the edge of the zone.
float DeadZone(float a, float b, float neg, float pos) {
  float d = WrapAngle(b - a);
  float lim = d < 0.0f ? neg : pos;
  float ad = fabs_bits(d);
  if (!(ad >= lim)) return a;
  float m = fmin_sse(ad, lim);
  return b - (0.0f <= d ? m : -m);
}

// 0x29ba570 (dl = 0): Component remove. Only the flags live in the modifier: bit 0 (active) cleared, bit 1
// (removed) set.
void Remove(FollowModTF& m) { m.comp_flags = (m.comp_flags & 0xfe) | 2; }

void Reset(FollowModTF& m, FollowModKind kind) {
  m.vel_yaw = m.vel_pitch = 0.0f;
  m.prev_yaw = m.prev_pitch = kBig;
  m.loading = 0;
  if (kind == FollowModKind::Follower) {
    auto& f = reinterpret_cast<FollowModFollower&>(m);
    f.roll_time = F(0x42c80000);
    f.roll_src = 0.0f;
    f.yaw_offset_vel = 0.0f;
  }
}

float Conv(float v) { return v >= 0.0f ? v * kD2R : v; }

// 0x9ae260 for target types 0 (Follower: direction stays zero) and 1 (TargetSettle: vel_dir).
bool Target(FollowModTF& m, FollowModCtx& ctx, const TargetFacingGame& g) {
  const float zero = 0.0f, one = F(0x3f800000);
  if (!ctx.camobj) return false;
  m.dir = Vec3{zero, zero, zero};
  m.fc8 = Vec3{zero, zero, zero};
  if (m.type == 1) {
    if (m.rotate_dir) m.vel_dir = Rotate(m.vel_dir, g.cam_q);
    m.dir = m.vel_dir;
  } else if (m.type != 0) {
    Unported("target type");
  }
  float w = one;
  if (!m.f1ba && m.weight_hi > zero) Unported("component weight");
  const Vec3& d = m.dir;
  bool nonzero = fabs_bits(d.x) > kEps || fabs_bits(d.y) > kEps || fabs_bits(d.z) > kEps;
  if (nonzero) {
    Mat3 inv = Inverse(ctx.out.basis);
    float lx = (d.x * inv.r[0].x + d.y * inv.r[1].x) + d.z * inv.r[2].x;
    float ly = (d.x * inv.r[0].y + d.y * inv.r[1].y) + d.z * inv.r[2].y;
    float lz = (d.x * inv.r[0].z + d.y * inv.r[1].z) + d.z * inv.r[2].z;
    m.yaw_target = Atan2(lx, lz) + m.yaw_bias;
    m.yaw_target = DeadZone(ctx.in.yaw, m.yaw_target, kD2R * m.yaw_dead_neg, kD2R * m.yaw_dead_pos);
    float hm = fmax_sse(fabs_bits(lz), fabs_bits(lx));
    float k = one / hm;
    float a = k * lz, b = k * lx;
    float hl = zero < hm ? sqrt_ss(a * a + b * b) * hm : zero;
    float p = -Atan2(ly, hl);
    if (fmax_sse(m.pitch_curve_lo, m.pitch_curve_hi) > kEps)
      p = crt_powf(Ramp(fabs_bits(p * F(0x42652ee0)), m.pitch_curve_lo, m.pitch_curve_hi), m.pitch_curve_exp) * p;
    m.pitch_target = p + m.pitch_bias;
    float pt = DeadZone(ctx.in.pitch, m.pitch_target, kD2R * m.pitch_dead_neg, kD2R * m.pitch_dead_pos);
    pt = fmin_sse(fmax_sse(m.pitch_lo, pt), m.pitch_hi);
    m.pitch_target = pt;
    pt = fmin_sse(fmax_sse(ctx.in.pitch_min, pt), ctx.in.pitch_max);
    m.pitch_target = pt;
    Vec3 n1 = Norm(m.dir), n2 = Norm(ctx.out.basis.r[1]);
    float cx = n1.y * n2.z - n2.y * n1.z;
    float cy = n1.z * n2.x - n2.z * n1.x;
    float cz = n2.y * n1.x - n1.y * n2.x;
    if (!((cy * cy + cx * cx) + cz * cz > F(0x2edbe6fe))) m.yaw_target = ctx.out.yaw;
    m.yaw_target = WrapAngle(WrapAngle(m.yaw_target - ctx.out.yaw) * w + ctx.out.yaw);
    m.pitch_target = (pt - ctx.out.pitch) * w + ctx.out.pitch;
  }
  if (w > zero) {
    float ya = Conv(m.yaw_acc), yd = Conv(m.yaw_dec), pa = Conv(m.pitch_acc), pd = Conv(m.pitch_dec);
    float yo = m.yaw_off, po = m.pitch_off;
    m.yaw_off_prev = yo;
    m.pitch_off_prev = po;
    float dt = ctx.out.dt, rate = m.off_rate;
    float sx = ctx.out.stick_x;
    if (fabs_bits(sx) > zero) {
      float c = fmin_sse(fmax_sse((dt * sx) * rate + yo, -m.yaw_off_max), m.yaw_off_max);
      m.yaw_off = ya >= zero ? AngleProfileStep(yo, c, &m.yaw_off_vel, ya, yd, rate, dt, zero, nullptr)
                             : AngleSpringStep(yo, c, &m.yaw_off_vel, ya, yd, rate, dt);
      po = m.pitch_off;
    } else {
      m.yaw_off_vel = zero;
    }
    float sy = ctx.out.stick_y;
    if (fabs_bits(sy) > zero) {
      float c = fmin_sse(fmax_sse((sy * dt) * rate + po, -m.pitch_off_max), m.pitch_off_max);
      po = pa >= zero ? AngleProfileStep(po, c, &m.pitch_off_vel, pa, pd, rate, dt, zero, nullptr)
                      : AngleSpringStep(po, c, &m.pitch_off_vel, pa, pd, rate, dt);
      m.pitch_off = po;
    } else {
      m.pitch_off_vel = zero;
    }
    float y = m.yaw_target + m.yaw_off;
    m.pitch_target = po + m.pitch_target;
    m.yaw_target = y;
  }
  m.weight = w;
  return w > zero;
}

// 0x9af8d0: out = in, then yaw/pitch move toward the targets (ProfileStep, or SpringStep for negative
// acc); without a target the angular speed decays. True when both are within tolerance / at rest.
bool Move(FollowModTF& m, FollowModCtx& ctx, uint32_t frame) {
  std::memcpy(&ctx.out, &ctx.in, 0x61);
  if (IsNone(m.yaw_target) && IsNone(m.pitch_target)) return true;
  const float zero = 0.0f;
  float ya = Conv(m.yaw_acc), yd = Conv(m.yaw_dec), pa = Conv(m.pitch_acc), pd = Conv(m.pitch_dec);
  float yv = kD2R * m.yaw_vmax, pv = kD2R * m.pitch_vmax, tol = kD2R * m.tolerance;
  bool new_frame = m.frame != frame;
  m.frame = frame;
  bool vend_type = (static_cast<uint32_t>(m.type - 3) <= 2 || m.type == 8);
  float dt = ctx.out.dt;
  bool pitch_done, yaw_done;
  float pt = m.pitch_target;
  if (!IsNone(pt)) {
    if (vend_type && new_frame) Unported("pitch end speed");
    float r = pa >= zero ? AngleProfileStep(ctx.out.pitch, pt, &m.vel_pitch, pa, pd, pv, dt, m.pitch_vend, nullptr)
                         : AngleSpringStep(ctx.out.pitch, pt, &m.vel_pitch, pa, pd, pv, dt);
    ctx.out.pitch = r;
    ctx.out.ty = m.vel_pitch;
    if (m.loading) {
      ctx.out.pitch = pt;
      ctx.out.ty = zero;
      r = pt;
    }
    pitch_done = tol > fabs_bits(WrapAngle(r - pt));
  } else {
    float v = pa >= zero ? MoveTowards(m.vel_pitch, zero, pd, dt) : ExpDecay(m.vel_pitch, zero, pd, dt);
    m.vel_pitch = v;
    ctx.out.pitch = WrapAngle(v * dt + ctx.out.pitch);
    ctx.out.ty = m.vel_pitch;
    pitch_done = !(fabs_bits(m.vel_pitch) >= kEps);
  }
  float yt = m.yaw_target;
  if (!IsNone(yt)) {
    if (vend_type && new_frame) Unported("yaw end speed");
    float r = ya >= zero ? AngleProfileStep(ctx.out.yaw, yt, &m.vel_yaw, ya, yd, yv, dt, m.yaw_vend, nullptr)
                         : AngleSpringStep(ctx.out.yaw, yt, &m.vel_yaw, ya, yd, yv, dt);
    ctx.out.yaw = r;
    ctx.out.tx = m.vel_yaw;
    if (m.loading) {
      ctx.out.yaw = yt;
      ctx.out.tx = zero;
      r = yt;
    }
    yaw_done = tol > fabs_bits(WrapAngle(r - yt));
  } else {
    float v = ya >= zero ? MoveTowards(m.vel_yaw, zero, yd, dt) : ExpDecay(m.vel_yaw, zero, yd, dt);
    m.vel_yaw = v;
    ctx.out.yaw = WrapAngle(v * ctx.out.dt + ctx.out.yaw);
    ctx.out.tx = m.vel_yaw;
    yaw_done = !(fabs_bits(m.vel_yaw) >= kEps);
  }
  return yaw_done && pitch_done;
}

}  // namespace

float AngleProfileStep(float x0, float x1, float* vel, float acc, float dec, float vmax, float dt, float vEnd,
                       float* outT) {
  float d = WrapAngle(x1 - x0);
  return WrapAngle(ProfileStep(0.0f, d, vel, acc, dec, vmax, dt, vEnd, outT) + x0);
}

float AngleSpringStep(float x0, float x1, float* vel, float c1, float c2, float maxRate, float dt) {
  float d = WrapAngle(x1 - x0);
  return WrapAngle(SpringStep(0.0f, d, vel, c1, c2, maxRate, dt) + x0);
}

bool FollowModifierTargetFacing_Update(FollowModTF& m, FollowModKind kind, FollowModCtx& ctx,
                                       const TargetFacingGame& g) {
  const float zero = 0.0f;
  if (m.timer > zero) {
    float dt = ctx.out.dt;
    if (m.timer > dt || !(dt >= zero)) {
      m.timer = m.timer - dt;
    } else {
      m.timer = zero;
      m.f1ba = 0;
    }
  }
  m.loading = m.loading || g.loading;
  float stick = fmax_sse(fabs_bits(ctx.out.stick_y), fabs_bits(ctx.out.stick_x));
  if (stick > kEps) {
    m.input_time = m.input_time + ctx.out.dt;
    if (m.destroy_on_input && m.input_time >= m.breakout_time) {
      Remove(m);
      if (!m.loading) {
        Reset(m, kind);
        return false;
      }
    } else if (!m.f1ba && !m.loading) {
      Reset(m, kind);
      return false;
    }
  } else {
    m.input_time = zero;
  }
  float t = static_cast<float>(g.time);
  if (!(fmax_sse(t - m.start_time, zero) >= m.min_active)) {
    Reset(m, kind);
    return false;
  }
  bool result = Target(m, ctx, g);
  if (!(kEps >= m.f180)) Unported("0x9b0010");
  bool moved = Move(m, ctx, g.frame);
  m.moved = moved;
  m.complete = moved;
  bool complete = false;
  if (moved) {
    float acc = m.complete_acc + ctx.out.dt;
    m.complete_acc = acc;
    complete = acc >= m.complete_time;
  }
  m.complete = complete;
  if (m.loading) ctx.out.flags |= 1;
  bool f1bc = m.f1bc;
  m.loading = 0;
  if (f1bc || (m.complete && m.destroy_on_complete)) {
    Remove(m);
    return false;
  }
  return result;
}

bool FollowModifierTargetSettle_Update(FollowModSettle& m, FollowModCtx& ctx, bool last, const TargetSettleGame& g) {
  (void)last;
  std::memcpy(&ctx.out, &ctx.in, 0x61);
  const float zero = 0.0f;
  float t = static_cast<float>(g.time);
  if (m.mode != 0) {
    bool moving = true;
    if (ctx.camobj) {
      float mt = Len(g.vel) > F(0x3c23d70a) ? fmax_sse(m.moving_time, zero) + ctx.out.dt : zero;
      m.moving_time = mt;
      moving = mt > F(0x3f000000);
    }
    bool turning = fmax_sse(fabs_bits(m.tf.vel_pitch), fabs_bits(m.tf.vel_yaw)) > kEps;
    if (m.mode == 1) {
      if (!moving) m.start = t;
    } else if (m.mode == 2) {
      if (!moving && !turning) m.start = t;
    }
  }
  float stick = fmax_sse(fabs_bits(ctx.out.stick_y), fabs_bits(ctx.out.stick_x));
  if (stick > kEps || !(t >= m.block_until)) {
    if (!(zero > m.delay) && !m.tf.f1ba) {
      m.tf.vel_yaw = m.tf.vel_pitch = zero;
      m.start = t;
    }
  }
  if (!(fmax_sse(t - m.start, zero) >= m.delay)) return false;
  FollowModifierTargetFacing_Update(m.tf, FollowModKind::TargetSettle, ctx, g.tf);
  return true;
}

}  // namespace msm2::camera
