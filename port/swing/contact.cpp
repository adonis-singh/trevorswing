#include "contact.h"

#include "../math/sse.h"
#include "common.h"

namespace msm2 {

using detail::sqrt_ss;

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
  else if (d.pole && !d.loop_done && TimeInState(d, e) > 0.1f)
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

}  // namespace msm2
