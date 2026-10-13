#include "msm2/state_alerted_idle.h"

namespace msm2::state {

void AlertedIdleReset(IdleProc& idle, uint32_t* checkedAnim, uint8_t* present, AlertedIdleEnv& env) {
  env.IdleReset();
  idle.fidgets = 1;
  idle.combatFidgets = 0;
  idle.altFidgets = 0;
  *checkedAnim = 0;
  *present = 0;
}

void AlertedIdleOnEnter(const IdleProc& idle, const IdleData& data, AlertedIdleEnv& env) {
  env.SetGraphVar(0x5398d53b, 0xb5f3b93b);
  env.IdleOnEnter(data);
  if (env.HasCombat() && idle.f169) env.CombatFlag();
}

uint32_t AlertedIdleAnim(uint32_t* checkedAnim, uint8_t* present, int32_t mode, AlertedIdleEnv& env) {
  if (uint32_t(mode) - 1 <= 2) return env.IdleAnim(mode);
  const uint32_t anim = 0xecb475a5;
  if (*checkedAnim != anim) {
    *present = env.GraphHas(anim);
    *checkedAnim = anim;
  }
  return *present ? anim : env.IdleAnim(mode);
}

void AlertedIdleTimes(float* a, float* b, float* c, float* d, AlertedIdleEnv& env) {
  env.IdleTimes(a, b, c, d);
  if (a) *a = *a > 5.0f ? *a : 5.0f;  // vmaxss [a], 5
  if (b) *b = *b > 8.0f ? *b : 8.0f;  // vmaxss [b], 8
}

}  // namespace msm2::state
