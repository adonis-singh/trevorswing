// Oracle test of BotReactSyncedNodeDef's start 0x4ba8e0 (port/bot/react_start.cpp, msm2::bot::SyncedStart): the original function from Spider-Man2.exe beside
// the port on random slots, node defs, moves, managers and callee answers. Every callee is a stub answering from the case, the same answers for both sides, and
// logs its call (the callee and what it was asked); compared are the logs, the result, the generic-react-on-fail byte and the BotStateSyncedHitReact params
// handed to the state change. The params' constructor 0x887a50 is a stub that fills the block from the case (so a field the start leaves alone is compared
// too); 0x30838d0 answers 1 (the state change is made at once, not through the deferred list). Not compared: the graph instance handle's release 0x2bc6d80.
// Needs the game files. Usage: bot_start_oracle <recordings> <test set> [cases]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/bot_react.h"
#include "oracle.h"

using namespace msm2;
#define MSABI __attribute__((ms_abi))

namespace {
struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  bool chance(int pct) { return int(next() % 100) < pct; }
};
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
template <class T> T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}

enum Id : uint32_t { kGuest = 1, kAction, kConnected, kUnsynced, kParams, kHandle, kMgrClass, kHasClass, kCustom, kMove, kSetState, kStarted, kWall };

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t behavior[0x200] = {}, owner[0x100] = {}, slot[0x2e8] = {}, node[0x100] = {}, manager[0xc00] = {}, actor[0x100] = {}, bot[0x40] = {};
  alignas(16) uint8_t move[0x200] = {}, def[0x300] = {}, graph[0x200] = {}, comp[0x40] = {}, instance[0x40] = {}, paramsInit[0x50] = {}, custom[0x28] = {};
  bool hasDamager = true, hasManager = true, guest = true, action = true, conn[2] = {}, hasBot = true, unsynced = false, hasClass = true, hasCustom = false, hasMove = true;
  uint32_t mgrClass = 0;
  uint64_t handle = 0, vtNone = 0, vtLight = 0;
} c;
template <class T> void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
}
void bytes(int who, const void* p, size_t n) { c.log[who].insert(c.log[who].end(), static_cast<const uint8_t*>(p), static_cast<const uint8_t*>(p) + n); }

// ---- the callees' answers, shared by the original's stubs (who 1) and the port's env (who 0) ----
bool b_guest(int w) { return val(w, uint32_t(kGuest)), c.guest; }
bool b_action(int w, uint32_t hash) { return val(w, uint32_t(kAction)), val(w, hash), c.action; }
bool b_connected(int w, int plug) { return val(w, uint32_t(kConnected)), val(w, plug), c.conn[plug]; }
bool b_unsynced(int w, uint32_t move) { return val(w, uint32_t(kUnsynced)), val(w, move), c.unsynced; }
void b_params(int w, uint8_t* p) { val(w, uint32_t(kParams)), std::memcpy(p, c.paramsInit, 0x4c); }
uint64_t b_handle(int w) { return val(w, uint32_t(kHandle)), c.handle; }
uint32_t b_mgrClass(int w) { return val(w, uint32_t(kMgrClass)), c.mgrClass; }
bool b_hasClass(int w, uint32_t cls) { return val(w, uint32_t(kHasClass)), val(w, cls), c.hasClass; }
bool b_custom(int w, uint32_t hash, uint32_t size, uint8_t* out) {
  val(w, uint32_t(kCustom)), val(w, hash), val(w, size);
  if (c.hasCustom) std::memcpy(out, c.custom, 0x28);
  return c.hasCustom;
}
const uint8_t* b_move(int w, uint32_t handle) { return val(w, uint32_t(kMove)), val(w, handle), c.hasMove ? c.move : nullptr; }
void b_setState(int w, const uint8_t* params) { val(w, uint32_t(kSetState)), bytes(w, params, 0x4c); }
void b_started(int w, uint32_t one, uint32_t hit, uint8_t b0) { val(w, uint32_t(kStarted)), val(w, one), val(w, hit), val(w, b0); }
void b_wall(int w, uint64_t c0, bool none) { val(w, uint32_t(kWall)), val(w, c0), val(w, none); }

// ---- the original's stubs ----
MSABI const uint8_t* s_resolve(const uint8_t* h) {  // 0x28a8970: the damager (slot +0x298) or the bot's actor (behavior +0x48)
  if (h == c.slot + 0x298) return c.hasDamager ? c.actor : nullptr;
  return c.bot;
}
MSABI const uint8_t* s_find(const void*, const void*) { return c.hasManager ? c.manager : nullptr; }
MSABI uint8_t s_guest(const void*, uint32_t, uint32_t) { return b_guest(1); }
MSABI uint8_t s_action(const void*, uint32_t hash) { return b_action(1, hash); }
MSABI const uint8_t* s_component(const void*) { return c.comp; }
MSABI const uint8_t* s_instance(const void*, void*) { return c.instance; }
MSABI uint32_t* s_entry(const void*, uint32_t* out, const uint8_t* plug) { return *out = plug == c.node + 0x60 ? 1u : 2u, out; }
MSABI uint64_t s_plugId(const uint32_t* entry) { return *entry; }
MSABI const uint8_t* s_graph(const void*) { return c.graph; }
MSABI uint32_t s_count(const void*, uint64_t id) { return b_connected(1, int(id) - 1) ? 3u : 0u; }
MSABI const uint8_t* s_botOf(const void*) { return c.hasBot ? c.bot : nullptr; }
MSABI uint8_t s_unsynced(const void*, uint32_t move, const void*) { return b_unsynced(1, move); }
MSABI void s_release(void*) {}
MSABI uint8_t* s_paramsCtor(uint8_t* p) { return b_params(1, p), p; }
MSABI uint64_t* s_handle(uint64_t* out, const void*) { return *out = b_handle(1), out; }
MSABI uint32_t s_mgrClass(const void*, uint32_t) { return b_mgrClass(1); }
MSABI uint8_t s_hasClass(const void*, uint32_t cls, uint8_t) { return b_hasClass(1, cls); }
MSABI uint8_t s_custom(uint8_t* out, uint32_t size, const void*, uint32_t hash) { return b_custom(1, hash, size, out); }
MSABI const uint8_t* s_moveOf(const uint32_t* handle) { return b_move(1, *handle); }
MSABI uint8_t s_now() { return 1; }
MSABI const void* s_class() { return nullptr; }
MSABI void s_setState(const void*, const void*, const uint8_t* params) { b_setState(1, params); }
MSABI void s_started(const void*, uint32_t one, const void*, uint32_t hit, uint8_t b0) { b_started(1, one, hit, b0); }
MSABI void s_typeCtor(void*) {}
MSABI void s_wall(const void*, const void*, uint64_t c0, const uint64_t* type, uint64_t, uint64_t, float) { b_wall(1, c0, *type == c.vtNone); }

struct Port final : bot::SyncedStartEnv {
  const uint8_t* DamagerManager(const uint8_t*) override { return c.hasDamager && c.hasManager ? c.manager : nullptr; }
  bool Guest(const uint8_t*) override { return b_guest(0); }
  bool ManagerAction(const uint8_t*, uint32_t hash) override { return b_action(0, hash); }
  bool Connected(const uint8_t* plug) override { return b_connected(0, plug == c.node + 0x60 ? 0 : 1); }
  bool Unsynced(uint32_t move, const uint8_t*) override { return c.hasBot && b_unsynced(0, move); }
  void ParamsInit(uint8_t* params) override { b_params(0, params); }
  uint64_t DamagerHandle(const uint8_t*) override { return b_handle(0); }
  uint32_t ManagerClass(const uint8_t*) override { return b_mgrClass(0); }
  bool HasClass(uint32_t cls) override { return b_hasClass(0, cls); }
  bool Custom(const uint8_t*, uint32_t hash, uint8_t* out, uint32_t size) override { return b_custom(0, hash, size, out); }
  const uint8_t* Move(uint32_t handle) override { return b_move(0, handle); }
  void SetState(const uint8_t* params) override { b_setState(0, params); }
  void Started(const uint8_t*, uint32_t hit, uint8_t b0) override { b_started(0, 1, hit, b0); }
  void WallReaction(const uint8_t*, uint64_t c0, bool none) override { b_wall(0, c0, none); }
};
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return std::fprintf(stderr, "usage: bot_start_oracle <recordings> <test set> [cases]\n"), 2;
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"bot_start_oracle"};
  Rng r(29);
  const struct {
    uint64_t rva;
    const void* stub;
  } patches[] = {{0x28a8970, (const void*)&s_resolve},  {0x29bd860, (const void*)&s_find},     {0x29bea20, (const void*)&s_find},     {0x36a0db0, (const void*)&s_guest},
                 {0x16ed4d0, (const void*)&s_action},   {0x29bd7b0, (const void*)&s_component}, {0x4aea40, (const void*)&s_instance},  {0x45b580, (const void*)&s_entry},
                 {0x2bc5e80, (const void*)&s_plugId},   {0x4c6e80, (const void*)&s_graph},      {0x3091c80, (const void*)&s_count},    {0x4b0400, (const void*)&s_botOf},
                 {0x69dae0, (const void*)&s_unsynced},  {0x2bc6d80, (const void*)&s_release},   {0x887a50, (const void*)&s_paramsCtor}, {0x34d2ae0, (const void*)&s_handle},
                 {0x369f1c0, (const void*)&s_mgrClass}, {0x3258070, (const void*)&s_hasClass},  {0x3426610, (const void*)&s_custom},   {0xfbe2c0, (const void*)&s_moveOf},
                 {0x30838d0, (const void*)&s_now},      {0x3f6410, (const void*)&s_class},      {0x327c590, (const void*)&s_setState}, {0x4b1a50, (const void*)&s_started},
                 {0x18b1540, (const void*)&s_typeCtor}, {0x18b1620, (const void*)&s_typeCtor},  {0x18b1570, (const void*)&s_typeCtor}, {0x18b16e0, (const void*)&s_typeCtor},
                 {0x4aecf0, (const void*)&s_wall}};
  for (const auto& p : patches) o.exe.patch_jump(p.rva, p.stub);
  // The type object's first word: lea rbx, [rip + ..] at 0x4bad33 (None) and 0x4bad8d (Light).
  c.vtNone = reinterpret_cast<uint64_t>(o.exe.base) + 0x4bad3a + o.exe.ref<int32_t>(0x4bad36);
  c.vtLight = reinterpret_cast<uint64_t>(o.exe.base) + 0x4bad94 + o.exe.ref<int32_t>(0x4bad90);
  k.eq_u32(c.vtNone != c.vtLight, 1, "the two wall reaction types differ", 0);
  auto o_start = o.fn<MSABI uint8_t (*)(void*, const void*, uint32_t, const void*, uint8_t*)>(0x4ba8e0);
  static Port port;
  put<const void*>(c.behavior + 8, c.owner);
  for (int i = 0; i < n; ++i) {
    for (size_t off = 0; off + 8 <= sizeof c.slot; off += 8) put<uint64_t>(c.slot + off, r.next());
    for (size_t off = 0; off + 8 <= sizeof c.node; off += 8) put<uint64_t>(c.node + off, r.next());
    for (size_t off = 0; off + 8 <= sizeof c.move; off += 8) put<uint64_t>(c.move + off, r.next());
    for (size_t off = 0; off + 8 <= sizeof c.def; off += 8) put<uint64_t>(c.def + off, r.next());
    for (size_t off = 0; off + 8 <= sizeof c.paramsInit; off += 8) put<uint64_t>(c.paramsInit + off, r.next());
    for (size_t off = 0; off + 8 <= sizeof c.custom; off += 8) put<uint64_t>(c.custom + off, r.next());
    put<const void*>(c.move + 0x90, c.def);
    // The fields the start branches on are zero or small more often than a random word is.
    for (size_t off : {size_t(0xb8), size_t(0xb9), size_t(0xba), size_t(0xb0)}) c.node[off] = r.chance(55) ? 0 : uint8_t(r.next());
    put<uint32_t>(c.node + 0xac, r.chance(40) ? 0 : uint32_t(r.next()));
    put<int32_t>(c.node + 0xb4, r.chance(85) ? int32_t(r.next() % 4) : int32_t(r.next()));
    for (size_t off : {size_t(0x1f2), size_t(0x2ca), size_t(0x2c8)}) c.def[off] = r.chance(55) ? 0 : uint8_t(r.next());
    for (size_t off : {size_t(0x19a), size_t(0x198)}) c.move[off] = r.chance(55) ? 0 : uint8_t(r.next());
    put<uint32_t>(c.custom, r.chance(80) ? uint32_t(r.next() % 5) : uint32_t(r.next()));
    put<int32_t>(c.manager + 0xbc0, r.chance(85) ? 1 : int32_t(r.next() % 4));
    put<uint16_t>(c.actor + 0x88, uint16_t(r.next() % 2));
    c.hasDamager = r.chance(95), c.hasManager = r.chance(95), c.guest = r.chance(92), c.action = r.chance(92);
    c.conn[0] = r.chance(30), c.conn[1] = r.chance(30), c.hasBot = r.chance(90), c.unsynced = r.chance(40), c.hasClass = r.chance(90);
    c.hasCustom = r.chance(40), c.hasMove = r.chance(85);
    c.mgrClass = uint32_t(r.next()), c.handle = r.next();
    const uint32_t hit = uint32_t(r.next());
    c.log[0].clear(), c.log[1].clear();
    uint8_t outO = uint8_t(r.next());
    const uint8_t retO = o_start(c.behavior, c.slot, hit, c.node, &outO);
    bool outP = false;
    const bool retP = bot::SyncedStart(c.slot, hit, c.node, &outP, port);
    k.eq_u32(retP, retO, "0x4ba8e0 result", i);
    k.eq_u32(outP, outO != 0, "0x4ba8e0 generic react on fail", i);
    k.eq_bytes({c.log[0].data(), c.log[0].size()}, {c.log[1].data(), c.log[1].size()}, "0x4ba8e0 calls and params", i);
  }
  std::fprintf(stderr, "%d cases\n", n);
  return k.report();
}
