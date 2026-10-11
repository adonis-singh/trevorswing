// Oracle test of HeroStateSyncedThrow's processor (vf10 0x1276370, OnEnter 0x12763c0, OnExit 0x12765a0) and Local (vf10
// 0x1277670, CheckTransitions 0x1277a40, OnExit 0x1277a70) (port/state/synced_throw.cpp, msm2/state_synced_throw.h):
// the originals from Spider-Man2.exe next to the port on random instance bytes, transition data, cache objects and engine
// answers. Every engine call is a logging stub (HeroState_InitProcessor 0x119deb0, State_OnEnter 0x3673ab0, 0x34d2e50,
// 0x28a8970, 0x351f9a0, 0x1032080, 0x28a42c0, the component lookups 0x29bd860 / 0x29bea20 with 0x1013280 / 0x1595e50 /
// 0x1595d30, 0x1276ab0, self vf +0x30, 0x103a110 / 0x103c0f0, 0x10baf60, 0x3b5ec0, StateProcessorBase::vf13 0x3674a80,
// 0x3520050, 0xab2650, 0x29bd730, the pose object's vf +0x58, HeroStateLocal_InitDriver 0x119f2a0, 0x11a0420,
// HeroStateBaseLocal_OnExit 0x119f330, 0x10dab70, 0x10478d0, 0xf26f10, 0x1089220); compares the instance bytes after each
// function, the fake objects the functions write (the mover's +0x77c, the cache objects' bytes) and the call logs.
// Usage: state_synced_throw_oracle <recordings> <test set> [cases]
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_synced_throw.h"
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
  bool chance(int pct) { return int(next() % 100) < pct; }
};

enum Call : uint32_t {
  kInitProc = 1, kEnterBase, kHandleId, kEntity, kRegister, kListInit, kAddMgr, kFind, kTracking, kSturdyOn, kSetup, kVf6,
  kCamOn, kCamOff, kLock, kAnim, kExitBase, kUnregister, kWebEnd, kRelease, kPose, kSturdyOff, kInitDriver, kTransitions,
  kExitLocal, kCall138, kCall128, kCall168, kCall1a8, kCache60, kFacing,
};

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t self[0x188] = {}, cache[0x300] = {}, actor[0x100] = {}, object[0x40] = {}, camera[0x20] = {},
                      lockObj[0x20] = {}, webLines[0x20] = {}, mover[0x800] = {}, pose[0x20] = {}, c138[0x20] = {},
                      c128[0x20] = {}, c1a8[0x20] = {}, c60[0x20] = {}, c168[0x20] = {}, c188[0x100] = {}, c160[0x100] = {},
                      mgrObj[0x40] = {}, data[0x50] = {};
  const void* selfVt[0x40] = {};
  const void* poseVt[0x20] = {};
  const void* c60Vt[0x20] = {};
  bool vf6, transitions, foundTracking, foundSturdy;
  uint32_t listCount;
  uint64_t entityAnswer;
} c;

int who = 0;  // 0 original, 1 port
void put_bytes(const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T> void val(T v) { put_bytes(&v, sizeof v); }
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
uint64_t img() { return ts::Oracle::get().exe.base; }
uint32_t rva(const void* p) { return uint32_t(uint64_t(p) - img()); }

// ---- the originals' callees (logging stubs)
MSABI void s_initProc(void* s) { need(s == c.self), val(kInitProc); }
MSABI void s_enterBase(void* s, const uint8_t* d) { need(s == c.self && d == c.data), val(kEnterBase); }
MSABI uint32_t* s_handleId(const uint8_t* h, uint32_t* out) {
  val(kHandleId), put_bytes(h, 8);
  *out = ld<uint32_t>(h) * 3 + 1;
  return out;
}
MSABI void* s_entity(const uint32_t* id) {
  val(kEntity), val(*id);
  return reinterpret_cast<void*>(*id ? c.entityAnswer : 0);
}
MSABI void s_register(void* actor, void* entity) { need(actor == c.actor), val(kRegister), val(uint64_t(entity)); }
MSABI void* s_addMgr(void* actor, const void* cls, const uint8_t* list) {
  need(actor == c.actor);
  val(kAddMgr), val(rva(cls)), put_bytes(list, 0x10);
  return c.mgrObj;
}
MSABI void* s_find1(void* a, const void* cls) {
  need(a == c.actor + 0x80);
  val(kFind), val(uint32_t(1)), val(rva(cls));
  return rva(cls) == 0xb21c650 ? (c.foundTracking ? (void*)c.camera : nullptr) : (c.foundSturdy ? (void*)c.lockObj : nullptr);
}
MSABI void* s_find2(void* a, const void* cls) {
  need(a == c.actor + 0x58);
  val(kFind), val(uint32_t(2)), val(rva(cls));
  return rva(cls) == 0xb21c650 ? (c.foundTracking ? (void*)c.camera : nullptr) : (c.foundSturdy ? (void*)c.lockObj : nullptr);
}
MSABI void s_tracking(void* comp) { need(comp == c.camera), val(kTracking); }
MSABI void s_sturdyOn(void* comp) { need(comp == c.lockObj), val(kSturdyOn); }
MSABI void s_sturdyOff(void* comp) { need(comp == c.lockObj), val(kSturdyOff); }
MSABI void s_setup(void* s) { need(s == c.self), val(kSetup); }
MSABI bool s_vf6(void* s) { return need(s == c.self), val(kVf6), c.vf6; }
MSABI void s_camOn(void* cam) { need(cam == c.camera), val(kCamOn); }
MSABI void s_camOff(void* cam) { need(cam == c.camera), val(kCamOff); }
MSABI void s_lock(void* l, uint32_t one) { need(l == c.lockObj), val(kLock), val(one); }
MSABI void s_anim(void* actor, uint32_t anim) { need(actor == c.actor), val(kAnim), val(anim); }
MSABI void s_exitBase(void* s, uint64_t next) { need(s == c.self), val(kExitBase), val(next); }
MSABI void s_unregister(void* actor, void* entity) { need(actor == c.actor), val(kUnregister), val(uint64_t(entity)); }
MSABI void s_webEnd(void* w, uint32_t kind, uint32_t flag) { need(w == c.webLines), val(kWebEnd), val(kind), val(flag); }
MSABI void s_release(void* h) { val(kRelease), val(uint32_t(reinterpret_cast<uint8_t*>(h) - c.self)); }
MSABI void s_poseVf58(void* p, uint32_t arg) { need(p == c.pose), val(kPose), val(arg); }
MSABI void s_initDriver(void* s) { need(s == c.self), val(kInitDriver); }
MSABI bool s_transitions(void* s, void* trans, int32_t m1, uint32_t zero) {
  need(s == c.self && trans == c.self + 0x148);
  val(kTransitions), val(m1), val(zero);
  return c.transitions;
}
MSABI void s_exitLocal(void* s) { need(s == c.self), val(kExitLocal); }
MSABI void s_call138(void* o) { need(o == c.c138), val(kCall138); }
MSABI void s_call128(void* o) { need(o == c.c128), val(kCall128); }
MSABI void s_call168(void* o) { need(o == c.c168), val(kCall168); }
MSABI void s_call1a8(void* o, uint32_t zero) { need(o == c.c1a8), val(kCall1a8), val(zero); }
MSABI void s_cache60(void* o, uint32_t a, uint32_t b) { need(o == c.c60), val(kCache60), val(a), val(b); }

// ---- the port's env
struct Port final : SyncedThrowEnv {
  void InitProcessorBase() override { val(kInitProc); }
  void EnterBase(const uint8_t*) override { val(kEnterBase); }
  uint32_t HandleId(const uint8_t* h) override {
    val(kHandleId), put_bytes(h, 8);
    return ld<uint32_t>(h) * 3 + 1;
  }
  Vec3 ActorFacing() override {
    const uint8_t* o = ld<uint64_t>(c.actor) ? c.object : reinterpret_cast<const uint8_t*>(img() + 0xa019980);
    return ld<Vec3>(o + 0x20);
  }
  uint64_t Entity(uint32_t id) override { return val(kEntity), val(id), id ? c.entityAnswer : 0; }
  void RegisterTarget(uint64_t e) override { val(kRegister), val(e); }
  uint32_t AddWebLineManager(uint32_t id) override {
    uint8_t list[0x10] = {};  // 0x1032080's zeroed list, the id as its first entry, count 1, flag +0xf
    put<uint32_t>(list, id), put<uint32_t>(list + 8, 1), list[0xf] = 1;
    val(kAddMgr), val(uint32_t(0xb21e980)), put_bytes(list, 0x10);
    return ld<uint32_t>(c.mgrObj + 0x1c);
  }
  void TrackingSenseOn() override {
    val(kFind), val(uint32_t(ld<uint16_t>(c.actor + 0x88) > 0 ? 1 : 2)), val(uint32_t(0xb21c650));
    if (c.foundTracking) val(kTracking);
  }
  void SturdyOn() override {
    val(kFind), val(uint32_t(ld<uint16_t>(c.actor + 0x88) > 0 ? 1 : 2)), val(uint32_t(0xb6b7610));
    if (c.foundSturdy) val(kSturdyOn);
  }
  void SetupManager() override { val(kSetup); }
  bool Vf6() override { return val(kVf6), c.vf6; }
  void CombatCamera(bool on) override { val(on ? kCamOn : kCamOff); }
  void AbilityLock() override { val(kLock), val(uint32_t(1)); }
  void SetAnim(uint32_t a) override { val(kAnim), val(a); }
  void ExitBase(uint64_t next) override { val(kExitBase), val(next); }
  void UnregisterTarget(uint64_t e) override { val(kUnregister), val(e); }
  bool HasWebLines() override { return ld<uint64_t>(c.cache + 0x2e8) != 0; }
  void WebLineEnd(uint32_t kind, uint32_t flag) override { val(kWebEnd), val(kind), val(flag); }
  void ReleaseHandle(size_t off) override { val(kRelease), val(uint32_t(off)); }
  bool HasMover() override { return ld<uint64_t>(c.cache + 0xf8) != 0; }
  void MoverClearBits(uint32_t keep) override { put<uint32_t>(c.mover + 0x77c, ld<uint32_t>(c.mover + 0x77c) & keep); }
  bool HasPose() override { return ld<uint64_t>(c.cache + 0xa8) != 0; }
  void PoseCall(uint32_t arg) override { val(kPose), val(arg); }
  void SturdyOff() override {
    val(kFind), val(uint32_t(ld<uint16_t>(c.actor + 0x88) > 0 ? 1 : 2)), val(uint32_t(0xb6b7610));
    if (c.foundSturdy) val(kSturdyOff);
  }
  void InitDriverBase() override { val(kInitDriver); }
  bool Transitions() override { return val(kTransitions), val(int32_t(-1)), val(uint32_t(0)), c.transitions; }
  void ExitLocalBase() override { val(kExitLocal); }
  bool Has(uint32_t off) override { return ld<uint64_t>(c.cache + off) != 0; }
  void CacheCall(uint32_t off) override { val(off == 0x138 ? kCall138 : off == 0x128 ? kCall128 : kCall168); }
  void CacheCall0(uint32_t) override { val(kCall1a8), val(uint32_t(0)); }
  void CacheVf58() override { val(kCache60), val(uint32_t(1)), val(uint32_t(3)); }
  void CacheClearBit() override { c.c188[0xd8] &= 0xfe; }
  void CacheClearByte() override { c.c160[0x94] = 0; }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_synced_throw_oracle"};
  Rng r(44);
  const std::pair<uint32_t, const void*> patches[] = {
      {0x119deb0, (const void*)&s_initProc},   {0x3673ab0, (const void*)&s_enterBase}, {0x34d2e50, (const void*)&s_handleId},
      {0x28a8970, (const void*)&s_entity},     {0x351f9a0, (const void*)&s_register},  {0x28a42c0, (const void*)&s_addMgr},
      {0x29bd860, (const void*)&s_find1},      {0x29bea20, (const void*)&s_find2},     {0x1013280, (const void*)&s_tracking},
      {0x1595e50, (const void*)&s_sturdyOn},   {0x1595d30, (const void*)&s_sturdyOff}, {0x1276ab0, (const void*)&s_setup},
      {0x103a110, (const void*)&s_camOn},      {0x103c0f0, (const void*)&s_camOff},    {0x10baf60, (const void*)&s_lock},
      {0x3b5ec0, (const void*)&s_anim},        {0x3674a80, (const void*)&s_exitBase},  {0x3520050, (const void*)&s_unregister},
      {0xab2650, (const void*)&s_webEnd},      {0x29bd730, (const void*)&s_release},   {0x119f2a0, (const void*)&s_initDriver},
      {0x11a0420, (const void*)&s_transitions}, {0x119f330, (const void*)&s_exitLocal}, {0x10dab70, (const void*)&s_call138},
      {0x10478d0, (const void*)&s_call128},    {0x1089220, (const void*)&s_call168},   {0xf26f10, (const void*)&s_call1a8},
  };
  for (auto [a, fn] : patches) o.exe.patch_jump(a, fn);
  c.selfVt[0x30 / 8] = (const void*)&s_vf6;
  c.poseVt[0x58 / 8] = (const void*)&s_poseVf58;
  c.c60Vt[0x58 / 8] = (const void*)&s_cache60;
  put64(c.self, c.selfVt);
  put64(c.pose, c.poseVt);
  put64(c.c60, c.c60Vt);
  put64(c.self + 0x10, c.actor);
  put64(c.self + 0xf0, c.cache);
  put64(c.self + 0x128, c.cache);  // the Local's cache pointer
  put64(c.cache + 0x110, c.camera);
  put64(c.cache + 0xf0, c.lockObj);

  auto o_init = o.fn<MSABI void (*)(void*)>(0x1276370);
  auto o_enter = o.fn<MSABI void (*)(void*, const void*)>(0x12763c0);
  auto o_exit = o.fn<MSABI void (*)(void*, uint64_t)>(0x12765a0);
  auto o_linit = o.fn<MSABI void (*)(void*)>(0x1277670);
  auto o_lcheck = o.fn<MSABI bool (*)(void*)>(0x1277a40);
  auto o_lexit = o.fn<MSABI void (*)(void*)>(0x1277a70);
  uint8_t* fallback = &o.exe.ref<uint8_t>(0xa019980);
  Port port;
  SyncedThrowProc p;
  SyncedThrowLocal l;
  static const uint32_t specials[] = {0, 0x80000000, 0x7fc00000, 0x3f800000, 0xbf800000};
  for (int i = 0; i < n; ++i) {
    for (int w = 0; w < 0x188; w += 8) put<uint64_t>(c.self + w, r.next());
    put64(c.self, c.selfVt), put64(c.self + 0x10, c.actor), put64(c.self + 0xf0, c.cache), put64(c.self + 0x128, c.cache);
    for (int w = 0; w < 0x100; w += 8) put<uint64_t>(c.actor + w, r.next());
    put64(c.actor, r.chance(70) ? c.object : nullptr);
    put<uint16_t>(c.actor + 0x88, r.chance(50) ? 0 : 1);
    for (int w = 0; w < 0x40; w += 8) put<uint64_t>(c.object + w, r.next()), put<uint64_t>(fallback + w, r.next());
    for (int w = 0; w < 0x50; w += 8) put<uint64_t>(c.data + w, r.next());
    for (int w = 0; w < 3; w++)  // a zero / NaN / ordinary throw direction
      if (r.chance(60)) put<uint32_t>(c.data + 0x2c + 4 * w, specials[r.next() % 5]);
    for (int w = 0; w < 0x20; w += 8) put<uint64_t>(c.mgrObj + w, r.next());
    for (int w = 0; w < 0x800; w += 8) put<uint64_t>(c.mover + w, r.next());
    for (int w = 0; w < 0x100; w += 8) put<uint64_t>(c.c188 + w, r.next()), put<uint64_t>(c.c160 + w, r.next());
    put64(c.cache + 0x2e8, r.chance(60) ? c.webLines : nullptr);
    put64(c.cache + 0xf8, r.chance(60) ? c.mover : nullptr);
    put64(c.cache + 0xa8, r.chance(60) ? c.pose : nullptr);
    put64(c.cache + 0x138, r.chance(60) ? c.c138 : nullptr);
    put64(c.cache + 0x128, r.chance(60) ? c.c128 : nullptr);
    put64(c.cache + 0x1a8, r.chance(60) ? c.c1a8 : nullptr);
    put64(c.cache + 0x60, r.chance(60) ? c.c60 : nullptr);
    put64(c.cache + 0x168, r.chance(60) ? c.c168 : nullptr);
    put64(c.cache + 0x188, r.chance(60) ? c.c188 : nullptr);
    put64(c.cache + 0x160, r.chance(60) ? c.c160 : nullptr);
    c.vf6 = r.chance(50), c.transitions = r.chance(50), c.foundTracking = r.chance(70), c.foundSturdy = r.chance(70);
    c.entityAnswer = r.next() | 1;
    for (auto& l2 : c.log) l2.clear();
    const uint64_t next = r.next();

    // run the original on the instance bytes, then the port on a copy of the same start
    uint8_t start[0x188], mover0[0x800], c188[0x100], c160[0x100];
    std::memcpy(start, c.self, sizeof start), std::memcpy(mover0, c.mover, sizeof mover0);
    std::memcpy(c188, c.c188, sizeof c188), std::memcpy(c160, c.c160, sizeof c160);
    const int fn = i % 6;
    uint8_t wantSelf[0x188], wantMover[0x800], want188[0x100], want160[0x100];
    bool wantRet = false;
    who = 0;
    if (fn == 0) o_init(c.self);
    if (fn == 1) o_enter(c.self, c.data);
    if (fn == 2) o_exit(c.self, next);
    if (fn == 3) o_linit(c.self);
    if (fn == 4) wantRet = o_lcheck(c.self);
    if (fn == 5) o_lexit(c.self);
    std::memcpy(wantSelf, c.self, sizeof wantSelf), std::memcpy(wantMover, c.mover, sizeof wantMover);
    std::memcpy(want188, c.c188, sizeof want188), std::memcpy(want160, c.c160, sizeof want160);
    std::memcpy(c.self, start, sizeof start), std::memcpy(c.mover, mover0, sizeof mover0);
    std::memcpy(c.c188, c188, sizeof c188), std::memcpy(c.c160, c160, sizeof c160);
    who = 1;
    bool gotRet = false;
    if (fn < 3) {
      std::memcpy(p.b, c.self, 0x148);
      if (fn == 0) StInit(p, port);
      if (fn == 1) StOnEnter(p, c.data, port);
      if (fn == 2) StOnExit(p, next, port);
      std::memcpy(c.self, p.b, 0x148);
    } else {
      std::memcpy(l.b, c.self, 0x188);
      if (fn == 3) StlInit(l, port);
      if (fn == 4) gotRet = StlCheckTransitions(l, port);
      if (fn == 5) StlOnExit(l, port);
      std::memcpy(c.self, l.b, 0x188);
    }
    static const char* names[] = {"vf10 0x1276370", "OnEnter 0x12763c0", "OnExit 0x12765a0", "Local vf10 0x1277670",
                                  "Local CheckTransitions 0x1277a40", "Local OnExit 0x1277a70"};
    k.eq_bytes({c.self, sizeof wantSelf}, wantSelf, names[fn], i);
    k.eq_bytes({c.mover, sizeof wantMover}, wantMover, "mover bits", i);
    k.eq_bytes({c.c188, sizeof want188}, want188, "cache +0x188 object", i);
    k.eq_bytes({c.c160, sizeof want160}, want160, "cache +0x160 object", i);
    k.eq_bytes(c.log[1], c.log[0], "engine calls", i);
    if (fn == 4) k.eq_u32(gotRet, wantRet, "CheckTransitions result", i);
  }
  return k.report();
}
