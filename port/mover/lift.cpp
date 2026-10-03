// MoverManager's lift channels: setters 0x350d190 / 0x350d2f0 / 0x350d4b0 / 0x350d030 and the update 0x350daf0.
#include "msm2/mover_lift.h"

#include <cmath>
#include <cstring>

#include "../math/sse.h"

namespace msm2::mover {
using namespace detail;

namespace {

// vucomiss + jne: equal, or unordered.
bool SameU(float a, float b) { return !(a < b) && !(a > b); }
bool SameU(const Vec3& a, const Vec3& b) { return SameU(a.x, b.x) && SameU(a.y, b.y) && SameU(a.z, b.z); }

const float kSnap = F(0x38d1b717);  // 0.0001

void Step(Lift& c, float dt) {
  c.cur = c.rate > kSnap ? StepTowardV(c.cur, c.target, float(sf(c.rate) * dt)) : c.target;
}

// The ceiling clamp of 0x350daf0 (+0xd36): the capsule's reach along the actor's up row past recordC's point is
// taken off the offset (in actor space unless the offset is world).
void Ceiling(MoverLifts& l, const MoverStandard& m, const LiftActor* actor) {
  Mat4 M{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};  // .data 0xa019980
  if (actor) {
    const Mat4& a = actor->m;
    const sf one = 1.0f, zero = 0.0f;
    const sf iz = actor->scale.z > 0.0f ? one / actor->scale.z : zero;
    const sf iy = actor->scale.y > 0.0f ? one / actor->scale.y : zero;
    const sf ix = actor->scale.x > 0.0f ? one / actor->scale.x : zero;
    M.r[0] = {float(ix * a.r[0].x), float(ix * a.r[0].y), float(ix * a.r[0].z), a.r[0].w};
    M.r[1] = {float(iy * a.r[1].x), float(iy * a.r[1].y), float(iy * a.r[1].z), a.r[1].w};
    M.r[2] = {float(iz * a.r[2].x), float(iz * a.r[2].y), float(iz * a.r[2].z), a.r[2].w};
    M.r[3] = a.r[3];
  }
  const Vec4 &r0 = M.r[0], &r1 = M.r[1], &r2 = M.r[2], &t = M.r[3];
  Vec3 off = l.capsule;
  if (!l.capsuleWorld) {
    const Vec3& c = l.capsule;
    off = {float((sf(r1.x) * c.y + sf(r0.x) * c.x) + sf(r2.x) * c.z),
           float((sf(r1.y) * c.y + sf(r0.y) * c.x) + sf(r2.y) * c.z),
           float((sf(r1.z) * c.y + sf(r0.z) * c.x) + sf(r2.z) * c.z)};
  }
  const sf d = (sf(r1.x) * off.x + sf(r1.y) * off.y) + sf(r1.z) * off.z;
  if (!(d > 0.0f)) return;
  const sf reach = (d + m.capsule.highHeight) + m.capsule.radius;
  const Vec3& p = m.recordC.point;
  const sf dist = ((sf(p.y) - t.y) * r1.y + (sf(p.x) - t.x) * r1.x) + (sf(p.z) - t.z) * r1.z;
  if (!(reach > dist)) return;
  const sf k = fmin_sse(reach - dist, d);
  sf cx = sf(r1.x) * k, cy = sf(r1.y) * k, cz = sf(r1.z) * k;
  if (!l.capsuleWorld) {
    const Mat4 inv = InverseRigid(M);
    const sf x = (cx * inv.r[0].x + cy * inv.r[1].x) + cz * inv.r[2].x;
    const sf y = (cx * inv.r[0].y + cy * inv.r[1].y) + cz * inv.r[2].y;
    const sf z = (cx * inv.r[0].z + cy * inv.r[1].z) + cz * inv.r[2].z;
    cx = x, cy = y, cz = z;
  }
  l.capsule = {float(sf(l.capsule.x) - cx), float(sf(l.capsule.y) - cy), float(sf(l.capsule.z) - cz)};
}

}  // namespace

void SetCapsuleLift(MoverLifts& l, MoverStandard& m, const Vec3& v, uint8_t world, float rate, uint8_t b1,
                    uint8_t ceiling) {
  const bool changed = !SameU(l.capsuleTarget, v) || world != l.capsuleWorld;
  l.capsuleTarget = v;
  l.capsuleRate = changed ? rate : l.capsuleRate;
  l.capsuleB1 = b1;
  l.capsuleCeiling = ceiling;
  l.capsuleWorld = world;
  if (rate >= kSnap) return;
  l.capsule = v;
  l.capsuleRate = 0.0f;
  m.capsule.offset = l.capsule;
  m.capsule.worldOffset = l.capsuleWorld;
}

void SetLift(Lift& c, Vec3& offset, uint8_t& flag, const Vec3& v, uint8_t world, float rate, uint8_t b1) {
  const bool changed = !SameU(c.target, v) || world != c.world;
  c.target = v;
  c.b1 = b1;
  c.world = world;
  if (rate > kSnap) {
    c.rate = changed ? rate : c.rate;
    return;
  }
  c.rate = 0.0f;
  c.cur = v;
  offset = c.cur;
  flag = c.world;
}

void SetRadius(MoverLifts& l, float radius, float time) {
  if (!(time > kSnap)) {
    l.radius = l.radiusFrom = l.radiusTarget = radius;
    l.radiusRate = 1000.0f;
    l.radiusT = 1.0f;
    return;
  }
  const float rate = float(sf(1.0f) / time);
  if (SameU(radius, l.radiusTarget) && SameU(rate, l.radiusRate)) return;
  l.radiusRate = rate;
  l.radiusTarget = radius;
  l.radiusFrom = l.radius;
  l.radiusT = 0.0f;
}

MoverLifts InitialLifts() {
  MoverLifts l{};
  l.radiusScale = 1.0f;
  SetRadius(l, F(0x3ecccccd), 0.0f);  // 0.4
  return l;
}

void SetBodySize(MoverLifts& l, MoverBody& b, MoverStandard& m, const BodySize& size, float scale,
                 const Vec3* actorScale) {
  const sf sy = actorScale ? actorScale->y : 1.0f, sz = actorScale ? actorScale->z : 1.0f;
  BodySize& s = b.body;
  s.bottom = float(sy * size.bottom);
  s.top = float(sy * size.top);
  s.radius = float(sz * size.radius);
  s.upOffset = float(sy * size.upOffset);
  s.length = float(sy * size.length);
  s.radiusCap = float(sz * size.radiusCap);
  SetRadius(l, s.radius, 0.25f);
  m.capsule.highHeight = float(sf(scale) * s.top);
  m.capsule.lowHeight = s.bottom;
  m.capsule.radius = s.radius;
  const float half = float(sf(s.radius) * 0.5f);
  m.capsule.rounds = 5;
  m.capsule.filter = b.capsuleFilter;
  m.upOffset = s.upOffset;
  m.length = s.length;
  m.radius = float(fmin_sse(half, s.radiusCap));
  m.filter = b.probeFilter;
  m.filterF8 = b.filterF8;
  m.upOffsetCC = float(fmax_sse(s.upOffset, 2.0f));
  m.lengthD0 = s.length;
  m.radiusC8 = float(fmin_sse(half, s.radiusCap));
  m.filterD4 = 0x11;
}

void WallFeet(MoverLifts& l, MoverStandard& m, const Vec3& v) {
  SetCapsuleLift(l, m, v, 1, 0.0f, 1, 0);
  SetLift(l.probe, m.offset, m.worldOffset, v, 1, 0.0f, 1);
  SetLift(l.lift4, m.offsetE0, m.worldE0, v, 1, 0.0f, 1);
}

void JointLift(MoverLifts& l, MoverStandard& m, const Vec3& joint) {
  if (std::fabs(joint.y) > 0.2f) return;
  const Vec3 v{joint.x, 0.0f, joint.z};
  SetLift(l.probe, m.offset, m.worldOffset, v, 0, 2.0f, 1);
  SetCapsuleLift(l, m, v, 0, 2.0f, 1, 0);
}

void UpdateLifts(MoverLifts& l, MoverStandard& m, const LiftActor* actor, float dt) {
  std::memcpy(&m.capsule.pushSpeed, &l.pushSpeed, 4);
  l.radiusT = MoveTowards(l.radiusT, 1.0f, l.radiusRate, dt);
  l.radius = float((sf(l.radiusTarget) - l.radiusFrom) * l.radiusT + l.radiusFrom);
  m.capsule.radius = float(sf(l.radius) * l.radiusScale);
  m.halfRadius = float(fmax_sse(sf(m.capsule.radius) * 0.5f, sf(0.0f)));
  m.negHigh = float(-sf(m.capsule.highHeight));
  if (m.capsule.lowHeight >= l.radiusTarget) m.capsule.radius = float(fmin_sse(m.capsule.lowHeight, m.capsule.radius));

  l.capsule = l.capsuleRate > kSnap ? StepTowardV(l.capsule, l.capsuleTarget, float(sf(l.capsuleRate) * dt))
                                    : l.capsuleTarget;
  if (l.capsuleCeiling && m.validC) Ceiling(l, m, actor);
  m.capsule.offset = l.capsule;
  m.capsule.worldOffset = l.capsuleWorld;

  Step(l.probe, dt);
  m.offset = l.probe.cur;
  m.worldOffset = l.probe.world;
  Step(l.lift3, dt);
  m.offsetBC = l.lift3.cur;
  m.worldBC = l.lift3.world;
  Step(l.lift4, dt);
  m.offsetE0 = l.lift4.cur;
  m.worldE0 = l.lift4.world;
}

}  // namespace msm2::mover
