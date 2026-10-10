// Oracle test of HeroStateStationaryFire / HeroStateStationaryFireLocal (port/state/stationary_fire.cpp, msm2/state_stationary_fire.h): the
// processor's OnExit 0x13715a0, vf15 0x1371660 and batch 0x13717b0 (with the clip test 0x1371980) and the Local's vf10 0x1371ed0, OnEnter 0x1371fb0,
// OnExit 0x1371f30 and CheckTransitions 0x13720e0 on random drivers, caches and callee answers. The originals run from Spider-Man2.exe with the
// clip test 0x1371980, the owner state 0x115bf00 and the request constructors 0x14563b0 / 0x1134ec0 real; every other callee is a logging stub.
// Compares call logs (with the requests' defined bytes), the result and the driver bytes. Needs the game files.
// Usage: state_stationary_fire_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_stationary_fire.h"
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
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float pick(Rng& r, float lo, float hi) { return r.chance(4) ? ext(r) : r.uni(lo, hi); }

enum Call : uint32_t {
  kStateExit = 1, kIkTarget, kIkReset, kIk2Target, kOwnerClear, kBaseMsg, kLookup, kRead, kGraphVar, kDriverUpdate, kRequestClip, kMoverUpdate,
  kTime, kOwnerFlag, kOwnerMode, kInit, kMsgClass, kTimerSet, kDriverEnter, kWeapon, kPicker, kBaseExit, kC208Exit, kMgrExit, kProcLookup,
  kTimerStart, kTm6f8, kTm700, kMgrA, kMgrOver, kGround, kCfg, kAnimDone, kTm6f0, kComp, kTmIdle, kRegistry,
};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t proc[0x110] = {}, procP[0x110] = {}, cache[0x300] = {}, graph[0x100] = {}, c208[0x20] = {}, mgr[0x900] = {},
                      owner[0x900] = {}, c310[0x20] = {}, c318[0xa0] = {}, c128[0x80] = {}, mover[0x200] = {}, holder[0x20] = {},
                      tm[0x20] = {}, entity[0x500] = {}, actor[0x100] = {}, comp[0x80] = {}, msgObj[0x20] = {};
  alignas(16) Mat4 xf;
  const void* tmVt[0x100] = {};
  const uint8_t* base = nullptr;
  uint8_t* thisL = nullptr;
  bool a[16];
  float f[4];
  uint32_t u[4];
  bool hasEntity, hasComp, msgOk1, msgOk2;
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T> void val(int who, T v) { put_bytes(who, &v, sizeof v); }
void call(int who, Call k) { val(who, uint32_t(k)); }
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T> T ld(const uint8_t* p) {
  T v;
  std::memcpy(&v, p, sizeof v);
  return v;
}
template <class T> void put(uint8_t* at, const T& v) { std::memcpy(at, &v, sizeof v); }
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
uint32_t bits(float f) { return std::bit_cast<uint32_t>(f); }

// answers by call (each callee runs at most twice per case: the answers are keyed by the call kind)
enum Ans { aClip, aMgrA, aMgrOver, aGround, aAnimDone, aTm6f8, aTm700, aTm6f0, aTmIdle, aTimerStart, aOwnerFlag, aMsg1, aMsg2, aCount };

// ---- the original's callees
MSABI void s_stateExit(void*) { call(1, kStateExit); }
MSABI void s_ikTarget(void* p, uint32_t t, uint32_t on) { need(p == c.c318), call(1, kIkTarget), val(1, t), val(1, on); }
MSABI void s_ikReset(void* p) { need(p == c.c318), call(1, kIkReset); }
MSABI void s_ik2Target(void* p, uint32_t t, uint8_t on) { need(p == c.c310), call(1, kIk2Target), val(1, t), val(1, uint32_t(on)); }
MSABI void s_ownerClear(void* o) { need(o == c.owner), call(1, kOwnerClear); }
MSABI void s_baseMsg(void*, void*) { call(1, kBaseMsg); }
MSABI uint8_t* s_lookup(void*, uint32_t hash) {
  call(1, kLookup), val(1, hash);
  static uint8_t idx[2] = {1, 2};
  return (hash == 0x3ecc7218 ? c.msgOk1 : c.msgOk2) ? idx + (hash == 0x3ecc7218 ? 0 : 1) : nullptr;
}
MSABI bool s_read(void*, uint32_t index, float* out, uint32_t size) {
  need(size == 4);
  call(1, kRead), val(1, index);
  if (index == 1) {
    *out = c.f[0];
    return true;
  }
  *out = c.f[1];
  return true;
}
MSABI void s_graphVar(void* g, uint32_t var, float v) { need(g == c.graph), call(1, kGraphVar), val(1, var), val(1, bits(v)); }
MSABI void s_driverUpdate(void* t, const void* cls, uint32_t idx, float dt) {
  call(1, kDriverUpdate), val(1, uint64_t(cls) - uint64_t(c.base)), val(1, idx), val(1, bits(dt));
}
MSABI uint32_t* s_requestClip(void* g, uint32_t* out, uint32_t clip, uint32_t z, float f, uint64_t z2) {
  need(g == c.graph);
  call(1, kRequestClip), val(1, clip), val(1, z), val(1, bits(f)), val(1, z2);
  *out = c.u[0];
  return out;
}
MSABI void s_moverUpdate(void* m) { need(m == c.mover), call(1, kMoverUpdate); }
MSABI float s_time(void*) { return call(1, kTime), c.f[2]; }
MSABI bool s_ownerFlag(void* o) { return need(o == c.owner), call(1, kOwnerFlag), c.a[aOwnerFlag]; }
MSABI void s_ownerMode(void* o, uint32_t m) { need(o == c.owner), call(1, kOwnerMode), val(1, m); }
MSABI void s_init(void*) { call(1, kInit); }
MSABI uint64_t s_msgClass(const char* name) {
  call(1, kMsgClass);
  put_bytes(1, name, std::strlen(name) + 1);
  return std::strlen(name) * 0x1111111ull;
}
MSABI void s_timerSet(void* t, float v) { call(1, kTimerSet), val(1, bits(v)); }
MSABI void s_driverEnter(void*, const void*) { call(1, kDriverEnter); }
MSABI void* s_weapon(void* m, uint32_t h) { need(m == c.mgr), call(1, kWeapon), val(1, h); return nullptr; }
MSABI void s_picker(void* p, uint8_t a, uint32_t b, uint32_t d) { need(p == c.c208), call(1, kPicker), val(1, a), val(1, b), val(1, d); }
MSABI void s_baseExit(void*, const void*) { call(1, kBaseExit); }
MSABI void s_c208Exit(void* p) { need(p == c.c208), call(1, kC208Exit); }
MSABI void s_mgrExit(void* p) { need(p == c.mgr), call(1, kMgrExit); }
MSABI void* s_procLookup(void*) { return call(1, kProcLookup), c.proc; }
MSABI bool s_timerStart(void*, void* t, uint32_t z) { call(1, kTimerStart), val(1, z); return c.a[aTimerStart]; }
MSABI bool s_tm6f8(void* tm, uint32_t a, uint32_t b) { need(tm == c.tm), call(1, kTm6f8), val(1, a), val(1, b); return c.a[aTm6f8]; }
MSABI bool s_tm700(void* tm, uint32_t a, uint32_t b, uint32_t d) {
  need(tm == c.tm);
  call(1, kTm700), val(1, a), val(1, b), val(1, d);
  return c.a[aTm700];
}
MSABI bool s_mgrA(void* m) { return need(m == c.mgr), call(1, kMgrA), c.a[aMgrA]; }
MSABI bool s_mgrOver(void* m) { return need(m == c.mgr), call(1, kMgrOver), c.a[aMgrOver]; }
MSABI bool s_ground(void*, void*, uint32_t mode, const uint8_t* q) {
  call(1, kGround), val(1, mode);
  uint8_t b[0x26];
  std::memcpy(b, q, sizeof b);
  std::memset(b + 0x10, 0, 4);
  b[0x25] &= 1;
  put_bytes(1, b, sizeof b);
  return c.a[aGround];
}
MSABI void* s_cfg(void* h) { need(h == c.holder), call(1, kCfg); return nullptr; }
MSABI bool s_animDone(void*, uint32_t z) { call(1, kAnimDone), val(1, z); return c.a[aAnimDone]; }
MSABI bool s_tm6f0(void* tm, const uint8_t* r) {
  need(tm == c.tm);
  uint8_t b[0x16];
  std::memcpy(b, r, sizeof b);
  b[2] = b[3] = b[0xa] = b[0xb] = 0;
  call(1, kTm6f0);
  put_bytes(1, b, sizeof b);
  return c.a[aTm6f0];
}
MSABI void* s_comp(const uint8_t* p, const void* cls) {
  need(uint32_t(uint64_t(cls) - uint64_t(c.base)) == 0xb1f0610);
  call(1, kComp);
  return c.comp;
}
MSABI bool s_tmIdle(void* tm, uint32_t a, uint32_t b, uint32_t d, uint8_t e5, uint32_t e6, uint64_t e7, float e8, uint8_t e9, uint8_t e10,
                    uint8_t e11, uint8_t e12, float e13, uint8_t e14) {
  need(tm == c.tm);
  call(1, kTmIdle), val(1, a), val(1, b), val(1, d), val(1, e5), val(1, e6), val(1, e7), val(1, bits(e8)), val(1, e9), val(1, e10), val(1, e11),
      val(1, e12), val(1, bits(e13)), val(1, e14);
  return c.a[aTmIdle];
}
MSABI void* s_registry(void* reg, uint32_t h) {
  need(uint64_t(reg) - uint64_t(c.base) == 0xba9da60);
  call(1, kRegistry), val(1, h);
  return c.hasEntity ? c.entity : nullptr;
}

// ---- the port's side
struct Port final : StationaryProcExitEnv, StationaryProcMsgEnv, StationaryBatchEnv, StationaryLocalEnv {
  // clip
  bool HasGraph() override { return ld<uint64_t>(c.cache + 0x50) != 0; }  // proc +0xf0 and driver +0x128 are the same cache
  bool ClipEntity(uint32_t h, float* f400, float* f3f4) override {
    call(0, kRegistry), val(0, h);
    if (!c.hasEntity) return false;
    *f400 = ld<float>(c.entity + 0x400);
    *f3f4 = ld<float>(c.entity + 0x3f4);
    return true;
  }
  // proc exit
  void StateOnExit() override { call(0, kStateExit); }
  bool HasIk() override { return ld<uint64_t>(c.cache + 0x318) != 0; }
  void IkTarget(uint32_t t, uint32_t on) override { call(0, kIkTarget), val(0, t), val(0, on); }
  void IkReset() override { call(0, kIkReset); }
  bool HasIk2() override { return ld<uint64_t>(c.cache + 0x310) != 0; }
  void Ik2Target(uint32_t t, uint32_t on) override { call(0, kIk2Target), val(0, t), val(0, on); }
  bool HasOwner() override { return ld<uint64_t>(c.cache + 0xd0) != 0; }
  void OwnerClear() override { call(0, kOwnerClear); }
  // message
  void BaseMessage() override { call(0, kBaseMsg); }
  bool MessageFloat(uint32_t hash, float* out) override {
    call(0, kLookup), val(0, hash);
    if (!(hash == 0x3ecc7218 ? c.msgOk1 : c.msgOk2)) return false;
    const uint32_t index = hash == 0x3ecc7218 ? 1 : 2;
    call(0, kRead), val(0, index);
    *out = index == 1 ? c.f[0] : c.f[1];
    return true;
  }
  void SetGraphVar(uint32_t var, float v) override { call(0, kGraphVar), val(0, var), val(0, bits(v)); }
  // batch
  void DriverUpdate(float dt) override { call(0, kDriverUpdate), val(0, uint64_t(0xb2523b0)), val(0, 0u), val(0, bits(dt)); }
  uint8_t GraphFlagsA0() override { return ld<uint8_t>(c.graph + 0xa0); }
  uint8_t GraphFlagsA8() override { return ld<uint8_t>(c.graph + 0xa8); }
  uint32_t RequestClip(uint32_t clip) override {
    call(0, kRequestClip), val(0, clip), val(0, 0u), val(0, bits(-1.0f)), val(0, uint64_t(0));
    return c.u[0];
  }
  bool HasMover() override { return ld<uint64_t>(c.cache + 0xf8) != 0; }
  uint8_t MoverF150() override { return ld<uint8_t>(c.mover + 0x150); }
  void MoverUpdate() override { call(0, kMoverUpdate); }
  float TimeInState() override { return call(0, kTime), c.f[2]; }
  bool OwnerFlag() override { return call(0, kOwnerFlag), c.a[aOwnerFlag]; }
  uint8_t OwnerState() override { return ld<uint8_t>(c.owner + 0x888); }
  void OwnerSetMode(uint32_t m) override { call(0, kOwnerMode), val(0, m); }
  // Local
  void InitDriver() override { call(0, kInit); }
  uint64_t MessageClass(const char* name) override {
    call(0, kMsgClass);
    put_bytes(0, name, std::strlen(name) + 1);
    return std::strlen(name) * 0x1111111ull;
  }
  void TimerSet(float v) override { call(0, kTimerSet), val(0, bits(v)); }
  void DriverOnEnter() override { call(0, kDriverEnter); }
  void WeaponLookup(uint32_t h) override { call(0, kWeapon), val(0, h); }
  Vec3 ActorForward() override {
    const uint8_t* m = ld<const uint8_t*>(c.actor);
    if (!m) m = c.base + 0xa019980;
    return ld<Vec3>(m + 0x20);
  }
  void PickerSet() override { call(0, kPicker), val(0, uint8_t(1)), val(0, 0u), val(0, 0u); }
  void GraphFlagsClear() override { put<uint32_t>(c.graph + 0x48, ld<uint32_t>(c.graph + 0x48) & ~2u); }
  void BaseOnExit() override { call(0, kBaseExit); }
  bool HasCache208() override { return ld<uint64_t>(c.cache + 0x208) != 0; }
  void Cache208Exit() override { call(0, kC208Exit); }
  bool HasManager() override { return ld<uint64_t>(c.cache + 0xd8) != 0; }
  void ManagerExit() override { call(0, kMgrExit); }
  void GraphFlagsSet() override { put<uint32_t>(c.graph + 0x48, ld<uint32_t>(c.graph + 0x48) | 2u); }
  uint8_t WeaponState() override { return ld<uint8_t>(c.mgr + 0x888); }
  uint32_t ProcAnim() override { call(0, kProcLookup); return ld<uint32_t>(c.proc + 0x100); }
  bool TimerStart() override { call(0, kTimerStart), val(0, 0u); return c.a[aTimerStart]; }
  bool TmVf6f8() override { call(0, kTm6f8), val(0, 0x85a6f299u), val(0, 0u); return c.a[aTm6f8]; }
  bool TmVf700() override { call(0, kTm700), val(0, 0u), val(0, 0u), val(0, 0u); return c.a[aTm700]; }
  void ProcessorLookup() override { call(0, kProcLookup); }
  bool ManagerA() override { return call(0, kMgrA), c.a[aMgrA]; }
  bool ManagerOver() override { return call(0, kMgrOver), c.a[aMgrOver]; }
  bool GroundChecks(uint32_t mode, const uint8_t* q) override {
    call(0, kGround), val(0, mode);
    uint8_t b[0x26];
    std::memcpy(b, q, sizeof b);
    std::memset(b + 0x10, 0, 4);
    b[0x25] &= 1;
    put_bytes(0, b, sizeof b);
    return c.a[aGround];
  }
  void GadgetConfig() override { call(0, kCfg); }
  bool ProcRestore() override { return ld<uint8_t>(c.proc + 0x108) != 0; }
  bool AnimDone() override { call(0, kAnimDone), val(0, 0u); return c.a[aAnimDone]; }
  bool ClipReached() override { return StationaryClipReached(*reinterpret_cast<const StationaryFireProc*>(c.proc), *this); }
  bool HasCache128() override { return ld<uint64_t>(c.cache + 0x128) != 0; }
  uint32_t Cache128F68() override { return ld<uint32_t>(c.c128 + 0x68); }
  bool TmVf6f0(const uint8_t* r) override {
    uint8_t b[0x16];
    std::memcpy(b, r, sizeof b);
    b[2] = b[3] = b[0xa] = b[0xb] = 0;
    call(0, kTm6f0);
    put_bytes(0, b, sizeof b);
    return c.a[aTm6f0];
  }
  uint32_t CharacterF50() override { call(0, kComp); return ld<uint32_t>(c.comp + 0x50); }
  bool TmIdle(bool a, uint32_t b) override {
    call(0, kTmIdle), val(0, 0u), val(0, 0u), val(0, 0u), val(0, uint8_t(a)), val(0, b), val(0, uint64_t(0)), val(0, bits(1.0f)),
        val(0, uint8_t(0)), val(0, uint8_t(1)), val(0, uint8_t(0)), val(0, uint8_t(0)), val(0, bits(0.0f)), val(0, uint8_t(0));
    return c.a[aTmIdle];
  }
};

void randomWorld(Rng& r) {
  for (bool& b : c.a) b = r.chance(50);
  c.a[aClip] = r.chance(50);
  for (float& v : c.f) v = pick(r, -4, 4);
  c.f[2] = r.chance(20) ? 0.0f : pick(r, -1, 1);
  for (uint32_t& v : c.u) v = uint32_t(r.next());
  c.hasEntity = r.chance(75), c.msgOk1 = r.chance(80), c.msgOk2 = r.chance(80);
  put<float>(c.entity + 0x400, pick(r, 0, 2));
  put<float>(c.entity + 0x3f4, pick(r, 0, 2));
  put<uint32_t>(c.comp + 0x50, r.chance(50) ? 0 : uint32_t(r.next()));
  put<uint32_t>(c.c128 + 0x68, r.chance(50) ? 0 : uint32_t(r.next()));
  put<uint32_t>(c.graph + 0x48, uint32_t(r.next()));
  c.graph[0xa0] = uint8_t(r.next());
  c.graph[0xa8] = uint8_t(r.next());
  c.mgr[0x888] = r.chance(60) ? 2 : uint8_t(r.next() % 4);
  c.owner[0x888] = r.chance(60) ? 2 : uint8_t(r.next() % 4);
  put<uint8_t>(c.mover + 0x150, r.chance(50) ? 0 : uint8_t(r.next()));
  c.xf = {};
  c.xf.r[2] = {pick(r, -1, 1), pick(r, -1, 1), pick(r, -1, 1), 0.0f};
  if (r.chance(6)) {  // an infinity beside a NaN: two different NaN payloads meet in the normalisation
    const float inf = r.chance(50) ? INFINITY : -INFINITY, nan = std::bit_cast<float>(r.chance(50) ? 0x7fc00001u : 0xffc00002u);
    if (r.chance(50)) c.xf.r[2].x = inf, c.xf.r[2].z = nan;
    else c.xf.r[2].z = inf, c.xf.r[2].x = nan;
  }
  put64(c.actor, r.chance(15) ? nullptr : &c.xf);
  put64(c.cache + 0x50, r.chance(90) ? c.graph : nullptr);
  put64(c.cache + 0x208, r.chance(85) ? c.c208 : nullptr);
  put64(c.cache + 0xd8, r.chance(90) ? c.mgr : nullptr);
  put64(c.cache + 0xd0, r.chance(90) ? c.owner : nullptr);
  put64(c.cache + 0x310, r.chance(70) ? c.c310 : nullptr);
  put64(c.cache + 0x318, r.chance(70) ? c.c318 : nullptr);
  put64(c.cache + 0x128, r.chance(70) ? c.c128 : nullptr);
  put64(c.cache + 0xf8, r.chance(70) ? c.mover : nullptr);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"state_stationary_fire_oracle"};
  Rng r(41);
  c.base = &o.exe.ref<uint8_t>(0);
  o.exe.ref<Mat4>(0xa019980) = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  const std::pair<uint32_t, const void*> patches[] = {
      {0x3674a80, (const void*)&s_stateExit}, {0x325e720, (const void*)&s_ikTarget},   {0x32607f0, (const void*)&s_ikReset},
      {0x3260310, (const void*)&s_ik2Target}, {0x115b440, (const void*)&s_ownerClear}, {0x119dfd0, (const void*)&s_baseMsg},
      {0x3093b20, (const void*)&s_lookup},    {0x35051c0, (const void*)&s_read},       {0x28cebc0, (const void*)&s_graphVar},
      {0x29ba030, (const void*)&s_driverUpdate}, {0x28c7080, (const void*)&s_requestClip}, {0x3514aa0, (const void*)&s_moverUpdate},
      {0x3673d70, (const void*)&s_time},      {0x115c720, (const void*)&s_ownerFlag},  {0x115cb90, (const void*)&s_ownerMode},
      {0x119f2a0, (const void*)&s_init},      {0x3505f00, (const void*)&s_msgClass},   {0x1456b20, (const void*)&s_timerSet},
      {0x3678b70, (const void*)&s_driverEnter}, {0x3747290, (const void*)&s_weapon},   {0xfc6630, (const void*)&s_picker},
      {0x119f330, (const void*)&s_baseExit},  {0xfc5da0, (const void*)&s_c208Exit},    {0x115d990, (const void*)&s_mgrExit},
      {0x119f3f0, (const void*)&s_procLookup}, {0x14563e0, (const void*)&s_timerStart}, {0x115dfb0, (const void*)&s_mgrA},
      {0x115e000, (const void*)&s_mgrOver},   {0x11a0420, (const void*)&s_ground},    {0x107db70, (const void*)&s_cfg},
      {0x3673dc0, (const void*)&s_animDone},  {0x29bd860, (const void*)&s_comp},       {0x29bea20, (const void*)&s_comp},
      {0x28b6720, (const void*)&s_registry},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.tmVt[0x68 / 8] = (const void*)&s_tmIdle;
  c.tmVt[0x6f0 / 8] = (const void*)&s_tm6f0;
  c.tmVt[0x6f8 / 8] = (const void*)&s_tm6f8;
  c.tmVt[0x700 / 8] = (const void*)&s_tm700;
  put64(c.tm, c.tmVt);
  put64(c.cache + 0x80, c.holder);
  put64(c.proc + 0xf0, c.cache);
  put64(c.actor + 0x88, nullptr);  // the component lookup variant is chosen by [actor+0x88]: both are stubs

  auto o_exit = o.fn<MSABI void (*)(void*)>(0x13715a0);
  auto o_msg = o.fn<MSABI void (*)(void*, void*)>(0x1371660);
  auto o_batch = o.fn<MSABI void (*)(void**, uint32_t, float)>(0x13717b0);
  auto o_clip = o.fn<MSABI bool (*)(void*)>(0x1371980);
  auto o_init = o.fn<MSABI void (*)(void*)>(0x1371ed0);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x1371fb0);
  auto o_lexit = o.fn<MSABI void (*)(void*, const void*)>(0x1371f30);
  auto o_check = o.fn<MSABI bool (*)(void*)>(0x13720e0);

  enum Fn { kPExit, kMsg, kBatch, kClip, kInit, kEnter, kLExit, kCheck, kFns };
  static const char* names[kFns] = {"proc OnExit 0x13715a0", "vf15 0x1371660", "batch 0x13717b0", "clip 0x1371980",
                                    "vf10 0x1371ed0",        "OnEnter 0x1371fb0", "Local OnExit 0x1371f30", "vf12 0x13720e0"};
  alignas(16) static uint8_t lo[sizeof(StationaryFireLocal)], lp[sizeof(StationaryFireLocal)];
  static Port port;
  long hits[kFns] = {};
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomWorld(r);
      for (auto& l : c.log) l.clear();
      // processor: random words, the fixed pointers
      for (uint32_t off = 0; off < sizeof c.proc; off += 4) put(c.proc + off, pick(r, -3, 3));
      put64(c.proc + 0xf0, c.cache);
      c.proc[0x25] = uint8_t(r.next());
      put<float>(c.proc + 0x18, r.uni(0.5f, 2.0f));
      c.proc[0x108] = r.chance(50) ? 0 : uint8_t(1 + r.next() % 3);
      put<uint32_t>(c.proc + 0x100, r.chance(30) ? 0 : uint32_t(r.next() % 4));
      if (r.chance(30)) put<float>(c.proc + 0x104, ld<float>(c.entity + 0x400) * ld<float>(c.entity + 0x3f4));
      std::memcpy(c.procP, c.proc, sizeof c.proc);
      // driver
      for (uint32_t off = 0; off < sizeof lo; off += 4) put(lo + off, pick(r, -3, 3));
      put64(lo + 0x10, c.actor);
      put64(lo + 0x110, c.tm);
      put64(lo + 0x128, c.cache);
      put<uint32_t>(lo + 0x184, r.chance(40) ? 0 : uint32_t(r.next() % 4));
      std::memcpy(lp, lo, sizeof lo);
      auto& pl = *reinterpret_cast<StationaryFireLocal*>(lp);
      alignas(16) uint8_t req[0x30];
      for (uint32_t off = 0; off < sizeof req; off += 4) put(req + off, pick(r, -3, 3));
      const float dt = r.chance(5) ? ext(r) : r.uni(0.001f, 0.05f);
      const uint64_t nextCls = r.chance(25) ? 0 : r.chance(40) ? 0xb2524a0 : 0xb245e90;
      if (f == kCheck) {
        put64(c.cache + 0xd8, c.mgr);  // CheckTransitions does not check [cache+0xd8]
        put64(c.cache + 0x50, c.graph);
      }
      if (f == kClip) put64(c.cache + 0x50, r.chance(90) ? c.graph : nullptr);
      if (f == kMsg) put64(c.cache + 0x50, c.graph);  // vf15 does not check [cache+0x50]
      if (f == kBatch) put64(c.cache + 0xd0, c.owner), put64(c.cache + 0x50, c.graph);
      if (f == kEnter) put64(c.cache + 0xd8, c.mgr), put64(c.cache + 0x50, c.graph), put64(c.cache + 0x208, c.c208);
      uint64_t got = 0, want = 0;
      uint8_t graph0[sizeof c.graph], graphWant[sizeof c.graph];
      std::memcpy(graph0, c.graph, sizeof graph0);
      auto rewindGraph = [&] {
        std::memcpy(graphWant, c.graph, sizeof graphWant);
        std::memcpy(c.graph, graph0, sizeof graph0);
      };
      switch (f) {
        case kPExit:
          o_exit(c.proc);
          rewindGraph();
          StationaryProcOnExit(port);
          break;
        case kMsg: {
          void* msg[2] = {c.msgObj, c.msgObj};
          put64(c.msgObj, c.msgObj + 0x10);
          o_msg(c.proc, msg);
          rewindGraph();
          StationaryProcMessage(port);
          break;
        }
        case kBatch: {
          void* one[2] = {c.proc, nullptr};
          o_batch(one, 1, dt);
          rewindGraph();
          StationaryFireProc* pone[1] = {reinterpret_cast<StationaryFireProc*>(c.procP)};
          StationaryProcBatch(pone, 1, dt, port);
          break;
        }
        case kClip:
          want = o_clip(c.proc);
          rewindGraph();
          got = StationaryClipReached(*reinterpret_cast<StationaryFireProc*>(c.procP), port);
          break;
        case kInit:
          c.thisL = lo;
          o_init(lo);
          rewindGraph();
          StationaryLocalInit(pl, port);
          break;
        case kEnter:
          o_enter(lo, req);
          rewindGraph();
          StationaryLocalOnEnter(pl, req, port);
          break;
        case kLExit:
          o_lexit(lo, nextCls ? c.base + nextCls : nullptr);
          rewindGraph();
          StationaryLocalOnExit(nextCls, port);
          break;
        case kCheck:
          want = o_check(lo);
          rewindGraph();
          got = StationaryLocalCheck(pl, port);
          break;
      }
      if (f == kClip || f == kCheck) k.eq_u32(uint32_t(got), uint32_t(want), names[f], i);
      k.eq_bytes(c.log[0], c.log[1], names[f], i);
      k.eq_bytes({lp, sizeof lp}, {lo, sizeof lo}, names[f], i);
      k.eq_bytes({c.procP, sizeof c.procP}, {c.proc, sizeof c.proc}, names[f], i);
      k.eq_bytes({c.graph, sizeof c.graph}, {graphWant, sizeof graphWant}, names[f], i);
      hits[f] += c.log[1].size();
    }
  }
  std::fprintf(stderr, "calls logged per function (bytes):");
  for (int f = 0; f < kFns; f++) std::fprintf(stderr, " %ld", hits[f]);
  std::fprintf(stderr, "\n");
  return k.report();
}
