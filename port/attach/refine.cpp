#include "internal.h"

namespace msm2::attach::detail {
namespace {

float blend0(float m, float r) { return 0.0f < m ? r : 0.0f; }

// Unit (x, z) direction as in the hunter: m = max(max(|z|, 0), |x|), unnormalized when m <= 0.
void dir_xz(float dx, float dz, float* ox, float* oz) {
  float m = fmax_sse(fmax_sse(fabs_bits(dz), 0.0f), fabs_bits(dx));
  if (m > 0.0f) {
    float s = 1.0f / m;
    float x = dx * s, z = dz * s;
    float k = 1.0f / sqrt_ss(z * z + x * x);
    dx = k * x, dz = k * z;
  }
  *ox = dx, *oz = dz;
}

// Robust (x, z) length, m = max(|a|, |b|), sum (s*a)^2 + (s*b)^2.
float len_ab(float a, float b) {
  float m = fmax_sse(fabs_bits(a), fabs_bits(b));
  float s = 1.0f / m;
  float x = a * s, y = b * s;
  return blend0(m, sqrt_ss(x * x + y * y) * m);
}

// LinearStep with the inline variant's NaN behaviour (ja on a > x, then a < x ? 1 : 0.5).
float ramp_inline(float x, float a, float b) {
  float d = b - a;
  if (fabs_bits(d) > F(0x38d1b717)) return fmin_sse(fmax_sse((x - a) / d, 0.0f), 1.0f);
  if (a > x) return 0.0f;
  return a < x ? 1.0f : 0.5f;
}

bool zeroish(float x) { return x == 0.0f || x != x; }

}  // namespace

// MinSlopeForDirection 0xf490b0.
float min_slope_for_direction(Hunter& h, const Candidate& c) {
  float dx = c.p[0] - h.hero[3][0];
  float dz = c.p[2] - h.hero[3][2];
  Vec3 dir;
  if (!(len_ab(dz, dx) >= F(0x3a83126f))) {
    dir = {fneg_bits(h.camFwd.x), fneg_bits(h.camFwd.y), fneg_bits(h.camFwd.z)};
  } else {
    dir.y = 0.0f;
    dir_xz(dx, dz, &dir.x, &dir.z);
  }
  float ang = AngleBetween(dir, h.camFwd) * F(0x42652ee0);
  if (!(ang >= 90.0f)) {
    float k = crt_powf(fmin_sse(fmax_sse((ang - 5.0f) * F(0x3c7c0fc1), 0.0f), 1.0f), F(0x3f4ccccd));
    return k * (h.slopeMin90 - h.slopeMinAhead) + h.slopeMinAhead;
  }
  float k = fmin_sse(fmax_sse((ang - 110.0f) * F(0x3ccccccd), 0.0f), 1.0f);
  return (h.slopeMinBehind - h.slopeMin90) * k + h.slopeMin90;
}

// RefineSide 0xf45ac0: slides the point along the side face toward the ideal line, lifts it, sets
// the candidate line length and slope.
void refine_side(Hunter& h, const Box& b, Candidate& c) {
  const Vec3& ideal = h.ideal;
  const float* n = b.f.n;
  const float Hx = h.hero[3][0], Hy = h.hero[3][1], Hz = h.hero[3][2];
  float dx = c.p[0] - Hx, dy = c.p[1] - Hy, dz = c.p[2] - Hz;
  float perp = fabs_bits((dy * h.idealPerp.y + dx * h.idealPerp.x) + dz * h.idealPerp.z);
  float g = fmin_sse(fmax_sse((perp - 4.0f) * F(0x3d924925), 0.0f), 1.0f);
  float g6 = g * 6.0f, g14 = g * 14.0f;
  float fwd = (dx * ideal.x + dy * ideal.y) + dz * ideal.z;
  float fd = fabs_bits((h.velDirH.y * n[1] + h.velDirH.x * n[0]) + h.velDirH.z * n[2]);
  bool useIdeal = fd > F(0x3f34fdf4) || !(135.0f >= h.angTravelIdeal);
  const Vec3& ref = useIdeal ? h.ideal : h.velDirH;
  const float* t = b.f.t;
  bool pos = (ref.x * t[0] + ref.y * t[1]) + t[2] * ref.z >= 0.0f;
  Vec3 td = pos ? Vec3{t[0], t[1], t[2]} : Vec3{fneg_bits(t[0]), fneg_bits(t[1]), fneg_bits(t[2])};
  float ang = AngleBetween({n[0], n[1], n[2]}, ideal);
  float w = 1.0f - fmin_sse(fmax_sse((fabs_bits(90.0f - h.angTravelIdeal) - 30.0f) * F(0x3d088889), 0.0f), 1.0f);
  float dn = fabs_bits((n[1] * ideal.y + n[0] * ideal.x) + ideal.z * n[2]);
  float cs = crt_cosf(ang);
  float s3 = fmin_sse(fmax_sse((F(0x3f666666) - fabs_bits(cs)) * F(0x3fb6db6e), 0.0f), 1.0f);
  float L = g14 + h.idealLen;
  float k = ((((1.0f - dn) + 1.0f) * 0.5f) - s3) * w + s3;
  float slope = fmax_sse(g6 + h.workSlope, h.workMinSlope);
  float rad = slope * F(0x3c8efa35);
  c.slope = slope;
  c.Lc = L;
  float sn, cn;
  crt_sincosf(rad, &sn, &cn);
  float hor = cn * L;
  float ver = sn * L;
  if (!(hor >= fwd)) {
    float tn = crt_tanf(rad);
    hor = fwd;
    ver = ver + (tn * fwd - ver) * F(0x3f28f5c3);
  }
  float hdef = hor - fwd;
  float moved = hdef;
  if (hdef > F(0x38d1b717)) {
    float edge = pos ? c.uExt : fneg_bits(c.uExt);
    float room = fabs_bits(edge - c.u);
    float u0 = c.u;
    if (c.behind) {
      moved = 0.0f;
      if (h.angTravelIdeal > 40.0f && c.edge) {
        float a = 1.0f - Ramp(fwd, 5.0f, 16.0f);
        moved = fmin_sse((a * Ramp(h.angTravelIdeal, 40.0f, 70.0f)) * 8.0f, room);
        c.offset[0] = td.x * moved, c.offset[1] = td.y * moved, c.offset[2] = td.z * moved;
      }
    } else {
      moved = fmin_sse(room, hdef) * k;
    }
    float px = td.x * moved + c.p[0];
    float py = td.y * moved + c.p[1];
    float pz = td.z * moved + c.p[2];
    c.p[0] = px, c.p[1] = py, c.p[2] = pz;
    c.u = (pos ? moved : fneg_bits(moved)) + u0;
    fwd = ((py - Hy) * ideal.y + (px - Hx) * ideal.x) + (pz - Hz) * ideal.z;
  }
  const float hdef25 = hdef - 0.25f;
  if (!(moved >= hdef25)) {
    float L2 = L * L;
    float hi = fmax_sse(hor * F(0x3f666666), 16.0f);
    float r0 = fwd / hor * ver;
    float vl = sqrt_ss(fmax_sse(L2 - fwd * fwd, 0.0f));
    float lo = fmin_sse(fmax_sse(hor * 0.5f, 8.0f), hi - 2.0f);
    float r = Ramp(fwd, lo, hi);
    ver = (sqrt_ss(r) * r) * (r0 - vl) + vl;
  }
  float vdef = ver - dy;
  float up = vdef;
  float along = dy;
  if (vdef > F(0x38d1b717)) {
    float room = fabs_bits(c.vExt - c.v);
    float s1 = fmin_sse(fmax_sse((room - 3.0f) * F(0x3d9d89d9), 0.0f), 1.0f);
    float s2 = fmin_sse(fmax_sse((fwd - 8.0f) * F(0x3daaaaab), 0.0f), 1.0f);
    float step = fmin_sse(room, vdef);
    float a = s1 + s1;
    float b3 = a + 3.0f;
    float lift = fmin_sse(((a + 6.0f) - b3) * s2 + b3, vdef - step);
    c.lift = lift;
    float px = step * b.m[1][0] + c.p[0];
    float pz = step * b.m[1][2] + c.p[2];
    c.v = step + c.v;
    c.p[2] = pz;
    c.p[0] = px;
    float py = (step * b.m[1][1] + c.p[1]) + lift;
    c.p[1] = py;
    along = ((px - Hx) * ideal.x + (py - Hy) * ideal.y) + (pz - Hz) * ideal.z;
    up = step + lift;
  }
  if (!(up >= vdef - 0.25f) && moved > hdef25) hor = sqrt_ss(fmax_sse(L * L - along * along, 0.0f));
  float hdef2 = hor - fwd;
  if (hdef2 > F(0x38d1b717) && !c.behind) {
    float edge = pos ? c.uExt : fneg_bits(c.uExt);
    float mv = fmin_sse(fabs_bits(edge - c.u), hdef2) * k;
    c.p[0] = mv * td.x + c.p[0];
    c.p[1] = mv * td.y + c.p[1];
    c.p[2] = mv * td.z + c.p[2];
    c.u = (pos ? mv : fneg_bits(mv)) + c.u;
  }
}

// RefineCeiling 0xf46370: pushes the point along the ideal direction, lifts it below the ceiling,
// sets the candidate slope and line length.
void refine_ceiling(Hunter& h, const Box& b, Candidate& c) {
  const float Hx = h.hero[3][0], Hz = h.hero[3][2];
  const float Ey = 1.0f + h.hero[3][1];
  float dx = c.p[0] - Hx, dy = c.p[1] - Ey, dz = c.p[2] - Hz;
  float adz = fabs_bits(dz), adx = fabs_bits(dx);
  float hx, hz;
  dir_xz(dx, dz, &hx, &hz);
  float elev;
  {
    float m = fmax_sse(adz, adx);
    float s = 1.0f / m;
    float z = dz * s, x = dx * s;
    elev = Atan2(dy, blend0(m, sqrt_ss(z * z + x * x) * m)) * F(0x42652ee0);
  }
  float e = fmin_sse(fmax_sse((elev - 20.0f) * F(0x3d23d70a), 0.0f), 1.0f);
  float dist;
  {
    float m = fmax_sse(fmax_sse(fabs_bits(dy), adz), adx);
    float s = 1.0f / m;
    float y = s * dy, x = s * dx, z = dz * s;
    dist = blend0(m, sqrt_ss((y * y + x * x) + z * z) * m);
  }
  float far = fmin_sse(fmax_sse((dist - h.idealLen) * 0.1f, 0.0f), 1.0f);
  float vfwd = hz * h.vel.z + hx * h.vel.x;
  float damp = (1.0f - far) * (1.0f - e);
  float push = damp * (fmin_sse(fmax_sse((vfwd - 20.0f) * F(0x3d23d70a), 0.0f), 1.0f) * 8.0f);
  float P[3] = {push * h.ideal.x + c.p[0], push * h.ideal.y + c.p[1], push * h.ideal.z + c.p[2]};
  clamp_to_face(b, P, c);
  float py = c.p[1], pz = c.p[2], px = c.p[0];
  float ey = py - Ey, ez = pz - Hz, ex = px - Hx;
  float aez = fabs_bits(ez), aex = fabs_bits(ex);
  float dist2;
  {
    float m = fmax_sse(fmax_sse(fabs_bits(ey), aez), aex);
    float s = 1.0f / m;
    float y = ey * s, x = ex * s, z = ez * s;
    dist2 = blend0(m, sqrt_ss((y * y + x * x) + z * z) * m);
  }
  float a = 1.0f - fmin_sse(fmax_sse((dist2 - 6.0f) * 0.1f, 0.0f), 1.0f);
  float bb = 1.0f - fmin_sse(fmax_sse((ey - 2.0f) * 0.1f, 0.0f), 1.0f);
  float lift = fmax_sse(bb, a) * 4.0f;
  c.lift = lift;
  float ly = py + lift;
  float hl;
  {
    float m = fmax_sse(aez, aex);
    float s = 1.0f / m;
    float z = ez * s, x = ex * s;
    hl = blend0(m, sqrt_ss(z * z + x * x) * m);
  }
  c.p[0] = px, c.p[1] = ly, c.p[2] = pz;
  float elev2 = Atan2(ly - Ey, hl) * F(0x42652ee0);
  float ws = h.workSlope;
  float d = fmin_sse(fmax_sse((elev2 - elev) * F(0x3f28f5c3), -5.0f), 5.0f);
  float gap = ws - elev2;
  float sd = 0.0f <= d ? 1.0f : -1.0f;
  float sg = 0.0f <= gap ? 1.0f : -1.0f;
  if (sd == sg && gap > 1.0f) c.slope = fmin_sse(fmax_sse(d / gap, 0.0f), 1.0f) * (elev2 - ws) + ws;
  float len = h.idealLen;
  c.Lc = len;
  float d2 = h.idealLen - dist2;
  float d1 = h.idealLen - dist;
  if (fabs_bits(d2) > fabs_bits(d1)) {
    float half = (d2 - d1) * 0.5f;
    c.Lc = (0.0f <= d2 ? half : fneg_bits(half)) + len;
  }
}

// BlendRayAndClosest 0xf41010: moves the closest point toward the ray point when the ray point's
// normals face the hero.
void blend_ray_and_closest(Hunter& h, const float E[3], const Candidate& close, const Candidate& ray, Candidate& out) {
  const Vec3 nideal = {fneg_bits(h.ideal.x), fneg_bits(h.ideal.y), fneg_bits(h.ideal.z)};
  float minAng = F(0x7149f2ca);
  for (int i = 0; i < 3; i++) {
    const float* n = ray.n[i];
    if (F(0xbf666666) > n[1]) {
      minAng = 0.0f;
    } else if (!(zeroish(n[0]) && zeroish(n[1]) && zeroish(n[2]))) {
      minAng = fmin_sse(AngleBetween({n[0], n[1], n[2]}, nideal) * F(0x42652ee0), minAng);
    }
  }
  if (minAng >= 70.0f) return;
  float cy = close.p[1] - close.lift;
  float ry = ray.p[1] - ray.lift;
  float cdx = close.p[0] - E[0], cdz = close.p[2] - E[2];
  float hlC = len_ab(cdx, cdz);
  Vec3 dirC{0.0f, 0.0f, 0.0f};
  dir_xz(cdx, cdz, &dirC.x, &dirC.z);
  float rdx = ray.p[0] - E[0], rdz = ray.p[2] - E[2];
  float hlR = len_ab(rdz, rdx);
  Vec3 dirR{0.0f, 0.0f, 0.0f};
  dir_xz(rdx, rdz, &dirR.x, &dirR.z);
  float a1 = AngleBetween(dirR, h.ideal);
  float a3 = AngleBetween(dirC, dirR);
  float s4 = fmin_sse(fmax_sse(a3 * F(0x4057b3a6) - F(0x3ef0f0f1), 0.0f), 1.0f);
  float s2 = fmin_sse(fmax_sse(a1 * F(0x4102f637) - F(0x3e124925), 0.0f), 1.0f);
  float lo = 1.0f - fmin_sse(fmax_sse((minAng - 30.0f) * F(0x3ccccccd), 0.0f), 1.0f);
  float hi = ((1.0f - s2) - lo) * s4 + lo;
  float t = fmin_sse(fmax_sse(ramp_inline(35.0f, hlC, hlR), lo), hi);
  float y = (ry - cy) * t + cy;
  out.p[0] = (ray.p[0] - close.p[0]) * t + close.p[0];
  out.p[1] = y;
  out.p[2] = (ray.p[2] - close.p[2]) * t + close.p[2];
  out.u = (ray.u - close.u) * t + close.u;
  out.v = (ray.v - close.v) * t + close.v;
  float lift = (ray.lift - close.lift) * t + close.lift;
  out.p[1] = lift + y;
  out.lift = lift;
  if (t > F(0x3f7ff972)) {
    for (int i = 0; i < 3; i++)
      for (int k = 0; k < 3; k++) out.n[i][k] = ray.n[i][k];
  } else if (t > F(0x38d1b717)) {
    float ex = close.p[0] - ray.p[0], ez = close.p[2] - ray.p[2];
    if (ez * ez + ex * ex > F(0x3a83126f))
      for (int i = 1; i < 3; i++)
        for (int k = 0; k < 3; k++) out.n[i][k] = 0.0f;
  }
}

}  // namespace msm2::attach::detail
