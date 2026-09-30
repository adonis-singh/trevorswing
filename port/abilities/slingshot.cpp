// Slingshot driver HeroStateSlingshotPlantLocal (docs/re/abilities/slingshot.md).
#include "msm2/abilities_slingshot.h"

#include "../math/sse.h"

namespace msm2::abilities {

using detail::F;

float PerkModify(float base, const PerkModifier& m) {
  switch (m.op) {
    case 0: return m.value;
    case 1: return float(sf(base) + m.value);
    case 2: return float(sf(base) * m.value);
    default: return base;
  }
}

void SlingshotCharge(SlingshotLocal& d, const SlingshotConfig& cfg, float dt, SlingshotChargeEnv& env) {
  const SlingshotSetup& s = d.super ? cfg.Super : cfg.Standard;
  const sf zero = s.ChargeTimeZero, full = s.ChargeTimeFull;
  const bool zip = env.ActionDown(kActionWebZip);
  const bool aim = env.ActionDown(kActionAimMode);
  d.charging = d.charging && (zip || aim);
  const PerkModifier* perk = env.FastChargePerk();
  const sf rate = perk ? PerkModify(1.0f, *perk) : 1.0f;
  sf t = d.chargeTime;
  if (d.charging) t = rate * dt + t;
  d.chargeTime = float(t);
  d.charge = Ramp(float(t), float(zero), float(full));
  d.aimReleased = aim ? 0.0f : float(sf(dt) + d.aimReleased);
  d.aimLetGo = d.aimLetGo || d.aimReleased > F(0x3d8f5c29);
}

bool SlingshotLaunch(SlingshotLocal& d, const SlingshotConfig& cfg, SlingshotLaunchEnv& env) {
  const SlingshotSetup& s = d.super ? cfg.Super : cfg.Standard;
  const sf c = d.charge;
  const sf w = sqrt_ss(c) * c;
  const zip::ExitResult r =
      zip::LaunchVelocity(s.ChargeZero, env.ChargeBoostPerk() ? s.ChargeFullBoosted : s.ChargeFull, float(w), d.aimDir);
  env.TrackerReset();
  env.TrackerLaunch(r.vel);
  env.Lockout(r.lockout);
  state::SwingJumpData jd;
  jd.gravity = r.rise_gravity;
  jd.jumpGravity = r.fall_gravity;
  jd.anim = 0x4087addd;
  jd.f20 = r.ttp;
  jd.f30 = float(fmin_sse(fmax_sse((sf(NegElev(d.aimDir)) - F(0xbfc90fdb)) * F(0x3ea2f983), sf(0.0f)), sf(1.0f)));
  if (!env.RequestSwingJump(r.vel, jd)) return false;
  env.LaunchSound();
  d.launched = 1;
  env.TrackerF33110(float(sf(r.ttp) * 0.5f));
  const MomentumMoveData& m = s.MomentumReward;
  const sf half = sf(m.DecayDelay) * 0.5f;
  env.MomentumReward(float(c * m.Boost), m.BoostCap, float((sf(m.DecayDelay) - half) * c + half), m.RetriggerDelay);
  env.AeroReward(1.0f, float(sf(s.AeroMeterMax) * c), s.AeroMeterDelay);
  return true;
}

bool SlingshotCheckTransitions(SlingshotLocal& d, const SlingshotConfig& cfg, SlingshotCheckEnv& env) {
  if (!env.Ready()) return false;
  if (d.aimLetGo && d.charging) {
    if ((d.beam172 || d.beam173) && env.TransitionBeamIdle(d.beamParam)) return true;
    if (env.TransitionIdle()) return true;
  }
  if (d.charging) return false;
  return SlingshotLaunch(d, cfg, env);
}

}  // namespace msm2::abilities
