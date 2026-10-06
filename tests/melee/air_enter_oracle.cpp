// Oracle test of the HeroStateMeleeAir processor OnEnter 0x1242f30 and its post callback 0x1244140
// (port/state/melee_air_enter.cpp) against Spider-Man2.exe on random processors, requests and moves. Compared: the
// processor (0x4e8), the HeroWAMUser and the anim component images, and the ordered log of every stubbed call with its
// arguments (HeroStateJump_OnEnter 0x12db620 and the melee start 0x10b87a0 included, the SyncedAnimManagerGamePrius
// init data at its creation). Original: 0x4b0f80 and 0x3098730.
// Usage: melee_air_enter_oracle <recordings dir> <test set file> [cases]
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <vector>

#include "common.h"
#include "msm2/state_melee_air_enter.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;

#define MSABI __attribute__((ms_abi))

namespace {

using namespace melee_test;

constexpr int kT = 3;
const uint32_t kHandles[kT] = {(0x11u << 20) | 0x101, (0x22u << 20) | 0x202, (0x33u << 20) | 0x303};
constexpr uint32_t kHero = (0x123u << 20) | 0x45678u;
constexpr int kM = 2;
const uint32_t kMoves[kM] = {0x1001, 0x2002};

alignas(16) uint8_t g_proc[0x4e8], g_procP[0x4e8], g_req[0xc0];
alignas(16) uint8_t g_hero[0x100], g_tact[kT][0x100], g_heroXf[0x80], g_tXf[kT][0x80];
alignas(16) uint8_t g_cache[0x300], g_user[0x190], g_userP[0x190], g_anim[0x100], g_animP[0x100];
alignas(16) uint8_t g_move[kM][0x1c0], g_def[kM][0x470], g_var[kM][0x40], g_hst[kM][0x70], g_hstList[kM][0x20];
alignas(16) uint8_t g_app[0x10], g_drv[0x10], g_drvState[0x10], g_knock[kT][0x60], g_wt[kT][0x10], g_impact[0x10],
    g_synced[0x20], g_dodge[0x10], g_mgr[0x10], g_c228[0x10];
void* g_vtHst[16];
void* g_vtApp[16];
float g_heroPos[3];
uint32_t g_assetWord;

struct World {
  bool exists[kT], hasXf[kT], knock[kT], wt[kT], wtFlag[kT];
  bool knockAdd, hstAir, app65, drv, webRush, heroXf, impact, rate;
  float cfg[4], len;
  uint32_t anim, syncedHandle;
  uint8_t j474, j4e4;
} W;

int TargetOfActor(const void* a) {
  for (int i = 0; i < kT; i++)
    if (a == g_tact[i]) return i;
  return a ? -2 : -1;
}
int MoveIndex(uint32_t h) {
  for (int i = 0; i < kM; i++)
    if (kMoves[i] == h) return i;
  return -1;
}

int g_err, g_errLine;
#define ERR (g_err++, g_errLine = __LINE__)
std::vector<uint64_t> g_log;
void Log(uint64_t tag, uint64_t a = 0, uint64_t b = 0, uint64_t c = 0) {
  g_log.push_back(tag);
  g_log.push_back(a);
  g_log.push_back(b);
  g_log.push_back(c);
}
uint64_t Bits(float f) { return __builtin_bit_cast(uint32_t, f); }
const uint8_t* g_procRun;  // the processor the current run works on (original or port)

// ---- stubs ----
MSABI void* s_move(const uint32_t* h) {
  const int i = MoveIndex(*h);
  return i >= 0 ? g_move[i] : nullptr;
}
MSABI void* s_handle(const uint32_t* h) {
  if (*h == kHero) return g_hero;
  for (int i = 0; i < kT; i++)
    if (kHandles[i] == *h) return W.exists[i] ? g_tact[i] : nullptr;
  return nullptr;
}
MSABI uint8_t s_isA(void* o, uint32_t hash) {
  for (int k = 0; k < kM; k++)
    if (o == g_hst[k]) {
      if (hash != 0xa8b625e1) ERR;
      return W.hstAir;
    }
  if (o == g_app) {
    if (hash != 0x65f62a4b) ERR;
    return W.app65;
  }
  ERR;
  return 0;
}
MSABI void s_space(uint8_t* s, const uint8_t* xf, const void* ident, uint64_t z) {
  if (s != g_procRun + 0x4b0 || ident != ts::Oracle::get().exe.at(0xa019980) || z) ERR;
  Log(0x10, reinterpret_cast<uint64_t>(xf));
}
MSABI void s_spaceSub(uint8_t* s, const uint8_t* xf, uint32_t sub, const char* a, const char* b) {
  if (s != g_procRun + 0x4b0 || a != (const char*)ts::Oracle::get().exe.at(0x52fa863) || b != a) ERR;
  Log(0x11, reinterpret_cast<uint64_t>(xf), sub);
}
MSABI void s_animReset(uint8_t* a, uint32_t l) {
  if (a != g_anim) ERR;
  Log(0x12, l);
}
MSABI void s_animRate(uint8_t* a, float r, uint32_t l) {
  if (a != g_anim) ERR;
  Log(0x13, Bits(r), l);
}
MSABI void s_stance(uint8_t* u, uint32_t s) {
  if (u != g_user) ERR;
  Log(0x14, s);
}
MSABI void s_userAttack(uint8_t* u, uint8_t* t, const uint8_t* dir, uint32_t m, uint8_t noStance) {
  if (u != g_user || dir != g_req + 0xa8) ERR;
  Log(0x15, uint64_t(int64_t(TargetOfActor(t))), m, noStance);
}
MSABI void s_jumpEnter(uint8_t* p, const uint8_t* q) {
  if (p != g_proc || q != g_req) ERR;
  Log(0x16);
  p[0x474] = W.j474;
  p[0x4e4] ^= W.j4e4;
}
MSABI void* s_drvState(void* d, uint32_t z) {
  if (d != g_drv || z) ERR;
  return W.drv ? g_drvState : nullptr;
}
MSABI uint8_t s_classIsA(void* o, const void* cls) {
  if (o != g_drvState || cls != ts::Oracle::get().exe.at(0xb23f8f0)) ERR;
  return W.webRush;
}
MSABI const float* s_heroPos(const uint8_t* p) {
  if (p != g_proc) ERR;
  return g_heroPos;
}
MSABI uint32_t* s_handleGet(uint8_t* slot, uint32_t* out, uint32_t z) {
  if (slot != g_anim + 0x70 || z) ERR;
  *out = W.anim;
  return out;
}
MSABI void* s_asset(void* reg, uint32_t h) {
  if (reg != ts::Oracle::get().exe.at(0xba9da60) || h != W.anim) ERR;
  return &g_assetWord;
}
MSABI void s_cfgBegin(void*, uint8_t* actor, void* asset, float z, float big) {
  if (actor != g_hero || asset != &g_assetWord || z != 0.0f || big != 1e30f) ERR;
  Log(0x17);
}
MSABI float s_cfgFloat(void*, uint32_t hash) {
  Log(0x18, hash);
  switch (hash) {
    case 0x737a70ab: return W.cfg[0];
    case 0x5c8c0ec0: return W.cfg[1];
    case 0x581166e2: return W.cfg[2];
    case 0x2bb08463: return W.cfg[3];
  }
  ERR;
  return 0;
}
MSABI float s_len(uint8_t* a, uint32_t z) {
  if (a != g_anim || z) ERR;
  Log(0x19);
  return W.len;
}
MSABI uint8_t s_rate(uint8_t* hero, uint8_t* t, float time, const uint8_t* space) {
  if (hero != g_hero || space != g_proc + 0x4b0) ERR;
  Log(0x1a, uint64_t(int64_t(TargetOfActor(t))), Bits(time));
  return W.rate;
}
MSABI void s_moveFlag(uint8_t* hero, uint32_t bits) {
  if (hero != g_hero) ERR;
  Log(0x1b, bits);
}
MSABI void s_collScale(uint8_t* hero, float v) {
  if (hero != g_hero) ERR;
  Log(0x1c, Bits(v));
}
MSABI void s_ignore(uint8_t* hero, uint8_t* t) {
  if (hero != g_hero) ERR;
  if (!t) return;  // 0x351f9a0 does nothing for a null target
  Log(0x1d, uint64_t(int64_t(TargetOfActor(t))));
}
MSABI void s_ignoreAll(uint8_t* hero, uint8_t* t) {
  if (hero != g_hero) ERR;
  if (!t) return;  // 0x351fa10 does nothing for a null target
  Log(0x1e, uint64_t(int64_t(TargetOfActor(t))));
}
MSABI void* s_find(uint8_t* table, const void* cls) {
  const uint64_t c = reinterpret_cast<uint64_t>(cls) - ts::Oracle::get().exe.base;
  uint8_t* actor = table - 0x58;
  if (actor == g_hero && c == 0xae905c0) return W.impact ? g_impact : nullptr;
  const int i = TargetOfActor(actor);
  if (i >= 0 && c == 0xae3caf0) return W.knock[i] ? g_knock[i] : nullptr;
  if (i >= 0 && c == 0xb2173d0) return W.wt[i] ? g_wt[i] : nullptr;
  ERR;
  return nullptr;
}
std::vector<uint64_t> g_initTargets;
MSABI void* s_addComp(uint8_t* a, const void* cls, const uint8_t* init) {
  const uint64_t c = reinterpret_cast<uint64_t>(cls) - ts::Oracle::get().exe.base;
  if (c == 0xae3caf0) {
    const int i = TargetOfActor(a);
    if (i < 0 || init) ERR;
    return W.knockAdd ? g_knock[i] : nullptr;
  }
  if (c != 0xb87e080 || a != g_hero) ERR;
  Log(0x20, get<uint32_t>(init, 8), get<uint32_t>(init, 0x20), get<uint32_t>(init, 0x24));
  Log(0x21, get<uint32_t>(init, 0x28), get<uint32_t>(init, 0x2c), init[0x30]);
  Log(0x22, get<uint32_t>(init, 0x48), g_initTargets.size());
  for (uint64_t t : g_initTargets) g_log.push_back(t);
  put<uint32_t>(g_synced, 0x1c, W.syncedHandle);
  return g_synced;
}
MSABI void s_knockUp(uint8_t* c) {
  for (int i = 0; i < kT; i++)
    if (c == g_knock[i]) return Log(0x23, uint64_t(i));
  ERR;
}
MSABI void* s_event(void*, uint64_t hash, uint64_t sender, const uint32_t* recip, uint64_t a5, uint64_t, uint64_t,
                    uint64_t, uint64_t a9, uint64_t, uint64_t, uint64_t, uint64_t) {
  Log(0x24, uint32_t(hash), uint32_t(sender), recip ? *recip : 0xffffffffu);
  Log(0x25, a5 & 0xffffffff, a9 & 0xff);
  static uint8_t ev[0x200];
  return ev;
}
MSABI void s_c228Move(uint8_t* c, uint32_t m, uint32_t self) {
  if (c != g_c228) ERR;
  Log(0x26, m, self);
}
MSABI void s_c228NoTarget(uint8_t* c, uint32_t self, uint8_t f) {
  if (c != g_c228) ERR;
  Log(0x27, self, f);
}
MSABI uint8_t s_wtFlag(uint8_t* c) {
  for (int i = 0; i < kT; i++)
    if (c == g_wt[i]) return W.wtFlag[i];
  ERR;
  return 0;
}
MSABI void* s_initCtor(uint8_t* p) {
  std::memset(p, 0, 0x50);
  g_initTargets.clear();
  return p;
}
MSABI uint8_t s_initInit(uint8_t* p) {
  put<uint32_t>(p, 0x48, 3);
  put<uint32_t>(p, 0x28, 0x5555);
  return 1;
}
MSABI void s_nop(void*) {}
MSABI void s_initTarget(uint8_t*, uint32_t t, uint32_t anim, uint32_t sub) {
  g_initTargets.push_back(t);
  g_initTargets.push_back(anim);
  g_initTargets.push_back(sub);
}
MSABI void s_syncUser(uint8_t* u, uint8_t* c, const uint8_t* list, uint32_t n) {
  if (u != g_user || c != g_synced) ERR;
  Log(0x28, reinterpret_cast<uint64_t>(list), n);
}
MSABI void s_syncHero(uint8_t* c, uint32_t h) {
  if (c != g_synced) ERR;
  Log(0x29, h);
}
MSABI void s_syncAction(uint8_t* c, uint32_t n) {
  if (c != g_synced) ERR;
  Log(0x2a, n);
}
MSABI void s_syncAir(uint8_t* c, uint32_t h) {
  if (c != g_synced) ERR;
  Log(0x2b, h);
}
MSABI uint8_t s_meleeStart(uint8_t* m, uint32_t move, uint32_t f) {
  if (m != g_mgr) ERR;
  Log(0x2c, move, f);
  return 1;
}
MSABI void s_dodge(uint8_t* d, uint32_t kind, uint32_t t, const float* dir, uint8_t one) {
  if (d != g_dodge || kind != 0xe || one != 1) ERR;
  Log(0x2d, t, Bits(dir[0]) | Bits(dir[1]) << 32, Bits(dir[2]));
}
MSABI void s_impact(uint8_t* c, uint8_t one) {
  if (c != g_impact || one != 1) ERR;
  Log(0x2e);
}
MSABI void s_register(uint8_t* p, const uint8_t* cb) {
  const auto& e = ts::Oracle::get().exe;
  if (p != g_proc || get<const void*>(cb, 0) != e.at(0x1244140) || get<uint64_t>(cb, 8) ||
      get<uint32_t>(cb, 0x10) || get<uint64_t>(cb, 0x18) != e.ref<uint64_t>(0xba4d980) || get<uint64_t>(cb, 0x20) ||
      get<uint32_t>(cb, 0x28))
    ERR;
  Log(0x2f);
}
MSABI uint32_t* s_actorHandle(const uint8_t* comp, uint32_t* out) {
  const uint8_t* actor = get<const uint8_t*>(comp, 0x10);
  *out = uint32_t(get<uint16_t>(actor, 8) & 0x7ff) << 20 | (get<uint32_t>(actor, 0xc) & 0xfffff);
  return out;
}
MSABI void* s_comp(const uint32_t* h) { return *h == W.syncedHandle && *h ? g_synced : nullptr; }
MSABI void s_finisher(uint8_t* c, uint32_t h) {
  if (c != g_synced) ERR;
  Log(0x30, h);
}

struct Env final : MeleeAirEnterEnv {
  const uint8_t* MoveOf(uint32_t h) override { return static_cast<const uint8_t*>(s_move(&h)); }
  uint64_t Actor(uint32_t h) override { return reinterpret_cast<uint64_t>(s_handle(&h)); }
  const uint8_t* Transform(uint64_t a) override { return get<const uint8_t*>(reinterpret_cast<void*>(a), 0); }
  uint64_t HeroActor() override { return reinterpret_cast<uint64_t>(g_hero); }
  uint32_t HeroHandle() override { return kHero; }
  Vec3 HeroPosition() override { return {g_heroPos[0], g_heroPos[1], g_heroPos[2]}; }
  bool IsA(const void* o, uint32_t h) override { return s_isA(const_cast<void*>(o), h); }
  void TargetSpace(uint8_t*, const uint8_t* xf) override { Log(0x10, reinterpret_cast<uint64_t>(xf)); }
  void TargetSpaceSub(uint8_t*, const uint8_t* xf, uint32_t sub) override {
    Log(0x11, reinterpret_cast<uint64_t>(xf), sub);
  }
  void AnimReset(uint32_t l) override { Log(0x12, l); }
  uint32_t& AnimFlags() override { return *reinterpret_cast<uint32_t*>(g_animP + 0x74); }
  void AnimRate(float r, uint32_t l) override { Log(0x13, Bits(r), l); }
  uint32_t AnimHandle() override { return W.anim; }
  uint64_t AnimAsset(uint32_t) override { return 1; }
  void ConfigBegin(uint64_t a) override {
    if (a != 1) ERR;
    Log(0x17);
  }
  float ConfigFloat(uint32_t h) override { return s_cfgFloat(nullptr, h); }
  float AnimLength() override {
    Log(0x19);
    return W.len;
  }
  wamuser::HeroWAMUser& User() override { return *reinterpret_cast<wamuser::HeroWAMUser*>(g_userP); }
  void UserStance(uint32_t s) override { Log(0x14, s); }
  void UserAttack(uint64_t t, const uint8_t* dir, uint32_t m, bool noStance) override {
    if (dir != g_req + 0xa8) ERR;
    Log(0x15, uint64_t(int64_t(TargetOfActor(reinterpret_cast<void*>(t)))), m, noStance);
  }
  void JumpOnEnter() override {
    Log(0x16);
    g_procP[0x474] = W.j474;
    g_procP[0x4e4] ^= W.j4e4;
  }
  bool FromWebRush() override { return W.drv && W.webRush; }
  bool RateScale(uint64_t t, float time, const uint8_t* space) override {
    if (space != g_procP + 0x4b0) ERR;
    Log(0x1a, uint64_t(int64_t(TargetOfActor(reinterpret_cast<void*>(t)))), Bits(time));
    return W.rate;
  }
  void MoveDataFlag(uint32_t b) override { Log(0x1b, b); }
  void CollisionScale(float v) override { Log(0x1c, Bits(v)); }
  void IgnoreTarget(uint64_t t) override {
    if (t) Log(0x1d, uint64_t(int64_t(TargetOfActor(reinterpret_cast<void*>(t)))));
  }
  void IgnoreTargetAll(uint64_t t) override {
    if (t) Log(0x1e, uint64_t(int64_t(TargetOfActor(reinterpret_cast<void*>(t)))));
  }
  void TargetKnockUp(uint64_t t) override {
    const int i = TargetOfActor(reinterpret_cast<void*>(t));
    if (W.knock[i] || W.knockAdd) Log(0x23, uint64_t(i));
  }
  void PostJumpToAir() override {
    Log(0x24, 0xdefc3ae9, kHero, 0xffffffffu);
    Log(0x25, 0, 1);
  }
  void Cache228Move(uint32_t m, uint32_t self) override { Log(0x26, m, self); }
  void Cache228NoTarget(uint32_t self, bool f) override { Log(0x27, self, f); }
  bool TargetWamFlag(uint64_t t) override {
    const int i = TargetOfActor(reinterpret_cast<void*>(t));
    return W.wt[i] && W.wtFlag[i];
  }
  uint32_t SyncedAnimCreate(const SyncedAnimInit& in) override {
    Log(0x20, in.animClass, in.f20, in.f24);
    Log(0x21, in.clear28 ? 0 : 0x5555, uint32_t(in.mode), in.f30);
    Log(0x22, uint32_t(in.f48), in.targets.size() * 3);
    for (const auto& t : in.targets) {
      g_log.push_back(t.target);
      g_log.push_back(t.anim);
      g_log.push_back(t.subLocation);
    }
    return W.syncedHandle;
  }
  void SyncedAnimUser(const uint8_t* l, uint32_t n) override { Log(0x28, reinterpret_cast<uint64_t>(l), n); }
  void SyncedAnimHero(uint32_t h) override { Log(0x29, h); }
  void SyncedAnimAction(uint32_t n) override { Log(0x2a, n); }
  void SyncedAnimAirCombo(uint32_t h) override { Log(0x2b, h); }
  void MeleeStart(uint32_t m, uint32_t f) override { Log(0x2c, m, f); }
  void DodgeStart(uint32_t t, const Vec3& d) override { Log(0x2d, t, Bits(d.x) | Bits(d.y) << 32, Bits(d.z)); }
  void ImpactWindow() override {
    if (W.impact) Log(0x2e);
  }
  void RegisterCallback() override { Log(0x2f); }
  void SyncedAnimFinisher(uint32_t c, uint32_t h) override {
    if (c == W.syncedHandle && c) Log(0x30, h);
  }
};

void RandomXf(uint8_t* x, Rng& r) {
  for (int i = 0; i < 0x80 / 4; i++) put<float>(x, 4 * i, r.chance(97) ? r.uni(-3.0f, 3.0f) : r.f(3.0f));
  for (int i = 0; i < 3; i++) put<float>(x, 0x30 + 4 * i, r.chance(95) ? r.uni(-50, 50) : r.f(10.0f));
  put<float>(x, 0x78, r.chance(80) ? r.uni(0.5f, 2.0f) : r.f(2.0f));
}
uint32_t RandomHandle(Rng& r) {
  const uint64_t k = r.next() % 6;
  return k < kT ? kHandles[k] : k == 3 ? 0 : k == 4 ? 0x5005 : kHandles[0];
}

void RandomCase(Rng& r) {
  for (int i = 0; i < kT; i++) {
    W.exists[i] = r.chance(85), W.hasXf[i] = r.chance(85), W.knock[i] = r.chance(50), W.wt[i] = r.chance(70);
    W.wtFlag[i] = r.chance(50);
    put<void*>(g_tact[i], 0, W.hasXf[i] ? g_tXf[i] : nullptr);
    RandomXf(g_tXf[i], r);
  }
  W.knockAdd = r.chance(50), W.app65 = r.chance(50), W.drv = r.chance(70), W.webRush = r.chance(20);
  W.heroXf = r.chance(90), W.impact = r.chance(60), W.rate = r.chance(50);
  for (float& c : W.cfg) c = r.chance(30) ? -1.0f : r.f(3.0f);
  W.len = r.f(3.0f);
  W.anim = uint32_t(r.next()), W.syncedHandle = r.chance(90) ? uint32_t(r.next() | 1) : 0;
  W.j474 = uint8_t(r.next()), W.j4e4 = r.chance(50) ? 0 : uint8_t(r.next());
  put<void*>(g_hero, 0, W.heroXf ? g_heroXf : nullptr);
  RandomXf(g_heroXf, r);
  for (float& v : g_heroPos) v = r.chance(95) ? r.uni(-50, 50) : r.f(10.0f);
  for (int k = 0; k < kM; k++) {
    uint8_t* m = g_move[k];
    uint8_t* d = g_def[k];
    for (auto& b : g_move[k]) b = uint8_t(r.next());
    for (auto& b : g_def[k]) b = uint8_t(r.next());
    for (auto& b : g_var[k]) b = uint8_t(r.next());
    for (auto& b : g_hst[k]) b = uint8_t(r.next());
    put<uint32_t>(m, 0x60, RandomHandle(r));
    put<uint32_t>(m, 0x64, RandomHandle(r));
    put<int32_t>(m, 0x68, int32_t(r.next() % 4));
    put<const void*>(m, 0x90, d);
    put<const void*>(m, 0x98, g_var[k]);
    put<int32_t>(m, 0xac, r.chance(30) ? 5 : int32_t(r.next() % 8));
    put<const void*>(m, 0x138 + 0x28, g_app);
    put<const void*>(d, 0x268 + 0x28, g_app);
    put<const void*>(d, 0x258, g_hst[k]);
    for (size_t o : {0x1f2, 0x451}) d[o] = r.chance(60) ? 0 : 1;
    put<void*>(g_hst[k], 0, g_vtHst);
    g_hst[k][0x31] = r.chance(50), g_hst[k][0x40] = r.chance(50);
    put<int32_t>(g_hst[k], 0x4c, r.chance(50) ? 0 : int32_t(r.next() % 5));
    if (r.chance(50)) {
      put<const void*>(g_hst[k], 0x58, g_hstList[k]);
    } else {
      const int64_t off = g_hstList[k] - (g_hst[k] + 0x58);
      put<uint64_t>(g_hst[k], 0x58, 0xffffffff00000000ull | uint32_t(int32_t(off)));
    }
  }
  for (auto& b : g_proc) b = uint8_t(r.next());
  put<void*>(g_proc, 0x10, g_hero);
  put<void*>(g_proc, 0x48, g_drv);
  put<void*>(g_proc, 0xf0, g_cache);
  for (auto& b : g_req) b = uint8_t(r.next());
  const int mk = int(r.next() % kM);
  put<uint32_t>(g_req, 0x9c, kMoves[mk]);
  if (r.chance(50)) put<uint32_t>(g_req, 0xa4, 0);
  for (int i = 0; i < 3; i++) put<float>(g_req, 0xa8 + 4 * i, r.chance(40) ? 0.0f : r.chance(20) ? 0.01f : r.f(1.0f));
  g_req[0xb5] = uint8_t(r.next() % 3), g_req[0xb6] = r.chance(50);
  if (r.chance(50)) put<uint32_t>(g_req, 0xb7, 0);
  // HeroStateType must be Air when a target resolves (the original reads its +0x4c untested).
  const int32_t n = get<int32_t>(g_move[mk], 0x68);
  const uint32_t first = n > 0 ? get<uint32_t>(g_move[mk], 0x60) : 0;
  W.hstAir = s_handle(&first) || r.chance(70);
  for (auto& b : g_user) b = uint8_t(r.next());
  for (auto& b : g_anim) b = uint8_t(r.next());
  put<void*>(g_cache, 0x50, g_anim);
  put<void*>(g_cache, 0x168, g_dodge);
  put<void*>(g_cache, 0x178, g_mgr);
  put<void*>(g_cache, 0x1f0, g_user);
  put<void*>(g_cache, 0x228, g_c228);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ThreadSetup();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"melee_air_enter_oracle"};
  Rng r(11);
  const auto& e = o.exe;
  e.patch_jump(0xfbe2c0, (const void*)&s_move);
  e.patch_jump(0x28a8970, (const void*)&s_handle);
  e.patch_jump(0x2afae80, (const void*)&s_space);
  e.patch_jump(0x2afa600, (const void*)&s_spaceSub);
  e.patch_jump(0x28cb150, (const void*)&s_animReset);
  e.patch_jump(0x28ce590, (const void*)&s_animRate);
  e.patch_jump(0xfbb0a0, (const void*)&s_stance);
  e.patch_jump(0xfbb590, (const void*)&s_userAttack);
  e.patch_jump(0x12db620, (const void*)&s_jumpEnter);
  e.patch_jump(0x3674330, (const void*)&s_drvState);
  e.patch_jump(0x29ba530, (const void*)&s_classIsA);
  e.patch_jump(0x29ba760, (const void*)&s_heroPos);
  e.patch_jump(0x28d2480, (const void*)&s_handleGet);
  e.patch_jump(0x28b6720, (const void*)&s_asset);
  e.patch_jump(0x3256630, (const void*)&s_cfgBegin);
  e.patch_jump(0x3256e90, (const void*)&s_cfgFloat);
  e.patch_jump(0x28cc330, (const void*)&s_len);
  e.patch_jump(0x1248fc0, (const void*)&s_rate);
  e.patch_jump(0x35206b0, (const void*)&s_moveFlag);
  e.patch_jump(0x3520520, (const void*)&s_collScale);
  e.patch_jump(0x351f9a0, (const void*)&s_ignore);
  e.patch_jump(0x351fa10, (const void*)&s_ignoreAll);
  e.patch_jump(0x29bea20, (const void*)&s_find);
  e.patch_jump(0x29bd860, (const void*)&s_find);
  e.patch_jump(0x28a42c0, (const void*)&s_addComp);
  e.patch_jump(0x848f20, (const void*)&s_knockUp);
  e.patch_jump(0x2a3eea0, (const void*)&s_event);
  e.patch_jump(0x10536a0, (const void*)&s_c228Move);
  e.patch_jump(0x1053560, (const void*)&s_c228NoTarget);
  e.patch_jump(0xfdde50, (const void*)&s_wtFlag);
  e.patch_jump(0x1c6c910, (const void*)&s_initCtor);
  e.patch_jump(0x1c6c9e0, (const void*)&s_initInit);
  e.patch_jump(0x1c6c9d0, (const void*)&s_nop);
  e.patch_jump(0x1c6c950, (const void*)&s_nop);
  e.patch_jump(0x369cf80, (const void*)&s_initTarget);
  e.patch_jump(0xfb9900, (const void*)&s_syncUser);
  e.patch_jump(0x369cc80, (const void*)&s_syncHero);
  e.patch_jump(0x16ed1a0, (const void*)&s_syncAction);
  e.patch_jump(0x369e3f0, (const void*)&s_syncAir);
  e.patch_jump(0x10b87a0, (const void*)&s_meleeStart);
  e.patch_jump(0x1088d40, (const void*)&s_dodge);
  e.patch_jump(0xaf7d50, (const void*)&s_impact);
  e.patch_jump(0x29b9ef0, (const void*)&s_register);
  e.patch_jump(0x29ba730, (const void*)&s_actorHandle);
  e.patch_jump(0x29bd7b0, (const void*)&s_comp);
  e.patch_jump(0x369e170, (const void*)&s_finisher);
  g_vtHst[0x40 / 8] = (void*)&s_isA;
  g_vtApp[0x40 / 8] = (void*)&s_isA;
  put<void*>(g_app, 0, g_vtApp);
  put<uint16_t>(g_hero, 8, 0x123);
  put<uint32_t>(g_hero, 0xc, 0x45678);
  put<uint16_t>(g_hero, 0x88, 0);
  for (int i = 0; i < kT; i++) {
    put<uint16_t>(g_tact[i], 8, uint16_t(kHandles[i] >> 20));
    put<uint32_t>(g_tact[i], 0xc, kHandles[i] & 0xfffff);
    put<uint16_t>(g_tact[i], 0x88, 0);
  }
  e.ref<float>(0xac3cc60) = -1048576.0f;
  e.ref<float>(0xac3cc64) = -1048576.0f;
  e.ref<float>(0xac3cc68) = -1048576.0f;
  e.ref<int32_t>(0xac3cc6c) = 0;
  e.ref<uint32_t>(0xc349cf0) = 0;

  const auto oEnter = o.fn<MSABI void (*)(void*, const void*)>(0x1242f30);
  const auto oCallback = o.fn<MSABI void (*)(void*)>(0x1244140);
  Env env;
  int targets = 0, synced = 0;
  for (int i = 0; i < n; ++i) {
    RandomCase(r);
    std::memcpy(g_procP, g_proc, sizeof g_proc);
    std::memcpy(g_userP, g_user, sizeof g_user);
    std::memcpy(g_animP, g_anim, sizeof g_anim);
    g_log.clear();
    g_procRun = g_proc;
    oEnter(g_proc, g_req);
    const std::vector<uint64_t> want = g_log;
    g_log.clear();
    g_procRun = g_procP;
    MeleeAirEnter(g_procP, g_req, env);
    targets += get<int32_t>(g_proc, 0x4a4) > 0;
    synced += std::count(want.begin(), want.end(), 0x20) > 0;
    k.eq_bytes(g_procP, g_proc, "0x1242f30 processor", uint64_t(i));
    k.eq_bytes(g_userP, g_user, "0x1242f30 user", uint64_t(i));
    k.eq_bytes(g_animP, g_anim, "0x1242f30 anim", uint64_t(i));
    k.eq_bytes({reinterpret_cast<const uint8_t*>(g_log.data()), g_log.size() * 8},
               {reinterpret_cast<const uint8_t*>(want.data()), want.size() * 8}, "0x1242f30 calls", uint64_t(i));
    g_log.clear();
    oCallback(g_proc);
    const std::vector<uint64_t> want2 = g_log;
    g_log.clear();
    MeleeAirCallback(g_procP, env);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(g_log.data()), g_log.size() * 8},
               {reinterpret_cast<const uint8_t*>(want2.data()), want2.size() * 8}, "0x1244140 calls", uint64_t(i));
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr, "%d cases: %d with targets, %d synced anim starts\n", n, targets, synced);
  return k.report();
}
