// Charged jump build-up (HeroTraversalTracker, docs/re/abilities/charge-jump.md).
#include "msm2/abilities_charge_jump.h"

#include "../math/sse.h"

namespace msm2::abilities {

using detail::F;

namespace {
const sf kEps = F(0x38d1b717);   // 0.0001
const sf kFull = F(0x3f7ff972);  // 0.9999
}  // namespace

void ChargeJumpUpdate(ChargeJumpTimers& t, uint8_t& ready, uint8_t& hud, uint8_t& input, const ChargeJumpTmBits& tm,
                      const ChargeJumpSetupHead& standard, const ChargeJumpSetupHead& indoors, float dt,
                      ChargeJumpEnv& env) {
  const bool enabled = !((tm.f7c4 >> 14) & 1);
  ready &= 0xfe;
  if (!env.HasA0() || !enabled || ((tm.f7c0 >> 5) & 1)) {
    input = 0;
    t.charge = 0.0f;
    return;
  }
  const bool was = !(kEps >= sf(t.charge));
  bool alt = false;
  env.AltBinding(&alt);
  bool heldA = alt || ((tm.f802 >> 6) & 1);
  bool heldB = alt || ((tm.f803 >> 1) & 1);

  bool is[6] = {};
  if (env.HasState())
    for (int s = 0; s < 6; s++) is[s] = env.StateIs(ChargeJumpState(s));
  const bool idle = is[int(ChargeJumpState::Idle)], beam = is[int(ChargeJumpState::BeamBase)];
  bool allowed = true;
  if (!(is[0] || is[1] || is[2] || is[3] || is[4] || is[5])) {
    heldA = heldB = false;
    allowed = false;
  }
  const sf sinceA = heldA ? sf(0.0f) : sf(dt) + t.sinceA;
  t.sinceA = float(sinceA);
  const sf sinceB = heldB ? sf(0.0f) : sf(dt) + t.sinceB;
  t.sinceB = float(sinceB);

  sf ch = t.charge;
  const bool wasFull = ch > kFull;
  if (heldA && heldB) {
    const ChargeJumpSetupHead& s = ((tm.f7ff >> 2) & 1) ? indoors : standard;
    sf time = s.ChargeTime;
    if (const PerkModifier* p = env.FastChargePerk()) time = PerkModify(float(time), *p);
    ch = fmin_sse(sf(dt) / fmax_sse(time, F(0x3a83126f)) + t.charge, sf(1.0f));
    t.charge = float(ch);
  } else if (sinceA > F(0x3df5c28f) || sinceB > sf(0.5f) || !allowed) {
    t.charge = 0.0f;
    ch = 0.0f;
  }

  const bool charged = ch > kEps;
  if (charged) {
    if (!was) env.Event(kEventChargeStart);
  } else if (was) {
    env.Event(kEventChargeEnd);
  }
  if (!wasFull && ch > kFull) env.Event(kEventChargeFull);

  input = enabled;
  const bool canJump = enabled || env.GroundProbe();
  ready = (ready & 0xfe) | (charged && canJump);

  if (idle || beam) {
    if (canJump && charged) {
      env.HudShow(!(hud & 0x80));
      hud |= 0x80;
      return;
    }
    if (!canJump && charged) return;
  }
  if (hud & 0x80) {
    env.HudHide();
    hud &= 0x7f;
  }
}

bool ChargeJumpReady(float charge, const ChargeJumpTmBits& tm, const ChargeJumpSetupHead& standard,
                     const ChargeJumpSetupHead& indoors) {
  const ChargeJumpSetupHead& s = ((tm.f7ff >> 2) & 1) ? indoors : standard;
  return !(sf(s.MinCharge) - kEps >= sf(charge));
}

}  // namespace msm2::abilities
