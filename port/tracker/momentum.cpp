// HeroTraversalTracker momentum: FallMomentum 0xf2d8d0 (with 0xf2fe00 / 0xf30000), the reward 0xf37ca0, the boost
// 0xf37bf0 and the aero reward 0xf2d830.
#include "msm2/tracker.h"

namespace msm2::tracker {

namespace {
// 0xf2fe00 (off 8: +0xc00..+0xc08) and 0xf30000 (off 0xc: +0xc04..+0xc0c).
sf BonusCap(TrackerHost& h, uint32_t off, float lo, float hi) {
  const sf s = Sat(sf(h.BonusSum(off)));
  return s * (sf(hi) - lo) + lo;
}

}  // namespace

void MomentumPenalty(Tracker& t, float scale, float max, float min) {
  const sf m = t.momentum;
  const sf cut = fmin_sse(fmax_sse(m - 1.0f, sf(0.0f)), m * scale);
  t.momentum = float(fmin_sse(m - cut, sf(max)));
  t.momentumMin = fmin_sse(t.momentumMin, min);
}

void FallMomentum(Tracker& t, TrackerHost& h, const MomentumConfig& c, float rate, float limit, float min) {
  const float eps = FloatFromBits(0x38d1b717);
  if (!(fabs_bits(rate) >= eps)) return;
  const bool low = sf(eps) + c.capHigh > limit;
  const sf cap8 = BonusCap(h, 8, c.capLow, c.capHigh);
  sf cap, k;
  if (low) {
    cap = cap8;
    k = BonusCap(h, 8, c.capLow, c.capHigh) / c.capHigh;
  } else {
    cap = BonusCap(h, 0xc, c.capLowLong, c.capHighLong);
    k = BonusCap(h, 0xc, c.capLowLong, c.capHighLong) / c.capHighLong;
  }
  sf m = t.momentum;
  const sf lim = fmin_sse(cap, sf(limit));
  if (!(m >= lim)) {
    const sf r = rate < 0.0f ? sf(1.0f) : k;
    m = fmin_sse(fmax_sse(r * rate + m, sf(0.0f)), lim);
    t.momentum = float(m);
  }
  if (low && m > cap8) return;
  t.momentumMin = float(fmax_sse(sf(t.momentumMin), sf(min)));
}

void MomentumReward(Tracker& t, TrackerHost& h, const MomentumConfig& c, const Vec3& vin, const Vec3& vel) {
  const sf speed = LenXZ_MaxXZ(vin.x, vin.z);
  if (speed > fmax_sse(sf(c.speedMin), sf(0.5f))) {
    const sf d = sf(Atan2(vel.x, vel.z)) - Atan2(vin.x, vin.z);
    const sf deg = fabs_bits(sf(WrapPi(float(d))) * FloatFromBits(0x42652ee0));
    if (deg > c.turnLarge) return MomentumPenalty(t, c.turnLargeScale, c.turnLargeMax, c.turnLargeMin);
    if (deg > c.turnSmall) return MomentumPenalty(t, c.turnSmallScale, c.turnSmallMax, c.turnSmallMin);
  }
  if (!(FloatFromBits(0x38d1b717) > t.momentumWait)) return;
  FallMomentum(t, h, c, c.rewardRate, c.rewardLimit, c.rewardMin);
  t.momentumWait = c.rewardWait;
}

void MomentumBoost(Tracker& t, TrackerHost& h, const MomentumConfig& c, float boost, float cap, float decay,
                   float retrigger) {
  if (!(FloatFromBits(0x38d1b717) > t.boostWait) && boost >= 0.0f) return;
  FallMomentum(t, h, c, boost, cap, decay);
  t.boostWait = retrigger;
}

Carry SwingCarry(const Tracker& t, TrackerHost& h, const MomentumConfig& c, bool full) {
  const float rate = full ? c.capHighLong : float(BonusCap(h, 0xc, c.capLowLong, c.capHighLong));
  return {t.momentum, t.fallMomentum, rate};
}

void MomentumFromFall(Tracker& t, TrackerHost& h, const MomentumConfig& c, float minLow, float minHigh) {
  if (t.momentum >= t.fallMomentum) return;
  const sf cap8 = BonusCap(h, 8, c.capLow, c.capHigh);
  const sf capC = BonusCap(h, 0xc, c.capLowLong, c.capHighLong);
  const sf fall = t.fallMomentum;
  t.momentum = float(fmax_sse(fmin_sse(fall, capC), sf(t.momentum)));
  t.momentumMin = float(fmax_sse(sf(t.momentumMin), sf(fall > cap8 ? minHigh : minLow)));
}

void SetStickAssist(Tracker& t, float delay, float time) {
  const float v = fmax_sse(delay, time);
  t.assistTime = v;
  t.assistTime2 = v;
  t.assistDelay = delay;
}

bool StickAssistOn(const Tracker& t, bool second) {
  if (t.flags770 & 0x18) return true;
  return !(FloatFromBits(0x38d1b717) >= (second ? t.assistTime2 : t.assistTime));
}

void DefaultStickAssist(Tracker& t, float time) {
  SetStickAssist(t, float(fmax_sse(sf(time) * 0.5f, sf(FloatFromBits(0x3dcccccd)))), time);
}

void AeroReward(Tracker& t, float meterMax, float add, float max, float delay) {
  const sf m = t.aero;
  const sf room = fmax_sse(fmin_sse(sf(meterMax), sf(max)) - m, sf(0.0f));
  t.aeroDelay = float(fmax_sse(sf(t.aeroDelay), sf(delay)));
  t.aero = float(fmin_sse(room, sf(add)) + m);
}

}  // namespace msm2::tracker
