// Oracle test of HeroStateAirFire / HeroStateAirFireLocal (port/state/air_fire.cpp, msm2/state_air_fire.h): the processor's OnEnter
// 0x1221130 and OnExit 0x12211e0, and the Local's vf10 0x1221660, OnEnter 0x1221690, OnExit 0x1221800, CheckTransitions 0x1221990,
// vf25 0x1221c70, vf26 0x1221d10, vf27 0x1221cc0, vf29 0x1221d50, vf60 0x1221a60, the step row 0x1222630, batch A 0x1221dc0 and the
// message listener 0x1222150, on random drivers, caches and callee answers. The originals run from Spider-Man2.exe with the
// MoveTowards leaf 0x3113c10, vf25, vf66 0x1221d40 and the step row 0x1222630 real; every other callee is a logging stub (the
// component lookups 0x29bd860 / 0x29bea20 answer by object and class). Compares call logs, the result and the driver / velocity
// bytes. Needs the game files.
// Usage: state_air_fire_oracle <recordings> <test set> [cases]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_air_fire.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 0.3f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 11];
}
float pick(Rng& r, float lo, float hi) { return r.chance(4) ? ext(r) : r.uni(lo, hi); }

enum Call : uint32_t {
  kOwner3 = 1, kOwner1, kTag, kStance, kJumpProcEnter, kSpeed, kJumpProcExit, kOwnerClear, kJumpInit, kHandleId, kJumpEnter,
  kPicker, kCache110Range, kListen, kJumpExit, kMgrExit, kC208Exit, kC178Exit, kC110Exit, kEntity, kFind, kFocusRelease1,
  kFocusRelease2, kFocusSet, kMgrOver, kTime, kTm688, kJumpChecks, kJumpVf26, kJumpVf29, kGravity, kCache0xb0, kBaseGravity,
  kDriverUpdate, kActorPos, kOwnerFlag, kC178Set, kCount, kStepCfg, kStepComp, kStepEntry,
};

constexpr int kObjs = 6;
constexpr uint32_t kCls[] = {0xb1f6700, 0xc1fe940};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t proc[0x498] = {}, procP[0x498] = {};
  alignas(16) uint8_t cache[0x300] = {}, comp1f0[0x200] = {}, mover[0x700] = {}, tm[0x700] = {}, owner[0x20] = {},
                      mgr[0x20] = {}, c208[0x20] = {}, c178[0x20] = {}, c110[0x20] = {}, cam[0x200] = {}, cfg[0x80] = {},
                      c0xb0[0x20] = {}, graph[0x20] = {}, sm[0x20] = {};
  alignas(16) uint8_t obj[kObjs][0x100] = {};
  alignas(16) uint8_t compObj[kObjs][2][0x80] = {};
  alignas(16) Mat4 xf[kObjs];
  alignas(16) float steps[8][8] = {};  // the rows: +0x08.. as HeroAirFireData words
  const void* tmVt[0x100] = {};
  const void* lvt[0x100] = {};
  const uint8_t* base = nullptr;
  // answers
  bool mgrOver, jumpChecks, tm688, jv26, jv29, c0xb0r, ownerFlag;
  float time, gravity, scale;
  float baseGravityDy;
  float posv[3];
  int entByHandle[8];        // handle & 7 -> object index (-1 none)
  bool hasComp[kObjs][2];
  uint32_t stepCount;
  bool stepFromComp;
  uint32_t handleXor;
  int tmpHandle;
  uint32_t frame;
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
int objIndex(const void* p) {
  for (int i = 0; i < kObjs; i++)
    if (p == c.obj[i]) return i;
  return -1;
}
int clsIndex(const void* cls) {
  const uint32_t r = uint32_t(uint64_t(cls) - uint64_t(c.base));
  return r == kCls[0] ? 0 : r == kCls[1] ? 1 : (need(false), -1);
}

// The thread block the exe's thread-safe statics read (gs:[0x58] -> TLS +0x160): an init epoch above every static's.
alignas(16) uint8_t teb[0x2000], tls[0x200];
void* tlsvec[4];
void threadSetup() {
  const uint64_t self = reinterpret_cast<uint64_t>(teb);
  std::memcpy(teb + 0x30, &self, 8);
  put<int32_t>(tls + 0x160, 0x7fffffff);
  for (auto& v : tlsvec) v = tls;
  void* tv = tlsvec;
  std::memcpy(teb + 0x58, &tv, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) std::abort();
}

// ---- the original's callees
MSABI void s_owner3(void* o, uint8_t m) { need(o == c.owner), call(1, kOwner3), val(1, m); }
MSABI void s_owner1(void* o, uint32_t m) { need(o == c.owner), call(1, kOwner1), val(1, m); }
MSABI void s_tag(void* g, uint32_t var, uint32_t tag) { need(g == c.graph), call(1, kTag), val(1, var), val(1, tag); }
MSABI void s_stance(void* comp, uint32_t s) { need(comp == c.comp1f0), call(1, kStance), val(1, s); }
MSABI void s_jumpProcEnter(void* p, const void*) { need(p == c.proc), call(1, kJumpProcEnter); }
MSABI void s_speed(void* g, float s, uint32_t layer) {
  need(g == c.graph);
  call(1, kSpeed), val(1, bits(s)), val(1, layer);
}
MSABI void s_jumpProcExit(void* p, const void*) { need(p == c.proc), call(1, kJumpProcExit); }
MSABI void s_ownerClear(void* o) { need(o == c.owner), call(1, kOwnerClear); }
uint8_t* thisL = nullptr;
MSABI void s_jumpInit(void* t) { need(t == thisL), call(1, kJumpInit); }
MSABI uint32_t* s_handleId(const uint8_t* h, uint32_t* out) {
  const uint64_t v = ld<uint64_t>(h);
  call(1, kHandleId), val(1, v);
  *out = uint32_t(v) ^ c.handleXor;
  return out;
}
MSABI void s_jumpEnter(void* t, const void*) { need(t == thisL), call(1, kJumpEnter); }
MSABI void s_picker(void* p, uint8_t a, uint32_t b, uint32_t d) {
  need(p == c.c208);
  call(1, kPicker), val(1, a), val(1, b), val(1, d);
}
MSABI void s_c110Range(void* p, float a, float b, uint8_t one) {
  need(p == c.c110);
  call(1, kCache110Range), val(1, bits(a)), val(1, bits(b)), val(1, one);
}
MSABI void s_listen(void* t, const uint8_t* info) {
  need(t == thisL);
  call(1, kListen), val(1, ld<uint64_t>(info) - uint64_t(c.base)), val(1, ld<uint64_t>(info + 8)), val(1, ld<uint32_t>(info + 0x10)),
      val(1, ld<uint64_t>(info + 0x18)), val(1, ld<uint64_t>(info + 0x20)), val(1, ld<uint32_t>(info + 0x28));
}
MSABI void s_jumpExit(void* t, const void* next) {
  need(t == thisL);
  call(1, kJumpExit), val(1, uint64_t(next) ? uint64_t(next) - uint64_t(c.base) : 0);
}
MSABI void s_mgrExit(void* m) { need(m == c.mgr), call(1, kMgrExit); }
MSABI void s_c208Exit(void* m) { need(m == c.c208), call(1, kC208Exit); }
MSABI void s_c178Exit(void* m) { need(m == c.c178), call(1, kC178Exit); }
MSABI void s_c110Exit(void* m) { need(m == c.c110), call(1, kC110Exit); }
MSABI void* s_entity(const uint32_t* h) {
  call(1, kEntity), val(1, *h);
  const int i = c.entByHandle[*h & 7];
  return i < 0 ? nullptr : c.obj[i];
}
// Actor_FindComponent(obj + 0x80, cls) / 0x29bea20(obj + 0x58, cls)
void* find(const uint8_t* p, uint32_t off, const void* cls) {
  const int o = objIndex(p - off);
  need(o >= 0);
  const int k = clsIndex(cls);
  call(1, kFind), val(1, o), val(1, k);
  return c.hasComp[o][k] ? c.compObj[o][k] : nullptr;
}
MSABI void* s_findA(const uint8_t* p, const void* cls) { return find(p, 0x80, cls); }
MSABI void* s_findB(const uint8_t* p, const void* cls) { return find(p, 0x58, cls); }
int compIndex(const void* comp, int* k) {
  for (int o = 0; o < kObjs; o++)
    for (int j = 0; j < 2; j++)
      if (comp == c.compObj[o][j]) return *k = j, o;
  need(false);
  return -1;
}
MSABI void s_focusRelease1(void* comp) {
  int k;
  call(1, kFocusRelease1), val(1, compIndex(comp, &k));
}
MSABI void s_focusRelease2(void* comp, float a, float b) {
  int k;
  call(1, kFocusRelease2), val(1, compIndex(comp, &k)), val(1, bits(a)), val(1, bits(b));
}
MSABI void s_focusSet(void* comp, float a) {
  int k;
  call(1, kFocusSet), val(1, compIndex(comp, &k)), val(1, bits(a));
}
MSABI bool s_mgrOver(void* m) { return need(m == c.mgr), call(1, kMgrOver), c.mgrOver; }
MSABI float s_time(void* t) { return need(t == thisL), call(1, kTime), c.time; }
MSABI bool s_tm688(void* t, uint32_t flags, uint64_t a, uint64_t b) {
  need(t == c.tm);
  call(1, kTm688), val(1, flags), val(1, a), val(1, b);
  return c.tm688;
}
MSABI bool s_jumpChecks(void* t) { return need(t == thisL), call(1, kJumpChecks), c.jumpChecks; }
MSABI bool s_jumpVf26(void* t) { return need(t == thisL), call(1, kJumpVf26), c.jv26; }
MSABI bool s_jumpVf29(void* t) { return need(t == thisL), call(1, kJumpVf29), c.jv29; }
MSABI float s_gravity(void*) { return call(1, kGravity), c.gravity; }
MSABI bool s_c0xb0(void* o, uint32_t a) { return need(o == c.c0xb0), call(1, kCache0xb0), val(1, a), c.c0xb0r; }
MSABI void s_baseGravity(void* t, float* fin, float dt) {
  need(t == thisL);
  call(1, kBaseGravity), val(1, bits(fin[0])), val(1, bits(fin[1])), val(1, bits(fin[2])), val(1, bits(dt));
  fin[1] += c.baseGravityDy;
}
MSABI void s_driverUpdate(void* t, const void* cls, uint32_t idx, float dt) {
  need(t == thisL);
  call(1, kDriverUpdate), val(1, uint64_t(cls) - uint64_t(c.base)), val(1, idx), val(1, bits(dt));
}
MSABI float* s_actorPos(void* t) {
  need(t == thisL);
  call(1, kActorPos);
  return c.posv;
}
MSABI bool s_ownerFlag(void* o) { return need(o == c.owner), call(1, kOwnerFlag), c.ownerFlag; }
MSABI void s_c178Set(void* p, uint8_t a, float b) {
  need(p == c.c178);
  call(1, kC178Set), val(1, a), val(1, bits(b));
}
MSABI void* s_stepCfg(void* config) {
  need(config == c.cfg);
  call(1, kStepCfg);
  return c.cfg;
}
MSABI void* s_stepEntry(void*, uint32_t index) {
  call(1, kStepEntry), val(1, index);
  return c.steps[index & 7] - 2;  // entries are read at +0x08.. : [index][0] is word 2
}

// ---- the port's side
struct Port final : AirFireLocalEnv, AirFireProcEnterEnv, AirFireProcExitEnv {
  // processor
  void OwnerSetMode3() override { call(0, kOwner3), val(0, uint8_t(3)); }
  void OwnerSetMode1() override { call(0, kOwner1), val(0, 1u); }
  void SetTag(uint32_t var, uint32_t tag) override { call(0, kTag), val(0, var), val(0, tag); }
  void SetStance(uint32_t s) override { call(0, kStance), val(0, s); }
  void JumpProcOnEnter() override { call(0, kJumpProcEnter); }
  void SetGraphSpeed(float s) override { call(0, kSpeed), val(0, bits(s)), val(0, 0u); }
  void JumpProcOnExit() override { call(0, kJumpProcExit); }
  bool HasOwner() override { return ld<uint64_t>(c.cache + 0xd0) != 0; }
  void OwnerClear() override { call(0, kOwnerClear); }
  // Local
  uint32_t Charges() override { return ld<uint32_t>(c.comp1f0 + 0x11c); }
  uint32_t StepCount() override {
    // The component (class 0xb1f6700) of the actor, else the HeroGadgetConfig.
    const int o = objIndex(ld<uint8_t*>(thisL + 0x10));
    call(0, kFind), val(0, o), val(0, 0);
    if (c.hasComp[o][0]) return ld<uint32_t>(c.compObj[o][0] + 0x58);
    call(0, kStepCfg);
    return ld<uint32_t>(c.cfg + 0x50);
  }
  AirFireStep Step(uint32_t index) override {
    call(0, kStepEntry), val(0, index);
    const float* w = c.steps[index & 7];
    return {w[0], w[1], w[2], w[3], w[4], w[5], w[6]};
  }
  void JumpInit() override { call(0, kJumpInit); }
  uint32_t HandleId(const uint8_t* h) override {
    const uint64_t v = ld<uint64_t>(h);
    call(0, kHandleId), val(0, v);
    return uint32_t(v) ^ c.handleXor;
  }
  Vec3 ActorForward() override {
    const uint8_t* a = ld<uint8_t*>(thisL + 0x10);
    const uint8_t* m = ld<const uint8_t*>(a);
    if (!m) m = c.base + 0xa019980;
    return ld<Vec3>(m + 0x20);
  }
  void JumpOnEnter() override { call(0, kJumpEnter); }
  void PickerSet() override { call(0, kPicker), val(0, uint8_t(1)), val(0, 0u), val(0, 0u); }
  void Cache110Range() override { call(0, kCache110Range), val(0, bits(-20.0f)), val(0, bits(-20.0f)), val(0, uint8_t(1)); }
  void Listen() override {
    call(0, kListen), val(0, uint64_t(0x1222150)), val(0, uint64_t(0)), val(0, 0u), val(0, ld<uint64_t>(c.base + 0xc277718)),
        val(0, uint64_t(0)), val(0, 0x10101u);
  }
  void JumpOnExit() override { call(0, kJumpExit), val(0, exitNext); }
  bool HasManager() override { return ld<uint64_t>(c.cache + 0xd8) != 0; }
  void ManagerExit() override { call(0, kMgrExit); }
  bool HasCache208() override { return ld<uint64_t>(c.cache + 0x208) != 0; }
  void Cache208Exit() override { call(0, kC208Exit); }
  bool HasCache178() override { return ld<uint64_t>(c.cache + 0x178) != 0; }
  void Cache178Exit() override { call(0, kC178Exit); }
  void Cache110Exit() override { call(0, kC110Exit); }
  bool HasCamera() override { return ld<uint64_t>(c.cache + 0x108) != 0; }
  uint32_t CameraHandle(int which) override { return ld<uint32_t>(c.cam + (which ? 0x1ac : 0x1a8)); }
  uint64_t Entity(uint32_t h) override {
    call(0, kEntity), val(0, h);
    const int i = c.entByHandle[h & 7];
    return i < 0 ? 0 : uint64_t(c.obj[i]);
  }
  uint64_t FocusComponent(uint64_t e) override {
    const int o = objIndex(reinterpret_cast<void*>(e));
    call(0, kFind), val(0, o), val(0, 1);
    return c.hasComp[o][1] ? uint64_t(c.compObj[o][1]) : 0;
  }
  void FocusRelease(uint64_t comp) override {
    int k;
    const int o = compIndex(reinterpret_cast<void*>(comp), &k);
    call(0, kFocusRelease1), val(0, o);
    call(0, kFocusRelease2), val(0, o), val(0, bits(0.1f)), val(0, bits(1.0f));
  }
  void FocusSet(uint64_t comp) override {
    int k;
    call(0, kFocusSet), val(0, compIndex(reinterpret_cast<void*>(comp), &k)), val(0, bits(0.3f));
  }
  bool ManagerFiringOver() override { return call(0, kMgrOver), c.mgrOver; }
  float TimeInState() override { return call(0, kTime), c.time; }
  bool Tm688() override { call(0, kTm688), val(0, 2u), val(0, uint64_t(0)), val(0, uint64_t(0)); return c.tm688; }
  bool JumpChecks() override { return call(0, kJumpChecks), c.jumpChecks; }
  bool JumpVf26() override { return call(0, kJumpVf26), c.jv26; }
  bool JumpVf29() override { return call(0, kJumpVf29), c.jv29; }
  float MoverF6dc() override { return ld<float>(c.mover + 0x6dc); }
  float JumpGravity() override { return call(0, kGravity), c.gravity; }
  bool Cache0xb0(uint32_t a) override { return call(0, kCache0xb0), val(0, a), c.c0xb0r; }
  float ActorTimeScale() override { return ld<float>(ld<uint8_t*>(thisL + 0x10) + 0x90); }
  void BaseGravity(Vec3* fin, float dt) override {
    call(0, kBaseGravity), val(0, bits(fin->x)), val(0, bits(fin->y)), val(0, bits(fin->z)), val(0, bits(dt));
    fin->y += c.baseGravityDy;
  }
  bool EntityPosition(uint64_t e, Vec3* pos) override {
    const uint8_t* m = ld<const uint8_t*>(reinterpret_cast<const uint8_t*>(e));
    if (!m) return false;
    *pos = ld<Vec3>(m + 0x30);
    return true;
  }
  Vec3 ActorPosition() override {
    call(0, kActorPos);
    return {c.posv[0], c.posv[1], c.posv[2]};
  }
  bool OwnerFlag() override { return call(0, kOwnerFlag), c.ownerFlag; }
  void DriverUpdate(float dt) override { call(0, kDriverUpdate), val(0, uint64_t(0xb2393e0)), val(0, 0u), val(0, bits(dt)); }
  void Cache178Set() override { call(0, kC178Set), val(0, uint8_t(1)), val(0, bits(-1.0f)); }
  uint64_t exitNext = 0;
};

void randomWorld(Rng& r) {
  c.mgrOver = r.chance(60), c.jumpChecks = r.chance(50), c.tm688 = r.chance(40), c.jv26 = r.chance(50), c.jv29 = r.chance(50);
  c.c0xb0r = r.chance(60), c.ownerFlag = r.chance(50);
  c.time = r.chance(15) ? 0.3f : pick(r, 0, 1);
  c.gravity = pick(r, -50, 0);
  c.baseGravityDy = pick(r, -1, 1);
  for (float& v : c.posv) v = pick(r, -100, 100);
  if (r.chance(6)) {  // an infinity beside a NaN: two different NaN payloads meet in batch A's normalisation
    const float inf = r.chance(50) ? INFINITY : -INFINITY, nan = std::bit_cast<float>(r.chance(50) ? 0x7fc00001u : 0xffc00002u);
    c.posv[r.chance(50) ? 0 : 2] = inf;
    c.posv[r.chance(50) ? 0 : 2] = nan;
  }
  for (int& e : c.entByHandle) e = r.chance(25) ? -1 : int(1 + r.next() % (kObjs - 1));
  for (auto& o : c.hasComp)
    for (bool& b : o) b = r.chance(50);
  c.handleXor = uint32_t(r.next());
  for (auto& row : c.steps)
    for (float& v : row) v = pick(r, -20, 20);
  for (int i = 0; i < kObjs; i++) {
    put<uint16_t>(c.obj[i] + 0x88, r.chance(50) ? 0 : 2);
    c.xf[i] = {};
    for (int w = 0; w < 3; w++) c.xf[i].r[3].x = 0, c.xf[i].r[3].y = 0;
    c.xf[i].r[2] = {pick(r, -1, 1), pick(r, -1, 1), pick(r, -1, 1), 0.0f};
    c.xf[i].r[3] = {pick(r, -100, 100), pick(r, -100, 100), pick(r, -100, 100), 1.0f};
    put64(c.obj[i], i > 0 && r.chance(15) ? nullptr : &c.xf[i]);
    put<float>(c.obj[i] + 0x90, r.chance(10) ? ext(r) : r.uni(0.1f, 3.0f));
    put<uint32_t>(c.compObj[i][0] + 0x58, uint32_t(r.chance(15) ? 0 : 1 + r.next() % 6));
  }
  put<float>(c.mover + 0x6dc, r.chance(10) ? 0.0f : r.chance(50) ? pick(r, -1, -0.001f) : pick(r, -1, 1));
  put<uint32_t>(c.comp1f0 + 0x11c, r.chance(30) ? uint32_t(r.next() % 4) : uint32_t(r.next() % 9));
  put<uint32_t>(c.cfg + 0x50, uint32_t(r.chance(15) ? 0 : 1 + r.next() % 6));
  put<uint32_t>(c.cam + 0x1a8, uint32_t(r.next()));
  put<uint32_t>(c.cam + 0x1ac, uint32_t(r.next()));
  put64(c.cache + 0xd0, r.chance(95) ? c.owner : nullptr);
  put64(c.cache + 0xd8, r.chance(90) ? c.mgr : nullptr);
  put64(c.cache + 0x208, r.chance(85) ? c.c208 : nullptr);
  put64(c.cache + 0x178, r.chance(85) ? c.c178 : nullptr);
  put64(c.cache + 0x108, r.chance(85) ? c.cam : nullptr);
}

void randomLocal(Rng& r, uint8_t* p) {
  for (uint32_t off = 0; off < sizeof(AirFireLocal); off += 4) put(p + off, pick(r, -3, 3));
  put64(p, c.lvt);
  put64(p + 0x10, c.obj[0]);
  put<float>(p + 0x18, r.uni(0.5f, 2.0f));
  p[0x25] = uint8_t(r.next());
  put64(p + 0x110, c.tm);
  put64(p + 0x128, c.cache);
  put<uint32_t>(p + 0x354, r.chance(60) ? 0x31 : uint32_t(r.next() % 0x40));
  put<uint32_t>(p + 0x3a0, uint32_t(r.next()));
  put<uint32_t>(p + 0x3b0, uint32_t(r.next() % 9));
  if (r.chance(40)) put<uint32_t>(p + 0x3b0, ld<uint32_t>(c.comp1f0 + 0x11c));
  p[0x3d8] = uint8_t(r.next());
  if (r.chance(15)) put<float>(p + 0x3c8, 0.0f);
  if (r.chance(15)) put<float>(p + 0x3c0, 0.0f);
  if (r.chance(15)) put<float>(p + 0x25c, ld<float>(p + 0x3b4));
  if (r.chance(15)) put<float>(p + 0x3cc, 0.0f);
  else if (r.chance(50)) put<float>(p + 0x3cc, r.uni(0.001f, 1.0f));
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  threadSetup();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"state_air_fire_oracle"};
  Rng r(31);
  c.base = &o.exe.ref<uint8_t>(0);
  o.exe.ref<Mat4>(0xa019980) = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  o.exe.ref<uint64_t>(0xc277718) = 0x1122334455667788ull;
  o.exe.ref<double>(0xc10e6a0) = 0.0;
  o.exe.ref<double>(0xc10e6e8) = 0.0;
  o.exe.ref<float>(0xac3cc60) = o.exe.ref<float>(0xac3cc64) = o.exe.ref<float>(0xac3cc68) = -1048576.0f;
  o.exe.ref<int32_t>(0xac3cc6c) = 0;
  o.exe.ref<uint32_t>(0xc349cf0) = 0;

  const std::pair<uint32_t, const void*> patches[] = {
      {0x115ca20, (const void*)&s_owner3},      {0x115cbb0, (const void*)&s_owner1},     {0x28ce990, (const void*)&s_tag},
      {0xfbb0a0, (const void*)&s_stance},       {0x12db620, (const void*)&s_jumpProcEnter}, {0x28ce590, (const void*)&s_speed},
      {0x12dc930, (const void*)&s_jumpProcExit}, {0x115b440, (const void*)&s_ownerClear}, {0x12e7c20, (const void*)&s_jumpInit},
      {0x34d2e50, (const void*)&s_handleId},    {0x12e82d0, (const void*)&s_jumpEnter},  {0xfc6630, (const void*)&s_picker},
      {0x103b840, (const void*)&s_c110Range},   {0x29b9ef0, (const void*)&s_listen},     {0x12e8050, (const void*)&s_jumpExit},
      {0x115d990, (const void*)&s_mgrExit},     {0xfc5da0, (const void*)&s_c208Exit},    {0x10b6c30, (const void*)&s_c178Exit},
      {0x10390a0, (const void*)&s_c110Exit},    {0x28a8970, (const void*)&s_entity},     {0x29bd860, (const void*)&s_findA},
      {0x29bea20, (const void*)&s_findB},       {0x33336a0, (const void*)&s_focusRelease1}, {0x3333fe0, (const void*)&s_focusRelease2},
      {0x33341a0, (const void*)&s_focusSet},    {0x115e000, (const void*)&s_mgrOver},    {0x3673d70, (const void*)&s_time},
      {0x12e8950, (const void*)&s_jumpChecks},  {0x12e9dc0, (const void*)&s_jumpVf26},   {0x12ea620, (const void*)&s_jumpVf29},
      {0xf2fcf0, (const void*)&s_gravity},      {0x1100990, (const void*)&s_c0xb0},      {0x12eea60, (const void*)&s_baseGravity},
      {0x29ba030, (const void*)&s_driverUpdate}, {0x29ba760, (const void*)&s_actorPos},  {0x115c720, (const void*)&s_ownerFlag},
      {0x10b9400, (const void*)&s_c178Set},     {0x107db70, (const void*)&s_stepCfg},    {0x2582e60, (const void*)&s_stepEntry},
      {0x1f29960, (const void*)&s_stepEntry},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.lvt[0xc8 / 8] = &o.exe.ref<uint8_t>(0x1221c70);
  c.lvt[0x210 / 8] = &o.exe.ref<uint8_t>(0x1221d40);
  c.tmVt[0x688 / 8] = (const void*)&s_tm688;
  put64(c.tm, c.tmVt);
  put64(c.cache + 0x1f0, c.comp1f0);
  put64(c.cache + 0xf8, c.mover);
  put64(c.cache + 0x110, c.c110);
  put64(c.cache + 0x80, c.cfg);
  put64(c.cache + 0xb0, c.c0xb0);
  put64(c.cache + 0x50, c.graph);
  put64(c.proc + 0xf0, c.cache);

  auto o_pEnter = o.fn<MSABI void (*)(void*, const void*)>(0x1221130);
  auto o_pExit = o.fn<MSABI void (*)(void*)>(0x12211e0);
  auto o_init = o.fn<MSABI void (*)(void*)>(0x1221660);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x1221690);
  auto o_exit = o.fn<MSABI void (*)(void*, const void*)>(0x1221800);
  auto o_check = o.fn<MSABI bool (*)(void*)>(0x1221990);
  auto o_vf25 = o.fn<MSABI bool (*)(void*)>(0x1221c70);
  auto o_vf26 = o.fn<MSABI bool (*)(void*)>(0x1221d10);
  auto o_vf27 = o.fn<MSABI bool (*)(void*)>(0x1221cc0);
  auto o_vf29 = o.fn<MSABI bool (*)(void*)>(0x1221d50);
  auto o_vf60 = o.fn<MSABI void (*)(void*, float*, float)>(0x1221a60);
  auto o_step = o.fn<MSABI void (*)(void*, float, uint8_t)>(0x1222630);
  auto o_batch = o.fn<MSABI void (*)(void**, uint32_t, float)>(0x1221dc0);
  auto o_event = o.fn<MSABI void (*)(void*)>(0x1222150);

  enum Fn { kPEnter, kPExit, kInit, kEnter, kExit, kCheck, kV25, kV26, kV27, kV29, kV60, kStep, kBatch, kEvent, kFns };
  static const char* names[kFns] = {"proc OnEnter 0x1221130", "proc OnExit 0x12211e0", "vf10 0x1221660", "OnEnter 0x1221690",
                                    "OnExit 0x1221800",       "vf12 0x1221990",        "vf25 0x1221c70", "vf26 0x1221d10",
                                    "vf27 0x1221cc0",         "vf29 0x1221d50",        "vf60 0x1221a60", "step 0x1222630",
                                    "batch A 0x1221dc0",      "listener 0x1222150"};
  alignas(16) static uint8_t lo[3][sizeof(AirFireLocal)], lp[3][sizeof(AirFireLocal)];
  static Port port;
  AirFireGlobals g{};
  long hits[kFns] = {};
  for (int i = 0; i < n; ++i) {
    for (int f = 0; f < kFns; ++f) {
      randomWorld(r);
      const int count = f == kBatch ? 1 + int(r.next() % 3) : 1;
      for (int j = 0; j < count; j++) {
        randomLocal(r, lo[j]);
        std::memcpy(lp[j], lo[j], sizeof lo[j]);
      }
      thisL = lo[0];
      for (auto& l : c.log) l.clear();
      std::memcpy(c.procP, c.proc, sizeof c.proc);
      for (uint32_t off = 0; off < sizeof c.proc; off += 4) put(c.proc + off, pick(r, -3, 3));
      put64(c.proc + 0xf0, c.cache);
      std::memcpy(c.procP, c.proc, sizeof c.proc);
      alignas(16) uint8_t req[0xb0];
      for (uint32_t off = 0; off < sizeof req; off += 4) put(req + off, pick(r, -3, 3));
      if (r.chance(25)) put(req + 0xa4, Vec3{0, 0, 0});
      else if (r.chance(10)) put(req + 0xa4, Vec3{0, -0.0f, NAN});
      float fin[3] = {pick(r, -5, 5), pick(r, -5, 5), pick(r, -5, 5)};
      float finP[3] = {fin[0], fin[1], fin[2]};
      const float dt = r.chance(5) ? ext(r) : r.uni(0.001f, 0.05f);
      const bool force = r.chance(50);
      const uint64_t nextCls = r.chance(25) ? 0 : r.chance(40) ? 0xb2393e0 : 0xb245e90;
      o.exe.ref<double>(0xc10e6a0) = r.chance(10) ? 0.0 : double(pick(r, -0.1f, 0.1f));
      o.exe.ref<double>(0xc10e6e8) = double(pick(r, -0.1f, 0.1f));
      g.d6a0 = o.exe.ref<double>(0xc10e6a0), g.d6e8 = o.exe.ref<double>(0xc10e6e8);
      AirFireLocal& pl = *reinterpret_cast<AirFireLocal*>(lp[0]);
      uint64_t got = 0, want = 0;
      if (f >= kCheck && f <= kV27) put64(c.cache + 0xd8, c.mgr);  // vf25 does not check [cache+0xd8]
      if (f != kPExit) put64(c.cache + 0xd0, c.owner);             // only the processor's OnExit checks [cache+0xd0]
      if (f == kEnter) put64(c.cache + 0x208, c.c208);             // OnEnter does not check [cache+0x208]
      switch (f) {
        case kPEnter:
          o_pEnter(c.proc, req);
          {
            uint8_t f474 = c.procP[0x474];
            AirFireProcOnEnter(f474, port);
            c.procP[0x474] = f474;
          }
          break;
        case kPExit:
          o_pExit(c.proc);
          if (ld<uint64_t>(c.cache + 0xd0)) {
            // OnExit tail-calls 0x115b440 with the owner
          }
          AirFireProcOnExit(port);
          break;
        case kInit:
          o_init(lo[0]);
          AirFireLocalInit(pl, port);
          break;
        case kEnter:
          o_enter(lo[0], req);
          AirFireLocalOnEnter(pl, req, port);
          break;
        case kExit:
          port.exitNext = nextCls ? nextCls : 0;
          o_exit(lo[0], nextCls ? c.base + nextCls : nullptr);
          AirFireLocalOnExit(pl, nextCls, port);
          break;
        case kCheck:
          want = o_check(lo[0]);
          got = AirFireLocalCheck(pl, port);
          break;
        case kV25:
          want = o_vf25(lo[0]);
          got = AirFireVf25(pl, port);
          break;
        case kV26:
          want = o_vf26(lo[0]);
          got = AirFireVf26(pl, port);
          break;
        case kV27:
          want = o_vf27(lo[0]);
          got = AirFireVf27(pl, port);
          break;
        case kV29:
          want = o_vf29(lo[0]);
          got = AirFireVf29(pl, port);
          break;
        case kV60:
          o_vf60(lo[0], fin, dt);
          AirFireVf60(pl, reinterpret_cast<Vec3*>(finP), dt, g, port);
          break;
        case kStep:
          o_step(lo[0], dt, force);
          AirFireSelectStep(pl, force, port);
          break;
        case kBatch: {
          void* list[4] = {lo[0], count > 1 ? lo[1] : lo[0], count > 2 ? lo[2] : lo[0], nullptr};
          AirFireLocal* plist[3] = {&pl, reinterpret_cast<AirFireLocal*>(lp[1]), reinterpret_cast<AirFireLocal*>(lp[2])};
          for (int j = 0; j < count; j++) thisL = lo[j];
          // The original and the port both visit the instances in order; the stubs check `this` against thisL, so each
          // instance is run on its own with a one-element list.
          for (int j = 0; j < count; j++) {
            thisL = lo[j];
            void* one[2] = {lo[j], nullptr};
            o_batch(one, 1, dt);
          }
          for (int j = 0; j < count; j++) {
            thisL = lp[j];
            AirFireLocal* one[1] = {plist[j]};
            AirFireLocalBatchA(one, 1, dt, port);
          }
          (void)list;
          break;
        }
        case kEvent:
          put64(c.cache + 0x108, c.cam);  // the listener checks neither [cache+0x108] nor [cache+0x178]
          put64(c.cache + 0x178, c.c178);
          o_event(lo[0]);
          AirFireLocalEvent(pl, port);
          break;
      }
      (void)want, (void)got;
      if (f >= kCheck && f <= kV29) k.eq_u32(uint32_t(got), uint32_t(want), names[f], i);
      k.eq_bytes(c.log[0], c.log[1], names[f], i);
      for (int j = 0; j < count; j++) k.eq_bytes({lp[j], sizeof lp[j]}, {lo[j], sizeof lo[j]}, names[f], i);
      if (f == kV60) k.eq_bytes({reinterpret_cast<uint8_t*>(finP), 12}, {reinterpret_cast<uint8_t*>(fin), 12}, names[f], i);
      if (f == kPEnter || f == kPExit) k.eq_bytes({c.procP, sizeof c.procP}, {c.proc, sizeof c.proc}, names[f], i);
      hits[f] += c.log[1].size();
    }
  }
  std::fprintf(stderr, "calls logged per function (bytes):");
  for (int f = 0; f < kFns; f++) std::fprintf(stderr, " %ld", hits[f]);
  std::fprintf(stderr, "\n");
  return k.report();
}
