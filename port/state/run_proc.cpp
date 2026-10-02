#include "msm2/state_run.h"

namespace msm2::state {

// vf22 0x13002b0 (its stick and facing arguments are unused).
static void FacingRates(const RunProc& p, mover::MoverStandard& m, RunProcEnv& env) {
  if (!env.LocalActor()) {
    m.facingRates = {-3.0f, -80.0f, 0x1.a2e108p+4f};
    return;
  }
  const RunSteerCfg& c = env.SteerCfg(p.sprinting ? kGaitSprint : p.gait == kGaitWalk ? kGaitWalk : kGaitRun);
  m.facingRates = {c.facingC1, c.facingC2, float(sf(c.facingMaxDeg) * sf(0x1.1df46ap-6f))};
}

// vf28 0x1301570.
static void Look(const RunProc& p, RunProcEnv& env) {
  float pitch, yaw;
  if (!env.MessageField(0x3ecc7218, &pitch, 4) || !env.MessageField(0x3cb31d7d, &yaw, 4)) return;
  const float pitchT = Ramp(pitch, -p.pitchRange, p.pitchRange);
  env.GraphFloat(0xb9381d66, Ramp(yaw, -p.yawRange, p.yawRange));
  env.GraphFloat(0x9de5bef1, pitchT);
  float headYaw = 0.0f, headPitch = 0.0f;
  env.HeadLook(yaw, pitch, p.headYawMax, p.headPitchMax, &headYaw, &headPitch);
  const float headPitchT = Ramp(headPitch, -p.headPitchMax, p.headPitchMax);
  env.GraphFloat(0x18f48f09, Ramp(headYaw, -p.headYawMax, p.headYawMax));
  env.GraphFloat(0x2be47be1, headPitchT);
}

// vf24 0x1300e70.
static void FootFx(RunProc& p, RunProcEnv& env) {
  if (!env.HasFootFx()) return;
  if (p.footFxAllowed && p.gait != kGaitWalk) {
    if (p.footFx) return;
    env.FootFxParam(0x6c8e2082, 0x1b8547c2);
    env.FootFxParam(0x96811de1, 0xa0d49c6e);
    env.FootFxBegin();
    if (!env.FootFxKeep()) env.FootFxEnd();
    p.footFx = 1;
  } else if (p.footFx) {
    env.FootFxEnd();
    env.FootFxParamOff(0x6c8e2082);
    env.FootFxParamOff(0x96811de1);
    p.footFx = 0;
  }
}

void RunProcMessage(RunProc& p, mover::MoverStandard& m, RunProcEnv& env) {
  if (env.MessageField(0xcb86ef8f, &p.motion, 12)) {
    Vec3 facing = m.facing;
    env.MessageField(0xb37847ee, &facing, 12);
    if (!env.MessageField(0x5becae87, &p.f13c, 4)) p.f13c = -101.0f;
    float stick = 1.0f;
    env.MessageField(0x71e819a6, &stick, 4);
    p.clip = 0;
    p.animRateScale = 0;
    env.MessageField(0xc9a08f92, &p.clip, 4);
    env.MessageField(0xc6d5613e, &p.animRateScale, 1);
    env.MessageField(0xbcb74ebf, &p.direction, 4);
    env.MessageField(0x8011f4c8, &p.gait, 4);
    env.MessageField(0xf877c628, &p.sprinting, 1);
    env.MessageField(0x955047ae, &p.f17f, 1);
    env.MessageField(0xcb342342, &p.f181, 1);
    uint8_t snap = 0;
    env.MessageField(0x7a248ff0, &snap, 1);
    FacingRates(p, m, env);
    env.MoverMove(p.motion, facing, snap != 0);
    uint8_t noGraph = 0;
    env.MessageField(0xbeda8e97, &noGraph, 1);
    if (!noGraph) {
      uint8_t f154 = 0;
      env.MessageField(0x5263ab89, &f154, 1);
      env.GraphVars(f154 != 0);
    }
    env.MessageField(0x31b78a49, &p.twist, 4);
  }
  Look(p, env);
  FootFx(p, env);
  if (!p.prevSprinting && p.sprinting) env.Sound(0x685bab4e, 0.0f, 0.0f);
  if (p.prevSprinting && !p.sprinting) env.Sound(0xe5c69711, 0.0f, 0.0f);
  p.prevSprinting = p.sprinting;
}

uint32_t RunProcIdleAnim(const RunProc& p, uint32_t avoidFlags) {
  if (p.idleAnim) return p.idleAnim;
  return (avoidFlags >> 1) & 1 ? 0x44472ebu : 0xdfaef7c8u;
}

}  // namespace msm2::state
