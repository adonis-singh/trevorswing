// Oracle test of the HeroWAMUser combo and lock-on producers in port/wamuser/user.cpp: the move start 0xfba4f0, the
// user update 0xfbade0 (combo depth decay, then the lock-on update 0xfbbe70), 0xfbbe70 alone and 0xfba430, run from
// Spider-Man2.exe on random states. Compared: the whole HeroWAMUser (0x190), return values and the ordered log of side
// effects (messages with their recipients and payloads, effects, HUD, focus spend, actor events, the first-attack
// hook). Stubbed: handle lookups 0x28a8970 / 0xfbe2c0, component lookups 0x29bea20 / 0x29bd860, WAMFinisherStateTracker
// 0xfc4500 / 0xfc4cc0, WAMTarget 0xfdd7f0, messages 0x2a3f080 / 0x2a3eea0, 0xf10c30, 0x338b410, 0xa96b90, 0x10f1ed0,
// 0x17f7f60 / 0x17f98f0, 0x103a550, 0x28a5370, the hero state vf 0x70, 0x1049190, the lock query 0xfc7740, effects
// 0xdf59d0 / 0xdf7820, 0x29ba730 (as the original computes it). Real: 0xfb9c30, 0xfb9cf0 (0x106d3f0 stubbed), 0xfc5590, 0xfba480.
// Also the finisher's hit window 0xfba930 and end 0xfba8e0 (stubbed: 0xf10b70, messages 0xfbcbf4a2 / 0xe1f35ae4).
// Usage: wamuser_combo_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/wam_user.h"
#include "oracle.h"
#include "trap_host.h"

using namespace msm2;
using namespace msm2::wamuser;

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
  float uni(float a, float b) { return a + (b - a) * float(double(next() >> 40) * 0x1p-24); }
  float f(float scale) {
    switch (next() % 24) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, 0x7fc00000u);
      case 3: return chance(50) ? INFINITY : -INFINITY;
      case 4: return -1.0f;
      default: return uni(-scale, scale);
    }
  }
};

template <class T> void put(uint8_t* b, size_t off, T v) { std::memcpy(b + off, &v, sizeof v); }
template <class T> T get(const uint8_t* b, size_t off) {
  T v;
  std::memcpy(&v, b + off, sizeof v);
  return v;
}

constexpr uint32_t kHero = (0x123u << 20) | 0x45678u;
constexpr int kTargets = 4;
const uint32_t kHandles[kTargets] = {0x1001, 0x2002, 0x3003, 0x4004};  // plus 0 and 0x5005 (no actor)

alignas(16) uint8_t g_user[0x190], g_userP[0x190];
alignas(16) uint8_t g_cache[0x300];
alignas(16) uint8_t g_hero[0x100];
alignas(16) uint8_t g_tact[kTargets][0x100];
alignas(16) uint8_t g_tracker[kTargets][0x10], g_wamTarget[kTargets][0x10];
alignas(16) uint8_t g_stateObj[0x10], g_tm[0xb70], g_gate[0x10], g_picker[0x10], g_cam[0x10], g_perk[0x10];
alignas(16) uint8_t g_move[0x1c0], g_moveData[0x2d0], g_lockMove[0x1c0], g_lockMoveData[0x2d0];
alignas(16) uint8_t g_assault[0x120];
alignas(16) uint8_t g_msgs[16][0x200];
void* g_stateVt[16];

// World state both sides read.
struct World {
  bool exists[kTargets], hasTracker[kTargets], locked[kTargets], hasWT[kTargets];
  uint32_t level[kTargets];
  float height[kTargets];
  bool state38, state3, chainPerk, extraPerk, camHold, hasCam, hasGate, gate3, gate10, hasHook, rule;
  uint32_t tmFrame;
  float dt, scale;
  bool lockOk, lockMove;
  WamUserHost::LockResult lock;
  uint32_t lockMoveHandle;
  bool adh;  // the hero's AnimDamageHandlerGame (0xfbabf0)
} W;
alignas(16) uint8_t g_adh[0x40];

int TargetIndex(uint32_t h) {
  for (int i = 0; i < kTargets; i++)
    if (kHandles[i] == h) return i;
  return -1;
}

// Side effect log (both sides write the same words).
std::vector<uint64_t> g_log;
struct Pending {
  int kind, msg;
  uint32_t a;
};
std::vector<Pending> g_pending;
int g_nmsg;
int g_err;
int g_errLine;
#define ERR (g_err++, g_errLine = __LINE__)
uint32_t g_fxNext;  // effect ids handed out by both sides, from 0x9000 per run

void Log(uint64_t tag, uint64_t a = 0, uint64_t b = 0) {
  g_log.push_back(tag);
  g_log.push_back(a);
  g_log.push_back(b);
}

MSABI void* s_handle(const uint32_t* h) {
  if (*h == kHero) return g_hero;
  const int i = TargetIndex(*h);
  return i >= 0 && W.exists[i] ? g_tact[i] : nullptr;
}
MSABI void* s_find(uint8_t* table, const void* cls) {
  const uint64_t c = reinterpret_cast<uint64_t>(cls) - ts::Oracle::get().exe.base;
  uint8_t* actor = table - 0x58;
  if (actor == g_hero) {
    if (c == 0xb6b01e0) return W.chainPerk ? g_perk : nullptr;
    if (c == 0xb6b11e0) return W.extraPerk ? g_perk : nullptr;
    if (c == 0xb21eef0) return W.hasCam ? g_cam : nullptr;
    if (c == 0xad684b0) return W.adh ? g_adh : nullptr;
    ERR;
    return nullptr;
  }
  for (int i = 0; i < kTargets; i++)
    if (actor == g_tact[i]) {
      if (c == 0xb216a40) return W.hasTracker[i] ? g_tracker[i] : nullptr;
      if (c == 0xb2173d0) return W.hasWT[i] ? g_wamTarget[i] : nullptr;
    }
  ERR;
  return nullptr;
}
MSABI uint32_t s_level(uint8_t* t) {
  for (int i = 0; i < kTargets; i++)
    if (t == g_tracker[i]) return W.level[i];
  ERR;
  return 0;
}
MSABI uint8_t s_locked(uint8_t* t) {
  for (int i = 0; i < kTargets; i++)
    if (t == g_tracker[i]) return W.locked[i];
  ERR;
  return 0;
}
MSABI float s_height(uint8_t* t) {
  for (int i = 0; i < kTargets; i++)
    if (t == g_wamTarget[i]) return W.height[i];
  ERR;
  return 0;
}
MSABI void* s_msgTo(void*, uint32_t hash, uint32_t from, const uint32_t* to) {
  if ((hash != 0xa8b23d43 && hash != 0xe1f35ae4) || from != kHero || !to) ERR;
  g_pending.push_back({hash == 0xe1f35ae4 ? 13 : 1, g_nmsg, to ? *to : 0});
  std::memset(g_msgs[g_nmsg], 0, 0x200);
  return g_msgs[g_nmsg++];
}
MSABI void* s_msgSelf(void*, uint32_t hash, uint32_t from, const void* to) {
  if (from != kHero || to) ERR;
  g_pending.push_back({hash == 0x259ccc86 ? 2 : hash == 0xfbcbf4a2 ? 12 : 3, g_nmsg, hash});
  std::memset(g_msgs[g_nmsg], 0, 0x200);
  return g_msgs[g_nmsg++];
}
MSABI void s_firstHook(void* p) {
  if (p != g_cam) ERR;
  g_pending.push_back({4, 0, 0});
}
MSABI void s_firstHookEnd(void* p, float zero, uint32_t z) {
  if (p != g_cam || __builtin_bit_cast(uint32_t, zero) != 0 || z) ERR;
  g_pending.push_back({14, 0, 0});
}
MSABI void s_actorEvent(void* a, uint32_t id, uint32_t z) {
  if (a != g_hero || z) ERR;
  g_pending.push_back({5, 0, id});
}
MSABI void s_effect(void* a, uint32_t n) {
  if (a != g_hero) ERR;
  g_pending.push_back({6, 0, n});
}
MSABI void s_spend(void* s, float amount, uint32_t reason, const char*) {
  if (s != g_assault || reason != 10) ERR;
  g_pending.push_back({7, 0, __builtin_bit_cast(uint32_t, amount)});
}
MSABI void s_hudOn(void*, void* a, uint32_t id, float v) {
  if (a != g_hero || id != 0x2f || __builtin_bit_cast(uint32_t, v) != 0) ERR;
  g_pending.push_back({8, 0, 1});
}
MSABI void s_hudOff(void*, void* a, uint32_t id) {
  if (a != g_hero || id != 0x2f) ERR;
  g_pending.push_back({8, 0, 0});
}
MSABI uint8_t s_camHold(void* c, uint32_t z) {
  if (c != g_cam || z) ERR;
  return W.camHold;
}
MSABI float s_actorDt(void* a) {
  if (a != g_hero) ERR;
  return W.dt;
}
MSABI uint8_t s_state(void* o, uint32_t id) {
  if (o != g_stateObj) ERR;
  return id == 0x38 ? W.state38 : id == 3 ? W.state3 : (ERR, 0);
}
MSABI uint8_t s_gate(void* o, uint32_t id) {
  if (o != g_gate) ERR;
  return id == 3 ? W.gate3 : id == 10 ? W.gate10 : (ERR, 0);
}
MSABI uint8_t s_query(void* p, uint8_t* q, uint32_t a, uint32_t b, uint64_t c, uint32_t flags, uint64_t d) {
  if (p != g_picker || a || b || c || d || flags != 0x2c4) ERR;
  put<uint32_t>(q, 0, W.lockMove ? W.lockMoveHandle : 0);
  put<uint32_t>(q, 0xc, W.lock.targets[0]);
  put<uint32_t>(q, 0x10, W.lock.targets[1]);
  put<int32_t>(q, 0x14, W.lock.count);
  put<uint32_t>(q, 0x84, W.lock.handle);
  return W.lockOk;
}
// The move end 0xfbabf0's callees.
MSABI void s_pickerEnd(void* p) {
  if (p != g_picker) ERR;
  Log(0x70);
}
MSABI uint32_t* s_damageSource(void* m, uint32_t* out) {
  if (m != g_move && m != g_lockMove) ERR;
  *out = kHero;
  return out;
}
MSABI void s_damageSourceEnd(void* c, float f) {
  if (c != g_adh) ERR;
  Log(0x71, __builtin_bit_cast(uint32_t, f));
}
MSABI void* s_move(const uint32_t* h) {
  if (*h == 0x777) return g_move;
  if (*h == W.lockMoveHandle && *h) return g_lockMove;
  return nullptr;
}
MSABI uint32_t* s_spawn(uint32_t* out, void* actor, uint32_t kind, const Vec3* v, uint32_t, uint64_t, uint64_t) {
  int t = -1;
  for (int i = 0; i < kTargets; i++)
    if (actor == g_tact[i]) t = i;
  if (kind != 0xc || v->x != 0.0f || v->z != 0.0f) ERR;
  g_pending.push_back({9, int(t), __builtin_bit_cast(uint32_t, v->y)});
  *out = g_fxNext++;
  return out;
}
MSABI void s_stop(uint32_t fx, uint32_t z) {
  if (z) ERR;
  g_pending.push_back({11, 0, fx});
}
MSABI void* s_storage(void*) { return nullptr; }
// 0x29ba730 (the shared oracle stubs it to 0): the component's actor handle from [comp+0x10] +8 / +0xc.
MSABI uint32_t* s_actorHandle(const uint8_t* comp, uint32_t* out) {
  const uint8_t* actor = get<const uint8_t*>(comp, 0x10);
  *out = uint32_t(get<uint16_t>(actor, 8) & 0x7ff) << 20 | (get<uint32_t>(actor, 0xc) & 0xfffff);
  return out;
}

// Flushes the original's pending log after the call (message payloads are written after the stub returns).
void Flush() {
  for (const Pending& p : g_pending) {
    switch (p.kind) {
      case 1: Log(1, p.a, g_msgs[p.msg][0x138]); break;
      case 2: Log(2, get<uint32_t>(g_msgs[p.msg], 0x138)); break;
      case 3: Log(3, p.a); break;
      case 9: Log(9, uint32_t(p.msg), p.a); break;
      case 12: Log(12, get<uint32_t>(g_msgs[p.msg], 0x138)); break;
      default: Log(uint64_t(p.kind), p.a); break;
    }
  }
  g_pending.clear();
}

struct Host : wamtest::TrapHost {
  void PickerMoveEnd() override { Log(0x70); }
  void MoveDamageSourceEnd(uint32_t move) override {
    if (!s_move(&move)) return;
    if (W.adh) Log(0x71, ts::Oracle::get().exe.ref<uint32_t>(0x5301270));
  }
  uint32_t ComboMode() override { return ts::Oracle::get().exe.ref<uint32_t>(0x99c9b50); }
  int FinisherStorageBase() override { return 1; }
  bool HasExtraFinisherStoragePerk() override { return W.extraPerk; }
  SpiderAssault& Assault() override { return *reinterpret_cast<SpiderAssault*>(g_assault); }
  bool AbilityLocked(uint32_t id) override { return id == 0x38 ? W.state38 : W.state3; }
  bool TargetExists(uint32_t t) override {
    const int i = TargetIndex(t);
    return i >= 0 && W.exists[i];
  }
  bool TargetFinisherLevel(uint32_t t, uint32_t* level) override {
    const int i = TargetIndex(t);
    if (!W.hasTracker[i]) return false;
    *level = W.level[i];
    return true;
  }
  bool TargetFinisherLocked(uint32_t t) override {
    const int i = TargetIndex(t);
    return W.hasTracker[i] && W.locked[i];
  }
  float TargetMarkerHeight(uint32_t t) override {
    const int i = TargetIndex(t);
    return W.hasWT[i] ? W.height[i] : 2.0f;
  }
  void PostTargetFinisher(uint32_t t, uint8_t b) override { Log(1, t, b); }
  void PostSelfTarget(uint32_t t) override { Log(2, t); }
  void PostSelf(uint32_t hash) override { Log(3, hash); }
  void PostFinisherHitSelf(uint32_t t) override { Log(12, t); }
  void PostFinisherHitTarget(uint32_t t) override { Log(13, t); }
  bool FirstAttackHookEnd() override {
    if (!W.hasHook) return false;
    Log(14);
    return true;
  }
  bool FirstAttackHook() override {
    if (!W.hasHook) return false;
    Log(4);
    return true;
  }
  void ActorEvent(uint32_t id) override { Log(5, id); }
  void ComboEffect(int n) override { Log(6, uint32_t(n)); }
  void SpendFocus(float amount) override { Log(7, __builtin_bit_cast(uint32_t, amount)); }
  void HudLock(bool on) override { Log(8, on); }
  bool HasChainFinisherPerk() override { return W.chainPerk; }
  bool CombatCameraHold() override { return W.camHold; }
  float ComboDecayScale() override { return W.scale; }
  bool HasLockGate() override { return W.hasGate; }
  bool LockGate(int id) override { return id == 3 ? W.gate3 : W.gate10; }
  uint32_t TmFrame() override { return W.tmFrame; }
  bool LockQuery(LockResult* r) override {
    *r = W.lock;
    r->special = W.lockMove && W.lock.special;
    return W.lockOk;
  }
  bool MarkerRule() override { return W.rule; }
  uint32_t SpawnMarker(uint32_t t, float height) override {
    const int i = TargetIndex(t);
    Log(9, uint32_t(i >= 0 && W.exists[i] ? i : -1), __builtin_bit_cast(uint32_t, height));
    return g_fxNext++;
  }
  void StopEffect(uint32_t fx) override { Log(11, fx); }
};

uint32_t RandomHandle(Rng& r) {
  const uint64_t k = r.next() % 8;
  return k < kTargets ? kHandles[k] : k == 4 ? 0 : k == 5 ? 0x5005 : kHandles[r.next() % kTargets];
}

void RandomWorld(Rng& r) {
  for (int i = 0; i < kTargets; i++) {
    W.exists[i] = r.chance(80);
    W.hasTracker[i] = r.chance(70);
    W.locked[i] = r.chance(30);
    W.hasWT[i] = r.chance(70);
    W.level[i] = r.chance(70) ? uint32_t(r.next() % 4) : uint32_t(r.next());
    W.height[i] = r.f(4.0f);
  }
  W.state38 = r.chance(10), W.state3 = r.chance(10), W.chainPerk = r.chance(40), W.extraPerk = r.chance(40);
  W.camHold = r.chance(30), W.hasCam = true, W.hasGate = r.chance(85), W.gate3 = r.chance(15), W.gate10 = r.chance(15);
  W.hasHook = r.chance(50), W.rule = r.chance(50), W.adh = r.chance(60);
  W.tmFrame = uint32_t(r.next() % 8);
  W.dt = r.chance(80) ? r.uni(0, 0.05f) : r.f(1.0f);
  W.scale = r.chance(70) ? 1.0f : r.f(2.0f);
  W.lockOk = r.chance(70), W.lockMove = r.chance(60);
  W.lock.count = int32_t(r.next() % 4);  // counts are >= 0 (a negative one walks the original off its list)
  W.lock.targets[0] = RandomHandle(r), W.lock.targets[1] = RandomHandle(r);
  W.lock.handle = uint32_t(r.next());
  W.lock.special = r.chance(50);
  W.lockMoveHandle = 0x888;
}

void RandomUser(Rng& r) {
  for (auto& b : g_user) b = uint8_t(r.next());
  put<void*>(g_user, 0x10, g_hero);
  put<void*>(g_user, 0x58, g_cache);
  put<float>(g_user, 0x18, r.chance(80) ? 1.0f : r.f(2.0f));
  put<uint32_t>(g_user, 0x130, r.chance(50) ? 0 : uint32_t(r.next() % 4));
  put<uint32_t>(g_user, 0x134, RandomHandle(r));
  put<uint32_t>(g_user, 0x138, r.chance(40) ? 0 : uint32_t(r.next() % 4));
  put<float>(g_user, 0x13c, r.chance(70) ? r.uni(0, 0.1f) : r.f(1.0f));
  put<uint32_t>(g_user, 0x158, RandomHandle(r));
  put<uint32_t>(g_user, 0x168, uint32_t(r.next() % 8));
  g_user[0x16c] = uint8_t(r.next());
  put<int32_t>(g_user, 0x188, r.chance(90) ? 2 : int32_t(r.next() % 3));
  for (int i = 0; i < 2; i++) {
    put<uint32_t>(g_user, 0x170 + 12 * i, r.chance(50) ? 0 : RandomHandle(r));
    put<uint32_t>(g_user, 0x174 + 12 * i, uint32_t(r.next() % 3));
    put<uint32_t>(g_user, 0x178 + 12 * i, uint32_t(r.next() % 3));
  }
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wamuser_combo_oracle"};
  Rng r(2);
  const auto& e = o.exe;
  e.patch_jump(0x28a8970, (const void*)&s_handle);
  e.patch_jump(0x29bea20, (const void*)&s_find);
  e.patch_jump(0x29bd860, (const void*)&s_find);
  e.patch_jump(0xfc4500, (const void*)&s_level);
  e.patch_jump(0xfc4cc0, (const void*)&s_locked);
  e.patch_jump(0xfdd7f0, (const void*)&s_height);
  e.patch_jump(0x2a3f080, (const void*)&s_msgTo);
  e.patch_jump(0x2a3eea0, (const void*)&s_msgSelf);
  e.patch_jump(0xf10c30, (const void*)&s_firstHook);
  e.patch_jump(0xf10b70, (const void*)&s_firstHookEnd);
  e.patch_jump(0x338b410, (const void*)&s_actorEvent);
  e.patch_jump(0xa96b90, (const void*)&s_effect);
  e.patch_jump(0x10f1ed0, (const void*)&s_spend);
  e.patch_jump(0x17f7f60, (const void*)&s_hudOn);
  e.patch_jump(0x17f98f0, (const void*)&s_hudOff);
  e.patch_jump(0x103a550, (const void*)&s_camHold);
  e.patch_jump(0x28a5370, (const void*)&s_actorDt);
  e.patch_jump(0x1049190, (const void*)&s_gate);
  e.patch_jump(0xfc7740, (const void*)&s_query);
  e.patch_jump(0xfbe2c0, (const void*)&s_move);
  e.patch_jump(0xdf59d0, (const void*)&s_spawn);
  e.patch_jump(0xdf7820, (const void*)&s_stop);
  e.patch_jump(0x106d3f0, (const void*)&s_storage);
  e.patch_jump(0x29ba730, (const void*)&s_actorHandle);
  e.patch_jump(0xfca0b0, (const void*)&s_pickerEnd);
  e.patch_jump(0xfbda90, (const void*)&s_damageSource);
  e.patch_jump(0x324b490, (const void*)&s_damageSourceEnd);
  g_stateVt[14] = (void*)&s_state;
  put<void*>(g_stateObj, 0, g_stateVt);
  put<uint16_t>(g_hero, 8, 0x123);
  put<uint32_t>(g_hero, 0xc, 0x45678);
  put<uint16_t>(g_hero, 0x88, 0);
  for (auto& a : g_tact) put<uint16_t>(a, 0x88, 0);
  put<void*>(g_cache, 0x60, g_stateObj);
  put<void*>(g_cache, 0xb8, g_tm);
  put<void*>(g_cache, 0x188, g_assault);
  put<void*>(g_cache, 0x208, g_picker);
  put<void*>(g_move, 0x90, g_moveData);
  put<void*>(g_lockMove, 0x90, g_lockMoveData);
  uint32_t& mode = e.ref<uint32_t>(0x99c9b50);
  float& scale = e.ref<float>(0x9f97430);
  uint8_t& rule = e.ref<uint8_t>(0x99c9b74);

  using U = MSABI void (*)(void*);
  const auto oMove = o.fn<MSABI void (*)(void*, uint32_t)>(0xfba4f0);
  const auto oEnd = o.fn<MSABI void (*)(void*)>(0xfbabf0);
  const auto oUpdate = o.fn<U>(0xfbade0);
  const auto oLock = o.fn<MSABI void (*)(void*, float)>(0xfbbe70);
  const auto oFree = o.fn<MSABI uint8_t (*)(void*)>(0xfba430);
  const auto oFinHit = o.fn<U>(0xfba930);
  const auto oFinEnd = o.fn<U>(0xfba8e0);
  Host host;
  HeroWAMUser& pu = *reinterpret_cast<HeroWAMUser*>(g_userP);
  int locked = 0, kept = 0, spent = 0, decayed = 0, depthSet = 0, hit = 0, end = 0;
  auto run = [&](const char* what, int i, auto orig, auto port) {
    std::memcpy(g_userP, g_user, sizeof g_user);
    g_log.clear(), g_pending.clear(), g_nmsg = 0, g_fxNext = 0x9000;
    orig();
    Flush();
    const std::vector<uint64_t> want = g_log;
    g_log.clear(), g_fxNext = 0x9000;
    port();
    k.eq_bytes(g_userP, g_user, what, uint64_t(i));
    k.eq_bytes({reinterpret_cast<const uint8_t*>(g_log.data()), g_log.size() * 8},
               {reinterpret_cast<const uint8_t*>(want.data()), want.size() * 8}, what, uint64_t(i));
  };

  for (int i = 0; i < n; ++i) {
    RandomWorld(r);
    RandomUser(r);
    mode = uint32_t(r.chance(80) ? r.next() % 2 : r.next() % 4);
    for (auto& b : g_assault) b = uint8_t(r.next());
    put<uint32_t>(g_assault, 0x118, r.chance(50) ? 0 : uint32_t(r.next() % 3));
    put<uint32_t>(g_assault, 0x108, uint32_t(r.next() % 4));
    scale = W.scale;
    rule = W.rule;
    put<void*>(g_cache, 0x150, W.hasHook ? (void*)g_cam : nullptr);
    put<void*>(g_cache, 0x128, W.hasGate ? (void*)g_gate : nullptr);
    put<uint32_t>(g_tm, 0xb60, W.tmFrame);
    // The started move: +0x60 targets, +0x68 count, +0xd0 flags, +0xac, the finisher byte by +0x1b8 bit 2.
    MoveStart m{};
    m.targets[0] = RandomHandle(r), m.targets[1] = RandomHandle(r);
    m.targetCount = int32_t(r.next() % 4);
    m.flags = r.next() & r.next();
    if (r.chance(30)) m.flags |= 1ull << 18;
    m.fac = r.chance(50) ? 6 : int32_t(r.next() % 8);
    const bool inMove = r.chance(50);
    put<uint8_t>(g_move, 0x1b8, inMove ? 4 : 0);
    g_move[0x138 + 0x5c] = uint8_t(r.next());
    g_moveData[0x268 + 0x5c] = uint8_t(r.next());
    m.finisherByte = inMove ? g_move[0x138 + 0x5c] : g_moveData[0x268 + 0x5c];
    put<uint32_t>(g_move, 0x60, m.targets[0]);
    put<uint32_t>(g_move, 0x64, m.targets[1]);
    put<int32_t>(g_move, 0x68, m.targetCount);
    put<uint64_t>(g_move, 0xd0, m.flags);
    put<int32_t>(g_move, 0xac, m.fac);
    // The lock query's move: special byte +0x194 (+0x1b8 bit 2) or [+0x90] +0x2c4.
    const bool lockIn = r.chance(50);
    g_lockMove[0x1b8] = lockIn ? 4 : 0;
    g_lockMove[0x194] = W.lock.special && lockIn;
    g_lockMoveData[0x2c4] = W.lock.special && !lockIn;

    run("0xfba4f0", i, [&] { oMove(g_user, 0x777); }, [&] { MoveStarted(pu, m, host); });
    spent += get<uint32_t>(g_user, 0x138) != 0;
    if (r.chance(50)) RandomUser(r);
    run("0xfbade0", i, [&] { oUpdate(g_user); }, [&] { Update(pu, host, W.dt); });
    decayed += get<uint32_t>(g_user, 0x138) == 0;
    locked += get<int32_t>(g_user, 0x148) > 0;
    kept += get<int32_t>(g_user, 0x154) > 0;
    depthSet += get<uint32_t>(g_user, 0x170) != 0;
    if (r.chance(30)) {
      RandomUser(r);
      run("0xfbbe70", i, [&] { oLock(g_user, W.dt); }, [&] { LockUpdate(pu, host); });
    }
    k.eq_u32(FreeToFight(pu, host), oFree(g_user), "0xfba430", uint64_t(i));
    // The finisher's hit window and end: the move's targets (count 0..2) and the flags random; with the ChainFinisherPerk a
    // depth is left alone (and 0 here: its continuation is not ported).
    {
      RandomUser(r);
      put<int32_t>(g_user, 0x160, int32_t(r.next() % 3));
      put<uint32_t>(g_user, 0x158, RandomHandle(r));
      put<uint32_t>(g_user, 0x15c, RandomHandle(r));
      if (r.chance(30)) put<uint32_t>(g_user, 0x138, 0);
      if (W.chainPerk) put<uint32_t>(g_user, 0x138, 0);
      if (r.chance(60)) g_user[0x16c] |= 4;
      if (r.chance(50)) g_user[0x16c] |= 0x20;
      if (r.chance(50)) g_user[0x16c] |= 8;
      hit += (g_user[0x16c] & 4) != 0;
      run("0xfba930", i, [&] { oFinHit(g_user); }, [&] { FinisherHit(pu, host); });
      RandomUser(r);
      if (r.chance(50)) g_user[0x16c] |= 0x20;
      end += (g_user[0x16c] & 0x20) != 0;
      run("0xfba8e0", i, [&] { oFinEnd(g_user); }, [&] { FinisherEnd(pu, host); });
    }
    RandomUser(r);
    put<uint32_t>(g_user, 0xd8, r.chance(70) ? 0x777u : r.chance(50) ? 0u : uint32_t(r.next()));
    run("0xfbabf0", i, [&] { oEnd(g_user); }, [&] { MoveEnded(pu, host); });
    if (g_err) std::fprintf(stderr, "case %d: stub check at line %d\n", i, g_errLine);
    k.eq_u32(uint32_t(g_err), 0, "stub argument checks", uint64_t(i));
    g_err = 0;
  }
  std::fprintf(stderr, "%d cases: depth kept %d, depth 0 after update %d, locked %d, kept %d, marker %d, finisher hit %d, end %d\n", n,
               spent, decayed, locked, kept, depthSet, hit, end);
  return k.report();
}
