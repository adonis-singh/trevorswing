// HeroStateFallLocal batch A body 0x12d4640, vf71 0x12d39a0 and 0x12d50a0
// (docs/re/swing-state-machine.md, "Fall driver per-frame").
#include <cstring>

#include "msm2/state_fall.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

constexpr uint32_t kDodgeButton = 0x5f911068;

// Ramp weight of x over [lo, hi]; a degenerate range gives 0 below lo, 1 above it and 0.5 at lo.
sf Weight(sf x, sf lo, sf hi) {
  sf span = hi - lo;
  if (fabs_bits(span) > sf(F(0x38d1b717))) return fmin_sse(fmax_sse((x - lo) / span, sf(0.0f)), sf(1.0f));
  if (!(x >= lo)) return sf(0.0f);
  return lo < x ? sf(1.0f) : sf(0.5f);
}

}  // namespace

void FallAction(FallFrameEnv& env) {
  int mode = env.TrackerMode();
  bool ok = !((mode - 2) & ~3) && mode != 3;
  if (env.AbilityLocked(0x50) || !ok) return;
  if (env.Processor().f4d9) return;
  if (env.DodgeCount()) {
    env.DodgeContinue();
    return;
  }
  if (!env.ButtonPressed(kDodgeButton, F(0x3e4ccccd))) return;
  env.ButtonConsume(kDodgeButton);
  sf x = env.Axis(0x4453c00, F(0x3dcccccd));
  sf y = env.Axis(0x73420c96, F(0x3dcccccd));
  Mat3 m = env.CameraBasis();
  Vec3 a = Norm({m.r[0].x, 0.0f, m.r[0].z});
  m = env.CameraBasis();
  Vec3 b = Norm({m.r[1].x, 0.0f, m.r[1].z});
  Vec3 dir{0.0f, 0.0f, 0.0f};
  if (fabs_bits(x) >= sf(F(0x3e4ccccd)))
    dir = {float(x * a.x + y * b.x), float(x * a.y + y * b.y), float(x * a.z + y * b.z)};
  env.Dodge(dir);
  env.SendFallAction(dir);
}

void FallDiveMomentum(AirDriver& d, float dt, float airTime, FallFrameEnv& env) {
  const FallMomentumConfig& cfg = env.MomentumConfig();
  bool dive = d.diveEntered;
  int mode = env.TrackerMode();
  sf t;
  if (dive) {
    d.diveTime = float(sf(dt) + sf(d.diveTime));
    d.f3a4 = float(sf(dt) + sf(d.f3a4));
    t = d.diveTime;
  } else {
    d.diveTime = 0.0f;
    if (mode == 2 || mode == 4)
      d.f3a4 = float(sf(dt) + sf(d.f3a4));
    else
      d.f3a4 = 0.0f;
    t = airTime;
  }
  const FallMomentumCurve& c = dive ? cfg.dive : cfg.normal;
  sf vy = d.vy;
  sf ws = vy > sf(0.0f) ? sf(0.0f) : Weight(fabs_bits(vy), c.speedLo, c.speedHi);
  sf wt = Weight(t, c.timeLo, c.timeHi);
  sf b = (sf(c.b1) - sf(c.b0)) * ws + sf(c.b0);
  sf a = (((sf(c.a1) - sf(c.a0)) * ws + sf(c.a0)) * wt) * sf(dt);
  env.TrackerMomentum(float(a), float(b), 1.0f);

  const FallDiveConfig& dc = env.DiveConfig();
  if (sf(dc.minDiveTime) >= sf(d.diveTime)) return;
  if (sf(dc.focusRate) > sf(F(0x38d1b717)) && env.HasFocus()) env.Focus(float(sf(dc.focusRate) * sf(dt)));
  if (env.HasSlotted()) env.Slotted(float(-(sf(dt) * sf(dc.slottedRate))));
}

void FallFrameA(AirDriver& d, float dt, const float& airTime, uint8_t& camFlag, FallFrameEnv& env) {
  env.Motion(dt);
  FallAction(env);
  FallProcessor& p = env.Processor();
  if (d.diveEntered) p.f4d6 = 1;
  if (env.HasHero50()) {
    const FallEntity* e = env.Entity();
    if (e && e->id != d.entityId) d.cfgLoaded = 0;
  }
  if (FallProcessorMatch(p) && d.f3b4) {
    d.cfgLoaded = 0;
    d.f3b4 = 0;
  }
  FallDiveMomentum(d, dt, airTime, env);
  if (!(sf(F(0x38d1b717)) > sf(d.diveTime)) && !d.pitchSet) {
    uint8_t block[0x38];
    uint32_t w[14] = {0x7149f2ca, 0x7149f2ca, 0xc20c0000, 0xc1f00000, 0x7149f2ca, 0x7149f2ca, 0xc20c0000,
                      0xc1f00000, 0x3dcccccd, 0x3fc00000, 0xbf800000, 0xbf800000, 0x00000000, 0xffffffff};
    std::memcpy(block, w, sizeof block);
    env.CameraPitchLimits(block);
    d.pitchSet = 1;
  }
  sf v = FallProcessorVf28(p);
  if (d.diveEntered || (env.TimeInState() > 1.0f && v > sf(1.0f))) {
    if (!d.f3b5) camFlag = 1;
  }
}

}  // namespace msm2::state
