// The death animation's start 0x4b4fa0 and the hit direction tag 0x32cf830 (msm2/bot_react.h; docs/re/enemy-react.md "Round eighteen").
#include <cmath>
#include <cstring>

#include "msm2/bot_react.h"

namespace msm2::bot {
namespace {
template <class T> T Get(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

// The exe's guarded 2D length: the larger axis m, sqrt((b / m)^2 + (a / m)^2) * m, 0 for m <= 0 (0x4c1850, 0x32cf830). a: the squared term added first.
float Length2(float a, float b) {
  const float fa = std::fabs(a), fb = std::fabs(b);
  const float m = fb > fa ? fb : fa;
  const float inv = 1.0f / m;
  const float sa = a * inv, sb = b * inv;
  const float s = std::sqrt(sa * sa + sb * sb);
  return 0.0f < m ? s * m : 0.0f;
}
bool Zero(float v) { return !(v < 0.0f || v > 0.0f); }  // vucomiss / jne: an unordered value counts as zero
}  // namespace

bool DeathAnim(const uint8_t* slot, uint32_t cls, bool forced, uint8_t wait, uint8_t phase, DeathAnimEnv& env) {
  const uint8_t* lock = env.Lock();
  if (lock && (lock[0x29a] & 1)) return false;
  const uint8_t* health = env.Health();
  if (!forced && health && !env.Dead(health) && !((health[0x100] >> 1) & 1)) return false;
  alignas(8) uint8_t params[kDeathParamsSize];
  env.ParamsInit(params);
  uint32_t picked = 0;
  params[kDpWait] = wait;
  if (cls && env.HasClass(cls)) picked = cls;
  const uint8_t* last = env.LastPacket();
  const uint8_t* packet = env.Valid(slot) ? slot : last;
  env.ParamsPacket(params, packet);
  uint32_t damager = Get<uint32_t>(packet, 0x138);
  int32_t level = Get<int32_t>(packet, 0x150);
  const int32_t kind = Get<int32_t>(packet, 0x13c);
  if (env.Valid(slot)) {
    damager = Get<uint32_t>(slot, 0x298);
    if (Get<uint32_t>(slot, 0x29c) != 0) {
      if (level < 5) level = 5;
      if (picked == 0 && (env.TargetFlags() & 4) && env.HasClass(kClassProneGroundKnockback)) picked = kClassProneGroundKnockback;
    }
    if (const uint8_t* actor = env.Damager(slot)) {
      // A params direction that is zero: from the damager to the bot. Then its y cleared, x and z normalized (0x4c1850) and the length left in y.
      if (Zero(Get<float>(params, kDpDir)) && Zero(Get<float>(params, kDpDir + 4)) && Zero(Get<float>(params, kDpDir + 8))) {
        float bot[3], from[3];
        env.BotPosition(bot);
        env.Position(actor, from);
        Put<float>(params, kDpDir, bot[0] - from[0]);
        Put<float>(params, kDpDir + 8, bot[2] - from[2]);
      }
      const float x = Get<float>(params, kDpDir), z = Get<float>(params, kDpDir + 8);
      const float len = Length2(z, x);
      const float k = 1.0f / len;
      Put<float>(params, kDpDir + 8, k * z);
      Put<float>(params, kDpDir, k * x);
      Put<float>(params, kDpDir + 4, len);
    }
    const uint8_t* node = Get<const uint8_t*>(slot, 0x2c8);
    if (node && env.IsKnockback(node)) {
      float a = Get<float>(node, 0xb4);
      const float b = Get<float>(node, 0xb8);
      if (a >= 0.0f && b > a && env.PacketFlag(packet, 0x11)) {
        float t = Get<float>(packet, 0x158);
        t = t > 0.0f ? t : 0.0f;
        t = t < 1.0f ? t : 1.0f;
        a = a + (b - a) * t;
      }
      Put<float>(params, kDpTime, a);
      params[0x78] = 0;
      params[kDpFlag5c] = 1;
    }
  }
  const auto pick = [&]() -> bool {
    if (picked != 0) return true;
    if (!(env.TargetFlags() & 0x1000)) return false;
    const uint8_t* actor = env.Actor(damager);
    if (actor && env.ActorHas(actor, 0xaeadbc0)) {
      if (level < 5) level = 5;
      if (env.HasClass(0x8ee0a6de)) return false;  // the exe writes the class and +0x5c into the params and leaves without the state change
    }
    if (kind == 4 && env.HasClass(0x5eb70501)) {
      picked = 0x5eb70501;
      params[kDpTurn] = env.PacketFlag(packet, 0x22);
      params[kDpFlag5c] = 1;
      return true;
    }
    if ((env.ActorHas(nullptr, 0xb8792d0) && env.HasClass(kClassReactWebZapDeath)) || (env.ActorHas(nullptr, 0xb87a210) && env.HasClass(kClassReactWebZapDeath))) {
      picked = kClassReactWebZapDeath;
      return true;
    }
    if (env.HasClass(0x756eae73) && env.ActorHas(nullptr, 0xb877d70)) {
      picked = 0x756eae73;
      params[kDpFlag60] = 1;
      return true;
    }
    if (level == 5) {
      if (env.HasClass(kClassReactKnockdown)) {
        picked = kClassReactKnockdown;
        params[kDpTurn] = env.PacketFlag(packet, 0x22);
        return true;
      }
    } else if (level <= 1) {
      return false;
    }
    if (!env.HasClass(kClassDeath)) return false;
    picked = kClassDeath;
    if (kind == 1) params[kDpTurn] = env.PacketFlag(packet, 0x22);
    return true;
  };
  if (!pick()) return false;
  Put<uint32_t>(params, kDpClass, picked);
  Put<uint64_t>(params, kDpDamager, env.Handle(damager));
  if (phase == 2) params[kDpFlag7a] = 1;
  env.SetState(params);
  env.Phase();
  return true;
}

uint32_t HitDirection(const float dir[3], const float facing[3], bool twoWay, bool sides, bool mirror) {
  if (!(std::fabs(dir[0]) > 0.0001f) && !(std::fabs(dir[2]) > 0.0001f)) return kHitDirectionFront;
  const float kf = 1.0f / Length2(facing[2], facing[0]);
  const float fz = kf * facing[2], fx = kf * facing[0];
  const float kd = 1.0f / Length2(dir[2], dir[0]);
  const float dx = kd * dir[0], dz = kd * dir[2];
  const float dot = dx * fx + dz * fz;
  if (twoWay) return dot < 0.0f || std::isnan(dot) ? kHitDirectionFront : kHitDirectionBack;
  if (!sides) {
    if (!(dot >= -0.707f)) return kHitDirectionFront;
    if (dot > 0.707f) return kHitDirectionBack;
  }
  const float cross = dz * fx - dx * fz;
  const float v = mirror ? -cross : cross;
  return v < 0.0f || std::isnan(v) ? kHitDirectionRight : kHitDirectionLeft;
}

}  // namespace msm2::bot
