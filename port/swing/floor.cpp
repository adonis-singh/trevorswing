#include "floor.h"

#include "../math/sse.h"
#include "common.h"

namespace msm2 {

using detail::fneg_bits;
using detail::sqrt_ss;

float Swing_Gravity(const SwingDriver& d, const Vec3& U, float arc, float tilt, float lineLen) {
  const SwingMotionGravityParams& G = *d.gravity;
  float sp = Len(U);
  float el = NegElev(U) * -57.295776f;
  float r1 = Ramp(el, G.RisePitchAngleMin, G.RisePitchAngleMax);
  float r2 = Ramp(tilt, G.RiseTiltAngleMin, G.RiseTiltAngleMax);
  float r3 = Ramp(sp, G.RiseLowSpeedMin, G.RiseLowSpeedMax);
  float r4 = Ramp(sp, G.RiseHighSpeedMin, G.RiseHighSpeedMax);
  float lo0 = (G.RiseGravityLowMaxZero - G.RiseGravityLowMinZero) * r3 + G.RiseGravityLowMinZero;
  float hi0 = (G.RiseGravityHighMaxZero - G.RiseGravityHighMinZero) * r4 + G.RiseGravityHighMinZero;
  float b = fmax_sse(d.input, 0.0f);
  float lo1 = (G.RiseGravityLowMax - G.RiseGravityLowMin) * r3 + G.RiseGravityLowMin;
  float gA = (lo1 - lo0) * b + lo0;
  float hi1 = (G.RiseGravityHighMax - G.RiseGravityHighMin) * r4 + G.RiseGravityHighMin;
  float gB = (hi1 - hi0) * b + hi0;
  gA = gA + (G.RiseGravityLowTilt - gA) * r2;
  gB = (G.RiseGravityHighTilt - gB) * r2 + gB;
  float g = (gB - gA) * r1 + gA;
  if (d.mode == 2) return arc > 0.0f ? 0.0f : Sat((arc - -85.0f) * 0.025f) * -24.0f;
  if (0.0f > U.y)
    g = d.loop_done ? -24.0f : d.drag->FallGravity;
  else if (lineLen >= 16.0f)
    g = g * (Ramp(lineLen, G.RiseLineLengthMin, G.RiseLineLengthMax) * (G.RiseLineLengthScale - 1.0f) + 1.0f);
  else
    g = g - Ramp(lineLen, 8.0f, 16.0f) * (g + 35.0f);
  if (d.mode == 1) {
    float tr = fabs_bits(d.turn_ang_vel * 57.295776f);
    float m = tr >= 35.0f ? -8.0f - Ramp(tr, 35.0f, 65.0f) * 16.0f : Ramp(tr, 20.0f, 35.0f) * -8.0f;
    g = fmin_sse(m, g) * d.up_grav_scale;
  } else if (d.mode == 3) {
    g = G.GravityFallHold;
  }
  return g;
}

void Swing_FloorLift(SwingDriver& d, const SwingEnv& e, const Vec3& Pc, float arc, float h) {
  if (d.mode == 3) {
    d.lift_down = 0.0f;
    return;
  }
  float t = TimeInState(d, e);
  float k = fmin_sse(d.line_len, 20.0f) - Dist(Pc, Swing_WorldAttachA(d));
  float c = Sat(crt_cosf(fabs_bits(90.0f - arc) * 0.017453292f));
  float s1 = Sat((k - 1.0f) * 0.2f);
  float s2 = Sat((t - 0.1f) * 2.5f);
  d.lift_down = MoveTowards(d.lift_down, (c * s1) * (s2 * 4.0f), 12.0f, h);
}

void Swing_LookAhead(SwingDriver& d, const SwingEnv& e, Vec3& Pc, float h) {
  const float* s = d.col_s + 3;
  float s0 = s[0];
  float L = fmax_sse(s[-2], s[-1]);
  float R = fmax_sse(s[2], s[1]);
  float kt = Sat((TimeInState(d, e) - 0.25f) * 2.4390242f);
  const Vec3& V = d.vel;
  float m = fmax_sse(fmax_sse(fabs_bits(V.y), fabs_bits(V.z)), fabs_bits(V.x));
  float qy = V.y / m, qx = V.x / m, qz = V.z / m;
  float sp = 0.0f < m ? sqrt_ss((qy * qy + qx * qx) + qz * qz) * m : 0.0f;
  float gain = (Sat((d.assist - 0.1f) * 1.1111112f) * 0.65f + 0.35f) * ((Sat((sp - 4.0f) * 0.25f) - 1.0f) * kt + 1.0f);
  Vec3 tgt = {0.0f, 0.0f, 0.0f};
  float rate = 3.5f;
  if (!(s0 > 20.0f)) {
    float lim = s0 + 12.0f;
    bool left = L > lim, right = R > lim;
    if (left || right) {
      if (left && right) {
        Vec3 B = Swing_WorldAttachB(d);
        Vec3 n1 = Norm({B.x - Pc.x, 0.0f, B.z - Pc.z});
        Vec3 n2 = Norm({V.x, 0.0f, V.z});
        left = n1.x * n2.z - n2.x * n1.z > 0.0f;
      }
      float k2 = Sat((sp - 20.0f) * 0.1f);
      float f8 = k2 * 0.29999995f + 0.6f;
      float mag = (1.0f - Sat((s0 - 8.0f) * 0.083333336f)) * ((k2 * 0.75f + 1.0f) - f8) + f8;
      float a = fneg_bits(V.x), c = V.z;
      float mm = fmax_sse(fmax_sse(fabs_bits(a), 0.0f), fabs_bits(c));
      if (mm > 0.0f) {
        float inv = 1.0f / mm;
        float a1 = inv * a, c1 = inv * c;
        float k = 1.0f / sqrt_ss(a1 * a1 + c1 * c1);
        c = k * c1;
        a = k * a1;
      }
      float tx = c * mag, tz = a * mag;
      tgt = left ? Vec3{tx, 0.0f, tz} : Vec3{fneg_bits(tx), 0.0f, fneg_bits(tz)};
      rate = 16.0f;
    }
  }
  d.look_vel = MoveTowardsV(d.look_vel, tgt, rate, h);
  Pc.x = (h * d.look_vel.x) * gain + Pc.x;
  Pc.y = (h * d.look_vel.y) * gain + Pc.y;
  Pc.z = (h * d.look_vel.z) * gain + Pc.z;
}

Vec3 Swing_SpeedLimit(const SwingDriver& d, const SwingEnv& e, const Vec3& V, const Vec3& T, float lenS, float h) {
  float s = Len(V);
  float pe = NegElev(T);
  float lim = (d.hspeed_cap_full - d.hspeed_cap) * fmax_sse(d.input, 0.0f) + d.hspeed_cap;
  if (d.mode == 0) {
    if (!(pe > 1.4922565f)) lim = fmin_sse(d.hspeed_cap / fmax_sse(crt_cosf(pe), 0.001f), lim);
  } else if ((uint32_t)d.mode - 1u > 1u) {
    lim = d.hspeed_cap;
  }
  float cap = fmin_sse(Sat(lenS * 0.071428575f) * lim, d.speed->TerminalVelocityPureMax);
  Vec3 out = V;
  if (s > cap) {
    float k = Sat((TimeInState(d, e) - 0.1f) * 1.6666667f);
    float f = fmax_sse(s - (k * 30.0f + 20.0f) * h, cap) / s;
    out = {f * out.x, f * out.y, f * out.z};
  }
  float m = fmax_sse(fabs_bits(out.z), fabs_bits(out.x));
  float inv = 1.0f / m;
  float z = out.z * inv, x = out.x * inv;
  float hs = 0.0f < m ? sqrt_ss(z * z + x * x) * m : 0.0f;
  if (hs > d.hspeed_cap) {
    float f = d.hspeed_cap / hs;
    out = {out.x * f, f * out.y, out.z * f};
  }
  return out;
}

Vec3 Swing_SwingFloor(SwingDriver& d, const Vec3& V, const Vec3& P, const Vec3& Pc, const Vec3& piv, float tilt,
                      float arc, float h) {
  const Vec4* X = d.att_xf;
  const Vec3& a = d.attach_a;
  const Vec3& b = d.attach_b;
  float By = ((X[1].y * b.y + X[0].y * b.x) + X[2].y * b.z) + X[3].y;
  float off = d.floor_offset;
  float len = Dist(Pc, piv);
  float Ay = ((X[1].y * a.y + X[0].y * a.x) + X[2].y * a.z) + X[3].y;
  float bot = (Ay - d.line_len) - off;
  float F = d.floor_h == -1e30f ? bot : d.floor_h;
  float w = 1.0f - Sat((arc - 150.0f) * 0.05f);
  d.floor_h = F;
  if (d.loop) {
    bool reset;
    if (d.mode == 2) {
      w = 0.0f;
      reset = true;
    } else {
      if (d.mode == 0 && d.loop_done) w = fmin_sse(Ramp(arc, 10.0f, 30.0f), w);
      reset = !(w >= 0.0001f);
    }
    if (reset) {
      d.floor_h = bot;
      d.lift_down = 0.0f;
      d.floor_lift_v = 0.0f;
      d.push_up = 0.0f;
      F = bot;
    }
  }
  w = w * d.floor_weight;

  float tHit = 0.5f, tgt = bot;
  if (d.floor_valid) {
    float reach = fmin_sse(Dist(d.floor_point, piv) - fmax_sse(off - 0.5f, 0.0f), len);
    if (!(reach >= len - 0.001f) && !(d.floor_point.y >= By - 4.0f)) {
      tgt = d.floor_point.y + off;
      float dx = d.floor_point.x - P.x, dz = d.floor_point.z - P.z;
      float m = fmax_sse(fabs_bits(dz), fabs_bits(dx));
      float inv = 1.0f / m;
      float x = inv * dx, z = inv * dz;
      float l = 0.0f < m ? sqrt_ss(z * z + x * x) * m : 0.0f;
      tHit = l / (Len2(V) + 5.0f);
    }
  }
  if (tgt > F) {
    d.floor_h = tgt;
    d.floor_sink = 0.0f;
    F = tgt;
  } else if (!(tgt >= F - d.floor_offset)) {
    float k = Sat(((F - tgt) - 4.0f) * 0.083333336f);
    d.floor_sink = MoveTowards(d.floor_sink, k * 8.0f + 2.0f, k * 30.0f + 10.0f, h);
    d.floor_h = MoveTowards(d.floor_h, tgt, d.floor_sink, h);
    F = d.floor_h;
  }

  Vec3 out = Pc;
  if (F > fmax_sse(P.y, Pc.y)) {
    float na = 1.0f - Sat((tHit - 0.2f) * 5.0f);
    float gap0 = F - Pc.y;
    float bmin = tHit > 0.01f ? fmax_sse(gap0 / tHit, 0.0f) : 0.0f;
    float c = Sat((gap0 - 1.0f) * 0.8f);
    float up = fmin_sse(fmax_sse((c * na) * 4.0f + 1.0f, bmin), 5.0f);
    d.push_up = MoveTowards(d.push_up, up, 32.0f, h);
    float y = d.push_up * h + Pc.y;
    float rise = y - out.y;
    float gap = d.floor_h - Pc.y;
    if (!(rise >= gap)) {
      float hv = h * V.y;
      if (!(hv >= 0.0f)) y = y + fmin_sse(fabs_bits(hv), gap - rise);
    }
    float vy = (y - Pc.y) / h;
    if (!(vy > d.floor_lift_v)) vy = MoveTowards(d.floor_lift_v, vy, 30.0f, h);
    d.floor_lift_v = vy;
    out.y = (vy * h) * w + out.y;
  } else {
    float dy = Pc.y - P.y;
    bool decay = true;
    if (!(dy >= 0.0f)) {
      float lowTilt = crt_cosf(tilt * 0.017453292f) * len;
      Vec3 n = {piv.x - Pc.x, piv.y - Pc.y, piv.z - Pc.z};
      float m = fmax_sse(fmax_sse(fabs_bits(n.y), fabs_bits(n.z)), fabs_bits(n.x));
      if (m > 0.0f) {
        float inv = 1.0f / m;
        float x = inv * n.x, y = n.y * inv, z = inv * n.z;
        float k = 1.0f / sqrt_ss((y * y + x * x) + z * z);
        n = {k * x, k * y, k * z};
      }
      Vec3 nv = Norm(V);
      Vec3 ax = Norm({n.y * nv.z - n.z * nv.y, n.z * nv.x - n.x * nv.z, n.x * nv.y - n.y * nv.x});
      float m2 = fmax_sse(fabs_bits(ax.z), fabs_bits(ax.x));
      float inv2 = 1.0f / m2;
      float x2 = inv2 * ax.x, z2 = inv2 * ax.z;
      float l2 = 0.0f < m2 ? sqrt_ss(z2 * z2 + x2 * x2) * m2 : 0.0f;
      float low = fmax_sse(crt_cosf(fabs_bits(Atan2(ax.y, l2))) * len, lowTilt);
      float Fm = d.floor_h;
      float f15 = 1.0f - Sat(((Fm - Pc.y) / V.y - 0.1f) * 2.5f);
      float ady = fabs_bits(dy);
      if (Fm > piv.y - low) {
        float e1 = crt_expf((f15 * 4.5f - 11.0f) * h);
        float m1 = (1.0f - e1) * (P.y - Fm);
        float e2 = crt_expf((-25.0f - f15 * 25.0f) * h);
        float add = (ady - fmin_sse(m1, e2 * ady)) * w;
        out.y = add + out.y;
        d.floor_lift_v = add / h;
        decay = false;
      }
    }
    if (decay && fabs_bits(d.floor_lift_v) > 0.0001f) {
      float k = Sat((d.floor_lift_v - 5.0f) * 0.04f);
      float q = Sat(NegElev(V) * -2.291831f - 0.79999995f);
      float base = -1.3f - k * 5.95f;
      d.floor_lift_v = ExpDecay(d.floor_lift_v, 0.0f, base - (base + 7.25f) * q, h);
      out.y = (fabs_bits(d.floor_lift_v) * h) * w + out.y;
    }
    d.push_up = MoveTowards(d.push_up, 0.0f, 32.0f, h);
  }

  float ih = 1.0f / h;
  float v0 = Len({(Pc.x - P.x) * ih, (Pc.y - P.y) * ih, (Pc.z - P.z) * ih});
  float v1 = Len({(out.x - P.x) * ih, (out.y - P.y) * ih, (out.z - P.z) * ih});
  if (!(v1 >= v0)) {
    Vec3 n = Norm({V.x, 0.0f, V.z});
    float k = ((v0 - v1) * 0.75f) * h;
    out = {k * n.x + out.x, k * n.y + out.y, k * n.z + out.z};
  }
  return out;
}

}  // namespace msm2
