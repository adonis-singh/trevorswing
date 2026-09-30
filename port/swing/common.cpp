#include "common.h"

namespace msm2 {

Vec3 Swing_WorldAttach(const SwingDriver& d, const Vec3& l) {
  const Vec4* R = d.att_xf;
  return {(l.z * R[2].x + l.x * R[0].x) + (l.y * R[1].x + R[3].x),
          (l.z * R[2].y + l.x * R[0].y) + (l.y * R[1].y + R[3].y),
          (l.z * R[2].z + l.x * R[0].z) + (l.y * R[1].z + R[3].z)};
}

Vec3 Swing_WorldAttachAlt(const SwingDriver& d, const Vec3& l) {
  const Vec4* R = d.att_xf;
  return {(l.x * R[0].x + l.y * R[1].x) + (l.z * R[2].x + R[3].x),
          (l.z * R[2].y + l.x * R[0].y) + (l.y * R[1].y + R[3].y),
          (l.z * R[2].z + l.x * R[0].z) + (l.y * R[1].z + R[3].z)};
}

Vec3 Swing_LocalAttach(const SwingDriver& d, const Vec3& w) {
  const Vec3* I = d.att_inv.r;
  Vec3 q = {w.x - d.att_xf[3].x, w.y - d.att_xf[3].y, w.z - d.att_xf[3].z};
  return {(q.y * I[1].x + q.x * I[0].x) + q.z * I[2].x,
          (q.y * I[1].y + q.x * I[0].y) + q.z * I[2].y,
          (q.y * I[1].z + q.x * I[0].z) + q.z * I[2].z};
}

Vec3 Swing_NormXZ(float x, float z) {
  float m = fmax_sse(fmax_sse(fabs_bits(z), 0.0f), fabs_bits(x));
  if (m > 0.0f) {
    float s = 1.0f / m;
    x = s * x;
    z = s * z;
    float k = 1.0f / __builtin_sqrtf(z * z + x * x);
    x = k * x;
    z = k * z;
  }
  return {x, 0.0f, z};
}

Vec3 Swing_Drag(const SwingDriver& d, const Vec3& V, float h) {
  if (d.mode == 2) return V;
  const SwingDragItem& c = *d.drag;
  float lo, hi, back;
  if (d.mode == 0) {
    lo = c.CoefZero, hi = c.CoefFull, back = c.CoefBack;
  } else {
    lo = c.UpCoefZero, hi = c.UpCoefFull, back = c.UpCoefBack;
  }
  float in = d.input;
  float k = in > -0.0001f ? (hi - lo) * (d.loop_done == 0 ? in : 1.0f) : fabs_bits(in) * (back - lo);
  float len = Len(V);
  float s = fmax_sse(len - (((k + lo) * len) * (len * 0.0005f)) * h, 0.0f);
  return SetLen(V, s);
}

}  // namespace msm2
