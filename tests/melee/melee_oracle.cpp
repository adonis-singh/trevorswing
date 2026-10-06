// Oracle test of port/melee (msm2/melee_manager.h): the packet builder 0xfb8d00 (with the status helpers 0x3426200 /
// 0x3426110, the damage modifier 0xf104c0, 0xff1b50, 0x156b3b0, 0x1574d90, 0x145a070, 0xfc4570 running as the
// originals), the kill check 0xfbcc30, the combat action 0x1459880 / 0x145a420, the move start 0x10b87a0 (with 0xfbacb0,
// 0x10b7f50, 0x195c4c0, 0x1032080 original) and the hit 0x10b7ff0, run from Spider-Man2.exe on random states against
// the port. Compared: return values, the manager / user / react object images, and the ordered log of every stubbed
// call with its arguments: the packets each target gets (fields, member bits, status entries, custom data), the posted
// events (fields and member bits), the component calls. Stubbed: handle / component lookups, the packet's ctor / init
// / dtor and its two containers (status array 0x39ed4b0 / 0x39eef80; custom data 0x3425e70, 0x3426610, 0x3420840,
// 0x3420ba0, 0xbe0110, kept as msm2::melee::DamagePacket's model), the event bus 0x2a3eea0, the vector setter
// 0x2ffddb0, every engine callee named in MeleeEnv.
// Usage: melee_oracle <recordings dir> <test set file> [cases]
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <map>
#include <vector>

#include "msm2/melee_manager.h"
#include "common.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::melee;

#define MSABI __attribute__((ms_abi))

namespace {

using namespace melee_test;

constexpr int kT = 4;
const uint32_t kHandles[kT] = {(0x11u << 20) | 0x101, (0x22u << 20) | 0x202, (0x33u << 20) | 0x303,
                               (0x44u << 20) | 0x404};
constexpr uint32_t kHero = (0x123u << 20) | 0x45678u;
constexpr int kM = 3;
const uint32_t kMoves[kM] = {0x1001, 0x2002, 0x3003};
constexpr uint32_t kModHandle = 0x7701, kComp54Handle = 0x7702;
const uint32_t kJobHandles[kT] = {0x8801, 0x8802, 0x8803, 0x8804};
const uint32_t kNames[] = {0x376efb81, 0xdf1fd09f, 0x0a29f879, 0x7cee68a6, 0x61293e48, 0x122e3af3, 0x48596fdd,
                           0xd4d13d15, 0x7590052f, 0x8b526cc9, 0xc0919817, 0xd1bac5cf, 0xe8e07774, 0xfa43fc11,
                           0xf2ba6e84, 0xf7119425, 0x696d4efc, 0xd691a91f, 0xff7c7ed8, 0x12345678, 0x9abcdef0};

alignas(16) uint8_t g_hero[0x100], g_tact[kT][0x100], g_heroXf[0x80], g_tXf[kT][0x80];
alignas(16) uint8_t g_cache[0x320];
alignas(16) uint8_t g_user[0x190], g_userP[0x190];
alignas(16) uint8_t g_mgr[0x150], g_mgrP[0x150];
alignas(16) uint8_t g_move[kM][0x1c0], g_def[kM][0x470], g_var[kM][0x40];
alignas(16) uint8_t g_status[kM][2][4][0x38];
alignas(16) uint8_t g_tank[kM][4][4];
alignas(16) uint8_t g_boss[kT][0x10], g_tracker[kT][0x80], g_hitReact[kT][0x10], g_skirm[kT][0x60], g_job[kT][0x20],
    g_jobComp[kT][0x10], g_timed[kT][0x10];
alignas(16) uint8_t g_rage[0x100], g_slot58[0x80], g_hudObj[0x10];
void* g_vtSlot[32];
constexpr uint32_t kSlotHandle = 0x7703, kComp68Handle = 0x7704;
alignas(16) uint8_t g_comp68[0x80], g_camHold[0x10];
alignas(16) uint8_t g_sense[0x10], g_stash[0x10], g_modifier[0x80], g_comp54[0x10], g_ability[0x20], g_animDmg[0x20],
    g_webEv[0x20];
alignas(16) uint8_t g_air[0x10], g_airA[0x20], g_airB[0x10], g_eff[0x10], g_effA[0x20], g_effB[0x10], g_storm[0x10],
    g_stormA[0x20], g_stormB[0x40];
alignas(16) uint8_t g_objA8[0x10], g_obj60[0x10], g_obj98[0x80], g_obj98P[0x80], g_mover[0x700], g_dummy[16][0x10];
alignas(16) uint8_t g_hst[0x10], g_app[0x10], g_animComp[0x80], g_pk[0x298];
void* g_vtBoss[0x70];
void* g_vtA8[16];
void* g_vt60[16];
void* g_vtHst[16];
void* g_vtApp[16];
void* g_vtMgr[16];
alignas(16) uint8_t g_ev[24][0x200];
uint32_t g_assetWord;
const uint8_t kNoTargetsCheck[0x10] = {};

struct World {
  bool slot58;
  bool exists[kT], hasXf[kT], bossComp[kT], tracker[kT], hitReact[kT], skirm[kT], job[kT], jobComp[kT], timed[kT];
  int32_t bossKind[kT], jobCount[kT];
  float finDmg[kT];
  bool camOn[kT + 1];
  bool heroXf, web78, web, air, eff, storm, modifier, hstPerch, appIsA;
  uint32_t modName;
  // start
  bool sense, ability, c1d8, c1b8, c220, c108, check105, b5090, vf30, asset;
  bool camHold, ts0, ts15;  // 0x10b81f0: 0x10395c0 answers, 0x2daf320 of channels 0 / 0x15
  uint32_t abilityHandle, anim, assetId, animDmgHandle, webHandle;
  // kill check
  bool stash, spec;
  uint8_t ctxByte;
  uint32_t resp, resp2, specV;
} W;

int TargetOfActor(const void* a) {
  for (int i = 0; i < kT; i++)
    if (a == g_tact[i]) return i;
  return -1;
}
int TargetOfHandle(uint32_t h) {
  for (int i = 0; i < kT; i++)
    if (kHandles[i] == h) return i;
  return -1;
}
int MoveIndex(uint32_t h) {
  for (int i = 0; i < kM; i++)
    if (kMoves[i] == h) return i;
  return -1;
}

int g_err, g_errLine;
int g_debug = 6;
#define ERR (g_err++, g_errLine = __LINE__)

// ---- the log ----
std::vector<uint64_t> g_log;
void Log(uint64_t tag, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0) {
  g_log.push_back(tag);
  g_log.push_back(a);
  g_log.push_back(b);
  g_log.push_back(c);
}
uint64_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }

// The original's packets: the image plus the stubbed containers.
struct Store {
  std::deque<std::array<uint8_t, 0x38>> status;
  DamagePacket model;  // its custom list stands for the CustomDataArray
  Vec3 vec[3]{};       // 0x2ffddb0 writes: HitPosition, HitDirection, HitNormal
};
std::map<const uint8_t*, Store> g_store;

void LogPacketWords(uint64_t set, uint64_t set2, const uint32_t f[11], const Vec3 v[3],
                    const std::vector<DamageStatus>& st, const std::vector<DamageCustom>& cd) {
  g_log.push_back(0x9000);
  g_log.push_back(set);
  g_log.push_back(set2);
  for (int i = 0; i < 11; i++) g_log.push_back(f[i]);
  for (int i = 0; i < 3; i++) {
    g_log.push_back(Bits(v[i].x));
    g_log.push_back(Bits(v[i].y));
    g_log.push_back(Bits(v[i].z));
  }
  g_log.push_back(st.size());
  for (const DamageStatus& s : st) {
    g_log.push_back(uint32_t(s.type));
    g_log.push_back(Bits(s.amount));
    g_log.push_back(s.duration);
    g_log.push_back(Bits(s.actionCount));
    g_log.push_back(s.set);
  }
  g_log.push_back(cd.size());
  for (const DamageCustom& c : cd) {
    g_log.push_back(c.hash);
    g_log.push_back(c.data.size());
    for (uint8_t b : c.data) g_log.push_back(b);
  }
}
void LogPacketModel(const DamagePacket& p) {
  const uint32_t f[11] = {p.damager, uint32_t(p.type), uint32_t(Bits(p.amount)), uint32_t(p.knockback),
                          uint32_t(Bits(p.knockbackAmount)), p.requestFlags, p.requestId, p.damageHash,
                          p.weaponNameHash, p.target, p.responseFlags};
  const Vec3 v[3] = {p.hitPosition, p.hitDirection, p.hitNormal};
  LogPacketWords(p.set, p.set, f, v, p.status, p.custom);
}
void LogPacketImage(const uint8_t* img) {
  Store& s = g_store[img];
  const uint32_t f[11] = {get<uint32_t>(img, 0x138), get<uint32_t>(img, 0x13c), get<uint32_t>(img, 0x144),
                          get<uint32_t>(img, 0x150), get<uint32_t>(img, 0x154), get<uint32_t>(img, 0x160),
                          get<uint32_t>(img, 0x168), get<uint32_t>(img, 0x1cc), get<uint32_t>(img, 0x1d0),
                          get<uint32_t>(img, 0x1e0), get<uint32_t>(img, 0x288)};
  std::vector<DamageStatus> st;
  for (const auto& e : s.status) {
    DamageStatus d;
    d.type = get<int32_t>(e.data(), 0x28);
    d.amount = get<float>(e.data(), 0x2c);
    d.duration = get<uint32_t>(e.data(), 0x30);
    d.actionCount = get<float>(e.data(), 0x34);
    d.set = uint8_t(get<uint64_t>(e.data(), 8));
    if (get<uint64_t>(e.data(), 0x10) != 0 || get<uint64_t>(e.data(), 0x18) != 0xf) ERR;
    st.push_back(d);
  }
  LogPacketWords(get<uint64_t>(img, 8), get<uint64_t>(img, 0x18), f, s.vec, st, s.model.custom);
}

// ---- events ----
struct PendingEvent {
  size_t at;  // log index of the placeholder
  uint32_t hash;
  int buf;
};
std::vector<PendingEvent> g_events;
int g_nev;
std::vector<uint64_t> EventWordsCombat(const CombatActionEvent& e) {
  return {e.set, e.set, uint32_t(e.combatAction), e.move, e.target, e.actionName, e.stealthType, e.isDuplicate,
          e.isSlottedAbility, 0, e.isDodge};
}
std::vector<uint64_t> EventWordsImage(uint32_t hash, const uint8_t* b) {
  if (hash == 0x25d32fce)
    return {get<uint64_t>(b, 8), get<uint64_t>(b, 0x18), get<uint32_t>(b, 0x138), get<uint32_t>(b, 0x13c),
            get<uint32_t>(b, 0x140), get<uint32_t>(b, 0x144), get<uint32_t>(b, 0x148), b[0x14c], b[0x14d], b[0x14e],
            b[0x14f]};
  if (hash == 0x8ff2409b) return {get<uint64_t>(b, 8), get<uint64_t>(b, 0x18), get<uint32_t>(b, 0x138)};
  return {get<uint64_t>(b, 8), get<uint64_t>(b, 0x18), get<uint64_t>(b, 0x68), get<uint64_t>(b, 0x78),
          get<uint32_t>(b, 0x88), get<uint32_t>(b, 0x8c), get<uint32_t>(b, 0x90), get<uint32_t>(b, 0x138)};
}
// Each event: a header (hash, sender, recipient, a5, a9) and its words, logged as one entry of fixed size 16.
void LogEvent(uint32_t hash, uint32_t sender, uint32_t recip, uint64_t a5, uint64_t a9, std::vector<uint64_t> w) {
  w.resize(12, 0xdead);
  Log(0x8000, hash, sender, recip);
  Log(a5, a9, 0, 0);
  for (uint64_t x : w) g_log.push_back(x);
}

// ---- stubs ----
MSABI void* s_move(const uint32_t* h) {
  const int i = MoveIndex(*h);
  return i >= 0 ? g_move[i] : nullptr;
}
MSABI void* s_handle(const uint32_t* h) {
  if (*h == kHero) return g_hero;
  const int i = TargetOfHandle(*h);
  return i >= 0 && W.exists[i] ? g_tact[i] : nullptr;
}
MSABI void* s_find(uint8_t* table, const void* cls) {
  const uint64_t c = reinterpret_cast<uint64_t>(cls) - ts::Oracle::get().exe.base;
  uint8_t* actor = table - 0x58;
  if (table == g_hero + 0x80 || table == g_tact[0] + 0x80) ERR;
  if (actor == g_hero) {
    switch (c) {
      case 0xb21c650: return W.sense ? g_sense : nullptr;
      case 0xb6aebf0: return W.air ? g_air : nullptr;
      case 0xb6b10f0: return W.eff ? g_eff : nullptr;
      case 0xb218ed0: return W.storm ? g_storm : nullptr;
      case 0xc2553d0: return W.stash ? g_stash : nullptr;
    }
    ERR;
    return nullptr;
  }
  const int i = TargetOfActor(actor);
  if (i < 0) {
    ERR;
    return nullptr;
  }
  switch (c) {
    case 0xad6ec60: return W.bossComp[i] ? g_boss[i] : nullptr;
    case 0xb216a40: return W.tracker[i] ? g_tracker[i] : nullptr;
    case 0xadf08f0: return W.hitReact[i] ? g_hitReact[i] : nullptr;
    case 0xadfaa00: return W.skirm[i] ? g_skirm[i] : nullptr;
    case 0xad997b0: return W.timed[i] ? g_timed[i] : nullptr;
  }
  ERR;
  return nullptr;
}
MSABI void* s_comp(const uint32_t* h) {
  if (*h == kModHandle) return W.modifier ? g_modifier : nullptr;
  if (*h == kComp54Handle) return g_comp54;
  if (*h == kSlotHandle) return W.slot58 ? g_slot58 : nullptr;
  if (*h == kComp68Handle) return g_comp68;
  for (int i = 0; i < kT; i++)
    if (*h == kJobHandles[i]) return W.jobComp[i] ? g_jobComp[i] : nullptr;
  return nullptr;
}
MSABI uint32_t* s_actorHandle(const uint8_t* comp, uint32_t* out) {
  const uint8_t* actor = get<const uint8_t*>(comp, 0x10);
  *out = uint32_t(get<uint16_t>(actor, 8) & 0x7ff) << 20 | (get<uint32_t>(actor, 0xc) & 0xfffff);
  return out;
}
MSABI int32_t s_bossKind(uint8_t* c) {
  for (int i = 0; i < kT; i++)
    if (c == g_boss[i]) return W.bossKind[i];
  ERR;
  return 0;
}
MSABI float s_finDmg(uint8_t* t) {
  for (int i = 0; i < kT; i++)
    if (t == g_tracker[i]) return W.finDmg[i];
  ERR;
  return 0;
}
MSABI uint8_t s_camOn(uint8_t* actor, uint32_t target) {
  if (actor != g_hero) ERR;
  const int i = TargetOfHandle(target);
  return W.camOn[i >= 0 ? i : kT];
}
MSABI uint8_t s_web(uint8_t* c) {
  if (c != g_dummy[0]) ERR;
  return W.web;
}
MSABI uint8_t s_isA(void* o, uint32_t hash) {
  if (o == g_hst) {
    if (hash != 0x30ae4bd3) ERR;
    return W.hstPerch;
  }
  if (o == g_app) {
    if (hash != 0x7ea60717) ERR;
    return W.appIsA;
  }
  ERR;
  return 0;
}
// Packet ctor / init / dtor: a zeroed image with the init values the port's DamagePacket holds.
MSABI void* s_pkCtor(uint8_t* p) {
  std::memset(p, 0, 0x298);
  g_store.erase(p);
  return p;
}
MSABI uint64_t s_pkInit(uint8_t* p) {
  put<uint32_t>(p, 0x160, kFriendlyKnockback);
  put<uint64_t>(p, 8, 0);
  put<uint64_t>(p, 0x18, 0);
  g_store[p] = Store{};
  return 1;
}
MSABI void s_pkNop(uint8_t*) {}
MSABI uint32_t s_stAppend(uint8_t* p) {
  Store& s = g_store[p];
  std::array<uint8_t, 0x38> e{};
  put<float>(e.data(), 0x34, -1.0f);
  put<uint64_t>(e.data(), 0x18, 0xf);
  s.status.push_back(e);
  put<uint64_t>(p, 8, get<uint64_t>(p, 8) | kPkStatusData);
  put<uint64_t>(p, 0x18, get<uint64_t>(p, 0x18) | kPkStatusData);
  return uint32_t(s.status.size() - 1);
}
MSABI uint8_t* s_stGet(uint8_t* p, uint64_t i) {
  Store& s = g_store[p];
  if ((i & 0xffffffff) >= s.status.size()) {
    ERR;
    return s.status[0].data();
  }
  return s.status[i & 0xffffffff].data();
}
MSABI void s_cdSet(uint8_t* p, uint32_t hash, const uint8_t* data, int32_t size) {
  if (hash == kCdPerchSync && data && size == 0x20) {
    uint8_t b[0x20];
    std::memcpy(b, data, 0x20);
    std::memset(b + 4, 0, 4);  // unwritten stack bytes
    std::memset(b + 0x1d, 0, 3);
    g_store[p].model.SetCustom(hash, b, 0x20);
    return;
  }
  g_store[p].model.SetCustom(hash, data, uint32_t(size));
}
MSABI uint8_t s_cdRead(uint8_t* out, uint32_t size, uint8_t* p, uint32_t hash) {
  return g_store[p].model.ReadCustom(hash, out, size);
}
MSABI void s_cdAddName(uint8_t* p, uint32_t name) { g_store[p].model.AddName(name); }
MSABI uint8_t s_cdHasName(uint8_t* p, uint32_t name) { return g_store[p].model.HasName(name); }
MSABI void s_cdInstance(uint8_t* p, uint32_t move) { g_store[p].model.SetCustom(kCdInstance, &move, 4); }
MSABI void s_vecSet(uint8_t* v, const float* xyz) {
  for (auto& [img, s] : g_store) {
    const ptrdiff_t off = v - img;
    const int k = off == 0x218 ? 0 : off == 0x1e8 ? 1 : off == 0x248 ? 2 : -1;
    if (k >= 0) {
      s.vec[k] = {xyz[0], xyz[1], xyz[2]};
      return;
    }
  }
  ERR;
}
// The event bus 0x2a3eea0(bus, hash, sender, recipient*, a5, a6, a7, a8, a9, ...): a zeroed event per call.
MSABI uint8_t* s_event(void*, uint64_t hash, uint64_t sender, const uint32_t* recip, uint64_t a5, uint64_t, uint64_t,
                       uint64_t, uint64_t a9, uint64_t, uint64_t, uint64_t, uint64_t) {
  const int b = g_nev++;
  std::memset(g_ev[b], 0, 0x200);
  Log(0x8000, uint32_t(hash), uint32_t(sender), recip ? *recip : 0xffffffffu);
  Log(a5 & 0xffffffff, a9 & 0xff, 0, 0);
  g_events.push_back({g_log.size(), uint32_t(hash), b});
  for (int i = 0; i < 12; i++) g_log.push_back(0);
  return g_ev[b];
}
void FlushEvents() {
  for (const PendingEvent& p : g_events) {
    std::vector<uint64_t> w = EventWordsImage(p.hash, g_ev[p.buf]);
    w.resize(12, 0xdead);
    for (int i = 0; i < 12; i++) g_log[p.at + i] = w[i];
  }
  g_events.clear();
}
MSABI void s_sendHit(uint8_t* comp, uint32_t damager, uint8_t* p) {
  int t = -1;
  for (int i = 0; i < kT; i++)
    if (comp == g_hitReact[i]) t = i;
  Log(0x10, uint64_t(t), damager);
  LogPacketImage(p);
}
// Kill check.
MSABI void s_ctxInit(uint8_t* ctx) { std::memset(ctx, 0, 0x18); }
MSABI uint8_t s_ctxByte(uint8_t* a) {
  if (a != g_hero) ERR;
  return W.ctxByte;
}
MSABI void s_dmgOut(uint8_t* p, uint8_t* ctx, uint8_t* target) {
  if (get<void*>(ctx, 0) != (W.stash ? (void*)g_stash : nullptr) || get<void*>(ctx, 8) != g_hero) ERR;
  Log(0x20, ctx[0x10], uint64_t(TargetOfActor(target)));
  LogPacketImage(p);
  put<uint32_t>(p, 0x288, W.resp);
  if (W.spec) g_store[p].model.SetCustom(kCdSpeculative, &W.specV, 4);
}
MSABI void s_dmgIn(uint8_t* p, uint8_t* target) {
  Log(0x21, uint64_t(TargetOfActor(target)));
  put<uint32_t>(p, 0x288, get<uint32_t>(p, 0x288) | W.resp2);
}
// Start callees.
MSABI void s_pickerStart(void* p, uint32_t m) {
  if (p != g_dummy[1]) ERR;
  Log(0x30, m);
}
MSABI void* s_ability(void* c, uint32_t m) {
  if (c != g_dummy[2]) ERR;
  Log(0x31, m);
  return W.ability ? g_ability : nullptr;
}
MSABI void s_abilityStart(void* a, uint32_t m) {
  if (a != g_ability) ERR;
  Log(0x32, m);
}
MSABI void s_ironArms(void* c, uint32_t a, uint8_t b) {
  if (c != g_dummy[3]) ERR;
  Log(0x33, a, b);
}
MSABI void s_megaVenom(void* c, uint32_t m) {
  if (c != g_dummy[4]) ERR;
  Log(0x34, m);
}
MSABI void s_rage(void* c) {
  if (c != g_rage) ERR;
  Log(0x35);
}
MSABI void s_comp54(void* c, uint32_t m) {
  if (c != g_comp54) ERR;
  Log(0x36, m);
}
MSABI void s_a8vf50(void* o, uint32_t v) {
  if (o != g_objA8) ERR;
  Log(0x37, v);
}
MSABI void s_sense(void* c) {
  if (c != g_sense) ERR;
  Log(0x38);
}
MSABI void s_userMove(void* u, uint32_t m) {
  if (u != g_user) ERR;
  Log(0x39, m);
}
MSABI void s_stealth(void* c, const uint8_t* list, uint32_t anim, uint8_t notTrav, uint8_t z) {
  if (c != g_dummy[6] || z) ERR;
  Log(0x3a, reinterpret_cast<uint64_t>(list), anim, notTrav);
}
MSABI void s_involved(void* m) {
  if (m != g_mgr) ERR;
  Log(0x3b);
}
MSABI uint8_t s_check105(void* c, uint8_t* a) {
  if (c != g_dummy[7]) ERR;
  Log(0x3c, uint64_t(TargetOfActor(a)));
  return W.check105;
}
MSABI int32_t s_jobCount(uint8_t* j) {
  for (int i = 0; i < kT; i++)
    if (j == g_jobComp[i]) return W.jobCount[i];
  ERR;
  return 0;
}
MSABI uint8_t s_b5090(void* a) {
  if (a != g_hero) ERR;
  return W.b5090;
}
MSABI void s_camStart(void* c, uint32_t m, uint8_t f) {
  if (c != g_dummy[8]) ERR;
  Log(0x3d, m, f);
}
MSABI uint8_t s_vf30(void* m) {
  if (m != g_mgr) ERR;
  return W.vf30;
}
MSABI uint8_t s_hud(void* c, int32_t k, uint32_t name, uint32_t t) {
  if (c != g_hudObj || k != 0xb) ERR;
  Log(0x3e, name, t);
  return 0;
}
MSABI uint32_t* s_handleGet(void* slot, uint32_t* out, uint32_t z) {
  if (slot != g_animComp + 0x70 || z) ERR;
  *out = W.anim;
  return out;
}
MSABI void* s_asset(void* reg, uint32_t h) {
  if (reg != ts::Oracle::get().exe.at(0xba9da60) || h != W.anim) ERR;
  g_assetWord = W.assetId;
  return W.asset ? &g_assetWord : nullptr;
}
MSABI void* s_animDmg(void* m, uint32_t id) {
  if (m != g_mgr) ERR;
  Log(0x3f, id);
  put<uint32_t>(g_animDmg, 0x1c, W.animDmgHandle);
  return g_animDmg;
}
MSABI void* s_addComp(uint8_t* a, void* cls, const uint8_t* init) {
  if (a != g_hero || cls != ts::Oracle::get().exe.at(0xb21e980)) ERR;
  Log(0x40, get<uint64_t>(init, 0), get<uint64_t>(init, 8));
  put<uint32_t>(g_webEv, 0x1c, W.webHandle);
  return g_webEv;
}
MSABI void s_tsClear(void* g, uint32_t ch) {
  if (g != ts::Oracle::get().exe.at(0x9f97420)) ERR;
  Log(0x41, ch);
}
MSABI void s_tsReset(void* g, uint32_t ch, uint8_t f) {
  if (g != ts::Oracle::get().exe.at(0x9f97420) || f > 1) ERR;
  Log(f ? 0x68 : 0x42, ch);
}
MSABI void s_finStat(uint32_t v) { Log(0x43, v); }
MSABI void s_tank(void* c, uint32_t l) {
  if (c != g_dummy[11]) ERR;
  Log(0x44, l);
}
MSABI void s_disable(void* o, uint32_t a, uint32_t b) {
  if (o != g_obj60) ERR;
  Log(0x45, a, b);
}
MSABI void s_invuln(void* c, uint8_t a, uint8_t b) {
  if (c != g_dummy[11]) ERR;
  Log(0x46, a, b);
}
MSABI void s_reactAbility(void* c, uint32_t n) {
  if (c != g_dummy[11]) ERR;
  Log(0x47, n);
}

// The hit window's callees.
MSABI void s_involvedEnd(void* m) {
  if (m != g_mgr) ERR;
  Log(0x50);
}
MSABI void s_stealthEnd(void* c, const uint8_t* targets, uint8_t kept) {
  if (c != g_dummy[6]) ERR;
  Log(0x51, uint64_t(get<uint32_t>(targets, 0)) | uint64_t(get<uint32_t>(targets, 4)) << 32,
      uint64_t(uint32_t(get<int32_t>(targets, 8))) | uint64_t(kept) << 40);
}
MSABI void s_pickerStamp(void* u) {
  if (u != g_user) ERR;
  Log(0x52);
}
MSABI void s_comp54End(void* c) {
  if (c != g_comp54) ERR;
  Log(0x53);
}
MSABI void s_userFinisher(void* u) {
  if (u != g_user) ERR;
  Log(0x54);
}
MSABI void s_rageHit(void* c) {
  if (c != g_rage) ERR;
  Log(0x55);
}
MSABI void s_hudWindow(void* c, int32_t k, float t) {
  if (c != g_hudObj || k != 0xb || __builtin_bit_cast(uint32_t, t) != 0xbf800000u) ERR;
  Log(0x56);
}
MSABI void s_tankEnd(void* c, uint32_t l) {
  if (c != g_dummy[11]) ERR;
  Log(0x57, l);
}
MSABI void s_enable(void* o, uint32_t a, uint32_t b) {
  if (o != g_obj60) ERR;
  Log(0x58, a, b);
}
MSABI void s_abilityEnd(void* c) {
  if (c != g_dummy[11]) ERR;
  Log(0x59);
}
MSABI void s_slottedHit(void*, uint32_t h) { Log(0x5a, h); }
MSABI void s_slottedVf90(void* c) {
  if (c != g_slot58) ERR;
  Log(0x5b);
}

// ---- the port's env ----
struct Env final : MeleeEnv {
  const uint8_t* MoveOf(uint32_t h) override { return static_cast<const uint8_t*>(s_move(&h)); }
  uint64_t Actor(uint32_t h) override { return reinterpret_cast<uint64_t>(s_handle(&h)); }
  const uint8_t* Transform(uint64_t a) override { return get<const uint8_t*>(reinterpret_cast<void*>(a), 0); }
  uint64_t HeroActor() override { return reinterpret_cast<uint64_t>(g_hero); }
  uint32_t HeroHandle() override { return kHero; }
  uint32_t ActorHandle(uint64_t a) override {
    const uint8_t* p = reinterpret_cast<const uint8_t*>(a);
    return uint32_t(get<uint16_t>(p, 8) & 0x7ff) << 20 | (get<uint32_t>(p, 0xc) & 0xfffff);
  }
  double GameTime() override { return ts::Oracle::get().exe.ref<double>(0xc10e6e0); }
  double Now() override { return ts::Oracle::get().exe.ref<double>(0xc10e6f8); }
  bool IsA(const void* o, uint32_t h) override { return s_isA(const_cast<void*>(o), h); }
  bool TargetIsBoss(uint64_t a) override {
    const int i = TargetOfActor(reinterpret_cast<void*>(a));
    return W.bossComp[i] && W.bossKind[i] == 10;
  }
  bool FinisherDamage(uint64_t a, float* amount) override {
    const int i = TargetOfActor(reinterpret_cast<void*>(a));
    if (!W.tracker[i]) return false;
    *amount = W.finDmg[i];
    return true;
  }
  bool FinisherReady(uint64_t a) override {
    const int i = TargetOfActor(reinterpret_cast<void*>(a));
    return W.tracker[i] && !(get<float>(g_tracker[i], 0x68) < 0.0f);  // comiss setbe: NaN counts
  }
  bool CombatCameraOn(uint32_t t) override { return s_camOn(g_hero, t); }
  bool HasWeb78() override { return W.web78; }
  bool Web1069900() override { return W.web; }
  const float* AirDamagePerk() override { return W.air ? reinterpret_cast<const float*>(g_airB + 8) : nullptr; }
  bool StormBringer(uint32_t* v) override {
    if (!W.storm) return false;
    *v = get<uint32_t>(g_stormB, 0x30);
    return true;
  }
  const float* EfficientPerk() override { return W.eff ? reinterpret_cast<const float*>(g_effB + 8) : nullptr; }
  const uint8_t* DamageModifier(uint32_t h) override { return static_cast<const uint8_t*>(s_comp(&h)); }
  uint32_t DamageModifierName() override { return ts::Oracle::get().exe.ref<uint32_t>(0xb1f0f7c); }
  uint8_t Hero36a5f00() override { return W.ctxByte; }
  void DamageOutgoing(DamagePacket& p, uint8_t ctx, uint64_t t) override {
    Log(0x20, ctx, uint64_t(TargetOfActor(reinterpret_cast<void*>(t))));
    LogPacketModel(p);
    p.responseFlags = W.resp;
    if (W.spec) p.SetCustom(kCdSpeculative, &W.specV, 4);
  }
  void DamageIncoming(DamagePacket& p, uint64_t t) override {
    Log(0x21, uint64_t(TargetOfActor(reinterpret_cast<void*>(t))));
    p.responseFlags |= W.resp2;
  }
  bool HasTrackingSense() override { return W.sense; }
  wamuser::HeroWAMUser& User() override { return *reinterpret_cast<wamuser::HeroWAMUser*>(g_userP); }
  float MoverContactTime() override { return get<float>(g_mover, 0x6dc); }
  void PickerStart(uint32_t m) override { Log(0x30, m); }
  bool SlottedAbility(uint32_t m, uint32_t* h) override {
    Log(0x31, m);
    if (!W.ability) return false;
    *h = W.abilityHandle;
    return true;
  }
  void SlottedAbilityStart(uint32_t m) override { Log(0x32, m); }
  bool HasIronArms() override { return W.c1d8; }
  void IronArmsStart() override { Log(0x33, 4, 1); }
  bool HasMegaVenomBlast() override { return W.c1b8; }
  void MegaVenomBlastStart(uint32_t m) override { Log(0x34, m); }
  bool HasRage() override { return W.c220; }
  void RageKillingBlowStart() override { Log(0x35); }
  void Comp54Start(uint32_t m) override { Log(0x36, m); }
  void CacheA8Vf50(uint32_t v) override { Log(0x37, v); }
  void TrackingSenseAttack() override { Log(0x38); }
  void PostCombatAction(const CombatActionEvent& e) override { LogEvent(0x25d32fce, kHero, kHero, 1, 1, EventWordsCombat(e)); }
  void PostStealthTakedown(uint32_t t) override {
    LogEvent(0x8ff2409b, kHero, kHero, 1, 0, {kPkDamager, kPkDamager, t});
  }
  void PostTraversalStrikeTakedown(uint32_t t, const Vec3& pos) override {
    LogEvent(0x40c30462, kHero, 0xffffffffu, 0, 1,
             {kPkDamager, kPkDamager, 7, 7, Bits(pos.x), Bits(pos.y), Bits(pos.z), t});
  }
  void UserMoveStarted(uint32_t m) override { Log(0x39, m); }
  void StealthTakedownStart(const uint8_t* list, uint32_t anim, bool notTrav) override {
    Log(0x3a, reinterpret_cast<uint64_t>(list), anim, notTrav);
  }
  void InvolvedAttackStart() override { Log(0x3b); }
  bool HasCombatTargets() override { return W.c108; }
  bool CombatTargets105dcd0(uint64_t a) override {
    Log(0x3c, uint64_t(TargetOfActor(reinterpret_cast<void*>(a))));
    return W.check105;
  }
  bool SkirmishCrowded(uint64_t a) override {
    const int i = TargetOfActor(reinterpret_cast<void*>(a));
    return W.skirm[i] && W.job[i] && W.jobComp[i] && W.jobCount[i] > 1;
  }
  bool Hero8b5090() override { return W.b5090; }
  void CombatCameraStart(uint32_t m, bool f) override { Log(0x3d, m, f); }
  bool ManagerVf30() override { return W.vf30; }
  void HudAttack(uint32_t n, uint32_t t) override { Log(0x3e, n, t); }
  bool HasHitReact(uint64_t a) override { return W.hitReact[TargetOfActor(reinterpret_cast<void*>(a))]; }
  void SendHit(uint64_t a, uint32_t damager, DamagePacket& p) override {
    Log(0x10, uint64_t(TargetOfActor(reinterpret_cast<void*>(a))), damager);
    LogPacketModel(p);
  }
  uint32_t CurrentAnim() override { return W.anim; }
  bool AnimAsset(uint32_t, uint32_t* id) override {
    if (!W.asset) return false;
    *id = W.assetId;
    return true;
  }
  uint32_t AnimDamageStart(uint32_t id) override {
    Log(0x3f, id);
    return W.animDmgHandle;
  }
  uint32_t WebLineEvents(const uint32_t* t, int32_t n) override {
    Log(0x40, uint64_t(t[0]) | uint64_t(t[1]) << 32, uint64_t(uint32_t(n)) | 1ull << 56);
    return W.webHandle;
  }
  void TimeScaleClear(uint32_t ch) override { Log(0x41, ch); }
  void TimeScaleReset(uint32_t ch) override { Log(0x42, ch); }
  bool HasTimedStrikeTarget(uint64_t a) override { return W.timed[TargetOfActor(reinterpret_cast<void*>(a))]; }
  void FinisherStat() override { Log(0x43, 0x18); }
  void ReactTank(uint32_t l) override { Log(0x44, l); }
  void ReactTwitch(uint32_t n) override { put<uint32_t>(g_obj98P, 0x6c, n); }
  void DisableReacts() override { Log(0x45, 1, 2); }
  void ReactInvulnerable() override { Log(0x46, 1, 0); }
  void ReactAbility(uint32_t n) override { Log(0x47, n); }
  void InvolvedAttackEnd() override { Log(0x50); }
  void StealthTakedownEnd(const uint8_t* t, bool kept) override {
    Log(0x51, uint64_t(get<uint32_t>(t, 0)) | uint64_t(get<uint32_t>(t, 4)) << 32,
        uint64_t(uint32_t(get<int32_t>(t, 8))) | uint64_t(kept) << 40);
  }
  bool HasUser() override { return true; }
  void PickerHitStamp() override { Log(0x52); }
  void Comp54End() override { Log(0x53); }
  void UserFinisherHit() override { Log(0x54); }
  bool RageHit() override {
    if (W.c220 && (g_rage[0x90] & 1)) {
      Log(0x55);
      return true;
    }
    return false;
  }
  void HudHitWindow() override { Log(0x56); }
  void CombatCameraHoldEnd() override {
    if (W.camHold) Log(0x60, kHero, 4, 0x101);
  }
  void UserMoveEnd() override { Log(0x6c); }
  void Comp54MoveEnd() override { Log(0x61); }
  void CacheA8Vf58(uint32_t v) override { Log(0x62, v); }
  void TargetAttackEnd(uint64_t a, uint32_t move) override {
    Log(0x63, uint64_t(TargetOfActor(reinterpret_cast<const uint8_t*>(a))), uint64_t(kHero) | uint64_t(move) << 32);
  }
  void TraversalStrikeEnd() override { Log(0x64); }
  void UserFinisherEnd() override { Log(0x65); }
  void IronArmsEnd() override { Log(0x66, 4); }
  void MegaVenomBlastEnd() override { Log(0x67); }
  bool TimeScaleActive(uint32_t ch) override { return ch ? W.ts15 : W.ts0; }
  void TimeScaleSet(uint32_t ch) override { Log(0x68, ch); }
  void CombatCameraMoveEnd() override { Log(0x69); }
  void Comp68End() override { Log(0x6a, 1); }
  void RemoveComponent(uint32_t h) override { Log(0x6b, h); }
  void ReactTankEnd(uint32_t l) override { Log(0x57, l); }
  void EnableReacts() override { Log(0x58, 1, 2); }
  void ReactVulnerable() override { Log(0x46, 0, 0); }
  void ReactAbilityEnd() override { Log(0x59); }
  void SlottedAbilityHitEnd() override {
    if (!W.slot58 || !get<int32_t>(g_slot58, 0x60)) return;
    Log(0x5a, get<uint32_t>(g_slot58, 0x54));
    Log(0x5b);
    put<int32_t>(g_slot58, 0x60, 0);
  }
};

uint32_t RandomHandle(Rng& r) {
  const uint64_t k = r.next() % 8;
  return k < kT ? kHandles[k] : k == 4 ? 0 : k == 5 ? 0x5005 : kHandles[r.next() % kT];
}
uint32_t RandomMove(Rng& r) {
  const uint64_t k = r.next() % 10;
  return k < 8 ? kMoves[k % kM] : k == 8 ? 0 : 0x9999;
}
// A pointer word as the game stores it: absolute, or a negative self-relative offset (0x3098730).
void PutPtr(uint8_t* at, const void* target, Rng& r) {
  if (r.chance(50)) {
    put<const void*>(at, 0, target);
  } else {
    const int64_t off = reinterpret_cast<const uint8_t*>(target) - at;
    put<uint64_t>(at, 0, 0xffffffff00000000ull | uint32_t(int32_t(off)));
  }
}
void RandomStatus(uint8_t* list, Rng& r) {
  static const int32_t kTypes[] = {-1, 0, 1, 2, 7, 0x23, 0x2a};
  for (int i = 0; i < 4; i++) {
    uint8_t* s = list + 0x38 * i;
    for (int b = 0; b < 0x38; b++) s[b] = uint8_t(r.next());
    put<int32_t>(s, 0x28, r.chance(80) ? kTypes[r.next() % 7] : int32_t(r.next()));
    put<float>(s, 0x2c, r.chance(20) ? (r.chance(50) ? 0.0001f : 0.00011f) : r.f(50.0f));
    put<float>(s, 0x34, r.f(5.0f));
  }
}
void RandomDamageProps(uint8_t* dp, uint8_t* status, Rng& r) {
  put<const void*>(dp, kDpApplication, g_app);
  put<int32_t>(dp, kDpType, r.chance(70) ? int32_t(r.next() % 3) : int32_t(r.next() % 50));
  put<float>(dp, kDpAmount, r.f(100.0f));
  put<float>(dp, kDpBossAmount, r.chance(40) ? -1.0f : r.f(100.0f));
  put<int32_t>(dp, kDpKnockback, int32_t(r.next() % 11));
  put<float>(dp, kDpKnockbackAmount, r.f(20.0f));
  for (size_t o : {kDpKillsTarget, kDpNoIgnore, kDpPreventDeath, kDpIsAirTargeter, kDpAllowJustFrame})
    dp[o] = r.chance(60) ? 0 : r.chance(80) ? 1 : uint8_t(r.next());
  RandomStatus(status, r);
  PutPtr(dp + kDpStatus, status, r);
  put<uint32_t>(dp, kDpStatus + 8, r.chance(30) ? 0 : uint32_t(r.next() % 4));
}
void RandomMoves(Rng& r) {
  for (int k = 0; k < kM; k++) {
    uint8_t* m = g_move[k];
    uint8_t* d = g_def[k];
    for (auto& b : g_move[k]) b = uint8_t(r.next());
    for (auto& b : g_def[k]) b = uint8_t(r.next());
    for (auto& b : g_var[k]) b = uint8_t(r.next());
    put<uint32_t>(m, 0x60, RandomHandle(r));
    put<uint32_t>(m, 0x64, RandomHandle(r));
    put<int32_t>(m, 0x68, r.chance(90) ? int32_t(r.next() % 3) : r.chance(50) ? 3 : -1);
    put<const void*>(m, 0x90, d);
    put<const void*>(m, 0x98, g_var[k]);
    put<uint64_t>(m, 0xa0, r.chance(70) ? 0 : r.next());
    put<int32_t>(m, 0xac, r.chance(30) ? 5 : int32_t(r.next() % 8));
    uint64_t sel = 0;
    for (int bit : {0, 2, 3, 4, 10, 11, 12, 13, 14, 15, 19, 20, 23, 26, 32})
      if (r.chance(25)) sel |= 1ull << bit;
    put<uint64_t>(m, 0xd0, sel | (r.chance(10) ? r.next() : 0));
    m[0x1b8] = uint8_t(r.next());
    RandomDamageProps(m + 0x138, g_status[k][1][0], r);
    put<uint32_t>(d, 0x34, kNames[r.next() % (sizeof kNames / 4)]);
    put<const void*>(d, 0x258, g_hst);
    RandomDamageProps(d + 0x268, g_status[k][0][0], r);
    for (size_t o : {0x1f2, 0x310, 0x311, 0x312, 0x381, 0x451}) d[o] = r.chance(60) ? 0 : 1;
    for (auto& t : g_tank[k]) put<uint32_t>(t, 0, uint32_t(r.next() % 12));
    PutPtr(d + 0x318, g_tank[k], r);
    put<uint32_t>(d, 0x320, r.chance(40) ? 0 : uint32_t(r.next() % 5));
    put<uint32_t>(d, 0x33c, r.chance(50) ? 0 : uint32_t(r.next()));
  }
}
void RandomXf(uint8_t* x, Rng& r) {
  for (int i = 0; i < 0x80 / 4; i++) put<float>(x, 4 * i, r.chance(97) ? r.uni(-3.0f, 3.0f) : r.f(3.0f));
  put<float>(x, 0x30, r.uni(-50, 50));
  put<float>(x, 0x34, r.uni(-50, 50));
  put<float>(x, 0x38, r.uni(-50, 50));
  put<float>(x, 0x74, r.chance(80) ? r.uni(0.5f, 2.0f) : r.f(2.0f));
  if (r.chance(5)) put<float>(x, 0x30 + 4 * (r.next() % 3), r.f(10.0f));
}
void RandomWorld(Rng& r) {
  for (int i = 0; i < kT; i++) {
    W.exists[i] = r.chance(85), W.hasXf[i] = r.chance(85), W.bossComp[i] = r.chance(40), W.tracker[i] = r.chance(60);
    W.hitReact[i] = r.chance(80), W.skirm[i] = r.chance(50), W.job[i] = r.chance(70), W.jobComp[i] = r.chance(80);
    W.timed[i] = r.chance(50);
    W.bossKind[i] = r.chance(50) ? 10 : int32_t(r.next() % 12);
    W.jobCount[i] = int32_t(r.next() % 4);
    W.finDmg[i] = r.f(100.0f);
    W.camOn[i] = r.chance(20);
    put<void*>(g_tact[i], 0, W.hasXf[i] ? g_tXf[i] : nullptr);
    RandomXf(g_tXf[i], r);
    put<void*>(g_boss[i], 0, g_vtBoss);
    for (auto& b : g_tracker[i]) b = uint8_t(r.next());
    put<float>(g_tracker[i], 0x68, r.f(2.0f));
    put<void*>(g_skirm[i], 0x58, W.job[i] ? g_job[i] : nullptr);
    put<uint32_t>(g_job[i], 0x1c, kJobHandles[i]);
  }
  W.camOn[kT] = r.chance(20);
  W.heroXf = r.chance(90), W.web78 = r.chance(70), W.web = r.chance(50), W.air = r.chance(50), W.eff = r.chance(50);
  W.storm = r.chance(50), W.modifier = r.chance(60), W.hstPerch = r.chance(50), W.appIsA = r.chance(50);
  W.sense = r.chance(50), W.ability = r.chance(60), W.c1d8 = r.chance(70), W.c1b8 = r.chance(70);
  W.c220 = r.chance(70), W.c108 = r.chance(70), W.check105 = r.chance(30), W.b5090 = r.chance(50);
  W.vf30 = r.chance(50), W.asset = r.chance(70);
  W.camHold = r.chance(50), W.ts0 = r.chance(50), W.ts15 = r.chance(50);
  W.abilityHandle = uint32_t(r.next()), W.anim = uint32_t(r.next()), W.assetId = uint32_t(r.next());
  W.animDmgHandle = uint32_t(r.next()), W.webHandle = uint32_t(r.next());
  W.stash = r.chance(70), W.spec = r.chance(70), W.ctxByte = uint8_t(r.next() % 3);
  W.resp = r.chance(50) ? uint32_t(r.next() % 4) : uint32_t(r.next());
  W.resp2 = r.chance(70) ? 0 : 1u << (r.next() % 8);
  W.specV = r.chance(60) ? uint32_t(r.next() % 6) : uint32_t(r.next());
  static const uint32_t kModNames[] = {0x55aa1234, 0x376efb81, 0, 0x61293e48};
  W.modName = kModNames[r.next() % 4];
  const auto& e = ts::Oracle::get().exe;
  e.ref<uint32_t>(0xb1f0f7c) = W.modName;
  e.ref<double>(0xc10e6e0) = double(r.uni(0, 1000));
  e.ref<double>(0xc10e6f8) = double(r.uni(0, 1000));
  put<void*>(g_hero, 0, W.heroXf ? g_heroXf : nullptr);
  RandomXf(g_heroXf, r);
  put<uint64_t>(g_air, 8, reinterpret_cast<uint64_t>(g_airA) | (r.next() & 1));
  put<void*>(g_airA, 0x10, g_airB);
  put<float>(g_airB, 8, r.f(3.0f));
  put<uint64_t>(g_eff, 8, reinterpret_cast<uint64_t>(g_effA) | (r.next() & 1));
  put<void*>(g_effA, 0x10, g_effB);
  put<float>(g_effB, 8, r.f(30.0f));
  put<uint64_t>(g_storm, 8, reinterpret_cast<uint64_t>(g_stormA) | (r.next() & 1));
  put<void*>(g_stormA, 0x10, g_stormB);
  put<uint32_t>(g_stormB, 0x30, uint32_t(r.next()));
  for (auto& b : g_modifier) b = uint8_t(r.next());
  for (int o : {0x60, 0x64, 0x68}) put<int32_t>(g_modifier, o, r.chance(50) ? 0 : int32_t(r.next()));
  put<float>(g_modifier, 0x6c, r.chance(30) ? 1.0f : r.f(3.0f));
  put<float>(g_mover, 0x6dc, r.f(1.0f));
  // The hero cache.
  put<void*>(g_cache, 0x50, g_animComp);
  put<void*>(g_cache, 0x60, g_obj60);
  put<void*>(g_cache, 0x78, W.web78 ? g_dummy[0] : nullptr);
  put<void*>(g_cache, 0x90, g_dummy[11]);
  put<void*>(g_cache, 0x98, g_obj98);
  put<void*>(g_cache, 0xa8, g_objA8);
  put<void*>(g_cache, 0xf8, g_mover);
  put<void*>(g_cache, 0x108, W.c108 ? g_dummy[7] : nullptr);
  put<void*>(g_cache, 0x110, g_dummy[8]);
  put<void*>(g_cache, 0x180, g_dummy[2]);
  put<void*>(g_cache, 0x1a0, g_dummy[6]);
  put<void*>(g_cache, 0x1b8, W.c1b8 ? g_dummy[4] : nullptr);
  put<void*>(g_cache, 0x1d8, W.c1d8 ? g_dummy[3] : nullptr);
  put<void*>(g_cache, 0x1f0, g_user);
  put<void*>(g_cache, 0x208, g_dummy[1]);
  put<void*>(g_cache, 0x220, W.c220 ? g_rage : nullptr);
  put<void*>(g_cache, 0x300, g_hudObj);
  put<uint32_t>(g_ability, 0x1c, W.abilityHandle);
  for (auto& b : g_obj98) b = uint8_t(r.next());
}
void RandomUser(Rng& r) {
  for (auto& b : g_user) b = uint8_t(r.next());
  put<void*>(g_user, 0x10, g_hero);
  put<void*>(g_user, 0x58, g_cache);
  put<uint32_t>(g_user, 0x64, r.chance(80) ? kModHandle : uint32_t(r.next()));
  if (r.chance(50)) put<int32_t>(g_user, 0x68, 0);
}
// The move end's callees.
MSABI void* s_camLookup(void* c) {
  if (c != g_dummy[8]) ERR;
  return W.camHold ? g_camHold : nullptr;
}
MSABI void s_camHoldSend(void* c, const uint8_t* m) {
  if (c != g_camHold) ERR;
  Log(0x60, get<uint32_t>(m, 0), get<uint64_t>(m, 4), get<uint16_t>(m, 0xc));
}
MSABI void s_userMoveEnd(void* u) {
  if (u != g_user) ERR;
  Log(0x6c);
}
MSABI void s_comp54MoveEnd(void* c) {
  if (c != g_comp54) ERR;
  Log(0x61);
}
MSABI void s_a8vf58(void* o, uint32_t v) {
  if (o != g_objA8) ERR;
  Log(0x62, v);
}
MSABI void s_attackEnd(void* c, uint32_t hero, uint32_t move) {
  int t = -1;
  for (int i = 0; i < kT; i++)
    if (c == g_hitReact[i]) t = i;
  if (t < 0) ERR;
  Log(0x63, uint64_t(t), uint64_t(hero) | uint64_t(move) << 32);
}
MSABI void s_strikeEnd(void* c) {
  if (c != g_dummy[6]) ERR;
  Log(0x64);
}
MSABI void s_userFinEnd(void* u) {
  if (u != g_user) ERR;
  Log(0x65);
}
MSABI void s_ironEnd(void* c, uint32_t k) {
  if (c != g_dummy[3]) ERR;
  Log(0x66, k);
}
MSABI void s_venomEnd(void* c) {
  if (c != g_dummy[4]) ERR;
  Log(0x67);
}
MSABI uint8_t s_tsActive(void* g, uint32_t ch) {
  if (g != ts::Oracle::get().exe.at(0x9f97420) || (ch != 0 && ch != 0x15)) ERR;
  return ch ? W.ts15 : W.ts0;
}
MSABI void s_camMoveEnd(void* c) {
  if (c != g_dummy[8]) ERR;
  Log(0x69);
}
MSABI void s_comp68End(void* c, uint8_t f) {
  if (c != g_comp68) ERR;
  Log(0x6a, f);
}
MSABI uint64_t s_remove(uint32_t* h) {
  Log(0x6b, *h);
  *h = 0;
  return 0;
}

void RandomManager(Rng& r) {
  for (auto& b : g_mgr) b = uint8_t(r.next());
  put<void*>(g_mgr, 0, g_vtMgr);
  put<void*>(g_mgr, 0x10, g_hero);
  put<void*>(g_mgr, 0x48, g_cache);
  put<uint32_t>(g_mgr, 0x54, kComp54Handle);
  put<uint32_t>(g_mgr, 0x58, kSlotHandle);
  W.slot58 = r.chance(30);
  put<int32_t>(g_slot58, 0x60, r.chance(50) ? 0 : int32_t(r.next()));
  put<uint32_t>(g_slot58, 0x54, uint32_t(r.next()));
  g_rage[0x90] = uint8_t(r.next());
  put<uint32_t>(g_mgr, 0x118, RandomMove(r));
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ThreadSetup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"melee_oracle"};
  Rng r(7);
  const auto& e = o.exe;
  e.patch_jump(0xfbe2c0, (const void*)&s_move);
  e.patch_jump(0x28a8970, (const void*)&s_handle);
  e.patch_jump(0x29bea20, (const void*)&s_find);
  e.patch_jump(0x29bd860, (const void*)&s_find);
  e.patch_jump(0x29bd7b0, (const void*)&s_comp);
  e.patch_jump(0x29ba730, (const void*)&s_actorHandle);
  e.patch_jump(0xfc4440, (const void*)&s_finDmg);
  e.patch_jump(0x103a4d0, (const void*)&s_camOn);
  e.patch_jump(0x1069900, (const void*)&s_web);
  e.patch_jump(0x39ec800, (const void*)&s_pkCtor);
  e.patch_jump(0x39ef460, (const void*)&s_pkInit);
  e.patch_jump(0x39eed40, (const void*)&s_pkNop);
  e.patch_jump(0x39ec9b0, (const void*)&s_pkNop);
  e.patch_jump(0x39ed4b0, (const void*)&s_stAppend);
  e.patch_jump(0x39eef80, (const void*)&s_stGet);
  e.patch_jump(0x3425e70, (const void*)&s_cdSet);
  e.patch_jump(0x3426610, (const void*)&s_cdRead);
  e.patch_jump(0x3420840, (const void*)&s_cdAddName);
  e.patch_jump(0x3420ba0, (const void*)&s_cdHasName);
  e.patch_jump(0xbe0110, (const void*)&s_cdInstance);
  e.patch_jump(0x2ffddb0, (const void*)&s_vecSet);
  e.patch_jump(0x2a3eea0, (const void*)&s_event);
  e.patch_jump(0x69bdc0, (const void*)&s_sendHit);
  e.patch_jump(0x34092b0, (const void*)&s_ctxInit);
  e.patch_jump(0x36a5f00, (const void*)&s_ctxByte);
  e.patch_jump(0x3424ce0, (const void*)&s_dmgOut);
  e.patch_jump(0x3424a70, (const void*)&s_dmgIn);
  e.patch_jump(0xfca200, (const void*)&s_pickerStart);
  e.patch_jump(0x10ee5b0, (const void*)&s_ability);
  e.patch_jump(0xfffa40, (const void*)&s_abilityStart);
  e.patch_jump(0x10b46e0, (const void*)&s_ironArms);
  e.patch_jump(0x1156de0, (const void*)&s_megaVenom);
  e.patch_jump(0x10d09c0, (const void*)&s_rage);
  e.patch_jump(0xfac120, (const void*)&s_comp54);
  e.patch_jump(0x1013280, (const void*)&s_sense);
  e.patch_jump(0xfba4f0, (const void*)&s_userMove);
  e.patch_jump(0x10f87d0, (const void*)&s_stealth);
  e.patch_jump(0x10b96b0, (const void*)&s_involved);
  e.patch_jump(0x105dcd0, (const void*)&s_check105);
  e.patch_jump(0x700370, (const void*)&s_jobCount);
  e.patch_jump(0x8b5090, (const void*)&s_b5090);
  e.patch_jump(0x103a570, (const void*)&s_camStart);
  e.patch_jump(0xaa1c30, (const void*)&s_hud);
  e.patch_jump(0x28d2480, (const void*)&s_handleGet);
  e.patch_jump(0x28b6720, (const void*)&s_asset);
  e.patch_jump(0x10b6d60, (const void*)&s_animDmg);
  e.patch_jump(0x28a42c0, (const void*)&s_addComp);
  e.patch_jump(0x2daf240, (const void*)&s_tsClear);
  e.patch_jump(0x2db0240, (const void*)&s_tsReset);
  e.patch_jump(0x3610490, (const void*)&s_finStat);
  e.patch_jump(0xee6940, (const void*)&s_tank);
  e.patch_jump(0x34717c0, (const void*)&s_invuln);
  e.patch_jump(0xee69d0, (const void*)&s_reactAbility);
  e.patch_jump(0x10b6b60, (const void*)&s_involvedEnd);
  e.patch_jump(0x10f83c0, (const void*)&s_stealthEnd);
  e.patch_jump(0xfbaca0, (const void*)&s_pickerStamp);
  e.patch_jump(0xfac110, (const void*)&s_comp54End);
  e.patch_jump(0xfba930, (const void*)&s_userFinisher);
  e.patch_jump(0x10d0a70, (const void*)&s_rageHit);
  e.patch_jump(0xee5d60, (const void*)&s_tankEnd);
  e.patch_jump(0xee5df0, (const void*)&s_abilityEnd);
  e.patch_jump(0x10edb80, (const void*)&s_slottedHit);
  e.patch_jump(0x10395c0, (const void*)&s_camLookup);
  e.patch_jump(0x9c86b0, (const void*)&s_camHoldSend);
  e.patch_jump(0xfac0f0, (const void*)&s_comp54MoveEnd);
  e.patch_jump(0xfbabf0, (const void*)&s_userMoveEnd);
  e.patch_jump(0x69bd40, (const void*)&s_attackEnd);
  e.patch_jump(0x10f8770, (const void*)&s_strikeEnd);
  e.patch_jump(0xfba8e0, (const void*)&s_userFinEnd);
  e.patch_jump(0x10b4640, (const void*)&s_ironEnd);
  e.patch_jump(0x1156d40, (const void*)&s_venomEnd);
  e.patch_jump(0x2daf320, (const void*)&s_tsActive);
  e.patch_jump(0x103b000, (const void*)&s_camMoveEnd);
  e.patch_jump(0xf1c880, (const void*)&s_comp68End);
  e.patch_jump(0x29bd730, (const void*)&s_remove);
  g_vtSlot[0x90 / 8] = (void*)&s_slottedVf90;
  put<void*>(g_slot58, 0, g_vtSlot);
  put<void*>(g_slot58, 0x48, g_cache);
  g_vtBoss[0x328 / 8] = (void*)&s_bossKind;
  g_vtHst[0x40 / 8] = (void*)&s_isA;
  g_vtApp[0x40 / 8] = (void*)&s_isA;
  g_vtA8[0x50 / 8] = (void*)&s_a8vf50;
  g_vtA8[0x58 / 8] = (void*)&s_a8vf58;
  g_vt60[0x50 / 8] = (void*)&s_disable;
  g_vt60[0x58 / 8] = (void*)&s_enable;
  g_vtMgr[0x30 / 8] = (void*)&s_vf30;
  put<void*>(g_hst, 0, g_vtHst);
  put<void*>(g_app, 0, g_vtApp);
  put<void*>(g_objA8, 0, g_vtA8);
  put<void*>(g_obj60, 0, g_vt60);
  put<uint16_t>(g_hero, 8, 0x123);
  put<uint32_t>(g_hero, 0xc, 0x45678);
  put<uint16_t>(g_hero, 0x88, 0);
  for (int i = 0; i < kT; i++) {
    put<uint16_t>(g_tact[i], 8, uint16_t(kHandles[i] >> 20));
    put<uint32_t>(g_tact[i], 0xc, kHandles[i] & 0xfffff);
    put<uint16_t>(g_tact[i], 0x88, 0);
  }
  for (uint8_t* c : {g_sense, g_stash, g_comp54}) put<void*>(c, 0x10, g_hero);
  // The no-position static (0x378800 / 0x10b87a0) as the game's initializer leaves it; guard 0 below the epoch.
  e.ref<float>(0xac3cc60) = kNoPosition;
  e.ref<float>(0xac3cc64) = kNoPosition;
  e.ref<float>(0xac3cc68) = kNoPosition;
  e.ref<int32_t>(0xac3cc6c) = 0;
  e.ref<uint32_t>(0xc349cf0) = 0;
  o.fn<MSABI void (*)()>(0x294fa0)();  // the static initializer of the identity matrix 0xa019980 (rows 1-3)
  if (std::memcmp(e.at(0xb221b28), kNoTargetsCheck, 0x10) != 0) {
    std::fprintf(stderr, "0xb221b28 is not an empty list\n");
    return 1;
  }

  const auto oBuild = o.fn<MSABI void (*)(void*, uint32_t, int32_t, void*, uint8_t)>(0xfb8d00);
  const auto oKill = o.fn<MSABI uint8_t (*)(void*, uint32_t, void*)>(0xfbcc30);
  const auto oAction = o.fn<MSABI int32_t (*)(uint32_t)>(0x1459880);
  const auto oEvent = o.fn<MSABI uint8_t* (*)(void*, uint32_t, void*)>(0x145a420);
  const auto oSpecial = o.fn<MSABI uint8_t (*)(uint32_t)>(0x145a070);
  const auto oStart = o.fn<MSABI uint8_t (*)(void*, uint32_t, uint32_t)>(0x10b87a0);
  const auto oDeliver = o.fn<MSABI void (*)(void*)>(0x10b7ff0);
  const auto oHitStart = o.fn<MSABI void (*)(void*)>(0x10b85f0);
  const auto oHitEnd = o.fn<MSABI void (*)(void*)>(0x10b8180);
  const auto oEnd = o.fn<MSABI void (*)(void*)>(0x10b81f0);
  static void* vtHud[16];
  vtHud[0x58 / 8] = (void*)&s_hudWindow;
  put<void*>(g_hudObj, 0, vtHud);
  Env env;
  int sent = 0, kills = 0, started = 0, statusN = 0;
  auto run = [&](const char* what, int i, auto orig, auto port) {
    g_log.clear(), g_events.clear(), g_nev = 0;
    std::memcpy(g_userP, g_user, sizeof g_user);
    std::memcpy(g_mgrP, g_mgr, sizeof g_mgr);
    std::memcpy(g_obj98P, g_obj98, sizeof g_obj98);
    const uint64_t ro = orig();
    FlushEvents();
    const std::vector<uint64_t> want = g_log;
    g_log.clear();
    const uint64_t rp = port();
    k.eq_u32(uint32_t(rp), uint32_t(ro), what, uint64_t(i));
    if (g_log != want && g_debug-- > 0) {
      size_t d = 0;
      while (d < g_log.size() && d < want.size() && g_log[d] == want[d]) d++;
      std::fprintf(stderr, "%s case %d: word %zu differs (port %zu words, exe %zu)\n", what, i, d, g_log.size(),
                   want.size());
      for (size_t j = d >= 8 ? d - 8 : 0; j < d + 8; j++)
        std::fprintf(stderr, "  [%zu] port %llx exe %llx\n", j, j < g_log.size() ? (unsigned long long)g_log[j] : 0ull,
                     j < want.size() ? (unsigned long long)want[j] : 0ull);
    }
    k.eq_bytes({reinterpret_cast<const uint8_t*>(g_log.data()), g_log.size() * 8},
               {reinterpret_cast<const uint8_t*>(want.data()), want.size() * 8}, what, uint64_t(i));
    k.eq_bytes(g_userP, g_user, what, uint64_t(i));
    k.eq_bytes(g_mgrP, g_mgr, what, uint64_t(i));
    k.eq_bytes(g_obj98P, g_obj98, what, uint64_t(i));
    if (g_err) std::fprintf(stderr, "%s case %d: stub check at line %d\n", what, i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  };
  for (uint32_t name : kNames) k.eq_u32(SpecialActionName(name), oSpecial(name), "0x145a070", name);
  for (int i = 0; i < n; ++i) {
    RandomWorld(r);
    RandomMoves(r);
    RandomUser(r);
    RandomManager(r);
    k.eq_u32(SpecialActionName(uint32_t(r.next())), 0, "0x145a070 random", uint64_t(i));
    const uint32_t mh = RandomMove(r);
    const int32_t kind = r.chance(60) ? 2 : int32_t(r.next() % 5) - 1;
    const bool flag = r.chance(20);
    run("0xfb8d00", i,
        [&] {
          s_pkCtor(g_pk);
          s_pkInit(g_pk);
          oBuild(g_user, mh, kind, g_pk, flag);
          LogPacketImage(g_pk);
          statusN += int(g_store[g_pk].status.size());
          return uint64_t(0);
        },
        [&] {
          DamagePacket p;
          BuildDamagePacket(*reinterpret_cast<wamuser::HeroWAMUser*>(g_userP), mh, kind, p, flag, env);
          LogPacketModel(p);
          return uint64_t(0);
        });
    const int ti = int(r.next() % (kT + 1));
    void* ta = ti < kT ? (void*)g_tact[ti] : nullptr;
    run("0xfbcc30", i, [&] { return uint64_t(oKill(g_user, mh, ta)); },
        [&] {
          const bool kill = WouldKill(*reinterpret_cast<wamuser::HeroWAMUser*>(g_userP), mh,
                                      reinterpret_cast<uint64_t>(ta), env);
          kills += kill;
          return uint64_t(kill);
        });
    run("0x1459880", i, [&] { return uint64_t(uint32_t(oAction(mh))); },
        [&] { return uint64_t(uint32_t(CombatActionOf(mh, env))); });
    run("0x145a420", i,
        [&] {
          oEvent(g_hero, mh, ta);
          return uint64_t(0);
        },
        [&] {
          const CombatActionEvent ev = CombatAction(mh, reinterpret_cast<uint64_t>(ta), env);
          LogEvent(0x25d32fce, kHero, kHero, 1, 1, EventWordsCombat(ev));
          return uint64_t(0);
        });
    const uint32_t flags = uint32_t(r.next() % 8);
    run("0x10b87a0", i, [&] { return uint64_t(oStart(g_mgr, mh, flags)); },
        [&] {
          const bool ok = StartMove(*reinterpret_cast<MeleeManager*>(g_mgrP), mh, flags, env);
          started += ok;
          return uint64_t(ok);
        });
    sent += int(std::count(g_log.begin(), g_log.end(), 0x9000));
    RandomManager(r);
    put<uint8_t>(g_mgr, 0x140, uint8_t(r.next() & (r.chance(50) ? 0xf8 : 0xff)));
    run("0x10b85f0", i,
        [&] {
          oHitStart(g_mgr);
          return uint64_t(0);
        },
        [&] {
          HitWindowStart(*reinterpret_cast<MeleeManager*>(g_mgrP), env);
          return uint64_t(0);
        });
    const int32_t slot60 = get<int32_t>(g_slot58, 0x60);  // both sides start from the slotted ability's +0x60
    run("0x10b8180", i,
        [&] {
          oHitEnd(g_mgr);
          return uint64_t(0);
        },
        [&] {
          const int32_t after = get<int32_t>(g_slot58, 0x60);
          put<int32_t>(g_slot58, 0x60, slot60);
          HitWindowEnd(*reinterpret_cast<MeleeManager*>(g_mgrP), env);
          k.eq_u32(uint32_t(get<int32_t>(g_slot58, 0x60)), uint32_t(after), "0x10b8180 slotted +0x60", uint64_t(i));
          return uint64_t(0);
        });
    RandomManager(r);
    run("0x10b7ff0", i,
        [&] {
          oDeliver(g_mgr);
          return uint64_t(0);
        },
        [&] {
          DeliverDamage(*reinterpret_cast<MeleeManager*>(g_mgrP), env);
          return uint64_t(0);
        });
    RandomManager(r);
    put<uint32_t>(g_mgr, 0x68, kComp68Handle);
    if (r.chance(10)) put<uint32_t>(g_mgr, 0x118, 0);
    if (r.chance(30)) put<uint32_t>(g_mgr, 0x138, 0);
    const int32_t endSlot60 = get<int32_t>(g_slot58, 0x60);
    run("0x10b81f0", i,
        [&] {
          oEnd(g_mgr);
          return uint64_t(0);
        },
        [&] {
          const int32_t after = get<int32_t>(g_slot58, 0x60);
          put<int32_t>(g_slot58, 0x60, endSlot60);
          EndMove(*reinterpret_cast<MeleeManager*>(g_mgrP), env);
          k.eq_u32(uint32_t(get<int32_t>(g_slot58, 0x60)), uint32_t(after), "0x10b81f0 slotted +0x60", uint64_t(i));
          return uint64_t(0);
        });
  }
  std::fprintf(stderr, "%d cases: %d starts, %d packets logged by starts, %d kill checks true, %d status entries\n", n,
               started, sent, kills, statusN);
  return k.report();
}
