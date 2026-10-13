// Oracle test of BotReactMeleeWallFlopNodeDef's executor 0x4b9ab0 (msm2::bot::WallFlopNode, port/bot/wall_flop_node.cpp): the original function from
// Spider-Man2.exe beside the port, on random behaviors, slots, nodes and callee answers.
//  - The exe's own run: the params constructor 0x891ec0 (on TransitionData_InitBase 0x3674cd0). The other callees are stubs answering from the case, the
//    same answers for both sides, logging their calls and arguments; the state change is taken at once (0x30838d0 answers yes: the deferred list is not run).
//  - Compared: the result, the behavior's bytes, the logs (BotStateWallFlop's params as the state change gets them among them; the WallHitReactionTypeHeavy
//    object the exe builds on its stack is checked inside the 0x4aecf0 stub). Of the params the bytes the constructor leaves are not compared (+0x1d .. +0x20,
//    +0x23, +0x8c bits 2 .. 7, +0x8d .. +0x8f: the exe has what its stack held).
//  - Not covered: the deferred state change (0x30838d0 answers no), and a bot without the hit react component (the exe faults in 0x69ade0).
// Needs the game files. Usage: bot_wallflopnode_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/bot_react.h"
#include "msm2/wam_graph.h"
#include "oracle.h"

using namespace msm2;
#define MSABI __attribute__((ms_abi))

namespace {
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
template <class T> T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}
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
  float unit() { return float(next() >> 40) * (1.0f / 16777216.0f); }
  float range(float lo, float hi) { return lo + (hi - lo) * unit(); }
};
float bits(uint32_t b) {
  float f;
  std::memcpy(&f, &b, 4);
  return f;
}
// A value for the config's +0x5c / +0x60: the exact thresholds of vmaxss(x, 0) (both zeros, the values next to them, NaNs of either sign and payload,
// infinities), else a random one.
float Value(Rng& r) {
  const float k[] = {0.0f, -0.0f, 1e-30f, -1e-30f, bits(0x00000001), bits(0x80000001), bits(0x7fc00000), bits(0xffc00000), bits(0x7f800001), bits(0xff800001),
                     INFINITY, -INFINITY, 1.0f, -1.0f, 20.0f, 30.0f};
  return r.chance(70) ? k[r.next() % (sizeof k / sizeof k[0])] : r.range(-50.0f, 50.0f);
}
enum Id : uint32_t { kConfig = 1, kHandle, kMove, kSetState, kVf31, kValue, kSlot, kHeld, kSettled, kWall };

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t behavior[0x4c0] = {}, slot[0x2f0] = {}, node[0x150] = {}, cache[0x140] = {}, move[0x100] = {}, moveClass[0x30] = {};
  alignas(16) uint8_t obj8[0x40] = {}, hitReact[0x360] = {}, config[0x80] = {}, vt[0x140] = {}, classInfo[0x20] = {};
  bool hasMove = true, hasHitReact = true, isHitReact = true;
  uint64_t handle64 = 0, base0 = 0;
} c;
template <class T> void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  c.log[who].insert(c.log[who].end(), b, b + sizeof v);
}
uint64_t mixHandle(uint32_t h) { return c.handle64 ^ (uint64_t(h) * 0x9e3779b97f4a7c15ull); }
// 0: no hit react component, 1: the case's component, 2: something else.
uint8_t compState(const uint8_t* comp) { return comp == nullptr ? 0 : comp == c.hitReact ? 1 : 2; }
void b_config(int w, uint8_t comp) { val(w, uint32_t(kConfig)), val(w, comp); }
void b_u32(int w, uint32_t id, uint32_t v) { val(w, id), val(w, v); }
void b_call(int w, uint32_t id, bool behaviorOk, bool slotOk, uint32_t v) { val(w, id), val(w, uint8_t(behaviorOk)), val(w, uint8_t(slotOk)), val(w, v); }
// The params as the state change gets them: the bytes the constructor leaves cleared.
void b_setState(int w, const uint8_t* p) {
  uint8_t q[bot::kWallFlopParamsSize];
  std::memcpy(q, p, sizeof q);
  for (size_t off : {0x1d, 0x1e, 0x1f, 0x20, 0x23, 0x8d, 0x8e, 0x8f}) q[off] = 0;
  q[0x8c] &= 3;
  val(w, uint32_t(kSetState));
  c.log[w].insert(c.log[w].end(), q, q + sizeof q);
}
void b_value(int w, bool behavior34, uint8_t x) { val(w, uint32_t(kValue)), val(w, uint8_t(behavior34)), val(w, x); }
void b_wall(int w, bool behaviorOk, bool slotOk, bool objectOk, uint64_t a4, uint64_t a5, uint64_t a6, uint32_t f) {
  val(w, uint32_t(kWall)), val(w, uint8_t(behaviorOk)), val(w, uint8_t(slotOk)), val(w, uint8_t(objectOk)), val(w, a4), val(w, a5), val(w, a6), val(w, f);
}

// ---- the original's stubs ----
MSABI const uint8_t* s_component(const uint8_t* h) {
  if (h != c.obj8 + 0x1c) std::fprintf(stderr, "0x29bd7b0 of an unknown handle\n"), std::abort();
  return c.hasHitReact ? c.hitReact : nullptr;
}
MSABI uint8_t s_isA(void*, void*) { return c.isHitReact; }
MSABI const uint8_t* s_config(const uint8_t* comp) { return b_config(1, compState(comp)), c.config; }
MSABI uint64_t* s_handle64(uint64_t* out, const uint32_t* h) { return b_u32(1, kHandle, *h), *out = mixHandle(*h), out; }
MSABI const uint8_t* s_move(const uint32_t* h) { return b_u32(1, kMove, *h), c.hasMove ? c.move : nullptr; }
MSABI const uint8_t* s_classInfo() { return c.classInfo; }
MSABI uint8_t s_immediate() { return 1; }
MSABI void s_setState(void*, void*, const uint8_t* p) { b_setState(1, p); }
MSABI void v_vf31(void*, uint32_t a, uint32_t b) { val(1, uint32_t(kVf31)), val(1, a), val(1, b); }
MSABI void s_value(const uint8_t* v, uint8_t x) { b_value(1, v == c.behavior + 0x34, x); }
MSABI void s_slot(const uint8_t* b, const uint8_t* sl, uint32_t hit) { b_call(1, kSlot, b == c.behavior, sl == c.slot, hit); }
MSABI void s_held(const uint8_t* b, uint8_t v) { b_call(1, kHeld, b == c.behavior, true, v); }
MSABI void s_settled(const uint8_t* b, uint32_t x) { b_call(1, kSettled, b == c.behavior, true, x); }
MSABI void* s_self(void* self) { return self; }
// 0x4aecf0(behavior, slot, object, 0, 0, 0, 0.0): the object is the Heavy kind the executor built on its stack: its vtable, +0x8 .. +0x27 zero, +0x40 = 1.
MSABI void s_wall(const uint8_t* b, const uint8_t* sl, const uint8_t* obj, uint64_t a4, uint64_t a5, uint64_t a6, float f) {
  bool ok = obj != nullptr && get<uint64_t>(obj) == c.base0 + 0x531eb30 && obj[0x40] == 1;
  for (size_t off : {8, 0x10, 0x18, 0x20}) ok = ok && obj && get<uint64_t>(obj + off) == 0;
  uint32_t fb;
  std::memcpy(&fb, &f, 4);
  b_wall(1, b == c.behavior, sl == c.slot, ok, a4, a5, a6, fb);
}
MSABI const uint8_t* v_classInfo(void*) { return c.classInfo; }

struct Port final : bot::WallFlopNodeEnv {
  void ParamsInit(uint8_t* p) override { bot::WallFlopParamsInit(p); }
  const uint8_t* HitReactConfig() override {
    const bool has = get<const uint8_t*>(c.cache + 0xe8) && c.hasHitReact && c.isHitReact;
    return b_config(0, has ? 1 : 0), c.config;
  }
  uint64_t Handle(uint32_t h) override { return b_u32(0, kHandle, h), mixHandle(h); }
  const uint8_t* Move(uint32_t h) override { return b_u32(0, kMove, h), c.hasMove ? c.move : nullptr; }
  void SetState(const uint8_t* p) override { b_setState(0, p); }
  void Phase(uint8_t phase) override { val(0, uint32_t(kVf31)), val(0, uint32_t(0)), val(0, uint32_t(phase)), b_value(0, true, phase); }
  void Started(const uint8_t* sl, uint32_t hit) override { b_call(0, kSlot, true, sl == c.slot, hit); }
  void Held(uint8_t held) override { b_call(0, kHeld, true, true, held); }
  void Settled() override { b_call(0, kSettled, true, true, 0); }
  void WallReaction(const uint8_t* sl) override { b_wall(0, true, sl == c.slot, true, 0, 0, 0, 0); }
};

void Fill(Rng& r, uint8_t* p, size_t n) {
  for (size_t off = 0; off + 8 <= n; off += 8) put<uint64_t>(p + off, r.next());
}
uint8_t Flag(Rng& r) { return uint8_t(r.chance(50) ? 0 : r.chance(80) ? 1 : r.next()); }
}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return std::fprintf(stderr, "usage: bot_wallflopnode_oracle <recordings> <test set> [cases]\n"), 2;
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"bot_wallflopnode_oracle"};
  Rng r(61);
  c.base0 = reinterpret_cast<uint64_t>(o.exe.base);
  const struct {
    uint64_t rva;
    const void* stub;
  } patches[] = {
      {0x29bd7b0, (const void*)&s_component}, {0x29ba530, (const void*)&s_isA},     {0x69ade0, (const void*)&s_config},     {0x34d2ae0, (const void*)&s_handle64},
      {0xfbe2c0, (const void*)&s_move},       {0x3f6500, (const void*)&s_classInfo}, {0x30838d0, (const void*)&s_immediate}, {0x327c590, (const void*)&s_setState},
      {0x3676910, (const void*)&s_value},     {0x4b1810, (const void*)&s_slot},      {0x4b25a0, (const void*)&s_held},       {0x4b1350, (const void*)&s_settled},
      {0x18b1790, (const void*)&s_self},      {0x18b1890, (const void*)&s_self},     {0x4aecf0, (const void*)&s_wall}};
  for (const auto& p : patches) o.exe.patch_jump(p.rva, p.stub);
  auto o_node = o.fn<MSABI uint8_t (*)(uint8_t*, const uint8_t*, uint32_t, const uint8_t*)>(0x4b9ab0);
  static Port port;
  put<const void*>(c.vt + 9 * 8, (const void*)&v_classInfo), put<const void*>(c.vt + 31 * 8, (const void*)&v_vf31);
  put<const void*>(c.hitReact, c.vt);
  put<const void*>(c.move + 0x98, c.moveClass);
  put<uint32_t>(c.classInfo + 0xc, wam::Crc32Name("BotStateWallFlop"));  // the class info the constructor reads its crc from (0x3f6500, a stub)
  alignas(16) static uint8_t b0[sizeof c.behavior], bO[sizeof c.behavior];
  // The wall record (behavior +0x388): 1 and 3 run, the values next to them and all-ones do not.
  const uint32_t records[] = {0, 1, 2, 3, 4, 5, 7, 0x10001, 0x10003, 0x80000001, 0xffffffffu, 0xfffffffeu};
  uint64_t ran = 0, heavyRuns = 0, classFromMove = 0, classZero = 0;
  for (int i = 0; i < n; ++i) {
    Fill(r, c.behavior, sizeof c.behavior), Fill(r, c.slot, sizeof c.slot), Fill(r, c.node, sizeof c.node), Fill(r, c.moveClass, sizeof c.moveClass);
    put<const void*>(c.behavior, c.vt), put<const void*>(c.behavior + 8, c.cache), put<const void*>(c.slot, c.vt);
    put<uint32_t>(c.behavior + 0x388, r.chance(60) ? (r.chance(50) ? 1u : 3u) : r.chance(80) ? records[r.next() % (sizeof records / sizeof records[0])] : uint32_t(r.next()));
    c.node[0xa0] = Flag(r);
    put<uint32_t>(c.node + 0x8c, r.chance(35) ? 0 : uint32_t(r.next()));
    put<uint32_t>(c.moveClass + 0x24, r.chance(25) ? 0 : uint32_t(r.next()));
    put<float>(c.config + 0x5c, Value(r)), put<float>(c.config + 0x60, Value(r));
    c.hasMove = r.chance(75), c.hasHitReact = r.chance(85), c.isHitReact = r.chance(90);
    put<const void*>(c.cache + 0xe8, r.chance(85) ? c.obj8 : nullptr);
    put<const void*>(c.cache + 0x78, r.chance(50) ? c.obj8 : nullptr);
    c.handle64 = r.next();
    const uint32_t hit = uint32_t(r.next());
    std::memcpy(b0, c.behavior, sizeof b0);
    c.log[0].clear(), c.log[1].clear();
    const uint8_t rO = o_node(c.behavior, c.slot, hit, c.node);
    std::memcpy(bO, c.behavior, sizeof bO), std::memcpy(c.behavior, b0, sizeof b0);
    const bool rP = bot::WallFlopNode(c.behavior, c.slot, hit, c.node, port);
    k.eq_u32(rP, rO, "0x4b9ab0 result", i);
    k.eq_bytes({c.behavior, sizeof c.behavior}, {bO, sizeof bO}, "0x4b9ab0 behavior", i);
    k.eq_bytes({c.log[0].data(), c.log[0].size()}, {c.log[1].data(), c.log[1].size()}, "0x4b9ab0 calls and params", i);
    if (rO) ++ran, heavyRuns += c.node[0xa0] != 0, classZero += get<uint32_t>(c.node + 0x8c) == 0, classFromMove += get<uint32_t>(c.node + 0x8c) == 0 && c.hasMove;
  }
  std::fprintf(stderr, "%d cases, %llu ran (%llu with node +0xa0, %llu with class 0, %llu of those with a move)\n", n, (unsigned long long)ran,
               (unsigned long long)heavyRuns, (unsigned long long)classZero, (unsigned long long)classFromMove);
  return k.report();
}
