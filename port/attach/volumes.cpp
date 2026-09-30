#include "internal.h"

namespace msm2::attach::detail {

// 0xf49570: is p within 0.25 of any other volume in p's XZ grid cell (half extents half2)?
bool point_near_other_volume(Hunter& h, const float p[3], int exclude) {
  const float kLo = F(0xf149f2ca), kHi = F(0x7149f2ca);
  const float px = p[0], pz = p[2];
  uint32_t count = 0;
  VolumeRecord* const* cell = nullptr;
  for (int i = 0; i < 4; i++) {
    float lo = i == 0 ? kLo : h.planeX[i - 1];
    float hi = i == 3 ? kHi : h.planeX[i];
    if (!(px > lo) || px > hi) continue;
    for (int j = 0; j < 4; j++) {
      float zlo = j == 0 ? kLo : h.planeZ[j - 1];
      float zhi = j == 3 ? kHi : h.planeZ[j];
      if (pz > zlo && !(pz > zhi)) {
        count = h.gridCount[i * 4 + j];
        cell = h.grid[i * 4 + j];
        break;
      }
    }
  }
  const float py = p[1];
  for (uint32_t k = 0; k < count; k++) {
    const VolumeRecord& v = *cell[k];
    if (v.index == static_cast<uint32_t>(exclude)) continue;
    const float(&M)[4][4] = v.inv;
    float lx = (px * M[0][0] + py * M[1][0]) + (pz * M[2][0] + M[3][0]);
    float ly = (px * M[0][1] + py * M[1][1]) + (pz * M[2][1] + M[3][1]);
    float lz = (M[1][2] * py + px * M[0][2]) + (M[2][2] * pz + M[3][2]);
    float dx = fmin_sse(fmax_sse(fneg_bits(v.half2[0]), lx), v.half2[0]) - lx;
    float dy = fmin_sse(fmax_sse(fneg_bits(v.half2[1]), ly), v.half2[1]) - ly;
    float dz = fmin_sse(fmax_sse(fneg_bits(v.half2[2]), lz), v.half2[2]) - lz;
    if (!((dy * dy + dx * dx) + dz * dz >= F(0x3d800000))) return true;
  }
  return false;
}

// 0x30d54c0: segment a-b against the box M (rows scaled by half) by slabs in unit-cube space.
// Writes the clipped entry/exit points and parameters.
bool segment_box(float enter[3], float exit[3], const float a[3], const float b[3], const float (&M)[4][4],
                 const float half[3], float* tEnter, float* tExit) {
  Mat3 S;
  S.r[0] = {M[0][0] * half[0], M[0][1] * half[0], M[0][2] * half[0]};
  S.r[1] = {M[1][0] * half[1], M[1][1] * half[1], M[1][2] * half[1]};
  S.r[2] = {M[2][0] * half[2], M[2][1] * half[2], M[2][2] * half[2]};
  const Mat3 I = Inverse(S);
  const float ax = a[0] - M[3][0], ay = a[1] - M[3][1], az = a[2] - M[3][2];
  const float bx = b[0] - M[3][0], by = b[1] - M[3][1], bz = b[2] - M[3][2];
  const float la[3] = {(ay * I.r[1].x + ax * I.r[0].x) + az * I.r[2].x,
                       (ay * I.r[1].y + ax * I.r[0].y) + az * I.r[2].y,
                       (ax * I.r[0].z + ay * I.r[1].z) + az * I.r[2].z};
  const float lb[3] = {(by * I.r[1].x + bx * I.r[0].x) + bz * I.r[2].x,
                       (by * I.r[1].y + bx * I.r[0].y) + bz * I.r[2].y,
                       (bx * I.r[0].z + by * I.r[1].z) + bz * I.r[2].z};
  for (int k = 0; k < 3; k++) {
    if (!(la[k] >= -1.0f)) {
      if (!(lb[k] >= -1.0f)) return false;
    } else if (la[k] > 1.0f && lb[k] > 1.0f) {
      return false;
    }
  }
  float tmin[3], tmax[3];
  for (int k = 0; k < 3; k++) {
    float d = lb[k] - la[k];
    tmin[k] = -2.0f, tmax[k] = 2.0f;
    if (!(d == 0.0f || d != d)) {
      float r = 1.0f / d;
      float t1 = (1.0f - la[k]) * r;
      float t0 = (-1.0f - la[k]) * r;
      tmin[k] = fmin_sse(t0, t1);
      tmax[k] = fmax_sse(t0, t1);
    }
  }
  const float lo = fmax_sse(fmax_sse(tmin[2], tmin[1]), tmin[0]);
  const float hi = fmin_sse(fmin_sse(tmax[2], tmax[1]), tmax[0]);
  if (lo > hi) return false;
  const float t0 = fmax_sse(lo, 0.0f), t1 = fmin_sse(hi, 1.0f);
  if (tEnter) *tEnter = t0;
  if (tExit) *tExit = t1;
  for (int k = 0; k < 3; k++) enter[k] = (b[k] - a[k]) * t0 + a[k];
  for (int k = 0; k < 3; k++) exit[k] = (b[k] - a[k]) * t1 + a[k];
  return true;
}

// 0xf44c90: does segment a-b cross any gathered volume (shrunk by 0.005) other than vol[exclude]?
bool segment_hits_other_volume(Hunter& h, const float a[3], const float b[3], float* t, int exclude) {
  for (uint32_t i = 0; i < h.volCount; i++) {
    if (static_cast<uint32_t>(exclude) == i) continue;
    const VolumeRecord& v = h.vol[i];
    const float half[3] = {fmax_sse(v.half[0] - F(0x3ba3d70a), F(0x3a83126f)),
                           fmax_sse(v.half[1] - F(0x3ba3d70a), F(0x3a83126f)),
                           fmax_sse(v.half[2] - F(0x3ba3d70a), F(0x3a83126f))};
    float enter[3], exit[3];
    if (segment_box(enter, exit, a, b, v.m, half, t, nullptr)) return true;
  }
  return false;
}

}  // namespace msm2::attach::detail
