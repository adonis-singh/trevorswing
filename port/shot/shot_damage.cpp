// ShotActionDamage vf2 0x364a600 / vf1 0x364aa20, the event fill 0x364b440, the status entry 0x3426110 and the action refresh 0x364b750 / 0x364b230 (msm2/shot_damage.h),
// from the disassembly (vf1 and 0x364b230 have several chunks).
#include "msm2/shot_damage.h"

#include <cstring>

namespace msm2::shot {

namespace {
constexpr float kEps = FloatFromBits(0x38d1b717);        // .rdata 0x52f7dd4 (1e-4)
constexpr float kSmall = FloatFromBits(0x3c23d70a);      // .rdata 0x5301270 (0.01): a direction component above it is "a direction"
constexpr float kOne = FloatFromBits(0x3f800000);        // .rdata 0x52f5cb8
constexpr uint32_t kNoJoint = 0xffffffff;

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

void* Find(ActorEnv& env, const uint8_t* actor, uint32_t cls) {
  return Load<uint16_t>(actor, 0x88) > 0 ? env.FindComponentTable(actor + 0x80, cls) : env.FindComponentList(actor + 0x58, cls);
}
uint32_t PackHandle(const uint8_t* actor) { return ((uint32_t(Load<uint16_t>(actor, 8)) & 0x7ff) << 20) | (Load<uint32_t>(actor, 0xc) & 0xfffff); }

// vucomiss a, b; je skip: equal and unordered both skip.
bool Differs(float a, float b) { return a < b || a > b; }

// The robust length idiom of 0x364b230: m = max(max(|z|, |y|), |x|); 0 < m ? sqrt(((s*y)^2 + (s*x)^2) + (s*z)^2) * m : 0 with s = 1/m.
float RobustSpeed(const Vec3& v) {
  const sf z = fabs_bits(sf(v.z)), y = fabs_bits(sf(v.y)), x = fabs_bits(sf(v.x));
  const sf m = fmax_sse(fmax_sse(z, y), x);
  const sf s = sf(kOne) / m;
  const sf sx = s * sf(v.x), sy = s * sf(v.y), sz = s * sf(v.z);
  const sf q = SqrtSS((sy * sy + sx * sx) + sz * sz);
  const sf r = q * m;
  return float(sf(0.0f) < m ? r : sf(0.0f));
}

// 0x364b230(action, shot actor): the identity the action carries from the shot.
void RefreshFromActor(DamageAction& a, const uint8_t* actor, BuildEnv& env) {
  a.f60 = 0;
  if (!actor) {
    a.damager = 0;
    a.impactVelocity = 0.0f;
    return;
  }
  const uint8_t* shot = static_cast<const uint8_t*>(Find(env, actor, kClsShotBase));
  if (!shot) {
    a.damager = PackHandle(actor);
    return;
  }
  a.f5c = Load<uint32_t>(shot, 0x10c);
  float speed = 0.0f;
  uint32_t motionHandle = Load<uint32_t>(shot, 0x50);
  if (const uint8_t* motion = env.LookupComponent(&motionHandle)) speed = RobustSpeed(*env.ComponentVelocity(motion));
  a.impactVelocity = speed;
  uint32_t ownerHandle = Load<uint32_t>(shot, 0x60);
  const uint32_t owner = env.ResolveActor32(&ownerHandle) ? Load<uint32_t>(shot, 0x60) : PackHandle(actor);
  a.damager = owner;
  a.b4c = Load<uint8_t>(shot, 0x134);
  a.f60 = Load<uint32_t>(shot, 0x68);
}
}  // namespace

void AddStatusEntry(DamageEvent& e, int32_t type, float amount, float duration, float actionCount, EventEnv& env) {
  if (!(amount > kEps)) return;
  if (uint32_t(type) + 1 <= 1) {  // -1 and 0 mean "the event's own damage type"
    type = int32_t(e.at<uint32_t>(DamageEvent::kType));
    if (type == -1) return;
  }
  if (type == 0) return;
  const uint32_t index = env.NewStatus(e);
  const auto mark = [](uint8_t* entry, uint64_t bit) {
    Store<uint64_t>(entry, 8, Load<uint64_t>(entry, 8) | bit);
    Store<uint64_t>(entry, 0x18, Load<uint64_t>(entry, 0x18) | bit);
  };
  uint8_t* entry = env.StatusEntry(e, index);
  Store<int32_t>(entry, 0x28, type);
  mark(entry, 1);
  entry = env.StatusEntry(e, index);
  Store<float>(entry, 0x2c, amount);
  mark(entry, 2);
  entry = env.StatusEntry(e, index);
  Store<float>(entry, 0x30, duration);
  mark(entry, 4);
  if (actionCount >= 0.0f) {
    entry = env.StatusEntry(e, index);
    Store<float>(entry, 0x34, actionCount);
    mark(entry, 8);
  }
}

void BuildEvent(const DamageAction& a, DamageEvent& e, float damage, float status, EventEnv& env) {
  e.at<float>(DamageEvent::kAmount) = float(sf(damage) * sf(a.damageScale));
  e.Mark(DamageEvent::kBitAmount);
  e.at<uint32_t>(DamageEvent::kType) = a.type;
  e.Mark(DamageEvent::kBitType);
  e.at<uint32_t>(DamageEvent::kDamager) = a.damager;
  e.Mark(DamageEvent::kBitDamager);
  const sf scaledStatus = sf(status) * sf(a.statusScale);
  if (a.requestId != e.at<uint32_t>(DamageEvent::kRequestId)) {
    e.at<uint32_t>(DamageEvent::kRequestId) = a.requestId;
    e.Mark(DamageEvent::kBitRequestId);
  }
  if (a.f1c != e.at<uint32_t>(DamageEvent::kKnockback)) {
    e.at<uint32_t>(DamageEvent::kKnockback) = a.f1c;
    e.Mark(DamageEvent::kBitKnockback);
  }
  if (Differs(a.f20, e.at<float>(DamageEvent::kKnockbackAmount))) {
    e.at<float>(DamageEvent::kKnockbackAmount) = a.f20;
    e.Mark(DamageEvent::kBitKnockbackAmount);
  }
  if (scaledStatus > sf(0.0f)) {
    const uint32_t type = a.f18 == 0xffffffffu ? a.type : a.f18;
    AddStatusEntry(e, int32_t(type), float(scaledStatus), a.statusDuration, a.statusActionCount, env);
  }
  if (a.flags != e.at<uint32_t>(DamageEvent::kRequestFlags)) {
    e.at<uint32_t>(DamageEvent::kRequestFlags) = a.flags;
    e.Mark(DamageEvent::kBitRequestFlags);
  }
  if (Differs(a.f40, e.at<float>(DamageEvent::kImpulse))) {
    e.at<float>(DamageEvent::kImpulse) = a.f40;
    e.Mark(DamageEvent::kBitImpulse);
  }
  if (Differs(a.impactVelocity, e.at<float>(DamageEvent::kImpactVelocity))) {
    e.at<float>(DamageEvent::kImpactVelocity) = a.impactVelocity;
    e.Mark(DamageEvent::kBitImpactVelocity);
  }
  if (a.ignoreDuration > kEps) {
    e.at<float>(DamageEvent::kIgnoreDuration) = a.ignoreDuration;
    e.Mark(DamageEvent::kBitIgnore);
  }
  if (a.kinetic >= 0.0f) {
    e.at<float>(DamageEvent::kKinetic) = a.kinetic;
    e.Mark(DamageEvent::kBitKinetic);
  }
  e.at<uint16_t>(DamageEvent::kWeapon) = a.weaponId;
  e.Mark(DamageEvent::kBitWeapon);
  e.at<uint8_t>(DamageEvent::kWeaponMacro) = a.macroType;
  e.Mark(DamageEvent::kBitMacro);
  e.at<uint32_t>(DamageEvent::kDamageHash) = a.hash58 != 0 ? a.hash58 : a.hash64;
  e.Mark(DamageEvent::kBitDamageHash);
  e.at<uint32_t>(DamageEvent::kWeaponNameHash) = a.weaponName;
  e.Mark(DamageEvent::kBitWeaponName);
  for (uint32_t i = 0; i < a.templateCount; ++i) {
    const uint8_t* entry = env.TemplateAt(a, i);
    const void* data = env.TemplateData(entry + 0x30);
    env.SetTemplate(e, Load<uint32_t>(entry, 0x28), data, Load<uint32_t>(entry, 0x38));
  }
  if (a.f5c != 0) env.SetTemplate(e, kTemplateRequestRef, &a.f5c, 4);
  if (a.f60 != 0) env.SetTemplate(e, kTemplateAuxRef, &a.f60, 4);
}

bool RefreshAction(DamageAction& a, HitShot* shot, BuildEnv& env) {
  if (!shot) return false;
  a.f5c = shot->f10c;
  uint32_t weaponActor = shot->weaponActor;
  if (const uint8_t* actor = env.ResolveActor32(&weaponActor)) {
    if (const uint8_t* weapon = static_cast<const uint8_t*>(Find(env, actor, kClsWeaponBase))) {
      a.hash64 = Load<uint32_t>(weapon, 0x5b8);
      a.macroType = env.WeaponMacroType(weapon);
      a.weaponId = Load<uint16_t>(weapon, 0x5bc);
    }
  }
  RefreshFromActor(a, shot->actor, env);
  return true;
}

void ShotActionBuild(DamageAction& a, HitShot& shot, const uint8_t* target, const Vec3* position, const Vec3* normal, const Vec3* direction, int32_t joint, float falloff,
                     bool scaled, BuildEnv& env) {
  sf damage = sf(falloff) * sf(a.f10);
  sf status = sf(a.f24);
  if (scaled) status = status * sf(falloff);
  sf third = sf(a.f20);
  RefreshAction(a, &shot, env);
  const uint8_t* damager = env.ResolveActor32(&a.damager);
  if (!damager) return;
  if (!env.DamagerIsPlayer(damager) && !(a.flags & 0x80)) return;
  if (target) {
    uint32_t weaponActor = shot.weaponActor;
    const uint8_t* actor = env.ResolveActor32(&weaponActor);
    void* tuner = actor ? Find(env, actor, kClsDamageTuner) : nullptr;
    if (tuner) {
      const bool before = fmax_sse(status, damage) > sf(kEps);
      damage = env.TunerModify(tuner, target, float(damage), true);
      status = env.TunerModify(tuner, target, float(status), false);
      third = env.TunerModify(tuner, target, float(third), false);
      const bool after = fmax_sse(status, damage) > sf(kEps);
      if (before && !after) return;
    }
    const float savedKnockback = a.f20;
    a.f20 = float(third);
    const uint32_t handle = PackHandle(target);
    DamageEvent* e;
    if (position && normal && direction) {
      e = joint != int32_t(kNoJoint) ? env.QueueWithJoint(handle, direction, position, normal, joint) : env.QueueWithPosition(handle, direction, position, normal);
    } else {
      e = env.QueueBare(handle);
    }
    e->at<uint32_t>(DamageEvent::kSender) = PackHandle(shot.actor);
    e->Mark(DamageEvent::kBitSender);
    BuildEvent(a, *e, float(damage), float(status), env);
    if (void* weakspot = env.FindWeakspot(*e, handle, kHeadHash)) {
      uint32_t jointId = 0;
      if (const uint8_t* object = Load<const uint8_t*>(target, 0)) {
        if (object[0x5f] == 0) {
          if (const uint8_t* skeleton = Load<const uint8_t*>(object, 0x80)) {
            if (const uint8_t* record = env.JointRecord(skeleton, joint)) jointId = Load<uint32_t>(record, 8);
          }
        }
      }
      if (env.WeakspotHit(weakspot, position, jointId)) {
        e->at<float>(DamageEvent::kAmount) = float(sf(a.headshotMod) * sf(e->at<float>(DamageEvent::kAmount)));
        e->Mark(DamageEvent::kBitAmount);
      }
    }
    a.f20 = savedKnockback;
  }
  const sf e8 = sf(a.postDamage);
  const sf postDamage = sf(0.0f) <= e8 ? e8 : damage;
  env.Post(a, shot, target, position, float(postDamage), float(status));
}

void ShotActionApply(DamageAction& a, HitShot& shot, ApplyEnv& env) {
  float distance = 0.0f;
  if (const uint8_t* d = env.FindField(kFieldDistance)) env.ReadField(*d, &distance, 4);
  SelectDamageTier(a, distance);
  if (kEps > a.f10 && kEps > a.f24 && kEps > a.f20 && !(a.templateCount > 0)) return;  // nothing to deal and no template fields (0x364b0b0)

  // The defaults come from the shot's physics object (+0x20 velocity, +0x30 position), the static identity matrix 0xa019980 without one.
  static const float kIdentity[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
  const uint8_t* object = Load<const uint8_t*>(shot.actor, 0);
  const uint8_t* source = object ? object : reinterpret_cast<const uint8_t*>(kIdentity);
  Vec3 direction = {Load<float>(source, 0x20), Load<float>(source, 0x24), Load<float>(source, 0x28)};
  Vec3 position = {Load<float>(source, 0x30), Load<float>(source, 0x34), Load<float>(source, 0x38)};
  Vec3 normal = {float(-sf(direction.x)), float(-sf(direction.y)), float(-sf(direction.z))};
  int32_t joint = -1;
  uint32_t actor32 = 0;
  uint64_t handle = 0;
  uint8_t flag = 0;
  float falloff = kOne;
  if (const uint8_t* d = env.FindField(kFieldFalloff)) env.ReadField(*d, &falloff, 4);
  if (const uint8_t* d = env.FindField(kFieldScaledFlag)) env.ReadField(*d, &flag, 1);
  if (const uint8_t* d = env.FindField(kFieldHitPosition)) env.ReadField(*d, &position, 12);
  if (const uint8_t* d = env.FindField(kFieldHitNormal)) env.ReadField(*d, &normal, 12);
  if (const uint8_t* d = env.FindField(kFieldTarget)) env.ReadField(*d, &handle, 8);
  if (const uint8_t* d = env.FindField(kFieldTargetActor32)) env.ReadField(*d, &actor32, 4);
  if (const uint8_t* d = env.FindField(kFieldJointIndex)) env.ReadField(*d, &joint, 4);
  if (const uint8_t* d = env.FindField(kFieldHitVelocity)) env.ReadField(*d, &direction, 12);

  // The direction is normalised with the robust idiom; with every component below 0.01 it is the shot's velocity over its speed (+0x78), (0, 0, 1) without an object.
  sf x = direction.x, y = direction.y, z = direction.z;
  const sf ax = fabs_bits(x), ay = fabs_bits(y), az = fabs_bits(z);
  if (ax > sf(kSmall) || ay > sf(kSmall) || az > sf(kSmall)) {
    const sf m = fmax_sse(fmax_sse(az, ay), ax);
    if (m > sf(0.0f)) {
      const sf s = sf(kOne) / m;
      const sf ny = s * y, nz = z * s, nx = x * s;
      const sf sum = (ny * ny + nx * nx) + nz * nz;
      const sf inv = sf(kOne) / SqrtSS(sum);
      x = nx * inv, y = ny * inv, z = nz * inv;
    }
  } else if (object) {
    const sf speed = Load<float>(object, 0x78);
    sf inv = 0.0f;
    if (speed > sf(0.0f)) inv = sf(kOne) / speed;
    x = inv * sf(Load<float>(object, 0x20)), y = inv * sf(Load<float>(object, 0x24)), z = inv * sf(Load<float>(object, 0x28));
  } else {
    x = 0.0f, y = 0.0f, z = kOne;
  }
  direction = {float(x), float(y), float(z)};

  const uint8_t* target = env.ResolveEntity(&handle);
  if (!target) target = env.ResolveActor32(&actor32);
  env.Build(a, shot, target, &position, &normal, &direction, joint, falloff, flag != 0);
}

}  // namespace msm2::shot
