// BotReactKnockUpNodeDef's executor 0x4b89b0(behavior, the reaction's slot, hit, node def): it builds BotStateKnockUp's params from the node and
// changes the state (msm2/bot_react.h; docs/re/enemy-react.md "Round twenty-four"). Read from the disassembly; tests/bot/knockupnode_oracle.cpp runs
// the exe's beside it.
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
float NegAbs(float a) { return Bits(BitsOf(a) | 0x80000000u); }
float Mx(float a, float b) { return a > b ? a : b; }  // vmaxss a, b
float Mn(float a, float b) { return a < b ? a : b; }  // vminss a, b
bool Zero(float v) { return !(v < 0.0f || v > 0.0f); }  // vucomiss / jne: an unordered value counts as zero
bool Zero3(const float v[3]) { return Zero(v[0]) && Zero(v[1]) && Zero(v[2]); }
}  // namespace

bool KnockUpNode(uint8_t* behavior, const uint8_t* slot, uint32_t hit, const uint8_t* node, KnockUpNodeEnv& env) {
  const uint32_t damagerHandle = Get<uint32_t>(slot, 0x298);
  uint8_t p[kKnockUpParamsSize] = {};  // in the exe the bytes the constructor leaves (+0x89 bit 7 among them) are what the stack held
  env.ParamsInit(p);
  Put<uint64_t>(p, kKpDamager, env.Handle(damagerHandle));
  Put<uint32_t>(p, kKpClass, Get<uint32_t>(node, 0xb4));
  if (const uint8_t* move = env.Move(Get<uint32_t>(slot, 0x29c)); move && ((move[0xd0] >> 2) & 1)) p[kKpFlags] |= 0x40;
  // A knock up that continues the bot's synced reaction keeps that reaction's clip and counts the height its clip already rose.
  const uint8_t* synced = env.SyncedState();
  if (FlyBackContinues(slot, Get<uint64_t>(node, 0x88), synced)) {
    p[kKpFlags] |= 1;
    Put<float>(p, kKpRisen, Get<float>(synced, 0xdc));
    uint32_t cls;
    if (env.SyncedClass(&cls)) Put<uint32_t>(p, kKpClass, cls);
  }
  Put<uint64_t>(p, kKpShaderTarget, Get<uint64_t>(node, 0x134));
  Put<uint32_t>(p, kKpLoopClass, Get<uint32_t>(node, 0xc4));
  std::memcpy(p + kKpPeak, node + 0xd0, 16);  // PeakHeight, TimeToPeak, DescendHeight, TimeToDescend
  Put<float>(p, kKpTravel, Get<float>(node, 0xf4));
  p[kKpFlags] = uint8_t((p[kKpFlags] & 0xc1) | ((node[0xcb] & 1) << 5) | ((node[0xcc] & 1) << 4) | ((node[0xf1] & 1) << 3) | ((node[0xf0] & 1) << 2) |
                        ((node[0xca] & 1) << 1));
  Put<float>(p, kKpPullRateA, NegAbs(Get<float>(node, 0x104)));
  Put<float>(p, kKpPullRateA + 4, NegAbs(Get<float>(node, 0x108)));
  Put<float>(p, kKpPullTime, Get<float>(node, 0x10c));
  Put<float>(p, kKpDrag, NegAbs(Get<float>(node, 0xfc)));
  Put<uint32_t>(p, kKpDamage, Get<uint32_t>(slot, 0x1cc));
  p[kKpFlagsB] = uint8_t((p[kKpFlagsB] & 0x90) | ((node[0x115] & 1) << 6) | ((node[0xc9] & 1) << 5) | ((node[0x112] & 1) << 3) | ((node[0x111] & 1) << 2) |
                         ((node[0xc8] & 1) << 1) | (node[0x100] & 1));
  // One draw spreads the rise's time and its height between the node's two pairs (+0xe8, +0xec and +0xe0, +0xe4: parts added to 1).
  const float u = float(env.Xorshift() >> 8) * Bits(0x33800001);
  const float timeLo = Get<float>(node, 0xe8), heightLo = Get<float>(node, 0xe0);
  const float time = (Get<float>(node, 0xec) - timeLo) * u + timeLo;
  const float height = (Get<float>(node, 0xe4) - heightLo) * u + heightLo;
  Put<float>(p, kKpTimeToPeak, (time + 1.0f) * Get<float>(p, kKpTimeToPeak));
  Put<float>(p, kKpPeak, (height + 1.0f) * Get<float>(p, kKpPeak));
  // The travel grows to the node's +0xf8 with the packet's KineticMultiplier.
  const float travel = Get<float>(node, 0xf4);
  if (travel >= 0.0f && !(travel >= Get<float>(node, 0xf8)) && env.PacketFlag(slot, 0x11)) {
    const float k = Mn(Mx(Get<float>(slot, 0x158), 0.0f), 1.0f);
    Put<float>(p, kKpTravel, (Get<float>(node, 0xf8) - travel) * k + travel);
  }
  if (!(p[kKpFlags] & 1) && !Get<uint32_t>(p, kKpClass))
    if (const uint8_t* move = env.Move(Get<uint32_t>(slot, 0x29c))) Put<uint32_t>(p, kKpClass, Get<uint32_t>(Get<const uint8_t*>(move, 0x98), 0x24));
  // The direction: the node's base direction; the hit react's impact direction when it has one (without one the node's +0x113 makes the bot's
  // velocity the push); when that leaves zero, from the damager to the bot on the ground plane.
  float dir[3];
  env.BaseDirection(Get<uint32_t>(node, 0xa0), env.Damager(damagerHandle), slot, dir);
  float impact[3] = {0.0f, 0.0f, 0.0f};
  env.ImpactDirection(impact);
  if (Zero3(impact)) {
    if (node[0x113]) {
      float v[3];
      env.MoverVelocity(v);
      std::memcpy(p + kKpPush, v, 12);
    }
  } else {
    std::memcpy(dir, impact, 12);
  }
  if (Zero3(dir)) {
    if (const uint8_t* damager = env.Damager(damagerHandle)) {
      float bot[3], from[3];
      env.BotPosition(bot);
      env.Position(damager, from);
      float x = bot[0] - from[0], z = bot[2] - from[2];
      const float m = Mx(Abs(x), Mx(Abs(z), 0.0f));
      if (m > 0.0f) {
        const float inv = 1.0f / m;
        z = inv * z, x = inv * x;
        const float k = 1.0f / std::sqrt(x * x + z * z);
        z = k * z, x = k * x;
      }
      dir[0] = x, dir[1] = 0.0f, dir[2] = z;
    }
  }
  std::memcpy(p + kKpDir, dir, 12);
  if (env.ConfigFlag()) p[kKpFlags] |= 0x80;
  if (node[0x110]) {
    // The playing clip is interrupted and the knock up's starts where that one was.
    float at = -1.0f;
    if (const uint8_t* inst = env.PlayingInstance()) at = Get<float>(inst, 0x400) * Get<float>(inst, 0x3f4);
    env.Interrupt(damagerHandle);
    p[kKpFlagsB] |= 2;
    Put<float>(p, kKpStartTime, at);
  }
  if (Get<uint32_t>(slot, 0x2a0) == 0x4e || node[0x114]) p[kKpFlagsB] |= 0x10;
  env.SetState(p);
  env.Started(slot, hit, node[0x140]);
  env.Effect(node, damagerHandle, Get<uint32_t>(slot, 0x2a0));
  env.WallReaction(slot, Get<float>(p, kKpTravel) >= 4.0f, Get<uint64_t>(node, 0x148));
  for (uint32_t i = 0; i < 6; ++i) {
    const int32_t bit = env.FlagIndex(i);
    if (bit >= 0) Put<uint64_t>(behavior, 0x370 + 8 * (uint32_t(bit) >> 6), Get<uint64_t>(behavior, 0x370 + 8 * (uint32_t(bit) >> 6)) | (1ull << (bit & 63)));
  }
  return true;
}

}  // namespace msm2::bot
