#include "steer.h"

#include "../math/sse.h"
#include "arc.h"
#include "common.h"

namespace msm2 {
using detail::sqrt_ss;

namespace {

const Vec3& P0(const SwingDriver& d) { return reinterpret_cast<const Vec3&>(d.actor_xf.r[3]); }

// ucomiss followed by jne: unordered compares as equal.
bool eq_zf(float a, float b) { return !(a < b || a > b); }

// Inline robust length with m = vmaxss(vmaxss(|y|, |z|), |x|) (Len 0x4c1700 has vmaxss(vmaxss(|z|, |y|), |x|)).
float LenYZX(const Vec3& v) {
  float m = fmax_sse(fmax_sse(fabs_bits(v.y), fabs_bits(v.z)), fabs_bits(v.x));
  float s = 1.0f / m;
  float y = s * v.y, z = v.z * s, x = v.x * s;
  float r = sqrt_ss((y * y + x * x) + z * z) * m;
  return 0.0f < m ? r : 0.0f;
}

// Inline (x,z) robust length with m = vmaxss(|z|, |x|) (Len2 has vmaxss(|x|, |z|)).
float Len2ZX(const Vec3& v) {
  float m = fmax_sse(fabs_bits(v.z), fabs_bits(v.x));
  float s = 1.0f / m;
  float x = s * v.x, z = s * v.z;
  float r = sqrt_ss(x * x + z * z) * m;
  return 0.0f < m ? r : 0.0f;
}

// 0x1466c30 on the SwingCollider: number of steps k = 1..4 with s(0) >= 2k, at most 3.
int ColliderCount(float s0) {
  int n = 0;
  for (int k = 1; k <= 4; ++k) {
    if (!(s0 >= (float)k + (float)k)) break;
    n = k;
  }
  return n < 3 ? n : 3;
}

}  // namespace

Vec3 Swing_EngageBoost(SwingDriver& d, SwingEnv& e, const Vec3& V, const Vec3& T, float h) {
  if (d.boost_active == 0 || 0.0001f > d.engage) return V;
  float lim = d.boost_accel_tgt >= 0.1f ? (d.boost_speed * 1.5f) / d.boost_accel_tgt : 0.5f;
  if (d.mode != 0 && TimeInState(d, e) > lim) {
    d.boost_active = 0;
    return V;
  }
  float s = Len(V);
  if (V.y > 0.0f) s = Len2(V);
  if ((s > d.boost_speed && !(V.y >= 0.0f)) || !(0.2f >= d.pull_back)) {
    d.boost_active = 0;
    return V;
  }
  d.boost_accel = MoveTowards(d.boost_accel, d.boost_accel_tgt, d.boost_accel_rate, h);
  float add = fmin_sse(fmax_sse(d.boost_speed - s, 0.0f), d.boost_accel * h);
  return SetLen(T, add) + V;
}

Vec3 Swing_SteerToTangent(SwingDriver& d, const Vec3& V, const Vec3& T, const Vec3& A, float h) {
  float k = Sat((LenYZX(V) - 4.0f) * 0.25f);
  if (k < 0.0001f || 0.0001f > d.engage) {
    d.steer_timer = 0.0f;
    return V;
  }
  float hs = Len2ZX(V);
  float kh = Sat((hs - 25.0f) * 0.04f);
  d.steer_timer = (kh * 0.75f + 1.0f) * h + d.steer_timer;
  float kd = Sat((Dist(A, P0(d)) - 24.0f) * 0.083333336f);
  float f4 = (1.0f - kh) * kd;
  Vec3 Tn = Norm(T);
  float s = Len(V);
  float kp = Sat((fabs_bits(Atan2(Tn.y, Len2ZX(Tn)) * -57.295776f) - 35.0f) * 0.04f);
  float f3 = 1.0f - kp;
  float g3 = (1.0f - f4 * 0.39999998f) - (f3 * 0.19999999f - (f3 * f4) * 0.07999999f);
  float fwd = (A.z - P0(d).z) * V.z + (A.x - P0(d).x) * V.x;
  float kv = Sat((V.y - -15.0f) * 0.033333335f);
  float f2 = 1.0f - kv;
  bool ahead = fwd > 0.0f;
  float f8 = ahead ? (-3.0f - f2) * g3 : -1.5f;
  float kt = Sat((d.steer_timer - 0.25f) * 3.3333333f);
  Vec3 Vn = Norm(V);
  float c1 = ((((f2 + f2) - 10.0f) - f8) * kt + f8) * k;
  float c2 = fmin_sse(fmin_sse(kt, k), kv) * 8.0f - 15.0f;
  float rate = ((1.0f - g3) * kt + g3) * 6.981317f;
  Vec3 R = RotToward(Vn, Tn, &d.steer_ang_vel, c1, c2, rate, h * d.engage);
  float w = Sat(AngleBetween(Tn, Vn) * 1.4323944f - 0.125f);
  Vec3 Rn = Norm(R);
  float sp = (((Rn.x * V.x + Rn.y * V.y) + Rn.z * V.z) - s) * w + s;
  Vec3 out = SetLen(R, sp);
  if (d.mode == 0 && out.y > 0.0f && ahead) {
    float m = fmax_sse(fmax_sse(fabs_bits(out.z), 0.0f), fabs_bits(out.x));
    float r = 1.0f / m;
    float z = r * out.z, x = r * out.x;
    float l = sqrt_ss(z * z + x * x) * m;
    float L = fmin_sse(0.0f < m ? l : 0.0f, hs);
    float q = out.x * out.x + out.z * out.z;
    float sc = L / sqrt_ss(q);
    bool tiny = q < 1e-15f;
    out.x = tiny ? L : out.x * sc;
    out.z = tiny ? 0.0f : out.z * sc;
  }
  return out;
}

Vec3 Swing_PivotShift(SwingDriver& d, SwingEnv& e, const Vec3& A, const Vec3& P, const Vec3& U, const Vec3& N,
                      float h) {
  const HeroMomentumStage& m = e.trk->momentum;
  const HeroSwingConfig& S = *e.cfg;
  float b = fmax_sse(d.input, 0.0f);
  float t0 = m.TruePivotFactorStart, t1 = m.TruePivotFactorTrough, t2 = m.TruePivotFactorFinal;
  float a0 = (1.0f - t0) * S.ZeroInputPivotScaleStart + t0;
  a0 = (t0 - a0) * b + a0;
  float a1 = (1.0f - t1) * S.ZeroInputPivotScaleTrough + t1;
  a1 = (t1 - a1) * b + a1;
  float a2 = (1.0f - t2) * S.ZeroInputPivotScaleFinal + t2;
  a2 = (t2 - a2) * b + a2;
  float el = NegElev(U) * 57.295776f;
  float ae = fabs_bits(el);
  float sh = el > 0.0f ? (1.0f - Sat((ae - 5.0f) * 0.022222223f)) * (a1 - a0) + a0
                       : (a2 - a1) * Sat((ae - 20.0f) * 0.025f) + a1;
  if (d.mode == 3) sh = 0.0f;
  float cap = fmin_sse(sh * d.assist, d.pivot_w);
  float tr = fabs_bits(57.295776f * d.turn_ang_vel);
  float w = fmax_sse(
      cap - (Sat((d.pivot_timer - 0.4f) * 2.222222f) * h) * (Sat((tr - 45.0f) * 0.022222223f) * 0.6f), 0.0f);
  d.pivot_w = w;
  Vec3 D = A - P;
  float c = (D.y * N.y + D.x * N.x) + D.z * N.z;
  Vec3 proj = {(D.x - c * N.x) + P.x, (D.y - c * N.y) + P.y, (D.z - c * N.z) + P.z};
  if (d.pole != 0 && d.loop_done == 0) {
    const Vec3& L = d.locked_pivot;
    bool zero = eq_zf(0.0f, L.x) && eq_zf(0.0f, L.y) && eq_zf(0.0f, L.z);
    if (d.upswing_reached == 0 || zero) d.locked_pivot = proj;
    d.pivot_w = 1.0f;
    d.pivot_timer = 0.0f;
    return d.locked_pivot;
  }
  Vec3 out = {(proj.x - A.x) * w + A.x, (proj.y - A.y) * w + A.y, (proj.z - A.z) * w + A.z};
  d.pivot_timer = d.pivot_timer + h;
  if (d.pole != 0 && d.loop_done != 0) {
    float k = Sat((d.pivot_timer - 0.05f) * 0.6896551f);
    const Vec3& L = d.locked_pivot;
    out = {(out.x - L.x) * k + L.x, (out.y - L.y) * k + L.y, (out.z - L.z) * k + L.z};
  }
  return out;
}

void Swing_Steering(SwingDriver& d, SwingEnv& e, Vec3& V, const Vec3& P, float h) {
  float da = WrapPi(d.stick_angle - d.stick_ref) * 57.295776f;
  float t;
  if (da > 70.0f || !(d.stick_change >= 30.0f)) {
    d.steer_delay = 0.0f;
    d.steer_enable = 1.0f;
    t = 1.0f;
  } else if (d.steer_enable >= 1.0f) {
    t = d.steer_enable;
  } else {
    float old = d.steer_enable;
    float r1 = 1.0f - Ramp(d.stick_change, 30.0f, 60.0f);
    float r2 = fmax_sse(Ramp(da, 5.0f, 30.0f), d.flick);
    d.flick = r2;
    float r12 = r1 * r2;
    bool ramp = true;
    if (r2 >= 0.05f) {
      d.steer_delay = 0.0f;
    } else {
      d.steer_delay = d.steer_delay - ((((r1 + r2) * 4.0f) + r12 * 16.0f) + 1.0f) * h;
      ramp = !(d.steer_delay >= 0.0001f);
    }
    if (ramp) d.steer_enable = fmin_sse(((r12 * 34.0f + r2 * 8.5f) + (r1 * 6.0f + 1.5f)) * h + old, 1.0f);
    t = d.steer_enable;
  }
  Vec3 S = SlerpDir(d.steer_base, d.stick_dir, t);
  Vec3 Vh = {V.x, 0.0f, V.z};
  float m = fmax_sse(fmax_sse(fabs_bits(V.z), 0.0f), fabs_bits(V.x));
  if (m > 0.0f) {
    float r = 1.0f / m;
    float z = r * V.z, x = r * V.x;
    float k = 1.0f / sqrt_ss(z * z + x * x);
    Vh = {k * x, 0.0f, k * z};
  }
  if (d.pole != 0 && !(S.z * Vh.z + S.x * Vh.x >= 0.0f)) S = -S;
  bool right = S.x * Vh.z - S.z * Vh.x > 0.0f;
  if (!(0.99f >= d.steer_enable) && !(Vh.z * d.stick_dir.z + Vh.x * d.stick_dir.x >= -0.707f) && d.pole == 0)
    return;
  if (d.mode == 3 && 0.02f > d.stick_mag) return;
  float ang = AngleBetween(Vh, S);
  if (!(ang >= 0.0005f)) return;

  float a = Sat(ang * 0.95492965f);
  float fs = Sat((a - 0.33f) * 1.7543862f);
  if (d.first_step != 0) d.turn_ramp = (a * fs) * 0.4f;
  const SwingMotionTurnParams& C = *d.turn;
  d.turn_ramp = fmin_sse((a * h) * C.TurnRampSpeed + d.turn_ramp, a);
  float tt = d.turn_ramp;
  float rA = (C.TurnSpeedMinMax - C.TurnSpeedMinMin) * tt + C.TurnSpeedMinMin;
  float mA = (C.TurnSpeedMaxMax - C.TurnSpeedMaxMin) * tt + C.TurnSpeedMaxMin;
  float rB = (C.TurnGainMax - C.TurnGainMin) * tt + C.TurnGainMin;
  float mB = (C.TurnDampMax - C.TurnDampMin) * tt + C.TurnDampMin;
  float kc = Sat((fabs_bits(e.world->CameraTurn()) - 0.1f) * 1.6666667f);
  d.cam_turn = kc > d.cam_turn ? kc : MoveTowards(d.cam_turn, kc, 2.0f, h);
  float g = e.trk->momentum.TurnSpeedScale;
  float f13 = (1.0f - Sat(d.steer_enable * 1.5151515f)) * 0.22000003f + 1.0f;
  float c1 = (rB * (kc + 1.0f)) * f13;
  float c2 = ((1.0f - kc * 0.5f) * mB) / f13;
  c1 = c1 + ((g * c1) - c1) * 0.33f;
  c2 = c2 + ((c2 / g) - c2) * 0.33f;
  float kf = (kc * 0.25f + 1.0f) * f13;
  float tA = kf * (g * rA);
  float tB = kf * (g * mA);

  SwingArc arc = Swing_ArcAngles(Swing_WorldAttachB(d), P, d.tan_dir, false);
  float arcU = fmax_sse(arc.arc - 90.0f, 0.0f);
  float r17 = Ramp(arc.tilt, C.TurnSpeedTiltAngleMin, C.TurnSpeedTiltAngleMax);
  float tiltF = (1.0f - C.TurnSpeedTiltScale) * (1.0f - r17) + C.TurnSpeedTiltScale;
  float r18 = Ramp(arcU, C.TurnSpeedPitchMin, C.TurnSpeedPitchMax);
  float turn = (((tB - tA) * (1.0f - r18) + tA) * tiltF) * ((0.25f * d.assist + 0.75f) * d.engage);

  const float* cs = d.col_s + 3;
  float mx = 0.0f;
  for (int i = -2; i <= 2; ++i) mx = fmax_sse(cs[i], mx);
  float Ls = 0.0f, Rs = 0.0f;
  for (int i = 1; i <= 3; ++i) {
    Ls = Ls + fmax_sse(mx - cs[-i], 0.0f);
    Rs = Rs + fmax_sse(mx - cs[i], 0.0f);
  }
  static const float wt[4] = {3.0f, 1.0f, 0.5f, 0.25f};
  int n = ColliderCount(cs[0]);
  float W = 0.0f, acc = 0.0f;
  for (int j = 0; j < n; ++j) {
    W = W + wt[j];
    acc = acc + Sat((d.col_t[j + (right ? 0 : 4)] - 4.0f) * 0.125f) * wt[j];
  }
  float f22 = n > 0 && W >= 0.0001f ? acc / W : 0.0f;
  float f13b = (Sat((mx - 6.0f) * 0.1f) * Sat((right ? Ls : Rs) * 0.033333335f - 0.6f)) * 0.8f;
  float tgt = f22 * f13b + (1.0f - f13b);
  d.wall_scale = MoveTowards(d.wall_scale, tgt, d.wall_scale < tgt ? 8.0f : 9.0f, h);
  turn = d.wall_scale * turn;
  if (d.stick_mag > 0.01f) {
    float sm = d.stick_mag;
    float q = sm >= 0.7f ? Sat((sm - 0.7f) * 4.545454f) * 0.33999997f + 0.66f
                         : (Sat(sm * 1.4285715f) + 1.0f) * 0.33f;
    turn = turn * ((q - 1.0f) * Sat((fabs_bits(57.295776f * d.stick_angle) - 25.0f) * 0.04f) + 1.0f);
  }

  float sang = right ? ang : -ang;
  float turnR = turn * 0.017453292f;
  if (d.first_step != 0) {
    float rd = (sang / h) * 57.295776f;
    float r = Ramp(fabs_bits(rd), turn * 0.5f, turn * 1.25f);
    float v = fmin_sse(fabs_bits(((1.0f - r) * rd) * ((1.0f - fs) * 0.017453292f)), turnR);
    d.turn_ang_vel = 0.0f <= sang ? v : -v;
  }
  float na = SpringStep(sang, 0.0f, &d.turn_ang_vel, c1, c2, turnR, h);
  V = Rotate(V, AxisAngle({0.0f, 1.0f, 0.0f}, sang - na));
}

}  // namespace msm2
