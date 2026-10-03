#include "msm2/state_idle_charge_jump.h"

namespace msm2::state {

void IdleChargeJumpReset(IdleChargeJumpProc& p, IdleChargeJumpEnv& env) {
  env.IdleReset();
  p.idle.fidgets = p.idle.combatFidgets = p.idle.altFidgets = 0;
  p.checkedAnim = 0;
  p.present = 0;
}

void IdleChargeJumpOnEnter(IdleChargeJumpProc& p, const IdleData& data, IdleChargeJumpEnv& env) {
  env.SetGraphVar(0x5398d53b, 0xb5f3b93b);
  env.IdleOnEnter(data);
  if (env.HasCombat() && p.idle.f169) env.CombatFlag();
}

uint32_t IdleChargeJumpAnim(IdleChargeJumpProc& p, int32_t mode, IdleChargeJumpEnv& env) {
  if (uint32_t(mode) - 1 <= 1) return env.IdleAnim(mode);
  const uint32_t anim = mode == 3 ? 0xf6231f8bu : 0x966648f2u;
  if (anim != p.checkedAnim) {
    p.present = env.GraphHas(anim);
    p.checkedAnim = anim;
  }
  return p.present ? anim : env.IdleAnim(mode);
}

void IdleChargeJumpPhaseA(IdleChargeJumpProc& p, float dt, IdleChargeJumpEnv& env) {
  env.PhaseBegin(dt);
  env.Update(dt);
  env.CombatMode();
  const uint32_t combat = env.CombatHandle();
  if (combat != p.idle.combat) {
    float from, to;
    env.Times(&from, &to);
    const float unit = __builtin_bit_cast(float, 0x33800001u);
    p.idle.timer118 = float(sf(float(env.Random() >> 8)) * unit * (sf(to) - from) + from);
    p.idle.timerDone = 0;
  }
  p.idle.combat = combat;
  env.LegIk();
}

bool IdleChargeJumpStance(const IdleDriver& d, IdleChargeJumpEnv& env) {
  return !(d.flags2 & 4) && env.IdleExit(0x2df2c595);
}

}  // namespace msm2::state
