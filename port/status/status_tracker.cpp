// StatusEffectTrackerBase / StatusEffectTrackerWebbed (msm2/status_tracker.h), from the disassembly (the Webbed vf11 has five chunks).
#include "msm2/status_tracker.h"

#include <cstring>

namespace msm2::status {

namespace {
using shot::DamageEvent;
constexpr float kEps = FloatFromBits(0x38d1b717);      // .rdata 0x52f7dd4
constexpr float kOne = FloatFromBits(0x3f800000);      // .rdata 0x52f5cb8
constexpr float kMinusOne = FloatFromBits(0xbf800000); // .rdata 0x52f5cbc
constexpr float kHundred = FloatFromBits(0x42c80000);  // .rdata 0x52f82c8
constexpr float kHalf = FloatFromBits(0x3f000000);     // .rdata 0x52f7df0
constexpr float kRand = FloatFromBits(0x34000001);     // .rdata 0x52fa254 (2^-23 plus an ulp: 1.19209304e-07)

template <class T>
T Load(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T>
void Store(uint8_t* p, size_t off, const T& v) {
  std::memcpy(p + off, &v, sizeof v);
}
uint32_t PackHandle(const uint8_t* actor) { return ((uint32_t(Load<uint16_t>(actor, 8)) & 0x7ff) << 20) | (Load<uint32_t>(actor, 0xc) & 0xfffff); }
void* Find(TrackerEnv& env, const uint8_t* actor, uint32_t cls) {
  return Load<uint16_t>(actor, 0x88) > 0 ? env.FindComponentTable(actor + 0x80, cls) : env.FindComponentList(actor + 0x58, cls);
}
void Mark(uint8_t* e, uint64_t bits) {
  Store<uint64_t>(e, 8, Load<uint64_t>(e, 8) | bits);
  Store<uint64_t>(e, 0x18, Load<uint64_t>(e, 0x18) | bits);
}
float Now(TrackerEnv& env) { return float(narrow(sd(env.GameTime()))); }  // vcvtpd2ps of the game clock

// The buildup event both AddStatus versions post: the tracker's type and the percent of the limit (the base class also the amount added).
void PostBuildup(Tracker& t, const float* amount, TrackerEnv& env) {
  const uint32_t sender = PackHandle(t.at<const uint8_t*>(Tracker::kActor));
  uint8_t* ev = env.PostEvent(kEventBuildup, sender);
  Store<uint32_t>(ev, 0x138, t.at<uint32_t>(Tracker::kType));
  Mark(ev, 0x200);
  Store<float>(ev, 0x13c, float((sf(t.at<float>(Tracker::kAmount)) / sf(t.at<float>(Tracker::kLimit))) * sf(kHundred)));
  if (amount) {
    Store<float>(ev, 0x140, *amount);
    Mark(ev, 0xc00);
  } else {
    Mark(ev, 0x400);
  }
}

// The default basis the facing is read from: [actor] is the physics object, the static identity matrix 0xa019980 without one (row 2 at +0x20).
const uint8_t* FacingBasis(const Tracker& t) {
  static const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  const uint8_t* object = Load<const uint8_t*>(t.at<const uint8_t*>(Tracker::kActor), 0);
  return object ? object : reinterpret_cast<const uint8_t*>(kIdentity);
}

// The web shell's asset pick: the tracker's own descriptors (+0x370 / +0x388), the Bot's shell config (0x3f0cc0) overriding them; a descriptor whose key has its sign bit set is
// "none" and the next one is used. initial: the first build-up (it also stops at the +0x3a0 flag), full: the effect started.
struct Shell {
  uint64_t key;
  const void* name;
};
Shell PickShell(Tracker& t, TrackerEnv& env, bool initial) {
  const auto blocked = [&] { return initial && t.at<uint8_t>(Tracker::kShellFullOnly) != 0; };
  const auto negative = [](uint64_t k) { return int32_t(k >> 32) < 0; };
  uint64_t key = t.at<uint64_t>(0x37c);
  const void* name = env.ShellName(t.b + Tracker::kShellInitial);
  if (!negative(key) && !blocked()) {
    key = t.at<uint64_t>(0x394);
    name = env.ShellName(t.b + Tracker::kShellFull);
  }
  const uint8_t* actor = t.at<const uint8_t*>(Tracker::kActor);
  if (void* bot = Find(env, actor, kClsBot)) {
    if (const uint8_t* cfg = env.BotShellConfig(bot)) {
      key = Load<uint64_t>(cfg, 0x14);
      name = env.ShellName(cfg + 8);
      if (!negative(key) && !blocked()) {
        key = Load<uint64_t>(cfg, 0x2c);
        name = env.ShellName(cfg + 0x20);
      }
    }
  }
  return {key, name};
}
}  // namespace

void CopyEventIdentity(Tracker& t, const DamageEvent& e, TrackerEnv& env) {
  env.CopyEvent(t, e);
  t.at<uint32_t>(Tracker::kEventDamageHash) = e.at<uint32_t>(DamageEvent::kDamageHash);
  t.at<uint16_t>(Tracker::kEventWeapon) = e.at<uint16_t>(DamageEvent::kWeapon);
  t.at<uint8_t>(Tracker::kEventMacro) = e.at<uint8_t>(DamageEvent::kWeaponMacro);
  t.at<uint32_t>(Tracker::kEventRequestFlags) = e.at<uint32_t>(DamageEvent::kRequestFlags);
}

void HandleDamageEvent(Tracker& t, const DamageEvent& e, TrackerEnv& env) {
  if (e.at<uint32_t>(0x288) & 0xf0) return;
  if (env.IsBlocked(t)) return;
  sf amount = 0.0f, duration = 0.0f, actionCount = kMinusOne;
  const uint32_t n = e.at<uint32_t>(DamageEvent::kStatusData + 8);
  for (uint32_t i = 0; i < n; ++i) {
    const uint32_t type = Load<uint32_t>(env.StatusEntryAt(e, i), 0x28);
    if (t.at<uint32_t>(Tracker::kType) != type && t.at<uint32_t>(Tracker::kType) != env.RemapType(type)) continue;
    amount = amount + sf(Load<float>(env.StatusEntryAt(e, i), 0x2c));  // the entry is fetched again for each field
    duration = fmax_sse(sf(Load<float>(env.StatusEntryAt(e, i), 0x30)), duration);
    actionCount = fmax_sse(sf(Load<float>(env.StatusEntryAt(e, i), 0x34)), actionCount);
  }
  amount = amount * sf(t.at<float>(Tracker::kIncomingModifier));
  if (!(amount > sf(kEps))) return;
  uint32_t damager = e.at<uint32_t>(DamageEvent::kDamager);
  const uint8_t* actor = env.ResolveActor32(&damager);
  if (!actor) return;
  t.at<float>(Tracker::kEventDuration) = float(duration);
  t.at<float>(Tracker::kEventActionCount) = float(actionCount);
  t.at<float>(Tracker::kEventAmount) = float(amount);
  CopyEventIdentity(t, e, env);
  // The source id: the Bot, HeroCharacter or Component of the topmost actor the damager is attached to (+0x1c).
  while (const uint8_t* parent = env.ParentActor(actor)) actor = parent;
  uint32_t source = 0;
  void* comp = Find(env, actor, kClsBot);
  if (!comp) comp = Find(env, actor, kClsHeroCharacter);
  if (!comp) comp = env.FindComponentLoose(actor + 0x58, 0xbae4830);
  if (comp) source = Load<uint32_t>(static_cast<const uint8_t*>(comp), 0x1c);
  env.AddStatus(t, float(amount), source);
}

void AddStatusBase(Tracker& t, float amount, uint32_t source, TrackerEnv& env) {
  const sf blockoutEnd = sf(t.at<float>(Tracker::kBlockoutLength)) + sf(t.at<float>(Tracker::kBlockoutStart));
  if (blockoutEnd > sf(Now(env))) return;
  const sf x = fmax_sse(sf(amount) + sf(t.at<float>(Tracker::kAmount)), sf(0.0f));
  const sf amountNow = fmin_sse(x, sf(t.at<float>(Tracker::kLimit)));
  t.at<float>(Tracker::kAmount) = float(amountNow);
  t.at<float>(Tracker::kIdle) = 0.0f;
  if (amountNow > sf(0.0f)) env.SetFlag(t, 8);
  PostBuildup(t, &amount, env);
  const float limit = t.at<float>(Tracker::kLimit), now = t.at<float>(Tracker::kAmount);
  if (limit < now || limit > now) return;  // vucomiss; jne: only at the limit (unordered counts as equal)
  const uint8_t* comp = env.LookupComponent(&t.at<uint32_t>(Tracker::kEffect));
  if (comp && t.at<uint32_t>(Tracker::kSource) == Load<uint32_t>(comp, 0x48)) {
    env.RefreshEffect(t);
  } else if (const uint8_t* created = env.CreateEffect(t, source)) {
    t.at<uint32_t>(Tracker::kEffect) = Load<uint32_t>(created, 0x1c);
    t.at<uint32_t>(Tracker::kSource) = source;
  } else {
    t.at<uint64_t>(Tracker::kEffect) = 0;
  }
}

void AddStatusWebbed(Tracker& t, float amount, uint32_t source, TrackerEnv& env) {
  sf amt = amount;
  const sf resistance = t.at<float>(Tracker::kResistance);
  if (resistance > sf(0.0f)) {
    sf idle = 0.0f;
    if (t.at<uint32_t>(Tracker::kEffect) == 0) idle = narrow(sd(env.GameTime()) - sd(t.at<double>(Tracker::kLastWebbed)));
    sf kept = resistance;
    if (idle > sf(t.at<float>(Tracker::kResistanceResetTime))) {
      t.at<uint32_t>(Tracker::kResistance) = 0;
      kept = 0.0f;
    }
    amt = amt * (sf(kOne) - kept);
  }
  t.at<float>(Tracker::kLimit) = env.ResolveThreshold(t.at<float>(Tracker::kThreshold), t.at<const uint8_t*>(Tracker::kActor));
  if (amt > sf(0.0f)) {
    if (!(t.at<float>(Tracker::kAmount) < 0.0f || t.at<float>(Tracker::kAmount) > 0.0f)) {  // the first build-up: the shell starts
      env.SetFlag(t, 8);
      env.SetFlag(t, 0x20);
      const Shell shell = PickShell(t, env, true);
      if (int32_t(shell.key >> 32) < 0) env.CreateShell(t, "_webImpact_initial", shell.key, shell.name);
      env.ShellDone(t);
    }
    env.ShellUpdate(t);
  }
  uint32_t sourceHandle = source;
  const uint8_t* comp = env.LookupComponent(&sourceHandle);
  t.at<uint32_t>(Tracker::kAttacker) = PackHandle(Load<const uint8_t*>(comp, 0x10));
  const uint8_t* basis = FacingBasis(t);
  bool behind = false;
  if (comp) {
    const Vec3 self = *env.ActorPosition(&t), from = *env.ActorPosition(comp);
    const sf dy = sf(from.y) - sf(self.y), dx = sf(from.x) - sf(self.x), dz = sf(from.z) - sf(self.z);
    const sf dot = (dy * sf(Load<float>(basis, 0x24)) + dx * sf(Load<float>(basis, 0x20))) + dz * sf(Load<float>(basis, 0x28));
    behind = !(dot >= sf(0.0f));
  }
  const sf limit = t.at<float>(Tracker::kLimit);
  if (behind) {
    t.at<float>(Tracker::kBack) = float(fmin_sse(amt + sf(t.at<float>(Tracker::kBack)), limit));
  } else {
    t.at<float>(Tracker::kFront) = float(fmin_sse(amt + sf(t.at<float>(Tracker::kFront)), limit));
  }
  const sf sum = amt + sf(t.at<float>(Tracker::kAmount));
  const sf amountNow = fmin_sse(fmax_sse(sum, sf(0.0f)), limit);
  t.at<float>(Tracker::kIdle) = 0.0f;
  t.at<float>(Tracker::kAmount) = float(amountNow);
  PostBuildup(t, nullptr, env);
  if (limit > sf(t.at<float>(Tracker::kAmount))) return env.NotFull(t);

  const sf over = fmin_sse(fmax_sse((sum - amountNow) + sf(t.at<float>(Tracker::kOverflow)), sf(0.0f)), limit);
  t.at<float>(Tracker::kOverflow) = float(over);
  const uint8_t* current = env.LookupComponent(&t.at<uint32_t>(Tracker::kEffect));
  if (current && t.at<uint32_t>(Tracker::kSource) == Load<uint32_t>(current, 0x48)) {
    if (Load<uint8_t>(current, 0x8b) != 0) return;
    sf duration;
    if (t.at<uint32_t>(Tracker::kRefreshMode) == 1) {
      const sf ov = t.at<float>(Tracker::kOverflow);
      if (!(ov >= limit)) return;
      t.at<float>(Tracker::kAmount) = float(ov);
      t.at<uint32_t>(Tracker::kOverflow) = 0;
      const sf a = env.DurationFactor(t);
      duration = a * sf(t.at<float>(Tracker::kDuration));
    } else {
      const sf a = env.DurationFactor(t);
      const sf full = a * sf(t.at<float>(Tracker::kDuration));
      const sf remaining = sf(0.0f) >= sf(Load<float>(current, 0x54)) ? sf(kMinusOne) : sf(Load<float>(current, 0x50));
      const sf share = (amt / limit) * sf(kHalf);
      duration = fmin_sse(fmax_sse(share * full + remaining, sf(t.at<float>(Tracker::kRefreshMinTime))), full);
    }
    env.SetEffectDuration(current, float(duration));
    if (comp) {
      uint8_t* ev = env.PostReWebbed(t);
      const uint8_t* root = env.RootOfActor(Load<const uint8_t*>(comp, 0x10));
      Store<uint32_t>(ev, 0x138, PackHandle(root));
      Mark(ev, 0x200);
    }
    return;
  }
  // a new effect
  const uint8_t* created = env.CreateEffect(t, source);
  t.at<uint32_t>(Tracker::kEffect) = Load<uint32_t>(created, 0x1c);
  t.at<uint32_t>(Tracker::kSource) = source;
  env.ShellReset(t);
  const Shell shell = PickShell(t, env, false);
  env.CreateShell(t, "_webImpact_full", shell.key, shell.name);
  env.ShellFull(t);
  env.ShellDone(t);
}

void UpdateTracker(Tracker& t, float dt, TrackerEnv& env) {
  const sf step = sf(dt) * sf(t.at<float>(Tracker::kTimeScale));
  if (t.at<uint32_t>(Tracker::kEffect) == 0) {
    const sf idle = fmax_sse(step + sf(t.at<float>(Tracker::kIdle)), sf(0.0f));
    const sf delay = t.at<float>(Tracker::kDecayDelay);
    t.at<float>(Tracker::kIdle) = float(idle);
    if (delay >= sf(0.0f) && idle >= delay) {
      const sf decay = step * sf(t.at<float>(Tracker::kDecayRate));
      t.at<float>(Tracker::kAmount) = float(fmax_sse(sf(t.at<float>(Tracker::kAmount)) - decay, sf(0.0f)));
    }
    const float amount = t.at<float>(Tracker::kAmount);
    if (!(0.0f < amount || 0.0f > amount)) env.ClearFlag(t, 8);
    return;
  }
  const uint8_t* comp = env.LookupComponent(&t.at<uint32_t>(Tracker::kEffect));
  if (comp && t.at<uint32_t>(Tracker::kSource) == Load<uint32_t>(comp, 0x48)) return;
  env.EffectEnded(t);
  t.at<uint32_t>(Tracker::kAmount) = 0;
  t.at<uint64_t>(Tracker::kEffect) = 0;
  env.ClearFlag(t, 8);
}

void UpdateBatch(Tracker* const* trackers, uint32_t count, float dt, TrackerEnv& env) {
  for (uint32_t i = 0; i < count; ++i) {
    Tracker& t = *trackers[i];
    const uint8_t flags = t.at<uint8_t>(Tracker::kFlags);
    if ((flags & 2) || !(flags & 1)) continue;
    UpdateTracker(t, dt, env);
  }
}

void StartBlockout(Tracker& t, TrackerEnv& env) {
  const sf jitter = fabs_bits(sf(t.at<float>(Tracker::kBlockoutJitter)));
  t.at<float>(Tracker::kBlockoutStart) = Now(env);
  t.at<float>(Tracker::kBlockoutLength) = float(sf(t.at<float>(0x78)) * sf(t.at<float>(0x74)));
  const uint32_t r = env.Random24();
  const sf scaled = (sf(float(int64_t(r))) * jitter) * sf(kRand);
  t.at<float>(Tracker::kBlockoutLength) = float((scaled - jitter) + sf(t.at<float>(Tracker::kBlockoutLength)));
}

void WebbedEffectEnded(Tracker& t, TrackerEnv& env) {
  t.at<double>(Tracker::kLastWebbed) = env.GameTime();
  t.at<uint64_t>(Tracker::kFront) = 0;
  env.ShellReset(t);
  env.ClearFlag(t, 0x20);
  StartBlockout(t, env);
}

}  // namespace msm2::status
