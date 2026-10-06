// MoveProcessorWaterStandard (docs/re/mover.md "Water").
#include "msm2/mover_water.h"

#include <cstring>

namespace msm2::mover {

namespace {

// The offset +0xbc in world space: actor rows unless +0xdc (0x352bce0, 0x352c080).
Vec3 Offset(const MoverStandard& m, WaterWorld& w) {
  const Vec3& o = m.offsetBC;
  if (m.worldBC) return o;
  const Mat4 a = w.ActorXform();
  return {float((sf(o.y) * a.r[1].x + sf(o.x) * a.r[0].x) + sf(o.z) * a.r[2].x),
          float((sf(o.y) * a.r[1].y + sf(o.x) * a.r[0].y) + sf(o.z) * a.r[2].y),
          float((sf(o.y) * a.r[1].z + sf(o.x) * a.r[0].z) + sf(o.z) * a.r[2].z)};
}

// 0x352bce0 SubmitRequest(async) with +0x80 set: the sweep and the ray, one result each.
void Submit(WaterProc& p, WaterWorld& w) {
  const MoverStandard& m = *w.Mover();
  const Vec3 o = Offset(m, w);
  const sf ax = sf(o.x) + p.pos.x, ay = sf(o.y) + p.pos.y, az = sf(o.z) + p.pos.z;
  const Vec3 from{float(ax), float(ay + m.upOffsetCC), float(az)};
  const sf down = (m.flags & 0x10000) ? fabs_bits(sf(o.y)) + sf(0.5f) : sf(m.lengthD0);
  const Vec3 to{float(ax), float(ay - down), float(az)};
  uint32_t filter2;
  std::memcpy(&filter2, m.padD8, 4);  // +0xd8
  p.sweep = w.Query(m.filterD4, filter2, from, to, m.radiusC8, p.sweepHit);
  p.ray = !(m.flags & 0x8000) && w.Query(m.filterD4, filter2, from, to, 0.0f, p.rayHit);
}

// 0x352b8c0: a valid recordB moves by the ground offset +0x128 and the lift +0x134 along up +0x104.
void Carry(MoverStandard& m) {
  if (!m.validB) return;
  const Vec3& u = m.up;
  const Vec3& l = m.groundLift;
  const sf q = (sf(u.x) * u.x + sf(u.y) * u.y) + sf(u.z) * u.z;
  const sf s = sf(FloatFromBits(0x26901d7d)) < fabs_bits(q) ? ((sf(u.y) * l.y + sf(u.x) * l.x) + sf(u.z) * l.z) / q
                                                             : sf(0.0f);
  Vec3& pt = m.recordB.point;
  const sf x = sf(m.groundOffset.x) + pt.x, y = sf(m.groundOffset.y) + pt.y;
  pt.x = float(sf(u.x) * s + x);
  pt.y = float(sf(u.y) * s + y);
  pt.z = float(sf(u.z) * s + (sf(m.groundOffset.z) + pt.z));
}

}  // namespace

void WaterUpdate(WaterProc& p, WaterWorld& w) {
  const MoverStandard& m = *w.Mover();
  if (!m.active) return;
  p.sweep = p.ray = false;
  p.pos = {float(sf(m.target.x) - m.groundOffset.x), float((sf(m.target.y) - m.groundOffset.y) - m.groundLift.y),
           float(sf(m.target.z) - m.groundOffset.z)};
  Submit(p, w);
}

void WaterProcess(WaterProc& p, WaterWorld& w) {
  MoverStandard& m = *w.Mover();
  // One hit per result: a kWaterfall hit leaves none.
  if (p.sweep && p.sweepHit.material == 0x4e) p.sweep = false;
  if (p.ray && p.rayHit.material == 0x4e) p.ray = false;
  SurfaceRecord& r = m.recordB;
  if (!p.sweep) {
    r = {};  // 0x350a900: value, entity, point, normal 0, material ~0, valid 0 (+0x24 kept)
    r.material = 0xffffffff;
    m.validB = 0;
    Carry(m);
    return;
  }
  const Vec3 o = Offset(m, w);
  WaterHit& h = p.sweepHit;
  h.pos = {float(sf(o.x) + p.pos.x), h.pos.y, float(sf(o.z) + p.pos.z)};
  uint32_t flags = h.flags;
  if (p.ray) {
    const Vec3 n1 = Norm(p.rayHit.normal), n0 = Norm(h.normal);
    const sf dy = sf(h.pos.y) - p.rayHit.pos.y, a = fmax_sse(fabs_bits(dy), sf(0.0f));
    const sf d = sf(0.0f) < a ? fabs_bits(dy / a) * a : sf(0.0f);
    if (!(float(d) >= 0.25f)) flags |= p.rayHit.flags;
    if (!(float(d) > 0.15f) && !(n1.y < n0.y) && n1.y == n1.y && n0.y == n0.y) h.normal = n1;
  }
  h.flags = flags;
  r.value = 0;
  r.entity = 0;
  r.point = h.pos;
  r.normal = h.normal;
  r.material = uint32_t(h.material);
  std::memcpy(m.pad274, &h.flags, 4);  // +0x274: recordB's flags
  m.validB = 1;
  Carry(m);
}

}  // namespace msm2::mover
