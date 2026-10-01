// MoveProcessorGroundStandard probes (docs/re/mover.md).
#include "msm2/mover_ground.h"

#include <utility>

namespace msm2::mover {

namespace {

const float kTiny = FloatFromBits(0x26901d7d);  // 1e-15
const float kStep = FloatFromBits(0x3f490fdb);  // pi/4

// 0x352b260(proc, &out, mover +0x4c, mover +0x8c).
Vec3 SecondOffset(const GroundMover& m, GroundWorld& w) {
  if (!m.actorOffsetOn) {
    const sf k(m.upOffset);
    return {float(k * m.up.x), float(k * m.up.y), float(k * m.up.z)};
  }
  const Mat4 M = w.ActorXform();
  const Vec3& v = m.actorOffset;
  return {float((sf(v.y) * M.r[1].x + sf(M.r[0].x) * v.x) + sf(M.r[2].x) * v.z),
          float((sf(v.y) * M.r[1].y + sf(M.r[0].y) * v.x) + sf(M.r[2].y) * v.z),
          float((sf(v.y) * M.r[1].z + sf(M.r[0].z) * v.x) + sf(M.r[2].z) * v.z)};
}

}  // namespace

void GroundIssue(GroundProc& p, bool async, GroundWorld& w) {
  const Mat4 M = w.ActorXform();
  GroundMover m;
  if (!w.Mover(&m)) return;
  if (p.useAlt) p.base = p.altBase;
  const Vec3& up = m.up;
  Vec3 off = m.offset;
  if (!m.worldOffset) {
    const sf x(off.x), y(off.y), z(off.z);
    off = {float((y * M.r[1].x + x * M.r[0].x) + z * M.r[2].x), float((y * M.r[1].y + x * M.r[0].y) + z * M.r[2].y),
           float((y * M.r[1].z + x * M.r[0].z) + z * M.r[2].z)};
  }
  const Vec3 B = p.base;
  const Vec4& A = M.r[3];
  Vec3 P = B;
  const sf h = (sf(A.y) - B.y) * up.y + (sf(A.x) - B.x) * up.x + (sf(A.z) - B.z) * up.z;
  if (0.0f < float(h) && !p.useAlt)
    P = {float(sf(up.x) * h + B.x), float(sf(up.y) * h + B.y), float(sf(up.z) * h + B.z)};
  p.f121 = w.ActorFlag();
  const Vec3 o = SecondOffset(m, w);
  Vec3 S{float(sf(P.x) + off.x + o.x), float(sf(P.y) + off.y + o.y), float(sf(P.z) + off.z + o.z)};
  // vucomiss + jne without the parity check: a NaN component counts as zero.
  auto nonzero = [](float v) { return v < 0.0f || v > 0.0f; };
  if (nonzero(m.boxMin.x) || nonzero(m.boxMin.y) || nonzero(m.boxMin.z)) {
    const Vec3 b = p.base;
    sf sx = sf(S.x) - b.x, sy = sf(S.y) - b.y, sz = sf(S.z) - b.z;
    const sf d = sy * up.y + sx * up.x + sz * up.z;
    const sf half(0.5f);
    const sf c = ((sf(m.boxMax.y) + m.boxMin.y) * half - b.y) * up.y +
                 ((sf(m.boxMin.x) + m.boxMax.x) * half - b.x) * up.x +
                 ((sf(m.boxMax.z) + m.boxMin.z) * half - b.z) * up.z;
    if (float(c) < float(d) && !p.useAlt) {
      const sf k = c - d;
      sx = k * up.x + sx;
      sz = sf(up.z) * k + sz;
      sy = k * up.y + sy;
    }
    S = {float(sx + b.x), float(sy + b.y), float(sz + b.z)};
  }
  sf L;
  if (!(m.flags & 0x10000)) {
    L = -sf(m.length);
  } else {
    L = -(fabs_bits(sf(off.y)) + sf(p.f121 ? 5.0f : 2.0f));
  }
  const Vec3 E{float(sf(off.x) + p.base.x + L * up.x), float(sf(off.y) + p.base.y + L * up.y),
               float(sf(off.z) + p.base.z + L * up.z)};
  p.start = S;
  const sf t = sf(M.r[2].x) * up.x + sf(M.r[2].y) * up.y + sf(M.r[2].z) * up.z;
  const sf vy = sf(M.r[2].y) - t * up.y, vz = sf(M.r[2].z) - t * up.z, vx = sf(M.r[2].x) - t * up.x;
  const sf q = vx * vx + vy * vy + vz * vz;
  const sf k = sf(m.radius) / sqrt_ss(q);
  Vec3 side = float(q) < kTiny ? Vec3{m.radius, 0.0f, 0.0f} : Vec3{float(vx * k), float(vy * k), float(vz * k)};
  w.RequestSetup(p.req, m.filter);
  p.req[0x14] &= 0xfe;
  w.RequestFinish(p.req, m.filter2);
  if (!w.Paused()) {
    // The side vector turns by i*45 degrees on top of the previous turns.
    auto sideRay = [&](Vec3& s, int i) {
      s = RotateAxisAngle(s, up, float(sf(float(i)) * kStep));
      const Vec3 from{float(sf(S.x) + s.x), float(sf(S.y) + s.y), float(sf(s.z) + S.z)};
      const Vec3 to{float(sf(E.x) - S.x + from.x), float(sf(E.y) - S.y + from.y), float(sf(E.z) - S.z + from.z)};
      return std::pair{from, to};
    };
    if (!async) {
      p.result[0] = w.Sweep(S, E, m.radius);
      w.Filter(p.result[0]);
      if (!(m.flags & 0x8000)) {
        p.result[1] = w.Ray(S, E);
        w.Filter(p.result[1]);
        if (m.flags & 0x20000)
          for (int i = 0; i < 8; i++) {
            const auto [from, to] = sideRay(side, i);
            p.result[2 + i] = w.Ray(from, to);
            w.Filter(p.result[2 + i]);
          }
      }
    } else if (!p.f120 && !p.f121 && !p.f123) {
      p.f122 = p.f122 == 0;
      w.IssueSet(S, E, side, p.f122);
    } else {
      p.sweep[0] = w.IssueSweep(S, E, m.radius);
      if (!(m.flags & 0x8000)) {
        p.ray[0] = w.IssueRay(S, E);
        Vec3 s = side;
        if (m.flags & 0x20000)
          for (int i = 0; i < 8; i++) {
            const auto [from, to] = sideRay(s, i);
            p.side[0][i] = w.IssueRay(from, to);
          }
      }
      if (p.f123 && !p.f120) {
        w.IssueSet(S, E, side, true);
        p.f122 = 1;
      }
    }
  } else {
    p.sweep[0] = 0xffff;
    p.result[0] = 0;
    p.ray[0] = 0xffff;
    p.result[1] = 0;
  }
  p.f123 = 0;
  p.useAlt = 0;
}

}  // namespace msm2::mover
