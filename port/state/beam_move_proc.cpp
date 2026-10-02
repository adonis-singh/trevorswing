#include <cmath>
#include <cstring>

#include "msm2/state_beam_move_proc.h"
#include "tse/simd.h"

namespace msm2::state {

namespace {

constexpr uint32_t kWalkClip = 0xc3cac8ca, kGaitPair = 0xe2e03384;

bool Finite(float f) { return (__builtin_bit_cast(uint32_t, f) & 0x7f800000) != 0x7f800000; }

}  // namespace

void BeamMoveProcInit(BeamMoveProc& p, BeamMoveProcEnv& env) {
  env.BaseInit();
  p.landTime = -1.0f;
  p.stepKinds[0] = p.stepKinds[1] = 0;
  p.turnFrom = -1.0f;
  p.turnTo = -1.0f;
  p.steps[0] = p.steps[1] = 1e30f;
  p.played = 0;
  p.gaitHold = 0.0f;
  p.clip = 0;
  p.turnStart = 0;
  p.pitch = 0.0f;
  p.rate = 1.0f;
  p.rateNow = -1.0f;
  p.started = 0;
  env.MoverBit2(true);
  env.Q115ca20(1);
  env.CameraHint(0x78d96fd9);
}

void BeamMoveProcEnter(BeamMoveProc&, bool f42, BeamMoveProcEnv& env) {
  env.BaseEnter();
  if (!f42) env.HandIk();
}

void BeamMoveProcExit(BeamMoveProc&, BeamMoveProcEnv& env) {
  env.MoverBit2(false);
  env.CameraHint(0);
  env.AnimRemove(0x184c2554);
  env.AnimRemove(0x6908b4a);
  env.BaseExit();
}

void BeamMoveProcEvents(BeamMoveProc& p, uint64_t inst, BeamMoveProcEnv& env) {
  p.landTime = p.turnFrom = p.turnTo = -1.0f;
  p.stepKinds[0] = p.stepKinds[1] = 0;
  p.steps[0] = p.steps[1] = 1e30f;
  BeamClipEvent ev[8];
  int n = env.ClipEvents(inst, 0x305e5717, 4, ev, 8);
  for (int i = 0; i < n; i++) {
    if (ev[i].kind == 0) {
      p.landTime = ev[i].t;
    } else if (ev[i].kind == 1) {
      p.turnFrom = ev[i].t;
      if (p.turnTo < 0.0f) p.turnTo = 1e30f;
    } else if (ev[i].kind == 2) {
      p.turnTo = ev[i].t;
    }
  }
  n = env.ClipEvents(inst, 0x372bbe14, 2, ev, 8);
  uint8_t* const at = reinterpret_cast<uint8_t*>(&p);
  for (int i = 0; i < n; i++) {
    std::memcpy(at + offsetof(BeamMoveProc, stepKinds) + 4 * i, &ev[i].kind, 4);
    std::memcpy(at + offsetof(BeamMoveProc, steps) + 4 * i, &ev[i].t, 4);
  }
}

void BeamMoveProcPlay(BeamMoveProc& p, bool restart, BeamMoveProcEnv& env) {
  const uint32_t clip = p.clip ? uint32_t(p.clip) : kWalkClip;
  const int32_t variant = p.variant >= 0 ? p.variant : p.playedVariant;
  if (!p.started) env.GraphReset();
  const float now = float(env.Clock());
  float startT = -1.0f;
  const float tis = env.TimeInState();
  const bool fresh = !(tis >= 0.101f) || now > p.gaitHold;
  const uint32_t cur = env.GraphVarU(kGaitPair);
  const uint32_t want = p.gait == -1 ? cur : env.GaitState(p.gait);
  if (fresh && cur != want && clip != 0x38f6e792 && clip != 0x3311fa8) {
    env.GraphPair(kGaitPair, want, cur);
    if (p.started) p.gaitHold = now + 0.15f;
    restart = true;
    if (clip == p.played) startT = env.AnimTime();
  }
  if (variant != p.playedVariant) {
    env.SetGraphVar(0xbcb74ebf, variant);
    p.playedVariant = variant;
  }
  env.SetGraphFloat(0xe656b7c, p.pitch);
  if (clip != p.played || restart) {
    if ((p.played == 0x3311fa8 && clip == 0x89e39b11) || (clip == 0x3311fa8 && p.playedVariant == 1))
      env.SetAnimRate(0.0f);
    if (p.turnStart) {
      const float t = env.AnimTime();
      if (t >= p.turnFrom && !(t >= p.turnTo)) env.ActorEvent();
    }
    env.ActorF328e0();
    const uint64_t inst = env.RequestClip(clip);
    if (inst) {
      env.GraphReset();
      BeamMoveProcEvents(p, inst, env);
      if (startT >= 0.0f && Finite(startT)) {
        uint16_t loops = 0;
        float phase;
        if (env.InstanceLooping(inst)) {
          phase = startT - std::floor(startT);
          loops = uint16_t(simd::cvttss_si32(simd::set_ss(startT)));
        } else {
          const float lo = startT > 0.0f ? startT : 0.0f;
          phase = lo < 1.0f ? lo : 1.0f;
        }
        env.InstancePhase(inst, loops, phase);
      }
    }
    p.played = clip;
    p.started = 1;
  }
  const float rootSpeed = env.RootSpeed();
  float r = rootSpeed >= 0.01f ? std::fabs(p.speed) / rootSpeed : 1.0f;
  const bool unset = 0.0f > p.rateNow;
  r = r > 0.1f ? r : 0.1f;
  r = r < 2.0f ? r : 2.0f;
  p.rate = r;
  if (!unset) r = MoveTowards(p.rateNow, r, 8.0f, env.Dt());
  p.rateNow = r;
  if (p.played != kWalkClip) {
    p.rateNow = 1.0f;
    p.rate = 1.0f;
    r = 1.0f;
  }
  env.SetAnimRate(r);
}

void BeamMoveProcGraphMessage(BeamMoveProc& p, BeamMoveProcEnv& env) {
  Vec3 move{0.0f, 0.0f, 0.0f};
  if (env.Read(0xcb86ef8f, &move, 12)) {
    Vec3 facing = env.MoverFacing();
    env.Read(0xb37847ee, &facing, 12);
    uint8_t turn = 0;
    env.Read(0x7a248ff0, &turn, 1);
    env.MoverMove(move, facing, turn);
  }
  env.Read(0x8011f4c8, &p.gait, 4);
  env.Read(0xfaf1bd0, &p.clip, 4);
  env.Read(0xbcb74ebf, &p.variant, 4);
  env.Read(0x419f8944, &p.pitch, 4);
  env.Read(0x860eb7a1, &p.turnStart, 1);
  env.Read(0x16753237, &p.speed, 4);
  BeamMoveProcPlay(p, false, env);
}

void BeamMoveProcMessage(BeamMoveProc& p, BeamMoveProcEnv& env) {
  p.played = env.LayerClass();
  p.playedVariant = env.GraphInt(0xbcb74ebf);
  p.speed = 0.0f;
  env.Read(0x16753237, &p.speed, 4);
  env.Read(0x8011f4c8, &p.gait, 4);
  env.Read(0xfaf1bd0, &p.clip, 4);
  env.Read(0xbcb74ebf, &p.variant, 4);
  env.Read(0x419f8944, &p.pitch, 4);
  env.Read(0x860eb7a1, &p.turnStart, 1);
  uint8_t walking = 0;
  env.Read(0x5263ab89, &walking, 1);
  BeamMoveProcPlay(p, walking != 0, env);
  p.started = 1;
}

void BeamMoveProcRates(const BeamMoveProc& p, BeamMoveProcEnv& env) {
  const uint64_t a = env.Instance(0x184c2554);
  const uint64_t b = env.Instance(0x6908b4a);
  float r = std::fabs(p.speed) * 0.333333343f;
  const auto clamp = [](float x) {
    const float lo = x > -20.0f ? x : -20.0f;
    return lo < 20.0f ? lo : 20.0f;
  };
  if (a) {
    if (env.InstanceTime(a) > 0.4f) r = r > 0.5f ? r : 0.5f;
    if (Finite(r)) env.InstanceRate(a, clamp(r));
  }
  if (b && Finite(r)) env.InstanceRate(b, clamp(r));
}

void BeamMoveProcUpdate(BeamMoveProc& p, float dt, BeamMoveProcEnv& env) {
  env.BaseUpdate(dt);
  if (!env.MoverF150()) env.MoverF3514aa0();
  if (!p.noHandIk && env.TimeInState() > 0.2f) env.HandIk();
  BeamMoveProcRates(p, env);
  const float t = env.TimeInPhase();
  if (p.landTime >= 0.0f && t >= p.landTime) {
    env.ActorEvent();
    p.landTime = 1e30f;
  }
}

void BeamMoveProcVf24(BeamMoveProcEnv& env) {
  const uint64_t inst = env.LayerInstance();
  if (!inst) return;
  for (uint32_t h : {0x65df552du, 0xbcb74ebfu, 0xb9381d66u, 0x9de5bef1u, 0x18f48f09u, 0x2be47be1u})
    env.InstanceVar(inst, h, true);
  env.InstanceFlag(inst, 0x6341694, true);
  env.InstanceFlag(inst, kGaitPair, true);
}

int32_t BeamMoveProcStopClip(const BeamMoveProc& p, BeamMoveProcEnv& env) {
  return env.TimeInPhase() >= p.steps[1] ? p.stepKinds[1] : p.stepKinds[0];
}

}  // namespace msm2::state
