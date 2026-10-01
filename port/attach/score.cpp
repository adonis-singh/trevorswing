#include "internal.h"

namespace msm2::attach::detail {
namespace {

float scaled(float sum, float m) { return 0.0f < m ? sqrt_ss(sum) * m : 0.0f; }
Vec3 neg(const Vec3& v) { return {fneg_bits(v.x), fneg_bits(v.y), fneg_bits(v.z)}; }

}  // namespace

// FacingIdeal 0xf48260: how squarely the face normals face the ideal direction. 0 unless some normal
// points back at the hero or turns the line across the ideal direction.
float facing_ideal(Hunter& h, const Candidate& c, const Vec3& D) {
  const Vec3& I = h.ideal;
  bool flip = false;
  float best = -1.0f;
  for (int i = 0; i < 3; i++) {
    const float* n = c.n[i];
    if (zero3(n)) continue;
    const float nx = n[0], ny = n[1], nz = n[2];
    const float dI = (I.x * nx + I.y * ny) + I.z * nz;
    const float dD = (D.x * nx + D.y * ny) + D.z * nz;
    const float cx = D.y * nz - D.z * ny;
    const float cy = D.z * nx - D.x * nz;
    const float cz = D.x * ny - D.y * nx;
    const float ex = D.y * I.z - D.z * I.y;
    const float ey = D.z * I.x - D.x * I.z;
    const float ez = D.x * I.y - D.y * I.x;
    if ((dI > 0.0f && (ey * cy + ex * cx) + ez * cz > 0.0f) || !(dD >= 0.0f)) flip = true;
    if (fabs_bits(best) > fabs_bits(dI)) {
      best = dI;
      h.log[h.logCount].facingIdx = i;
    }
  }
  if (!flip) return 0.0f;
  const float r = 1.0f - fabs_bits(best);
  if (best >= F(0xbf4ccccd)) return r;
  const float room = Sat(((c.uExt - c.u) - 2.0f) * F(0x3e2aaaab));
  const float s = Sat((best - F(0xbf733333)) * F(0x40d55558));
  return fmax_sse(((1.0f - s) * room) * F(0x3f266666), r);
}

// FacingSide 0xf48550: normals against the travel direction and its turning side.
float facing_side(const Hunter& h, const Candidate& c) {
  const Vec3& I = h.ideal;
  const Vec3& V = h.velDirH;
  if ((V.y * I.y + V.x * I.x) + I.z * V.z > F(0x3f7d70a4)) return 0.0f;
  const Vec3 P = sf(V.z) * I.x - sf(I.z) * V.x > sf(0.0f) ? neg(h.velPerpH) : h.velPerpH;
  float minA = 1.0f, maxA = -1.0f;
  int count = 0;
  for (int i = 0; i < 3; i++) {
    const float* n = c.n[i];
    if (zero3(n)) continue;
    const float a = (n[1] * V.y + n[0] * V.x) + V.z * n[2];
    const float b = (n[1] * P.y + n[0] * P.x) + n[2] * P.z;
    minA = fmin_sse(fmin_sse(a, minA), b);
    const float lo = fmin_sse(b, a);
    maxA = fmax_sse(fmax_sse(a, maxA), b);
    if (lo > 0.0f) {
      const float s1 = sf(0.0f) <= sf(n[0]) * V.z - sf(V.x) * n[2] ? 1.0f : -1.0f;
      const float s2 = sf(0.0f) <= sf(n[0]) * P.z - sf(n[2]) * P.x ? 1.0f : -1.0f;
      if (s1 != s2) maxA = 1.0f;
      count++;
    } else if (lo > F(0xbe4ccccd)) {
      count++;
    }
  }
  const float k = count > 1 ? static_cast<float>(count - 1) * F(0x3d8f5c29) + 1.0f : 1.0f;
  return (fmin_sse(fmax_sse((minA - F(0xbf6147ae)) * F(0x4041f07d), 0.0f), 1.0f) * fmax_sse(maxA, 0.0f)) * k;
}

// OffsetForNormal 0xf492c0.
void offset_for_normal(float out[3], const float a[3], const float b[3], const Vec3& n, const float d[3]) {
  const float dz = b[2] - a[2], dx = b[0] - a[0];
  float hx, hz;
  dir_xz(dx, dz, &hx, &hz);
  const float q = (n.x * n.x + n.y * n.y) + n.z * n.z;
  const float num = dz * n.z + dx * n.x;
  const float div = num / q;
  const float k = F(0x26901d7d) < fabs_bits(q) ? div : 0.0f;
  const float ey = (n.y * k + a[1]) - b[1];
  const float ex = (n.x * k + a[0]) - b[0];
  const float ez = (n.z * k + a[2]) - b[2];
  const float m5 = fmin_sse(Len({ex, ey, ez}), fabs_bits(dz * d[2] + dx * d[0]));
  const float dn = fabs_bits((d[0] * n.x + n.y * d[1]) + d[2] * n.z);
  const float f = fmax_sse(n.x * hx + n.z * hz, 0.0f);
  const float s = crt_powf(Sat(((m5 * (1.0f - dn)) * f - 1.0f) * F(0x3dba2e8c)), F(0x3f333333)) * 6.0f;
  out[0] = d[0] * s;
  out[1] = s * d[1];
  out[2] = d[2] * s;
}

// LengthFit 0xf489f0: distance, horizontal and vertical reach against the candidate line (Lc, slope).
float length_fit(float Lc, float slope, const Vec3& d, float angIdeal) {
  const float q = Sat((angIdeal - 4.0f) * 0.125f);
  const float tol = (1.0f - q) * 3.0f + 5.0f;
  const float far = ((1.0f - q) * F(0x3e4ccccc) + F(0x3fe66666)) * Lc;
  const float adz = fabs_bits(d.z), adx = fabs_bits(d.x), ady = fabs_bits(d.y);
  float hl, dist;
  {
    float m = fmax_sse(adx, adz);
    float s = 1.0f / m;
    float z = d.z * s, x = d.x * s;
    hl = scaled(z * z + x * x, m);
  }
  {
    float m = fmax_sse(fmax_sse(adz, ady), adx);
    float s = 1.0f / m;
    float x = d.x * s, y = s * d.y, z = d.z * s;
    dist = scaled((y * y + x * x) + z * z, m);
  }
  float sn, cs;
  SinCosF(&sn, &cs, slope * F(0x3c8efa35));
  const float L25 = Lc * 2.5f;
  float lenT;
  if (!(dist >= Lc)) {
    lenT = crt_powf(ramp_nan0(dist, 0.0f, Lc - tol), 1.25f);
  } else if (!(dist >= far)) {
    lenT = crt_powf(1.0f - ramp_nan0(dist, Lc + tol, far), 1.25f);
  } else {
    lenT = Ramp(dist, far, L25) * -0.5f;
  }
  const float cL = cs * Lc, cT = cs * tol, cF = cs * far, c25 = cs * L25;
  float hT;
  if (!(hl >= cL)) {
    hT = crt_powf(ramp_nan0(hl, 0.0f, cL - cT * F(0x3eb33333)), 1.25f);
  } else if (!(hl >= cF)) {
    hT = crt_powf(1.0f - Ramp(hl, cT + cL, cF), 1.25f);
  } else {
    hT = Ramp(hl, cF, c25) * -0.5f;
  }
  const float sL = sn * Lc, sT = sn * tol, sF = sn * far, s25 = sn * L25;
  float vT;
  if (!(ady >= sL)) {
    const float b = sL - sT;
    vT = crt_powf(ramp_nan0(ady, b * F(0x3eb33333), b), 1.25f);
  } else if (!(ady >= sF)) {
    vT = crt_powf(1.0f - Ramp(ady, sT + sL, sF), 1.25f);
  } else {
    vT = Ramp(ady, sF, s25) * -0.5f;
  }
  return (lenT * F(0x3ea8f5c3) + hT * 0.5f) + vT * F(0x3e28f5c3);
}

// Score 0xf46860. The two .data switches it reads (0x99c9798, 1 in the shipped exe) are taken as set:
// the direction terms use the point pushed by OffsetForNormal, and far points lose up to 5% of T1.
float score(Hunter& h, Candidate& c, bool ceiling) {
  const float Hx = h.hero[3][0], Hy = h.hero[3][1], Hz = h.hero[3][2];
  const float dx = c.p[0] - Hx, dy = c.p[1] - Hy, dz = c.p[2] - Hz;
  const Vec3 dirH = Norm({dx, 0.0f, dz});
  const float adz = fabs_bits(dz), adx = fabs_bits(dx);
  float hl;
  {
    float m = fmax_sse(adx, adz);
    float z = dz / m, x = dx / m;
    hl = scaled(z * z + x * x, m);
  }
  const Vec3& V = h.velDirH;
  const Vec3& S = h.stick;
  const Vec3 nd = neg(dirH);
  for (int i = 0; i < 3; i++) {
    const float* n = c.n[i];
    if (zero3(n)) continue;
    if ((n[1] * V.y + n[0] * V.x) + n[2] * V.z >= F(0xbf333333)) continue;
    if (!((n[0] * nd.x + n[1] * nd.y) + n[2] * nd.z >= F(0x3dcccccd))) return -1.0f;
  }
  float facing = 1.0f;
  if (!ceiling) {
    const float fi = facing_ideal(h, c, dirH);
    const float fs = facing_side(h, c);
    facing = (fs - fi) * h.W + fi;
  }
  float off[3];
  offset_for_normal(off, h.hero[3], c.p, h.ideal, c.n[0]);
  Vec3 dirO{0.0f, 0.0f, 0.0f};
  dir_xz((off[0] + c.p[0]) - Hx, (off[2] + c.p[2]) - Hz, &dirO.x, &dirO.z);
  const float aSV = AngleBetween(S, V);
  const float aSO = AngleBetween(S, dirO);
  const float aIO = AngleBetween(h.ideal, dirO) * F(0x42652ee0);
  const float W = h.W;

  // T1: direction to the point against the ideal direction.
  const float sh = Sat((hl - 4.0f) * F(0x3e2aaaab));
  const float A1 = (50.0f - sh * 35.0f) * W;
  const float A2 = (50.0f - sh * 40.0f) * W + 30.0f;
  const float A3 = (35.0f - sh * 25.0f) * W + 60.0f;
  const float hiScale = 1.25f - W * F(0x3ecccccc);
  float T1 = !(aIO >= A2) ? 1.0f - ramp_nan0(aIO, A1, A2) * 0.5f : 0.5f - Ramp(aIO, A2, A3) * 0.5f;
  const bool sideStick = sf(V.z) * S.x - sf(V.x) * S.z > sf(0.0f);
  const bool sidePoint = sf(V.z) * dirH.x - sf(V.x) * dirH.z > sf(0.0f);
  if (sideStick != sidePoint) {
    const float a = Sat(aSV * F(0x401f6e86) - F(0x3f0590b2));
    const float b = Sat(aSO * F(0x400d0928) - F(0x3e1d89d9));
    T1 = T1 * (1.0f - (a * b) * F(0x3f4ccccd));
  }
  T1 = T1 * (1.0f - Sat((hl - 25.0f) * F(0x3d23d70a)) * F(0x3d4cccd0));

  // T2: normals toward the turning side, times the facing terms.
  const float sSV = Sat(AngleBetween(S, V) * F(0x408d0928) - F(0x3ec4ec4f));
  const Vec3 P = sideStick ? h.velPerpH : neg(h.velPerpH);
  float maxD = F(0xf149f2ca);
  for (int i = 0; i < 3; i++) {
    const float* n = c.n[i];
    if (zero3(n)) continue;
    maxD = fmax_sse((P.y * n[1] + n[0] * P.x) + P.z * n[2], maxD);
  }
  const float k5 = (Sat((maxD - F(0x3f19999a)) * F(0x4036db6f)) * sSV) * F(0x3ecccccc);
  const float dHV = (dirH.x * V.x + dirH.y * V.y) + dirH.z * V.z;
  const float T2 = (Sat((dHV - F(0x3f6b851f)) * F(0x41855555)) * k5 + (1.0f - k5)) * facing;

  // T3: line length and reach.
  float dist;
  {
    float m = fmax_sse(fmax_sse(fabs_bits(dy), adz), adx);
    float s = 1.0f / m;
    float y = s * dy, z = s * dz, x = s * dx;
    dist = scaled((y * y + x * x) + z * z, m);
  }
  const float fit = length_fit(c.Lc, c.slope, {dx, dy, dz}, aIO);
  const float Lc = c.Lc;
  const float T3a = dist >= Lc ? (1.0f - Ramp(dist, Lc, Lc * 3.0f)) * F(0x3f28f5c3)
                               : (1.0f - ramp_nan0(dist, Lc * 0.5f, Lc)) * F(0x3ea8f5c3) + F(0x3f28f5c3);
  const float T3 = (T3a - fit) * W + fit;
  const float wT3 = W * F(0x3e99999a) + F(0x3f0ccccd);

  // T4: elevation against the candidate slope.
  const float dS = fabs_bits(Atan2(dy, hl) * F(0x42652ee0) - c.slope);
  const float q = 1.0f - Sat((aIO - 5.0f) * F(0x3de38e39));
  const float B1 = q * 4.0f + 6.0f;
  const float B0 = (q + q) + 2.0f;
  const float B2 = q * 7.0f + 30.0f;
  const float L0 = (3.0f - B0) * W + B0;
  const float L1 = (6.0f - B1) * W + B1;
  const float L2 = (40.0f - B2) * W + B2;
  float a4, b4;
  if (!(dS >= L1)) {
    const float k = 1.0f - ramp_nan0(dS, L0, L1);
    a4 = k * F(0x3df5c28f) + F(0x3ef5c290);
    b4 = k * F(0x3d4cccce) + F(0x3e4ccccf);
  } else {
    const float k = 1.0f - Ramp(dS, L1, L2);
    a4 = k * F(0x3ef5c290);
    b4 = k * F(0x3e4ccccf);
  }
  const float T4 = a4 - b4 * W;

  // T5: camera and travel alignment.
  const float* n0 = c.n[0];
  float minD = (V.x * n0[0] + V.y * n0[1]) + V.z * n0[2];
  for (int i = 1; i < 3; i++) {
    const float* n = c.n[i];
    if (zero3(n)) continue;
    minD = fmin_sse((V.y * n[1] + n[0] * V.x) + V.z * n[2], minD);
  }
  const float s9 = Sat((minD - F(0xbf666666)) * F(0x40555558));
  const Vec3& Vd = h.velDir;
  const Vec3& C = h.camFwd;
  const float dHVd = (dirH.y * Vd.y + dirH.x * Vd.x) + dirH.z * Vd.z;
  const float dHC = (dirH.y * C.y + dirH.x * C.x) + dirH.z * C.z;
  const float s10 = Sat((dHC - F(0xbe4ccccd)) * F(0x3fc4ec4f));
  const float s14 = Sat((dHVd - F(0xbe4ccccd)) * F(0x3fc4ec4f));
  const float aSC = AngleBetween(S, C) * F(0x42652ee0);
  const float x3 = aSC >= 10.0f ? (Sat((aSC - 10.0f) * F(0x3cea0ea1)) + 1.0f) * 0.5f
                                : Sat((aSC - 3.0f) * F(0x3e124925)) * 0.5f;
  const float k = sideStick == sidePoint ? x3 : 0.0f;
  const float T5 = (fmax_sse(k * F(0x3f4ccccd), W) * s14) * ((s9 * F(0x3ecccccd)) * s10);

  const float T1w = T1 * hiScale;
  const float T3w = T3 * wT3;
  const float total = ((T4 + T5) + T3w) + (T1w + T2);
  LogRecord& L = h.log[h.logCount];
  L.term[0] = T2;
  L.term[1] = T1w;
  L.term[2] = T3w;
  L.term[3] = T4;
  L.term[4] = T5;
  L.term[5] = total;
  return total;
}

}  // namespace msm2::attach::detail
