// The HitPause component's words (msm2/hit_pause.h), docs/re/hit-pause.md.
#include "msm2/hit_pause.h"

#include <algorithm>

namespace msm2::hitpause {

bool Apply(Component& c, float dur, const float vec[3], bool freeze, Env& e) {
  if (!(dur > 0.0f)) return false;  // 0x342a47a: vcomiss dur, 0; jbe
  c.alive = true;
  if (e.Disabled()) return true;    // the component exists, nothing set
  c.vec[0] = vec[0], c.vec[1] = vec[1], c.vec[2] = vec[2];
  c.total = std::max(c.total, dur);      // vmaxss xmm1, [+0x64], dur
  c.remaining = std::max(c.remaining, dur);  // vmaxss xmm1, [+0x60], dur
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
  if (dt != 0.0f) {  // vucomiss dt, 0; je 0x342a28b skips the deferred state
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
  // vcomiss [+0x60], dt: ja continues; vcomiss dt, 0: jb continues; else the pause is over.
  if (!(c.remaining > dt) && !(dt < 0.0f)) {
    c.remaining = 0.0f;
    End(c, e);
    return;
  }
  c.remaining -= dt;
  if (e.ActorActive()) e.FlagAnimController();
  if (c.vec[0] != 0.0f || c.vec[1] != 0.0f || c.vec[2] != 0.0f) {
    const float t = std::min(std::max((c.remaining + c.remaining) / c.total, 0.0f), 1.0f);
    const float off[3] = {t * c.vec[0], t * c.vec[1], t * c.vec[2]};
    e.Shake(off);
    c.vec[0] = -c.vec[0], c.vec[1] = -c.vec[1], c.vec[2] = -c.vec[2];
  }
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

}  // namespace msm2::hitpause
