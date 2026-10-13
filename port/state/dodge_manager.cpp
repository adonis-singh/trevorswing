#include "msm2/dodge_manager.h"
#include "msm2/components.h"
#include <cstring>
#include <stdexcept>

namespace msm2::state {
namespace {
template<class T> T get(const DodgeManager& m, size_t off) {
  T value;
  std::memcpy(&value, m.b + off, sizeof value);
  return value;
}
template<class T> void set(DodgeManager& m, size_t off, T value) { std::memcpy(m.b + off, &value, sizeof value); }
template<class T> T field(std::span<uint8_t> message, size_t off) {
  if (off > message.size() || sizeof(T) > message.size() - off)
    throw std::logic_error("Dodge handler requires its complete native message input");
  T value;
  std::memcpy(&value, message.data() + off, sizeof value);
  return value;
}
}  // namespace

void DodgeTargetConstruct(std::span<uint8_t, 0x80> t) {
  const auto put = [&]<class T>(size_t offset, T value) { std::memcpy(t.data() + offset, &value, sizeof value); };
  t[0x78] &= 0xfc;
  put(4, uint64_t{0});
  put(0xc, uint32_t{0});
  put(0x28, uint32_t{0});
  put(0x14, uint64_t{0});
  put(0x1c, uint32_t{0});
  t[0x58] = 0;
  put(0x4c, uint64_t{0});
  put(0x44, uint64_t{0});
  put(0, uint32_t{0x1078487});
  put(0x20, uint64_t{1});
  for (const size_t offset : {0x5cu, 0x60u, 0x64u, 0x68u, 0x6cu}) put(offset, uint32_t{0xbf800000});
  put(0x74, uint32_t{0x3f800000});
  put(0x54, uint32_t{0xbf800000});
  put(0x2c, uint32_t{0x7149f2ca});
  put(0x30, uint32_t{0x3f3504e6});
  for (const size_t offset : {0x34u, 0x10u, 0x3cu, 0x40u}) put(offset, uint32_t{0xbf800000});
  put(0x38, uint32_t{1});
}

void DodgeManagerConstruct(DodgeManager& m, uint64_t componentVtable, uint64_t managerVtable) {
  if (!componentVtable || !managerVtable) throw std::logic_error("Dodge constructor requires native component metadata");
  components::Construct(m.b, reinterpret_cast<const void*>(uintptr_t(componentVtable)));
  set(m, 0, managerVtable);
  set(m, 0x50, uint32_t{0});
  for (size_t slot = 0; slot < 16; ++slot)
    for (size_t word = 0; word < 4; ++word) set(m, 0x60 + slot * 0xa0 + word * 8, uint64_t{0});
  for (size_t slot = 0; slot < 32; ++slot) {
    set(m, 0xa60 + slot * 0x84, uint32_t{0});
    DodgeTargetConstruct(std::span<uint8_t, 0x80>(m.b + 0xa64 + slot * 0x84, 0x80));
  }
  for (size_t slot = 0; slot < 32; ++slot) set(m, 0x1ae4 + slot * 0x10, uint32_t{0});
  for (const size_t offset : {0x1d38u, 0x1d54u, 0x1d60u, 0x1d84u}) set(m, offset, uint32_t{0});
}

void DodgeManagerInitialize(DodgeManager& m, DodgeInitializeWorkspace& w, DodgeInitializeEnv& env) {
  if (!get<uint64_t>(m, 0x10)) throw std::logic_error("Dodge initialize requires its actual Actor");
  uint8_t* cache = env.HeroPointerCache(get<uint64_t>(m, 0x10));
  if (cache) {
    const uint64_t self = reinterpret_cast<uintptr_t>(&m);
    std::memcpy(cache + 0x168, &self, sizeof self);
  }
  set(m, 0x48, reinterpret_cast<uintptr_t>(cache));
  for (const size_t offset : {0x1d3cu, 0x1d44u, 0x1d4cu}) set(m, offset, uint64_t{0});
  set(m, 0x1d94, uint32_t{0x20000});
  set(m, 0xa58, uint32_t{0});
  set(m, 0x1ce4, uint64_t{0});
  set(m, 0x1cec, uint64_t{0});
  set(m, 0x1d08, uint64_t{0xc059000000000000});
  for (const size_t offset : {0x1d10u, 0x1d18u, 0x1d30u, 0x1cf4u}) set(m, offset, uint64_t{0});
  set(m, 0x1d00, uint32_t{0});
  set(m, 0x1ce0, uint32_t{0});
  set(m, 0x1cfc, uint32_t{0xbf800000});
  set(m, 0x1d20, uint64_t{0});
  set(m, 0x1d28, uint64_t{0});
  set(m, 0x1adc, uint32_t{0});
  m.b[0x1d8c] = 0;
  set(m, 0x1d58, uint64_t{0});
  for (const size_t offset : {0x1d68u, 0x1d70u, 0x1d78u}) set(m, offset, uint64_t{0xbff0000000000000});
  set(m, 0x1d80, uint32_t{0});
  m.b[0x1d98] = 0x10;
  set(m, 0x1d88, uint32_t{0});
  m.b[0x1d99] &= 0xf8;
  set(m, 0x1d90, uint32_t{0});
  std::memset(m.b + 0x58, 0, 0xa00);
  std::memset(m.b + 0xa5c, 0, 0x1080);
  env.PriusCall(0x3b2dd70, w.incoming);
  env.PriusCall(0x3b39b80, w.incoming);
  uint8_t* damage = env.CreateComponent(get<uint64_t>(m, 0x10), 0xc218410, w.incoming);
  if (!damage) throw std::logic_error("Dodge initialize requires its damage component");
  env.DamageMode(damage, 0);
  env.PriusCall(0x3b37030, w.incoming);
  uint32_t handle;
  std::memcpy(&handle, damage + 0x1c, sizeof handle);
  set(m, 0x50, handle);
  env.PriusCall(0x1b0fd50, w.parry);
  const uint64_t parryVtable = env.NativeAddress(0x542a630);  //LEA1083b54; retained through all subscriptions
  std::memcpy(w.parry, &parryVtable, sizeof parryVtable);
  w.parry[0x50] = 1;
  env.PriusCall(0x1b1d950, w.parry);
  uint8_t* parry = env.CreateComponent(get<uint64_t>(m, 0x10), 0xb1f23d0, w.parry);
  if (!parry) throw std::logic_error("Dodge initialize requires its parry component");
  std::memcpy(&handle, parry + 0x1c, sizeof handle);
  set(m, 0x1d54, handle);
  const auto put = []<class T>(uint8_t* out, size_t offset, T value) { std::memcpy(out + offset, &value, sizeof value); };
  struct Handler { uint32_t routine, message, flags; };
  for (const Handler h : {Handler{0x1087ee0, 0xc26b818, 0x10101}, {0x1087cc0, 0xba86f28, 0},
                          {0x1087e20, 0xba4a780, 0}, {0x1087da0, 0xba4a7a8, 0x10001}}) {
    put(w.delegate, 0, env.NativeAddress(h.routine));
    put(w.delegate, 8, uint64_t{0});
    put(w.delegate, 0x10, uint32_t{0});
    put(w.descriptor, 0x20, uint64_t{0});
    put(w.descriptor, 0x28, h.flags);
    std::memcpy(w.descriptor, w.delegate, sizeof w.delegate);
    put(w.descriptor, 0x18, env.MessageType(h.message));
    env.Subscribe(m, std::span<uint8_t, 0x30>(w.descriptor, 0x30));
  }
  env.ClearDebugValue();
  std::memcpy(w.parry, &parryVtable, sizeof parryVtable);
  env.PriusCall(0x1b1a250, w.parry);
  env.PriusCall(0x1b10370, w.parry);
  env.PriusCall(0x3b2e740, w.incoming);
}

void DodgeManagerDeactivate(DodgeManager& m, DodgeLifecycleEnv& env) {
  for (uint32_t i = 0; i < get<uint32_t>(m, 0xa58); ++i)
    env.ClearTarget(m, std::span<uint8_t, 0xa0>(m.b + 0x58 + size_t(i) * 0xa0, 0xa0));
  if (m.b[0x1d96] & 4) {
    m.b[0x1d96] &= 0xfb;
    const auto* cache = reinterpret_cast<const uint8_t*>(get<uint64_t>(m, 0x48));
    if (!cache) throw std::logic_error("Dodge deactivate requires its live cache on the hit-reaction branch");
    uint64_t component;
    std::memcpy(&component, cache + 0x198, sizeof component);
    if (component) env.ReleaseHitReaction(reinterpret_cast<uint8_t*>(component));
  }
  set(m, 0x1cf0, uint32_t{0});
  env.ClearWamFlags(get<uint64_t>(m, 0x10), 0x10);
}

void DodgeManagerDetach(DodgeManager& m, DodgeLifecycleEnv& env) {
  //Native base29b9e30 is the complete empty RET0 leaf.
  env.ClearDebugValue(3);
  auto* actor = reinterpret_cast<uint8_t*>(get<uint64_t>(m, 0x10));
  if (!actor) throw std::logic_error("Dodge detach requires its actual Actor");
  uint16_t count;
  std::memcpy(&count, actor + 0x88, sizeof count);
  const bool indexed = count != 0;
  uint8_t* cache = env.FindComponent(actor + (indexed ? 0x80 : 0x58), 0xb1f26d0, indexed);
  if (cache) {
    const uint64_t zero = 0;
    std::memcpy(cache + 0x168, &zero, sizeof zero);
  }
}

void DodgeManagerMessage(DodgeManager& m, uint32_t routine, std::span<uint8_t> message, DodgeMessageEnv& env) {
  switch (routine) {
    case 0x1087ee0: {
      if (field<uint8_t>(message, 0x288) & 0xf0) return;
      uint32_t value;
      if (env.Parameter(message, 4, 0xd91c3262, value)) {
        const uint32_t actor = env.ResolveParameter(value);
        if (actor && env.AddAttacker(m, actor, message)) return;
      }
      env.AddAttacker(m, field<uint32_t>(message, 0x138), message);
      return;
    }
    case 0x1087cc0: {
      if (field<uint32_t>(message, 0x144) != 0x1a) return;
      const uint32_t mode = field<uint32_t>(message, 0x138);
      if (mode != 0 && mode != 5) return;
      uint8_t* actor = env.FindActor(field<uint32_t>(message, 0x2c));
      if (!actor) return;
      uint16_t count;
      std::memcpy(&count, actor + 0x88, sizeof count);
      const bool indexed = count != 0;
      uint8_t* component = env.FindComponent(actor + (indexed ? 0x80 : 0x58), 0xad6ec60, indexed);
      if (!component) return;
      uint8_t prius[0x10];
      const uint32_t two = 0x40000000;  //Native52f9598, float2 at scoped record+8.
      std::memcpy(prius + 8, &two, sizeof two);
      const uint64_t handle = env.ReactionHandle(component);
      std::memcpy(prius, &handle, sizeof handle);
      const uint32_t owner = env.ActorId(m);
      std::memcpy(prius + 0xc, &owner, sizeof owner);
      if (handle & (uint64_t{1} << 63))
        env.CreateComponent(actor, 0xad8d420, std::span<const uint8_t, 0x10>(prius, 0x10));
      return;
    }
    case 0x1087e20: {
      env.ResetTargets(m);
      const uint32_t count = get<uint32_t>(m, 0xa58);
      const uint32_t actor = field<uint32_t>(message, 0x2c);
      const uint32_t partner = field<uint32_t>(message, 0x138);
      const auto find = [&](uint32_t id) -> uint8_t* {
        for (uint32_t i = 0; i < count; ++i)
          if (get<uint32_t>(m, 0x60 + size_t(i) * 0xa0) == id) return m.b + 0x58 + size_t(i) * 0xa0;
        return nullptr;
      };
      uint8_t* first = find(partner);
      if (!first) return;
      uint8_t* second = find(actor);
      if (!second) return;
      std::memcpy(first + 0x10, &actor, sizeof actor);
      std::memcpy(second + 0x14, &partner, sizeof partner);
      return;
    }
    case 0x1087da0: {
      if (!(m.b[0x1d97] & 0x80)) return;
      const uint32_t count = get<uint32_t>(m, 0xa58);
      const uint32_t actor = field<uint32_t>(message, 0x2c);
      for (uint32_t i = 0; i < count; ++i) {
        const size_t off = 0x58 + size_t(i) * 0xa0;
        if (get<uint32_t>(m, off + 8) != actor) continue;
        if (m.b[off + 0x38] == 2 && (m.b[off + 0x88] & 1)) {
          env.SetRecoveryMode(m, 0);
          m.b[0x1d97] &= 0x7f;
        }
        return;
      }
      return;
    }
    default: throw std::logic_error("unknown native Dodge message delegate");
  }
}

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

void DodgeManagerChain(DodgeManager& m, DodgeStartEnv& env) {
  if (!(m.b[0x1d97] & 0x40)) return;
  const float t = env.ActorRecoveryTime();
  set(m, 0x1cfc, t);
  if (!(t >= 0.0f)) env.SetRecoveryMode(0);
  m.b[0x1d97] &= 0xbf;
}

void JumpProcDodgeStart(DodgeManager& m, double now, uint32_t type, const Vec3& dir, DodgeStartEnv& env) {
  if (type == 0) return;
  if (get<uint32_t>(m, 0x1d30) == 0) DodgeManagerStart(m, now, type, 0, &dir, true, env);
  else DodgeManagerChain(m, env);
}

void DodgeManagerCooldown(DodgeManager& m, float dt, const DodgeCooldownState& state) {
  const sf t = dt;
  const auto down = [&](size_t off) {
    const sf v = get<float>(m, off);
    set(m, off, (v > t || !(t >= sf(0.0f))) ? float(v - t) : 0.0f);
  };
  if (!(sf(get<float>(m, 0x1cf4)) > sf(0.0f))) return;
  down(0x1cf4);
  down(0x1cf8);
  if (get<uint32_t>(m, 0x1d30) == 9 || state.fall || state.melee) return;
  if (state.swing && !(sf(0.0001f) > sf(get<float>(m, 0x1cf8)))) return;
  set<uint64_t>(m, 0x1cf4, 0);
}

void DodgeManagerRecovery(DodgeManager& m, DodgeRecoveryEnv& env) {
  const sf at = get<float>(m, 0x1cfc);
  if (sf(0.0f) > at) return;
  if (!(sf(env.GraphTime()) >= at)) return;
  env.SetRecoveryMode(m.b[0x1d98] & 1);
  m.b[0x1d98] &= 0xfe;
  set(m, 0x1cfc, -1.0f);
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

void DodgeManagerDecision(DodgeManager& m, uint32_t target, DodgeStartDecision* out, DodgeReactionEnv& env) {
  DodgeReactionEvent event;
  env.ConstructEvent(event);
  env.ResetEvent(event);
  const auto write = [&]<class T>(size_t off, const T& value) { std::memcpy(event.b + off, &value, sizeof value); };
  const auto bits = [&](size_t off, uint64_t mask) {
    uint64_t value;
    std::memcpy(&value, event.b + off, 8);
    write(off, value | mask);
  };
  write(0x168, target);
  write(0x16c, get<uint32_t>(m, 0x1d30));
  bits(8, 0xc00);
  bits(0x18, 0xc00);
  if (m.b[0x1d95]) {
    //DDLVector3 setter2ffddb0 writes each raw float word and both presence masks.
    write(0x158, get<Vec3>(m, 0x1d48));
    bits(0x138, 7);
    bits(0x148, 7);
  }
  uint32_t mode = 0;
  const void* settings = env.Settings();
  for (uint32_t i = 0; i < get<uint32_t>(m, 0xa58); ++i) {
    const size_t off = size_t(i) * 0xa0;
    if ((get<uint32_t>(m, off + 0xe0) & 0x20) && get<int32_t>(m, off + 0x84) < 0 &&
        target != get<uint32_t>(m, off + 0x60)) continue;
    const uint32_t result = env.React(i, settings, event, out);
    if (mode < result) mode = result;
    if (!out || result < 2) continue;
    //Native switch table1088cdc, indexed by the current1d30-1 after the target call.
    switch (get<uint32_t>(m, 0x1d30)) {
      case 5: case 6: out->flags[0] = 1; break;
      case 20: out->flags[0] = 0; break;
      case 9:
        out->flags[0] |= out->flags[3] && (get<uint32_t>(m, off + 0xe0) & 8) ? 1 : 0;
        break;
      case 12:
        if (env.CounterBlocked()) out->flags[0] = 0;
        else out->flags[0] |= out->flags[3];
        break;
      case 16: {
        const uint32_t flags = get<uint32_t>(m, off + 0xe0);
        const uint8_t active = uint8_t(flags >> 3 & 1);
        if (!active || ((flags & 0x800) && !(flags & 0x400))) out->flags[0] |= out->flags[3];
        out->flags[5] = active;
        break;
      }
      case 17:
        out->flags[0] |= out->flags[3];
        out->flags[2] = 1;
        break;
      case 23:
        out->flags[0] |= out->flags[3];
        if (m.b[off + 0x90] == 2) out->flags[1] = 1;
        break;
      case 1: case 2: case 3: case 8: case 10: case 11: case 13: case 14: case 19: case 22:
        out->flags[0] |= out->flags[3];
        break;
      default: break;
    }
  }
  if (mode) {
    write(0x170, mode);
    bits(8, 0x1000);
    bits(0x18, 0x1000);
    const uint32_t actor = env.ActorId();
    env.SendEvent(event, actor);
  }
  env.ClearEventFields(event);
  if (out) out->mode = mode;
  env.DestroyEvent(event);
}

void DodgeManagerStart(DodgeManager& m, double now, uint32_t type, uint32_t target,
                       const Vec3* dir, bool allowCounterImmunity, DodgeStartEnv& env) {
  if (type == 0) return;
  const DodgeStartConfig& config = env.StartConfig();
  set<uint32_t>(m, 0x1cf0, 0);
  env.ClearWamFlags(0x10);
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
    env.SetWamFlags(0x10);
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
