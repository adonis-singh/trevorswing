// MoveProcessorBodyStandard: the hero's capsule (docs/re/mover.md "MoveSubmit component 0xc22b410 and the
// processors").
#include "msm2/ledge.h"
#include "msm2/mover.h"

#include <cstring>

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

namespace {

bool Finite(float x) { return (__builtin_bit_cast(uint32_t, x) & 0x7f800000u) != 0x7f800000u; }

// vf15 0x3524b00: the first hit, -1 without one.
int PickHit(BodyWorld& w, uint64_t r) { return r ? (w.HitCount(r) > 0 ? 0 : -1) : -1; }

// Length by the largest component: m * |v / m| (0 when m <= 0).
sf ScaledLen(sf x, sf y, sf z) {
  const sf mm = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), fabs_bits(y)));
  if (!(kZero < mm)) return kZero;
  const sf k = sf(1.0f) / mm;
  const sf a = x * k, b = y * k, c = z * k;
  return mm * sqrt_ss((a * a + b * b) + c * c);
}

// Normalised through the largest component; unchanged when it is not above 0.
V3s ScaledNorm(sf x, sf y, sf z) {
  const sf mm = fmax_sse(fabs_bits(x), fmax_sse(fabs_bits(z), fabs_bits(y)));
  if (!(kZero < mm)) return {x, y, z};
  const sf k = sf(1.0f) / mm;
  const sf a = x * k, b = y * k, c = z * k;
  const sf r = sf(1.0f) / sqrt_ss((a * a + b * b) + c * c);
  return {a * r, b * r, c * r};
}

}  // namespace

void BodyIssue(BodyProc& b, bool async, BodyWorld& w) {
  MoverStandard& m = *w.Mover();
  sf fx = kZero, fy = kZero, fz = 1.0f;
  Vec3 row;
  float scale;
  if (w.ActorForward(&row, &scale)) {
    const sf k = kZero < sf(scale) ? sf(1.0f) / scale : kZero;
    fz = k * row.z, fy = k * row.y, fx = k * row.x;
  }
  auto same = [](float p, float q) { return !(p < q || q < p); };
  if ((m.flags & 0x100000) && same(b.target.x, b.start.x) && same(b.target.y, b.start.y) && same(b.target.z, b.start.z))
    return;
  const Capsule& c = m.capsule;
  w.BodyRequest(c.filter, c.filter2);
  sf dz = sf(b.target.z) - b.start.z, dy = sf(b.target.y) - b.start.y, dx = sf(b.target.x) - b.start.x;
  const sf ux = m.up.x, uy = m.up.y, uz = m.up.z;
  if ((m.flags & 3) == 0) {
    if ((m.flags >> 18 & 1) && sf(0.0001f) < ScaledLen(dx, dy, dz)) {
      const sf cosMax = Cos(m.maxSlope);
      bool ontoSide = false;
      if ((m.flags & 0x20000) && m.pubHasSides) {
        const sf a = AngleBetweenUnnorm(V3(fx, fy, fz), V3(dx, dy, dz));
        const int e = simd::cvttss_si32(simd::set_ss(detail::floor_ss(a * sf(1.2732395f)).v));
        int i = (a - sf(float(e))) < sf(0.5f) ? e : e + 1;
        i &= int(0x80000007u);
        if (i < 0) i = ((i - 1) | ~7) + 1;
        Vec3 side;
        std::memcpy(&side, (const uint8_t*)&m + offsetof(MoverStandard, pubSides) + i * 0xc, sizeof side);
        ontoSide = cosMax <= (sf(side.y) * uy + sf(side.x) * ux) + sf(side.z) * uz;
      }
      if (!ontoSide) {
        const sf ox = ux * sf(0.35f), oy = uy * sf(0.35f), oz = uz * sf(0.35f);
        const Vec3 from = V3(ox + b.target.x, oy + b.target.y, sf(b.target.z) + oz);
        const Vec3 to = V3(sf(b.target.x) - ox, sf(b.target.y) - oy, sf(b.target.z) - oz);
        const uint64_t r = w.Ray(from, to);
        const int hi = PickHit(w, r);
        if (hi != -1) {
          const Vec3 n = w.HitNormal(r, hi);
          if (Finite(n.x) && Finite(n.y) && Finite(n.z)) {
            const sf d = (ux * n.x + uy * n.y) + uz * n.z;
            if (!(d >= cosMax)) {
              const sf tz = sf(n.z) - d * uz, ty = sf(n.y) - d * uy, tx = sf(n.x) - d * ux;
              const sf mz = sf(b.target.z) - b.start.z, my = sf(b.target.y) - b.start.y;
              const sf mx = sf(b.target.x) - b.start.x;
              const sf q = (tx * tx + ty * ty) + tz * tz;
              const sf k = kTiny < fabs_bits(q) ? ((tx * mx + ty * my) + mz * tz) / q : kZero;
              const sf px = k * tx;
              if (!((px * tx + k * ty * ty) + k * tz * tz >= kZero)) {
                const sf nz = (mz - k * tz) + b.start.z, ny = (my - k * ty) + b.start.y;
                b.target.x = float((mx - px) + b.start.x);
                b.target.y = float(ny);
                b.target.z = float(nz);
                dz = nz - b.start.z, dy = ny - b.start.y, dx = sf(b.target.x) - b.start.x;
              }
            }
          }
        }
      }
    }
    if (m.pubFound && m.pubValidC) {
      const sf k = (ux * dx + uy * dy) + uz * dz;
      const sf hz = dz - uz * k, hy = dy - uy * k, hx = dx - ux * k;
      const sf hl = ScaledLen(hx, hy, hz);
      const Vec3& n1 = m.pubNormal;
      const sf t1 = (hx * n1.x + hy * n1.y) + hz * n1.z;
      const sf az = hz - t1 * n1.z, ay = hy - t1 * n1.y, ax = hx - t1 * n1.x;
      const V3s a = ScaledNorm(ax, ay, az);
      const Vec3& n2 = m.pubNormalC;
      const sf t2 = (hx * n2.x + hy * n2.y) + hz * n2.z;
      const V3s e = ScaledNorm(hx - t2 * n2.x, hy - t2 * n2.y, hz - t2 * n2.z);
      const sf s1 = (ux * a.x + uy * a.y) + uz * a.z;
      const sf s2 = (ux * e.x + uy * e.y) + uz * e.z;
      const sf one = 1.0f;
      sf tans = kZero;
      if (!(s1 >= one)) tans = s1 / sqrt_ss(fmax_sse(one - s1 * s1, kZero));
      if (!(s2 >= one)) tans = tans - s2 / sqrt_ss(fmax_sse(one - s2 * s2, kZero));
      if (sf(0.005f) < s1 && sf(0.0001f) < hl && sf(0.0001f) < tans) {
        const Vec3& p1 = m.pubPoint;
        const Vec3& p3 = m.pubPointC;
        const sf rise = (((((sf(p3.x) - p1.x) * ux + uy * (sf(p3.y) - p1.y)) + uz * (sf(p3.z) - p1.z)) -
                          c.highHeight) - c.radius) - sf(0.005f);
        const sf lim = fmax_sse(rise / tans, kZero);
        if (lim < hl) {
          const sf q = (ax * ax + ay * ay) + az * az;
          const sf kk = lim / sqrt_ss(q);
          const bool tiny = q < kTiny;
          const sf vx = tiny ? lim : kk * ax, vy = tiny ? kZero : kk * ay, vz = tiny ? kZero : kk * az;
          const sf ev = (uy * vy + ux * vx) + uz * vz;
          const sf uu = (ux * ux + uy * uy) + uz * uz;
          const sf ku = kTiny < fabs_bits(uu) ? k / uu : kZero;
          const sf nz = uz * ku + (vz - uz * ev), ny = uy * ku + (vy - uy * ev), nx = (vx - ux * ev) + ux * ku;
          b.target = V3(nx + b.start.x, ny + b.start.y, nz + b.start.z);
        }
      }
    }
  }
  const Vec3 hv = EndHigh(w, m), lv = EndLow(w, m);
  Vec3 highS = Add(hv, b.start), highT = Add(hv, b.target), lowS = Add(lv, b.start), lowT = Add(lv, b.target);
  if (b.hasOffset) {
    const bool bw = b.worldOffset;
    highS = AddOffset(w, highS, b.offset, bw);
    highT = AddOffset(w, highT, b.offset, bw);
    lowS = AddOffset(w, lowS, b.offset, bw);
    lowT = AddOffset(w, lowT, b.offset, bw);
  }
  const sf r = c.radius;
  uint64_t result = 0;
  b.castHandle = 0xffff;
  auto dist2 = [](const Vec3& p, const Vec3& q) {
    const sf x = sf(p.x) - q.x, y = sf(p.y) - q.y, z = sf(p.z) - q.z;
    return (x * x + y * y) + z * z;
  };
  const sf near = r * r * sf(0.0225f);
  if (b.reuse && !(dist2(b.reuseFrom, lowS) >= near) && !(dist2(b.reuseTo, lowT) >= near) && w.Ready(b.reuseHandle) &&
      w.Valid(b.reuseHandle)) {
    ++b.reused;
    result = w.Result(b.reuseHandle);
  } else if (!(m.flags & 0x200)) {
    Vec3 d = Sub(lowT, lowS);
    if (!((sf(d.y) * d.y + sf(d.x) * d.x) + sf(d.z) * d.z >= sf(0.0001f)))
      d = V3(fx * sf(0.001f) + d.x, fy * sf(0.001f) + d.y, fz * sf(0.001f) + d.z);
    if (!w.Paused()) {
      if (async) b.castHandle = w.IssueCapsuleCast(highS, lowS, c.radius, d);
      else result = w.CapsuleCast(highS, lowS, c.radius, d);
    }
  } else {
    if (!(dist2(lowS, lowT) >= sf(0.0001f)))
      lowT = V3(sf(lowT.x) + fx * sf(0.001f), sf(lowT.y) + fy * sf(0.001f), sf(lowT.z) + fz * sf(0.001f));
    if (!w.Paused()) {
      if (async) b.castHandle = w.IssueSweep(lowS, lowT, c.radius);
      else result = w.Sweep(lowS, lowT, c.radius);
    }
  }
  b.castResult = result;
  w.BodyRequestEnd();
}

void BodyBegin(BodyProc& b, bool async, BodyWorld& w) {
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
  BodyIssue(b, async, w);
  b.pending = 1;
}

}  // namespace msm2::mover
