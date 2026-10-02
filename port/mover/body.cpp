// MoveProcessorBodyStandard: the hero's capsule (docs/re/mover.md "MoveSubmit component 0xc22b410 and the
// processors").
#include "msm2/ledge.h"
#include "msm2/mover.h"
#include "msm2/wallcorner.h"
#include "msm2/wallcrawl_transitions.h"

#include <cstdlib>
#include <cstring>

#include "../math/sse.h"

namespace msm2::mover {
namespace {

using detail::V3;
using detail::S;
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

// The push of a sphere of radius r at offset d from a contact out to r plus eps.
Vec3 PushOut(sf dx, sf dy, sf dz, sf r, sf eps) {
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

// Segment a-b touching contact c on its axis: the push along the axis that puts the nearer end re past c (jbe: a
// NaN distance pushes from b).
Vec3 PushAlong(const Vec3& a, const Vec3& b, const Vec3& c, sf re) {
  const sf cx = c.x, cy = c.y, cz = c.z;
  const sf db = ((sf(b.y) - cy) * (sf(b.y) - cy) + (sf(b.x) - cx) * (sf(b.x) - cx)) + (sf(b.z) - cz) * (sf(b.z) - cz);
  const sf da = ((sf(a.y) - cy) * (sf(a.y) - cy) + (sf(a.x) - cx) * (sf(a.x) - cx)) + (sf(a.z) - cz) * (sf(a.z) - cz);
  if (!(db > da)) {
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

// 0x3525b30 (eps 0.001) and vf11's contact: the push that moves segment a-b out of contact c by radius r plus eps.
Vec3 Push(const Vec3& a, const Vec3& b, sf r, const Vec3& c, sf eps) {
  float t;
  const Vec3 p = ledge::ClosestOnSegment(a, b, c, nullptr, &t);
  const sf dx = sf(p.x) - c.x, dy = sf(p.y) - c.y, dz = sf(p.z) - c.z;
  const sf lim = 0.0001f;
  if (fabs_bits(dx) > lim || fabs_bits(dy) > lim || fabs_bits(dz) > lim) return PushOut(dx, dy, dz, r, eps);
  return PushAlong(a, b, c, r + eps);
}

bool Moved(const Vec3& a, const Vec3& b, sf lim) {
  return fabs_bits(sf(a.x) - b.x) > lim || fabs_bits(sf(a.y) - b.y) > lim || fabs_bits(sf(a.z) - b.z) > lim;
}

// The processors' virtuals the shared steps call. vf14 on the request: empty (0x152ebc0) / 0x1531170.
void Mask(const BodyProc&, BodyWorld&) {}
void Mask(const BodyCrawl&, BodyWorld& w) { w.CrawlMask(); }
// vf15 0x3524b00: the first hit, -1 without one.
int Pick(const BodyProc&, BodyWorld& w, uint64_t r) { return r ? (w.HitCount(r) > 0 ? 0 : -1) : -1; }
// vf15 0x15311a0: the hit of the lowest fraction below 1e30, the later one on ties and NaN.
int Pick(const BodyCrawl&, BodyWorld& w, uint64_t r) {
  if (!r) return -1;
  sf best = FloatFromBits(0x7149f2ca);
  int pick = -1;
  for (int i = 0; i < w.HitCount(r); ++i)
    if (!(sf(w.HitFraction(r, i)) > best)) best = w.HitFraction(r, i), pick = i;
  return pick;
}
// vf12: 0x3522ba0 sorts the hits (MoveClosestFirst), 0x1531240 nothing.
void Sort(const BodyProc&, BodyWorld& w, uint64_t r) { w.MoveClosestFirst(r); }
void Sort(const BodyCrawl&, BodyWorld&, uint64_t) {}

// 0x3526940: the capsule morph.
template <class B>
void Morph(B& b, BodyWorld& w) {
  BodyHistory& h = *w.History();
  if (h.frozen) return;
  MoverStandard& m = *w.Mover();
  const Capsule& c = m.capsule;
  w.BodyRequest(c.filter, c.filter2);
  Mask(b, w);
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
      const Vec3 d = Push(lowN, highN, c.radius, w.HitPos(r, 0), sf(0.001f));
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
    V3s ctr = {(sf(lowO.x) + highO.x) * sf(0.5f), (sf(highO.y) + lowO.y) * sf(0.5f),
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
      Vec3 p = w.HitPos(r, 0);
      const sf ez = ctr.z - p.z, ey = ctr.y - p.y, ex = ctr.x - p.x;
      const sf q = (ex * ex + ey * ey) + ez * ez;
      const sf s = (rad + eps) / sqrt_ss(q);
      p = w.HitPos(r, 0);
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
      const sf f = fmax_sse(sf(w.HitFraction(r, 0)), kZero);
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

bool Finite(float x) { return (__builtin_bit_cast(uint32_t, x) & 0x7f800000u) != 0x7f800000u; }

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

// vf16 0x3524b30.
template <class B>
void Issue(B& b, bool async, BodyWorld& w) {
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
  Mask(b, w);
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
        const int hi = Pick(b, w, r);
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

// vf10 0x35235b0.
template <class B>
void Begin(B& b, bool async, BodyWorld& w) {
  MoverStandard& m = *w.Mover();
  b.start = m.position;
  b.target = m.queued;
  b.move = Sub(b.target, b.start);
  b.offset = m.capsule.offset;
  b.worldOffset = m.capsule.worldOffset;
  b.hasOffset = !(b.offset.x == 0.0f && b.offset.y == 0.0f && b.offset.z == 0.0f);
  const bool off = w.MoverIsStandard() && (m.bodyOff || (m.flags2 >> 29 & 1));
  b.delta = {0.0f, 0.0f, 0.0f};
  if (!(m.flags >> 26 & 1) && !off && (m.flags & 0x2000003) == 0x2000000) Morph(b, w);
  m.flags &= ~0x4000000u;
  BodyIssue(b, async, w);
  b.pending = 1;
}

// vf11's skins and advance threshold (.data 0xa1911ac / 0xa1911b0 / 0xa1911b4) and the facing limit .data 0xc22c070;
// nothing in the exe writes them.
const sf kSkin = FloatFromBits(0x3b449ba6), kSkinE0 = FloatFromBits(0x3b03126f);
const sf kAdvanceMin = FloatFromBits(0x3b03126f);
const sf kFacingLimit = 0.0f;

// 0x3523060: hit i into the mover's contact record; `push` adds to the summed push.
void Contact(BodyWorld& w, MoverStandard& m, uint64_t r, int i, const V3s* push) {
  m.f1a8 = 1;
  m.contact160 = w.HitPos(r, i);
  m.contact16c = w.HitNormal(r, i);
  m.contactFlags = w.HitFlags(r, i);
  m.contact188 = w.Hit38(r, i);
  m.contactMaterial = uint32_t(w.HitMaterial(r, i));
  m.contactValue = w.HitValue(r, i);
  m.contactEntity = w.HitEntity(r, i);
  if (m.contactEntity) w.PushEntity(r, i);
  if (push)
    m.contact178 = V3(sf(m.contact178.x) + push->x, push->y + sf(m.contact178.y), push->z + sf(m.contact178.z));
}

// vf11's inline copy of Push: the same steps in other operand orders, which show in NaN payloads.
V3s SlidePushOut(sf dx, sf dy, sf dz, sf r, sf eps) {
  const sf mm = fmax_sse(fmax_sse(fabs_bits(dz), fabs_bits(dy)), fabs_bits(dx));
  const sf k = sf(1.0f) / mm;
  const sf ky = k * dy, kx = k * dx, kz = k * dz;
  const sf len = kZero < mm ? sqrt_ss((ky * ky + kx * kx) + kz * kz) * mm : kZero;
  const sf e = fmax_sse(r - len, kZero) + eps;
  const sf q = (dx * dx + dy * dy) + dz * dz;
  const sf s = e / sqrt_ss(q);
  const bool tiny = q < kTiny;
  return {tiny ? e : s * dx, tiny ? kZero : s * dy, tiny ? kZero : s * dz};
}
V3s SlidePush(const Vec3& a, const Vec3& b, sf r, const Vec3& c, sf eps) {
  float t;
  const Vec3 p = ledge::ClosestOnSegment(a, b, c, nullptr, &t);
  const sf dx = sf(p.x) - c.x, dy = sf(p.y) - c.y, dz = sf(p.z) - c.z;
  const sf lim = 0.0001f;
  if (fabs_bits(dx) > lim || fabs_bits(dy) > lim || fabs_bits(dz) > lim) return SlidePushOut(dx, dy, dz, r, eps);
  const sf re = r + eps;
  const sf cx = c.x, cy = c.y, cz = c.z;
  const sf db = ((sf(b.y) - cy) * (sf(b.y) - cy) + (sf(b.x) - cx) * (sf(b.x) - cx)) + (sf(b.z) - cz) * (sf(b.z) - cz);
  const sf da = ((sf(a.y) - cy) * (sf(a.y) - cy) + (sf(a.x) - cx) * (sf(a.x) - cx)) + (sf(a.z) - cz) * (sf(a.z) - cz);
  if (!(db > da)) {
    const sf vx = sf(a.x) - b.x, vy = sf(a.y) - b.y, vz = sf(a.z) - b.z;
    const sf q = (vy * vy + vx * vx) + vz * vz;
    const sf s = re / sqrt_ss(q);
    const bool tiny = q < kTiny;
    return {(tiny ? re : s * vx) + (cx - b.x), (tiny ? kZero : s * vy) + (cy - b.y), (tiny ? kZero : s * vz) + (cz - b.z)};
  }
  const sf vx = sf(b.x) - a.x, vy = sf(b.y) - a.y, vz = sf(b.z) - a.z;
  const sf q = (vy * vy + vx * vx) + vz * vz;
  const sf s = re / sqrt_ss(q);
  const bool tiny = q < kTiny;
  return {(tiny ? re : vx * s) + (cx - a.x), (tiny ? kZero : vy * s) + (cy - a.y), (tiny ? kZero : vz * s) + (cz - a.z)};
}

// 0x3526510: the capsule ends at the mover's target (both the low end with +0x154 bit 9).
void TargetEnds(const BodyProc& b, BodyWorld& w, MoverStandard& m) {
  m.bodyLow = AddOffset(w, Add(EndLow(w, m), m.target), b.offset, b.worldOffset);
  m.bodyHigh = m.flags & 0x200 ? m.bodyLow : AddOffset(w, Add(EndHigh(w, m), m.target), b.offset, b.worldOffset);
}

// vf11 0x3523740.
template <class B>
bool Slide(B& b, float dt, BodyWorld& w) {
  MoverStandard& m = *w.Mover();
  const Capsule& c = m.capsule;
  const Vec3 surface = m.pubSurfaceNormal;
  const uint64_t r = w.Ready(b.castHandle) ? w.AsyncResult(b.castHandle) : b.castResult;
  const int hi = Pick(b, w, r);
  const bool hit = hi != -1;
  if (hit) Sort(b, w, r);
  const sf ux = m.up.x, uy = m.up.y, uz = m.up.z;
  bool done = (m.flags & 3) != 0;
  if (hit && (m.flags >> 22 & 1)) {
    const Vec3 n = w.HitNormal(r, hi);
    if (-((ux * n.x + uy * n.y) + uz * n.z) > kFacingLimit) done = true;
  }
  BodyHistory& h = *w.History();
  auto finish = [&](const Vec3 target) {
    h.prev = h.last;
    h.last = b.start;
    m.target = target;
    TargetEnds(b, w, m);
    return false;
  };
  if (!hit || done) return finish(b.target);
  m.f1a8 = 1;
  const bool bw = b.worldOffset;
  const Vec3 lowS = AddOffset(w, Add(EndLow(w, m), b.start), b.offset, bw);
  const Vec3 highS = AddOffset(w, Add(EndHigh(w, m), b.start), b.offset, bw);
  const Vec3 startO = AddOffset(w, b.start, b.offset, bw);

  // The hit normal and its part across up.
  const Vec3 n = Norm(w.HitNormal(r, hi));
  const sf dn = (ux * n.x + uy * n.y) + uz * n.z;
  const sf hy = sf(n.y) - uy * dn, hx = sf(n.x) - ux * dn, hz = sf(n.z) - uz * dn;
  const sf hm = fmax_sse(fabs_bits(hx), fmax_sse(fabs_bits(hz), fabs_bits(hy)));
  sf hnx = hx / hm, hny = hy / hm, hnz = hz / hm;
  const sf hs = sqrt_ss((hny * hny + hnx * hnx) + hnz * hnz);
  const sf hlen = kZero < hm ? hm * hs : kZero;
  if (kZero < hm) {
    const sf k = sf(1.0f) / hs;
    hnx = hnx * k, hny = hny * k, hnz = hnz * k;
  } else {
    hnx = hx, hny = hy, hnz = hz;
  }

  // The move and its length.
  const sf mx = sf(b.target.x) - b.start.x, my = sf(b.target.y) - b.start.y, mz = sf(b.target.z) - b.start.z;
  const sf mm = fmax_sse(fmax_sse(fabs_bits(mz), fabs_bits(my)), fabs_bits(mx));
  const sf qx = mx / mm, qy = my / mm, qz = mz / mm;
  const sf ms = sqrt_ss((qx * qx + qy * qy) + qz * qz);
  const sf mlen = kZero < mm ? mm * ms : kZero;

  sf f = w.HitFraction(r, hi);
  f = f >= sf(0.0001f) ? sf(w.HitFraction(r, hi)) : kZero;
  const sf fl = f * mlen;
  const uint32_t e0 = m.flags & 0xe0;
  const sf skin = e0 == 0 ? kSkin : kSkinE0;
  const Vec3 p = w.HitPos(r, hi);
  V3s adv = {kZero, kZero, kZero}, push = {kZero, kZero, kZero};
  if (fl >= kAdvanceMin) {
    const sf a = fl - skin;
    const sf q = (mx * mx + my * my) + mz * mz;
    const sf s = a / sqrt_ss(q);
    const bool tiny = q < kTiny;
    adv = {tiny ? a : mx * s, tiny ? kZero : my * s, tiny ? kZero : mz * s};
  } else {
    sf rad = c.radius;
    if (m.flags & 0x4000) {
      sf dx = sf(lowS.x) - p.x, dy = sf(lowS.y) - p.y, dz = sf(lowS.z) - p.z;
      const sf dd = (ux * dx + uy * dy) + uz * dz;
      const sf nd = -dd;
      if (!(nd >= sf(-0.001f))) rad = sqrt_ss(fmax_sse(rad * rad - nd * nd, kZero));
      dx = dx - ux * dd, dy = dy - uy * dd, dz = dz - uz * dd;
      push = SlidePushOut(dx, dy, dz, rad, skin);
    } else {
      push = SlidePush(lowS, highS, rad, p, skin);
    }
    f = kZero;
  }

  // The rest of the move slides along the hit.
  sf rx = kZero, ry = kZero, rz = kZero;
  bool stopped = false;
  if (e0 == 0) {
    sf dx = mx, dy = my, dz = mz;
    if (kZero < mm) {
      const sf k = sf(1.0f) / ms;
      dx = k * qx, dy = k * qy, dz = k * qz;
    }
    const sf one = 1.0f;
    auto slide = [&](sf nx, sf ny, sf nz) {
      const sf t = fmin_sse(fmax_sse(one - f, kZero), one);
      rx = mx * t, ry = my * t, rz = mz * t;
      const sf d = (ny * ry + nx * rx) + nz * rz;
      if (!(d >= kZero)) rx = rx - d * nx, rz = rz - d * nz, ry = ry - d * ny;
    };
    if ((sf(0.05f) < mlen && sf(0.4f) < fabs_bits((dy * uy + dx * ux) + dz * uz)) || (m.flags >> 4 & 1))
      slide(n.x, n.y, n.z);
    else if (sf(0.05f) < hlen)
      slide(hnx, hny, hnz);
    if (!((ry * b.move.y + rx * b.move.x) + rz * b.move.z >= kZero)) {
      rx = ry = rz = kZero;
      stopped = true;
    }
  }

  // Away from the hit across up at +0x7c.
  if (!(sf(0.0001f) >= c.pushSpeed)) {
    const Vec3 q = w.HitPos(r, hi);
    const sf dx = sf(m.position.x) - q.x, dy = sf(m.position.y) - q.y, dz = sf(m.position.z) - q.z;
    const sf k = (ux * dx + uy * dy) + uz * dz;
    const sf ax = dx - k * ux, ay = dy - k * uy, az = dz - k * uz;
    const sf l2 = (ay * ay + ax * ax) + az * az;
    if (l2 > sf(0.0001f)) {
      const sf s = (sf(dt) * c.pushSpeed) / sqrt_ss(l2);
      push = {s * ax + push.x, s * ay + push.y, s * az + push.z};
    }
  }

  const V3s ns = {(adv.x + startO.x) + push.x, (adv.y + startO.y) + push.y, (adv.z + startO.z) + push.z};
  if (c.rounds && b.steps >= c.rounds) {
    h.prev = h.last;
    h.last = SubOffset(w, V3(ns), b.offset, bw);
    m.target = h.last;
    m.contact178 = {0.0f, 0.0f, 0.0f};
    Contact(w, m, r, hi, nullptr);
    TargetEnds(b, w, m);
    return false;
  }
  b.target = SubOffset(w, V3(ns.x + rx, ns.y + ry, ns.z + rz), b.offset, bw);
  b.start = SubOffset(w, V3(ns), b.offset, bw);
  Contact(w, m, r, hi, &push);
  if (stopped || b.steps >= c.rounds) return finish(b.start);
  if (w.MoverIsStandard() && w.Resolver() && !(m.flags & 0x800003)) {
    Vec3 off = {0.0f, 0.0f, 0.0f};
    if (!(m.flags2 & 0x10000)) {
      off = c.offset;
      if (!c.worldOffset) {
        const Mat4 a = w.ActorXform();
        const sf ox = off.x, oy = off.y, oz = off.z;
        off = V3((oy * a.r[1].x + ox * a.r[0].x) + oz * a.r[2].x, (oy * a.r[1].y + ox * a.r[0].y) + oz * a.r[2].y,
                 (oy * a.r[1].z + ox * a.r[0].z) + oz * a.r[2].z);
      }
    }
    if (w.Resolve(b.start, b.target, surface, off, e0 == 0)) return finish(b.start);
  }
  BodyIssue(b, false, w);
  return true;
}

// vf13's capsule save into the history.
void Save(const BodyProc& b, BodyWorld& w) {
  const MoverStandard& m = *w.Mover();
  BodyHistory& h = *w.History();
  h.up = m.up;
  h.offset = b.offset;
  h.high = EndHigh(w, m);
  h.low = EndLow(w, m);
  h.radius = m.capsule.radius;
  h.worldOffset = b.worldOffset;
  h.frozen = 0;
}

// vf13 0x3524970.
template <class B>
void Collect(B& b, float dt, BodyWorld& w) {
  if (!b.pending) {
    b.castResult = 0;
    return;
  }
  while (BodySlide(b, dt, w)) ++b.steps;
  MoverStandard& m = *w.Mover();
  if (!(m.flags & 0x100)) {
    const Vec3& g = m.groundOffset;
    m.target = V3(sf(m.target.x) + g.x, sf(m.target.y) + g.y, sf(m.target.z) + g.z);
    if (m.f1a8) m.contact160 = V3(sf(g.x) + m.contact160.x, sf(g.y) + m.contact160.y, sf(m.contact160.z) + g.z);
  }
  if ((m.flags & 3) == 0 && m.constraint) std::abort();  // platform 0x3509670 vf10; the hero has none
  Save(b, w);
  b.steps = 0;
  b.pending = 0;
  b.castResult = 0;
}

// 0x15315b0: the crawl shape.
const float* Shape(BodyCrawl& b, const Vec3& up, BodyWorld& w) {
  if (b.crawlFlags & 4) return b.shapes[4];
  if (b.crawlFlags & 2) return b.shapes[3];
  if (w.ActorQuery()) return b.shapes[0];
  return wallcrawl::Across(up, {0.0f, 1.0f, 0.0f}) ? b.shapes[1] : b.shapes[2];
}

// 0x15314d0: the shape blended from `from` while the timer is nonzero (a NaN timer counts as zero); the offset is
// left as it was.
const float* Blend(BodyCrawl& b, const Vec3& up, BodyWorld& w) {
  const sf one = 1.0f;
  const sf k = one - fmin_sse(fmax_sse(sf(b.timer) + b.timer, kZero), one);
  const float* s = Shape(b, up, w);
  if (!(b.timer < 0.0f || b.timer > 0.0f)) return s;
  b.blend[2] = float((sf(s[2]) - b.from[2]) * k + b.from[2]);
  b.blend[0] = float((sf(s[0]) - b.from[0]) * k + b.from[0]);
  b.blend[1] = float((sf(s[1]) - b.from[1]) * k + b.from[1]);
  return b.blend;
}

// 0x15317d0: the queued position pulled back toward the corners.
void CornerPull(BodyCrawl& b, BodyWorld& w) {
  MoverStandard& m = *w.Mover();
  if (!(b.crawlFlags & 1) || (m.flags & 3)) return;
  const sf eps = 0.001f;
  if (!(fabs_bits(sf(m.queued.x) - m.position.x) > eps || fabs_bits(sf(m.queued.y) - m.position.y) > eps ||
        fabs_bits(sf(m.queued.z) - m.position.z) > eps))
    return;
  const sf dt = w.FrameDt();
  const sf lim = (sf(0.75f) * sf(0.9f)) / sf(Cos(FloatFromBits(0x3ec90fdb)));  // .data 0x99c187c; 22.5 deg
  const sf one = 1.0f;
  for (int i = 0; i < 8; ++i) {
    const wallcorner::Record& e = w.CornerRecord(i);
    if (!e.valid || e.sameSide) continue;
    const Vec3& P = m.position;
    const Vec3& Q = m.queued;
    const sf qx = sf(e.point.x) - Q.x, px = sf(e.point.x) - P.x, py = sf(e.point.y) - P.y;
    const sf pz = sf(e.point.z) - P.z, qy = sf(e.point.y) - Q.y, qz = sf(e.point.z) - Q.z;
    sf my = sf(Q.y) - P.y, mx = sf(Q.x) - P.x, mz = sf(Q.z) - P.z;
    const sf pyz = fmax_sse(fabs_bits(pz), fabs_bits(py));
    const sf pm = fmax_sse(fabs_bits(px), pyz);
    const sf nx = px / pm, ny = py / pm, nz = pz / pm;
    const sf ps = sqrt_ss((ny * ny + nx * nx) + nz * nz);
    const sf distP = kZero < pm ? ps * pm : kZero;
    const sf qm = fmax_sse(fmax_sse(fabs_bits(qz), fabs_bits(qy)), fabs_bits(qx));
    const sf kq = one / qm;
    const sf ay = qy * kq, az = qz * kq, ax = qx * kq;
    const sf distQ = kZero < qm ? sqrt_ss((ay * ay + ax * ax) + az * az) * qm : kZero;
    if (distQ >= lim) continue;
    if (sf(w.CornerMaxAngle()) * FloatFromBits(0x3c8efa35) >= e.angle) continue;
    sf dx = px, dy = py, dz = pz;
    if (pm > kZero) {
      const sf k = one / ps;
      dx = k * nx, dy = k * ny, dz = k * nz;
    }
    const sf q = (dx * dx + dy * dy) + dz * dz;
    const sf iq = one / q;
    const bool tiny = !(kTiny < fabs_bits(q));
    const sf proj = tiny ? kZero : ((mx * dx + my * dy) + mz * dz) * iq;
    const sf along = ((dy * proj) * dy + (proj * dx) * dx) + (dz * proj) * dz;
    const sf idt = one / dt;
    const sf cap = fmax_sse((lim - distP) * idt, kZero);
    sf back = kZero;
    if (along > kZero) {
      const sf cut = fmin_sse(lim - distQ, along);
      mx = mx - cut * dx, mz = mz - cut * dz, my = my - dy * cut;
    } else {
      back = -(idt * along);
    }
    const sf pt = m.pubMoveTime;
    const sf ip = kZero < pt ? one / pt : kZero;
    const sf vx0 = (sf(m.actorDelta.x) - m.pub178.x) - m.velocity.x;
    const sf vy0 = (sf(m.actorDelta.y) - m.pub178.y) - m.velocity.y;
    const sf vz0 = (sf(m.actorDelta.z) - m.pub178.z) - m.velocity.z;
    const sf u = tiny ? kZero : (((vy0 * ip) * dy + (vx0 * ip) * dx) + (vz0 * ip) * dz) * iq;
    const sf vx = u * dx, vy = dy * u, vz = u * dz;
    sf speed = kZero;
    if (!(distP >= lim) && !((vx * dx + dy * vy) + vz * dz > kZero)) {
      const sf vm = fmax_sse(fmax_sse(fabs_bits(vz), fabs_bits(vy)), fabs_bits(vx));
      const sf k = one / vm;
      const sf a = k * vy, c = k * vz, bx = k * vx;
      const sf len = kZero < vm ? sqrt_ss((a * a + bx * bx) + c * c) * vm : kZero;
      speed = Approach(float(len), 0.5f, 2.0f, 2.0f, float(dt));
    }
    const sf s = fmin_sse(fmax_sse(speed - back, kZero), cap) * dt;
    m.queued.y = float((my - dy * s) + P.y);
    m.queued.z = float((mz - dz * s) + P.z);
    m.queued.x = float((mx - s * dx) + P.x);
  }
}

}  // namespace

void BodyInit(BodyProc& b, BodyWorld& w) {
  const Mat4 a = w.ActorXform();
  const Vec3 p{a.r[3].x, a.r[3].y, a.r[3].z};
  b = BodyProc{};
  b.castHandle = 0xffff;
  b.reuseHandle = 0xffff;
  b.start = p;
  BodyHistory& h = *w.History();
  h = BodyHistory{};
  h.last = h.prev = p;
  h.up = {0.0f, 1.0f, 0.0f};
  h.frozen = 1;
}

void BodyBegin(BodyProc& b, bool async, BodyWorld& w) { Begin(b, async, w); }
void BodyIssue(BodyProc& b, bool async, BodyWorld& w) { Issue(b, async, w); }
bool BodySlide(BodyProc& b, float dt, BodyWorld& w) { return Slide(b, dt, w); }
void BodyCollect(BodyProc& b, float dt, BodyWorld& w) { Collect(b, dt, w); }
void BodySave(const BodyProc& b, BodyWorld& w) { Save(b, w); }
void BodyTargetEnds(const BodyProc& b, BodyWorld& w) { TargetEnds(b, w, *w.Mover()); }

void BodyBegin(BodyCrawl& b, bool async, BodyWorld& w) {
  CornerPull(b, w);
  Begin(b, async, w);
}

void BodyIssue(BodyCrawl& b, bool async, BodyWorld& w) {
  MoverStandard& m = *w.Mover();
  Capsule& c = m.capsule;
  if (async) {
    b.savedHigh = c.highHeight, b.savedLow = c.lowHeight, b.savedRadius = c.radius;
  } else {
    c.highHeight = b.savedHigh, c.lowHeight = b.savedLow, c.radius = b.savedRadius;
  }
  w.CrawlRequest(c.filter);
  w.CrawlMask();
  const Vec3 move = V3(sf(b.target.x) - b.start.x, sf(b.target.y) - b.start.y, sf(b.target.z) - b.start.z);
  const Vec3 low = Add(EndLow(w, m), b.start);
  const Vec3 up = m.up;
  const float* blend = Blend(b, up, w);
  const float* shape = Shape(b, up, w);
  if (blend == shape) blend = nullptr;
  sf fx = kZero, fy = kZero, fz = kZero;  // .data 0xa0199a0, zero; nothing writes it
  Vec3 row;
  float scale;
  if (w.ActorForward(&row, &scale)) {
    const sf k = sf(scale) > kZero ? sf(1.0f) / scale : kZero;
    fz = k * row.z, fy = k * row.y, fx = k * row.x;
  }
  // The capsule from a, the low end plus the shape's offset along the forward, to `high - low` along up.
  auto cast = [&](const float* s, const Vec3& a, uint32_t& handle) -> uint64_t {
    const sf d = sf(s[1]) - s[0];
    const Vec3 e = V3(d * up.x + a.x, sf(a.y) + d * up.y, sf(a.z) + d * up.z);
    if (async) {
      handle = w.IssueCrawlCast(a, e, s[2], move);
      return 0;
    }
    handle = 0xffff;
    return w.CrawlCast(a, e, s[2], move);
  };
  const sf o = shape[3];
  b.crawlResult[0] = cast(shape, V3(fx * o + low.x, fy * o + low.y, fz * o + low.z), b.crawlHandle[0]);
  if (blend) {
    const sf ob = blend[3];
    b.crawlResult[1] = cast(blend, V3(ob * fx + low.x, ob * fy + low.y, fz * ob + low.z), b.crawlHandle[1]);
  } else {
    b.crawlHandle[1] = 0xffff;
    b.crawlResult[1] = 0;
  }
  Issue(b, async, w);
  w.BodyRequestEnd();
}

bool BodySlide(BodyCrawl& b, float dt, BodyWorld& w) {
  MoverStandard& m = *w.Mover();
  uint64_t r1 = b.crawlResult[0], r2 = b.crawlResult[1];
  if (w.Ready(b.crawlHandle[0])) {
    r1 = w.Result(b.crawlHandle[0]);
    r2 = w.Result(b.crawlHandle[1]);
  }
  uint64_t r = r1;
  if (!(kZero >= sf(b.timer))) {
    if (!r1) b.timer = 0.0f;
    r = r1 ? r2 : 0;
  }
  Capsule& c = m.capsule;
  if (!r) {
    b.castHandle = 0xffff, b.castResult = 0;
  } else if (Pick(b, w, r) != -1) {
    b.castHandle = 0xffff, b.castResult = r;
    const float* s = Blend(b, m.up, w);
    const sf rad = c.radius;
    c.highHeight = float(rad + c.highHeight);
    c.lowHeight = float(sf(c.lowHeight) - rad);
    c.radius = s[2];
  }
  const bool more = Slide(b, dt, w);
  c.lowHeight = b.savedLow, c.highHeight = b.savedHigh, c.radius = b.savedRadius;
  return more;
}

void BodyCollect(BodyCrawl& b, float dt, BodyWorld& w) { Collect(b, dt, w); }

}  // namespace msm2::mover
