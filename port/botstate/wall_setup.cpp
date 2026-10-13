// BehaviorBotReactGraph's wall type setup 0x4aecf0 and the trajectory check's seeds for a reaction 0x4aefe0 (msm2/wall_hit.h), from the disassembly.
#include <cmath>
#include <cstring>

#include "msm2/wall_hit.h"

namespace msm2::botstate {
namespace {

template <class T> T At(const uint8_t* p, size_t off) {
  T v;
  std::memcpy(&v, p + off, sizeof v);
  return v;
}
template <class T> void Put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }
float F(const uint8_t* p, size_t off) { return At<float>(p, off); }
float Abs(float v) { return __builtin_bit_cast(float, __builtin_bit_cast(uint32_t, v) & 0x7fffffffu); }
float MaxSS(float a, float b) { return a > b ? a : b; }  // vmaxss dst, a, b: b on an unordered pair

// v / max abs, then / its length, when the max abs (as `m` has it) is above 0; else `otherwise`.
Vec3 UnitOr(float x, float y, float z, float m, const Vec3& otherwise) {
  if (!(m > 0.0f)) return otherwise;
  const float inv = 1.0f / m;
  y = inv * y, z = inv * z, x = inv * x;
  const float r = 1.0f / std::sqrt((y * y + x * x) + z * z);
  return {r * x, r * y, r * z};
}
bool Webbed(const uint8_t* comp) { return comp && ((comp[0x10c] | comp[0x108]) & 1); }

}  // namespace

void WallSeedForReaction(uint8_t* b, const uint8_t* event, float distance, const Vec3* direction, const Vec3* velocity, float gravity, WallSetupEnv& env) {
  const uint8_t* comp = env.TrajectoryComponent();
  Put<uint32_t>(b, 0x64, At<uint32_t>(comp, 0x1c));
  if (distance > 0.0f) {
    const uint8_t* capsule = env.Capsule();
    Vec3 dir;
    if (direction) {
      dir = Norm(*direction);
    } else {
      // the bot's backward: its object's forward over its scale, negated ((0, 0, -1) without an object)
      Vec3 fwd{0.0f, 0.0f, 1.0f};
      if (const uint8_t* obj = env.BotObject()) {
        const float scale = F(obj, 0x78);
        const float k = scale > 0.0f ? 1.0f / scale : 0.0f;
        fwd = {k * F(obj, 0x20), k * F(obj, 0x24), k * F(obj, 0x28)};
      }
      dir = {-fwd.x, -fwd.y, -fwd.z};
      Vec3 bot, damager;
      if (env.DamagerPosition(event, &bot, &damager)) {
        const float x = bot.x - damager.x, z = bot.z - damager.z, y = bot.y - damager.y;
        dir = UnitOr(x, y, z, MaxSS(MaxSS(Abs(z), Abs(y)), Abs(x)), {x, y, z});
      }
      const Vec3 hit = env.HitDirection(event);
      dir = UnitOr(hit.x, 0.0f, hit.z, MaxSS(MaxSS(0.0f, Abs(hit.z)), Abs(hit.x)), dir);
    }
    const float reach = distance + (capsule ? F(capsule, 0x70) : 0.4f);  // 0x53084f4
    env.SeedDistance({reach * dir.x, reach * dir.y, reach * dir.z});
  }
  if (velocity || (gravity < 0.0f || gravity > 0.0f)) env.SeedVelocity(velocity ? *velocity : Vec3{0.0f, 0.0f, 0.0f}, gravity);
}

void WallWindowStep(uint8_t* b, float dt) {
  const float delay = F(b, 0x3b4);
  if (delay > dt || !(dt >= 0.0f)) {  // vcomiss delay, dt; ja: then vcomiss dt, 0; jb (an unordered dt takes it too)
    Put<float>(b, 0x3b4, delay - dt);
    return;
  }
  Put<uint32_t>(b, 0x3b4, 0);
  const float left = F(b, 0x3b8);
  if (!(left > 0.0f)) return;
  if (left > dt) Put<float>(b, 0x3b8, left - dt);
  else Put<uint32_t>(b, 0x3b8, 0);
}

void WallTypeSetup(uint8_t* b, const uint8_t* event, const uint8_t* type, const uint8_t* fallback, const Vec3* direction, const Vec3* velocity, float gravity, WallSetupEnv& env) {
  if (!type) return;
  for (;;) {
    const uint8_t* cfg = env.HitReactConfig();
    if (!cfg || !cfg[0x70]) return;
    const uint32_t hash = env.TypeHash(type);
    if (hash == 0x241361a6) {  // WallHitReactionTypeLight
      float distance = F(type, 0x2c);
      if (!(distance >= 0.0f)) {
        const uint8_t* wam = env.ComponentFromHandle(At<uint32_t>(b, 0x70));
        const float stuck = F(cfg, 0xac);
        if (type[0x28] && Webbed(wam) && (stuck < 0.0f || stuck > 0.0f)) {
          distance = stuck;
          float fromEvent = 0.0f;
          if (env.EventWallStickDistance(event, &fromEvent)) distance = MaxSS(fromEvent, distance);
        } else {
          distance = F(cfg, 0xb8);
        }
      }
      WallSeedForReaction(b, event, distance, direction, velocity, gravity, env);
      b[0x3b0] = 1;
      Put<uint32_t>(b, 0x3b4, At<uint32_t>(type, 0x30));
      const float duration = F(type, 0x34);
      Put<float>(b, 0x3b8, 0.0f < duration ? duration : 0.1f);  // 0x52f7de8
      b[0x3b2] |= type[0x28];
      return;
    }
    if (hash == 0x3538470e) {  // WallHitReactionTypeHeavy
      float distance = F(type, 0x30);
      if (!(distance >= 0.0f)) {
        const uint8_t* wam = env.ComponentFromHandle(At<uint32_t>(b, 0x70));
        distance = 0.0f;
        if (Webbed(wam)) {
          const float stuck = F(cfg, 0xac);
          if (stuck < 0.0f || stuck > 0.0f) {
            distance = stuck;
            float fromEvent = 0.0f;
            if (env.EventWallStickDistance(event, &fromEvent)) distance = MaxSS(fromEvent, distance);
          }
        }
      }
      WallSeedForReaction(b, event, distance, direction, velocity, gravity, env);
      const float damage = F(type, 0x28);
      Put<float>(b, 0x3bc, damage >= 0.0f ? damage : F(b, 0x3bc));
      Put<uint32_t>(b, 0x3c0, At<uint32_t>(type, 0x2c));
      Put<uint32_t>(b, 0x3b4, At<uint32_t>(type, 0x34));
      const float duration = F(type, 0x38);
      Put<float>(b, 0x3b8, 0.0f < duration ? duration : -1.0f);
      b[0x3b1] = 1;
      return;
    }
    if (hash != 0x594f7d2d || !fallback) return;
    type = fallback, fallback = nullptr, direction = nullptr, velocity = nullptr, gravity = 0.0f;
  }
}

}  // namespace msm2::botstate
