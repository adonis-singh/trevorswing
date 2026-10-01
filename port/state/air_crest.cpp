// HeroStateWallRunTopCrest entry: TransitionWallRunTopCrest 0x1129d30 (docs/re/swing-state-machine.md, "Jump over
// ledge and wall run top crest").
#include "msm2/state_air_crest.h"

#include <cstring>

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

// Inlined ramp: (x - lo) / (hi - lo) saturated; with |hi - lo| <= 1e-4, 0 below lo, 0.5 at lo, 1 above.
sf Ramp(sf x, sf lo, sf hi) {
  const sf d = hi - lo;
  if (fabs_bits(d) > F(0x38d1b717)) return fmin_sse(fmax_sse((x - lo) / d, sf(0.0f)), sf(1.0f));
  if (!(x.v >= lo.v)) return 0.0f;
  return lo.v < x.v ? 1.0f : 0.5f;
}

sf Lerp(sf lo, sf hi, sf k) { return (hi - lo) * k + lo; }

// 0x12ded50 JumpData_SetDirection with up (0, 1, 0).
Vec3 PlaneDirUp(const Vec3& d) {
  const sf ux = 0.0f, uy = 1.0f, uz = 0.0f;
  const sf dot = (sf(d.x) * ux + sf(d.y) * uy) + sf(d.z) * uz;
  const Vec3 p{float(sf(d.x) - dot * ux), float(sf(d.y) - dot * uy), float(sf(d.z) - dot * uz)};
  const float e = F(0x3c23d70a);
  return fabs_bits(p.x) > e || fabs_bits(p.y) > e || fabs_bits(p.z) > e ? Norm(p) : p;
}

}  // namespace

bool TransitionWallRunTopCrest(float heroY, const LedgeRef& ref, float speed, bool force, uint32_t typeId,
                               TopCrestCalls& c) {
  if (!c.Pressed() && !force) return false;
  const TopCrestConfig& cfg = c.Config();
  const sf rise = fmax_sse(sf(ref.point.y) - heroY, sf(0.0f));
  sf hspeed = fmax_sse(sf(speed) + 3.0f, sf(20.0f));
  if (cfg.rows) {
    const TopCrestRow* lo = &c.Row(0);
    const TopCrestRow* hi = &c.Row(0);
    const float m = c.TrackerMomentum();
    for (uint32_t i = 1; i < cfg.rows; ++i) {
      hi = &c.Row(i);
      if (!(m >= hi->momentum)) break;
      lo = hi;
    }
    const sf k = Ramp(m, lo->momentum, hi->momentum);
    const sf target = Lerp(lo->target, hi->target, k);
    const sf maxGain = Lerp(lo->maxGain, hi->maxGain, k);
    const sf minSpeed = Lerp(lo->minSpeed, hi->minSpeed, k);
    hspeed = fmax_sse(fmin_sse(fmax_sse(target - speed, sf(0.0f)), maxGain) + speed, minSpeed);
  }
  const sf k = Ramp(hspeed, cfg.speedLo, cfg.speedHi);
  const sf time = Lerp(cfg.timeLo, cfg.timeHi, k);
  const sf riseStep = (sf(cfg.riseHi) - cfg.riseLo) * k;
  const sf up = ((rise + rise) + cfg.riseLo) + ((sf(cfg.riseLo) + riseStep) + riseStep);
  const sf invTime = sf(1.0f) / time;
  const sf vy = up * invTime;

  // 0x12f3430 on 0x12dec80 on 0x3674cd0.
  OverLedgeData d;
  std::memset(&d, 0, sizeof d);
  d.typeId = typeId;
  d.size = 0xb0;
  d.jumpGravity = F(0x7149f2ca);
  d.minStartY = F(0xf149f2ca);
  d.f7c = -1.0f;
  d.f80 = -1.0f;
  d.f84 = F(0x7149f2ca);
  d.f88 = -1.0f;
  d.f92 = 0x3e;
  d.trk97 = 0xff;
  d.launch = 1;

  d.dir = PlaneDirUp(-ref.normal);
  d.hspeed = float(hspeed);
  d.type = 7;  // 0x12df2d0
  d.gravity = float(invTime * vy);
  d.vy = float(vy);
  d.anim = 0xbbf6fd08;
  d.jumpGravity = cfg.jumpGravity;
  std::memcpy(d.handle, ref.handle, 8);  // 0x12f3530
  d.t = ref.t;
  d.flag = ref.flag != 0;
  std::memcpy(d.handle24, ref.handle, 8);  // 0x12df2f0
  d.t68 = ref.t;
  d.flag96 = ref.flag != 0;
  d.f78 = cfg.f38;
  d.height = cfg.height;
  d.launch = 0;
  d.faa = 1;
  if (!c.Request(d)) return false;

  const float blend = float(time * 1.25f);
  c.ReleaseBlend(blend, blend);
  c.SetF3d0(blend);
  c.SetF3d4(blend);
  c.SetF3d8(blend);
  c.JumpBlend(0.15f, 0.15f);
  if (!c.HeroE38()) c.ConsumeJump();
  return true;
}

}  // namespace msm2::state
