// BotReactMeleeWallFlopNodeDef's executor 0x4b9ab0(behavior, the reaction's slot, hit, node def): from the bot's wall record it builds BotStateWallFlop's
// params and changes the state (msm2/bot_react.h; docs/re/enemy-react.md "Round twenty-six"). Read from the disassembly; tests/bot/wallflopnode_oracle.cpp
// runs the exe's beside it.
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
float Mx(float a, float b) { return a > b ? a : b; }  // vmaxss a, b
}  // namespace

// 0x891ec0, BotStateWallFlop's params constructor, on TransitionData_InitBase 0x3674cd0 (+0x1d .. +0x20 and +0x23 are left as they are; +0x8c bits 2 .. 7
// and +0x8d .. +0x8f are never written).
void WallFlopParamsInit(uint8_t* p) {
  Put<uint32_t>(p, 0, 0);
  Put<uint64_t>(p, 5, 0);
  Put<uint32_t>(p, 0xd, 0);
  Put<uint64_t>(p, 0x11, 0);
  Put<uint32_t>(p, 0x19, 0);
  Put<uint16_t>(p, 0x21, 0);
  Put<uint64_t>(p, 0x2c, 0);  // 0x34d2b30
  Put<uint32_t>(p, 0x38, 0);
  Put<uint32_t>(p, 0, wam::Crc32Name("BotStateWallFlop"));  // 0x3f6500's class info +0xc
  p[0x8c] = uint8_t(p[0x8c] & 0xfc);
  for (size_t off = 0x3c; off <= 0x50; off += 4) Put<uint32_t>(p, off, 0xc9800000);
  Put<uint64_t>(p, 0x54, 0);
  Put<uint32_t>(p, 0x5c, 0);
  p[4] = 0x90;
  Put<uint64_t>(p, 0x24, 0x4790543a);
  Put<uint32_t>(p, 0x60, 0xc11ccccd);
  Put<uint32_t>(p, 0x64, 0x40a00000);
  Put<uint32_t>(p, 0x68, 0x40a00000);
  Put<uint64_t>(p, 0x6c, 0x41200000);
  Put<uint32_t>(p, 0x74, 0);
  Put<uint64_t>(p, 0x78, 3);
  Put<uint32_t>(p, 0x80, 0);
  Put<uint32_t>(p, 0x84, 0xbf800000);
  Put<uint32_t>(p, 0x34, 0);
  Put<uint32_t>(p, 0x88, 1);
}

bool WallFlopNode(uint8_t* behavior, const uint8_t* slot, uint32_t hit, const uint8_t* node, WallFlopNodeEnv& env) {
  // 0x4b9ae4: only for a wall record (+0x388) of 1 or 3.
  if (((Get<uint32_t>(behavior, 0x388) - 1) & 0xfffffffdu) != 0) return false;
  const uint8_t* config = env.HitReactConfig();  // read unchecked below, as the exe
  const uint8_t heavy = node[0xa0];
  uint8_t p[kWallFlopParamsSize] = {};  // in the exe the bytes the constructor leaves are what the stack held
  env.ParamsInit(p);
  Put<uint32_t>(p, kWfClass, Get<uint32_t>(node, 0x8c));
  Put<uint32_t>(p, kWfNode9c, Get<uint32_t>(node, 0x9c));
  Put<uint32_t>(p, kWfBehavior38c, Get<uint32_t>(behavior, 0x38c));
  std::memcpy(p + kWfPoint, behavior + 0x394, 12);
  std::memcpy(p + kWfNormal, behavior + 0x3a0, 12);
  std::memset(p + kWfVelocity, 0, 16);  // the velocity and the gravity
  Put<uint32_t>(p, kWfBehavior3ac, Get<uint32_t>(behavior, 0x3ac));
  Put<uint32_t>(p, kWfOne, 1);
  Put<uint64_t>(p, kWfWall, env.Handle(Get<uint32_t>(behavior, 0x390)));
  if (heavy) {
    Put<float>(p, kWfConfigA, Mx(Get<float>(config, 0x5c), 0.0f));
    Put<uint32_t>(p, kWfConfigB, Get<uint32_t>(config, 0x60));
  } else {
    Put<uint32_t>(p, kWfConfigA, 0);
  }
  if (!Get<uint32_t>(p, kWfClass))
    if (const uint8_t* move = env.Move(Get<uint32_t>(slot, 0x29c))) Put<uint32_t>(p, kWfClass, Get<uint32_t>(Get<const uint8_t*>(move, 0x98), 0x24));
  env.SetState(p);
  env.Phase(0x13);
  env.Started(slot, hit);
  env.Held(1);
  env.Settled();
  if (heavy) {
    env.WallReaction(slot);
    Put<uint32_t>(behavior, 0x3bc, 0);
  }
  return true;
}

}  // namespace msm2::bot
