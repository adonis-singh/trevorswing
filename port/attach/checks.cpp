#include "../swing/arc.h"
#include "internal.h"

namespace msm2::attach::detail {
namespace {

// Wide-angle thresholds kept in .data (cosines of 60, 45, 15, 65, 5 and 55 degrees).
constexpr uint32_t kCos60 = 0x3effffff, kCos45 = 0x3f3504f3, kCos15 = 0x3f7746ea, kCos65 = 0x3ed8616b,
                   kCos5 = 0x3f7f069e, kCos55 = 0x3f12d5e8;

// sqrt(sum)*m with the 0 < m blend used by the inline robust lengths.
float scaled(float sum, float m) { return 0.0f < m ? sqrt_ss(sum) * m : 0.0f; }

}  // namespace

// WithinReach 0xf4b400: horizontal direction to the point against stick/ideal, then distance limit.
bool within_reach(Hunter& h, const Candidate& c) {
  const float dx = c.p[0] - h.hero[3][0];
  const float dz = c.p[2] - h.hero[3][2];
  const float dy = c.p[1] - h.hero[3][1];
  const float adx = fabs_bits(dx), adz = fabs_bits(dz);
  float ux = dx, uz = dz;
  float m0 = fmax_sse(fmax_sse(adz, 0.0f), adx);
  if (m0 > 0.0f) {
    float s = 1.0f / m0;
    float z = s * dz, x = s * dx;
    float k = 1.0f / sqrt_ss(z * z + x * x);
    ux = k * x, uz = k * z;
  }
  const Vec3& I = h.ideal;
  const Vec3& V = h.velDirH;
  float hl;
  {
    float m = fmax_sse(adx, adz);
    float s = 1.0f / m;
    float z = s * dz, x = s * dx;
    hl = scaled(z * z + x * x, m);
  }
  const float fwd = (dy * I.y + I.x * dx) + dz * I.z;
  const float sT = Sat((h.angTravelIdeal - 10.0f) * F(0x3cb60b61));
  const bool against = V.z * uz + ux * V.x <= 0.0f;
  const float sel = against ? F(kCos45) : F(kCos60);
  const float lo = Sat((fwd - 20.0f) * F(0x3d2aaaab)) * F(0x3e4ccccc) + F(0x3f19999a);
  const float sH = Sat((hl - 12.0f) * F(0x3d924925));
  const float a5 = (F(kCos65) - F(kCos15)) * sT + F(kCos15);
  const float align = fmax_sse(uz * h.stick.z + ux * h.stick.x, uz * I.z + I.x * ux);
  const float nvx = fneg_bits(V.x);
  const bool sideIdeal = sf(nvx) * I.z + sf(V.z) * I.x > sf(0.0f);
  const bool sidePoint = sf(V.z) * ux + sf(nvx) * uz > sf(0.0f);
  const float a3 = (F(kCos55) - F(kCos5)) * sT + F(kCos5);
  const float b = (a3 - a5) * sH + a5;
  const float thr = ((sideIdeal == sidePoint ? sel - lo : b - lo) * sT) + lo;
  if (!(align >= thr)) return false;
  const Vec3& S = h.stick;
  const Vec3& C = h.camFwd;
  const float dVS = fmax_sse((V.x * S.x + V.y * S.y) + V.z * S.z, 0.0f);
  const float dIC = fmax_sse((I.y * C.y + I.x * C.x) + I.z * C.z, 0.0f);
  const float sA = Sat((fmax_sse(align, 0.0f) - 0.5f) * F(0x400e38e4));
  const float sF = Sat((h.heightAboveFloor - 5.0f) * F(0x3e4ccccd));
  const float base = dVS * 4.0f + 24.0f;
  const float r = (h.cfg->NarrowSearchRadius - 45.0f) * sF + 5.0f;
  const float top = (((r * dIC) + 8.0f) * dVS) + 32.0f;
  const float lim = (top - base) * sA + base;
  return !(hl > lim);
}

// CheckAttach 0xf4ad80: 0 rejected, 1 too low for the swing, 2 too far off the travel line (fast
// straight travel), 3 accepted. Also used with `ceiling` for kCustomLineAttach anchors.
int check_attach(Hunter& h, Candidate& c, bool ceiling) {
  const float Hx = h.hero[3][0], Hy = h.hero[3][1], Hz = h.hero[3][2];
  const float dx = c.p[0] - Hx;
  const float dy = (c.p[1] - c.lift) - (1.0f + Hy);
  const float dz = c.p[2] - Hz;
  float hl;
  {
    float m = fmax_sse(fabs_bits(dz), fabs_bits(dx));
    float x = dx / m, z = dz / m;
    hl = scaled(z * z + x * x, m);
  }
  const float elev = Atan2(dy, hl) * F(0x42652ee0);
  const float r = (Sat((elev - 20.0f) * F(0x3d23d70a)) + 1.0f) * 5.0f;
  const bool far = ceiling || ((dx * dx + dy * dy) + dz * dz) > r * r;
  if (dy > F(0x42700106)) return 0;
  if (!(dy >= h.minDy)) return 0;
  if (hl > h.cfg->NarrowSearchRadius) return 0;
  if (!far) return 0;
  const Vec3& I = h.ideal;
  const Vec3& V = h.velDirH;
  Vec3 q{dx, dy, dz};
  if ((I.y * V.y + V.x * I.x) + I.z * V.z > F(0x3f59999a)) {
    const Vec3& P = h.velPerpH;
    const float s = (dy * P.y + dx * P.x) + dz * P.z;
    const float as = fabs_bits(s);
    const float lim = as >= 16.0f ? (Ramp(as, 16.0f, 25.0f) + 1.0f) * 10.0f : Ramp(as, F(0x4128f5c3), 16.0f) * 10.0f;
    if (lim > dy + h.heightAboveFloor) return 2;
    q = {dx - s * P.x, dy - s * P.y, dz - s * P.z};
  }
  float arc;
  {
    float m = fmax_sse(fmax_sse(fabs_bits(q.z), fabs_bits(q.y)), fabs_bits(q.x));
    float s = 1.0f / m;
    float x = s * q.x, y = q.y * s, z = q.z * s;
    float ne = NegElev(q);
    float a = ((90.0f - ne * F(0xc2652ee0)) + 65.0f) * F(0x3c8efa35);
    arc = 0.0f < m ? a * (sqrt_ss((y * y + x * x) + z * z) * m) : 0.0f;
  }
  const float speed = fmin_sse(Len(h.vel), 60.0f);
  const float time = speed > F(0x3c23d70a) ? arc / speed : F(0x7149f2ca);
  float thr = F(0x3f28f5c3);
  if (!ceiling) thr = Ramp(speed, 25.0f, 55.0f) * F(0x3eb33334) + 1.0f;
  if (!(time >= thr) && !(arc >= 35.0f)) return 0;
  const float base = h.flagC6 == 0 ? 12.0f : 8.0f;
  if (ceiling) {
    const float py = c.p[1];
    const float dyl = (py - c.lift) - Hy;
    if (!(dyl >= 2.0f)) return 1;
    const float ex = c.p[0] - Hx, ez = c.p[2] - Hz;
    const float aez = fabs_bits(ez), aex = fabs_bits(ex);
    float len1, len2;
    {
      float m = fmax_sse(fmax_sse(fabs_bits(dyl), aez), aex);
      float s = 1.0f / m;
      float y = dyl * s, x = ex * s, z = s * ez;
      len1 = scaled((y * y + x * x) + z * z, m);
    }
    {
      const float ey = py - Hy;
      float m = fmax_sse(fmax_sse(fabs_bits(ey), aez), aex);
      float s = 1.0f / m;
      float y = s * ey, x = ex * s, z = s * ez;
      len2 = scaled((y * y + x * x) + z * z, m);
    }
    if (!(len1 >= 4.0f)) return 0;
    if (!(len2 >= 6.0f)) return 0;
    if (elev > fmin_sse(fmax_sse(4.0f + h.workSlope, 70.0f), 85.0f)) return 0;
    return 3;
  }
  float need;
  if (!(hl >= 20.0f)) {
    need = Ramp(hl, 12.0f, 20.0f) * (4.0f - base) + base;
  } else {
    const float lo = Ramp(hl, 20.0f, 28.0f);
    const float ne = NegElev(h.velDir);
    const float fallK = 1.0f - (1.0f - Ramp(h.vel.y, -15.0f, -3.0f)) * 0.75f;
    const float k = Ramp(ne * F(0x42652ee0), 30.0f, 70.0f) * (1.0f - lo) + lo;
    need = 4.0f - (fallK * k) * 9.0f;
  }
  if (!(dy >= need)) return 1;
  if (!(elev >= h.workMinSlope)) return 0;
  if (elev > h.slopeMax) return 0;
  return 3;
}

// SwingClearsFloor 0xf4b830: would a swing from this point (hero falling along velDir) stay above the floor?
bool swing_clears_floor(Hunter& h, const Candidate& c, bool ceiling) {
  const float dx = c.p[0] - h.hero[3][0];
  const float dy = c.p[1] - h.hero[3][1];
  const float dz = c.p[2] - h.hero[3][2];
  const float m = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), fabs_bits(dy)));
  const float x = dx / m, y = dy / m, z = dz / m;
  const float r = sqrt_ss((y * y + x * x) + z * z);
  const float len = 0.0f < m ? r * m : 0.0f;
  Vec3 u{dx, dy, dz};
  if (m > 0.0f) {
    const float k = 1.0f / r;
    u = {k * x, k * y, k * z};
  }
  float hl;
  {
    float mh = fmax_sse(fabs_bits(u.z), fabs_bits(u.x));
    float s = 1.0f / mh;
    float a = s * u.x, b = s * u.z;
    hl = scaled(b * b + a * a, mh);
  }
  if (Atan2(u.y, hl) * F(0x42652ee0) > 55.0f) return true;
  const Vec3 fall{h.velDir.x, fmin_sse(h.velDir.y, F(0xbc23d70a)), h.velDir.z};
  const Vec3 H{h.hero[3][0], h.hero[3][1], h.hero[3][2]};
  const SwingArc arc = Swing_ArcAngles({c.p[0], c.p[1], c.p[2]}, H, fall, false);
  if (h.hero[3][1] - len >= h.floorY) return true;
  const Quat q = AxisAngle(arc.axis, (90.0f - arc.arc) * F(0x3c8efa35));
  const Vec3 low = Rotate({fneg_bits(dx), fneg_bits(dy), fneg_bits(dz)}, q);
  const float py = c.p[1];
  const float under = (py + low.y) - h.floorY;
  if (!(under >= 0.0f) && fabs_bits(under) > len * F(0x3f0ccccd)) return false;
  return !((ceiling ? 6.0f : 8.0f) + h.floorY > py);
}

}  // namespace msm2::attach::detail
