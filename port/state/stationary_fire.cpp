// HeroStateStationaryFire / HeroStateStationaryFireLocal (msm2/state_stationary_fire.h), from the disassembly.
#include <bit>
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

void StationaryProcOnEnter(StationaryFireProc& p, const uint8_t* request, StationaryProcEnterEnv& env) {
  env.StateOnEnter();
  std::memcpy(&p.anim, request + 0x23, 4);
  p.restore = 0;
  env.OwnerMode(3);
  env.OwnerMode1();
  uint32_t weaponHandle, slot;
  std::memcpy(&weaponHandle, request + 0x27, 4);
  std::memcpy(&slot, request + 0x2b, 4);
  const uint64_t weapon = env.WeaponOf(weaponHandle);
  Vec3 forward, position;
  env.ActorFrame(&forward, &position);
  const Vec3 aim = weapon ? env.WeaponAim(weapon, slot, position) : forward;
  if (const uint64_t entity = env.GraphEntity()) {
    env.EntityPin(entity, 0xe2e03384);
    env.EntityPin(entity, 0x4548da6);
    env.EntityPin(entity, 0x3b8958d4);
    env.EntityPin(entity, 0x5398d53b);
  }
  env.SetTag(0xe2e03384, 0x93ecf2a);
  env.DirectionTag(aim);
  env.SetStance(0x28320e0e);
  env.StanceSet2(env.StanceValue());
  if (p.anim == 0 && weapon) {
    uint32_t f74;
    if (env.WeaponSlotF74(weapon, slot, &f74)) {
      p.anim = f74;
      if (f74 != 0) env.OwnerMode(2);
    }
  }
  if (p.anim == 0) {
    const uint32_t character = env.CharacterF50();
    if (env.GraphVar(0x6341694) == 0xdbbbceaf) {
      p.anim = 0x1902089f;
      p.restore = 1;
    } else if (character == 0) {
      p.anim = 0x1622dd14;
      p.restore = 1;
    } else {
      p.anim = kDefaultClip;
    }
  }
  p.graphHandle = env.RequestClip(p.anim);
  float range;
  if (env.ClipRange(p.graphHandle, &range)) {
    p.clipLimit = range;
    if (!(range >= 0.0f)) p.clipLimit = std::bit_cast<float>(0x7149f2cau);  // vcomiss; jae: unordered is below
  }
  if (env.HasCache98()) env.Cache98Set();
  const uint32_t mode = env.GraphVar(0x557e5c21);
  const bool c2c8 = env.Cache2c8Test();
  if (c2c8 && mode == 0x4655a8c0) {
    if (env.HasIk()) {
      env.IkBlend(kIkTargetA, 1, 0, 1.0f, 1.0f, kIkTargetA);
      env.IkBlend(kIkTargetB, 1, 0, 1.0f, 1.0f, 0xacad8f10);
      env.IkEnable();
      if (env.HasIk2()) {
        env.Ik2Target(kIkTargetA, 0);
        env.Ik2Target(kIkTargetB, 0);
      }
    }
  } else if (env.HasIk()) {
    env.IkDisable();
    env.IkBlend(kIkTargetA, 1, 1, 0.45f, 0.45f, 0);
    env.IkBlend(kIkTargetB, 1, 1, 0.45f, 0.45f, 0);
  }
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

void StationaryLocalBatchAStep(StationaryFireLocal&, StationaryLocalEnv& env) {
  Mat4 m;
  float scaleZ = 0.0f;
  sf fx, fy, fz;  // the forward row over the scale
  if (env.ActorTransform(&m, &scaleZ)) {
    if (sf(scaleZ) > sf(0.0f)) {  // vcomiss scale, 0; jbe
      const sf inv = sf(1.0f) / sf(scaleZ);
      fz = inv * sf(m.r[2].z), fy = inv * sf(m.r[2].y), fx = inv * sf(m.r[2].x);
    } else {
      fz = sf(0.0f) * sf(m.r[2].z), fy = sf(0.0f) * sf(m.r[2].y), fx = sf(0.0f) * sf(m.r[2].x);
    }
  } else {
    fx = 0.0f, fy = 0.0f, fz = 1.0f;
  }
  const Vec3 a = env.GraphAim();
  // aim in the actor frame: column k of the rows, (r0.k * a.x + r1.k * a.y) + r2.k * a.z, the matrix first in every product
  const auto col = [&](sf r0, sf r1, sf r2) { return float((r0 * sf(a.x) + r1 * sf(a.y)) + r2 * sf(a.z)); };
  const float local[3] = {col(m.r[0].x, m.r[1].x, m.r[2].x), col(m.r[0].y, m.r[1].y, m.r[2].y), col(m.r[0].z, m.r[1].z, m.r[2].z)};
  const float forward[3] = {float(fx), float(fy), float(fz)};
  env.MessageBegin();
  env.MessageSet(env.MessageIndex(0xb37847ee), forward, 0xc);
  env.MessageSet(env.MessageIndex(0xcb86ef8f), local, 0xc);
  env.MessageSend();
}

void StationaryLocalBatchBStep(StationaryFireLocal& l, StationaryLocalEnv& env) {
  if (env.ManagerA()) l.f188 = double(float(env.ManagerTime()));
  env.TrackerPrep();
  const float yaw = env.TrackerVf58();
  const float pitch = env.TrackerVf50();
  env.GraphFlagsSet();
  env.MessageBegin();
  env.MessageSet(env.MessageIndex(0x3cb31d7d), &yaw, 4);
  env.MessageSet(env.MessageIndex(0x3ecc7218), &pitch, 4);
  env.MessageSend();
  env.GraphCall28ce350();
  env.GraphFlagsClear();
  env.DriverTail();
}

void StationaryLocalBatchA(StationaryFireLocal* const* list, int n, StationaryLocalEnv& env) {
  for (int i = 0; i < n; i++) {
    const uint8_t f = reinterpret_cast<const uint8_t*>(list[i])[0x25];
    if ((f & 2) == 0 && (f & 1) != 0) StationaryLocalBatchAStep(*list[i], env);
  }
}

void StationaryLocalBatchB(StationaryFireLocal* const* list, int n, StationaryLocalEnv& env) {
  for (int i = 0; i < n; i++) {
    const uint8_t f = reinterpret_cast<const uint8_t*>(list[i])[0x25];
    if ((f & 2) == 0 && (f & 1) != 0) StationaryLocalBatchBStep(*list[i], env);
  }
}

}  // namespace msm2::state
