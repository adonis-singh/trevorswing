// MoveProcessorGroundStandard probes (docs/re/mover.md).
#include "msm2/mover.h"

#include <utility>

namespace msm2::mover {

namespace {

const float kTiny = FloatFromBits(0x26901d7d);  // 1e-15
const float kStep = FloatFromBits(0x3f490fdb);  // pi/4

// 0x352b260(proc, &out, mover +0x4c, mover +0x8c).
Vec3 SecondOffset(const MoverStandard& m, MoverWorld& w) {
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

void GroundIssue(GroundProc& p, bool async, MoverWorld& w) {
  const Mat4 M = w.ActorXform();
  MoverStandard* mp = w.Mover();
  if (!mp) return;
  const MoverStandard& m = *mp;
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
  if (nonzero(m.bodyLow.x) || nonzero(m.bodyLow.y) || nonzero(m.bodyLow.z)) {
    const Vec3 b = p.base;
    sf sx = sf(S.x) - b.x, sy = sf(S.y) - b.y, sz = sf(S.z) - b.z;
    const sf d = sy * up.y + sx * up.x + sz * up.z;
    const sf half(0.5f);
    const sf c = ((sf(m.bodyHigh.y) + m.bodyLow.y) * half - b.y) * up.y +
                 ((sf(m.bodyLow.x) + m.bodyHigh.x) * half - b.x) * up.x +
                 ((sf(m.bodyHigh.z) + m.bodyLow.z) * half - b.z) * up.z;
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

void GroundAim(GroundProc& p, MoverWorld& w) {
  MoverStandard* mp = w.Mover();
  if (!mp || !mp->active) return;
  const MoverStandard& m = *mp;
  p.result[0] = p.result[1] = 0;
  const Vec3& up = m.up;
  const Vec3& l = m.groundLift;
  const sf q = (sf(up.x) * up.x + sf(up.y) * up.y) + sf(up.z) * up.z;
  const sf t = ((sf(up.y) * l.y + sf(up.x) * l.x) + sf(up.z) * l.z) / q;
  const sf s = sf(kTiny) < fabs_bits(q) ? t : sf(0.0f);
  const Vec3& o = m.groundOffset;
  p.base = {float((sf(m.target.x) - o.x) - sf(up.x) * s), float((sf(m.target.y) - o.y) - sf(up.y) * s),
            float((sf(m.target.z) - o.z) - sf(up.z) * s)};
  GroundIssue(p, true, w);
}

namespace {

const float kOne = 1.0f;

// Inline normalize, m = vmaxss(vmaxss(|z|,|y|),|x|), unchanged unless 0 < m. kFirst: the 1/m products are k*v
// (the ray normal at 0x352a900) or v*k (the sweep normal at 0x352a9a9).
template <bool kFirst>
Vec3 UnitNormal(const Vec3& n) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(sf(n.z)), fabs_bits(sf(n.y))), fabs_bits(sf(n.x)));
  if (!(m > sf(0.0f))) return n;
  const sf s = sf(kOne) / m;
  const sf x = kFirst ? s * n.x : sf(n.x) * s, y = kFirst ? s * n.y : sf(n.y) * s, z = kFirst ? s * n.z : sf(n.z) * s;
  const sf k = sf(kOne) / sqrt_ss(y * y + x * x + z * z);
  return {float(k * x), float(k * y), float(k * z)};
}

// t with v = up * t the part of d along up: (d . up)/(up . up), 0 when |up . up| <= 1e-15.
sf AlongUp(const sf dx, const sf dy, const sf dz, const Vec3& up) {
  const sf q = sf(up.x) * up.x + sf(up.y) * up.y + sf(up.z) * up.z;
  const sf t = (dy * up.y + dx * up.x + dz * up.z) / q;
  return sf(kTiny) < fabs_bits(q) ? t : sf(0.0f);
}

// vf16 0x3528cf0(proc, rec, result, sides, i).
void RecordFill(const GroundProc& p, GroundRecord& rec, uint64_t r, const Vec3* sides, int i, MoverWorld& w) {
  const MoverStandard* m = w.Mover();
  const Vec3 up = m ? m->up : Vec3{0.0f, 1.0f, 0.0f};
  rec.found = 1;
  rec.hit = w.HitPos(r, i);
  const sf h(p.hitOffset);
  rec.point = {float(sf(up.x) * h + rec.hit.x), float(sf(up.y) * h + rec.hit.y), float(h * up.z + rec.hit.z)};
  rec.normal = w.HitNormal(r, i);
  rec.hasSides = sides != nullptr;
  if (sides)
    for (int k = 0; k < 8; k++) rec.sides[k] = sides[k];
  if (uint32_t(w.HitMaterial(r, i)) != rec.material && w.MaterialComponent()) {
    const int32_t mat = w.HitMaterial(r, i);
    w.SetMaterialEntry(mat == -1 ? 0 : mat);
  }
  rec.material = uint32_t(w.HitMaterial(r, i));
  rec.part = w.HitPart(r);
  rec.flags = w.HitFlags(r, i);
  rec.f9c = w.Hit9c(r, i);
  rec.value = w.HitValue(r, i);
  rec.entity = w.HitEntity(r, i);
}

// vf17 0x3528f10(proc, force).
void GroundAdjust(bool force, MoverWorld& w) {
  MoverStandard& m = *w.Mover();
  if (!m.ground.found && !force) return;
  const Vec3& up = m.up;
  const sf s = AlongUp(sf(m.groundLift.x), sf(m.groundLift.y), sf(m.groundLift.z), up);
  Vec3& pt = m.ground.point;
  const sf x = sf(m.groundOffset.x) + pt.x, y = sf(m.groundOffset.y) + pt.y;
  pt.x = float(sf(up.x) * s + x);
  pt.y = float(sf(up.y) * s + y);
  pt.z = float(sf(m.groundOffset.z) + pt.z + sf(up.z) * s);
}

// 0x350a890.
void RecordClear(GroundRecord& rec) {
  rec.material = 0xffffffff;
  rec.point = rec.hit = rec.normal = {};
  rec.part = 0;
  for (Vec3& s : rec.sides) s = {};
  rec.value = rec.entity = 0;
  rec.sweepValid = rec.hasSides = 0;
  rec.found = 0;
  rec.f9c = 0xffffffff;
  rec.flags = 0;
}

}  // namespace

void GroundCollect(GroundProc& p, MoverWorld& w) {
  const int k = !p.f120 && !p.f121 && !p.f122 ? 1 : 0;
  const bool sweepValid = w.Ready(p.sweep[k]) || w.Ready(p.ray[k]);
  auto take = [&](int slot, uint32_t& handle) {
    p.result[slot] = w.Result(handle);
    w.Filter(p.result[slot]);
  };
  take(0, p.sweep[k]);
  take(1, p.ray[k]);
  for (int i = 0; i < 8; i++) take(2 + i, p.side[k][i]);
  MoverStandard* mp = w.Mover();
  if (!mp) return;
  MoverStandard& m = *mp;
  GroundRecord& rec = m.ground;
  const Vec3& up = m.up;
  bool found = false;
  const uint64_t r0 = p.result[0];
  if (r0 && w.HitCount(r0) > 0) {
    for (int i = 0; i < w.HitCount(r0); i++) {
      if (found || !w.HitFlags(r0, i)) continue;
      found = true;
      const Vec3 o = SecondOffset(m, w);
      const sf bx = sf(p.base.x) + o.x, by = sf(o.y) + p.base.y, bz = sf(o.z) + p.base.z;
      Vec3 off = m.offset;
      if (!m.worldOffset) {
        const Mat4 M = w.ActorXform();
        const sf x(off.x), y(off.y), z(off.z);
        off = {float((y * M.r[1].x + x * M.r[0].x) + z * M.r[2].x), float((y * M.r[1].y + x * M.r[0].y) + z * M.r[2].y),
               float((y * M.r[1].z + x * M.r[0].z) + z * M.r[2].z)};
      }
      const Vec3 hp = w.HitPos(r0, i);
      const sf t = AlongUp(sf(hp.x) - bx, sf(hp.y) - by, sf(hp.z) - bz, up);
      Vec3 P{float(t * up.x + bx), float(t * up.y + by), float(t * up.z + bz)};
      if (m.flags & 0x200000) P = {float(sf(off.x) + P.x), float(sf(off.y) + P.y), float(sf(off.z) + P.z)};
      w.SetHitPos(r0, i, P);
      uint32_t merged = w.HitFlags(r0, i);
      Vec3 table[8] = {};
      Vec3* sides = m.flags & 0x20000 ? table : nullptr;
      // The down ray (slot -1, not kept), then with flag 0x20000 the 8 side rays.
      for (int slot = -1;; slot++) {
        const uint64_t r = p.result[2 + slot];
        if (r) {
          bool done = false;
          for (int j = 0; j < w.HitCount(r) && !done; j++) {
            if (!w.HitFlags(r, j)) continue;
            done = true;
            const Vec3 nr = UnitNormal<true>(w.HitNormal(r, j));
            if (slot >= 0) table[slot] = nr;
            const Vec3 ns = UnitNormal<false>(w.HitNormal(r0, i));
            const sf sweepUp = sf(ns.x) * up.x + sf(ns.y) * up.y + sf(ns.z) * up.z;
            const sf rayUp = sf(up.x) * nr.x + sf(up.y) * nr.y + sf(up.z) * nr.z;
            const Vec3 ph = w.HitPos(r, j), ps = w.HitPos(r0, i);
            const sf u = AlongUp(sf(ps.x) - ph.x, sf(ps.y) - ph.y, sf(ps.z) - ph.z, up);
            // Robust length of up * u: 1/m before the 0 < m test.
            const sf vx = sf(up.x) * u, vy = sf(up.y) * u, vz = sf(up.z) * u;
            const sf vm = fmax_sse(fmax_sse(fabs_bits(vz), fabs_bits(vy)), fabs_bits(vx));
            const sf is = sf(kOne) / vm;
            const sf ax = vx * is, ay = vy * is, az = vz * is;
            const sf dl = sqrt_ss(ay * ay + ax * ax + az * az) * vm;
            const sf d = sf(0.0f) < vm ? dl : sf(0.0f);
            const float a = AngleBetween(ns, up);
            if (!(d >= sf(FloatFromBits(0x3e800000)))) merged |= w.HitFlags(r, j);  // 0.25
            if (m.maxSlope < a) {
              const sf lim = fmax_sse(sf(m.stepB), sf(m.stepA)) * sf(FloatFromBits(0x3f733333));  // 0.95
              if (!(d > lim) && rayUp >= sweepUp) w.SetHitNormal(r0, i, nr);
              Vec3 mv{float(sf(p.base.x) - m.position.x), float(sf(p.base.y) - m.position.y),
                      float(sf(p.base.z) - m.position.z)};
              const sf mm = fmax_sse(fmax_sse(fabs_bits(sf(mv.z)), fabs_bits(sf(mv.y))), fabs_bits(sf(mv.x)));
              if (mm > sf(0.0f)) {
                const sf s = sf(kOne) / mm;
                const sf y = sf(mv.y) * s, z = sf(mv.z) * s, x = sf(mv.x) * s;
                const sf kk = sf(kOne) / sqrt_ss(y * y + x * x + z * z);
                mv = {float(kk * x), float(kk * y), float(kk * z)};
              }
              const sf moveUp = sf(mv.x) * up.x + sf(mv.y) * up.y + sf(mv.z) * up.z;
              const sf hx = sf(p.base.x) - P.x, hy = sf(p.base.y) - P.y, hz = sf(p.base.z) - P.z;
              const sf above = hy * up.y + hx * up.x + hz * up.z;
              if ((m.flags & 0x80000) && !(moveUp >= sf(FloatFromBits(0xbdcccccd))) && !(above >= sf(0.0f)) &&
                  !(m.flags & 7)) {
                const sf q = sf(up.x) * up.x + sf(up.y) * up.y + sf(up.z) * up.z;
                const sf ratio = above / q;
                const sf s = sf(kTiny) < fabs_bits(q) ? ratio : sf(0.0f);
                m.target = {float(sf(p.base.x) - s * up.x), float(sf(p.base.y) - s * up.y),
                            float(sf(p.base.z) - s * up.z)};
              }
            } else if (!(d > sf(FloatFromBits(0x3e19999a))) && rayUp >= sweepUp) {  // 0.15
              w.SetHitNormal(r0, i, nr);
            }
          }
        }
        if (!sides || slot >= 7) break;
      }
      w.SetHitFlags(r0, i, merged);
      RecordFill(p, rec, r0, sides, i, w);
    }
  }
  bool force = (m.flags & 4) != 0;
  if (m.flags & 0x10000000) {
    uint8_t type;
    uint32_t value;
    if (!w.PathEntity(int16_t(p.path), &type, &value)) {
      p.pathMaterial = 0;
      p.path = -1;
    } else if (type == 0 || type == 4 || type == 5) {
      p.pathMaterial = type == 4 ? value : 0;
      p.path = -1;
      w.PathRelease();
    }
    uint8_t kind;
    int16_t id;
    if (rec.value >> 24 && w.Platform(rec.value & 0xffffff) && p.path == -1 &&
        w.PlatformFind(rec.part, rec.point, rec.normal, &kind, &id, &value)) {
      if (kind == 2) p.pathMaterial = value;
      if (kind == 2 || kind == 3) p.path = id;
    }
    if (p.pathMaterial) rec.material = p.pathMaterial;
  }
  if (!found) RecordClear(rec);
  if (m.flags & 4) {
    rec.point = rec.hit = m.queued;
    Vec3 row;
    float scale;
    if (w.ActorBody(&row, &scale)) {
      const sf s = sf(0.0f) < sf(scale) ? sf(kOne) / scale : sf(0.0f);
      rec.normal = {float(s * row.x), float(s * row.y), float(s * row.z)};
    } else {
      rec.normal = {0.0f, 1.0f, 0.0f};
    }
  }
  if (m.flags & 0x8000000) rec.material = p.material;
  rec.sweepValid = sweepValid;
  GroundAdjust(force, w);
}

}  // namespace msm2::mover
