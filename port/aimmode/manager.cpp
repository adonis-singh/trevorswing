// HeroAimManagerLocal's aim mode: the update 0x104c100 and the helpers it calls (docs/re/abilities/slingshot.md).
#include "msm2/aim_manager.h"

#include "msm2/math.h"

namespace msm2::aim {

namespace {

sf F(uint32_t bits) { return __builtin_bit_cast(float, bits); }

constexpr uint32_t kAimMode = 0x514d1888, kAimModeAlt = 0xff5f38cd;  // the second with selector mode 4
constexpr uint32_t kSwing = 0xcd07a28;                               // RT
constexpr uint32_t kAimToggle = 0x80cf9ef5;
constexpr uint32_t kLockAim = 0x2d, kLockAbility = 0x26;
constexpr uint32_t kEventStart = 0x5f280337, kEventStop = 0x4d18dd01, kEventSlow = 0x558f694a;
const sf kHoldEps = F(0x38d1b717);       // .rdata 0x52f7dd4, 0.0001
const sf kHoldTime = F(0x3eb33333);      // .rdata 0x531efac, 0.35
const sf kHoldTimeShort = F(0x3de147ae); // .rdata 0x5428f00, 0.11
const float kCutTime = 0.25f;            // .rdata 0x52f8510

}  // namespace

void AimManagerActivate(AimManager& m) {
  m.slowCooldown = 0.0f;
  m.slowMax = 0.0f;
  m.slowState = 0;
  m.slowEnabled = 1;
  m.events = 1;
  m.turning = 0;
  m.minTime = 0.0f;
  m.hold = 0.0f;
  m.heldBand = 0;
  m.released = 1;
  m.skip = 0;
  m.force = 0;
  m.entered = 0;
  m.latched = 0;
  m.fc9b4 = -1;
  m.fc9b0 = 0;
  m.slowDelay = 0.0f;
  m.setting54 = 0;
  m.fc9cc = 0;
  m.fc9d0 = 0;
  m.fc9d1 = 0;
  m.fc9e4 = -1;
  m.cameraCut = 0;  // 0x10410c0 on the +0x1d8 block
  for (ViewColl& v : m.view) ViewCollActivate(v);
}

bool AimAllowed(const AimManager&, AimManagerEnv& env) {
  if (!env.HasSelector()) return true;
  const int32_t a = env.SelectorMode();
  const int32_t b = env.SelectorMode();
  if (a != 4 && b != 6) return true;
  if (env.HasMacro() && env.MacroHas(0x20000000)) return false;
  if (!env.HasCombat() || !env.CombatAction()) return false;
  return (env.ActionFlags() >> 15 & 1) != 0;
}

bool AimSlowMotionReady(const AimManager& m, const AimGlobals& g, AimManagerEnv& env) {
  if (m.type == 0) return false;
  if (!(sf(0.0f) >= sf(m.slowCooldown))) return false;
  if (m.turning) return false;
  if (!env.ActorFree(env.ActorHandle())) return false;
  if (env.ActorHeld(env.ActorHandle())) return false;
  const bool macro = env.HasMacro();
  if (macro && env.MacroHas(0x800000)) return false;
  if (env.HasLock() && env.LockHas(kLockAbility)) return false;
  if (env.PerchTargetF9c()) return false;
  if (m.lockOn != 0) return false;
  if (g.control != 3 || m.type != 2) return true;
  return macro && env.MacroHas(0x20);
}

void AimSlowMotion(AimManager& m, bool now, AimManagerEnv& env) {
  const bool quiet = env.QuietF48() > 0;
  if (!m.slowEnabled || m.slowState == 2 || quiet) return;
  const AimModeConfig* c = env.Config();
  if (m.slowState == 0) {
    m.slowDelay = c->slowDelay;
    m.slowState = 1;
  }
  // vucomiss: equal or unordered.
  if (!(m.slowDelay == 0.0f || m.slowDelay != m.slowDelay) && !now) return;
  m.slowState = 2;
  float scale;
  if (c) {
    m.slowMax = c->slowMax;
    m.slowDelay = 0.0f;
    m.slowCooldown = 0.0f;
    scale = c->slowScale;
  } else {
    scale = 1.0f;
    m.slowCooldown = 0.0f;
    m.slowMax = 0.0f;
    m.slowDelay = 0.0f;
  }
  env.TimeScale(scale);
  env.Event(kEventSlow, env.ActorHandle());
}

void AimStop(AimManager& m, AimManagerEnv& env) {
  if (m.fc9d1 && env.HasEffects()) {  // 0x1047780
    env.EffectsClear(0x10);
    const int32_t id = m.fc9d1 ? m.fc9bc : 0;
    if (id == env.EffectsCurrent()) env.EffectsStop();
  }
  env.ReleaseHandle();
  m.fc9bc = 0;
  m.fc9c0 = -1;
  const uint32_t id = m.fc9d8;
  m.fc9d0 = 0;
  m.fc9d1 = 0;
  if (id) {
    env.EndId(m.fc9d8);
    m.fc9d8 = 0;
  }
}

void AimManagerUpdate(AimManager& m, float dt, const AimGlobals& g, AimManagerEnv& env) {
  const bool inputObject = env.HasInputObject();
  const bool locked = env.HasLock() && env.LockHas(kLockAbility);
  m.setting54 = uint8_t(env.GameSetting(0x54)) != 0;
  const sf frameDt = float(g.frameDt);  // vcvtpd2ps
  const sf t = m.minTime;
  m.minTime = float(t > frameDt || !(frameDt >= sf(0.0f)) ? t - frameDt : sf(0.0f));
  const bool mode4 = env.HasSelector() && env.SelectorMode() == 4;
  const uint32_t action = mode4 ? kAimModeAlt : kAimMode;

  bool allowed = false;
  if (!m.skip && !env.ActorHeld(env.ActorHandle()) && env.ActorFree(env.ActorHandle()) &&
      !(env.HasMacro() && env.MacroHas(0x800000)) && AimAllowed(m, env)) {
    const bool camera = !env.HasCamera() || env.CameraActive() || env.CameraIdle() || env.MacroHas(0x10000) ||
                        m.lockOn != 0;
    allowed = camera && env.Config() != nullptr;
  }

  // bl: the aim binding counts as held this frame.
  bool held = false;
  if (!locked) {
    const AimModeConfig* c = env.Config();
    if (c && env.HasInputMap()) held = (c->repress ? env.InputPressed(action) : env.InputAbove(action, nullptr)) == 1;
  }
  const bool setting53 = env.Setting53();
  if (setting53) {
    held = !(kHoldEps >= sf(m.hold));
    const int32_t r = env.HasInputMap() ? env.InputHeld(action) : -1;
    const uint8_t band = r < 0 ? 0 : uint8_t(r);
    if (band == 1 && m.heldBand != 1)
      held = held ? false : !locked;
    else
      held = held ? !locked : false;
    m.heldBand = band;
  }
  if (held) {
    m.released = 0;
    env.TargetTick();
  }
  bool trigger;
  if (setting53) {
    held = !locked && !m.released && held;
    trigger = !(kHoldEps >= sf(env.TriggerB8()));
  } else {
    held = !locked && !m.released && env.HasInputMap() && env.InputAbove(action, nullptr) == 1;
    trigger = env.HasInputMap() && env.InputAbove(kSwing, nullptr) == 1;
  }
  const bool rt = env.HasInputMap() && !mode4 && trigger;
  m.hold = held ? float(sf(dt) + sf(m.hold)) : 0.0f;
  sf threshold = rt ? kHoldTime : kHoldTimeShort;
  if (g.g50cf8 && mode4) threshold = sf(0.0f);

  bool action3 = false;
  if (env.HasCombat() && env.CombatAction()) {
    action3 = true;
    env.ActionPoll();
  }
  const bool over = !(threshold >= sf(m.hold));
  if (inputObject) env.InputObjectUpdate();

  int32_t next = 0;
  const int32_t old = m.type;
  bool compare = true;
  if ((allowed && over) || m.force) {
    next = 1;
    switch (g.control) {
      case 0: break;
      case 1: {
        const float* thr = env.AnalogThresholds();
        const float q[5] = {m.type == 2 ? thr[1] : thr[0], 0.0f, 0.0f, 0.2f, 0.2f};  // .rdata 0x5428f20
        if (!locked && env.HasInputMap() && env.InputAbove(action, q) == 1) next = 2;
        break;
      }
      case 2:
        if (env.ButtonPressed(kAimToggle)) {
          if (m.type != 2)
            next = 2;
          else
            compare = false;  // 2 -> 1 without 0x104c6e2's comparison
        } else if (m.type == 2) {
          next = 2;
        }
        break;
      case 3:
        if (action3 && uint8_t(env.ActionF624() - 1) <= 1) next = 2;
        break;
      default: break;
    }
  }
  if (!compare || next != old) {
    const bool quiet = env.QuietF48() > 0;
    if (old == 0) {
      if (next != 0 && env.HasLock()) env.LockAdd(kLockAim, 2);
    } else {
      if (next == 0) {
        m.released = 1;
        m.entered = 0;
        m.latched = 0;
        m.minTime = 0.0f;
        AimStop(m, env);
        if (m.events && !quiet) env.Event(kEventStop, env.ActorHandle());
        if (env.HasLock()) env.LockRelease(kLockAim, 2);
        if (env.LookMoverGyro(0) && AimAllowed(m, env)) env.CameraCut(kCutTime);
      }
      if (old == 2 && next != 2) m.latched = 0;
    }
    env.SyncDirty();
    m.type = next;
    if (next != 0 && old == 0) {
      const AimModeConfig* c = env.Config();
      env.TargetTick();
      if (AimSlowMotionReady(m, g, env)) AimSlowMotion(m, false, env);
      m.entered = 1;
      m.fc9b4 = -1;
      m.fc9b0 = 0;
      const float minTime = c ? c->minDuration : 0.0f;
      m.fc9c4 = 0;
      m.fc9c8 = -1;
      m.fc9cc = 0;
      m.minTime = minTime;
      m.fc9e4 = -1;
      m.fc9e8 = 0;
      if (m.events && !quiet) env.Event(kEventStart, env.ActorHandle());
    }
    bool done = false;
    if (m.type == 2) {
      if (old == 2) {
        done = true;
      } else {
        m.latched = 1;
        m.fc9cc = 0;
        m.fc9c4 = 0;
        m.fc9c8 = -1;
      }
    }
    if (!done && old == 0 && m.type == 1 && AimAllowed(m, env)) {
      if (m.cameraCut) env.CameraCut(kCutTime);
      env.LookMoverGyro(1);
    }
  }
  if (m.type != 0 && g.control == 2) env.ButtonConsume(kAimToggle);
  m.skip = 0;
}

}  // namespace msm2::aim
