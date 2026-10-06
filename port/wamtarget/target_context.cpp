// 0xfc97e0: the target part of the WAM attack context (docs/re/wam-targets.md).
#include "msm2/wam_target.h"

namespace msm2::wamtarget {
namespace {

// 0xfcc590: the context cleared (bits 0 and 1 of +0x50 only; +0x04 and +0x19..+0x1b kept).
void Clear(TargetContext& t) {
  t.bits &= 0xfc;
  t.handle = 0;
  t.actor = 0;
  t.wamTarget = 0;
  t.comboTags = 0;
  t.entryFlags = 0;
  t.location = 0;
  t.ranged = 0;
  t.dirXZ = {0.0f, 0.0f, 0.0f};
  t.distXZ = 0.0f;
  t.dy = 0.0f;
  t.facing = 0.0f;
  t.height = 0.0f;
  t.wamFlags = 0;
  t.resultId = 0;
}

}  // namespace

void FillContext(TargetContext& t, const ContextQuery& q, ContextWorld& w) {
  const Actor a = w.ActorOf(q.handle);
  if (!a) {
    Clear(t);
    if (!w.UseOwnLocation()) return;
    int32_t type;
    t.location = w.Location(w.OwnHandle(), &type) ? type : 4;
    return;
  }
  int32_t type;
  const bool hasLocation = w.Location(q.handle, &type);
  TargetInfo info{};
  w.Info(a, &info);
  t.handle = q.handle;
  t.actor = a;
  t.wamTarget = info.hasWamTarget ? info.wamTarget : 0;
  t.resultId = q.resultId;
  t.entryFlags = q.entryFlags;
  t.location = hasLocation ? type : 4;
  t.ranged = 0;
  t.height = info.hasMover ? info.moverHeight : 0.0f;
  t.wamFlags = info.hasWamTarget ? info.wamFlags : 0x2000;
  t.bits = uint8_t((t.bits & 0xfe) | (w.HitReact(a) ? 1 : 0));
  uint64_t tags;
  if (w.ComboTags(a, &tags)) t.comboTags = tags;
  if (w.MoveTags(q.handle, &tags)) t.comboTags |= tags;
  uint8_t r[4];
  if (!(q.entryFlags & 1) && w.Ranged(q.handle, r)) {
    // 0xfc9a40..0xfc9aaa: +0x95 a, +0xb5 b, +0xd5 c, +0xf5 d.
    if (!r[0]) {
      if (!r[1])
        t.ranged = (r[2] && r[3]) ? 2 : 3;
      else
        t.ranged = r[2] ? 1 : 3;
    } else if (r[1]) {
      t.ranged = r[2] ? 0 : 3;
    } else {
      t.ranged = (r[2] && r[3]) ? 2 : 3;
    }
  }
  const Vec3 h = w.HeroPosition();
  sf x = sf(q.point.x) - h.x, z = sf(q.point.z) - h.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  sf dist = 0.0f;
  if (sf(0.0f) < m) {
    const sf s = sf(1.0f) / m;
    x = s * x;
    z = s * z;
    const sf l = sqrt_ss(z * z + x * x);
    const sf k = sf(1.0f) / l;
    z = z * k;
    x = x * k;
    dist = l * m;
  }
  t.distXZ = float(dist);
  t.dirXZ = {float(x), 0.0f, float(z)};
  t.dy = float(sf(q.point.y) - h.y);
  // The target's facing toward the hero: the angle between its forward and -dir, signed by (fz'*-dx - fx'*-dz).
  const sf ndx = -sf(t.dirXZ.x), ndz = -sf(t.dirXZ.z);
  sf dot, fz, fx;
  if (const Transform* tf = w.TransformOf(a)) {
    // Both scale the forward by 1/len when len > 0 (vcomiss / jbe; a NaN length gives 0): the dot product by k,
    // the sign test by 0 * row or a second 1/len.
    const sf k = sf(0.0f) < tf->scale.z ? sf(1.0f) / tf->scale.z : sf(0.0f);
    dot = ((k * tf->m.r[2].x) * ndx + (-sf(t.dirXZ.y)) * (k * tf->m.r[2].y)) + (k * tf->m.r[2].z) * ndz;
    if (sf(0.0f) < tf->scale.z) {
      const sf j = sf(1.0f) / tf->scale.z;
      fz = j * tf->m.r[2].z;
      fx = j * tf->m.r[2].x;
    } else {
      fz = sf(0.0f) * tf->m.r[2].z;
      fx = sf(0.0f) * tf->m.r[2].x;
    }
  } else {
    dot = ndz;
    fz = 1.0f;
    fx = 0.0f;
  }
  const sf c = fmin_sse(fmax_sse(dot, sf(-1.0f)), sf(1.0f));
  const sf deg = sf(crt_acosf(float(c))) * sf(57.295776f);
  t.facing = float(sf(0.0f) <= fz * ndx - fx * ndz ? deg : -deg);
  const int stairs = w.Stairs(a);
  if (stairs < 0) return;
  t.bits = uint8_t((t.bits & 0xfd) | (stairs ? 2 : 0));
}

}  // namespace msm2::wamtarget
