// ShotWebShooter::vf48 0x1692700 and the damage tier pick 0x364b010 (msm2/shot_hit.h), from the disassembly (vf48 is in four chunks).
#include <cstring>

#include "msm2/shot_hit.h"

namespace msm2::shot {

namespace {
constexpr float kEps = FloatFromBits(0x38d1b717);       // .rdata 0x52f7dd4
constexpr float kRatio = FloatFromBits(0x3f266666);     // .rdata 0x5326004 (0.65)
constexpr uint32_t kWebShooterWeapon = 0xd3d7fd29;
constexpr uint32_t kHeadshotType = 0x2d;
constexpr float kHeadshotAmount = 100.0f;
constexpr float kKick = -20.0f;  // .rdata 0x52fc0c4: the impulse is the HitNormal times this

template <class T>
T Load(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}

// The class lookup every call site repeats: the table form when the actor's u16 +0x88 is above 0, else the list form.
void* Find(ActorEnv& env, const uint8_t* actor, uint32_t cls) {
  return Load<uint16_t>(actor, 0x88) > 0 ? env.FindComponentTable(actor + 0x80, cls) : env.FindComponentList(actor + 0x58, cls);
}

// The ((u16 +8) & 0x7ff) << 20 | ((u32 +0xc) & 0xfffff) handle of an actor (inline in vf48, 0x29ba730 for the shot's own).
uint32_t PackHandle(const uint8_t* actor) {
  return ((uint32_t(Load<uint16_t>(actor, 8)) & 0x7ff) << 20) | (Load<uint32_t>(actor, 0xc) & 0xfffff);
}

// The three compares in front of both action calls: with the target flagged by kClsInvestigateStimulus the action runs only when a field is above 1e-4 (or unordered).
bool ActionSkipped(bool flagged, const DamageAction& a) { return flagged && kEps >= a.f10 && kEps >= a.f24 && kEps >= a.f20; }

// The shooter's hit register (0x159f8a0): for a web shooter shot that hit an actor which is not a bot, the shot's reversed travel direction (or the message's
// HitNormal) and its position go to the shooter's kClsWebShooterSplashZonePerk component.
void RegisterRangedHit(HitShot& s, const uint8_t* actor, const uint8_t* owner, HitEnv& env) {
  const uint8_t* weapon = env.ShotLookup(&s.weapon);
  if (actor && !(s.flags & 0x20) && weapon && env.WeaponType(weapon) == kWebShooterWeapon) {
    void* hitComp = Find(env, actor, kClsBot);
    void* shooterHits = hitComp ? Find(env, owner, kClsWebShooterSplashZonePerk) : nullptr;
    if (shooterHits) {
      // The hit direction defaults to the shot's reversed travel direction, the message's HitNormal replaces it.
      const uint8_t* body = Load<const uint8_t*>(s.actor, 0);
      sf inv = 0.0f, x, y, z;
      if (body) {
        const sf speed = Load<float>(body, 0x78);
        if (speed > sf(0.0f)) inv = sf(1.0f) / speed;
        y = inv * sf(Load<float>(body, 0x24));
        z = inv * sf(Load<float>(body, 0x28));
        x = inv * sf(Load<float>(body, 0x20));
      } else {
        z = 1.0f;
        y = 0.0f;
        x = inv;
      }
      Vec3 dir = {float(-x), float(-y), float(-z)};
      if (const uint8_t* d = env.FindField(kFieldHitNormal)) env.ReadField(*d, &dir, 12);
      const Vec3 dirCopy = dir;
      const Vec3 pos = *env.ShotPosition(s);
      const uint16_t slot = Load<uint16_t>(weapon, 0x5bc);
      const uint32_t shotHandle = PackHandle(s.actor);
      env.RegisterHit(shooterHits, PackHandle(actor), shotHandle, &pos, &dirCopy, slot);
    }
  }
}

}  // namespace

void SelectDamageTier(DamageAction& a, float distance) {
  const uint32_t n = a.tierCount;
  if (n == 0) return;
  a.f1c = 0;
  a.f20 = 0.0f;
  for (uint32_t i = 0; i < n; ++i) {
    if (!(distance >= a.tiers[i].distance)) break;  // vcomiss; jb: below or unordered ends the scan
    a.f1c = a.tiers[i].a;
    std::memcpy(&a.f20, &a.tiers[i].b, 4);
  }
}

void ShotWebShooterHit(HitShot& s, void* msg, HitEnv& env) {
  float distance = 0.0f;
  if (const uint8_t* d = env.FindField(kFieldDistance)) env.ReadField(*d, &distance, 4);
  SelectDamageTier(*s.action, distance);

  uint64_t handle = 0;
  if (const uint8_t* d = env.FindField(kFieldTarget)) env.ReadField(*d, &handle, 8);
  const uint8_t* actor = env.ResolveEntity(&handle);

  bool flagged = false;
  if (actor) {
    if (void* c = Find(env, actor, kClsInvestigateStimulus)) {
      if (env.ComponentFlag(c, 0)) {
        flagged = true;
        s.action->f40 = 0;
        s.action->f1c = 0;
      }
    }
  }

  if ((s.flags & 2) && actor) {
    // DoHeadshotReacts: a hit on a head joint turns the damage into the WebFace type with amount 100.
    int32_t joint = -1;
    if (const uint8_t* d = env.FindField(kFieldJointIndex)) env.ReadField(*d, &joint, 4);
    bool headshot = false;
    if (joint >= 0) {
      const uint8_t* obj = Load<const uint8_t*>(actor, 0);
      if (obj && obj[0x5f] == 0) {
        if (const uint8_t* skeleton = Load<const uint8_t*>(obj, 0x80)) {
          if (const uint8_t* record = env.JointRecord(skeleton, joint)) {
            if (void* comp = Find(env, actor, kClsTargetData)) {
              const uint8_t index = env.HitZoneIndex(comp, Load<uint32_t>(record, 8));
              const uint8_t* zone = env.HitZone(comp, index, true);
              if (zone && zone[0xae] == 1) {
                s.action->f18 = kHeadshotType;
                s.action->f24 = kHeadshotAmount;
                const uint8_t one = 1;
                env.SetTemplateField(s, kTemplateHeadshot, &one, 1);
                headshot = true;
              }
            }
          }
        }
      }
    }
    if (!headshot) {
      // No headshot: when the shooter holds the web shooter, a target whose web amount is above 0.65 of its limit gets the +0x439 flag, and the shot's AttackDelay becomes its personal cooldown (CooldownComponent).
      uint32_t ownerCopy = s.owner;
      const uint8_t* owner = env.ResolveActor32(&ownerCopy);
      if (owner) {
        void* comp = Find(env, owner, kClsHeroLocal);
        const uint8_t* hand = comp ? Load<const uint8_t*>(static_cast<const uint8_t*>(comp), 0x108) : nullptr;
        if (hand) {
          const uint8_t* state = Load<const uint8_t*>(hand, 0x78);
          if (state && env.ShooterWeaponKind(state) == 4) {
            if (void* ratio = Find(env, actor, kClsWebbedTracker)) {
              const uint8_t* r = static_cast<const uint8_t*>(ratio);
              const sf v = sf(Load<float>(r, 0x54)) / sf(Load<float>(r, 0x58));
              if (v > sf(kRatio)) static_cast<uint8_t*>(ratio)[0x439] = 1;
            }
            if (!(0.0f >= s.attackDelay)) {
              if (void* board = Find(env, actor, kClsCooldown)) {
                const float current = env.BlackboardGet(board, kBlackboardAttackDelay);
                const BlackboardFloat entry{"Attack Delay", kBlackboardAttackDelay, current > s.attackDelay ? current : s.attackDelay};
                env.BlackboardSet(board, &entry);
              }
            }
          }
        }
      }
    }
  }

  if (actor) {
    if (s.flags & 8) {
      // HitPassiveIsQuiet: a passive target is hit with kDamageDataQuietAttack.
      if (void* passive = Find(env, actor, kClsAwareness)) {
        if (env.PassiveQuery(passive) == 0) {
          const uint8_t one = 1;
          env.SetTemplateField(s, kTemplateQuietAttack, &one, 1);
        }
      }
    }
    if (Find(env, actor, kClsVenomBossBot)) s.flags |= 0x20;
  }

  // A skip jumps to the second action's test (0x1692d45), past the hit register too.
  if (!ActionSkipped(flagged, *s.action)) {
    env.Apply(s.action, s, msg);
    if (const uint8_t* owner = env.ResolveActor32(&s.owner)) RegisterRangedHit(s, actor, owner, env);
  }

  if (s.action2 && !ActionSkipped(flagged, *s.action)) env.Apply(s.action2, s, msg);
}

void BasicBulletMessage(HitShot& s, uint32_t hash, void* msg, BulletEnv& env) {
  if (hash == kMsgBounce || hash == kMsgSurface) {
    env.Hit(s, msg);
    env.Landed(s, msg);
    return;
  }
  if (hash == kMsgCollision || hash == kMsgLand) {
    env.Hit(s, msg);
    env.Landed(s, msg);
    uint64_t handle = 0;
    if (const uint8_t* d = env.FindField(kFieldTarget)) env.ReadField(*d, &handle, 8);
    bool onTarget = false;
    if (const uint8_t* actor = env.ResolveEntity(&handle)) onTarget = Find(env, actor, kClsTargetData) != nullptr;
    if (!(s.onlyDestroyOnTarget & 1) || onTarget) env.DestroyShot(s);
    return;
  }
  env.SimpleShotMessage(s, hash, msg);
}

void ShotWebShooterMessage(HitShot& s, uint32_t hash, void* msg, MessageEnv& env) {
  if (hash == kMsgCollision || hash == kMsgLand || hash == kMsgSurface) {
    uint64_t handle = 0;
    bool read = false;
    if (const uint8_t* d = env.FindField(kFieldTarget)) read = env.ReadField(*d, &handle, 8);
    bool targetIsBot = false;  // [rbp+0x7f]
    if (read) {
      const uint8_t* actor = env.ResolveEntity(&handle);
      if (actor && Find(env, actor, kClsBot)) {
        targetIsBot = true;
        if ((s.flags & 0x10) && hash != kMsgSurface) {
          const uint8_t* shooter = env.ResolveActor32(&s.owner);
          env.NotifyShooter(actor, shooter);
        }
      }
      Vec3 velocity{}, normal{}, position{};
      if (const uint8_t* d = env.FindField(kFieldHitVelocity)) env.ReadField(*d, &velocity, 12);
      if (const uint8_t* d = env.FindField(kFieldHitPosition)) env.ReadField(*d, &position, 12);
      if (const uint8_t* d = env.FindField(kFieldHitNormal)) env.ReadField(*d, &normal, 12);
      bool flagged = false;
      if (actor) {
        if (void* c = Find(env, actor, kClsInvestigateStimulus)) flagged = env.ComponentFlag(c, 0);
        if (Find(env, actor, kClsBreakable)) s.flags |= 1;
        if (Find(env, actor, kClsKickable)) {
          // The target is kicked along the reversed HitNormal (20 m/s), unless the target's investigate stimulus is flagged.
          const Vec3 impulse = {float(sf(kKick) * sf(normal.x)), float(sf(kKick) * sf(normal.y)), float(sf(kKick) * sf(normal.z))};
          uint8_t* kick = env.AddComponent(actor, kClsValidKickableAlert);
          std::memcpy(kick + 0x48, &s.owner, 4);
          if (!flagged) {
            const uint8_t* obj = Load<const uint8_t*>(actor, 0);
            env.ApplyImpulse(obj ? Load<uint32_t>(obj, 0x64) : 0, &position, &impulse);
          }
          s.flags |= 1;
        }
      }
    }
    if (!targetIsBot && !(s.flags & 1) && (s.flags & 4)) {
      // AlertEnemies: nothing absorbed the shot, so the bots around it are told where it landed.
      uint8_t* event = env.PostEvent(kEventAlertEnemies, PackHandle(s.actor));
      if (const uint8_t* actor = env.ResolveEntity(&handle)) {
        const uint32_t packed = PackHandle(actor);
        std::memcpy(event + 0x138, &packed, 4);
        const uint64_t bit = 0x200;
        uint64_t a, b;
        std::memcpy(&a, event + 8, 8), std::memcpy(&b, event + 0x18, 8);
        a |= bit, b |= bit;
        std::memcpy(event + 8, &a, 8), std::memcpy(event + 0x18, &b, 8);
      }
    }
  }
  env.BasicBulletMessage(s, hash, msg);
  if ((s.flags & 1) && !((Load<uint32_t>(s.actor, 0x10) >> 10) & 1)) env.DestroyShot(s);
}

}  // namespace msm2::shot
