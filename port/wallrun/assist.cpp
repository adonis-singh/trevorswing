// Hero::WallRunSteeringAssistant 0xb1f4dc0: reset 0xf64d70, wake 0xf65ad0, phase 0 0xf64e80 (collect 0xf65b80 with
// 0xf65b00), phase 3 0xf64f10 (0xf66080, 0xf65150, 0xf65770).
#include "msm2/wallrun_assist.h"

#include <cstring>

namespace msm2::wallrun {

namespace {

constexpr float kBig = FloatFromBits(0x7149f2ca);   // 1e30
constexpr float kStep = FloatFromBits(0x3deeeeef);  // .rdata 0x541c400, 0.11666667

// 0xf65b00 / the 0xf65b80 loop: one sweep's result into its record.
void ReadSweep(WallRunAssistSweep& r, AssistCalls& c) {
  Vec3 p, n;
  if (c.SweepResult(r.handle, &p, &n)) {
    r.pos = p;
    r.normal = n;
    r.hit = 1;
  } else {
    r.pos = {0.0f, 0.0f, 0.0f};
    r.normal = {0.0f, 0.0f, 0.0f};
    r.hit = 0;
  }
}

// Normalizes (x, z) by the max-abs scale then 1 / sqrt(z*z + x*x) when the scale is above zero (0xf66080).
void NormXZ(sf& x, sf& z) {
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  if (!(m > sf(0.0f))) return;
  const sf k = sf(1.0f) / m;
  const sf xs = k * x, zs = k * z;
  const sf r = sf(1.0f) / sqrt_ss(zs * zs + xs * xs);
  x = r * xs;
  z = r * zs;
}

}  // namespace

void AssistInit(WallRunSteeringAssistant& a) {
  a.cand_count = 0;
  std::memset(reinterpret_cast<uint8_t*>(&a) + offsetof(WallRunSteeringAssistant, up), 0, 0x1ac);
  a.f36c = kBig;
  a.f370 = kBig;
  a.active = 1;
  a.actor_xf = {{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f}, {0.0f, 0.0f, 0.0f, 1.0f}}};
  a.normal = {0.0f, 0.0f, 1.0f};
  a.flat_normal = {0.0f, 0.0f, 1.0f};
  a.dir = {1.0f, 0.0f, 0.0f};
  a.vel_dir = {0.0f, 1.0f, 0.0f};
}

void AssistWake(WallRunSteeringAssistant& a, AssistCalls& c) {
  a.active = 1;
  c.Schedule(1);
  c.Schedule(8);
}

void AssistCopyState(WallRunSteeringAssistant& a, AssistCalls& c) {
  Vec3 v, n;
  if (c.MoveState(&v, &n)) {
    a.vel_dir = v;
    a.normal = n;
    sf x = a.normal.x, z = a.normal.z;
    NormXZ(x, z);
    a.flat_normal = {float(x), 0.0f, float(z)};
    sf sx = -z, sz = a.flat_normal.x;  // NormXZ(x = -z, z = flat x)
    NormXZ(sx, sz);
    a.dir = {float(sx), 0.0f, float(sz)};
  }
  const Mat4* m = c.ActorMatrix();
  a.actor_xf = m ? *m : Mat4{{{1.0f, 0.0f, 0.0f, 0.0f}, {0.0f, 1.0f, 0.0f, 0.0f}, {0.0f, 0.0f, 1.0f, 0.0f},
                              {0.0f, 0.0f, 0.0f, 1.0f}}};
}

void AssistCandidates(WallRunSteeringAssistant& a, AssistCalls& c) {
  a.cand_count = 0;
  const AssistBox* boxes = nullptr;
  const int n = c.Boxes(c.ActorPosition(), 10.0f, &boxes);
  const Vec4& p = a.actor_xf.r[3];
  for (int i = 0; i < n && a.cand_count < 16; ++i) {
    const AssistBox& b = boxes[i];
    const sf dx = sf(p.x) - sf(b.centre.x), dz = sf(p.z) - sf(b.centre.z), dy = sf(p.y) - sf(b.centre.y);
    const sf lx = (dy * sf(b.row0.y) + dx * sf(b.row0.x)) + dz * sf(b.row0.z);
    const sf lz = (dx * sf(b.row2.x) + dy * sf(b.row2.y)) + dz * sf(b.row2.z);
    const sf zlim = sf(0.2f) + sf(b.half[2]);
    const sf below = (sf(b.centre.y) - sf(b.half[1])) - sf(p.y);
    const sf ax = fabs_bits(lx), xlim = sf(b.half[0]) + sf(1.0f);
    if (ax > xlim) continue;
    if (!(ax >= xlim)) {
      const sf over = sf(p.y) - (sf(b.centre.y) + sf(b.half[1]));
      if (over > sf(-0.5f)) a.f370 = float(fmin_sse(sf(a.f370), over));
    }
    if (fabs_bits(lz) > zlim) continue;
    if (!(below >= sf(0.0f))) continue;
    WallRunAssistCandidate& k = a.cand[a.cand_count];
    k.handle = uint32_t(b.entityIndex & 0x7ff) << 20 | (b.entitySerial & 0xfffff);
    k.local_x = float(lx);
    k.half_width = b.half[0];
    k.below = float(below);
    ++a.cand_count;
  }
  if (!c.TmAssistLocked()) return;
  const sf h = c.MoverHeight();
  const sf hb = c.MoverHeightB();
  a.f370 = float(fmin_sse(fmin_sse(hb, h), sf(a.f370)));
}

void AssistIssueSweeps(WallRunSteeringAssistant& a, AssistCalls& c) {
  std::memset(reinterpret_cast<uint8_t*>(&a) + offsetof(WallRunSteeringAssistant, up), 0, 0x1ac);
  const Vec3 lift = c.ManagerCapsuleLift();
  const Vec4& p = a.actor_xf.r[3];
  const sf bx = sf(lift.x) + sf(p.x);
  const sf by = (sf(lift.y) + sf(p.y)) + sf(1.0f);
  const sf bz = sf(lift.z) + sf(p.z);
  const Vec3 side = a.dir;
  const float radius = float(sf(c.ManagerRadius()) - sf(0.01f));
  a.up.handle = c.IssueSweep({float(bx), float(by), float(bz)}, {float(bx), float(sf(20.0f) + by), float(bz)}, radius);
  for (uint32_t i = 1; i <= 6; ++i) {
    const sf t = sf(float(i)) * sf(kStep);
    const sf sz = sf(side.z) * t, sy = sf(side.y) * t, sx = sf(side.x) * t;
    const Vec3 plus{float(sx + bx), float(sy + by), float(sz + bz)};
    const Vec3 minus{float(bx - sx), float(by - sy), float(bz - sz)};
    a.minus[i - 1].handle = c.IssueSweep(minus, {minus.x, float(sf(minus.y) + sf(20.0f)), minus.z}, radius);
    a.plus[i - 1].handle = c.IssueSweep(plus, {plus.x, float(sf(20.0f) + sf(plus.y)), plus.z}, radius);
  }
  a.issued = 1;
}

void AssistPull(WallRunSteeringAssistant& a) {
  a.f364 = 0.0f;
  a.f35c = 100.0f;
  a.f360 = 0.0f;
  const sf y0 = a.actor_xf.r[3].y;
  if (a.up.hit) a.f35c = float(sf(a.up.pos.y) - y0);
  // Per side: the largest weight, the nearest hit height and the first gap (i * 0.11666667) past the side's first
  // clear sweep or a hit above max(f36c + 6, 10). minus: xmm10 / xmm14 / xmm6, plus: xmm13 / xmm15 / xmm5.
  sf wMinus = 0.0f, wPlus = 0.0f, nearMinus = kBig, nearPlus = kBig, gapMinus = kBig, gapPlus = kBig;
  bool openMinus = false, openPlus = false;
  auto side = [&](const WallRunAssistSweep& r, uint32_t i, sf& w, sf& nearest, sf& gap, bool& open) {
    if (r.hit) {
      const bool unset = !(gap < sf(kBig) || gap > sf(kBig));
      const sf d = sf(r.pos.y) - y0;
      const sf s = fmin_sse(fmax_sse((d - sf(4.0f)) * sf(0.125f), sf(0.0f)), sf(1.0f));
      const sf v = (sf(0.7f) - sf(float(i - 1)) * sf(kStep)) * (sf(1.0f) - s);
      w = fmax_sse(v, w);
      a.f36c = float(fmin_sse(sf(a.f36c), d));
      nearest = fmin_sse(d, nearest);
      if (unset && d > fmax_sse(sf(a.f36c) + sf(6.0f), sf(10.0f))) {
        open = true;
        gap = sf(float(i)) * sf(kStep);
      }
    } else if (!(gap < sf(kBig) || gap > sf(kBig)) || open) {
      open = false;
      gap = sf(float(i)) * sf(kStep);
    }
  };
  for (uint32_t i = 1; i <= 6; ++i) {
    side(a.minus[i - 1], i, wMinus, nearMinus, gapMinus, openMinus);
    side(a.plus[i - 1], i, wPlus, nearPlus, gapPlus, openPlus);
  }
  if (a.up.hit) {
    if (!(gapPlus < sf(kBig) || gapPlus > sf(kBig)) && !(gapMinus < sf(kBig) || gapMinus > sf(kBig))) return;
    if (!(gapPlus >= gapMinus)) {
      a.f364 = float(fmax_sse(gapPlus + sf(0.1f), wMinus));
      a.f360 = float(nearMinus);
      return;
    }
    a.f364 = float(-fmax_sse(gapMinus + sf(0.1f), wPlus));
    a.f360 = float(nearPlus);
    return;
  }
  if (wMinus < sf(0.0f) || wMinus > sf(0.0f)) {
    if (wPlus < sf(0.0f) || wPlus > sf(0.0f)) return;
    a.f364 = float(wMinus);
    a.f360 = float(nearMinus);
    return;
  }
  a.f364 = float(-wPlus);
  a.f360 = float(nearPlus);
}

void AssistCollectSweeps(WallRunSteeringAssistant& a, AssistCalls& c) {
  if (!a.issued) {
    std::memset(reinterpret_cast<uint8_t*>(&a) + offsetof(WallRunSteeringAssistant, up), 0, 0x1ac);
    return;
  }
  a.issued = 0;
  ReadSweep(a.up, c);
  for (int i = 0; i < 6; ++i) {
    ReadSweep(a.minus[i], c);
    ReadSweep(a.plus[i], c);
  }
  AssistPull(a);
}

void AssistCollect(WallRunSteeringAssistant& a, AssistCalls& c) {
  a.f36c = kBig;
  AssistCollectSweeps(a, c);
  if (!a.active) c.Unschedule(1);
}

void AssistIssue(WallRunSteeringAssistant& a, AssistCalls& c) {
  a.f370 = kBig;
  a.active = c.WallState();
  if (!a.active) {
    c.Unschedule(8);
    a.cand_count = 0;
    return;
  }
  AssistCopyState(a, c);
  AssistCandidates(a, c);
  AssistIssueSweeps(a, c);
}

}  // namespace msm2::wallrun
