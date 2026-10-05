#include <stdexcept>

#include "msm2/melee_swing_hunter.h"

namespace msm2::hunter {

namespace {
const sf kZero = 0.0f, kOne = 1.0f;

// 0x3129480(out, v, angle): v turned about +X.
Vec3 RotateX(const Vec3& v, sf angle) {
  float s, c;
  SinCos(&s, &c, float(angle));
  return {v.x, float(sf(v.y) * sf(c) - sf(v.z) * sf(s)), float(sf(v.z) * sf(c) + sf(v.y) * sf(s))};
}
// 0x3129560(out, v, angle): v turned about +Y.
Vec3 RotateY(const Vec3& v, sf angle) {
  float s, c;
  SinCos(&s, &c, float(angle));
  return {float(sf(v.x) * sf(c) + sf(v.z) * sf(s)), v.y, float(sf(v.z) * sf(c) - sf(v.x) * sf(s))};
}

// vcmpltss + vblendvps: a negative cone becomes 30.
float Cone(float cone) { return sf(cone) < kZero ? 30.0f : cone; }

void Aim(Hunter& h, float time, HunterEngine& e) {
  h.timer[0] = time;
  h.aim |= 1;
  e.SetBatchFlags(1);
  e.SetBatchFlags(0x10);
}

bool Enabled(const Hunter& h) { return !(h.enable & 2) && (h.enable & 1); }
}  // namespace

// 0xf3d860
void AimPoint(Hunter& h, const Vec3& p, float cone, float time, HunterEngine& e) {
  Aim(h, time, e);
  h.target = 0;
  h.point = p;
  h.cone = Cone(cone);
}

// 0xf3d8f0
void AimTarget(Hunter& h, uint32_t handle, float cone, float time, HunterEngine& e) {
  Aim(h, time, e);
  h.target = handle;
  h.cone = Cone(cone);
}

// 0xf3d7a0
void Reset(Hunter& h) { h.aim &= ~uint64_t(1); }

// 0xf3d9b0
bool HasResult(const Hunter& h, int32_t i) {
  if (i < 0) return false;
  if (i >= 64) throw std::logic_error("MeleeSwingPointHunter 0xf3d9b0: bit index past +0x48 not hosted");
  return (h.aim >> i & 1) && (h.found >> i & 1);
}

// 0xf3d960
Vec3 Result(const Hunter& h, int32_t i) {
  if (i < 0 || i > 2) throw std::logic_error("MeleeSwingPointHunter 0xf3d960: result index outside 0..2 not hosted");
  return h.result[i];
}

// 0xf3de10
void IssueSwingKickRays(Hunter& h, HunterEngine& e) {
  h.rayCount = 0;
  if (!(h.aim & 1)) return;
  Vec3 p;
  if (e.EntityPos(h.target, &p)) h.point = p;
  const Vec4 hero = e.HeroMatrix().r[3];
  const sf half = sf(h.cone) * sf(FloatFromBits(0x3c8efa35));  // deg -> rad
  const sf step = sf(h.cone) * sf(FloatFromBits(0x3c3ea2f2));  // 2/3 deg -> rad
  const sf tz = h.point.z, ty = sf(h.point.y) + sf(1.5f), tx = h.point.x;
  const sf len = 100.0f;
  Vec3 to[24];
  for (uint32_t i = 0; i < 6; ++i) {
    const sf yaw = sf(float(i)) * sf(FloatFromBits(0x3f20d97c));  // 0.628319
    for (uint32_t j = 0; j < 4; ++j) {
      const sf pitch = sf(float(j)) * step - half;
      const Vec3 d = RotateY(RotateX({0.0f, 1.0f, 0.0f}, pitch), yaw);
      to[h.rayCount++] = {float(len * sf(d.x) + tx), float(ty + len * sf(d.y)), float(tz + len * sf(d.z))};
    }
  }
  const Vec3 from{hero.x, float(sf(hero.y) + sf(1.5f)), hero.z};
  for (uint32_t i = 0; i < h.rayCount; ++i) h.rays[i] = e.IssueRay(from, to[i]);
}

// 0xf3ed70. The loop over the hits is unrolled by 4: the first of each group of 4 takes the max of |dy| and |dz| in
// the other order, the leftover hits (n % 4, or all when n < 4) sum the XZ dot and the squares in the other order.
void ReadSwingKickResults(Hunter& h, HunterEngine& e) {
  if (!(h.aim & 1)) return;
  if (h.rayCount > 24) throw std::logic_error("MeleeSwingPointHunter 0xf3ed70: more than 24 rays not hosted");
  Vec3 hits[24];
  uint32_t n = 0;
  for (uint32_t i = 0; i < h.rayCount; ++i) {
    Vec3 p;
    const bool hit = e.RayHit(h.rays[i], &p);
    h.rays[i] = 0xffff;
    if (hit) hits[n++] = p;
  }
  const Vec4 hero = e.HeroMatrix().r[3];
  const sf tx = h.point.x;
  const sf ax = tx - sf(hero.x), az = sf(h.point.z) - sf(hero.z);
  const uint32_t unrolled = n & ~3u;
  sf best = kZero;
  Vec3 pick{};
  for (uint32_t i = 0; i < n; ++i) {
    const Vec3& p = hits[i];
    const bool rest = i >= unrolled, first = !rest && (i & 3) == 0;
    const sf rx = sf(p.x) - sf(hero.x), rz = sf(p.z) - sf(hero.z);
    const sf dot = rest ? rz * az + rx * ax : rx * ax + rz * az;
    if (!(dot >= kZero)) continue;
    const sf dy = sf(p.y) - sf(h.point.y), dz = sf(p.z) - sf(h.point.z);
    const sf m0 = first ? fmax_sse(fabs_bits(dy), fabs_bits(dz)) : fmax_sse(fabs_bits(dz), fabs_bits(dy));
    const sf dx = sf(p.x) - tx;
    const sf m = fmax_sse(m0, fabs_bits(dx));
    sf len = kZero, ny = dy;
    if (m > kZero) {
      const sf inv = kOne / m;
      const sf sx = dx * inv, sy = rest ? inv * dy : dy * inv, sz = dz * inv;
      const sf sum = (rest ? sx * sx + sy * sy : sy * sy + sx * sx) + sz * sz;
      const sf r = sqrt_ss(sum);
      len = r * m;
      ny = sy / r;
    }
    const sf score = ny * ny * len;
    if (score > best) {
      best = score;
      pick = p;
    }
  }
  if (best > kZero) {
    h.result[0] = pick;
    h.found |= 1;
  }
}

// 0xf3d2d0, one instance
void BatchIssue(Hunter& h, HunterEngine& e) {
  if (!Enabled(h)) return;
  IssueSwingKickRays(h, e);
  // 0xf3d9e0 IssueIronWhiplashAsync
  h.iwCount2 = 0;
  h.iwCount = 0;
  if (h.aim & 6) throw std::logic_error("MeleeSwingPointHunter 0xf3d9e0: IronWhiplash rays not hosted");
}

// 0xf3d350, one instance
void BatchUpdate(Hunter& h, float dt, HunterEngine& e) {
  if (!Enabled(h)) return;
  const sf step = sf(dt) * sf(h.timeScale);
  h.found = 0;
  ReadSwingKickResults(h, e);
  // 0xf3e1e0 IronWhiplash results
  if (h.aim & 6) throw std::logic_error("MeleeSwingPointHunter 0xf3e1e0: IronWhiplash results not hosted");
  for (int k = 0; k < 3; ++k) {
    const sf t = h.timer[k];
    if (!(t > kZero)) continue;
    if (t > step || !(step >= kZero)) {
      h.timer[k] = float(t - step);
    } else {
      h.timer[k] = 0.0f;
      h.aim &= ~(uint64_t(1) << k);
    }
  }
  if (h.aim == 0) {
    e.ClearBatchFlags(1);
    e.ClearBatchFlags(0x10);
  }
}

}  // namespace msm2::hunter
