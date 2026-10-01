// Swing_ReleaseMomentum 0x1338550 (docs/re/swing-state-machine.md, swing OnExit).
#include "msm2/state_swing_proc.h"

namespace msm2::state {
namespace {

float F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

}  // namespace

bool SwingReleaseMomentum(const SwingLocal& s, bool releaseAuto, bool hasPlayer, SwingOnExitEnv& env, float out[4]) {
  if (s.mode == 3 || !hasPlayer) return false;
  const SwingMomentumConfig& cfg = env.MomentumConfig();
  uint32_t n = releaseAuto ? cfg.autoCount : cfg.manualCount;
  if (n == 0) return false;
  float perk = env.MomentumPerk();
  if (s.f675 && s.mode == 1) {
    out[0] = perk * cfg.loop30;
    out[1] = cfg.loop34;
    out[2] = cfg.loop3c;
    out[3] = cfg.loop38;
    return true;
  }
  const SwingMomentumStage* st = env.MomentumStages(releaseAuto);
  const float target = s.releaseAngle + 90.0f;
  const SwingMomentumStage* prev = &st[0];
  const SwingMomentumStage* cur = prev;
  float t = 0.0f;
  for (uint32_t i = 1; i < n; i++) {
    const SwingMomentumStage* e = &st[i];
    if (e->angle > target) {
      prev = cur;
      cur = e;
      float span = e->angle - prev->angle;
      if (fabs_bits(span) > F(0x38d1b717))  // 0.0001
        t = fmin_sse(fmax_sse((target - prev->angle) / span, 0.0f), 1.0f);
      else if (target >= prev->angle)
        t = prev->angle < target ? 1.0f : 0.5f;
      else
        t = 0.0f;
      break;
    }
    prev = cur = e;
    t = 1.0f;
  }
  out[0] = ((cur->f30 - prev->f30) * t + prev->f30) * perk;
  out[1] = (cur->f34 - prev->f34) * t + prev->f34;
  out[2] = (cur->f3c - prev->f3c) * t + prev->f3c;
  out[3] = (cur->f38 - prev->f38) * t + prev->f38;
  return true;
}

}  // namespace msm2::state
