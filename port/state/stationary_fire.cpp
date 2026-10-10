// HeroStateStationaryFire / HeroStateStationaryFireLocal (msm2/state_stationary_fire.h), from the disassembly.
#include <cstring>

#include "msm2/math.h"
#include "msm2/state_stationary_fire.h"

namespace msm2::state {

namespace {
constexpr uint64_t kStationaryLocalClass = 0xb2524a0;
constexpr uint32_t kIkTargetA = 0x6c8e2082, kIkTargetB = 0x96811de1;
constexpr uint32_t kPitchVar = 0x9de5bef1, kYawVar = 0xb9381d66;
constexpr uint32_t kPitchField = 0x3ecc7218, kYawField = 0x3cb31d7d;
constexpr uint32_t kDefaultClip = 0x21fdeac3;
}  // namespace

bool StationaryClipReached(const StationaryFireProc& p, StationaryClipEnv& env) {
  if (!env.HasGraph()) return false;
  float f400, f3f4;
  if (!env.ClipEntity(p.graphHandle, &f400, &f3f4)) return false;
  return float(sf(f400) * sf(f3f4)) >= p.clipLimit;  // vcomiss; setae: unordered is false
}

void StationaryProcOnExit(StationaryProcExitEnv& env) {
  env.StateOnExit();
  if (env.HasIk()) {
    env.IkTarget(kIkTargetA, 0);
    env.IkTarget(kIkTargetB, 0);
    env.IkReset();
  }
  if (env.HasIk2()) {
    env.Ik2Target(kIkTargetA, 1);
    env.Ik2Target(kIkTargetB, 1);
  }
  if (env.HasOwner()) env.OwnerClear();
}

void StationaryProcMessage(StationaryProcMsgEnv& env) {
  env.BaseMessage();
  float pitch, yaw;
  if (!env.MessageFloat(kPitchField, &pitch)) return;
  if (!env.MessageFloat(kYawField, &yaw)) return;
  // (pitch + pi/2) / pi and (yaw + pi) / 2 pi, clamped to [0, 1]: vmaxss with 0, then vminss with 1.
  const sf p = fmin_sse(fmax_sse((sf(pitch) - sf(-1.5707964f)) * sf(0.31830987f), sf(0.0f)), sf(1.0f));
  const sf y = fmin_sse(fmax_sse((sf(yaw) - sf(-3.1415927f)) * sf(0.15915494f), sf(0.0f)), sf(1.0f));
  env.SetGraphVar(kYawVar, float(y));
  env.SetGraphVar(kPitchVar, float(p));
}

void StationaryProcBatchStep(StationaryFireProc& p, float dt, StationaryBatchEnv& env) {
  env.DriverUpdate(dt);
  if (p.restore) {
    const uint8_t a0 = env.GraphFlagsA0(), a8 = env.GraphFlagsA8();
    if ((a0 & 1) == 0 || (a8 & 1) != 0) {
      p.restore = 0;
      p.anim = kDefaultClip;
      env.RequestClip(kDefaultClip);
    }
  }
  if (env.HasMover() && env.MoverF150() == 0) env.MoverUpdate();
  const float t = env.TimeInState();
  if (0.0f < t) {  // vcomiss; jbe
    if (env.OwnerFlag() && env.OwnerState() == 2) env.OwnerSetMode(3);
  }
}

void StationaryProcBatch(StationaryFireProc* const* list, int n, float dt, StationaryBatchEnv& env) {
  for (int i = 0; i < n; i++) {
    StationaryFireProc& p = *list[i];
    if ((p.stateFlags & 2) == 0 && (p.stateFlags & 1) != 0)
      StationaryProcBatchStep(p, float(sf(dt) * sf(p.dtScale)), env);
  }
}

void StationaryLocalInit(StationaryFireLocal& l, StationaryLocalEnv& env) {
  env.InitDriver();
  const uint64_t action = env.MessageClass("HeroStateStationaryFireAction");
  l.actionMsg = action;
  l.updateMsg = env.MessageClass("HeroStateStationaryFireUpdate");
  l.anim = 0;
  env.TimerSet(0.0f);
}

void StationaryLocalOnEnter(StationaryFireLocal& l, const uint8_t* request, StationaryLocalEnv& env) {
  env.DriverOnEnter();
  std::memcpy(&l.weapon, request + 0x27, 4);
  std::memcpy(&l.slot, request + 0x2b, 4);
  env.WeaponLookup(l.weapon);
  const Vec3 fwd = env.ActorForward();
  sf x = fwd.x, z = fwd.z;
  const sf m = fmax_sse(fmax_sse(fabs_bits(z), sf(0.0f)), fabs_bits(x));
  if (sf(0.0f) < m) {
    const sf s = sf(1.0f) / m;
    const sf sx = s * x, sz = s * z;
    const sf len = sqrt_ss(sz * sz + sx * sx);
    const sf k = sf(1.0f) / len;
    x = k * sx;
    z = k * sz;
  }
  l.aim = {float(x), 0.0f, float(z)};
  env.PickerSet();
  env.GraphFlagsClear();
}

void StationaryLocalOnExit(uint64_t next, StationaryLocalEnv& env) {
  env.BaseOnExit();
  if (!(next != 0 && next == kStationaryLocalClass) && env.HasCache208()) env.Cache208Exit();
  if (env.HasManager()) env.ManagerExit();
  if (env.HasGraph()) env.GraphFlagsSet();
}

bool StationaryLocalCheck(StationaryFireLocal& l, StationaryLocalEnv& env) {
  if (env.WeaponState() == 2) {
    const uint32_t procAnim = env.ProcAnim();
    if (l.anim == 0) {
      l.anim = procAnim;
      if (!env.TimerStart()) env.TimerSet(0.2f);
    } else if (l.anim != procAnim) {
      l.anim = procAnim;
      if (!env.TimerStart()) env.TimerSet(0.0f);
    }
  }
  if (env.TmVf6f8()) return true;
  if (env.TmVf700()) return true;
  env.ProcessorLookup();
  const bool managerA = env.ManagerA();
  const bool over = env.ManagerOver();
  const uint8_t state = env.WeaponState();
  uint32_t mode;
  if (over) mode = 0xffffffff;
  else if (!managerA) mode = 0x120c;
  else mode = state != 2 ? 1 : 0;
  uint8_t query[0x26];
  std::memset(query, 0, sizeof query);
  const uint32_t k3e = 0x3e, kMinus1 = 0xbf800000;
  std::memcpy(query + 4, &k3e, 4);
  std::memcpy(query + 8, &kMinus1, 4);
  std::memcpy(query + 0xc, &kMinus1, 4);
  query[0x24] = 1;
  if (env.GroundChecks(mode, query)) return true;
  env.GadgetConfig();
  if (!env.ProcRestore() && env.AnimDone()) {
    env.ClipReached();
  } else if (!env.ClipReached()) {
    return false;
  }
  const bool busy = env.HasCache128() && env.Cache128F68() != 0;
  uint8_t request[0x16];
  std::memset(request, 0, sizeof request);
  request[0x10] = busy;
  if (env.TmVf6f0(request)) return true;
  const bool idle = env.CharacterF50() == 0;
  return env.TmIdle(idle, idle ? 0x3d7c2134 : 0);
}

}  // namespace msm2::state
