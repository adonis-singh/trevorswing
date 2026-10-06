// The WAM graph's target lists 0xfb2930 / 0xfb3600 / 0xfb31c0 (docs/re/wam-targets.md). Only entry indices leave
// these functions, so NaN payloads do not matter; which value a vmaxss keeps and how a NaN compares do (each test
// below is written as its instruction takes a NaN). Handles compare as integers; an entry is skipped when
// 0 > score (vcomiss / ja: a NaN score is a candidate).
#include "msm2/wam_target.h"

namespace msm2::wamtarget {
namespace {

// The slot of a result id with at least two entries and a best one.
const Slot* SlotOf(const Picker& p, uint32_t id) {
  const Slot& s = p.slots[id & 0xf];
  if (s.gen != id >> 4 || s.count < 2 || s.best >= 0x20) return nullptr;
  return &s;
}

Vec3 HeroPosition(World& w) {
  const Transform* t = w.TransformOf(w.Hero());
  if (!t) return {-1048576.0f, -1048576.0f, -1048576.0f};
  return {t->m.r[3].x, t->m.r[3].y, t->m.r[3].z};
}

// The hero's up row over its length (0 unless the length is > 0; (0, 1, 0) without a transform).
Vec3 HeroUp(World& w) {
  const Transform* t = w.TransformOf(w.Hero());
  if (!t) return {0.0f, 1.0f, 0.0f};
  const sf k = 0.0f < t->scale.y ? sf(1.0f) / t->scale.y : sf(0.0f);
  return {float(k * t->m.r[1].x), float(k * t->m.r[1].y), float(k * t->m.r[1].z)};
}

bool Append(const Slot& s, uint32_t partner, TargetList& out) {
  if (out.count < 2) {
    out.handles[out.count++] = s.entries[s.best].handle;
    if (out.count < 2) out.handles[out.count++] = s.entries[partner].handle;
  }
  return true;
}

}  // namespace

bool TargetList1(const Picker& p, uint32_t id, TargetList& out, World& w) {
  const Slot* sp = SlotOf(p, id);
  if (!sp) return false;
  const Slot& s = *sp;
  const Entry& b = s.entries[s.best];
  const Vec3 h = HeroPosition(w);
  const Vec3 u = HeroUp(w);
  sf bx = sf(b.point.x) - h.x, by = sf(b.point.y) - h.y, bz = sf(b.point.z) - h.z;
  const sf d = (sf(u.y) * by + sf(u.x) * bx) + sf(u.z) * bz;
  bx = bx - sf(u.x) * d;
  bz = bz - sf(u.z) * d;
  by = by - sf(u.y) * d;
  sf bd = fmax_sse(fmax_sse(fabs_bits(bz), fabs_bits(by)), fabs_bits(bx));
  if (!(bd > sf(0.0f))) {
    bd = 0.0f;
  } else {
    const sf k = sf(1.0f) / bd;
    bx = k * bx;
    by = k * by;
    bz = k * bz;
    const sf l = sqrt_ss((by * by + bx * bx) + bz * bz);
    const sf j = sf(1.0f) / l;
    bd = bd * l;
    by = j * by;
    bz = j * bz;
    bx = j * bx;
  }
  // The compiler unrolled the loop by 4 for 4 or more entries; those blocks take max(|z|, |y|), the rest
  // max(|y|, |z|). With a NaN z and x = 0 one order skips the normalization (distance 0) and the other does not.
  const uint32_t n = s.count;
  const uint32_t unrolled = n < 4 ? 0 : (((n - 4) >> 2) + 1) << 2;
  sf best = -1.0f;
  uint32_t pick = 0;
  for (uint32_t i = 0; i < n; ++i) {
    const Entry& e = s.entries[i];
    if (b.handle == e.handle || sf(0.0f) > sf(e.score)) continue;
    sf x = sf(e.point.x) - h.x, y = sf(e.point.y) - h.y, z = sf(e.point.z) - h.z;
    const sf yz = i < unrolled ? fmax_sse(fabs_bits(z), fabs_bits(y)) : fmax_sse(fabs_bits(y), fabs_bits(z));
    const sf m = fmax_sse(yz, fabs_bits(x));
    sf dist = 0.0f;
    if (sf(0.0f) < m) {
      const sf k = sf(1.0f) / m;
      y = y * k;
      z = k * z;
      x = x * k;
      const sf l = sqrt_ss((y * y + x * x) + z * z);
      const sf j = sf(1.0f) / l;
      x = x * j;
      y = y * j;
      z = j * z;
      dist = l * m;
    }
    const sf dt = fmin_sse(fmax_sse(fabs_bits(bd - dist) * sf(0.16666667f), sf(0.0f)), sf(1.0f));
    const sf at = fmin_sse(fmax_sse((((x * bx + y * by) + z * bz) + sf(1.0f)) * sf(0.5f), sf(0.0f)), sf(1.0f));
    const sf v = (sf(1.0f) - dt) * sf(0.4f) + at * sf(0.6f);
    if (best < v) {
      pick = i;
      best = v;
    }
  }
  if (!(sf(0.0f) <= best)) return false;
  return Append(s, pick, out);
}

bool TargetList2(const Picker& p, uint32_t id, TargetList& out, World& w) {
  const Slot* sp = SlotOf(p, id);
  if (!sp) return false;
  const Slot& s = *sp;
  const Entry& b = s.entries[s.best];
  const Vec3 h = HeroPosition(w);
  const Vec3 u = HeroUp(w);
  const sf bpx = b.point.x, bpy = b.point.y, bpz = b.point.z;
  sf x = bpx - h.x;
  const sf dy0 = bpy - h.y, dz0 = bpz - h.z;
  const sf d = dy0 * u.y + x * u.x + dz0 * u.z;
  x = x - d * u.x;
  sf y = dy0 - sf(u.y) * d;
  sf z = dz0 - sf(u.z) * d;
  sf bd = fmax_sse(fmax_sse(fabs_bits(z), fabs_bits(y)), fabs_bits(x));
  if (!(bd > sf(0.0f))) {
    bd = 0.0f;
  } else {
    const sf k = sf(1.0f) / bd;
    y = y * k;
    x = x * k;
    z = z * k;
    bd = sqrt_ss((y * y + x * x) + z * z) * bd;
  }
  sf best = -1.0f;
  uint32_t pick = 0;
  if (s.count == 0) return false;
  for (uint32_t i = 0; i < s.count; ++i) {
    const Entry& e = s.entries[i];
    if (b.handle == e.handle || sf(0.0f) > sf(e.score)) continue;
    const sf ex = e.point.x, ez = e.point.z;
    const sf m = fmax_sse(fabs_bits(ez - h.z), fabs_bits(ex - h.x));
    const sf k = sf(1.0f) / m;
    const sf a = (ez - h.z) * k;
    const sf c = (ex - h.x) * k;
    const sf l = sqrt_ss(a * a + c * c);
    const sf dxz = sf(0.0f) < m ? l * m : sf(0.0f);
    if (fabs_bits(bd - dxz) > sf(1.5f)) continue;
    sf wy = sf(e.point.y) - bpy, wx = ex - bpx, wz = ez - bpz;
    sf sep = fmax_sse(fmax_sse(fabs_bits(wz), fabs_bits(wy)), fabs_bits(wx));
    if (!(sep > sf(0.0f))) {
      sep = 0.0f;
    } else {
      const sf q = sf(1.0f) / sep;
      wy = wy * q;
      wz = wz * q;
      wx = wx * q;
      const sf l2 = sqrt_ss((wy * wy + wx * wx) + wz * wz);
      const sf j = sf(1.0f) / l2;
      sep = l2 * sep;
      wx = wx * j;
      wy = wy * j;
      wz = wz * j;
      if (sf(2.0f) < sep) continue;
    }
    sf mx = (bpx + ex) * sf(0.5f) - h.x, my = (sf(e.point.y) + bpy) * sf(0.5f) - h.y, mz = (bpz + ez) * sf(0.5f) - h.z;
    const sf mm = fmax_sse(fmax_sse(fabs_bits(mz), fabs_bits(my)), fabs_bits(mx));
    if (sf(0.0f) < mm) {
      const sf q = sf(1.0f) / mm;
      my = my * q;
      mz = mz * q;
      mx = mx * q;
      const sf j = sf(1.0f) / sqrt_ss((my * my + mx * mx) + mz * mz);
      mx = j * mx;
      my = j * my;
      mz = j * mz;
    }
    const sf cs = fabs_bits((my * wy + mx * wx) + mz * wz);
    if (cs > sf(0.5f)) continue;
    const sf dt = fmin_sse(fmax_sse(fabs_bits(bd - sep) * sf(0.16666667f), sf(0.0f)), sf(1.0f));
    const sf at = fmin_sse(fmax_sse(sf(1.0f) - cs, sf(0.0f)), sf(1.0f));
    const sf v = (sf(1.0f) - dt) * sf(0.4f) + at * sf(0.6f);
    if (best < v) {
      pick = i;
      best = v;
    }
  }
  if (!(sf(0.0f) <= best)) return false;
  return Append(s, pick, out);
}

bool TargetList3(const Picker& p, uint32_t id, TargetList& out, World& w) {
  const Slot* sp = SlotOf(p, id);
  if (!sp) return false;
  const Slot& s = *sp;
  const Entry& b = s.entries[s.best];
  const Vec3 h = HeroPosition(w);
  const Vec3 u = HeroUp(w);
  const sf bx = b.point.x, by = b.point.y, bz = b.point.z;
  sf best = -1.0f;
  uint32_t pick = 0;
  if (s.count == 0) return false;
  for (uint32_t i = 0; i < s.count; ++i) {
    const Entry& e = s.entries[i];
    if (b.handle == e.handle || sf(0.0f) > sf(e.score)) continue;
    const sf x = sf(e.point.x) - bx, y = sf(e.point.y) - by, z = sf(e.point.z) - bz;
    const sf l2 = (y * y + x * x) + z * z;
    if (!(sf(0.0001f) < l2)) continue;
    const sf t = ((sf(h.y) - by) * y + (sf(h.x) - bx) * x + (sf(h.z) - bz) * z) / l2;
    if (!(sf(0.0f) < t && t < sf(1.0f))) continue;
    const sf len = sqrt_ss(fmax_sse(l2, sf(0.0f)));
    const sf r = fmax_sse(len * sf(0.35f), sf(0.2f));
    const sf mid = sf(0.5f) - fabs_bits(t - sf(0.5f));
    sf qx = sf(h.x) - (t * x + bx);
    const sf lim = (mid + mid) * (r - sf(0.2f)) + sf(0.2f);
    sf qy = sf(h.y) - (t * y + by);
    sf qz = sf(h.z) - (t * z + bz);
    const sf hd = (qx * u.x + qy * u.y) + qz * u.z;
    qx = qx - hd * u.x;
    qy = qy - hd * u.y;
    qz = qz - hd * u.z;
    const sf d2 = (qy * qy + qx * qx) + qz * qz;
    if (d2 > lim * lim) continue;
    const sf a = fmin_sse(fmax_sse(d2 / (r * r), sf(0.0f)), sf(1.0f));
    const sf c = fmin_sse(fmax_sse(len * sf(0.083333336f), sf(0.0f)), sf(1.0f));
    const sf v = (sf(1.0f) - a) * sf(0.3f) + (sf(1.0f) - c) * sf(0.7f);
    if (best < v) {
      pick = i;
      best = v;
    }
  }
  if (!(sf(0.0f) <= best)) return false;
  return Append(s, pick, out);
}

}  // namespace msm2::wamtarget
