// HeroStateMeleeAirLocal CheckTransitions 0x1244950 and vf26 / vf28 / vf29 (msm2/state_melee_air_check.h).
#include "msm2/state_melee_air_check.h"

#include <stdexcept>

namespace msm2::state {
namespace {
sf F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
}  // namespace

bool MeleeAirCheckTransitions(JumpLocal& d, MeleeAirTail& t, MeleeAirCheckEnv& env) {
  const sf tip = env.TimeInPhase();
  const bool ended = env.LayerEnded();
  const bool paused = env.Paused();
  const sf w1 = t.window.start[1], w0 = t.window.start[0];
  const bool actor = env.TargetActor(t.target);
  const int32_t count = t.targetCount;
  const MeleeAirProc* proc = env.Processor();
  uint32_t mask = paused ? 0u : 0xffffffbfu;
  const uint32_t flags = TransitionWindowFlags(t.window, float(tip), ended, env.ModeB());
  if (tip >= w0) {
    const bool pressed = env.JumpPressed() || env.JumpHeld();
    t.flags = uint8_t((t.flags | (pressed ? 2 : 0)) & 2) ^ (t.flags & 0xfd);
  }
  if (tip >= sf(t.window.start[1])) env.Notify178A();
  if (tip >= sf(t.window.end)) env.Notify178B();
  if ((t.flags & 2) && count == 1) {
    MeleeImpact imp{};
    float time = -1.0f;
    bool impact = false;
    if (env.Impact(&imp)) {
      impact = imp.f1164 >= 1;
      time = imp.f1150 ? imp.f1078 : imp.f1178;
    }
    uint8_t out = 0;
    if (env.Tm148(actor, t.window, time, impact, &out)) return true;
    if (out && !(tip >= w1)) mask &= ~8u;
  }
  AnimTransitionRequest q;
  q.f04 = d.type;
  const bool ground = !(sf(0.0f) > sf(env.MoverF6dc()));
  bool onGround = false;
  if (ground) {
    if (!proc) throw std::logic_error("0x1244950: no HeroStateMeleeAir processor (MSM2 reads its +0x4e4)");
    onGround = (proc->f4e4 & 0x40) != 0;
  }
  if (onGround ? env.AnimTransition(t.window, mask, q) : env.AirTransition(t.window, mask, q)) return true;
  const bool fall = (flags >> 6) & 1;
  const bool timed = fall || (sf(d.f278) > sf(0.0f) && tip >= sf(d.f278));
  const bool keep = (t.flags & 0x10) && sf(0.0f) > sf(d.vy);
  if ((flags & 1) && !(F(0x3f000000) >= sf(d.f304)) && env.GroundJump()) return true;
  if ((timed || keep) && !onGround && env.Vf26() && env.Vf28()) return true;
  if (fall) {
    if (env.Swim()) return true;
    if (!env.Notify178C() && env.Vf27()) return env.Vf29();
  }
  return false;
}

bool MeleeAirVf26(MeleeAirVf26Env& env) {
  const MeleeAirProc* proc = env.Processor();
  if (!proc) throw std::logic_error("0x1245de0: no HeroStateMeleeAir processor (MSM2 reads its +0x498)");
  if (env.TargetResolve(proc->target) && !env.TargetSynced()) return false;
  return !(sf(0.0f) > sf(env.MoverF6dc()));
}

bool MeleeAirVf28(const JumpLocal& d, MeleeAirVf28Env& env) {
  const sf tip = env.TimeInPhase();
  const sf end = d.f278;
  if (end >= sf(0.0f) && tip >= end && env.Idle()) return true;
  return env.JumpLanding();
}

bool MeleeAirVf29(JumpLocal& d, MeleeAirVf29Env& env) {
  const sf v = env.ActorValue(0xa47f1d9e);
  d.f250 = 0.0f;
  d.f36b = v >= sf(0.0f);
  return env.JumpFall();
}

}  // namespace msm2::state
