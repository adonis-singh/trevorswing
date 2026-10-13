// BotStateKnockUpCommunicator's setters 0x848f50, 0x848f20, 0x848ef0 (msm2/bot_knockup_comm.h). Read from the disassembly.
#include "msm2/bot_knockup_comm.h"

#include <cstring>

namespace msm2::bot {
namespace {
// 0x3676910(value, x): the value before kept when it changes, flag bit 0, the set's time.
void SetValue(uint8_t* v, uint8_t x, KnockUpCommEnv& env) {
  const float t = env.Clock(v[2]);
  if (v[0] != x) v[1] = v[0];
  v[2] |= 1;
  std::memcpy(v + 4, &t, 4);
  v[0] = x;
}
void PutTime(uint8_t* comm, uint32_t bits) { std::memcpy(comm + 0x58, &bits, 4); }
}  // namespace

void KnockUpCommArrival(uint8_t* comm, uint32_t hero, float time, KnockUpCommEnv& env) {
  if (comm[0x4c] > 2) return;
  SetValue(comm + 0x4c, 2, env);
  std::memcpy(comm + 0x58, &time, 4);
  std::memcpy(comm + 0x48, &hero, 4);
}

void KnockUpCommReached(uint8_t* comm, KnockUpCommEnv& env) {
  SetValue(comm + 0x4c, 3, env);
  PutTime(comm, 0);
}

void KnockUpCommRelease(uint8_t* comm, KnockUpCommEnv& env) {
  SetValue(comm + 0x4c, 4, env);
  PutTime(comm, 0xf149f2ca);  // -1e30
}

}  // namespace msm2::bot
