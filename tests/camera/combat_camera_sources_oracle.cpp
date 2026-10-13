// Oracle for the source list's filler of Camera2::CombatCameraMover (port/camera/combat_camera.cpp: AddSource, FillSources): the exe's 0x9972e0 with
// its 0x992490 on a mover built here, against the port given the same actors as msm2::combatcam::SourceActor.
// Stubs, each answering from the case (all are lookups into the game's actors and components): the query's result 0x36ac620 and its entries'
// handles 0x36ae6f0, the handle lookups 0x29bd7b0 (the lock component +0x1010, the component +0xffc) and 0x28a8970 (an actor), the lock's target
// 0x9d8ab0, 0x34711b0 (a valid actor), 0x3f95b0 (in the air), the component lookups 0x29bd860 / 0x29bea20 (by the actor's +0x88, as the exe picks),
// 0x28a6d00 (on screen, for an actor without a BotOnScreenTracker), 0xfdd8a0 (the actor's word), 0x10d2f20 (the +0xffc component's record of an actor), the camera node 0x3346a20 and the next query's
// request 0x36a5f00 / 0x36a5fe0 / 0x36ad460, whose arguments are checked and whose handle the port's caller stores at +0xcd0.
//   combat_camera_sources_oracle [recordings dir] [test set] [cases]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "../melee/common.h"
#include "msm2/combat_camera.h"
#include "oracle.h"
#include "recording.h"

using namespace msm2::combatcam;
using namespace melee_test;

#define MSABI __attribute__((ms_abi))

namespace {

constexpr int kActors = 48;
alignas(16) uint8_t g_mover[2][kMoverSize], g_actor[kActors][0x100], g_plainComp[kActors][0x60], g_excluded[0x10], g_framing[kActors][0x20], g_other[kActors][0x20], g_record[kActors][0x140], g_lockComp[0x10], g_seenComp[0x10], g_node[0x20], g_hero[0x100];
uint64_t g_base, g_entries[kActors];
uint32_t g_nextQuery;
int g_err, g_errLine;
#define ERR (g_err++, g_errLine = __LINE__)

struct Case {
  uint32_t count, lockTarget, handle[kActors], word[kActors];
  uint8_t valid[kActors], exists[kActors], air[kActors], hasPlain[kActors], plain[kActors], excluded[kActors], hasFraming[kActors], hasOther[kActors], hasRecord[kActors], seenComp, node, nodeActor;
  uint32_t heroWord, heroMask;
} Z;

int ByHandle(uint32_t handle) {
  for (int i = 0; i < kActors; i++)
    if (Z.handle[i] == handle) return i;
  return -1;
}
int ByActor(const uint8_t* actor) {
  const ptrdiff_t i = (actor - g_actor[0]) / 0x100;
  return actor >= g_actor[0] && i < kActors ? int(i) : -1;
}
MSABI uint64_t* s_list(const uint8_t* handle, uint32_t* count) {  // 0x36ac620(the query's handle, &count)
  if (handle != g_mover[0] + 0xcd0) ERR;
  *count = Z.count;
  return g_entries;
}
MSABI void s_entry(const uint64_t* entry, uint32_t* out) {  // 0x36ae6f0: an entry's actor handle
  const ptrdiff_t i = entry - g_entries;
  if (i < 0 || i >= kActors) return (void)ERR;
  *out = Z.handle[i];
}
MSABI uint8_t* s_resolve(const uint8_t* handle) {  // 0x29bd7b0
  if (handle == g_mover[0] + 0x1010) return g_lockComp;
  if (handle == g_mover[0] + 0xffc) return Z.seenComp ? g_seenComp : nullptr;
  ERR;
  return nullptr;
}
MSABI void s_lockTarget(const uint8_t* comp, uint32_t* out) {  // 0x9d8ab0
  if (comp != g_lockComp) ERR;
  *out = Z.lockTarget;
}
MSABI uint8_t* s_actorOf(const uint32_t* handle) {  // 0x28a8970
  const int i = ByHandle(*handle);
  return i >= 0 && Z.exists[i] ? g_actor[i] : nullptr;
}
MSABI uint8_t s_valid(uint32_t handle) {  // 0x34711b0
  const int i = ByHandle(handle);
  return i >= 0 && Z.exists[i] && Z.valid[i];
}
MSABI uint8_t s_air(const uint8_t* actor) {  // 0x3f95b0
  const int i = ByActor(actor);
  if (i < 0) return ERR, 0;
  return Z.air[i];
}
uint8_t* Lookup(const uint8_t* at, const void* cls, size_t offset) {  // 0x29bd860 on an actor's +0x80, 0x29bea20 on its +0x58
  const uint64_t id = reinterpret_cast<uint64_t>(cls) - g_base;
  const int i = ByActor(at - offset);
  if (i < 0 || at != g_actor[i] + offset || (get<uint16_t>(g_actor[i], 0x88) != 0) != (offset == 0x80)) return ERR, nullptr;
  switch (id) {
    case 0xad96550: return Z.hasPlain[i] ? g_plainComp[i] : nullptr;
    case 0xad98d80: return Z.excluded[i] ? g_excluded : nullptr;
    case 0xae71e80: return Z.hasFraming[i] ? g_framing[i] : nullptr;
    case 0xb1f6500: return Z.hasOther[i] ? g_other[i] : nullptr;
    default: return ERR, nullptr;
  }
}
MSABI uint8_t* s_look80(const uint8_t* at, const void* cls) { return Lookup(at, cls, 0x80); }
MSABI uint8_t* s_look58(const uint8_t* at, const void* cls) { return Lookup(at, cls, 0x58); }
MSABI uint8_t s_plain(const uint8_t* actor) {  // 0x28a6d00
  const int i = ByActor(actor);
  if (i < 0 || Z.hasPlain[i]) return ERR, 0;
  return Z.plain[i];
}
MSABI uint32_t s_word(const uint8_t* actor) {  // 0xfdd8a0
  const int i = ByActor(actor);
  if (i < 0) return ERR, 0;
  return Z.word[i];
}
MSABI uint8_t* s_record(const uint8_t* comp, uint32_t id, int32_t minus) {  // 0x10d2f20(the +0xffc component, the actor's id, -1)
  if (comp != g_seenComp || minus != -1) return ERR, nullptr;
  for (int i = 0; i < kActors; i++)
    if (((uint32_t(get<uint16_t>(g_actor[i], 8)) & 0x7ffu) << 20 | (get<uint32_t>(g_actor[i], 0xc) & 0xfffffu)) == id) return Z.hasRecord[i] ? g_record[i] : nullptr;
  ERR;
  return nullptr;
}
MSABI uint8_t* s_node(const uint8_t* mover) {  // 0x3346a20
  if (mover != g_mover[0]) ERR;
  return Z.node ? g_node : nullptr;
}
MSABI uint32_t s_heroWord(const uint8_t* actor) {  // 0x36a5f00
  if (actor != g_hero) ERR;
  return Z.heroWord;
}
MSABI uint32_t s_heroMask(uint32_t word) {  // 0x36a5fe0
  if (word != Z.heroWord) ERR;
  return Z.heroMask;
}
MSABI uint32_t* s_query(const void* manager, uint32_t* out, uint32_t most, uint32_t mask, uint32_t two, uint8_t zero) {  // 0x36ad460
  if (reinterpret_cast<uint64_t>(manager) - g_base != 0xa34dc10 || most != 0x40 || mask != Z.heroMask || two != 2 || zero != 0) ERR;
  *out = g_nextQuery;
  return out;
}

SourceActor ActorOf(int i) {
  SourceActor a;
  a.actor = Z.handle[i], a.valid = Z.exists[i] && Z.valid[i], a.air = Z.air[i] != 0, a.onScreen = Z.hasPlain[i] ? g_plainComp[i][0x50] != 0 : Z.plain[i] != 0, a.excluded = Z.excluded[i] != 0;
  a.word = Z.word[i], a.framing = Z.hasFraming[i] ? get<uint32_t>(g_framing[i], 0x1c) : 0, a.other = Z.hasOther[i] ? get<uint32_t>(g_other[i], 0x1c) : 0;
  const uint8_t* r = g_record[i];
  a.seen = Z.seenComp && Z.hasRecord[i] && (r[0xb5] || r[0xd5] || r[0x115] || r[0x135] || r[0x75]);
  return a;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ThreadSetup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"combat_camera_sources_oracle"};
  Rng r(73);
  const auto& e = o.exe;
  g_base = e.base;
  e.patch_jump(0x36ac620, (const void*)&s_list);
  e.patch_jump(0x36ae6f0, (const void*)&s_entry);
  e.patch_jump(0x29bd7b0, (const void*)&s_resolve);
  e.patch_jump(0x9d8ab0, (const void*)&s_lockTarget);
  e.patch_jump(0x28a8970, (const void*)&s_actorOf);
  e.patch_jump(0x34711b0, (const void*)&s_valid);
  e.patch_jump(0x3f95b0, (const void*)&s_air);
  e.patch_jump(0x29bd860, (const void*)&s_look80);
  e.patch_jump(0x29bea20, (const void*)&s_look58);
  e.patch_jump(0x28a6d00, (const void*)&s_plain);
  e.patch_jump(0xfdd8a0, (const void*)&s_word);
  e.patch_jump(0x10d2f20, (const void*)&s_record);
  e.patch_jump(0x3346a20, (const void*)&s_node);
  e.patch_jump(0x36a5f00, (const void*)&s_heroWord);
  e.patch_jump(0x36a5fe0, (const void*)&s_heroMask);
  e.patch_jump(0x36ad460, (const void*)&s_query);
  const auto oFill = o.fn<MSABI void (*)(void*)>(0x9972e0);
  uint32_t& frameNumber = e.ref<uint32_t>(0xc10e6f4);
  int ran = 0, full = 0, lockAdded = 0, lockInList = 0, added = 0, seen = 0, excluded = 0, asked = 0;
  for (int i = 0; i < n; ++i) {
    uint8_t* m = g_mover[0];
    for (size_t at = 0; at < kMoverSize; at += 8) put<uint64_t>(m, at, r.next());
    for (size_t at = 0; at < sizeof Z; at++) reinterpret_cast<uint8_t*>(&Z)[at] = uint8_t(r.chance(50) ? 0 : r.chance(80) ? 1 : r.next());
    m[kSourcesOn] = uint8_t(r.chance(10) ? 0 : r.chance(85) ? 1 : r.next());
    frameNumber = uint32_t(r.next());
    g_nextQuery = uint32_t(r.next());
    Z.count = r.chance(10) ? 0 : r.chance(12) ? uint32_t(30 + r.next() % 11) : uint32_t(r.next() % (kActors - 1));  // 30 .. 40: round the 32 sources
    Z.heroWord = uint32_t(r.next()), Z.heroMask = uint32_t(r.next());
    Z.node = r.chance(90), Z.nodeActor = r.chance(90);
    put<uint64_t>(g_node, 0x10, Z.nodeActor ? reinterpret_cast<uint64_t>(g_hero) : 0);
    for (int a = 0; a < kActors; a++) {
      Z.handle[a] = uint32_t(0x1000 + a) | (uint32_t(r.next()) << 16);
      Z.exists[a] = r.chance(95), Z.valid[a] = r.chance(85), Z.excluded[a] = r.chance(12), Z.air[a] = r.chance(20), Z.word[a] = uint32_t(r.next());
      for (size_t at = 0; at < 0x60; at += 8) put<uint64_t>(g_plainComp[a], at, r.chance(50) ? 0 : r.next());
      for (size_t at = 0; at < 0x20; at += 8) put<uint64_t>(g_framing[a], at, r.next()), put<uint64_t>(g_other[a], at, r.next());
      for (size_t at = 0; at < 0x140; at += 8) put<uint64_t>(g_record[a], at, r.chance(70) ? 0 : r.next());
      if (r.chance(40)) g_record[a][0xb5] = g_record[a][0xd5] = g_record[a][0x115] = g_record[a][0x135] = g_record[a][0x75] = 0;
      if (r.chance(30)) { const size_t bytes[] = {0xb5, 0xd5, 0x115, 0x135, 0x75}; g_record[a][bytes[r.next() % 5]] = uint8_t(1 + r.next() % 255); }
      put<uint16_t>(g_actor[a], 0x88, uint16_t(r.chance(50) ? 0 : r.next())), put<uint16_t>(g_actor[a], 8, uint16_t(a)), put<uint32_t>(g_actor[a], 0xc, uint32_t(a) | (uint32_t(r.next()) << 20));
    }
    // The lock's target: an actor of the list, one outside it (the last, never listed), or none.
    const int lock = r.chance(35) && Z.count ? int(r.next() % Z.count) : r.chance(60) ? kActors - 1 : -1;
    Z.lockTarget = lock >= 0 ? Z.handle[lock] : uint32_t(r.chance(50) ? 0 : 0xdead0000u);
    std::memcpy(g_mover[1], m, kMoverSize);
    oFill(m);
    FillIn in;
    in.frame = frameNumber;
    std::vector<SourceActor> list;
    for (uint32_t a = 0; a < Z.count; a++) list.push_back(ActorOf(int(a)));
    in.list = list, in.lockTarget = Z.lockTarget;
    if (lock >= 0) in.lock = ActorOf(lock);
    const bool on = g_mover[1][kSourcesOn] != 0;
    FillSources(g_mover[1], in);
    if (on && Z.node && Z.nodeActor) put<uint32_t>(g_mover[1], kSourceQuery, g_nextQuery), ++asked;  // the caller's: the next query's handle
    const uint32_t sources = get<uint32_t>(m, kSourceCount);
    ran += on, full += on && sources == 32, added += on ? int(sources) : 0, lockInList += on && lock >= 0 && lock < int(Z.count), lockAdded += on && lock == kActors - 1 && sources && get<uint32_t>(m, kSources + 0x14 * size_t(sources - 1) + 8) == Z.lockTarget;
    excluded += on ? int(get<uint32_t>(m, kSourceWord)) - int(sources) : 0;
    for (uint32_t q = 0; on && q < sources; q++) seen += m[kSources + 0x14 * size_t(q) + 0x12] != 0;
    k.eq_bytes({g_mover[1], kMoverSize}, {m, kMoverSize}, "0x9972e0 mover", uint64_t(i));
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr, "0x9972e0: %d cases, the filler on in %d (32 sources after in %d; the next query asked in %d); %d sources listed, %d with the seen byte, %d counted and not listed; the lock's target in the list in %d, added after it in %d\n", n, ran, full, asked, added, seen,
               excluded, lockInList, lockAdded);
  return k.report();
}
