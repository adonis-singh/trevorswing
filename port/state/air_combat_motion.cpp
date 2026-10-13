// AirCombatMotion (msm2/air_combat_motion.h): 0xfaa1b0, 0xfaa380, 0xfaa440, 0xfaa600's params, 0xfaa7b0, 0xfaa920 .. 0xfaa960, 0xfaaa00,
// 0xfaac60 .. 0xfaacb0. Read from the disassembly.
#include "msm2/air_combat_motion.h"

#include <cstring>

#include "msm2/math.h"

namespace msm2 {
namespace {
const float kNone = FloatFromBits(0x7149f2ca);  // 1e30: no limit
float F(const uint8_t* p) {
  float v;
  std::memcpy(&v, p, 4);
  return v;
}
void Put(uint8_t* p, float v) { std::memcpy(p, &v, 4); }
void Put(uint8_t* p, sf v) { std::memcpy(p, &v.v, 4); }
void PutU(uint8_t* p, uint32_t v) { std::memcpy(p, &v, 4); }

// 0xfaa478 / 0xfaa4c7: from `from` to `to`, stopping at `limit` when the step reaches or crosses it (no limit at 1e30; a NaN limit fails
// every compare below and gives `to` as well).
sf Limited(sf from, sf to, sf limit) {
  if (limit == sf(kNone)) return to;
  if (from > limit) return to > limit ? to : limit;
  if (to >= limit) return limit;
  if (!(from >= limit)) return to;  // below the limit and still below (a NaN too)
  return to > limit ? to : limit;
}

// 0xfaae36 / 0xfaa39a: the rate by the mover's height, and x scaled by it but never below itself.
sf Ramped(uint8_t* comp, sf x, AirCombatMotionEnv& env) {
  Put(comp + 0xdc, 1.0f);
  if (!comp[0xc4] || sf(0.0f) >= sf(F(comp + 0xc0))) return x;
  sf r = Ramp(float(x + sf(env.MoverHeight())), F(comp + 0xbc), F(comp + 0xc0));
  if (r > sf(0.0f)) r = sqrt_ss(fmax_sse(r, sf(0.0f)));
  Put(comp + 0xdc, r);
  return fmax_sse(r * x, x);
}
}  // namespace

void AirCombatMotionInit(uint8_t* comp, const uint8_t* params, uint32_t character, uint32_t mover) {
  std::memcpy(comp + 0x48, params, 0x90);
  Put(comp + 0xdc, 1.0f);
  PutU(comp + 0xd8, 0);
  comp[0xe4] = comp[0xe5] = 0;
  Put(comp + 0xe0, -1.0f);
  PutU(comp + 0xe8, character);
  PutU(comp + 0xec, mover);
}

float AirCombatCurveStep(uint8_t* c, float dtf) {
  if (!c[0x20] || c[0x21]) return 0.0f;
  const sf dt = dtf, delay = F(c + 0xc);
  if (!(delay > dt) && dt >= sf(0.0f)) {
    PutU(c + 0xc, 0);
    const sf a = F(c);
    const sf to = Limited(a, dt * sf(F(c + 4)) + a, F(c + 8));
    Put(c, (to + a) * sf(0.5f));
  } else {
    Put(c + 0xc, delay - dt);
  }
  const sf v = F(c + 0x10);
  const sf to = Limited(v, dt * sf(F(c)) + v, F(c + 0x14));
  const sf step = ((to + v) * sf(0.5f)) * dt;
  Put(c + 0x18, step + sf(F(c + 0x18)));
  Put(c + 0x1c, dt + sf(F(c + 0x1c)));
  Put(c + 0x10, to);
  return float(step);
}

void AirCombatMotionUpdate(uint8_t* comp, float dtf, AirCombatMotionEnv& env) {
  PutU(comp + 0xd8, 0);
  if (comp[0xe5] || (!comp[0xe4] && !env.OwnerAlive())) return env.Remove();
  const sf dt = dtf;
  if (env.ActorPaused() || !(dt > sf(0.0f))) return;
  if (sf(F(comp + 0xe0)) >= sf(0.0f)) {
    const sf timer = sf(F(comp + 0xe0)) + dt;
    Put(comp + 0xe0, timer);
    if (timer > sf(F(comp + 0xd4)) + sf(F(comp + 0xd0)) || !env.OwnerAlive()) return env.Remove();
  }
  Put(comp + 0xd8, sf(AirCombatCurveStep(comp + 0x74, dtf)) + sf(F(comp + 0xd8)));
  Put(comp + 0xd8, sf(AirCombatCurveStep(comp + 0x50, dtf)) + sf(F(comp + 0xd8)));
  sf step = sf(AirCombatCurveStep(comp + 0x98, dtf)) + sf(F(comp + 0xd8));
  step = fmax_sse(-fabs_bits(sf(F(comp + 0xc8))), step / dt) * dt;
  Put(comp + 0xd8, step);
  if (env.NoDown()) {
    step = fmin_sse(fabs_bits(step), fmax_sse(step, sf(0.0f)));
    Put(comp + 0xd8, step);
  }
  if (sf(0.0f) > sf(F(comp + 0xe0))) Put(comp + 0xd8, Ramped(comp, step, env));
}

float AirCombatMotionRate(uint8_t* comp, float x, AirCombatMotionEnv& env) { return float(Ramped(comp, x, env)); }

bool AirCombatMotionEndStep(const uint8_t* comp, float* out, float gravity, float speedf, float dtf, AirCombatMotionEnv& env) {
  if (!comp[0xcc]) return false;
  const sf timer = F(comp + 0xe0), hold = F(comp + 0xd0), zero = 0.0f, one = 1.0f, speed = speedf, dt = dtf;
  if (!(timer > hold)) return std::memcpy(out, comp + 0xd8, 4), true;
  const sf blend = F(comp + 0xd4);
  if (!(blend > zero)) return false;
  const sf span = blend - hold;
  sf t = one;
  if (fabs_bits(span) > sf(FloatFromBits(0x38d1b717))) t = fmin_sse(fmax_sse((timer - hold) / span, zero), one);
  if (env.HasMover() && !(speed >= zero)) t = sf(Ramp(env.MoverHeight(), 2.0f, 1.5f)) * (one - t) + t;
  const sf own = F(comp + 0xd8);
  const sf ballistic = (speed - (fabs_bits(sf(gravity)) * sf(0.5f)) * dt) * dt;
  *out = float((ballistic - own) * t + own);
  return true;
}

float AirCombatMotionHoldLeft(const uint8_t* comp) {
  if (!comp[0xcc]) return 0.0f;
  return float(fmax_sse(sf(F(comp + 0xd0)) - sf(F(comp + 0xe0)), sf(0.0f)));
}

void AirCombatMotionEndBegin(uint8_t* comp, uint32_t owner) {
  if (!comp[0xcc]) return;
  PutU(comp + 0x4c, owner);
  PutU(comp + 0xe0, 0);
  comp[0xe5] = 0;
}

void AirCombatMotionEnd(uint8_t* comp, AirCombatMotionEnv& env) {
  comp[0xe5] = 1;
  if (!comp[0xcc]) env.Remove();
}

void AirCombatMotionReleaseB(uint8_t* comp) { comp[0x95] = 0; }

float AirCombatMotionStep(const uint8_t* comp) { return F(comp + 0xd8); }

void AirCombatCurveFromNode(uint8_t* c, const AirCombatCurveNode* n) {
  c[0x20] = 0;
  if (!n || !n->enabled) return;
  const sf zero = 0.0f;
  if (n->type == 0x7c95d2b7) {
    c[0x20] = 1;
    const sf time = n->f14;
    sf a = zero;
    if (time > zero) a = (sf(n->f10) + sf(n->f10)) / (time * time);
    Put(c + 0x14, kNone), PutU(c + 0x18, 0), PutU(c + 0x10, 0), PutU(c + 4, 0), PutU(c + 0x1c, 0);
    Put(c, a);
    Put(c + 8, kNone), PutU(c + 0xc, 0);
  } else if (n->type == 0xafaab1f0) {
    c[0x20] = 1;
    const sf time = n->f14;
    sf a = zero;
    if (time > zero) a = (sf(n->f10) * sf(-2.0f)) / (time * time);
    Put(c + 8, kNone), PutU(c + 0xc, 0);
    Put(c, a);
    Put(c + 0x10, -(a * time));
    PutU(c + 0x14, 0), PutU(c + 0x18, 0), PutU(c + 4, 0), PutU(c + 0x1c, 0);
  } else if (n->type == 0xafb071d8) {
    c[0x20] = 1;
    Put(c + 0x10, n->f10);
    Put(c, n->f14);
    Put(c + 0x14, kNone);
    Put(c + 8, n->f18);
    PutU(c + 0xc, n->f1c);
    sf change = zero;
    if (sf(n->f20) > zero) change = (sf(n->f18) - sf(n->f14)) / sf(n->f20);
    PutU(c + 0x18, 0), PutU(c + 0x1c, 0);
    Put(c + 4, change);
  }
}

void AirCombatRampFromNode(uint8_t* ramp, const AirCombatRampNode* n) {
  ramp[8] = 0;
  if (!n) return;
  if (n->type == 0xd47b6d68) {
    PutU(ramp, 0), Put(ramp + 4, -1.0f);
  } else if (n->type == 0x52e7b3dd) {
    ramp[8] = 1;
    PutU(ramp, n->fc), PutU(ramp + 4, n->f8);
  }
}

void AirCombatMotionParamsForTarget(uint8_t* params, const uint8_t* heroComp, uint32_t flags) {
  std::memcpy(params, heroComp + 0x48, 0x90);
  if (!(flags & 1)) return;
  PutU(params + 0x74, 0), Put(params + 0x78, -1.0f);
  params[0x7c] = 0;
}

}  // namespace msm2
