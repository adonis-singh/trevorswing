// Camera2::FollowModifierFollower vf 0x50 0x9aa660 (velocity follow) with 0x9abdf0 (yaw offset) and 0x9ac0d0
// (velocity history). Ends in FollowModifierTargetFacing vf 0x50 0x9ad3c0.
#include "camutil.h"
#include "msm2/camera.h"

namespace msm2::camera {
using namespace detail;
namespace {

float Sign(float x) { return 0.0f <= x ? F(0x3f800000) : F(0xbf800000); }

// 0x9abdf0: yaw offset (deg) driven by roll_src, ProfileStep toward f*roll_gain*roll_src*0.33.
void YawOffset(FollowModFollower& m, const FollowModCtx& ctx, bool cmp_on) {
  const float zero = 0.0f, one = F(0x3f800000);
  bool held = false;
  float time;
  if ((m.roll_src < zero || m.roll_src > zero) && cmp_on) {
    held = true;
    m.roll_time = zero;
    time = zero;
  } else {
    m.roll_src = zero;
    m.roll_gain = zero;
    time = ctx.out.dt + m.roll_time;
    m.roll_time = time;
  }
  float acc = held ? F(0x43870000) : F(0x42b40000);
  float dec = held ? F(0x42960000) : F(0x428c0000);
  float vmax = held ? F(0x42960000) : F(0x42340000);
  float a = m.roll_src;
  float f = fmin_sse(fmax_sse((fabs_bits(a) - F(0x41000000)) * F(0x3d70f0f1), zero), one);
  float tgt = (f * m.roll_gain) * (a * F(0x3ea8f5c3));
  float v = m.yaw_offset_vel;
  if (fabs_bits(v) > F(0x3f000000) && Sign(tgt - m.yaw_offset) != Sign(v)) {
    m.yaw_offset_vel = zero;
    v = zero;
  }
  if (!held && Sign(v) != Sign(m.tf.vel_yaw)) {
    float k = fmin_sse(fmax_sse(time + time, zero), one);
    float p = m.yaw_offset;
    float q = ((fabs_bits(m.tf.vel_yaw) * k) * F(0x41652ee0)) * ctx.out.dt;
    float r = fmax_sse(fabs_bits(p) - q, zero);
    m.yaw_offset = zero <= p ? r : -r;
  }
  m.yaw_offset = ProfileStep(m.yaw_offset, tgt, &m.yaw_offset_vel, acc, dec, vmax, ctx.out.dt, zero, nullptr);
}

// 0x9ac0d0: pushes vel into the 32-entry ring (cleared when |vel| < speed_trigger) and averages the last three
// entries faster than speed_trigger.
Vec3 VelAverage(FollowModFollower& m, const Vec3& vel) {
  int i = (m.vel_idx + 1) % 32;
  m.vel_idx = i;
  m.vel_ring[i] = vel;
  if (!(Len(vel) >= m.speed_trigger)) {
    for (auto& e : m.vel_ring) e = Vec3{0.0f, 0.0f, 0.0f};
    m.vel_idx = -1;
  }
  int r = m.vel_idx;
  int cnt = 0;
  Vec3 s{0.0f, 0.0f, 0.0f};
  const Vec3& e0 = m.vel_ring[r < 0 ? r + 32 : r];
  if (Len(e0) > m.speed_trigger) {
    cnt = 1;
    s = e0;
  }
  for (int d = 1; d <= 2; d++) {
    int j = r - d;
    const Vec3& e = m.vel_ring[j < 0 ? j + 32 : j];
    if (Len(e) > m.speed_trigger) {
      cnt++;
      s = Vec3{e.x + s.x, e.y + s.y, e.z + s.z};
    }
  }
  float k = F(0x3f800000) / (cnt ? static_cast<float>(cnt) : F(0x3f800000));
  return Vec3{s.x * k, s.y * k, s.z * k};
}

Vec3 Reject(const Vec3& v, const Vec3& u) {
  float d = (v.y * u.y + v.x * u.x) + v.z * u.z;
  return Vec3{v.x - d * u.x, v.y - d * u.y, v.z - d * u.z};
}

Vec3 Local(const Mat3& b, const Vec3& n) {
  return Vec3{(b.r[0].y * n.y + b.r[0].x * n.x) + b.r[0].z * n.z,
              (b.r[1].y * n.y + b.r[1].x * n.x) + b.r[1].z * n.z,
              (b.r[2].y * n.y + n.x * b.r[2].x) + n.z * b.r[2].z};
}

}  // namespace

FollowerStep FollowModifierFollower_Prepare(FollowModFollower& m, FollowModCtx& ctx, bool last,
                                            const FollowerGame& g) {
  std::memcpy(&ctx.out, &ctx.in, 0x61);
  if (!m.enabled || g.state == 2 || !last) {
    m.tf.vel_yaw = m.tf.vel_pitch = 0.0f;
    return FollowerStep::Inactive;
  }
  const float zero = 0.0f, one = F(0x3f800000), eps = F(0x38d1b717);
  float stick = fmax_sse(fabs_bits(ctx.out.stick_y), fabs_bits(ctx.out.stick_x));
  float t = static_cast<float>(g.time);
  bool input = false;
  if (stick > eps || !(t >= m.block_until)) {
    m.input_time = t;
    input = true;
    m.tf.yaw_acc = zero;
    m.tf.pitch_acc = zero;
    m.tf.vel_yaw = m.tf.vel_pitch = zero;
  }
  m.input_time = fmax_sse(m.block_until, m.input_time);
  YawOffset(m, ctx, g.cmp_on);
  Vec3 avg = VelAverage(m, g.vel);
  if (m.resume_time > eps) {
    if (t >= m.resume_time) {
      if (!input && !(t - m.resume_time >= F(0x40000000))) m.input_time = t - m.post_input_delay;
      m.resume_time = zero;
    } else if (input) {
      m.resume_time = zero;
    } else {
      m.tf.vel_yaw = m.tf.vel_pitch = zero;
      return FollowerStep::Inactive;
    }
  }
  float speed = Len(avg);
  const Vec3& up = m.use_ctx_up ? ctx.out.basis.r[1] : g.up;
  float hlen = Len(Reject(avg, up));
  if (!(speed >= m.speed_trigger)) {
    m.tf.vel_yaw = m.tf.vel_pitch = zero;
    return FollowerStep::Inactive;
  }
  float since = fmax_sse(t - m.input_time, zero);
  if (!(since >= m.post_input_delay)) return FollowerStep::Inactive;
  float ramp = fmax_sse(Ramp(since, m.post_input_delay, m.post_input_delay + m.post_input_ramp), F(0x3a83126f));
  const float big = F(0x7149f2ca), deg = F(0x42652ee0);
  float yawdiff = zero;
  if (m.tf.yaw_target < big) yawdiff = fabs_bits(WrapAngle(ctx.out.yaw - m.tf.yaw_target)) * deg;
  float rate = m.follow_time >= eps ? one / m.follow_time : F(0x447a0000);
  float movediff = zero;
  if (hlen > fmax_sse(m.speed_trigger, F(0x3dcccccd))) {
    const Mat3& b = ctx.out.basis;
    float a1 = (avg.y * b.r[0].y + avg.x * b.r[0].x) + avg.z * b.r[0].z;
    float a2 = (avg.y * b.r[2].y + avg.x * b.r[2].x) + avg.z * b.r[2].z;
    movediff = fabs_bits(WrapAngle(ctx.out.yaw - Atan2(a1, a2))) * deg;
  }
  float p = Ramp(yawdiff, m.angle_min, m.angle_max);
  if (p >= m.follow_t) p = fmin_sse(rate * ctx.out.dt + m.follow_t, p);
  m.follow_t = p;
  float mid = Ramp(m.angle_mid, m.angle_min, m.angle_max);
  float spd, rt, dcl;
  if (p >= mid) {
    float f = Ramp(p, mid, one);
    m.tf.yaw_dec = ((m.accel_tab[2] - m.accel_tab[1]) * f + m.accel_tab[1]) * ramp;
    float r4 = (m.rate_tab[2] - m.rate_tab[1]) * f + m.rate_tab[1];
    spd = (m.speed_tab[2] - m.speed_tab[1]) * f + m.speed_tab[1];
    dcl = (m.decel_tab[2] - m.decel_tab[1]) * f + m.decel_tab[1];
    rt = r4 * ramp;
  } else {
    float f = Ramp(p, zero, mid);
    m.tf.yaw_dec = ((m.accel_tab[1] - m.accel_tab[0]) * f + m.accel_tab[0]) * ramp;
    rt = ((m.rate_tab[1] - m.rate_tab[0]) * f + m.rate_tab[0]) * ramp;
    spd = (m.speed_tab[1] - m.speed_tab[0]) * f + m.speed_tab[0];
    dcl = (m.decel_tab[1] - m.decel_tab[0]) * f + m.decel_tab[0];
  }
  m.rate = rt;
  m.tf.yaw_vmax = dcl * ramp;
  spd = spd * ramp;
  float mt = fmin_sse(MoveTowards(m.tf.yaw_acc, spd, rt, ctx.out.dt), spd);
  const float lo = F(0x3c23d70a);
  float s2 = fmax_sse(mt, lo), a3 = fmax_sse(m.tf.yaw_dec, lo), d3 = fmax_sse(m.tf.yaw_vmax, lo);
  m.tf.yaw_vmax = d3;
  m.tf.pitch_vmax = d3;
  m.tf.yaw_acc = s2;
  m.tf.pitch_acc = s2;
  m.tf.yaw_dec = a3;
  m.tf.pitch_dec = a3;
  m.tf.vel_dir = Norm(avg);
  float yaw_t = big;
  if (hlen >= m.speed_trigger * F(0x3f400000)) {
    const Vec3& u = m.use_ctx_up ? ctx.out.basis.r[1] : Vec3{g.cam.r[1].x, g.cam.r[1].y, g.cam.r[1].z};
    Vec3 td{g.tgt[0].x, g.tgt[0].y, g.tgt[0].z};
    Vec3 T{g.tgt[1].x, g.tgt[1].y, g.tgt[1].z};
    Vec3 P{g.cam.r[3].x, g.cam.r[3].y, g.cam.r[3].z};
    Vec3 f = Norm(Reject(td, u));
    Vec3 e{P.x - T.x, P.y - T.y, P.z - T.z};
    float de = (e.y * u.y + e.x * u.x) + e.z * u.z;
    float ff = (f.x * f.x + f.y * f.y) + f.z * f.z;
    Vec3 q{e.x - de * u.x, e.y - de * u.y, e.z - de * u.z};
    float num = (q.y * f.y + q.x * f.x) + q.z * f.z;
    float s = F(0x26901d7d) < fabs_bits(ff) ? num / ff : zero;
    Vec3 C{s * f.x + T.x, s * f.y + T.y, s * f.z + T.z};
    Vec3 n1 = Norm(Reject(Vec3{C.x - T.x, C.y - T.y, C.z - T.z}, u));
    float dt = ctx.out.dt, L = m.lookahead_linear;
    Vec3 k2{(dt * avg.x + C.x) - T.x, (dt * avg.y + C.y) - T.y, (dt * avg.z + C.z) - T.z};
    Vec3 n2 = Norm(Reject(k2, u));
    Vec3 k3{(L * avg.x + C.x) - T.x, (L * avg.y + C.y) - T.y, (L * avg.z + C.z) - T.z};
    Vec3 n3 = Norm(Reject(k3, u));
    const Mat3& b = ctx.out.basis;
    Vec3 l1 = Local(b, n1), l2 = Local(b, n2), l3 = Local(b, n3);
    float ang1 = AngleBetween(l1, l2);
    float c1 = l2.x * l1.z - l2.z * l1.x;
    float w1 = ang1 / ctx.out.dt;
    float ang2 = AngleBetween(l1, l3);
    float s1 = w1 * m.lookahead_angular;
    float y1 = WrapAngle((zero <= c1 ? s1 : -s1) + ctx.out.yaw);
    float c2 = l3.x * l1.z - l3.z * l1.x;
    float y2 = WrapAngle((zero <= c2 ? one : F(0xbf800000)) * ang2 + ctx.out.yaw);
    float dd = WrapAngle(y2 - y1);
    float bl = (one - m.follow_t) * m.lookahead_blend + (one - m.lookahead_blend);
    float y3 = WrapAngle(dd * bl + y1);
    yaw_t = WrapAngle(y3 + m.yaw_offset * F(0x3c8efa35));
  }
  m.tf.yaw_target = yaw_t;
  float pv, plo, phi;
  bool override_pitch = m.pitch_override < big || m.pitch_override > big;
  if (override_pitch) {
    pv = m.pitch_override;
    phi = fmax_sse(m.pitch_hi, pv);
    plo = fmin_sse(pv, m.pitch_lo);
  } else {
    pv = m.default_pitch;
    phi = m.pitch_hi;
    plo = m.pitch_lo;
  }
  m.tf.pitch_target = fmin_sse(fmax_sse(pv * F(0x3c8efa35), plo), phi);
  const Vec3& r2 = ctx.out.basis.r[2];
  float hm = fmax_sse(fabs_bits(r2.x), fabs_bits(r2.z));
  float hk = one / hm;
  float ha = hk * r2.x, hb = hk * r2.z;
  float hl = zero < hm ? sqrt_ss(hb * hb + ha * ha) * hm : zero;
  float at = WrapAngle(Atan2(r2.y, hl) + m.tf.pitch_target);
  float dpd = WrapAngle(ctx.out.pitch - at) * deg;
  bool in_window = !(dpd >= m.pitch_window_up) && dpd > -m.pitch_window_down;
  float mx = fmax_sse(movediff, yawdiff);
  bool reverse = !(F(0x43340000) - mx >= m.min_reverse_angle);
  bool small = !(yawdiff >= m.min_yaw_diff);
  bool slow = !(fmax_sse(fabs_bits(m.tf.vel_yaw), fabs_bits(m.tf.vel_pitch)) >= m.max_turn_speed);
  bool settled = in_window && !override_pitch;
  if (reverse && settled && !override_pitch) {
    m.tf.yaw_acc = fmin_sse(m.speed_tab[2] * F(0x3f266666), m.tf.yaw_acc);
    m.tf.vel_yaw = m.tf.vel_pitch = zero;
    return FollowerStep::Inactive;
  }
  if (small && settled && slow) {
    m.tf.vel_yaw = m.tf.vel_pitch = zero;
    return FollowerStep::Inactive;
  }
  if (override_pitch) {
    if (m.speed_override < big || m.speed_override > big) m.tf.pitch_acc = m.speed_override;
    if (m.accel_override < big || m.accel_override > big) m.tf.pitch_dec = m.accel_override;
    if (m.decel_override < big || m.decel_override > big) m.tf.pitch_vmax = m.decel_override;
  }
  return FollowerStep::TargetFacing;
}

}  // namespace msm2::camera
