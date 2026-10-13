// Oracle test of HeroWeaponStateFiring (port/state/weapon_firing.cpp, msm2/weapon_firing.h) against Spider-Man2.exe, six parts on random objects:
//   time    0x3676890 (the clocks 0x34588b0 / 0x28a8970 + 0x28a5340 are stubs, the globals are the case's)
//   init    vf10 0x146e870 with 0x3676910 real (the base's 0x1472140, the state's handle 0x29ba730 and the listeners' 0x29b9ef0 are stubs)
//   timers  0x146f900 with 0x107db70, 0x115c0c0, 0x185a5d0, 0x115bf50 and 0x3676910 real (the component and weapon lookups, the animation's calls and the
//           weapon's virtuals are logging stubs)
//   enter   OnEnter 0x146ec80 with 0x14721c0, 0x115bf00, 0x115bee0, 0x115b6c0, 0x115ca80 and 0x146f900 real
//   update  0x1470ff0 with 0x146f3d0, 0x3676890, 0x3676910, 0x115bf00 and 0x115d180 real
//   check   the Local's CheckTransitions 0x1471710 with 0x146e150 and 0x37379f0 real (0x146e350, 0x146f3d0 and the manager's virtuals are logging stubs)
// Compared: results, every object's bytes and the call logs with their arguments.
// Usage: state_weapon_firing_oracle <recordings> <testset> [cases] [seed] (the two paths are unused)
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/weapon_firing.h"
#include "oracle.h"

#define MSABI __attribute__((ms_abi))
using namespace msm2::weapon;

namespace {

struct Rng {
  uint64_t s;
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  uint32_t u(uint32_t n) { return uint32_t(next() % n); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  float uni(float a, float b) { return a + (b - a) * float(next() >> 40) * 0x1p-24f; }
};
enum Call : uint32_t {
  kClock2 = 1, kHandle, kObjTime, kWeaponOf, kBase, kFlagSet, kMode, kEntered, kVf23, kC7c0, kSelect, kTail650, kTail570, kMsg, kStanceAnim, kAnimTime, kWam, kFireAnim,
  kAdditive, kVar, kBatchA, kBatchB, kClear, kDone, kFireHandle, kOther, kFire, kRequest, kVf25, kVf26, kFireState, kFiringRequest, kListener,
};
constexpr size_t kState = kFiringSize, kWeapon = 0x700, kEntity = 0x440;
constexpr uint32_t kHandles[4] = {0x1001, 0x1002, 0x1003, 0x1004};  // the fire, additive and base animations' entities, and the graph's playing one

std::vector<uint32_t> g_log[2];
uint8_t* g_base = nullptr;
void Put(int side, std::initializer_list<uint32_t> v) { g_log[side].insert(g_log[side].end(), v); }
uint32_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }
template <class T> void Set(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T Get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}
void Fill(Rng& r, uint8_t* b, size_t n) {
  for (size_t k = 0; k + 8 <= n; k += 8) Set<uint64_t>(b, k, r.next());
}
uint32_t Rva(const void* p) { return uint32_t(uint64_t(p) - uint64_t(g_base)); }

alignas(16) uint8_t g_s[2][kState], g_mgr[2][0x940], g_w[2][kWeapon], g_alt[0x100], g_wcfg[0x300], g_ent[2][4][kEntity], g_actor[0x100], g_cache[0x200], g_holder[0x50],
    g_h48[0x1388], g_cfg[0x108], g_animObj[0x10], g_graph[0x100], g_aim[0x70], g_cacheMgr[0x10], g_wam[0x10], g_actorComp[0x10], g_c650[0x10], g_c570[0x10], g_aimComp[0x70],
    g_target[0x100], g_tc[0x190], g_def[0x100], g_request[0x40], g_obj[0x10], g_drv[2][0x150], g_dcache[0x100], g_tm[0x10], g_cls[0x10], g_slotObj[0x10];
uint64_t g_wvt[0x40], g_avt[0x40], g_animVt[0x10], g_compVt[0x10], g_defVt[4], g_mvt[0x40];

struct World {
  float clock2;
  bool obj;
  double objTime;
  bool weapon, actorComp, flag8000, hero1453, c650, c570, hip, animFlag18, animFlag8, graphDone, aimComp, alt, altA, altB, target, tc, tcTest, entIntOk, ent[4], canFire, tm, cls,
      isA, slotObj, vf32, vf54, vf35, requestOk, firingRequest;
  uint32_t modeClass, stanceAnim, vf14, newHandle, fireHandle, otherTrigger, wclass;
  int32_t entInt, slot;
  float rps, playingTime, animTime;
} g;

uint8_t* Entity(int side, uint32_t handle) {
  for (int i = 0; i < 4; ++i)
    if (handle == kHandles[i]) return g.ent[i] ? g_ent[side][i] : nullptr;
  return nullptr;
}
int Side(const uint8_t* s) { return s == g_s[0] ? 0 : (std::abort(), 0); }

// ---- the exe's stubs
MSABI float s_clock2() { return Put(0, {kClock2}), g.clock2; }
MSABI const uint8_t* s_handle(const uint32_t* h) { return Put(0, {kHandle, *h}), g.obj ? g_obj : nullptr; }
MSABI double s_objTime(const uint8_t* o) { return o == g_obj ? (Put(0, {kObjTime}), g.objTime) : (std::abort(), 0.0); }
const uint8_t* Find(const uint8_t* owner, const void* cls) {
  const uint32_t rva = Rva(cls);
  if (owner == g_target) return rva == 0xae9afe0 && g.tc ? g_tc : nullptr;
  if (owner != g_actor) std::abort();
  switch (rva) {
    case 0xb1f26d0: return g_cache;
    case 0xb1f1e20: return g.actorComp ? g_actorComp : nullptr;
    case 0xba9e3a0: return g_graph;
    case 0xb21c650: return g.c650 ? g_c650 : nullptr;
    case 0xae83570: return g.c570 ? g_c570 : nullptr;
    case 0xb21f680: return g.aimComp ? g_aimComp : nullptr;
    default: std::abort();
  }
}
MSABI const uint8_t* s_findFast(const uint8_t* p, const void* cls) { return Get<uint16_t>(p - 0x80, 0x88) ? Find(p - 0x80, cls) : (std::abort(), nullptr); }
MSABI const uint8_t* s_findSlow(const uint8_t* p, const void* cls) { return !Get<uint16_t>(p - 0x58, 0x88) ? Find(p - 0x58, cls) : (std::abort(), nullptr); }
MSABI uint8_t* s_weaponOf(const uint8_t* mgr, uint32_t handle) { return mgr == g_mgr[0] ? (Put(0, {kWeaponOf, handle}), g.weapon ? g_w[0] : nullptr) : (std::abort(), nullptr); }
MSABI void s_base(const uint8_t* s, const uint8_t* request) { s == g_s[0] && request == g_request ? Put(0, {kBase}) : std::abort(); }
MSABI void s_flagSet(const uint8_t* c, uint32_t mask) { c == g_actorComp ? Put(0, {kFlagSet, mask}) : std::abort(); }
MSABI uint8_t s_compFlag(const uint8_t* c, uint32_t mask) { return c == g_actorComp && mask == 0x8000 ? g.flag8000 : (std::abort(), 0); }
MSABI uint8_t s_animFlag(const uint8_t* c, uint32_t mask) { return c != g_animObj ? (std::abort(), 0) : mask == 0x180000 ? g.animFlag18 : mask == 0x8000 ? g.animFlag8 : (std::abort(), 0); }
MSABI const uint8_t* s_mode(const uint8_t* w, uint32_t index) { return w == g_w[0] ? (Put(0, {kMode, index}), g_def) : (std::abort(), nullptr); }
MSABI void s_entered(const uint8_t* w, uint32_t index) { w == g_w[0] ? Put(0, {kEntered, index}) : std::abort(); }
MSABI float s_rps(const uint8_t* w, uint32_t zero) { return w == g_w[0] && zero == 0 ? g.rps : (std::abort(), 0.0f); }
MSABI void s_vf23(const uint8_t* w, uint32_t index) { w == g_w[0] ? Put(0, {kVf23, index}) : std::abort(); }
MSABI uint32_t s_vf14(const uint8_t* w) { return w == g_w[0] ? g.vf14 : (std::abort(), 0u); }
MSABI const uint8_t* s_wclass(const uint8_t* w) { return w == g_w[0] ? g_base + g.wclass : (std::abort(), nullptr); }
MSABI uint32_t s_modeClass(const uint8_t*) { return g.modeClass; }
MSABI void s_c7c0(const uint8_t* mgr) { mgr == g_mgr[0] ? Put(0, {kC7c0}) : std::abort(); }
MSABI void s_selectLeft(const uint8_t* mgr, uint32_t index) { mgr == g_mgr[0] ? Put(0, {kSelect, 1, index}) : std::abort(); }
MSABI void s_selectRight(const uint8_t* mgr, uint32_t index, uint8_t one) { mgr == g_mgr[0] && one == 1 ? Put(0, {kSelect, 0, index}) : std::abort(); }
MSABI void s_tail650(const uint8_t* c) { c == g_c650 ? Put(0, {kTail650}) : std::abort(); }
MSABI void s_tail570(const uint8_t* c, uint32_t a, uint32_t b) { c == g_c570 && a == 0x99 && b == 0 ? Put(0, {kTail570}) : std::abort(); }
MSABI const uint32_t* s_ownHandle(const uint8_t* s, uint32_t* out) { return s == g_s[0] ? (*out = 0x1234567, out) : (std::abort(), nullptr); }
MSABI void s_message(const void*, uint32_t id, uint32_t handle) { handle == 0x1234567 ? Put(0, {kMsg, id}) : std::abort(); }
MSABI uint32_t s_stanceAnim(uint8_t* s, uint8_t* a, uint64_t zero, uint8_t* b) {
  if (s != g_s[0] || a != s + 0x198 || uint32_t(zero) != 0 || b != s + 0x15c) std::abort();
  return Put(0, {kStanceAnim}), g.stanceAnim;
}
MSABI uint8_t s_hero1453(const uint8_t* actor) { return actor == g_actor ? g.hero1453 : (std::abort(), 0); }
MSABI uint32_t* s_handleGet(const uint8_t* p, uint32_t* out, uint64_t) { return p == g_graph + 0x70 ? (*out = kHandles[3], out) : (std::abort(), nullptr); }
MSABI uint8_t* s_lookup(const void*, uint32_t handle) { return Entity(0, handle); }
MSABI float s_playingTime(const uint8_t* actor, const uint8_t* entity, uint32_t event) {
  return actor == g_actor && entity == Entity(0, kHandles[3]) && event == 0xf1e15095 ? g.playingTime : (std::abort(), 0.0f);
}
MSABI float s_animTime(const uint8_t* actor, uint32_t anim, uint32_t event) { return actor == g_actor && event == 0xf1e15095 ? (Put(0, {kAnimTime, anim}), g.animTime) : (std::abort(), 0.0f); }
MSABI uint8_t s_c6e0(const uint8_t* m) { return m == g_cacheMgr ? !g.hip : (std::abort(), 0); }
MSABI uint32_t s_wamGet(const uint8_t* w) { return w == g_wam ? 7u : (std::abort(), 0u); }
MSABI void s_wamSet(const uint8_t* w, uint32_t v) { w == g_wam && v == 7 ? Put(0, {kWam}) : std::abort(); }
MSABI void s_fireAnim(uint8_t* s, const uint8_t* graph) {
  if (graph != g_graph) std::abort();
  Put(Side(s), {kFireAnim, Get<uint32_t>(s, 0x138)});
  Set<uint32_t>(s, 0x114, g.newHandle);
}
MSABI void s_additive(uint8_t* s, const uint8_t* graph) { graph == g_graph ? Put(Side(s), {kAdditive, Get<uint32_t>(s, 0x13c)}) : std::abort(); }
MSABI void s_var(const uint8_t* entity, uint32_t name, uint8_t one) { entity == Entity(0, Get<uint32_t>(g_s[0], 0x114)) && one == 1 ? Put(0, {kVar, name}) : std::abort(); }
MSABI void s_batchA(const uint8_t* s, float dt) { s == g_s[0] ? Put(0, {kBatchA, Bits(dt)}) : std::abort(); }
MSABI void s_batchB(const uint8_t* s, float dt) { s == g_s[0] ? Put(0, {kBatchB, Bits(dt)}) : std::abort(); }
MSABI void s_clear(const uint8_t* graph, uint32_t v) { graph == g_graph ? Put(0, {kClear, v}) : std::abort(); }
MSABI uint8_t s_done(const uint8_t* graph, uint8_t slot) { return graph == g_graph ? (Put(0, {kDone, slot}), g.graphDone) : (std::abort(), 0); }
MSABI uint32_t s_fireHandle(const uint8_t* mgr, uint32_t handle) { return mgr == g_mgr[0] ? (Put(0, {kFireHandle, handle}), g.fireHandle) : (std::abort(), 0u); }
MSABI uint8_t* s_altWeapon(const uint8_t* mgr, const void* cls, uint64_t zero) { return mgr == g_mgr[0] && Rva(cls) == 0xba19920 && uint32_t(zero) == 0 ? (g.alt ? g_alt : nullptr) : (std::abort(), nullptr); }
MSABI uint8_t s_altA(const uint8_t* w) { return w == g_alt ? g.altA : (std::abort(), 0); }
MSABI uint8_t s_altB(const uint8_t* w) { return w == g_alt ? g.altB : (std::abort(), 0); }
MSABI const uint8_t* s_aimTarget(const uint8_t* c, uint32_t a, uint32_t b) { return c == g_aimComp && a == 0 && b == 0 ? (g.target ? g_target : nullptr) : (std::abort(), nullptr); }
MSABI uint8_t s_tcTest(const uint8_t* c) { return c == g_tc ? g.tcTest : (std::abort(), 0); }
MSABI uint8_t s_entInt(const uint8_t* entity, int32_t* out, uint32_t name) {
  if (entity != Entity(0, Get<uint32_t>(g_s[0], 0x114)) || name != 0x65df552d) std::abort();
  if (g.entIntOk) *out = g.entInt;
  return g.entIntOk;
}
MSABI uint32_t s_other(const uint8_t* mgr, uint32_t trigger, uint32_t handle) { return mgr == g_mgr[0] ? (Put(0, {kOther, trigger, handle}), g.otherTrigger) : (std::abort(), 0u); }
MSABI void s_fire(const uint8_t* w, uint32_t trigger) { Put(0, {kFire, w == g_alt ? 1u : w == g_w[0] ? 0u : (std::abort(), 0u), trigger}); }
MSABI void s_baseInit(const uint8_t* s) { s == g_s[0] ? void() : std::abort(); }
MSABI void s_listener(const uint8_t* s, const uint8_t*) { s == g_s[0] ? Put(0, {kListener}) : std::abort(); }
// check
MSABI uint8_t* s_proc(const uint8_t* holder) { return holder == g_holder ? g_s[0] : (std::abort(), nullptr); }
MSABI uint8_t* s_requestInit(uint8_t* request) { return std::memset(request, 0, 0x30), request; }
MSABI uint8_t s_canFire(const uint8_t* mgr) { return mgr == g_mgr[0] ? g.canFire : (std::abort(), 0); }
MSABI uint8_t s_request(const uint8_t* mgr, const void* cls, const uint8_t* request) {
  return mgr == g_mgr[0] && Rva(cls) == 0xb263bb0 ? (Put(0, {kRequest, request[0x26]}), g.requestOk) : (std::abort(), 0);
}
MSABI int32_t s_slotOf(const uint8_t* mgr, uint32_t handle) { return mgr == g_mgr[0] && handle == Get<uint32_t>(g_drv[0], 0x128) ? g.slot : (std::abort(), 0); }
MSABI const uint8_t* s_slotObject(const uint8_t* mgr, int32_t slot) { return mgr == g_mgr[0] && slot == g.slot ? (g.slotObj ? g_slotObj : nullptr) : (std::abort(), nullptr); }
MSABI const uint8_t* s_tmClass(const uint8_t* tm) { return tm == g_tm ? (g.cls ? g_cls : nullptr) : (std::abort(), nullptr); }
MSABI uint8_t s_isA(const uint8_t* cls, const void* of) { return cls == g_cls && Rva(of) == 0xb2503d0 ? g.isA : (std::abort(), 0); }
MSABI uint8_t s_vf32(const uint8_t*) { return g.vf32; }
MSABI uint8_t s_vf54(const uint8_t*, uint32_t zero) { return zero == 0 ? g.vf54 : (std::abort(), 0); }
MSABI uint8_t s_vf35(const uint8_t*) { return g.vf35; }
MSABI void s_vf25(const uint8_t* w, uint32_t trigger) { w == g_w[0] ? Put(0, {kVf25, trigger}) : std::abort(); }
MSABI void s_vf26(const uint8_t* w, uint32_t trigger) { w == g_w[0] ? Put(0, {kVf26, trigger}) : std::abort(); }
MSABI void s_fireState(const uint8_t* s) { s == g_s[0] ? Put(0, {kFireState}) : std::abort(); }
MSABI uint8_t s_firingRequest(const uint8_t* d) { return d == g_drv[0] ? (Put(0, {kFiringRequest}), g.firingRequest) : (std::abort(), 0); }

// ---- the port's side
struct Env final : FiringEnv {
  float Clock2() override { return Put(1, {kClock2}), g.clock2; }
  double InputTime() override { return *reinterpret_cast<double*>(g_base + 0xc10e6f8); }
  bool ObjectTime(uint32_t handle, double* t) override {
    Put(1, {kHandle, handle});
    if (!g.obj) return false;
    Put(1, {kObjTime});
    *t = g.objTime;
    return true;
  }
  double GameTime() override { return *reinterpret_cast<double*>(g_base + 0xc10e6e0); }
  uint8_t* Weapon(uint32_t handle) override { return Put(1, {kWeaponOf, handle}), g.weapon ? g_w[1] : nullptr; }
  const uint8_t* Config() override { return g_cfg; }
  void BaseEnter(const uint8_t*) override { Put(1, {kBase}); }
  void ActorFlagSet() override { Put(1, {kFlagSet, 0x4000000}); }
  const uint8_t* Mode(uint8_t*, uint32_t trigger) override { return Put(1, {kMode, trigger}), g_def; }
  void WeaponEntered(uint8_t*, uint32_t trigger) override { Put(1, {kEntered, trigger}); }
  float RoundsPerSecond(uint8_t*) override { return g.rps; }
  void WeaponVf23(uint8_t*, uint32_t trigger) override { Put(1, {kVf23, trigger}); }
  uint32_t ModeClass(const uint8_t*) override { return g.modeClass; }
  void ManagerF8f0Cleared() override { Put(1, {kC7c0}); }
  void SelectSlot(bool left, uint32_t index) override { Put(1, {kSelect, left, index}); }
  void EnterTail(uint8_t*) override {
    if (g.c650) Put(1, {kTail650});
    if (g.wclass != 0xba19e50 && g.wclass != 0xba19c40 && g.c570) Put(1, {kTail570});
    Put(1, {kMsg, 0xc38cf030});
  }
  uint32_t AimType() override { return Get<uint32_t>(g_aim, 0x68); }
  bool WeaponCfg221(uint8_t*) override { return g_wcfg[0x221]; }
  bool AnimFlag(uint32_t mask) override { return mask == 0x180000 ? g.animFlag18 : g.animFlag8; }
  uint32_t StanceAnim() override { return Put(1, {kStanceAnim}), g.stanceAnim; }
  bool ActorFlag8000() override { return g.actorComp && g.flag8000; }
  bool Hero1453e20() override { return g.hero1453; }
  float PlayingEventTime() override { return g.playingTime; }
  bool HipFire() override { return Get<uint64_t>(g_cache, 0xd8) != 0 && g.hip; }
  float AnimEventTime(uint32_t anim) override { return Put(1, {kAnimTime, anim}), g.animTime; }
  uint32_t GraphWord() override { return uint32_t(uint64_t(g_graph)); }
  uint32_t WeaponVf14(uint8_t*) override { return g.vf14; }
  uint32_t PlayingHandle() override { return kHandles[3]; }
  void WamPrepare() override { Put(1, {kWam}); }
  void FireAnim() override {
    Put(1, {kFireAnim, Get<uint32_t>(g_s[1], 0x138)});
    Set<uint32_t>(g_s[1], 0x114, g.newHandle);
  }
  void AdditiveAnim() override { Put(1, {kAdditive, Get<uint32_t>(g_s[1], 0x13c)}); }
  uint8_t* AnimEntity(uint32_t handle) override { return Entity(1, handle); }
  void EntityPrepare(uint8_t*) override {
    for (const uint32_t name : {0xbcb74ebfu, 0x6341694u, 0xe2e03384u, 0x5398d53bu, 0x3b8958d4u, 0x6db5aa73u, 0x5357f7e0u}) Put(1, {kVar, name});
  }
  void AnimBatches() override { Put(1, {kBatchA, 0u, kBatchB, 0u}); }
  void GraphClear(uint32_t v) override { Put(1, {kClear, v}); }
  uint64_t GraphMask(int which) override { return Get<uint64_t>(g_graph, which ? 0xa8 : 0xa0); }
  bool GraphDone(uint8_t slot) override { return Put(1, {kDone, slot}), g.graphDone; }
  uint32_t FireHandle(uint32_t handle) override { return Put(1, {kFireHandle, handle}), g.fireHandle; }
  bool AimComponent() override { return g.aimComp; }
  uint8_t* AltWeapon() override { return g.alt ? g_alt : nullptr; }
  bool AltA(uint8_t*) override { return g.altA; }
  bool AltB(uint8_t*) override { return g.altB; }
  uint32_t AimComponentType() override { return Get<uint32_t>(g_aimComp, 0x68); }
  bool AimTarget() override { return g.target; }
  const uint8_t* TargetComponent() override { return g.tc ? g_tc : nullptr; }
  bool TargetTest() override { return g.tcTest; }
  bool EntityInt(uint8_t*, uint32_t, int32_t* v) override {
    if (g.entIntOk) *v = g.entInt;
    return g.entIntOk;
  }
  uint32_t OtherTrigger(uint32_t trigger, uint32_t handle) override { return Put(1, {kOther, trigger, handle}), g.otherTrigger; }
  void WeaponFire(uint8_t* w, uint32_t trigger) override { Put(1, {kFire, w == g_alt ? 1u : 0u, trigger}); }
};
struct CheckEnv final : FiringCheckEnv {
  uint8_t* Weapon(uint32_t handle) override { return Put(1, {kWeaponOf, handle}), g.weapon ? g_w[1] : nullptr; }
  bool RequestIdleReady(uint8_t flags) override { return Put(1, {kRequest, flags}), g.requestOk; }
  bool ManagerCanFire() override { return g.canFire; }
  int32_t SlotOf(uint32_t) override { return g.slot; }
  void WeaponVf25(uint8_t*, uint32_t trigger) override { Put(1, {kVf25, trigger}); }
  void WeaponVf26(uint8_t*, uint32_t trigger) override { Put(1, {kVf26, trigger}); }
  void Fire() override { Put(1, {kFireState}); }
  bool FiringRequest() override { return Put(1, {kFiringRequest}), g.firingRequest; }
  bool HeroStateIsA() override { return g.tm && g.cls && g.isA; }
  const uint8_t* SlotObject(int32_t) override { return g.slotObj ? g_slotObj : nullptr; }
  bool ManagerVf32() override { return g.vf32; }
  bool ManagerVf54() override { return g.vf54; }
  bool ManagerVf35() override { return g.vf35; }
};

struct Tally {
  long bad = 0, shown = 0;
  void Show(const char* what, long i) {
    ++bad;
    if (shown++ >= 4) return;
    std::fprintf(stderr, "%s case %ld differs\n", what, i);
    for (int side = 0; side < 2; ++side) {
      std::fprintf(stderr, "  %s:", side ? "port" : "orig");
      for (uint32_t v : g_log[side]) std::fprintf(stderr, " %x", v);
      std::fprintf(stderr, "\n");
    }
    for (size_t k = 0; k < kState; ++k)
      if (g_s[0][k] != g_s[1][k]) std::fprintf(stderr, "  state +%#zx: %02x / %02x\n", k, g_s[0][k], g_s[1][k]);
  }
};
float Time(Rng& r) { return r.chance(4) ? __builtin_nanf("") : r.chance(25) ? -r.uni(0.0f, 1.0f) : r.uni(0.0f, 1.0f); }

// The world of a case: both sides' state, manager, weapon and animation entities equal, the clocks, the lookups' answers.
void Case(Rng& r) {
  g = {};
  Fill(r, g_s[0], kState);
  Fill(r, g_mgr[0], sizeof g_mgr[0]);
  Fill(r, g_w[0], kWeapon);
  Fill(r, g_wcfg, sizeof g_wcfg);
  Fill(r, g_cfg, sizeof g_cfg);
  Fill(r, g_def, sizeof g_def);
  Fill(r, g_aim, sizeof g_aim), Fill(r, g_aimComp, sizeof g_aimComp), Fill(r, g_tc, sizeof g_tc), Fill(r, g_graph, sizeof g_graph);
  for (auto& e : g_ent[0]) Fill(r, e, kEntity);
  for (size_t off = 0x30; off < sizeof g_cfg; off += 4) Set<float>(g_cfg, off, r.chance(25) ? -r.uni(0.0f, 1.0f) : r.chance(10) ? 0.0f : r.uni(0.0f, 1.0f));
  for (size_t off = 0x838; off < 0x850; off += 4) Set<float>(g_mgr[0], off, r.uni(0.0f, 1.0f));
  uint8_t* s = g_s[0];
  Set<uint64_t>(s, 0x10, uint64_t(g_actor));
  Set<uint64_t>(s, 0xf0, uint64_t(g_mgr[0]));
  s[0x108] = uint8_t(r.u(6));
  s[0x10a] = r.chance(60) ? uint8_t(8 | r.u(2)) : uint8_t(r.u(16));
  Set<float>(s, 0x10c, r.uni(0.0f, 5000.0f));
  for (int i = 0; i < 3; ++i) Set<uint32_t>(s, 0x114 + 4 * size_t(i), r.chance(85) ? kHandles[i] : 0);
  Set<uint32_t>(s, 0x124, r.chance(50) ? 8 : r.u(14));
  Set<uint32_t>(s, 0x138, r.chance(50) ? 0 : uint32_t(r.next()));
  Set<uint32_t>(s, 0x13c, r.chance(50) ? 0 : uint32_t(r.next()));
  for (const size_t off : {0x160, 0x16c}) Set<float>(s, off, Time(r));
  s[0x18c] = r.chance(40) ? 3 : uint8_t(r.u(6));
  Set<uint32_t>(s, 0x190, r.u(3));
  for (const size_t off : {0x128, 0x129, 0x194, 0x196}) s[off] = r.chance(50);
  s[0x195] = r.chance(85);
  g_mgr[0][0x888] = r.chance(40) ? 3 : uint8_t(r.u(6));
  if (r.chance(60)) g_mgr[0][0x745] &= uint8_t(~3);
  if (r.chance(50)) Set<uint32_t>(g_mgr[0], 0x864, 0);
  Set<uint32_t>(g_mgr[0], 0x6c + 0x28 * size_t(r.u(10)), Get<uint32_t>(s, 0x100) & 0xffff);
  Set<uint64_t>(g_mgr[0], 0, uint64_t(g_mvt));
  Set<uint16_t>(g_actor, 0x88, r.chance(50) ? 0 : 1);
  Set<uint64_t>(g_cache, 0x80, uint64_t(g_holder)), Set<uint64_t>(g_holder, 0x48, uint64_t(g_h48)), Set<uint64_t>(g_h48, 0x1380, uint64_t(g_cfg));
  Set<uint64_t>(g_cache, 0xa8, uint64_t(g_animObj)), Set<uint64_t>(g_cache, 0x50, uint64_t(g_graph)), Set<uint64_t>(g_cache, 0x128, uint64_t(g_aim));
  Set<uint64_t>(g_cache, 0xd8, r.chance(85) ? uint64_t(g_cacheMgr) : 0), Set<uint64_t>(g_cache, 0x1f0, uint64_t(g_wam));
  Set<uint32_t>(g_aim, 0x68, r.chance(50) ? 0 : r.u(4));
  Set<uint32_t>(g_aimComp, 0x68, r.chance(50) ? 0 : r.u(4));
  g_tc[0x181] = r.chance(70);
  Set<uint64_t>(g_w[0], 0, uint64_t(g_wvt)), Set<uint64_t>(g_w[0], 0x48, uint64_t(g_wcfg));
  g_wcfg[0x221] = r.chance(50);
  Set<float>(g_w[0], 0x6bc, Time(r));
  Set<uint64_t>(g_def, 0, uint64_t(g_defVt));
  Set<uint32_t>(g_def, 0xc, r.chance(40) ? 8 : r.u(14));
  if (r.chance(70)) Set<uint32_t>(g_def, 0x14, Get<uint32_t>(g_def, 0x14) & ~2u);
  Set<uint32_t>(g_def, 0x20, r.chance(20) ? 0x10 : r.u(0x11));
  if (r.chance(60)) Set<uint32_t>(g_def, 0x44, 0);
  if (r.chance(50)) Set<uint32_t>(g_def, 0xa4, 0);
  if (r.chance(50)) Set<uint32_t>(g_def, 0x94, 0);
  Set<uint32_t>(g_def, 0x60, r.u(3));
  g.weapon = true;
  g.modeClass = r.chance(80) ? kModeClass : 0x31cfefebu;
  g.clock2 = r.uni(0.0f, 5000.0f), g.obj = r.chance(80), g.objTime = double(Get<float>(s, 0x10c)) + double(r.uni(-0.2f, 1.2f));
  *reinterpret_cast<double*>(g_base + 0xc10e6f8) = double(r.uni(0.0f, 5000.0f)) * 1.0000001;
  *reinterpret_cast<double*>(g_base + 0xc10e6e0) = double(Get<float>(s, 0x10c)) + double(r.uni(-0.2f, 1.2f));
  g.actorComp = r.chance(85), g.flag8000 = r.chance(40), g.hero1453 = r.chance(50), g.c650 = r.chance(60), g.c570 = r.chance(60), g.hip = r.chance(50);
  g.animFlag18 = r.chance(50), g.animFlag8 = r.chance(50), g.graphDone = r.chance(50), g.aimComp = r.chance(80), g.alt = r.chance(50), g.altA = r.chance(60), g.altB = r.chance(60);
  g.target = r.chance(70), g.tc = r.chance(70), g.tcTest = r.chance(60), g.entIntOk = r.chance(70), g.entInt = r.chance(40) ? 0 : int32_t(r.u(5)) - 2;
  for (bool& e : g.ent) e = r.chance(80);
  g.stanceAnim = uint32_t(r.next()), g.vf14 = uint32_t(r.next()) & (r.chance(60) ? ~0x1000000u : ~0u), g.newHandle = r.chance(85) ? kHandles[r.u(4)] : 0;
  g.fireHandle = uint32_t(r.next()), g.otherTrigger = r.u(6);
  g.wclass = r.chance(20) ? 0xba19e50 : r.chance(20) ? 0xba19c40 : 0xba19920;
  g.rps = r.chance(10) ? 0.0f : r.chance(10) ? r.uni(-1e-10f, 1e-10f) : r.uni(-40.0f, 60.0f);
  g.playingTime = Time(r), g.animTime = Time(r);
  if (r.chance(3)) g.animTime *= 1e30f;
  std::memcpy(g_s[1], g_s[0], kState);
  Set<uint64_t>(g_s[1], 0xf0, uint64_t(g_mgr[1]));
  std::memcpy(g_mgr[1], g_mgr[0], sizeof g_mgr[0]);
  std::memcpy(g_w[1], g_w[0], kWeapon);
  std::memcpy(g_ent[1], g_ent[0], sizeof g_ent[0]);
  g_log[0].clear(), g_log[1].clear();
}
bool Same() {
  uint8_t a[kState], b[kState];
  std::memcpy(a, g_s[0], kState), std::memcpy(b, g_s[1], kState);
  std::memset(a + 0xf0, 0, 8), std::memset(b + 0xf0, 0, 8);
  return !std::memcmp(a, b, kState) && !std::memcmp(g_mgr[0], g_mgr[1], sizeof g_mgr[0]) && !std::memcmp(g_w[0], g_w[1], kWeapon) && !std::memcmp(g_ent[0], g_ent[1], sizeof g_ent[0]) &&
         g_log[0] == g_log[1];
}
WeaponManager& Mgr(int side) { return *reinterpret_cast<WeaponManager*>(g_mgr[side]); }

}  // namespace

int main(int argc, char** argv) {
  const long n = argc > 3 ? std::atol(argv[3]) : 1000000;
  Rng r{argc > 4 ? std::strtoull(argv[4], nullptr, 0) : 1};
  std::setvbuf(stdout, nullptr, _IOLBF, 0);
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  g_base = reinterpret_cast<uint8_t*>(o.exe.base);
  const auto patch = [&](uint64_t rva, auto fn) { o.exe.patch_jump(rva, (const void*)fn); };
  patch(0x34588b0, &s_clock2), patch(0x28a8970, &s_handle), patch(0x28a5340, &s_objTime), patch(0x29bd860, &s_findFast), patch(0x29bea20, &s_findSlow);
  patch(0x3747290, &s_weaponOf), patch(0x3673ab0, &s_base), patch(0x3737c80, &s_mode), patch(0x185a700, &s_entered), patch(0x115c7c0, &s_c7c0);
  patch(0x115cac0, &s_selectLeft), patch(0x115cb20, &s_selectRight), patch(0x1013280, &s_tail650), patch(0x418b20, &s_tail570), patch(0x29ba730, &s_ownHandle);
  patch(0x2a3eea0, &s_message), patch(0x146f590, &s_stanceAnim), patch(0x1453e20, &s_hero1453), patch(0x28d2480, &s_handleGet), patch(0x28b6720, &s_lookup);
  patch(0x3257000, &s_playingTime), patch(0x32570a0, &s_animTime), patch(0x115c6e0, &s_c6e0), patch(0xfb9650, &s_wamGet), patch(0xfbb0a0, &s_wamSet);
  patch(0x146f1c0, &s_fireAnim), patch(0x146f0e0, &s_additive), patch(0x28db0d0, &s_var), patch(0x28daca0, &s_var), patch(0x1470990, &s_batchA), patch(0x14702a0, &s_batchB);
  patch(0x28cae60, &s_clear), patch(0x8f3b90, &s_done), patch(0x115cfe0, &s_fireHandle), patch(0x1896e70, &s_altWeapon), patch(0x1882390, &s_altA), patch(0x1881770, &s_altB);
  patch(0x10481a0, &s_aimTarget), patch(0xb84120, &s_tcTest), patch(0x28d8bf0, &s_entInt), patch(0x115bfe0, &s_other), patch(0x1472140, &s_baseInit), patch(0x29b9ef0, &s_listener);
  patch(0x3674340, &s_proc), patch(0x1471f10, &s_requestInit), patch(0x3746dc0, &s_slotOf), patch(0x3747230, &s_slotObject), patch(0x11377b0, &s_tmClass), patch(0x29ba530, &s_isA);
  patch(0x146e350, &s_firingRequest);
  const auto slot = [](uint64_t* vt, size_t off, auto fn) { vt[off / 8] = uint64_t(fn); };
  slot(g_wvt, 0x70, &s_vf14), slot(g_wvt, 0x180, &s_rps), slot(g_wvt, 0xb8, &s_vf23), slot(g_wvt, 0x48, &s_wclass), slot(g_wvt, 0xc0, &s_fire), slot(g_wvt, 0xc8, &s_vf25),
      slot(g_wvt, 0xd0, &s_vf26);
  slot(g_avt, 0xc0, &s_fire), slot(g_animVt, 0x60, &s_animFlag), slot(g_compVt, 0x50, &s_flagSet), slot(g_compVt, 0x60, &s_compFlag), slot(g_defVt, 8, &s_modeClass);
  slot(g_mvt, 0x108, &s_canFire), slot(g_mvt, 0x1d0, &s_request), slot(g_mvt, 0x100, &s_vf32), slot(g_mvt, 0x1b0, &s_vf54), slot(g_mvt, 0x118, &s_vf35);
  Set<uint64_t>(g_alt, 0, uint64_t(g_avt)), Set<uint64_t>(g_animObj, 0, uint64_t(g_animVt)), Set<uint64_t>(g_actorComp, 0, uint64_t(g_compVt));
  Env env;

  {  // ---- time
    const auto time = o.fn<MSABI float (*)(const uint8_t*)>(0x3676890);
    Tally t;
    long clock[4] = {}, zero = 0;
    for (long i = 0; i < n; ++i) {
      Case(r);
      const uint8_t* ts = g_s[0] + 0x108;
      clock[ts[2] & 2 ? 0 : ts[2] & 4 ? 1 : (ts[2] & 8) && g.obj ? 2 : 3]++;
      const float a = time(ts), b = TimedStateTime(*reinterpret_cast<TimedState*>(g_s[1] + 0x108), env);
      zero += a == 0.0f;
      if (Bits(a) != Bits(b) || !Same()) t.Show("time", i);
    }
    std::printf("time 0x3676890: %ld cases, %ld mismatches (clock 0x34588b0 %ld, the input time %ld, the object's %ld, the game time %ld; 0 for a set in the future %ld)\n", n,
                t.bad, clock[0], clock[1], clock[2], clock[3], zero);
    if (t.bad) return 1;
  }
  {  // ---- init
    const auto init = o.fn<MSABI void (*)(uint8_t*)>(0x146e870);
    Tally t;
    for (long i = 0; i < n; ++i) {
      Case(r);
      init(g_s[0]);
      FiringInit(g_s[1], 0x1234567, env);
      g_log[0].erase(std::remove(g_log[0].begin(), g_log[0].end(), uint32_t(kListener)), g_log[0].end());
      if (!Same()) t.Show("init", i);
    }
    std::printf("init 0x146e870: %ld cases, %ld mismatches\n", n, t.bad);
    if (t.bad) return 1;
  }
  {  // ---- timers
    const auto timers = o.fn<MSABI void (*)(uint8_t*, const uint8_t*, uint32_t)>(0x146f900);
    Tally t;
    long stance[6] = {}, hip = 0, still = 0, phase[5] = {}, noAnim = 0, rated = 0;
    for (long i = 0; i < n; ++i) {
      Case(r);
      const uint32_t result = r.chance(60) ? 1 : r.u(10);
      timers(g_s[0], g_def, result);
      FiringTimers(g_s[1], Mgr(1), g_def, result, env);
      const uint8_t* s = g_s[1];
      still += s[0x195] == 0;
      if (s[0x195]) stance[s[0x18c] < 5 ? s[0x18c] : 5]++;
      hip += s[0x195] && s[0x18c] != 2 && g.hip && Get<uint64_t>(g_cache, 0xd8) && g_wcfg[0x221] && Get<uint32_t>(g_aim, 0x68) == 0;
      phase[s[0x108] < 5 ? s[0x108] : 0]++;
      noAnim += s[0x195] && s[0x129] == 0 && Get<uint32_t>(s, 0x160) == 0;
      for (const uint32_t v : g_log[1]) rated += v == kVar;
      if (!Same()) t.Show("timers", i);
    }
    std::printf("timers 0x146f900: %ld cases, %ld mismatches (not animated %ld; stance 0 %ld, 1 %ld, 2 %ld, 3 %ld, 4 %ld, other %ld; the hip fire's path %ld; phase 1 %ld, 3 %ld, "
                "4 %ld; a fire time of 0 where the animation is needed %ld; entity variables set %ld)\n", n, t.bad, still, stance[0], stance[1], stance[2], stance[3], stance[4],
                stance[5], hip, phase[1], phase[3], phase[4], noAnim, rated);
    if (t.bad) return 1;
  }
  {  // ---- enter
    const auto enter = o.fn<MSABI void (*)(uint8_t*, const uint8_t*)>(0x146ec80);
    Tally t;
    long nine = 0, left = 0, selected = 0, cleared = 0, least = 0;
    for (long i = 0; i < n; ++i) {
      Case(r);
      g.actorComp = true;  // OnEnter reads the component 0xb1f1e20 without a test
      Fill(r, g_request, sizeof g_request);
      Set<uint16_t>(g_request, 0x23, r.chance(80) ? uint16_t(Get<uint32_t>(g_s[0], 0x100)) : uint16_t(r.next()));
      Set<uint32_t>(g_request, 0x26, r.chance(60) ? 1 : r.chance(50) ? 9 : r.u(10));
      enter(g_s[0], g_request);
      FiringEnter(g_s[1], Mgr(1), g_request, env);
      nine += Get<uint32_t>(g_request, 0x26) == 9, left += Get<uint32_t>(g_s[1], 0x190) == 1, least += Bits(Get<float>(g_s[1], 0x170)) == 0x3d086595;
      for (size_t k = 0; k < g_log[1].size(); ++k) selected += g_log[1][k] == kSelect && k > 0 && g_log[1][k - 1] != kVar, cleared += g_log[1][k] == kC7c0;
      if (!Same()) t.Show("enter", i);
    }
    std::printf("enter 0x146ec80: %ld cases, %ld mismatches (the result 9 %ld; the left hand %ld; a manager slot selected %ld; +0x8f0 bit 2 cleared %ld; the least interval "
                "%ld)\n", n, t.bad, nine, left, selected, cleared, least);
    if (t.bad) return 1;
  }
  {  // ---- update
    const auto update = o.fn<MSABI void (*)(uint8_t*, float)>(0x1470ff0);
    Tally t;
    long phase[4] = {}, fired = 0, alt = 0, ended = 0, pending = 0, other = 0, exact = 0;
    for (long i = 0; i < n; ++i) {
      Case(r);
      uint8_t* s = g_s[0];
      s[0x108] = r.chance(70) ? 3 : uint8_t(r.u(6));
      if (r.chance(50)) s[0x18c] = g_mgr[0][0x888];
      if (r.chance(30)) Set<float>(s, 0x160, r.uni(0.0f, 0.2f));
      g.weapon = r.chance(90);
      // the boundaries: a fire time or a length of exactly the phase's time, or of 0
      std::memcpy(g_s[1] + 0x100, s + 0x100, kState - 0x100);
      const float now = TimedStateTime(*reinterpret_cast<TimedState*>(g_s[1] + 0x108), env);
      g_log[1].clear();
      for (const size_t off : {0x160, 0x16c}) {
        if (r.chance(15)) Set<float>(s, off, now), ++exact;
        else if (r.chance(8)) Set<float>(s, off, r.chance(50) ? 0.0f : -0.0f);
      }
      std::memcpy(g_s[1] + 0x100, s + 0x100, kState - 0x100);
      g_mgr[1][0x888] = g_mgr[0][0x888];
      const uint8_t before = s[0x108], wasPending = s[0x194];
      phase[before >= 1 && before <= 3 ? before : 0]++;
      update(s, 1.0f / 60.0f);
      FiringUpdate(g_s[1], Mgr(1), env);
      for (size_t k = 0; k < g_log[1].size(); ++k) fired += g_log[1][k] == kFire, alt += g_log[1][k] == kFire && g_log[1][k + 1] == 1, other += g_log[1][k] == kOther;
      ended += before == 3 && g_s[1][0x108] == 4, pending += before == 3 && wasPending && g_s[1][0x194];
      if (!Same()) t.Show("update", i);
    }
    std::printf("update 0x1470ff0 / 0x146f3d0: %ld cases, %ld mismatches (phase 1 %ld, 2 %ld, 3 %ld, other %ld; the shot fired %ld, by the other weapon %ld, another trigger "
                "%ld; still pending %ld; phase 4 from 3 %ld; a fire time or length equal to the phase's time %ld)\n", n, t.bad, phase[1], phase[2], phase[3], phase[0], fired, alt, other,
                pending, ended, exact);
    if (t.bad) return 1;
  }
  {  // ---- check
    patch(0x146f3d0, &s_fireState);
    const auto check = o.fn<MSABI uint8_t (*)(uint8_t*)>(0x1471710);
    CheckEnv cenv;
    Tally t;
    long taken = 0, again = 0, idle = 0, key = 0, release = 0;
    for (long i = 0; i < n; ++i) {
      Case(r);
      Fill(r, g_drv[0], sizeof g_drv[0]);
      Fill(r, g_slotObj, sizeof g_slotObj);
      uint8_t* d = g_drv[0];
      Set<uint64_t>(d, 0x48, uint64_t(g_holder)), Set<uint64_t>(d, 0x110, uint64_t(g_dcache)), Set<uint64_t>(d, 0x120, uint64_t(g_mgr[0]));
      g.tm = r.chance(85), g.cls = r.chance(85), g.isA = r.chance(50);
      Set<uint64_t>(g_dcache, 0xb8, g.tm ? uint64_t(g_tm) : 0);
      Set<uint32_t>(d, 0x134, r.chance(40) ? 0 : r.chance(60) ? 1 : r.u(4));
      Set<uint32_t>(d, 0x140, r.u(6));
      Set<uint32_t>(d, 0x144, r.chance(40) ? 8 : r.chance(50) ? 3 + r.u(2) * (1 + 7 * r.u(2)) : r.u(14));
      d[0x148] = r.chance(40);
      g_s[0][0x108] = g_s[1][0x108] = r.chance(60) ? 3 : uint8_t(r.u(6));
      g.weapon = r.chance(92), g.requestOk = !g.weapon || r.chance(60), g.canFire = r.chance(75), g.slot = r.chance(15) ? -1 : int32_t(r.u(10)), g.slotObj = r.chance(85);
      g.vf32 = r.chance(70), g.vf54 = r.chance(50), g.vf35 = r.chance(50), g.firingRequest = r.chance(60);
      g_w[0][0x188 + 0x38 * size_t(Get<uint32_t>(d, 0x140))] = g_w[1][0x188 + 0x38 * size_t(Get<uint32_t>(d, 0x140))] = uint8_t(r.u(4));
      const uint32_t slotKey = (uint32_t(Get<uint16_t>(g_slotObj, 8)) & 0x7ff) << 20 | (Get<uint32_t>(g_slotObj, 0xc) & 0xfffff);
      if (r.chance(50)) Set<uint32_t>(d, 0x12c, slotKey);
      if (r.chance(50)) g_mgr[0][0x934] &= uint8_t(~4), g_mgr[1][0x934] &= uint8_t(~4);
      std::memcpy(g_drv[1], d, sizeof g_drv[0]);
      const uint8_t a = check(d);
      FiringLocal& local = *reinterpret_cast<FiringLocal*>(g_drv[1] + 0x128);
      const bool b = FiringCheck(local, g_s[1], Mgr(1), cenv);
      taken += b, again += b && local.reentered && g_log[1].back() == kFiringRequest;
      for (size_t k = 0; k + 1 < g_log[1].size(); ++k) idle += g_log[1][k] == kRequest && k + 2 == g_log[1].size() && b, release += g_log[1][k] == kVf25 || g_log[1][k] == kVf26;
      key += g.slotObj && g.slot != -1 && slotKey == Get<uint32_t>(d, 0x12c);
      uint8_t x[sizeof g_drv[0]], y[sizeof g_drv[0]];
      std::memcpy(x, d, sizeof x), std::memcpy(y, g_drv[1], sizeof y);
      std::memset(x + 0x120, 0, 8), std::memset(y + 0x120, 0, 8);
      if ((a != 0) != b || std::memcmp(x, y, sizeof x) || !Same()) t.Show("check", i);
    }
    std::printf("check 0x1471710 / 0x146e150: %ld cases, %ld mismatches (a state requested %ld: HeroWeaponStateFiring again %ld, IdleReady %ld; the slot's key equal %ld; a "
                "release handled %ld)\n", n, t.bad, taken, again, idle, key, release);
    if (t.bad) return 1;
  }
  return 0;
}
