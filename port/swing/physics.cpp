// 0x1334640 HeroStateSwingLocal::Physics. Notes: docs/re/swing-physics.md section 4.
#include "msm2/swing.h"

#include "arc.h"
#include "common.h"
#include "contact.h"
#include "floor.h"
#include "steer.h"

#include "../math/sse.h"

namespace msm2 {

namespace {

using detail::sqrt_ss;

// Inline Normalize with the first max taken as max(|y|, |z|) (0x1334edb, 0x1335adc).
Vec3 NormYZ(const Vec3& v) {
  float m = fmax_sse(fmax_sse(fabs_bits(v.y), fabs_bits(v.z)), fabs_bits(v.x));
  if (!(m > 0.0f)) return v;
  float s = 1.0f / m;
  float y = s * v.y, z = s * v.z, x = s * v.x;
  float k = 1.0f / sqrt_ss((y * y + x * x) + z * z);
  return {k * x, k * y, k * z};
}

// Inline |v.t| t with the sign of the first projection (0x133493e, 0x1335b39): t unit-ish direction.
Vec3 AbsProj(const Vec3& v, const Vec3& t) {
  float q = (t.y * t.y + t.x * t.x) + t.z * t.z;
  float dot = (t.x * v.x + t.y * v.y) + t.z * v.z;
  float s = 1e-15f < fabs_bits(q) ? dot / q : 0.0f;
  Vec3 w = {s * t.x, s * t.y, s * t.z};
  return ((w.y * t.y + w.x * t.x) + w.z * t.z) >= 0.0f ? w : -w;
}

}  // namespace

Vec3 Swing_Physics(SwingDriver& d, SwingEnv& e, float dt) {
  const Vec3 P0 = {d.actor_xf.r[3].x, d.actor_xf.r[3].y, d.actor_xf.r[3].z};
  d.prev_vel = d.vel;
  Vec3 A = Swing_WorldAttachA(d);
  Vec3 B = Swing_WorldAttachB(d);
  d.vel = Swing_ContactDamp(d, e, d.vel, dt);
  d.vel = Swing_ModeAndDamping(d, e, d.vel, d.prev_tan, A, dt);
  if (e.platforms) {
    Vec3 pv = e.world->PlatformVelocity(P0, d.vel);
    d.vel = {dt * pv.x + d.vel.x, dt * pv.y + d.vel.y, dt * pv.z + d.vel.z};
  }
  d.attach_a = Swing_LocalAttach(d, A);
  d.attach_b = Swing_LocalAttach(d, B);
  d.prev_tan = d.tan_dir;
  d.tan_dir = Norm(Swing_TangentVel(d, e, d.vel, P0, d.mode == 0, &d.prev_tan, nullptr));
  {
    // 0x133493e: q = (x*x + y*y) + z*z, dot = (t.y*V.y + t.x*V.x) + t.z*V.z
    const Vec3 t = d.tan_dir;
    float q = (t.x * t.x + t.y * t.y) + t.z * t.z;
    float s = 1e-15f < fabs_bits(q) ? ((t.y * d.vel.y + t.x * d.vel.x) + t.z * d.vel.z) / q : 0.0f;
    Vec3 w = {s * t.x, s * t.y, s * t.z};
    d.tan_vel = ((w.x * t.x + w.y * t.y) + w.z * t.z) >= 0.0f ? w : -w;
  }

  Vec3 hit;
  if (e.world->FloorPoint(A, &hit)) {
    d.floor_point = hit;
    d.floor_valid = 1;
  }
  float g = e.world->GroundHeight(A);
  if (!(g == -1e+30f || g != g)) {
    if (d.far_below != 0 || !(P0.y + 8.0f >= g)) {
      d.far_below = 1;
    } else {
      d.far_below = 0;
      if (d.floor_valid == 0 || g > d.floor_point.y) {
        d.floor_point = {P0.x, fmin_sse(B.y - 12.0f, g), P0.z};
        d.floor_valid = 1;
      }
    }
  }

  Vec3 P = P0, V = d.vel, T = d.tan_vel;
  const float h = dt * 0.25f;
  float t = TimeInState(d, e);
  for (int i = 0; i < 4; ++i) {
    t = t + h;
    {
      float a = d.engage_t0, b = d.engage_t1, w = b - a;
      float r;
      if (fabs_bits(w) > 0.0001f) r = fmin_sse(fmax_sse((t - a) / w, 0.0f), 1.0f);
      else if (!(t >= a)) r = 0.0f;
      else r = a < t ? 1.0f : 0.5f;
      d.engage = r;
    }
    float f240 = 0.72f - fmin_sse(fmax_sse(((TimeInState(d, e) + (float)i * h) - 0.33f) * 1.4925374f, 0.0f), 1.0f) * 0.72f;
    Vec3 Bw = Swing_WorldAttachB(d);
    const SwingArc sa = Swing_ArcAngles(Bw, P, T, false);
    const float tilt = sa.tilt, arc = sa.arc;
    V = Swing_EngageBoost(d, e, V, T, h);
    V = Swing_SteerToTangent(d, V, T, A, h);
    V = Swing_Drag(d, V, h);
    Swing_Steering(d, e, V, P, h);
    Vec3 TV = Swing_TangentVel(d, e, V, P, d.mode == 0, &T, &d.pivot);
    if (!(TimeInState(d, e) >= 0.1f) && Len2(TV) > 20.0f)
      TV = Swing_TangentVel(d, e, V, P, d.mode == 0, &T, &d.pivot);
    Vec3 Tn = NormYZ(TV);

    float qn = (Tn.y * Tn.y + Tn.x * Tn.x) + Tn.z * Tn.z;
    float inv = 1.0f / qn;
    bool qok = 1e-15f < fabs_bits(qn);
    float s0 = qok ? ((Tn.y * V.y + V.x * Tn.x) + V.z * Tn.z) * inv : 0.0f;
    Vec3 U0 = {s0 * Tn.x, s0 * Tn.y, s0 * Tn.z};
    float sgn0 = (U0.y * Tn.y + U0.x * Tn.x) + U0.z * Tn.z;
    Vec3 U = sgn0 >= 0.0f ? U0 : -U0;

    Vec3 Vn = NormYZ(V);
    Vec3 N = Norm({Vn.z, 0.0f, -Vn.x});
    Vec3 piv = Swing_PivotShift(d, e, A, P, U, N, h);
    d.pivot = piv;

    // Line: length and direction with divisions by the max component (0x133510e).
    Vec3 L = {piv.x - P.x, piv.y - P.y, piv.z - P.z};
    float m = fmax_sse(fabs_bits(L.x), fmax_sse(fabs_bits(L.z), fabs_bits(L.y)));
    float lx = L.x / m, ly = L.y / m;
    float r = sqrt_ss((ly * ly + lx * lx) + (L.z / m) * (L.z / m));
    float lineLen = 0.0f < m ? r * m : 0.0f;
    Vec3 Ln;
    if (m > 0.0f) {
      float k = 1.0f / r;
      Ln = {lx * k, ly * k, (L.z / m) * k};
    } else {
      Ln = L;
    }

    V.y = Swing_Gravity(d, U, arc, tilt, lineLen) * h + V.y;
    float s2 = qok ? (((V.y * Tn.y) + (Tn.x * V.x)) + (Tn.z * V.z)) * inv : 0.0f;
    Vec3 Ub0 = {s2 * Tn.x, s2 * Tn.y, s2 * Tn.z};
    if (!(sgn0 >= 0.0f)) Ub0 = -Ub0;
    const float eg = d.engage;
    Vec3 Ub = {Ub0.x * eg, Ub0.y * eg, eg * Ub0.z};
    Vec3 R = V - Ub;
    float ul = Len(Ub);
    float dLU = (Ln.x * Ub.x + Ln.y * Ub.y) + Ub.z * Ln.z;
    Vec3 Q = SetLen({Ub.x - dLU * Ln.x, Ub.y - dLU * Ln.y, Ub.z - dLU * Ln.z}, ul);
    float hul = h * ul;
    Vec3 Qn = Norm(Q);
    Vec3 c = {Qn.y * Ln.z - Qn.z * Ln.y, Qn.z * Ln.x - Qn.x * Ln.z, Qn.x * Ln.y - Qn.y * Ln.x};
    Quat q = AxisAngle(Norm(c), hul / lineLen);
    Q = Rotate(Q, q);
    T = Rotate(T, q);
    float reel = 0.0f;
    if (d.pole != 0 && (d.loop_done != 0 || d.mode == 2)) reel = d.loop_done == 0 ? 10.0f : 5.0f;
    Vec3 R2 = {R.x - (Ln.x * reel) * h, R.y - (Ln.y * reel) * h, R.z - (reel * Ln.z) * h};
    Vec3 rl = Rotate({-L.x, -L.y, -L.z}, q);
    Vec3 Prot = {piv.x + rl.x, piv.y + rl.y, piv.z + rl.z};
    Vec3 Pn = {R2.x * h + Prot.x, R2.y * h + Prot.y, R2.z * h + Prot.z};
    Vec3 D = {piv.x - Pn.x, piv.y - Pn.y, piv.z - Pn.z};
    float md = fmax_sse(fmax_sse(fabs_bits(D.z), fabs_bits(D.y)), fabs_bits(D.x));
    Vec3 Dn = Norm(D);
    float dDQ = (Dn.x * Q.x + Dn.y * Q.y) + Dn.z * Q.z;
    Q = SetLen({Q.x - dDQ * Dn.x, Q.y - dDQ * Dn.y, Q.z - dDQ * Dn.z}, ul);
    float dy = D.y / md, dx = D.x / md, dz = D.z / md;
    float dl = 0.0f < md ? sqrt_ss((dy * dy + dx * dx) + dz * dz) * md : 0.0f;
    float newLen = fmin_sse((dl - lineLen) * f240 + lineLen, dl);

    Vec3 Pc, Vc;
    float lenS;
    if (D.y >= 0.0f || d.mode != 0) {
      Vec3 sd = SetLen(D, newLen);
      Pc = {piv.x - sd.x, piv.y - sd.y, piv.z - sd.z};
      float invh = 1e-10f < fabs_bits(h) ? 1.0f / h : 0.0f;
      Vc = {(Pc.x - Prot.x) * invh, (Pc.y - Prot.y) * invh, (Pc.z - Prot.z) * invh};
      lenS = newLen;
      if (D.y > 0.0f) {
        float pcy = Pc.y;
        Swing_FloorLift(d, e, Pc, arc, h);
        Pc.y = pcy - h * d.lift_down;
      }
    } else {
      Pc = Pn;
      Vc = R2;
      lenS = dl;
    }
    Swing_LookAhead(d, e, Pc, h);
    V = Swing_SpeedLimit(d, e, {Vc.x + Q.x, Vc.y + Q.y, Vc.z + Q.z}, T, lenS, h);
    P = Swing_SwingFloor(d, V, P, Pc, piv, tilt, arc, h);
    TV = Swing_TangentVel(d, e, V, P, d.mode == 0, &T, &d.pivot);
    T = AbsProj(V, NormYZ(TV));
    d.first_step = 0;
  }
  d.vel = V;
  d.tan_vel = T;
  d.tan_dir = Norm(T);
  d.pivot_local = Swing_LocalAttach(d, d.pivot);
  Vec3 disp = {P.x - P0.x, P.y - P0.y, P.z - P0.z};
  if (e.platforms) disp = e.world->PlatformDisplacement(P0, disp);

  if (TimeInState(d, e) > 0.2f) {
    float a = d.vel.x, b = d.vel.z;
    if (d.pole != 0 && (!(d.arc >= 0.5f) || d.arc > 179.5f)) {
      if (!(b * d.actor_xf.r[2].z + a * d.actor_xf.r[2].x >= -0.707f)) a = -a, b = -b;
    }
    float el = NegElev(disp);
    float yaw = Atan2(a, b);
    float k = Len(disp) / dt;
    Vec3 dir = FromLenYawPitch(1.0f, yaw, -el);
    Vec3 hint = {k * dir.x, k * dir.y, k * dir.z};
    auto finite = [](float f) { return (__builtin_bit_cast(uint32_t, f) & 0x7f800000u) != 0x7f800000u; };
    if (finite(hint.x) && finite(hint.y) && finite(hint.z)) {
      e.camhint->dir = hint;
      e.camhint->set = 1;
    }
  }
  return disp;
}

}  // namespace msm2
