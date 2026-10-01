#include "msm2/abilities_dive.h"

namespace msm2::abilities {

namespace {
constexpr float kPressWindow = 0.25f;  // 0x3e800000
constexpr float kHoldMin = 0.35f;      // 0x3eb33333
constexpr float kLongHold = 0.6f;
constexpr float kMaxCap = 30.0f;

void RaiseCaps(FallDiveLocal& d, float dt, float rate) {
  sf step = sf(dt) * sf(rate);
  d.f24c = float(fmin_sse(step + sf(d.f24c), sf(kMaxCap)));
  d.f250 = float(fmin_sse(step + sf(d.f250), sf(kMaxCap)));
}
}  // namespace

bool FallCanAutoDive(const FallDiveLocal& d, uint32_t tm7c0, float minHeight, FallDiveEnv& env) {
  if ((tm7c0 >> 8 & 1) || (tm7c0 >> 7 & 1)) return false;
  if (d.prevType == 0x3e && !(env.TimeInState() > 0.2f)) return false;
  if (0.75f >= d.procF3a4) return false;
  if (d.diveEntered) return false;
  return env.HeightAboveGround() >= minHeight;
}

bool DiveButton(FallDiveEnv& env) {
  bool pressed = env.Pressed(kActionFallDive, kPressWindow);
  bool held = env.Held(kActionFallDive, kHoldMin, -1.0f, false);
  bool longHeld = env.Held(kActionFallDive, kHoldMin, -1.0f, true) && env.HoldTime(kActionFallDive) > kLongHold;
  return held || longHeld || pressed;
}

bool DiveInput(uint8_t trk76d, FallDiveEnv& env) {
  if (trk76d >> 1 & 1) return true;
  return env.HasInput() && DiveButton(env);
}

bool JumpCanDive(float f29c, uint32_t tm7c0, float minHeight, JumpDiveEnv& env) {
  if ((tm7c0 >> 8 & 1) || (tm7c0 >> 7 & 1)) return false;
  if (!(env.HeightAboveGround() >= minHeight)) return false;
  if (!(env.TimeInPhase() > f29c)) return false;
  if (!(env.TimeInState() > 0.3f)) return false;
  return !(0.8f >= env.ProcessorF3a4());
}

void JumpDiveUpdate(uint8_t& f374, float& gravity, float vy, float f29c, uint8_t trk76d, uint32_t tm7c0,
                    float minHeight, JumpDiveEnv& env) {
  if (f374) return;
  if (!(env.TimeInState() >= 0.3f)) return;
  const bool input = DiveInput(trk76d, env);
  const bool can = JumpCanDive(f29c, tm7c0, minHeight, env);
  if (!input || !can) {
    f374 = 0;
    return;
  }
  f374 = 1;
  if (0.1f >= vy) return;
  const sf g = gravity;
  gravity = float(fmax_sse(g * sf(1.5f), sf(30.0f)) + g);
}

void FallDiveUpdate(FallDiveLocal& d, float dt, uint8_t trk76d, uint32_t tm7c0, float minHeight, FallDiveEnv& env) {
  d.procF3a4 = env.ProcessorF3a4();
  bool input = d.skipInput || (trk76d >> 1 & 1);
  if (!input && env.HasInput()) input = DiveButton(env);
  bool autoDive = FallCanAutoDive(d, tm7c0, minHeight, env);
  if (input && (d.diveEntered || autoDive)) {
    d.noWallRun = 1;
    env.ProcessorSetDive();
    RaiseCaps(d, dt, 5.0f);
    d.diving = 1;
    d.type = 0xc;
    if (!d.diveEntered) env.DiveEnterEffects();
    d.diveEntered = 1;
    return;
  }
  if (!(trk76d >> 2 & 1) && 0.0f > d.vy) {
    RaiseCaps(d, dt, 3.0f);
    d.diving = 0;
  }
}

bool TransitionAirDive(state::TransitionManager& tm, double clock, const SwingFailDiveData& cfg,
                       const AirDiveMover& mover, uint32_t w0, AirDiveEnv& env) {
  using state::TmGet;
  float timer = TmGet<float>(tm, kTmFailTimer);
  if (TmGet<uint8_t>(tm, kTmAirDive)) return false;
  if (0.0001f > timer) return false;
  if (!(clock >= TmGet<double>(tm, kTmAd8))) return false;
  if (tm.f7d0 >> 8 & 1) return false;
  if (env.AssistMode()) return false;
  if (cfg.FailTime > timer) return false;
  if (cfg.MinGroundHeight > mover.height) return false;
  sf above = sf(1e30f);
  if (mover.hasGround) above = sf(TmGet<float>(tm, kTmHeroY)) - sf(mover.groundY);
  if (!(above >= sf(cfg.MinGroundHeight) + sf(4.0f))) return false;
  if (env.BlockedByVolume()) return false;
  if (!env.Ready258()) return false;
  AirDiveRequest r{w0, 0x34, tm.heroVel, kAnimAirToDive};
  if (!env.Request(r)) return false;
  state::TmSet<uint8_t>(tm, kTmAirDive, 2);
  return true;
}

void AirDiveEnter(AirDiveLocal& d, const Vec3& vel, uint32_t anim, float exitTime) {
  d.anim = anim;
  d.entryVel = vel;
  d.exitTime = exitTime;
  sf h = LenXZ_MaxXZ(sf(vel.x), sf(vel.z));
  sf down = fabs_bits(fmin_sse(sf(vel.y), sf(0.0f)));
  sf hs = fmax_sse(fmin_sse(fmax_sse(sf(26.0f) - h, sf(0.0f)), sf(5.0f)) + h, sf(12.0f));
  sf vs = fmin_sse(fmax_sse(sf(38.0f) - down, sf(0.0f)), sf(22.0f)) + down;
  XZ dir = NormXZ_MaxZ0X(sf(vel.x), sf(vel.z));
  d.exitVel = {float(dir.x * hs), float(-vs), float(dir.z * hs)};
}

bool AirDiveCheckTransitions(const AirDiveLocal& d, AirDiveCheckEnv& env) {
  const state::HeroObj50& h = env.Hero50();
  if ((h.fa0 & 1) && !(h.fa8 & 1) && env.Hero50Time() < d.exitTime) return false;
  AirDiveFall f;
  f.entity = env.EntityId();
  f.type = 0xb;
  f.startY = env.StartY();
  f.time = env.TimeInState();
  f.f68 = env.F2fcf0();
  f.vel = d.exitVel;
  return env.Fall(f);
}

}  // namespace msm2::abilities
