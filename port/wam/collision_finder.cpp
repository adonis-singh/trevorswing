// WAMCollisionFinder's BehindTarget pass (msm2/wam_collision_finder.h), from the disassembly of 0xfbfc60, 0xfbed60,
// 0xfbeac0 and 0xfbe400 (Hex-Rays leaves the float code as assembly; Ghidra loses 0xfbed60's shared tail).
#include "msm2/wam_collision_finder.h"

#include <cstring>

#include "../rangedtarget/internal.h"

namespace msm2::wam {
using rt::rd;
using rt::rdf;
using rt::wr;
using rt::detail::Abs;
using rt::detail::C;
using rt::detail::RotateY;

namespace {
const sf kZero(0.0f), kOne(1.0f), kHalf(0.5f);
constexpr float kDeg = 0.017453292f;  // .rdata 0x52f850c

sf Neg(sf x) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, x.v) ^ 0x80000000u); }
uint32_t HandleOf(const uint8_t* object) {
  return (rd<uint16_t>(object, 8) & 0x7ffu) << 20 | (rd<uint32_t>(object, 0xc) & 0xfffffu);
}
// (x, z) scaled to unit length by the larger part first, as 0xfbed60 does it four times; unchanged when neither part
// is above 0. Returns the length (0 then).
sf FlatUnit(sf& x, sf& z) {
  const sf m = fmax_sse(fmax_sse(Abs(z), kZero), Abs(x));
  if (!(m > kZero)) return kZero;
  const sf inv = kOne / m;
  const sf sx = inv * x, sz = inv * z;
  const sf s = sqrt_ss(sz * sz + sx * sx);
  const sf q = kOne / s;
  x = q * sx, z = q * sz;
  return s * m;
}
// The two halves of a direction's score: where `v` lies in lo .. hi, clamped; a span within 0.0001: 0 below lo, 0.5
// on it, 1 above.
sf Ramp(sf v, sf lo, sf span) {
  if (Abs(span) > sf(0.0001f)) return fmin_sse(fmax_sse((v - lo) / span, kZero), kOne);
  if (!(v >= lo)) return kZero;
  return lo < v ? kOne : kHalf;
}
void Config(uint8_t* f, CollisionFinderEngine& e) {
  if (const uint8_t* c = e.MeleeConfig()) {
    wr(f, 0xdd0, rd<uint32_t>(c, 0x6dc));
    wr(f, 0xdd4, rd<uint32_t>(c, 0x6e0));
    wr(f, 0xdd8, rd<uint32_t>(c, 0x6e4));
  }
}
}  // namespace

void BehindTargetIssue(const uint8_t* f, uint8_t* rec, CollisionFinderEngine& e) {
  const uint64_t actor = e.Actor(rd<uint32_t>(rec, 0));
  const uint64_t hero = e.HeroActor();
  Vec3 up = {0.0f, 1.0f, 0.0f};
  if (const uint8_t* mover = e.Mover(actor))
    if (!(kZero >= rdf(mover, 0x6dc))) up = rd<Vec3>(mover, 0x1cc);
  wr(rec, 0x9c, rec[0x1ac] & 2 ? rd<float>(rec, 0x1a4) : rd<float>(f, 0xdd0));
  float radius;
  if (e.BodyRadius(actor, &radius)) wr(rec, 0x9c, float(sf(radius) + rdf(rec, 0x9c)));
  const uint64_t request = e.Request(actor);
  const Vec3 heroPos = e.HeroPosition();
  Vec3 pos, dir;
  if (actor == hero) {
    pos = heroPos;
    if (const uint8_t* t = e.ActorTransform(hero)) {
      const sf s = rdf(t, 0x78);
      const sf inv = s > kZero ? kOne / s : kZero;
      dir = {float(inv * rdf(t, 0x20)), float(inv * rdf(t, 0x24)), float(inv * rdf(t, 0x28))};
    } else {
      dir = {0.0f, 0.0f, 1.0f};
    }
  } else {
    pos = e.ActorPosition(actor);
    dir = Norm({float(sf(pos.x) - sf(heroPos.x)), float(sf(pos.y) - sf(heroPos.y)), float(sf(pos.z) - sf(heroPos.z))});
  }
  if (rec[0x1ac] & 1) dir = rd<Vec3>(rec, 0x198);
  const Mat3 basis = BasisFromDir(dir, {0.0f, 1.0f, 0.0f});
  const Vec3 u = !(sf(up.y) > sf(basis.r[1].y)) ? basis.r[1] : up;
  // the direction without its part along u, unit length
  const sf d = (sf(u.x) * sf(dir.x) + sf(dir.y) * sf(u.y)) + sf(dir.z) * sf(u.z);
  sf z = sf(dir.z) - d * sf(u.z);
  sf y = sf(dir.y) - d * sf(u.y);
  sf x = sf(dir.x) - sf(u.x) * d;
  const sf m = fmax_sse(Abs(x), fmax_sse(Abs(z), Abs(y)));
  if (m > kZero) {
    const sf inv = kOne / m;
    const sf sz = inv * z, sy = inv * y, sx = x * inv;
    const sf q = kOne / sqrt_ss((sx * sx + sy * sy) + sz * sz);
    z = sz * q, y = sy * q, x = sx * q;
  }
  const sf m2 = fmax_sse(Abs(x), Abs(z));
  const sf inv2 = kOne / m2;
  const sf fz = z * inv2, fx = x * inv2;
  const sf flat = kZero < m2 ? sqrt_ss(fx * fx + fz * fz) * m2 : kZero;
  const sf pitch = Neg(Atan2(float(y), float(flat)));
  const float yaw = Atan2(float(x), float(z));
  const Vec3 fwd = FromYawNegPitch(yaw, float(fmin_sse(fmax_sse(pitch, C(0xbf490fdb)), C(0x3f490fdb))), 1.0f);  // +- pi / 4
  const sf spread = rec[0x1ac] & 4 ? rdf(rec, 0x1a8) : rdf(f, 0xdd4);
  const sf step = spread * kHalf;
  sf angle = Neg(spread);
  const sf px(pos.x), py(pos.y), pz(pos.z);
  const sf y1 = py + kOne, y15 = py + sf(1.5f);
  const float kRadius = 0.2f;  // .rdata 0x53059a0
  for (uint32_t i = 0; i < 5; ++i) {
    const Vec3 v = RotateY(fwd, angle * sf(kDeg));
    wr(rec, 0x60 + 0xc * i, v);
    const sf vx(v.x), vy(v.y), vz(v.z);
    uint32_t h[4];
    {
      const sf r = rdf(rec, 0x9c);
      const sf tz = pz + vz * r, ty = y1 + r * vy, tx = r * vx + px;
      h[0] = e.IssueSweep(request, {pos.x, float(y1), pos.z}, {float(tx), float(ty), float(tz)}, kRadius);
    }
    {
      const sf r = rdf(rec, 0x9c);
      const sf tz = pz + r * vz, ty = y15 + r * vy, tx = r * vx + px;
      h[1] = e.IssueSweep(request, {pos.x, float(y15), pos.z}, {float(tx), float(ty), float(tz)}, kRadius);
    }
    {
      const sf r = rdf(rec, 0x9c);
      const sf bz = pz + r * vz, by = py + r * vy, bx = r * vx + px;
      h[2] = e.IssueSweep(request, {float(bx), float(by + kOne), float(bz)}, {float(bx), float(by - kOne), float(bz)}, kRadius);
    }
    {
      const sf r = kOne + rdf(rec, 0x9c);
      const sf bz = pz + r * vz, by = py + r * vy, bx = r * vx + px;
      h[3] = e.IssueSweep(request, {float(bx), float(by), float(bz)}, pos, kRadius);
    }
    for (uint32_t k = 0; k < 4; ++k) wr(rec, 0x10 + 4 * (4 * i + k), h[k]);
    angle = angle + step;
  }
  e.ReleaseRequest(request);
}

void BehindTargetRead(const uint8_t* f, uint8_t* rec, CollisionFinderEngine& e) {
  const uint64_t actor = e.Actor(rd<uint32_t>(rec, 0));
  if (!actor) return;
  const sf half = (rec[0x1ac] & 4 ? rdf(rec, 0x1a8) : rdf(f, 0xdd4)) * sf(kDeg);
  const bool anyAngle = rec[0x1ac] & 8;
  const sf cosSpread = anyAngle ? kZero : sf(Cos(float(half)));
  const sf cosAttack = Cos(float(sf(kDeg) * rdf(f, 0xdd8)));
  const Vec3 pos = e.ActorPosition(actor);
  const Vec3 centre = rd<Vec3>(rec, 0x78);
  sf best = C(0xf149f2ca);  // -1e30 (.rdata 0x52fb464)
  uint32_t bestType = 0, bestMaterial = 9;
  const uint8_t* bestBody = nullptr;
  sf bnx = kZero, bny = kZero, bnz = kZero, bpx = kZero, bpy = kZero, bpz = kZero;
  for (uint32_t i = 0; i < 5; ++i) {
    const Vec3 dir = rd<Vec3>(rec, 0x60 + 0xc * i);
    uint64_t r[4];
    bool hit[4];
    for (uint32_t k = 0; k < 4; ++k) r[k] = e.CollResult(rec + 0x10 + 4 * (4 * i + k));
    for (uint32_t k = 0; k < 4; ++k) hit[k] = r[k] && e.CollHitCount(r[k]) > 0;
    // a sweep that hits at its start counts 0, any other (or none) 1
    auto away = [&](uint32_t k) -> int {
      if (!hit[k]) return 1;
      const sf fr = e.CollHitFraction(r[k]);
      return fr < kZero || fr > kZero ? 1 : 0;
    };
    const int away0 = away(0), away1 = away(1);
    uint32_t type, material;
    const uint8_t* body;
    Vec3 p;
    sf nx, ny, nz;
    if (!hit[0]) {
      if (hit[1] || hit[2] || !hit[3]) continue;
      nx = Neg(dir.x), ny = Neg(dir.y), nz = Neg(dir.z);
      p = e.CollHitPosition(r[3]);
      body = e.CollHitBody(r[3]);
      material = e.CollHitMaterial(r[3]);
      type = 2;
    } else {
      const uint64_t from = hit[1] ? r[1] : r[0];
      if (!hit[1]) {
        p = e.CollHitPosition(r[0]);
        if (!(sf(p.y) - sf(pos.y) >= C(0x3f4ccccd))) continue;  // 0.8 (.rdata 0x530ba68)
      } else {
        if (Abs(sf(float(away1 - away0)) * rdf(rec, 0x9c)) > C(0x3eb33333)) continue;  // 0.35 (.rdata 0x531efac)
        p = e.CollHitPosition(away1 > away0 ? r[0] : r[1]);
      }
      const Vec3 n = e.CollHitNormal(from);
      nx = n.x, nz = n.z, ny = kZero;
      FlatUnit(nx, nz);
      body = e.CollHitBody(from);
      material = e.CollHitMaterial(from);
      if (!(Neg(nz * sf(dir.z)) - nx * sf(dir.x) >= cosSpread)) continue;
      if (!hit[1]) {
        const Vec3 to = Norm({float(sf(p.x) - sf(pos.x)), 0.0f, float(sf(p.z) - sf(pos.z))});
        if (!anyAngle && !((sf(to.x) * sf(centre.x) + sf(to.y) * sf(centre.y)) + sf(to.z) * sf(centre.z) >= cosAttack)) continue;
        type = 3;
      } else {
        sf tz = sf(p.z) - sf(pos.z), tx = sf(p.x) - sf(pos.x);
        FlatUnit(tx, tz);
        if (!anyAngle && !(tx * sf(centre.x) + tz * sf(centre.z) >= cosAttack)) continue;
        type = 1;
      }
    }
    sf tz = sf(p.z) - sf(pos.z), tx = sf(p.x) - sf(pos.x);
    const sf dist = FlatUnit(tx, tz);
    const sf angle = AngleBetweenUnnorm(centre, {float(tx), 0.0f, float(tz)});
    const sf a = Ramp(angle, half, Neg(half));
    const sf lo = fmin_sse(rdf(rec, 0x9c), kHalf);
    const sf b = Ramp(dist, lo, rdf(rec, 0x9c) - lo);
    const sf score = ((kOne - b) + a) * kHalf;
    if (!(score > best)) continue;
    best = score, bestType = type, bestBody = body, bestMaterial = material;
    bnx = nx, bny = ny, bnz = nz, bpx = p.x, bpy = p.y, bpz = p.z;
  }
  Mat4 ground = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  Mat4 inv = ground;
  if (const uint8_t* mover = e.Mover(actor)) {
    if (const uint8_t* g = e.MoverGround(mover)) {
      if (const uint8_t* m = rd<const uint8_t*>(g, 0)) std::memcpy(&ground, m, sizeof ground);
      inv = InverseAffine(ground);
      wr(rec, 0xa4, HandleOf(g));
    }
  }
  wr(rec, 0xa0, bestType);
  wr(rec, 0xac, ground);
  const sf i0(inv.r[0].x), i1(inv.r[0].y), i2(inv.r[0].z), i4(inv.r[1].x), i5(inv.r[1].y), i6(inv.r[1].z);
  const sf i8(inv.r[2].x), i9(inv.r[2].y), i10(inv.r[2].z), i12(inv.r[3].x), i13(inv.r[3].y), i14(inv.r[3].z);
  wr(rec, 0xf8, float((i0 * bnx + i4 * bny) + bnz * i8));
  wr(rec, 0xfc, float((bnx * i1 + bny * i5) + bnz * i9));
  wr(rec, 0x100, float((bnx * i2 + i6 * bny) + bnz * i10));
  wr(rec, 0xec, float((bpx * i0 + bpy * i4) + (bpz * i8 + i12)));
  wr(rec, 0xf0, float((bpx * i1 + bpy * i5) + (bpz * i9 + i13)));
  wr(rec, 0xf4, float((bpx * i2 + bpy * i6) + (bpz * i10 + i14)));
  wr(rec, 0x104, bestMaterial);
  wr(rec, 0xa8, bestBody ? HandleOf(bestBody) : 0u);
}

void CollisionFinderRead(uint8_t* f, CollisionFinderEngine& e) {
  Config(f, e);
  for (uint32_t i = 0; i < kFinderRecordCount; ++i) {
    uint8_t* rec = f + kFinderRecords + kFinderRecord * i;
    uint32_t issued = rd<uint32_t>(rec, 8);
    if (!issued && !rd<uint32_t>(rec, 4)) {
      wr<uint32_t>(rec, 0, 0);
      continue;
    }
    wr<uint64_t>(rec, 0xa0, 0);
    wr<uint32_t>(rec, 0x104, 0);
    wr<uint32_t>(rec, 0xa8, 0);
    wr(rec, 0x190, -1.0f);
    wr(rec, 0x194, -1.0f);
    wr<uint32_t>(rec, 0xc, 0);
    if (issued & 1) {
      BehindTargetRead(f, rec, e);
      wr(rec, 0xc, rd<uint32_t>(rec, 0xc) | 1);
      wr(rec, 8, issued = rd<uint32_t>(rec, 8) & ~1u);
    }
    if (issued & 2) {
      e.ClearSpaceRead(rec);
      wr(rec, 0xc, rd<uint32_t>(rec, 0xc) | 2);
      wr(rec, 8, rd<uint32_t>(rec, 8) & ~2u);
    }
  }
}

void CollisionFinderIssue(uint8_t* f, CollisionFinderEngine& e) {
  if ((f[0x25] & 2) || !(f[0x25] & 1)) return;
  Config(f, e);
  for (uint32_t i = 0; i < kFinderRecordCount; ++i) {
    uint8_t* rec = f + kFinderRecords + kFinderRecord * i;
    if (!e.Actor(rd<uint32_t>(rec, 0))) continue;
    uint32_t asked = rd<uint32_t>(rec, 4);
    if (asked & 1) {
      BehindTargetIssue(f, rec, e);
      wr(rec, 8, rd<uint32_t>(rec, 8) | 1);
      wr(rec, 4, asked = rd<uint32_t>(rec, 4) & ~1u);
    }
    if (asked & 2) {
      e.ClearSpaceIssue(rec);
      wr(rec, 8, rd<uint32_t>(rec, 8) | 2);
      wr(rec, 4, rd<uint32_t>(rec, 4) & ~2u);
    }
  }
}

}  // namespace msm2::wam
