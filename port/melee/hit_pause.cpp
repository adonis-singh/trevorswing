// The HitPause component's words (msm2/hit_pause.h), docs/re/hit-pause.md. Every comparison and min/max follows the SSE instruction the exe uses
// (a NaN takes the instruction's second operand); the oracle tests/melee/hit_pause_oracle.cpp checks the words against the exe.
#include "msm2/hit_pause.h"

namespace msm2::hitpause {

namespace {
// vmaxss dst, a, b / vminss dst, a, b: the second operand when either is NaN or both are equal.
inline float MaxSS(float a, float b) { return a > b ? a : b; }
inline float MinSS(float a, float b) { return a < b ? a : b; }
// vucomiss against zero then jne/je alone: a NaN counts as zero.
inline bool NonZero(float v) { return v < 0.0f || v > 0.0f; }
}  // namespace

void Set(Component& c, float dur, const float vec[3], bool freeze, Env& e) {  // 0x342a3a0
  if (e.Disabled()) return;  // cmp byte [0xc279cf1], 0; jne
  c.vec[0] = vec[0], c.vec[1] = vec[1], c.vec[2] = vec[2];
  c.total = MaxSS(c.total, dur);
  c.remaining = MaxSS(c.remaining, dur);
  c.freeze = freeze;
  if (e.ApplyNow()) {
    c.state = 0;
    if (freeze) {
      e.ActorDeactivate();
    } else {
      e.ActorActivate();
      e.FlagAnimController();
    }
  } else {
    c.state = 1;
  }
  e.PostUpdate();
}

bool Apply(Component& c, float dur, const float vec[3], bool freeze, Env& e) {
  if (!(dur > 0.0f)) return false;  // 0x342a47a: vcomiss dur, 0; jbe
  c.alive = true;
  Set(c, dur, vec, freeze, e);
  return true;
}

void End(Component& c, Env& e) {  // 0x342a070
  c.vec[0] = c.vec[1] = c.vec[2] = 0.0f;
  c.remaining = 0.0f;
  c.total = kIdleTotal;
  e.ResetShake();
  if (e.ApplyNow()) {
    c.state = 0;
    e.ActorActivate();
    e.Destroy();
    c.alive = false;
  } else {
    c.state = 2;
  }
}

void Tick(Component& c, float dt, Env& e) {  // 0x342a220
  if (e.Disabled()) {
    End(c, e);  // jne 0x342a2a3 -> jmp 0x342a070
    return;
  }
  if (NonZero(dt)) {  // vucomiss dt, 0; je 0x342a28b skips the deferred state (also for a NaN)
    if (c.state == 1) {
      c.state = 0;
      if (c.freeze) e.ActorDeactivate();
      else e.ActorActivate();
    } else if (c.state == 2) {
      c.state = 0;
      e.ActorActivate();
      e.Destroy();
      c.alive = false;
    }
  }
  // vcomiss [+0x60], dt: ja continues; vcomiss dt, 0: jb (below or unordered) continues; else the pause is over.
  if (!(c.remaining > dt) && dt >= 0.0f) {
    c.remaining = 0.0f;
    End(c, e);
    return;
  }
  c.remaining -= dt;
  if (e.ActorActive()) e.FlagAnimController();
  if (NonZero(c.vec[0]) || NonZero(c.vec[1]) || NonZero(c.vec[2])) {
    const float t = MinSS(MaxSS((c.remaining + c.remaining) / c.total, 0.0f), 1.0f);
    const float off[3] = {t * c.vec[0], t * c.vec[1], t * c.vec[2]};
    if (e.Shake(off)) c.vec[0] = -c.vec[0], c.vec[1] = -c.vec[1], c.vec[2] = -c.vec[2];
  }
  e.PostUpdate();
}

float SystemDt(double simDt, double scale, bool systemOn) {
  const float s = float(scale);
  if (s == 0.0f || !systemOn) return 0.0f;
  return float(simDt) / s;
}

float ImpactDuration(const float* payloadDuration, float managerDuration) {
  if (payloadDuration && *payloadDuration >= 0.0f) return *payloadDuration;
  return managerDuration;
}

bool TargetAllowed(bool skipNonBots, bool skipNonTargets, bool targetIsBot, bool targetIsMoveTarget) {
  if (skipNonBots && !targetIsBot) return false;
  if (skipNonTargets && !targetIsMoveTarget) return false;
  return true;
}

bool ImpactPause(const ImpactInput& in, Pending& pending, Component& hero, Env& heroEnv) {  // 0xaf64e0
  const float dur = ImpactDuration(in.payload, in.managerDuration);
  if (!(dur > 0.0f)) return false;  // vcomiss dur, 0; jbe
  if (in.hasTarget && in.hasDamageProps && !TargetAllowed(in.skipNonBots, in.skipNonTargets, in.targetIsBot, in.targetInTargets)) return false;
  const float zero[3] = {0, 0, 0};
  Apply(hero, dur, zero, false, heroEnv);
  if (in.hasTarget && !in.targetNoPending && pending.count < 8) {
    pending.handle[pending.count] = in.targetHandle;
    pending.stamp[pending.count] = in.stamp;
    pending.count++;
  }
  return true;
}

bool TargetShare(Pending& pending, uint32_t handle, float heroRemaining, const float* modifier, Component* target, Env& targetEnv) {  // 0xaf6010
  if (pending.count == 0) return false;
  float x = heroRemaining;
  if (target && modifier) x = *modifier;
  if (!(x > 0.0f)) return false;
  for (uint32_t k = 0; k < pending.count; k++) {
    if (pending.handle[k] != handle) continue;
    if (target) {
      const float zero[3] = {0, 0, 0};
      Apply(*target, x, zero, false, targetEnv);
    }
    pending.stamp[k] = pending.stamp[pending.count - 1];
    pending.handle[k] = pending.handle[pending.count - 1];
    pending.count--;
    return true;
  }
  return false;
}

}  // namespace msm2::hitpause
