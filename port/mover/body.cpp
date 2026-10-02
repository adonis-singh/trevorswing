// MoveProcessorBodyStandard: the hero's capsule (docs/re/mover.md "MoveSubmit component 0xc22b410 and the
// processors").
#include "msm2/ledge.h"
#include "msm2/mover.h"

#include "../math/sse.h"

namespace msm2::mover {
namespace {

using detail::V3;
using detail::V3s;

const sf kZero = 0.0f;
const sf kTiny = FloatFromBits(0x26901d7d);  // 1e-15

// 0x3522bb0: p plus the offset, in world space with `world`, else rotated by the actor: per axis
// (z*r2 + x*r0) + (y*r1 + p) for x, (x*r0 + z*r2) + (y*r1 + p) for y and z.
Vec3 AddOffset(BodyWorld& w, const Vec3& p, const Vec3& off, bool world) {
  if (world) return V3(sf(p.x) + off.x, sf(p.y) + off.y, sf(p.z) + off.z);
  const Mat4 a = w.ActorXform();
  const sf x = off.x, y = off.y, z = off.z;
  return V3((z * a.r[2].x + x * a.r[0].x) + (y * a.r[1].x + p.x), (x * a.r[0].y + z * a.r[2].y) + (y * a.r[1].y + p.y),
            (x * a.r[0].z + z * a.r[2].z) + (y * a.r[1].z + p.z));
}

// 0x3522e10: p less the offset.
Vec3 SubOffset(BodyWorld& w, const Vec3& p, const Vec3& off, bool world) {
  if (world) return V3(sf(p.x) - off.x, sf(p.y) - off.y, sf(p.z) - off.z);
  const Mat4 a = w.ActorXform();
  const sf x = off.x, y = off.y, z = off.z;
  return V3(sf(p.x) - ((x * a.r[0].x + y * a.r[1].x) + z * a.r[2].x),
            sf(p.y) - ((x * a.r[0].y + y * a.r[1].y) + z * a.r[2].y),
            sf(p.z) - ((x * a.r[0].z + y * a.r[1].z) + z * a.r[2].z));
}

// 0x3526300 / 0x3526400: a capsule end relative to the position.
Vec3 End(BodyWorld& w, const MoverStandard& m, const Vec3& local, float height) {
  if (m.capsule.localEnds) {
    const Mat4 a = w.ActorXform();
    const sf x = local.x, y = local.y, z = local.z;
    return V3((y * a.r[1].x + sf(a.r[0].x) * x) + sf(a.r[2].x) * z,
              (y * a.r[1].y + sf(a.r[0].y) * x) + sf(a.r[2].y) * z,
              (y * a.r[1].z + sf(a.r[0].z) * x) + sf(a.r[2].z) * z);
  }
  return V3(sf(height) * m.up.x, sf(height) * m.up.y, sf(height) * m.up.z);
}
Vec3 EndLow(BodyWorld& w, const MoverStandard& m) { return End(w, m, m.capsule.localLow, m.capsule.lowHeight); }
Vec3 EndHigh(BodyWorld& w, const MoverStandard& m) { return End(w, m, m.capsule.localHigh, m.capsule.highHeight); }

Vec3 Add(const Vec3& a, const Vec3& b) { return V3(sf(a.x) + b.x, sf(a.y) + b.y, sf(a.z) + b.z); }
Vec3 Sub(const Vec3& a, const Vec3& b) { return V3(sf(a.x) - b.x, sf(a.y) - b.y, sf(a.z) - b.z); }

// 0x3525b30: the push that moves segment a-b out of contact point c by radius r (plus 0.001).
Vec3 Push(const Vec3& a, const Vec3& b, sf r, const Vec3& c) {
  float t;
  const Vec3 p = ledge::ClosestOnSegment(a, b, c, nullptr, &t);
  const sf dx = sf(p.x) - c.x, dy = sf(p.y) - c.y, dz = sf(p.z) - c.z;
  const sf lim = 0.0001f, eps = 0.001f;
  if (fabs_bits(dx) > lim || fabs_bits(dy) > lim || fabs_bits(dz) > lim) {
    const sf mm = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
    const sf k = sf(1.0f) / mm;
    const sf ky = k * dy, kx = k * dx, kz = k * dz;
    const sf len = kZero < mm ? sqrt_ss((ky * ky + kx * kx) + kz * kz) * mm : kZero;
    const sf e = fmax_sse(r - len, kZero) + eps;
    const sf q = (dy * dy + dx * dx) + dz * dz;
    const sf s = e / sqrt_ss(q);
    const bool tiny = q < kTiny;
    return V3(tiny ? e : s * dx, tiny ? kZero : s * dy, tiny ? kZero : s * dz);
  }
  const sf re = r + eps;
  const sf cx = c.x, cy = c.y, cz = c.z;
  const sf db = ((sf(b.y) - cy) * (sf(b.y) - cy) + (sf(b.x) - cx) * (sf(b.x) - cx)) + (sf(b.z) - cz) * (sf(b.z) - cz);
  const sf da = ((sf(a.y) - cy) * (sf(a.y) - cy) + (sf(a.x) - cx) * (sf(a.x) - cx)) + (sf(a.z) - cz) * (sf(a.z) - cz);
  if (db <= da) {
    const sf vx = sf(a.x) - b.x, vy = sf(a.y) - b.y, vz = sf(a.z) - b.z;
    const sf q = (vx * vx + vy * vy) + vz * vz;
    const sf s = re / sqrt_ss(q);
    const bool tiny = q < kTiny;
    return V3((tiny ? re : vx * s) + (cx - b.x), (tiny ? kZero : s * vy) + (cy - b.y),
              (tiny ? kZero : s * vz) + (cz - b.z));
  }
  const sf vx = sf(b.x) - a.x, vy = sf(b.y) - a.y, vz = sf(b.z) - a.z;
  const sf q = (vy * vy + vx * vx) + vz * vz;
  const sf s = re / sqrt_ss(q);
  const bool tiny = q < kTiny;
  return V3((tiny ? re : vx * s) + (cx - a.x), (tiny ? kZero : s * vy) + (cy - a.y),
            (tiny ? kZero : s * vz) + (cz - a.z));
}

bool Moved(const Vec3& a, const Vec3& b, sf lim) {
  return fabs_bits(sf(a.x) - b.x) > lim || fabs_bits(sf(a.y) - b.y) > lim || fabs_bits(sf(a.z) - b.z) > lim;
}

}  // namespace

void BodyMorph(BodyProc& b, BodyWorld& w) {
  BodyHistory& h = *w.History();
  if (h.frozen) return;
  MoverStandard& m = *w.Mover();
  const Capsule& c = m.capsule;
  w.BodyRequest(c.filter, c.filter2);
  const bool bw = b.worldOffset, hw = h.worldOffset;
  Vec3 lowN = AddOffset(w, Add(EndLow(w, m), b.start), b.offset, bw);
  Vec3 highN = AddOffset(w, Add(EndHigh(w, m), b.start), b.offset, bw);
  Vec3 highO = AddOffset(w, Add(h.high, b.start), h.offset, hw);
  Vec3 lowO = AddOffset(w, Add(h.low, b.start), h.offset, hw);
  const sf hx = sf(highO.x) - highN.x, hy = sf(highO.y) - highN.y, hz = sf(highO.z) - highN.z;
  const sf lx = sf(lowO.x) - lowN.x, ly = sf(lowO.y) - lowN.y, lz = sf(lowO.z) - lowN.z;
  const Vec3 highV = EndHigh(w, m), lowV = EndLow(w, m);
  const sf lim = 0.0001f, eps = 0.001f;
  if (fabs_bits(sf(c.radius) - h.radius) > eps || lim < (hy * hy + hx * hx) + hz * hz ||
      lim < (ly * ly + lx * lx) + lz * lz) {
    sf px = kZero, py = kZero, pz = kZero;
    // One round: an overlap at `at` pushes both new ends.
    auto push = [&](const Vec3& at) {
      const uint64_t r = w.Overlap(at, c.radius);
      if (!r) return false;
      Vec3 t = Sub(SubOffset(w, lowN, b.offset, bw), lowV);
      const Vec3 d = Push(lowN, highN, c.radius, w.HitPos(r));
      t = Add(d, t);
      px = px + d.x, py = py + d.y, pz = pz + d.z;
      lowN = AddOffset(w, Add(t, lowV), b.offset, bw);
      highN = AddOffset(w, Add(highV, t), b.offset, bw);
      return true;
    };
    for (uint32_t i = 0; i < c.rounds;) {
      const bool a = push(highN);
      const bool l = push(lowN);
      if (!(a || l) || ++i >= c.rounds) break;
    }
    const Vec3 u = SubOffset(w, lowO, h.offset, hw);
    const Vec3 base = V3((sf(u.x) - h.low.x) + px, (sf(u.y) - h.low.y) + py, (sf(u.z) - h.low.z) + pz);
    lowO = AddOffset(w, Add(h.low, base), h.offset, hw);
    highO = AddOffset(w, Add(base, h.high), h.offset, hw);
  }
  if (fabs_bits(sf(h.up.x) - m.up.x) > eps || fabs_bits(sf(h.up.y) - m.up.y) > eps ||
      fabs_bits(sf(h.up.z) - m.up.z) > eps) {
    V3s ctr = {(sf(highO.x) + lowO.x) * sf(0.5f), (sf(highO.y) + lowO.y) * sf(0.5f),
               (sf(highO.z) + lowO.z) * sf(0.5f)};
    const sf dx = sf(highO.x) - lowO.x, dy = sf(highO.y) - lowO.y, dz = sf(highO.z) - lowO.z;
    const sf mm = fmax_sse(fabs_bits(dx), fmax_sse(fabs_bits(dz), fabs_bits(dy)));
    const sf k = sf(1.0f) / mm;
    const sf kz = dz * k, ky = dy * k, kx = k * dx;
    const sf len = kZero < mm ? mm * sqrt_ss((kx * kx + ky * ky) + kz * kz) : kZero;
    const sf rad = len * sf(0.5f) + c.radius;
    highO = Sub(highO, V3(ctr));
    lowO = Sub(lowO, V3(ctr));
    for (uint32_t i = 0; i < c.rounds; ++i) {
      const uint64_t r = w.Overlap(V3(ctr), float(rad));
      if (!r) break;
      Vec3 p = w.HitPos(r);
      const sf ez = ctr.z - p.z, ey = ctr.y - p.y, ex = ctr.x - p.x;
      const sf q = (ex * ex + ey * ey) + ez * ez;
      const sf s = (rad + eps) / sqrt_ss(q);
      p = w.HitPos(r);
      const bool tiny = q < kTiny;
      ctr = {(tiny ? rad + eps : s * ex) + p.x, (tiny ? kZero : s * ey) + p.y, (tiny ? kZero : s * ez) + p.z};
    }
    const Vec3& o = h.up;
    const Vec3& n = m.up;
    const Vec3 axis = V3(sf(o.y) * n.z - sf(o.z) * n.y, sf(o.z) * n.x - sf(n.z) * o.x, sf(n.y) * o.x - sf(o.y) * n.x);
    const float ang = AngleBetween(o, n);
    highO = Add(RotateAxisAngle(highO, axis, ang), V3(ctr));
    lowO = Add(RotateAxisAngle(lowO, axis, ang), V3(ctr));
  }
  if (Moved(lowN, lowO, eps) || Moved(highN, highO, eps)) {
    Vec3 d = Sub(lowN, lowO);
    const uint64_t r = w.CapsuleCast(highO, lowO, c.radius, d);
    if (r) {
      const sf f = fmax_sse(sf(w.HitFraction(r)), kZero);
      d = V3(f * d.x, f * d.y, f * d.z);
    }
    lowO = Add(d, lowO);
    highO = Add(d, highO);
  }
  lowO = SubOffset(w, lowO, b.offset, bw);
  SubOffset(w, highO, b.offset, bw);
  const Vec3 lv = EndLow(w, m);
  b.start = Sub(lowO, lv);
  b.delta = Sub(b.start, m.position);
  m.position = b.start;
  w.BodyRequestEnd();
}

void BodyBegin(BodyProc& b, BodyWorld& w) {
  MoverStandard& m = *w.Mover();
  b.start = m.position;
  b.target = m.queued;
  b.move = Sub(b.target, b.start);
  b.offset = m.capsule.offset;
  b.worldOffset = m.capsule.worldOffset;
  b.hasOffset = !(b.offset.x == 0.0f && b.offset.y == 0.0f && b.offset.z == 0.0f);
  const bool off = w.MoverIsStandard() && (m.bodyOff || (m.flags2 >> 29 & 1));
  b.delta = {0.0f, 0.0f, 0.0f};
  if (!(m.flags >> 26 & 1) && !off && (m.flags & 0x2000003) == 0x2000000) BodyMorph(b, w);
  m.flags &= ~0x4000000u;
  b.pending = 1;
}

}  // namespace msm2::mover
