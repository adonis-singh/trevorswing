// BehaviorBotReactGraph's generic hit reacts: what a bot that is kept out of a synced reaction and does not die plays (docs/re/enemy-react.md "Round
// twenty-two"). 0x4b1060 (the bot is near the ground), 0x4b5c70 (on the ground: BotStateHitReactGame), 0x4b55e0 (in the air: BotStateKnockUp), with the two
// states' params constructors 0x843850 (on 0x32ff1d0) and 0x847d70. Read from the disassembly; tests/bot/genericreact_oracle.cpp runs the exe's beside them.
#include <cmath>
#include <cstring>

#include "msm2/bot_react.h"
#include "msm2/math.h"

namespace msm2::bot {
namespace {
template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
float Bits(uint32_t b) {
  float f;
  std::memcpy(&f, &b, 4);
  return f;
}
uint32_t BitsOf(float f) {
  uint32_t b;
  std::memcpy(&b, &f, 4);
  return b;
}
float Abs(float a) { return Bits(BitsOf(a) & 0x7fffffffu); }
float Mx(float a, float b) { return a > b ? a : b; }  // vmaxss a, b
float Mn(float a, float b) { return a < b ? a : b; }  // vminss a, b
bool Zero(float v) { return !(v < 0.0f || v > 0.0f); }  // vucomiss / jne: an unordered value counts as zero

// The TransitionData base 0x3674cd0.
void BaseInit(uint8_t* p) {
  Put<uint32_t>(p, 0, 0);
  Put<uint64_t>(p, 0x11, 0);
  Put<uint32_t>(p, 0x19, 0);
  Put<uint16_t>(p, 0x21, 0);
  Put<uint64_t>(p, 5, 0);
  Put<uint32_t>(p, 0xd, 0);
}

// The WAMTarget's "down" bit in either of its state words (+0x108, +0x10c bit 2).
bool Down(const uint8_t* target) { return (((Get<uint32_t>(target, 0x10c) >> 2) | (Get<uint32_t>(target, 0x108) >> 2)) & 1) != 0; }

// x, z over the larger of |x|, |z|, then over their length; left as they are when neither is above 0 (the inline form at 0x4b5859 and 0x4b5949).
void Unit2(float& x, float& z) {
  const float m = Mx(Abs(x), Mx(Abs(z), 0.0f));
  if (!(m > 0.0f)) return;
  const float inv = 1.0f / m;
  z = z * inv;
  x = x * inv;
  const float k = 1.0f / std::sqrt(x * x + z * z);
  z = k * z;
  x = k * x;
}

// After the state change, the same in both: the behavior's phase, the slot's bookkeeping, a held object let go (behavior +0x498 bit 5, +0x7c), 0x4b1350.
void After(uint8_t* behavior, const uint8_t* slot, uint32_t hit, uint32_t phase, GenericReactEnv& env) {
  env.Started(slot, hit, phase);
  if (behavior[0x498] & 0x20) {
    behavior[0x498] &= 0xdf;
    if (env.ReleaseHeld()) Put<uint32_t>(behavior, 0x7c, 0);
  }
  env.Settled();
}
}  // namespace

void HitReactParamsInit(uint8_t* p) {
  BaseInit(p);
  // 0x32ff1d0 (BotStateHitReact's)
  p[0x40] = uint8_t((p[0x40] & 0xfd) | 1);
  Put<uint64_t>(p, 0x24, 0);
  Put<uint64_t>(p, 0x2c, 0x3f800000);
  for (size_t off : {0x34, 0x38, 0x3c}) Put<uint32_t>(p, off, 0xfe3ea8d6);  // kAny
  Put<uint64_t>(p, 0x50, 0);
  Put<uint32_t>(p, 0x44, 0);
  Put<uint64_t>(p, 0x48, kClassReactKnockback);
  Put<uint32_t>(p, 0x6c, 0);
  for (size_t off : {0x70, 0x74, 0x78, 0x58}) Put<uint32_t>(p, off, 0xbf800000);
  Put<uint64_t>(p, 0x5c, 0x3f800000);
  Put<uint32_t>(p, 0x68, 0x3d4ccccd);
  Put<uint32_t>(p, 0x64, 0xc);
  // 0x843850
  Put<uint64_t>(p, 0x7c, 0);
  Put<uint32_t>(p, 0, wam::Crc32Name("BotStateHitReactGame"));
  p[4] = 0x94;
  Put<uint64_t>(p, 0x84, 0);
  Put<uint32_t>(p, 0x8c, 0);
  p[0x90] = 0;
}

void KnockUpParamsInit(uint8_t* p) {
  BaseInit(p);
  Put<uint64_t>(p, 0x24, 0);
  Put<uint32_t>(p, 0, wam::Crc32Name("BotStateKnockUp"));
  p[0x89] = uint8_t((p[0x89] & 0xa0) | 0x20);
  p[4] = 0x8c;
  Put<uint64_t>(p, 0x40, 0);
  Put<uint64_t>(p, 0x48, 0);
  Put<uint64_t>(p, 0x34, 0);
  Put<uint32_t>(p, 0x3c, 0);
  Put<uint32_t>(p, kKpPeak, 0x40800000);
  Put<uint32_t>(p, kKpTimeToPeak, 0x3f800000);
  Put<uint32_t>(p, kKpDescend, 0x3e800000);
  Put<uint32_t>(p, kKpTimeToDescend, 0x3e4ccccd);
  Put<uint32_t>(p, kKpTravel, 0xbf800000);
  Put<uint64_t>(p, 0x6c, 0);
  p[kKpFlags] = 8;
  Put<uint32_t>(p, 0x74, 0xc0c00000);
  Put<uint32_t>(p, 0x78, 0xc0c00000);
  Put<uint32_t>(p, 0x7c, 0);
  Put<uint32_t>(p, 0x80, 0xbf800000);
  Put<uint32_t>(p, 0x84, 0x3f800000);
  Put<uint64_t>(p, 0x2c, 0);
  Put<uint64_t>(p, 0x50, 0);
}

bool GenericReactNearGround(float limit, bool withVelocity, GenericReactEnv& env) {
  if (!(limit >= 0.0f)) limit = Down(env.Target()) ? 2.0f : 0.5f;  // the target is read unchecked, as the exe
  if (const uint8_t* target = env.Target()) {
    bool answer;
    if (env.TargetNearGround(target, limit, &answer)) return answer;
  }
  float vy = 0.0f, distance = 0.0f;
  if (const uint8_t* mover = env.Mover()) {
    distance = Get<float>(mover, 0x6e0);
    if (!(distance >= 0.0f)) return false;
    float v[3];
    env.MoverVelocity(v);
    vy = v[1];
  }
  float fall = 0.0f;
  if (withVelocity) fall = Mn(vy * env.ActorRate() * float(env.FrameTime()), 0.0f);
  return !(fall + distance > limit);
}

bool GenericHitReact(uint8_t* behavior, const uint8_t* slot, uint32_t hit, GenericReactEnv& env) {
  uint8_t p[kHitReactParamsSize];
  env.HitReactInit(p);
  // 0x33002b0: the params from the packet.
  env.PacketDirection(p + kHpDir, slot);
  Put<uint32_t>(p, kHpLevel, Get<uint32_t>(slot, 0x150));
  Put<uint32_t>(p, kHpType, Get<uint32_t>(slot, 0x13c));
  Put<uint32_t>(p, kHpCustomClass, 0);
  env.Custom(slot, 0x9af9d386, p + kHpCustomClass);
  Put<uint32_t>(p, kHpPause, 0);
  env.Custom(slot, 0xa0fb18ac, p + kHpPause);
  if (!(0.0f >= Get<float>(p, kHpPause))) Put<uint32_t>(p, kHpShake, 0);
  const uint32_t hitType = Get<uint32_t>(slot, 0x140);
  if (hitType == 1 || hitType == 4) Put<uint32_t>(p, kHpFlags, Get<uint32_t>(p, kHpFlags) & ~8u);

  p[kHpDirFlags] &= 0xfe;
  const int32_t level = Get<int32_t>(slot, 0x2a4);
  Put<uint32_t>(p, kHpClass, level == 5 ? kClassReactKnockdown : kClassReactKnockback);
  Put<int32_t>(p, kHpLevel, level);
  const uint8_t* move = env.Move(Get<uint32_t>(slot, 0x29c));
  bool own = false;
  if ((move && env.MoveSynced(move)) || Get<uint32_t>(slot, 0x13c) == 1) {
    // From the damager to the bot on the ground plane (the damager is read unchecked, as the exe).
    const uint8_t* damager = env.Damager(Get<uint32_t>(slot, 0x298));
    float b[3], d[3];
    env.BotPosition(b);
    env.Position(damager, d);
    const Vec3 n = Norm(Vec3{b[0] - d[0], 0.0f, b[2] - d[2]});
    Put<float>(p, kHpDir, n.x), Put<float>(p, kHpDir + 4, n.y), Put<float>(p, kHpDir + 8, n.z);
    // The move's own react class, for a light hit on a bot that is not down.
    if (move && !Get<const uint8_t*>(move, 0x90)[0x1f2] && level <= 3 && !Down(env.Target())) {
      const uint32_t cls = Get<uint32_t>(Get<const uint8_t*>(move, 0x98), 0x24);
      if (cls && env.HasClass(cls)) {
        Put<uint32_t>(p, kHpClass, cls);
        own = true;
      }
    }
  }
  env.Custom(slot, 0xa0fb18ac, p + kHpPause);
  uint32_t flags = Get<uint32_t>(p, kHpFlags);
  if (own || level <= 4) flags |= 8;
  if (Get<uint32_t>(slot, 0x140) == 1) {
    flags |= 1;
    p[kHpDirFlags] |= 1;
    if (level <= 2) Put<uint32_t>(p, kHpShake, 0x3f800000);
  } else if (level == 0) {
    flags |= 0x100;
    Put<uint32_t>(p, kHpShake, 0x3f800000);
  } else if (level <= 2) {
    Put<uint32_t>(p, kHpShake, 0x3f800000);
  } else {
    flags |= 0x100;
  }
  Put<uint32_t>(p, kHpFlags, flags);
  if (Get<uint32_t>(slot, 0x2a0) == 0x78) {
    // 0x843f40: a parried hit's CustomDamageHeroParry.
    bool flag = false;
    if (env.Parry(slot, &flag) && !(0.0f >= Get<float>(p, kHpPause)) && flag) {
      Put<uint32_t>(p, kHpFlags84, Get<uint32_t>(p, kHpFlags84) | 1);
      Put<uint32_t>(p, kHpShake, 0x3dcccccd);
    }
  }
  Put<uint64_t>(p, kHpDamager, env.Handle(Get<uint32_t>(slot, 0x298)));
  env.SetState(false, p);
  After(behavior, slot, hit, 0, env);
  if (level == 4 || level == 5 || level == 7) env.WallReaction(slot, GenericReactEnv::kWallHeavy);
  else if (level >= 3) env.WallReaction(slot, GenericReactEnv::kWallLight);
  return true;
}

bool GenericAirReact(uint8_t* behavior, const uint8_t* slot, uint32_t hit, GenericReactEnv& env) {
  const uint32_t damagerHandle = Get<uint32_t>(slot, 0x298);
  uint8_t p[kKnockUpParamsSize];
  env.KnockUpInit(p);
  Put<uint64_t>(p, kKpDamager, env.Handle(damagerHandle));
  if (!env.HasClass(kClassAirHit)) return false;
  Put<uint32_t>(p, kKpClass, kClassAirHit);
  const uint8_t* move = env.Move(Get<uint32_t>(slot, 0x29c));
  uint8_t flags = p[kKpFlags];
  if (move && ((move[0xd0] >> 2) & 1)) flags |= 0x40;
  Put<uint32_t>(p, kKpPeak, 0x3ecccccd);
  Put<uint32_t>(p, kKpTimeToPeak, 0x3e4ccccd);
  Put<uint32_t>(p, kKpDescend, 0x3ecccccd);
  Put<uint32_t>(p, kKpTimeToDescend, 0x3ee66666);
  Put<uint32_t>(p, kKpTravel, 0x3f000000);
  p[kKpFlags] = flags | 0xc;
  Put<float>(p, kKpDrag, 0.0f);
  Put<uint32_t>(p, kKpDamage, Get<uint32_t>(slot, 0x1cc));
  // One draw between 0.85 and 1.15 scales the rise's height and time.
  const float r = float(env.Xorshift() >> 8) * Bits(0x3299999b) + Bits(0x3f59999a);
  Put<float>(p, kKpTimeToPeak, r * Get<float>(p, kKpTimeToPeak));
  Put<float>(p, kKpPeak, r * Get<float>(p, kKpPeak));
  const uint8_t* damager = env.Damager(damagerHandle);
  float dir[3] = {Get<float>(slot, 0x208), Get<float>(slot, 0x20c), Get<float>(slot, 0x210)};  // 0x2ffe480 of the slot's +0x1e8
  const uint8_t* mover = env.Mover();  // read unchecked, as the exe
  float velocity[3];
  env.MoverVelocity(velocity);
  const bool grounded = !(Bits(0x3dcccccd) >= Get<float>(mover, 0x6dc));  // the mover's clock: more than 0.1 s on the ground (it is below 0 in the air)
  if (damager) {
    float d[3], b[3];
    env.Position(damager, d);
    env.BotPosition(b);
    const Vec3 away{b[0] - d[0], 0.0f, b[2] - d[2]};
    // The fallback for a bot on the damager's place: the damager's forward (its transform's +0x20 over its scale +0x78), (0, 0, 1) without a transform.
    Vec3 forward{0.0f, 0.0f, 1.0f};
    if (const uint8_t* xf = env.Transform(damager)) {
      const float scale = Get<float>(xf, 0x78);
      const float inv = scale > 0.0f ? 1.0f / scale : 0.0f;
      forward = {inv * Get<float>(xf, 0x20), inv * Get<float>(xf, 0x24), inv * Get<float>(xf, 0x28)};
    }
    const Vec3 n = NormOr(away, forward);
    dir[0] = n.x, dir[1] = n.y, dir[2] = n.z;
  }
  if (grounded) {
    Unit2(dir[0], dir[2]);
    dir[1] = 0.0f;
  }
  if (Zero(dir[0]) && Zero(dir[1]) && Zero(dir[2])) {
    if (const uint8_t* again = env.Damager(damagerHandle)) {
      float d[3], b[3];
      env.BotPosition(b);
      env.Position(again, d);
      dir[0] = b[0] - d[0], dir[2] = b[2] - d[2];
      Unit2(dir[0], dir[2]);
      dir[1] = 0.0f;
    }
  }
  std::memcpy(p + kKpDir, dir, 12);
  if (env.ConfigFlag()) p[kKpFlags] |= 0x80;
  env.SetState(true, p);
  After(behavior, slot, hit, 3, env);
  env.WallReaction(slot, GenericReactEnv::kWallLightAir);
  for (uint32_t i = 0; i < 6; ++i) {
    const int32_t bit = env.FlagIndex(i);
    if (bit >= 0) Put<uint64_t>(behavior, 0x370 + 8 * (uint32_t(bit) >> 6), Get<uint64_t>(behavior, 0x370 + 8 * (uint32_t(bit) >> 6)) | (1ull << (bit & 63)));
  }
  return true;
}

bool GenericReact(uint8_t* behavior, const uint8_t* slot, uint32_t hit, GenericReactEnv& env) {
  return GenericReactNearGround(1.0f, true, env) ? GenericHitReact(behavior, slot, hit, env) : GenericAirReact(behavior, slot, hit, env);
}

}  // namespace msm2::bot
