// Oracle test of the HeroStateJumpDismount overrides (port/state/jump_dismount.cpp: processor OnEnter and OnExit,
// driver OnEnter, OnExit and vf64) on random states, requests, entities and callee answers. The originals run from
// Spider-Man2.exe with 0x113a470 real; every other callee is a logging stub. Compares call logs, results, the
// processor/driver bytes and HeroTransitionManager +0x9c. Needs the game files.
// Usage: state_jump_dismount_oracle [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_jump_dismount.h"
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

enum Call : uint32_t {
  kHandle, kEntity, kSetVar, kJumpOnEnter, kSetRate, kC1f0Enter, kJumpOnExit, kC1f0Exit, kLockAdd, kLockRelease,
  kBusy, kTime, kVf28, kCount
};

struct Ctx {
  std::vector<uint8_t> log[2];
  int cnt[kCount] = {};
  bool entityOk, busy;
  uint32_t handle;
  float time, vf28;
  const void* macroVt[0x10] = {};
  const void* compVt[0x20] = {};
  alignas(16) uint8_t cache[0x300] = {}, actor[0x80] = {}, macro[8] = {}, c1f0[8] = {}, c178[8] = {},
                      holder[0x90] = {}, comp[8] = {}, tm[0x100] = {};
  alignas(16) GraphStateEntity entity;
  const uint8_t* base = nullptr;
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
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}
template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}

// ---- stubs (the original's callees) ----
MSABI uint32_t* s_handle(void* at, uint32_t* out, int) {
  call(1, kHandle), val(1, uint8_t(at == c.actor + 0x70));
  *out = c.handle;
  return out;
}
MSABI void* s_entity(void* reg, uint32_t h) {
  call(1, kEntity), val(1, uint8_t(reg == c.base + 0xba9da60)), val(1, h);
  return c.entityOk ? &c.entity : nullptr;
}
MSABI void s_setVar(void* g, uint32_t hash, float v) { call(1, kSetVar), val(1, uint8_t(g == c.actor)), val(1, hash), val(1, v); }
MSABI void s_jumpOnEnter(void*, const void*) { call(1, kJumpOnEnter); }
MSABI void s_setRate(void* g, float r, int z) { call(1, kSetRate), val(1, uint8_t(g == c.actor)), val(1, r), val(1, z); }
MSABI void s_c1f0Enter(void* o) { call(1, kC1f0Enter), val(1, uint8_t(o == c.c1f0)); }
MSABI void s_jumpOnExit(void*, const void*) { call(1, kJumpOnExit); }
MSABI void s_c1f0Exit(void* o) { call(1, kC1f0Exit), val(1, uint8_t(o == c.c1f0)); }
MSABI void s_lockAdd(void*, uint32_t id, uint32_t kind, float v) { call(1, kLockAdd), val(1, id), val(1, kind), val(1, v); }
MSABI void s_lockRelease(void*, uint32_t id, uint32_t kind) { call(1, kLockRelease), val(1, id), val(1, kind); }
MSABI bool s_busy(void* o) { return call(1, kBusy), val(1, uint8_t(o == c.c178)), c.busy; }
MSABI float s_time(void*) { return call(1, kTime), c.time; }
MSABI void* s_findComp(void*, const void* cls) { return cls == c.base + 0xb245e90 ? c.comp : nullptr; }
MSABI float s_vf28(void* o) { return call(1, kVf28), val(1, uint8_t(o == c.comp)), c.vf28; }

// ---- the port's side ----
struct ProcPort final : JumpDismountProcCalls {
  const GraphStateEntity* Entity() override {
    call(0, kHandle), val(0, uint8_t(1));
    call(0, kEntity), val(0, uint8_t(1)), val(0, c.handle);
    return c.entityOk ? &c.entity : nullptr;
  }
  double FrameDt() override { return *reinterpret_cast<const double*>(c.base + 0xc10e6e8); }
  void SetVar(uint32_t hash, float v) override { call(0, kSetVar), val(0, uint8_t(1)), val(0, hash), val(0, v); }
  void JumpOnEnter() override { call(0, kJumpOnEnter); }
  void SetRate(float r) override { call(0, kSetRate), val(0, uint8_t(1)), val(0, r), val(0, 0); }
  void Cache1f0Enter() override { call(0, kC1f0Enter), val(0, uint8_t(get<void*>(c.cache + 0x1f0) == c.c1f0)); }
  void JumpOnExit() override { call(0, kJumpOnExit); }
  bool HasCache1f0() override { return get<void*>(c.cache + 0x1f0) != nullptr; }
  void Cache1f0Exit() override { call(0, kC1f0Exit), val(0, uint8_t(1)); }
};

struct DriverPort final : JumpDismountDriverCalls, JumpDismountVf64Calls {
  void JumpOnEnter() override { call(0, kJumpOnEnter); }
  void LockAdd(uint32_t index, int32_t set, float time) override { call(0, kLockAdd), val(0, index), val(0, uint32_t(set)), val(0, time); }
  void JumpOnExit() override { call(0, kJumpOnExit); }
  bool HasLock() override { return get<void*>(c.cache + 0x60) != nullptr; }
  void LockRelease(uint32_t index, int32_t set) override { call(0, kLockRelease), val(0, index), val(0, uint32_t(set)); }
  bool Cache178Busy() override { return call(0, kBusy), val(0, uint8_t(1)), c.busy; }
  float TimeInState() override { return call(0, kTime), c.time; }
  float ProcessorVf28() override { return call(0, kVf28), val(0, uint8_t(1)), c.vf28; }
};

void randomWorld(Rng& r, ts::Oracle& o) {
  c.entityOk = r.chance(70), c.busy = r.chance(20);
  c.handle = uint32_t(r.next());
  c.entity.f3f4 = val(r, -0.5f, 2), c.entity.f400 = val(r, -1, 3), c.entity.f404 = val(r, -0.5f, 2);
  c.time = r.chance(10) ? 0.35f : val(r, 0, 1);
  c.vf28 = r.chance(10) ? 0.1f : val(r, -1, 2);
  const double fv = r.chance(10) ? 0.01 : r.chance(10) ? double(ext(r)) : double(r.uni(-0.02f, 0.1f));
  o.exe.ref<double>(0xc10e6e8) = fv;
  o.exe.ref<float>(0x99e7aac) = val(r, 0, 1);
  put(c.cache + 0x50, (void*)c.actor);
  put(c.cache + 0x60, r.chance(85) ? (void*)c.macro : nullptr);
  put(c.cache + 0x178, (void*)c.c178);
  put(c.cache + 0x1f0, r.chance(80) ? (void*)c.c1f0 : nullptr);
  put(c.holder + 0x88, uint16_t(r.chance(50) ? 0 : r.next()));
  for (uint32_t off = 0; off < sizeof c.tm; off += 4) put(c.tm + off, val(r, -3, 3));
}

void randomState(Rng& r, uint8_t* p, size_t n, uint32_t cacheAt) {
  for (uint32_t off = 0; off < n; off += 4) put(p + off, val(r, -3, 3));
  put(p + 0x10, (void*)c.holder);
  put(p + cacheAt, (void*)c.cache);
  put(p + 0x110, (void*)c.tm);
}

void reset() {
  for (auto& l : c.log) l.clear();
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 1 ? std::atoi(argv[1]) : 100000;
  ts::Checker k{"state_jump_dismount_oracle"};
  Rng r(1);
  c.base = &o.exe.ref<uint8_t>(0);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x28d2480, (const void*)&s_handle},     {0x28b6720, (const void*)&s_entity},
      {0x28cebc0, (const void*)&s_setVar},     {0x12db620, (const void*)&s_jumpOnEnter},
      {0x28ce590, (const void*)&s_setRate},    {0xfbad30, (const void*)&s_c1f0Enter},
      {0x12dc930, (const void*)&s_jumpOnExit}, {0xfbad50, (const void*)&s_c1f0Exit},
      {0x12e82d0, (const void*)&s_jumpOnEnter}, {0x12e8050, (const void*)&s_jumpOnExit},
      {0x10b7f30, (const void*)&s_busy},       {0x3673d70, (const void*)&s_time},
      {0x29bd860, (const void*)&s_findComp},   {0x29bea20, (const void*)&s_findComp},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  c.macroVt[10] = (const void*)&s_lockAdd;
  c.macroVt[11] = (const void*)&s_lockRelease;
  put(c.macro, (const void*)c.macroVt);
  c.compVt[0xe0 / 8] = (const void*)&s_vf28;
  put(c.comp, (const void*)c.compVt);

  auto o_pEnter = o.fn<MSABI void (*)(void*, const void*)>(0x12dff40);
  auto o_pExit = o.fn<MSABI void (*)(void*, const void*)>(0x12e0070);
  auto o_dEnter = o.fn<MSABI void (*)(void*, const void*)>(0x12e02e0);
  auto o_dExit = o.fn<MSABI void (*)(void*, const void*)>(0x12e0360);
  auto o_vf64 = o.fn<MSABI bool (*)(void*)>(0x12e03e0);

  enum Fn { kPEnter, kPExit, kDEnter, kDExit, kVf64, kFns };
  static const char* names[kFns] = {"proc OnEnter 0x12dff40", "proc OnExit 0x12e0070", "OnEnter 0x12e02e0",
                                    "OnExit 0x12e0360", "vf64 0x12e03e0"};
  constexpr size_t kProc = 0x498, kDrv = 0x3a8;
  alignas(16) static uint8_t st[kProc], stP[kProc], tm0[sizeof c.tm], tmWant[sizeof c.tm];
  static ProcPort pport;
  static DriverPort dport;
  int rates = 0;
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomWorld(r, o);
      const bool proc = f == kPEnter || f == kPExit;
      const size_t sz = proc ? kProc : kDrv;
      randomState(r, st, sz, proc ? 0xf0 : 0x128);
      if (f == kDExit && r.chance(50)) st[0x3a4] = 0;
      std::memcpy(stP, st, sz);
      std::memcpy(tm0, c.tm, sizeof c.tm);
      reset();
      auto rewind = [&] {
        std::memcpy(tmWant, c.tm, sizeof c.tm);
        std::memcpy(c.tm, tm0, sizeof c.tm);
      };
      JumpDismountTail& t = *reinterpret_cast<JumpDismountTail*>(stP + 0x3a0);
      switch (f) {
        case kPEnter: {
          alignas(16) FallData req;
          auto* q = reinterpret_cast<uint8_t*>(&req);
          for (uint32_t off = 0; off < sizeof req; off += 4) put(q + off, val(r, -3, 30));
          const int before = c.cnt[kSetRate];
          o_pEnter(st, &req);
          rates += c.cnt[kSetRate] - before;
          rewind();
          JumpDismountProcOnEnter(req, pport);
          break;
        }
        case kPExit:
          o_pExit(st, nullptr);
          rewind();
          JumpDismountProcOnExit(pport);
          break;
        case kDEnter: {
          uint8_t req[0xa4] = {};
          put(c.cache + 0x60, (void*)c.macro);
          o_dEnter(st, req);
          rewind();
          JumpDismountOnEnter(t, *reinterpret_cast<float*>(c.tm + 0x9c), o.exe.ref<float>(0x99e7aac), dport);
          break;
        }
        case kDExit:
          o_dExit(st, nullptr);
          rewind();
          JumpDismountOnExit(t, dport);
          break;
        case kVf64:
          val(1, o_vf64(st));
          rewind();
          val(0, JumpDismountVf64(dport));
          break;
      }
      k.eq_bytes(c.log[0], c.log[1], names[f], i);
      k.eq_bytes({stP, sz}, {st, sz}, names[f], i);
      k.eq_bytes({c.tm, sizeof c.tm}, {tmWant, sizeof tmWant}, names[f], i);
    }
  }
  std::fprintf(stderr, "calls: %d rate sets, %d lock adds, %d lock releases, %d vf28 reads, %d 1f0 exits\n", rates,
               c.cnt[kLockAdd], c.cnt[kLockRelease], c.cnt[kVf28], c.cnt[kC1f0Exit]);
  return k.report();
}
