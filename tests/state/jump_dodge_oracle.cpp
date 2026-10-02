// Oracle test of the HeroStateJumpDodgeLocal driver overrides outside the air motion (port/state/jump_dodge.cpp) on
// random drivers, HeroDodgeJump entries, requests and callee answers. The originals run from Spider-Man2.exe with
// 0x12dee60 and the driver's vf70 0x12e3840 real; every other callee is a logging stub: the hero graph clock, State
// time, the base JumpLocal functions (OnEnter, OnExit, CheckTransitions, vf26, vf27, vf46), actor values, entities
// and their WAMTarget component, the HeroDodgeManager queries, the HeroTransitionManager vf26, 0xf3c940, the
// timescale manager and the HeroPointerCache components. Compares results, call logs, the driver bytes, the
// [cache+0x138] mark and the WAMTarget flag after each call. Needs the game files.
// Usage: state_jump_dodge_oracle [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_jump_dodge.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;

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
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
};

// No denormals: the game runs with flush-to-zero, so the values it computes never are.
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float val(Rng& r, float a, float b) { return r.chance(3) ? ext(r) : r.uni(a, b); }
Vec3 rvec(Rng& r, float m) { return {val(r, -m, m), val(r, -m, m), val(r, -m, m)}; }
uint8_t flag(Rng& r) { return r.chance(50) ? 0 : uint8_t(r.next() | 1); }

enum Call : uint32_t {
  kAnimTime, kTimeInState, kBaseCheck, kTmVf26, kJumpVf26, kJumpVf27, kAirControl, kLoadCfg, kActorValue,
  kJumpOnEnter, kDataOf, kCushionAdd, kParams, kEntity, k1e8Enter, k208Enter, k1e8Exit, k208Exit, k1a8Release,
  kTimescale, k178Exit, kCushionRemove, kJumpOnExit, k178Busy, kTypeTimed, kB8, kCount
};

struct Ctx {
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  float ans[kCount][2] = {};
  int ix[kCount] = {};
  bool baseCheck, tmVf26, jumpVf26, jumpVf27, airControl, b8, entityOk, compOk, busy178, typeTimed;
  const void* vt[0x50] = {};
  const void* tmVt[0x20] = {};
  const void* b8Vt[0xd0] = {};
  alignas(16) uint8_t tm[0x40] = {}, cache[0x300] = {}, g[0x200] = {}, b8Obj[0x10] = {}, c178[0x10] = {},
                      c1a8[0x10] = {}, c1e8[0x10] = {}, c208[0x10] = {}, c138[0x10010] = {}, mgr[0x10] = {},
                      params[0x140] = {}, entObj[0x90] = {}, comp[0x110] = {}, actorHolder[8] = {};
  alignas(16) Mat4 xf;
  alignas(16) DodgeJumpEntry entry;
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call k) {
  val(who, uint32_t(k));
  if (who) c.cnt[k]++;
}
float answer(Call k) { return c.ans[k][c.ix[k]++ & 1]; }
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}
bool cacheSet(uint32_t off) { return get<uint64_t>(c.cache + off) != 0; }
// The WAMTarget lookup: the component of the target entity (through its +0x80 or +0x58 list), none for the actor.
void* component(const uint8_t* list) {
  return c.compOk && list >= c.entObj && list < c.entObj + sizeof c.entObj ? c.comp : nullptr;
}

// ---- stubs (the original's callees) ----
MSABI float s_animTime(void*, int) { return call(1, kAnimTime), answer(kAnimTime); }
MSABI float s_timeInState(void*) { return call(1, kTimeInState), answer(kTimeInState); }
MSABI bool s_baseCheck(void*) { return call(1, kBaseCheck), c.baseCheck; }
MSABI bool s_tmVf26(void*) { return call(1, kTmVf26), c.tmVf26; }
MSABI bool s_jumpVf26(void*) { return call(1, kJumpVf26), c.jumpVf26; }
MSABI bool s_jumpVf27(void*) { return call(1, kJumpVf27), c.jumpVf27; }
MSABI bool s_airControl(void*) { return call(1, kAirControl), c.airControl; }
MSABI void s_loadCfg(void*) { call(1, kLoadCfg); }
MSABI float s_actorValue(void*, uint32_t hash, int) {
  call(1, kActorValue), val(1, hash);
  return answer(kActorValue);
}
MSABI void s_jumpOnEnter(void*, const void*) { call(1, kJumpOnEnter); }
MSABI void* s_dataOf(void*, uint8_t type) {
  call(1, kDataOf), val(1, type);
  return &c.entry;
}
MSABI void s_cushionAdd(void*) { call(1, kCushionAdd); }
MSABI void* s_params(void*) { return call(1, kParams), c.params; }
MSABI void* s_entity(const uint32_t* h) {
  call(1, kEntity), val(1, *h);
  return c.entityOk ? c.entObj : nullptr;
}
MSABI void* s_findComponent(uint8_t* list, void*) { return component(list); }
MSABI void s_1e8Enter(void*) { call(1, k1e8Enter); }
MSABI void s_208Enter(void*, uint8_t, int, int) { call(1, k208Enter); }
MSABI void s_1e8Exit(void*) { call(1, k1e8Exit); }
MSABI void s_208Exit(void*) { call(1, k208Exit); }
MSABI void s_1a8Release(void*, uint8_t one) { call(1, k1a8Release), val(1, one); }
MSABI void s_timescale(void*, int id) { call(1, kTimescale), val(1, id); }
MSABI void s_178Exit(void*) { call(1, k178Exit); }
MSABI void s_cushionRemove(void*) { call(1, kCushionRemove); }
MSABI void s_jumpOnExit(void*, void*, void*) { call(1, kJumpOnExit); }
MSABI bool s_178Busy(void*) { return call(1, k178Busy), c.busy178; }
MSABI bool s_typeTimed(uint32_t type) {
  call(1, kTypeTimed), val(1, type);
  return c.typeTimed;
}
MSABI bool s_b8(void*) { return call(1, kB8), c.b8; }

// ---- the port's side ----
struct Port final : JumpDodgeEnterCalls, JumpDodgeExitCalls, JumpDodgeCheckCalls, JumpDodgeTimeCalls,
                    JumpDodgeVf39Calls {
  uint32_t type = 0;
  const DodgeJumpEntry* DataOf(uint8_t t) override {
    call(0, kDataOf), val(0, t);
    return &c.entry;
  }
  void JumpOnEnter() override { call(0, kJumpOnEnter); }
  void AddCushion() override { call(0, kCushionAdd); }
  Vec3 Params128() override { return call(0, kParams), get<Vec3>(c.params + 0x128); }
  Vec3 Forward() override {
    const Mat4& m = *get<const Mat4*>(c.actorHolder);
    return {m.r[2].x, m.r[2].y, m.r[2].z};
  }
  void Cache1e8Enter() override { call(0, k1e8Enter); }
  void Cache208Enter() override { call(0, k208Enter); }
  void Cache138Mark() override { c.c138[0x1000c] |= 1; }
  void Cache1e8Exit() override {
    if (cacheSet(0x1e8)) call(0, k1e8Exit);
  }
  void Cache208Exit() override {
    if (cacheSet(0x208)) call(0, k208Exit);
  }
  void Cache138Unmark() override {
    if (cacheSet(0x138)) c.c138[0x1000c] &= 0xfe;
  }
  void Cache1a8Release() override {
    if (cacheSet(0x1a8)) call(0, k1a8Release), val(0, uint8_t(1));
  }
  uint64_t Entity(uint32_t h) override {
    call(0, kEntity), val(0, h);
    return c.entityOk ? (uint64_t)c.entObj : 0;
  }
  void TargetRelease(uint64_t e) override {
    const uint8_t* ent = reinterpret_cast<const uint8_t*>(e);
    auto* comp = static_cast<uint8_t*>(component(get<uint16_t>(ent + 0x88) ? ent + 0x80 : ent + 0x58));
    if (comp) put(comp + 0x108, get<uint32_t>(comp + 0x108) & ~0x100u);
  }
  void TimescaleEnd() override { call(0, kTimescale), val(0, 9); }
  void Cache178Exit() override {
    if (cacheSet(0x178)) call(0, k178Exit);
  }
  void RemoveCushion() override { call(0, kCushionRemove); }
  void JumpOnExit() override { call(0, kJumpOnExit); }
  float AnimTime() override { return call(0, kAnimTime), answer(kAnimTime); }
  bool TmVf26() override { return call(0, kTmVf26), c.tmVf26; }
  bool Cache178Busy() override { return call(0, k178Busy), c.busy178; }
  float TimeInState() override { return call(0, kTimeInState), answer(kTimeInState); }
  bool TypeTimed() override {
    call(0, kTypeTimed), val(0, type);
    return c.typeTimed;
  }
  void LoadEntityConfig() override { call(0, kLoadCfg); }
  float ActorValue(uint32_t hash) override {
    call(0, kActorValue), val(0, hash);
    return answer(kActorValue);
  }
};

const Mat4* g_default = nullptr;

void randomDriver(Rng& r, uint8_t* drv) {
  for (uint32_t off = 0; off < 0x3e0; off += 4) put(drv + off, val(r, -3, 3));
  put64(drv, c.vt);
  put64(drv + 0x10, c.actorHolder);
  put64(drv + 0x110, c.tm);
  put64(drv + 0x128, c.cache);
  put(drv + 0x354, uint32_t(r.next() % 0x40));
  for (uint32_t b : {0x360u, 0x36au, 0x3c0u}) drv[b] = flag(r);
  put(drv + 0x3a0, val(r, -0.5f, 2));
  put64(drv + 0x3b8, &c.entry);
}

void randomWorld(Rng& r, ts::Oracle& o) {
  c.entry = {};
  c.entry.faceDodgeDirection = flag(r);
  c.entry.requireJumpAnimToFinish = flag(r);
  c.entry.allowSpeedModificationUsingStick = flag(r);
  for (auto& a : c.ans)
    for (float& v : a) v = val(r, -0.5f, 2);
  c.baseCheck = r.chance(50), c.tmVf26 = r.chance(50), c.jumpVf26 = r.chance(50), c.jumpVf27 = r.chance(50);
  c.airControl = r.chance(50), c.b8 = r.chance(50), c.entityOk = r.chance(70), c.compOk = r.chance(70);
  c.busy178 = r.chance(30), c.typeTimed = r.chance(70);
  for (uint32_t off = 0; off < sizeof c.params; off += 4) put(c.params + off, val(r, -3, 3));
  put(c.entObj + 0x88, uint16_t(r.chance(50) ? 0 : r.next()));
  put(c.comp + 0x108, uint32_t(r.next()));
  c.c138[0x1000c] = uint8_t(r.next());
  c.xf.r[2] = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1), 0.0f};
  put64(c.actorHolder, r.chance(10) ? g_default : &c.xf);
  c.g[0xa0] = uint8_t(r.next()), c.g[0xa8] = uint8_t(r.next());
  for (uint32_t off : {0x178u, 0x1a8u, 0x1e8u, 0x208u, 0x138u}) {
    uint8_t* p = off == 0x178 ? c.c178 : off == 0x1a8 ? c.c1a8 : off == 0x1e8 ? c.c1e8 : off == 0x208 ? c.c208 : c.c138;
    put64(c.cache + off, r.chance(80) ? p : nullptr);
  }
  o.exe.ref<float>(0x99e7ab4) = r.chance(70) ? 0.4f : val(r, -1, 1);
}

// Answers equal to the thresholds they are compared against.
void tie(Rng& r, uint8_t* drv, float minTime) {
  if (r.chance(10)) c.ans[kTimeInState][0] = r.chance(50) ? 0.35f : 0.4f;
  if (r.chance(10)) c.ans[kTimeInState][0] = fmaxf(minTime + 0.1f, 0.5f);
  if (r.chance(10)) put(drv + 0x3a0, c.ans[kAnimTime][0]);
}

void rewind() {
  for (int& i : c.ix) i = 0;
}
void reset() {
  for (auto& l : c.log) l.clear();
  rewind();
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 1 ? std::atoi(argv[1]) : 100000;
  ts::Checker k{"state_jump_dodge_oracle"};
  Rng r(1);
  g_default = reinterpret_cast<const Mat4*>(o.exe.base + 0xa019980);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x28cc750, (const void*)&s_animTime},     {0x3673d70, (const void*)&s_timeInState},
      {0x12e8950, (const void*)&s_baseCheck},    {0x12e9dc0, (const void*)&s_jumpVf26},
      {0x12e9f30, (const void*)&s_jumpVf27},     {0x12ed210, (const void*)&s_airControl},
      {0x12eac20, (const void*)&s_loadCfg},      {0x3256ed0, (const void*)&s_actorValue},
      {0x12e82d0, (const void*)&s_jumpOnEnter},  {0x1086810, (const void*)&s_dataOf},
      {0xafa480, (const void*)&s_cushionAdd},    {0x1086c10, (const void*)&s_params},
      {0x28a8970, (const void*)&s_entity},       {0x29bd860, (const void*)&s_findComponent},
      {0x29bea20, (const void*)&s_findComponent}, {0xfb7150, (const void*)&s_1e8Enter},
      {0xfc6630, (const void*)&s_208Enter},      {0xfb6360, (const void*)&s_1e8Exit},
      {0xfc5da0, (const void*)&s_208Exit},       {0xf26f10, (const void*)&s_1a8Release},
      {0x2daf240, (const void*)&s_timescale},    {0x10b6c30, (const void*)&s_178Exit},
      {0xafa4a0, (const void*)&s_cushionRemove}, {0x12e8050, (const void*)&s_jumpOnExit},
      {0x10b7f30, (const void*)&s_178Busy},      {0xf3c940, (const void*)&s_typeTimed},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.vt[0x230 / 8] = reinterpret_cast<const void*>(o.exe.base + 0x12e3840);
  c.tmVt[0xd0 / 8] = (const void*)&s_tmVf26;
  put64(c.tm, c.tmVt);
  c.b8Vt[0x678 / 8] = (const void*)&s_b8;
  put64(c.b8Obj, c.b8Vt);
  put64(c.cache + 0x50, c.g);
  put64(c.cache + 0xb8, c.b8Obj);
  put64(c.cache + 0x168, c.mgr);
  const void* landLocal = reinterpret_cast<const void*>(o.exe.base + 0xb2466b0);

  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x12e1ff0);
  auto o_exit = o.fn<MSABI void (*)(void*, const void*, void*)>(0x12e21e0);
  auto o_vf12 = o.fn<MSABI bool (*)(void*)>(0x12e2300);
  auto o_vf25 = o.fn<MSABI bool (*)(void*)>(0x12e3410);
  auto o_vf26 = o.fn<MSABI bool (*)(void*)>(0x12e36f0);
  auto o_vf27 = o.fn<MSABI bool (*)(void*)>(0x12e3690);
  auto o_vf33 = o.fn<MSABI bool (*)(void*)>(0x12e3650);
  auto o_vf39 = o.fn<MSABI void (*)(void*)>(0x12e2360);
  auto o_vf46 = o.fn<MSABI bool (*)(void*)>(0x12e31a0);
  auto o_vf64 = o.fn<MSABI bool (*)(void*)>(0x12e3730);
  auto o_vf67 = o.fn<MSABI bool (*)(void*)>(0x12e3780);
  auto o_vf68 = o.fn<MSABI bool (*)(void*)>(0x12e37e0);

  enum Fn { kEnter, kExit, kVf12, kVf25, kVf26, kVf27, kVf33, kVf39, kVf46, kVf64, kVf67, kVf68, kFns };
  static const char* names[kFns] = {"OnEnter 0x12e1ff0", "OnExit 0x12e21e0", "vf12 0x12e2300", "vf25 0x12e3410",
                                    "vf26 0x12e36f0",    "vf27 0x12e3690",   "vf33 0x12e3650", "vf39 0x12e2360",
                                    "vf46 0x12e31a0",    "vf64 0x12e3730",   "vf67 0x12e3780", "vf68 0x12e37e0"};
  int trues[kFns] = {}, lands = 0;
  alignas(16) static uint8_t drv[0x3e0], drvP[0x3e0];
  static Port port;
  const HeroObj50& g = *reinterpret_cast<const HeroObj50*>(c.g);
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomWorld(r, o);
      randomDriver(r, drv);
      const float minTime = o.exe.ref<float>(0x99e7ab4);
      tie(r, drv, minTime);
      std::memcpy(drvP, drv, sizeof drv);
      port.type = get<uint32_t>(drvP + 0x354);
      AirMotionDriver& d = *reinterpret_cast<AirMotionDriver*>(drvP);
      JumpDodgeTail& t = *reinterpret_cast<JumpDodgeTail*>(drvP + 0x3a0);
      const uint8_t mark = c.c138[0x1000c];
      const uint32_t wam = get<uint32_t>(c.comp + 0x108);
      uint32_t got = 0, want = 0;
      reset();
      auto restoreWorld = [&](uint8_t& markWant, uint32_t& wamWant) {
        markWant = c.c138[0x1000c], wamWant = get<uint32_t>(c.comp + 0x108);
        c.c138[0x1000c] = mark, put(c.comp + 0x108, wam);
        rewind();
      };
      uint8_t markWant;
      uint32_t wamWant;
      switch (f) {
        case kEnter: {
          uint8_t req[0xa8];
          for (uint32_t off = 0; off < sizeof req; off += 4) put(req + off, val(r, -3, 3));
          put(req + 0x34, rvec(r, 1));
          req[0x91] = uint8_t(r.next());
          put(req + 0x9c, uint32_t(r.next()));
          req[0xa4] = uint8_t(r.next());
          put64(c.cache + 0x138, c.c138);
          o_enter(drv, req);
          restoreWorld(markWant, wamWant);
          JumpDodgeOnEnter(d, t, req, port);
          break;
        }
        case kExit: {
          const bool toLand = r.chance(30);
          lands += toLand;
          const void* next = toLand ? landLocal : c.mgr;
          o_exit(drv, next, nullptr);
          restoreWorld(markWant, wamWant);
          JumpDodgeOnExit(t, toLand, port);
          break;
        }
        case kVf12:
          want = o_vf12(drv);
          restoreWorld(markWant, wamWant);
          got = JumpDodgeVf12(t, port) || (call(0, kBaseCheck), c.baseCheck);
          break;
        case kVf25:
          want = o_vf25(drv);
          restoreWorld(markWant, wamWant);
          got = JumpDodgeVf25(t, port);
          break;
        case kVf26:
          want = o_vf26(drv);
          restoreWorld(markWant, wamWant);
          got = JumpDodgeVf26(t, g, [] { return call(0, kJumpVf26), c.jumpVf26; });
          break;
        case kVf27:
          want = o_vf27(drv);
          restoreWorld(markWant, wamWant);
          call(0, kAnimTime);  // the original's unused clip-time query
          got = JumpDodgeVf27(g, [] { return call(0, kJumpVf27), c.jumpVf27; });
          break;
        case kVf33:
          want = o_vf33(drv);
          restoreWorld(markWant, wamWant);
          got = JumpDodgeVf33(drvP[0x36a], [] { return call(0, kB8), c.b8; });
          break;
        case kVf39:
          o_vf39(drv);
          restoreWorld(markWant, wamWant);
          JumpDodgeVf39(t, drvP[0x360], port);
          break;
        case kVf46:
          want = o_vf46(drv);
          restoreWorld(markWant, wamWant);
          got = JumpDodgeVf46(t, [] { return call(0, kAirControl), c.airControl; });
          break;
        case kVf64:
          want = o_vf64(drv);
          restoreWorld(markWant, wamWant);
          got = JumpDodgeVf64(port);
          break;
        case kVf67:
        case kVf68:
          want = (f == kVf67 ? o_vf67 : o_vf68)(drv);
          restoreWorld(markWant, wamWant);
          got = JumpDodgeVf67(minTime, port);
          break;
      }
      k.eq_u32(got, want, names[f], i);
      k.eq_bytes(c.log[0], c.log[1], names[f], i);
      k.eq_bytes({drvP, sizeof drvP}, {drv, sizeof drv}, names[f], i);
      k.eq_u32(c.c138[0x1000c], markWant, names[f], i);
      k.eq_u32(get<uint32_t>(c.comp + 0x108), wamWant, names[f], i);
      trues[f] += want;
    }
  }
  for (int f = 0; f < kFns; ++f) std::fprintf(stderr, "%-18s %d cases, %d true\n", names[f], n, trues[f]);
  std::fprintf(stderr, "calls: %d entity lookups, %d exits to JumpDodgeLand\n", c.cnt[kEntity], lands);
  return k.report();
}
