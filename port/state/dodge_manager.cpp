#include "msm2/dodge_manager.h"
#include <cstring>

namespace msm2::state {
namespace {
template<class T> T get(const DodgeManager& m, size_t off) {
  T value;
  std::memcpy(&value, m.b + off, sizeof value);
  return value;
}
template<class T> void set(DodgeManager& m, size_t off, T value) { std::memcpy(m.b + off, &value, sizeof value); }
}  // namespace

void DodgeManagerContinue(DodgeManager& m, double now, DodgeManagerEnv& env) {
  if (get<uint32_t>(m, 0x1d30) == 0) return;
  if (get<uint32_t>(m, 0x1d34) >= 2) set(m, 0x1d08, now);
  set<uint64_t>(m, 0x1d30, 0);
  set<uint32_t>(m, 0x1ce8, 0);
  env.ClearDebugValue();
  m.b[0x1d97] &= 0x3f;
  m.b[0x1d98] &= 0xfe;
  set(m, 0x1cfc, -1.0f);
  const float cap = env.RecoveryCap();
  if (!(0.0f > cap)) {
    for (uint32_t i = 0; i < get<uint32_t>(m, 0x1ce0); ++i) {
      const size_t off = 0x1aec + 16u * i;
      set(m, off, float(fmin_sse(sf(get<float>(m, off)), sf(cap))));
    }
  }
  for (uint32_t i = 0; i < get<uint32_t>(m, 0xa58); ++i) {
    const size_t off = 0xe4 + 0xa0u * i;
    const uint32_t flags = get<uint32_t>(m, off);
    if (flags & 1) set(m, off, (flags & ~1u) | 0x100000u);
  }
  if (env.HasFx()) env.StopFx(0x81887476);
  const uint32_t actor = env.ActorId();
  env.SendEvent(0x23727292, actor);
  set(m, 0x1cf0, 0.001f);
}

Vec3 DodgeManagerDirectionHint(const DodgeManager& m) { return get<Vec3>(m, 0x1d3c); }

Vec3 DodgeManagerDirection(const DodgeManager& m, const Vec3& dir, DodgeManagerEnv& env) {
  for (uint32_t i = 0; i < get<uint32_t>(m, 0xa58); ++i) {
    const size_t off = 0x58 + 0xa0u * i;
    if ((get<uint32_t>(m, off + 0x88) & 0x2000000) && (get<uint32_t>(m, off + 0x8c) & 8))
      return env.TargetDirection({m.b + off, 0xa0}, dir, get<float>(m, off + 0x68));
  }
  return dir;
}

void DodgeManagerStart(DodgeManager& m, double now, uint32_t type, uint32_t target,
                       const Vec3* dir, bool allowCounterImmunity, DodgeStartEnv& env) {
  if (type == 0) return;
  const DodgeStartConfig& config = env.StartConfig();
  set<uint32_t>(m, 0x1cf0, 0);
  env.ClearActorDamageFlags(0x10);
  if (dir) set(m, 0x1d48, *dir);
  m.b[0x1d95] = dir != nullptr;
  for (uint32_t i = 0; i < get<uint32_t>(m, 0xa58); ++i) {
    const size_t off = 0xe4 + 0xa0u * i;
    set(m, off, get<uint32_t>(m, off) & ~0x20000u);
  }
  set(m, 0x1d30, type);
  if (type == 9) {
    set(m, 0x1cf4, config.airDodgeCooldown);
    set(m, 0x1cf8, float(sf(config.airDodgeCooldown) * sf(0.9f)));
  }
  set(m, 0x1d38, target);
  m.b[0x1d97] &= 0x3f;
  set(m, 0x1cfc, -1.0f);
  const DodgeStartDecision decision = env.Decision(target);
  set(m, 0x1d34, decision.mode);
  set(m, 0x1d10, now);
  const size_t timing = type == 0xd ? 2 : type == 0x11 ? 4 : type == 0x12 ? 3 : decision.mode != 0 ? 1 : 0;
  set(m, 0x1ce8, config.persistTimes[timing]);
  set(m, 0x1cec, config.persistTimes[timing]);
  if (decision.flags[5] == 0)
    env.NotifyDirection(target, dir ? *dir : env.ActorForward(), type, decision.mode);
  uint32_t mode = get<uint32_t>(m, 0x1d34);
  if (mode >= 2) {
    if (target) env.DamageImmunity(target, 0x8000, config.counterDamageImmunityTime);
    if (decision.flags[0] && allowCounterImmunity) {
      env.DamageImmunity(target, 0x8000, 1.0f);
      if (decision.flags[2]) m.b[0x1d97] |= 0x40;
      else if (decision.flags[1]) m.b[0x1d97] |= 0x80;
      else {
        const float duration = env.ActorRecoveryTime();
        set(m, 0x1cfc, duration);
        if (duration >= 0.0f) m.b[0x1d98] = (m.b[0x1d98] & 0xfe) | (decision.flags[4] & 1);
        else env.SetRecoveryMode(decision.flags[4]);
      }
    }
    env.SetActorDamageFlags(0x10);
    mode = get<uint32_t>(m, 0x1d34);
    if (mode == 2 || mode == 3) {
      const uint32_t actor = env.ActorId();
      env.SendEvent(mode == 2 ? 0x5f9ae3a4 : 0x3cd06219, actor);
      const void* entity = env.ResolveTarget(target);
      env.NotifyTarget(mode == 2 ? 0x25 : 0x26, entity);
    }
  } else if (mode == 0) {
    const uint32_t actor = env.ActorId();
    env.SendEvent(0xeedb2021, actor);
  }
  if (env.HasSelector() && env.SelectorMode() == 4 && env.FindCooldown()) {
    if (env.HasCooldown(0x22a872be)) env.RemoveCooldown(0x22a872be);
    env.SetCooldown("Hero Takedown", 0x22a872be, 0.5f);
  }
}
}  // namespace msm2::state
