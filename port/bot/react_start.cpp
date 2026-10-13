// BotReactSyncedNodeDef's start 0x4ba8e0 (msm2/bot_react.h; docs/re/enemy-react.md "A hit that kills").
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
}  // namespace

bool SyncedStart(const uint8_t* slot, uint32_t hit, const uint8_t* node, bool* genericOnFail, SyncedStartEnv& env) {
  *genericOnFail = node[0xb9] != 0;
  const uint8_t* mgr = env.DamagerManager(slot);
  if (!mgr || !env.Guest(mgr) || Get<int32_t>(mgr, 0xbc0) != 1 || !env.ManagerAction(mgr, Get<uint32_t>(slot, 0x1cc)))
    return false;
  const uint32_t move = Get<uint32_t>(slot, 0x29c);
  // A node with a follow-up (either output connected) always starts; one without asks whether the bot stays out.
  const bool followUp = env.Connected(node + 0x60) || env.Connected(node + 0x80);
  if (!followUp && env.Unsynced(move, mgr)) {
    *genericOnFail = true;
    return false;
  }
  alignas(8) uint8_t params[kSyncedParamsSize];
  env.ParamsInit(params);
  Put<uint64_t>(params, kSpDamager, env.DamagerHandle(slot));
  // The guest class: the node's own (+0xac) unless it has none or +0xb8 says the manager's.
  const uint32_t own = Get<uint32_t>(node, 0xac);
  const uint32_t cls = own != 0 && node[0xb8] == 0 ? own : env.ManagerClass(mgr);
  Put<uint32_t>(params, kSpClass, cls);
  if (!env.HasClass(cls)) return false;
  bool wall = true;
  alignas(4) uint8_t custom[0x28] = {};
  if (env.Custom(slot, 0x96f689f2u, custom, sizeof custom) && ((Get<uint32_t>(custom, 0) - 1u) & 0xfffffffdu) == 0) {
    Put<uint16_t>(params, kSpWallOff, 1);
    wall = false;
  }
  const uint8_t* mv = env.Move(move);
  if (mv && wall) {
    // def +0x1f2, then AllowWallReactions (WAMDamageProperties +0x62: the move's own copy +0x19a with +0x1b8 bit 2).
    const uint8_t* def = Get<const uint8_t*>(mv, 0x90);
    if (def[0x1f2] != 0) wall = false;
    else if (((mv[0x1b8] & 4) ? mv[0x19a] : def[0x2ca]) == 0) wall = false;
  }
  const int32_t mode = Get<int32_t>(node, 0xb4);
  if (mode == 0) {
    // IsAirTargeter (+0x60: the move's own copy +0x198).
    int32_t m = 0;
    if (mv) m = (((mv[0x1b8] & 4) ? mv[0x198] : Get<const uint8_t*>(mv, 0x90)[0x2c8]) != 0) + 1;
    Put<int32_t>(params, kSpAirMode, m);
  } else if (mode == 1 || mode == 2) {
    Put<int32_t>(params, kSpAirMode, mode);
  }
  if (node[0xba] != 0) params[kSpFlag4a] = 1;
  env.SetState(params);
  env.Started(slot, hit, node[0xb0]);
  if (wall) env.WallReaction(slot, Get<uint64_t>(node, 0xc0), followUp);
  return true;
}

}  // namespace msm2::bot
