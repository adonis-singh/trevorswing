// 0xf475b0: the attach point TransitionSwing reads from the SwingPointHunter (docs/re/attach-points.md,
// "Attach point read").
#include "msm2/attach_point.h"

namespace msm2::attach {
namespace {

float Sqrt(float x) {
  float r;
  __asm__("vsqrtss %1, %1, %0" : "=x"(r) : "x"(x));
  return r;
}

}  // namespace

bool get_attach_point(Hunter& h, const Vec3& H, const LineTestService& lines, AttachPoint* o) {
  if (h.pending) select_best(h, lines);
  const QueueRecord& s = h.selected;
  if (!s.clear) return false;
  o->point = {s.p[0], s.p[1], s.p[2]};
  o->pivot = s.anchorMode ? Vec3{s.anchor[0], s.anchor[1], s.anchor[2]} : Vec3{s.p[0], s.p[1], s.p[2]};
  o->normal = {s.n[0], s.n[1], s.n[2]};
  o->volId = s.volId;
  if (s.reject) return false;

  Vec3& n = o->normal;
  Vec3& p = o->point;
  const float px = p.x, pz = p.z;
  float dx = px - H.x, dz = pz - H.z;

  // Near-horizontal face: the normal becomes the horizontal perpendicular of the ideal direction, facing the hero.
  const bool flat = fabs_bits(n.y) > 0.85f;
  if (flat) {
    float x = h.ideal.z, z = -h.ideal.x;
    const float m = fmax_sse(fmax_sse(fabs_bits(z), 0.0f), fabs_bits(x));
    if (m > 0.0f) {
      const float k = 1.0f / m;
      z = k * z;
      x = k * x;
      const float r = 1.0f / Sqrt(z * z + x * x);
      x = r * x;
      z = r * z;
    }
    n = {x, 0.0f, z};
    if (z * dz + x * dx > 0.0f) n = {-n.x, -n.y, -n.z};
  }

  // Push distance: 0.75 x the horizontal distance from the point to the hero's ideal line, at least 1 (0 on flat
  // faces), at most 1 + 5 x setting 0x5b; only when the face and the point lie on the same side of the line.
  const Vec3 I = h.ideal;
  const float len2 = (I.x * I.x + I.y * I.y) + I.z * I.z;
  const float proj = (I.x * dx + dz * I.z) / len2;
  const float t = 1e-15f < fabs_bits(len2) ? proj : 0.0f;
  float ex = (I.x * t + H.x) - px;
  float ez = (I.z * t + H.z) - pz;
  const float me = fmax_sse(fmax_sse(fabs_bits(ez), 0.0f), fabs_bits(ex));
  const float ke = 1.0f / me;
  ex = ke * ex;
  ez = ke * ez;
  const float base = flat ? 0.0f : 1.0f;
  const float dist = 0.0f < me ? Sqrt(ez * ez + ex * ex) * me : 0.0f;
  const float amt = fmin_sse(fmax_sse(dist * 0.75f, base), h.setting5b * 5.0f + 1.0f);
  const Vec3 P = h.idealPerp;
  const bool lt = !((P.x * n.x + n.y * P.y) + P.z * n.z >= 0.0f);
  const bool gt = P.x * dx + dz * P.z > 0.0f;
  const float amount = gt == lt ? amt : base;

  Vec3 dir{n.x, 0.0f, n.z};
  const float mh = fmax_sse(fmax_sse(fabs_bits(n.z), 0.0f), fabs_bits(n.x));
  if (mh > 0.0f) {
    const float k = 1.0f / mh;
    const float z = k * n.z, x = k * n.x;
    const float r = 1.0f / Sqrt(z * z + x * x);
    dir = {r * x, 0.0f, r * z};
  }

  float scale = amount;
  if (!(0.0001f >= h.stickMag)) {
    // With the stick along the velocity, the push shrinks toward 1 - 5 W (1 - Ramp(distance, 6, 12)) and the
    // direction turns from the face normal toward the hero.
    const float d = (h.velDirH.y * h.stick.y + h.velDirH.x * h.stick.x) + h.velDirH.z * h.stick.z;
    const float w = Ramp(d, 0.5f, 0.85f);
    const float adz = fabs_bits(dz), adx = fabs_bits(dx);
    const float m5 = fmax_sse(adx, adz);
    float k = 1.0f / m5;
    float z = dz * k, x = k * dx;
    const float hd = 0.0f < m5 ? Sqrt(z * z + x * x) * m5 : 0.0f;
    const float r = Ramp(hd, 6.0f, 12.0f);
    const float kk = 1.0f - ((1.0f - r) * h.W) * 5.0f;
    scale = (amount - kk) * w + kk;
    const float mz = fmax_sse(fmax_sse(adz, 0.0f), adx);
    if (mz > 0.0f) {
      k = 1.0f / mz;
      z = dz * k;
      x = k * dx;
      const float q = 1.0f / Sqrt(z * z + x * x);
      dz = z * q;
      dx = x * q;
    }
    const float cz = n.z - dz, cx = n.x - dx, cy = n.y;
    const float mc = fmax_sse(fmax_sse(fabs_bits(cy), fabs_bits(cz)), fabs_bits(cx));
    Vec3 a{cx, cy, cz};
    if (mc > 0.0f) {
      const float kc = 1.0f / mc;
      const float y1 = kc * cy, x1 = kc * cx, z1 = kc * cz;
      const float q = 1.0f / Sqrt((y1 * y1 + x1 * x1) + z1 * z1);
      a = {q * x1, q * y1, q * z1};
    }
    dir = SlerpDir(a, dir, w);
  }

  const float y = dir.y * scale + p.y;
  p = {dir.x * scale + p.x, y, dir.z * scale + p.z};
  p.y = y + s.lift;
  return true;
}

}  // namespace msm2::attach
