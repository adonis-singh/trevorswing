// HeroTransitionManager TransitionHitReact 0x1115bc0 (msm2/state_hit_react.h).
#include <cstring>
#include <stdexcept>

#include "msm2/state_air.h"
#include "msm2/state_ground_jump.h"
#include "msm2/state_hit_react.h"

namespace msm2::state {

namespace {

sf F(uint32_t bits) { return __builtin_bit_cast(float, bits); }
template <class T> T Rd(const uint8_t* p, uint32_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Wr(uint8_t* p, uint32_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
// vucomiss / jne: an unordered component counts as zero.
bool Zero(float x) { return !(x < 0.0f || x > 0.0f); }
bool Zero(const Vec3& v) { return Zero(v.x) && Zero(v.y) && Zero(v.z); }
Vec3 Neg(const Vec3& v) { return {-v.x, -v.y, -v.z}; }

constexpr uint32_t kReactKnockback = 0x30812e58, kReactKnockdown = 0x41b07f54, kReactFlyback = 0x3032e00f,
                   kReactAttackBlocked = 0x0c29eda0, kReactRecover = 0x77cee457, kKnockbackInair = 0xdf414ef2,
                   kKnockbackInairGround = 0x191b2679, kAirKnockbackTraversal = 0x0fb34428, kAirborne = 0xcac2cb78,
                   kPopup = 0x8ab204d5, kPopupRecover = 0x3db9b0e3;
constexpr uint32_t kDirectionNorth = 0x3444af63, kDirectionSouth = 0xa97bead5, kDirectionEast = 0xeef2044b,
                   kDirectionWest = 0x13eb3383;
constexpr uint32_t kClassSyncedHitReact = 0xb231f60, kClassPileOnBase = 0xb24d390,
                   kClassWallCrawlSplineIdle = 0xb25b880, kClassWallCrawlSplineMove = 0xb25bab0;

// The direction off the hero's up through his position, 0x38a3d0 Normalize'd.
Vec3 FlatToward(const Vec3& from, const Vec3& to, const Vec3& up) {
  const sf dx = sf(to.x) - from.x, dy = sf(to.y) - from.y, dz = sf(to.z) - from.z;
  const sf d = (dy * up.y + dx * up.x) + dz * up.z;
  return Norm({float(dx - d * up.x), float(dy - d * up.y), float(dz - d * up.z)});
}

}  // namespace

Vec3 HitDirectionTag(const Vec3& d, const Vec3& f, uint32_t* tag) {
  const sf dot = (sf(d.y) * f.y + sf(f.x) * d.x) + sf(f.z) * d.z;
  if (dot >= F(0x3f34fdf4)) {  // 0.707
    *tag = kDirectionSouth;
    return d;
  }
  if (dot > F(0xbf34fdf4)) {
    if (sf(d.z) * f.x - sf(f.z) * d.x > 0.0f) {
      *tag = kDirectionWest;
      return {d.z, 0.0f, -d.x};  // 0x3128d80
    }
    *tag = kDirectionEast;
    return {-d.z, 0.0f, -(-d.x)};
  }
  *tag = kDirectionNorth;
  return Neg(d);
}

HitReactRequest HitReactRequestBase(uint32_t typeId) {
  HitReactRequest r;
  std::memset(&r, 0, sizeof r);
  TransitionDataInitBase(reinterpret_cast<uint8_t*>(&r));
  r.typeId = typeId;
  r.size = 0x4f;
  Wr<uint32_t>(r.dirTag, 0, kDirectionNorth);
  r.f4b = 0xff;
  r.elevation = -1;
  return r;
}

void AirHitReactRequestBase(AirHitReactBytes& b, uint32_t typeId) {
  std::memset(b, 0, sizeof b);
  const FallData d = JumpDataBase(typeId);
  std::memcpy(b, &d, 0x9c);
  b[4] = kAhrSize;
}

bool TransitionHitReact(TransitionManager& tm, const HitReactWorld& w, HitReactEnv& env) {
  const uint32_t f7d0 = tm.f7d0;
  const HeroHealthView& h = *w.health;
  const HitReactMover& m = *w.mover;
  const bool assist = (TmGet<uint32_t>(tm, 0x7c0) >> 1) & 1;  // sil
  const bool synced = false;  // r15b: set only in HeroStateSyncedHitReact (thrown below)
  if (f7d0 & 0x800800) return false;
  if (env.HealthDead()) return false;
  if (h.f100 & 2) return false;
  const bool f8 = (f7d0 >> 8) & 1, f19 = (f7d0 >> 19) & 1, f20 = (f7d0 >> 20) & 1;
  const bool below = 0.0f > m.groundGap;  // seta: unordered is false
  bool air = !(f7d0 & 0x4000) && ((f7d0 & 0x10001020) || f19 || f20 || below);
  const float probeY = env.NormalVelocity().y;
  if (air && !f19 && !f20) {
    if (probeY > 0.0f) {
      if (!(0.0f < m.f6e0) && !(m.f6e0 != m.f6e0)) air = false;  // jb: 0 < x or unordered keeps it
    } else if (F(0x3f000000) >= m.f6e0) {
      air = false;
    }
  }
  const uint32_t cls = env.StateClass();
  if (cls) {
    if (cls == kClassSyncedHitReact)
      throw std::logic_error("0x1115bc0: hit while in HeroStateSyncedHitReact (not hosted)");
    (void)env.StateIsA(cls, kClassPileOnBase);  // [rbp+0x480], overwritten before any read
  }
  if (env.SyncedAttacker()) throw std::logic_error("0x1115bc0: a synced attacker holds the hero (0x16ed3a0)");
  const bool skip = assist || synced;  // r13b at 0x1115f51
  // 0x1115f63
  Vec3 dir{0.0f, 0.0f, 0.0f};
  const Vec3 up = tm.up, fwd = tm.facing, pos = tm.pos;
  if (env.TimeSinceHit() >= F(0x3dcccccd)) return false;  // jae: an unordered time goes on
  const uint8_t* pkt = h.applied;
  const uint32_t ignored = Rd<uint32_t>(pkt, kPktResponseFlags) & 0xf0;
  const uint32_t req = Rd<uint32_t>(pkt, kPktRequestFlags);
  const bool noKnockback = (req >> 2) & 1, force = (req >> 17) & 1;
  if (env.Invulnerable(pkt)) return false;
  const void* attacker = env.Entity(Rd<uint32_t>(pkt, kPktDamager));
  int32_t level = 0;
  int32_t type = 0;
  if (!ignored && !noKnockback) {
    const int32_t cat = Rd<int32_t>(pkt, kPktCategory);
    if (((req >> 21) & 1) && attacker)
      throw std::logic_error("0x1115bc0: RequestFlags Bit21 with an attacker (the attacker's push basis)");
    if (uint32_t(cat) <= 0x24 && ((0x1000000086ull >> cat) & 1) && attacker) dir = FlatToward(env.EntityPos(attacker), pos, up);
    if (Zero(dir)) dir = Rd<Vec3>(pkt, kPktHitDirection);
    if (Zero(dir)) dir = Neg(fwd);
    if (f20) {
      Vec3 n = env.TrackerUp();
      if (!((sf(n.y) * dir.y + sf(n.x) * dir.x) + sf(n.z) * dir.z >= 0.0f)) n = Neg(n);  // jae: unordered negates
      Vec3 axis;
      float ang;
      QuatToAxisAngle(QuatFromTo(n, dir), &axis, &ang);
      ang = float(fmin_sse(fmax_sse(sf(ang), F(0xbf490fdb)), F(0x3f490fdb)));
      dir = RotateAxisAngle(n, axis, ang);
    }
    level = Rd<int32_t>(pkt, kPktKnockback);
    type = Rd<int32_t>(pkt, kPktType);
    if (!skip) {
      uint8_t buf[0x98];
      if (env.CustomData(0x9f584287, buf, 0x1c)) throw std::logic_error("0x1115bc0: custom data 0x9f584287 (TM vf+0x380)");
      if (env.CustomData(0x395ee630, buf, 0x98)) throw std::logic_error("0x1115bc0: custom data 0x395ee630 (TM vf+0x378)");
      if (env.CustomData(0x1821a092, buf, 0x62))
        throw std::logic_error("0x1115bc0: custom data 0x1821a092 (HeroStateCombatChoreoSyncedAnim)");
      if (env.CustomData(0xd20ef76d, buf, 0x6c))
        throw std::logic_error("0x1115bc0: custom data 0xd20ef76d (HeroStateFlungRelativeToActor)");
      if (env.CustomData(0xe9ea820d, buf, 4)) throw std::logic_error("0x1115bc0: custom data 0xe9ea820d (pull react)");
      if (env.CustomStuckToAttacker()) throw std::logic_error("0x1115bc0: CustomDamageHeroStuckToAttacker");
    }
  }
  // 0x1116947
  const auto staggered = [&] { return h.staggerThreshold > 0.0f && !(h.staggerThreshold > h.stagger); };
  if (staggered() && level < 2) level = 2;
  if ((f20 || f19) && uint32_t(level - 3) <= 1) level = 5;
  if ((tm.f801 & 0x10) && level != 6) level = level < 4 ? level : 4;
  const int32_t a14 = TmGet<int32_t>(tm, 0xa14);
  const int32_t lv = level > a14 ? level : a14;  // esi
  if (lv <= int32_t(TmGet<int8_t>(tm, 0xa10))) {
    const double until = TmGet<double>(tm, type == 1 ? 0xa08 : 0xa00);
    if (until > w.now && !force) return false;
  }
  if (skip || lv == 0) return false;
  pkt = h.applied;  // r12 = 0x3470e20(h, 1)
  if (air && lv < 3) return false;
  if (staggered()) env.ClearStagger();
  const double now = w.now;
  const HeroReactConfig& cfg = *w.config;
  bool toAir = air;  // bl
  if ((lv == 6 && !(tm.f801 & 0x10)) || uint32_t(lv - 8) <= 2) toAir = true;
  const auto cooldown = [&](bool coop, float melee, float other) {
    TmSet<double>(tm, 0xa08, double(coop ? 0.0f : melee) + now);
    TmSet<double>(tm, 0xa00, double(coop ? 0.0f : other) + now);
    TmSet<int8_t>(tm, 0xa10, int8_t(lv));
  };

  if (f7d0 & 0x14000) {  // on a wall
    const bool splineIdle = env.StateClass() && env.StateIsA(env.StateClass(), kClassWallCrawlSplineIdle);
    const bool splineMove = env.StateClass() && env.StateIsA(env.StateClass(), kClassWallCrawlSplineMove);
    if (splineIdle || splineMove) throw std::logic_error("0x1115bc0: hit on a crawl spline (HeroStateWallCrawlSplineHitReact)");
    if (env.EnvironmentVentVolume()) throw std::logic_error("0x1115bc0: hit in a crawl vent (HeroStateWallCrawlVentHitReact)");
    if (lv <= 1) return false;
    const float upY = TmGet<float>(tm, 0x6f4);
    if (w.wallCrawlVolumeGate) {
      if (upY >= F(0x3f333333)) return false;
      if (upY >= F(0xbdcccccd)) {
        if (!env.RequestWallCrawlHitReact(int8_t(lv))) return false;
        env.Reacted();
        return true;
      }
    }
    if (tm.f7ff & 0x20) return false;
    if (!env.WallRelease()) return false;
    env.Reacted();
    return true;
  }

  if (env.AutoDodge(attacker, dir, lv)) {
    env.Reacted();
    return true;
  }

  if (!toAir) {
    HitReactRequest r = HitReactRequestBase(w.hitReactTypeId);
    bool heavy = false;  // [rbp+0x480]
    r.level = int8_t(lv);
    if (env.MacroActive()) r.flags |= 1;
    r.elevation = env.ElevationIndex();
    uint32_t tag;
    Vec3 motion = HitDirectionTag(dir, fwd, &tag);
    uint32_t anim = 0;
    switch (lv) {
      case 2: case 3: case 4: motion = {0.0f, 0.0f, 0.0f}; anim = kReactKnockback; break;
      case 5: case 7: motion = {0.0f, 0.0f, 0.0f}; anim = kReactKnockdown; heavy = true; break;
      case 6: motion = {0.0f, 0.0f, 0.0f}; anim = kReactFlyback; heavy = true; break;
      default: break;
    }
    if (Rd<int32_t>(pkt, kPktType) == 0x18) anim = kReactAttackBlocked;
    uint32_t custom = 0;
    if (env.CustomData(0x9af9d386, &custom, 4)) anim = custom;
    Vec3 cm;
    if (env.CustomData(0xae3c4f31, &cm, 12)) motion = cm;
    CustomOverrideHeroReact ov{};
    if (env.CustomOverride(&ov) && ov.groundReactAnimHash) anim = ov.groundReactAnimHash;
    if (f8) anim = kReactKnockback;
    else if (!anim) return false;
    Wr<uint32_t>(r.anim, 0, anim);
    std::memcpy(r.dir, &dir, 12);
    std::memcpy(r.motion, &motion, 12);
    Wr<uint32_t>(r.dirTag, 0, tag);
    const bool enviro = attacker && env.EntityEnviroInteract(attacker);
    const uint64_t handle = attacker ? env.Handle(attacker) : 0;
    std::memcpy(r.attacker, &handle, 8);
    if (enviro) r.flags |= 2;
    if (f19) r.flags |= 4;
    if (heavy) r.flags |= 8;
    if (!env.RequestHitReact(r)) return false;
    const bool coop = env.Coop();
    if (lv == 2) {
      TmSet<double>(tm, 0xa08, double(coop ? 0.0f : cfg.knockback.reReactCooldownMelee) + now);
      TmSet<double>(tm, 0xa00, (coop ? 0.0 : 1.0) + now);
      TmSet<int8_t>(tm, 0xa10, int8_t(lv));
    } else if (uint32_t(lv - 3) <= 1) {
      cooldown(coop, cfg.knockback.reReactCooldownMelee, cfg.knockback.reReactCooldown);
    } else if (((lv - 5) & ~2) == 0 || lv == 6) {
      cooldown(coop, cfg.knockdown.reReactCooldownMelee, cfg.knockdown.reReactCooldown);
    }
    env.Reacted();
    return true;
  }

  // In the air: HeroStateAirHitReact, a jump of type 0xe.
  AirHitReactBytes b;
  AirHitReactRequestBase(b, w.airHitReactTypeId);
  uint32_t tag = kDirectionNorth;
  const Vec3 flat = NormOr({dir.x, float(sf(dir.y) - dir.y), dir.z}, fwd);  // 0x4c1790
  Vec3 facing = flat;
  sf addX = 0.0f, addY = 0.0f, addZ = 0.0f;  // xmm9, xmm10, xmm7
  const bool traversal = !w.cache1c0 && ((tm.f802 >> 2) & 1);
  uint16_t flags = 0;
  if (traversal) {  // [rbp+0x480] (the train car basis) is clear: Bit21 throws above
    addY = fmin_sse(TmGet<float>(tm, 0x7b8), 0.0f);
    flags |= 0x40;
    addZ = TmGet<float>(tm, 0x7bc);
    addX = TmGet<float>(tm, 0x7b4);
  }
  const HeroAirReactData* data = nullptr;
  uint32_t anim = 0, recover = 0;
  switch (lv) {
    case 3: case 4:
      facing = HitDirectionTag(flat, fwd, &tag);
      data = traversal ? &cfg.airKnockbackTraversal : &cfg.airKnockback;
      anim = traversal ? kAirKnockbackTraversal : kKnockbackInair;
      recover = kKnockbackInairGround;
      flags |= 0x10;
      if (!(probeY >= 0.0f)) {
        const sf k = traversal ? fmin_sse(fmax_sse((fabs_bits(sf(probeY)) - 10.0f) * F(0x3d888889), 0.0f), 1.0f) : sf(1.0f);
        addY = sf(probeY) * k;
      }
      break;
    case 5: case 7:
      facing = HitDirectionTag(flat, fwd, &tag);
      data = &cfg.airKnockdown, anim = kReactKnockdown, recover = kReactRecover, flags |= 6;
      break;
    case 6:
      facing = HitDirectionTag(flat, fwd, &tag);
      data = &cfg.flyback, anim = kReactKnockdown, recover = kReactRecover, flags |= 6;
      break;
    case 8:
      facing = HitDirectionTag(flat, fwd, &tag);
      data = &cfg.airborne, anim = kAirborne, recover = kPopupRecover, flags |= 0x14;
      break;
    case 9:
      facing = HitDirectionTag(flat, fwd, &tag);
      data = &cfg.popUp, anim = kPopup, recover = kPopupRecover;
      break;
    case 10:
      facing = HitDirectionTag(flat, fwd, &tag);
      data = &cfg.superFlyback, anim = kReactKnockdown, recover = kReactRecover, flags |= 6;
      break;
    default: break;
  }
  uint32_t custom = 0;
  if (env.CustomData(0x9af9d386, &custom, 4)) anim = custom;
  CustomDamagedAirHang hang{};
  if (env.CustomAirHang(&hang)) throw std::logic_error("0x1115bc0: CustomDamageHeroDamagedAirHang");
  CustomOverrideHeroReact ov{};
  if (env.CustomOverride(&ov)) {
    if (ov.airReactInAirAnimHash) anim = ov.airReactInAirAnimHash;
    if (ov.airReactLandAnimHash) recover = ov.airReactLandAnimHash;
  }
  if (f8) {
    anim = kKnockbackInair, recover = kKnockbackInairGround;
    flags |= 0x10;
  } else if (!anim) {
    return false;
  }
  if (!data) return false;
  Wr<uint32_t>(b, 0x2c, anim);
  Wr<uint32_t>(b, kAhrRecover, recover);
  b[kAhrLevel] = uint8_t(lv);
  Wr<Vec3>(b, kAhrFacing, facing);
  Wr<uint16_t>(b, kAhrDir, UnitVectorPack(dir));
  Wr<uint32_t>(b, kAhrDirTag, tag);
  flags |= 8;
  const float gravity = fabs_bits(data->gravityUp), jumpGravity = fabs_bits(data->gravityDown);
  const sf speed = data->speedHorizontal;
  const sf q = (sf(flat.x) * flat.x + sf(flat.y) * flat.y) + sf(flat.z) * flat.z;
  const sf s = speed / sqrt_ss(q);
  const bool tiny = q < F(0x26901d7d);
  const Vec3 v = {float((tiny ? speed : s * flat.x) + addX), float(addY + data->speedUp),
                  float((tiny ? sf(0.0f) : s * flat.z) + addZ)};
  const sf mx = fmax_sse(fabs_bits(sf(v.x)), fabs_bits(sf(v.z)));
  const sf inv = sf(1.0f) / mx;
  const sf zx = sf(v.z) * inv, xx = sf(v.x) * inv;
  const sf hs = sf(0.0f) < mx ? sqrt_ss(xx * xx + zx * zx) * mx : sf(0.0f);
  {
    FallData& d = *reinterpret_cast<FallData*>(b);
    // JumpData_SetDirection 0x12ded50(&v, mover +0x60c).
    const Vec3 n = m.up;
    const sf dot = (sf(v.x) * n.x + sf(v.y) * n.y) + sf(v.z) * n.z;
    const Vec3 p = {float(sf(v.x) - dot * n.x), float(sf(v.y) - dot * n.y), float(sf(v.z) - dot * n.z)};
    const sf e = F(0x3c23d70a);
    d.dir = fabs_bits(sf(p.x)) > e || fabs_bits(sf(p.y)) > e || fabs_bits(sf(p.z)) > e ? Norm(p) : p;
    d.f74 = 1.0f;
    d.f90 = 0;
    d.hspeed = float(hs);
    d.vy = v.y;
    d.flags |= 2;  // JumpData_SetFlag2(d, 0)
    d.gravity = gravity;
    d.jumpGravity = jumpGravity;
    SetJumpType(d, 0xe);
  }
  if (env.CustomThrowTarget()) throw std::logic_error("0x1115bc0: ThrowTargetHeroDataDef");
  if (env.CustomKnockdownTarget()) throw std::logic_error("0x1115bc0: KnockdownTargetHeroDataDef");
  Wr<uint32_t>(b, kAhrBc, env.WebF1f0());
  float c6 = 0.0f;
  if (env.CustomData(0xcf9b0169, &c6, 4)) {
    Wr<float>(b, kAhrC6, c6);
    Wr<uint64_t>(b, kAhrHandle, env.Handle(attacker));
  }
  Wr<uint16_t>(b, kAhrFlags, uint16_t(Rd<uint16_t>(b, kAhrFlags) | flags));
  if (!env.RequestAirHitReact(b)) return false;
  cooldown(env.Coop(), data->reReactCooldownMelee, data->reReactCooldown);
  env.Reacted();
  return true;
}

}  // namespace msm2::state
