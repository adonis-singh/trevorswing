#include "contact.h"

#include "../math/sse.h"
#include "arc.h"
#include "common.h"

namespace msm2 {

using detail::sqrt_ss;

namespace {

// 0x29ba760 GetPosition: translation row of the actor transform [[this+0x10]].
Vec3 ActorPosition(const SwingDriver& d) {
  const Vec4& t = (*static_cast<const Mat4* const*>(d.actor))->r[3];
  return {t.x, t.y, t.z};
}

}  // namespace

Vec3 Swing_ContactDamp(SwingDriver& d, SwingEnv& e, const Vec3& V, float dt) {
  Vec3 out = V;
  if (!e.mover->contact) return out;
  const Vec3 n = e.mover->contact_normal;
  Vec3 Vn = Proj(d.vel, n);
  Vec3 Vt = d.vel - Vn;
  float a = Len(Vn), b = Len(Vt);
  float an = fmax_sse(a - (a * 6.0f) * dt, 0.0f);
  float bn = fmax_sse(b - (a * 1.5f) * dt, 0.0f);
  out = SetLen(Vt, bn) + SetLen(Vn, an);
  Vec3 v = Norm(d.vel);
  float c = (n.y * v.y + n.x * v.x) + n.z * v.z;
  if (!(c >= -0.7f) && !d.impact_sent) {
    e.world->Impact(0.0f, a);
    d.impact_sent = 1;
  }
  return out;
}

Vec3 Swing_TangentVel(const SwingDriver& d, const SwingEnv& e, const Vec3& V, const Vec3& P, bool clampDown,
                      const Vec3* prevDir, const Vec3* pivot) {
  Vec3 tgt = Swing_WorldAttachA(d);
  if (pivot)
    tgt = *pivot;
  else if (d.loop && !d.loop_done && TimeInState(d, e) > 0.1f)
    tgt = d.locked_pivot;
  Vec3 draw = tgt - P;
  Vec3 dn = Norm(draw);
  Vec3 vn = Norm(V);

  float px = dn.z, pz = -dn.x;
  float m = fmax_sse(fmax_sse(fabs_bits(pz), 0.0f), fabs_bits(px));
  if (m > 0.0f) {
    float s = 1.0f / m;
    float a = s * pz, b = s * px;
    float k = 1.0f / sqrt_ss(a * a + b * b);
    px = k * b, pz = k * a;
  }

  float len = Len(V);
  float dv = (V.y * dn.y + V.x * dn.x) + dn.z * V.z;
  Vec3 vt = {V.x - dv * dn.x, V.y - dv * dn.y, V.z - dv * dn.z};
  float dp = vt.x * px + vt.z * pz;
  float prx = dp * px, prz = pz * dp;
  Vec3 r = {vt.x - prx, vt.y, vt.z - prz};
  float mp = fmax_sse(fmax_sse(fabs_bits(prz), 0.0f), fabs_bits(prx));
  float sp = 1.0f / mp;
  float zs = sp * prz, xs = sp * prx;
  float lp = 0.0f < mp ? sqrt_ss(zs * zs + xs * xs) * mp : 0.0f;
  float rl = sqrt_ss(fmax_sse(len * len - lp * lp, 0.0f));
  Vec3 sl = SetLen(r, rl);
  Vec3 res = {sl.x + prx, sl.y, sl.z + prz};

  float yx = V.x, yz = V.z;
  if (!(V.z * V.z + V.x * V.x >= 0.001f)) yx = d.stick_dir.x, yz = d.stick_dir.z;
  Vec3 out = FromYawPitch(Atan2(yx, yz), Atan2(res.y, Len2(res)), Len(V));

  float c = (vn.y * dn.y + vn.x * dn.x) + dn.z * vn.z;
  if (!(c >= -0.1f)) {
    float a = fabs_bits(c);
    float t = a >= 0.3f ? Sat((a - 0.3f) * 1.6666667f) * 0.39999998f + 0.6f
                        : 1.0f - Sat((a - 0.1f) * 4.9999995f) * 0.39999998f;
    out = Slerp(vt, out, t);
  }

  if (clampDown) {
    if (draw.y >= 0.0f) {
      if (out.y > 0.0f) {
        if (0.0f >= V.y) {
          Vec3 n = -out;
          if (!prevDir || (n.y * prevDir->y + n.x * prevDir->x) + n.z * prevDir->z > 0.0f) out = n;
        } else {
          out = Swing_TangentVel(d, e, {V.x, -V.y, V.z}, P, false, nullptr, pivot);
        }
      }
    } else {
      out = {0.0f, -fabs_bits(V.y), 0.0f};
    }
  }
  return out;
}

Vec3 Swing_ModeAndDamping(SwingDriver& d, SwingEnv& e, const Vec3& V, const Vec3& dir, const Vec3& A, float dt) {
  const Vec4& p0 = d.actor_xf.r[3];
  float arc = Swing_ArcAngles(Swing_WorldAttachB(d), {p0.x, p0.y, p0.z}, dir, false).arc;
  if (d.mode == 0) {
    if (arc > 90.0f) {
      d.mode = 1;
      d.upswing_reached = 1;
    }
  } else if (d.mode == 1) {
    bool timeUp = TimeInState(d, e) > 0.3f;
    bool late = arc > 190.0f;
    bool falling = 0.0f > V.y && arc > 105.0f;
    if (d.loop && !d.loop_done) {
      float sp = Len(V);
      float circ = Dist(A, ActorPosition(d)) * 6.2831855f;
      if (!(sp >= 0.1f) || (sp < 33.0f && circ / sp > 8.0f)) {
        e.proc->f2ed = 0;
        d.loop = 0;
      }
    }
    if (arc > 179.5f && d.loop) {
      float cap = fmin_sse(fmax_sse(d.hspeed_cap + 5.0f, 70.0f), fmax_sse(d.hspeed_cap, 80.0f));
      d.hspeed_cap = cap;
      d.hspeed_cap_full = cap;
      d.mode = 2;
    } else if (timeUp && (late || falling)) {
      d.mode = 3;
      e.trk->flags76e &= 0xef;
    }
  } else if (d.mode == 2) {
    if (arc > 0.0f && arc < 90.0f) {
      d.mode = 0;
      d.loop_done = 1;
      e.proc->f2ee = 1;
    }
  }
  if (d.loop && !d.loop_done) return V;

  float tgt = 0.0f;
  if (d.stick_mag > 0.01f && !(0.99f >= d.steer_enable)) {
    float hx = d.vel.x, hz = d.vel.z;
    float m = fmax_sse(fmax_sse(fabs_bits(hz), 0.0f), fabs_bits(hx));
    if (m > 0.0f) {
      float s = 1.0f / m;
      float x = s * hx, z = s * hz;
      float k = 1.0f / sqrt_ss(z * z + x * x);
      hx = k * x, hz = k * z;
    }
    if (!(hz * d.stick_dir.z + hx * d.stick_dir.x >= -0.707f)) {
      float k = d.mode == 3 ? fmax_sse(fabs_bits(90.0f - arc) * 0.022222223f, 0.0f)
                            : fmax_sse((arc - 80.0f) * 0.025f, 0.0f);
      tgt = fmin_sse(k, 1.0f) * d.stick_mag;
    }
  }
  d.pull_back = MoveTowards(d.pull_back, tgt, 5.0f, dt);
  float base = d.mode == 3 ? 0.02f : 0.0f;
  float k = d.pull_back >= 0.0001f ? (0.15f - base) * d.pull_back + base : 0.0f;
  float ex = 0.0f;
  if (d.mode == 3) {
    d.mode3_timer = dt + d.mode3_timer;
    float c = Sat(d.mode3_timer * 0.1f);
    ex = (sqrt_ss(c) * c) * 0.12f;
  }
  float r = fmin_sse(ex + k, 1.0f);
  if (!(r > 0.0001f)) return V;
  float len = Len(V);
  return SetLen(V, fmax_sse(len - (len * r) * dt, 0.0f));
}

}  // namespace msm2
