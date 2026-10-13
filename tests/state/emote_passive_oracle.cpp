// HeroEmoteManager's passive state against the exe: 0x1092690 (the passive word and the emote prompt's timer) and 0x1090660 (the enemy halos and ability
// lock 3). Every callee is a stub that logs its arguments and answers from the case on both sides; the manager's bytes and the call logs are compared.
//   state_emote_passive_oracle <recordings> <testset> [cases]
#include <bit>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <sys/syscall.h>
#include <unistd.h>
#include <vector>

#include <asm/prctl.h>

#include "msm2/emote_passive.h"
#include "oracle.h"

using namespace msm2::emote;
using msm2::Vec3;
#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t v = 0x656d6f7465ull;
  uint64_t next() {
    v ^= v << 13;
    v ^= v >> 7;
    return v ^= v << 17;
  }
  float number() {
    constexpr uint32_t special[] = {0, 0x80000000, 0x7f800000, 0xff800000, 0x7fc021ab, 0xffc00001, 0x3f800000, 0x00000001};
    return next() % 6 ? float(int(next() % 4000) - 2000) * 0.01f : std::bit_cast<float>(special[next() % std::size(special)]);
  }
};

struct Actor {     // an entity: its transform pointer, generation and index (the handle 0x34711b0 takes)
  const uint8_t* transform;
  uint16_t generation;
  uint16_t pad;
  uint32_t index;
};
struct Case {
  // 0x1092690
  int32_t avoid, emotes, moverMode;
  bool hasCombat;
  int8_t combat;
  uint32_t graphTag, f7d0;
  bool hasCharacter, characterA, characterB, hasState, stateIdle, stateRun, hasWeapon, weaponIdle, run17e;
  // 0x1090660
  bool hasHalo, hasA, hasB, haloAny, hasTm, heroTransform;
  float stick;
  Vec3 forward, stickDir, heroPos;
  uint32_t n;
  bool live[32], transform[32];
  Vec3 pos[32];
} c;

std::vector<uint32_t> g_log[2];
int g_side;  // 0 the port, 1 the exe
void L(uint32_t v) { g_log[g_side].push_back(v); }
void Lf(float f) { L(std::bit_cast<uint32_t>(f)); }

// The exe side's objects.
alignas(16) uint8_t g_mgr[2][0x200];
alignas(16) uint8_t g_cache[0x400], g_tm[0x800], g_config[0xe00], g_env[0x200], g_combat[0x100], g_halo[0x200], g_weaponMgr[0x900], g_runProc[0x200];
alignas(16) uint8_t g_heroXf[0x80], g_xf[32][0x80];
struct {
  const void* vtbl;
} g_mover, g_lock;
const void* g_moverVtbl[32];
const void* g_lockVtbl[16];
Actor g_hero, g_actor[32];
uint8_t g_stateCls, g_weaponCls, g_graph, g_character, g_weaponArg, g_haloA, g_haloB;
uint64_t g_exeBase;

MSABI int32_t s_moverMode(void*) { return L(0x10), c.moverMode; }
MSABI uint32_t s_graphTag(void* g, uint32_t hash) { return L(0x11), L(g == &g_graph), L(hash), c.graphTag; }
MSABI bool s_character(void* ch, uint32_t hash) { return L(0x12), L(ch == &g_character), L(hash), hash == 0x42e14ae8 ? c.characterA : c.characterB; }
MSABI void* s_currentState(void* tm) { return L(0x13), L(tm == g_tm), c.hasState ? &g_stateCls : nullptr; }
bool isA(const void* cls, uint32_t rva) {
  L(0x14), L(cls == &g_stateCls ? 1 : cls == &g_weaponCls ? 2 : 0), L(rva);
  if (cls == &g_stateCls) return rva == 0xb2503d0 ? c.stateIdle : rva == 0xb248790 ? c.stateRun : false;
  return cls == &g_weaponCls && rva == 0xb263bb0 && c.weaponIdle;
}
MSABI bool s_isA(const void* cls, const void* info) { return isA(cls, uint32_t(reinterpret_cast<uint64_t>(info) - g_exeBase)); }
MSABI void* s_weaponState(void* arg, uint32_t zero) { return L(0x15), L(arg == &g_weaponArg), L(zero), c.hasWeapon ? &g_weaponCls : nullptr; }
MSABI void* s_runProc(void* sm, uint32_t zero) {
  L(0x16), L(sm == g_runProc + 0x100), L(zero);
  g_runProc[0x17e] = c.run17e;
  return g_runProc;
}
MSABI void s_emotePick(void* m) { L(0x17), L(m == g_mgr[1]); }
MSABI void* s_resolve(const uint8_t* h) {
  if (h == g_halo + 0x1ac) return L(0x20), c.hasA ? &g_haloA : nullptr;
  if (h == g_halo + 0x1b0) return L(0x21), c.hasB ? &g_haloB : nullptr;
  std::abort();
}
MSABI bool s_haloAny(void* halo, void*, float radius, uint32_t r9, uint8_t stack) {
  return L(0x22), L(halo == &g_haloA), Lf(radius), L(r9), L(stack), c.haloAny;
}
MSABI float s_stickAmount(void* tm) { return L(0x23), L(tm == g_tm), c.stick; }
MSABI Vec3* s_stickDir(void* tm, Vec3* out) { return L(0x24), L(tm == g_tm), *out = c.stickDir, out; }
struct HaloHit {
  const Actor* actor;
  uint64_t pad;
};
MSABI void s_haloQuery(void* halo, uint32_t* count, float radius, uint32_t r9, uint8_t stack, HaloHit* out, uint32_t max) {
  L(0x25), L(halo == &g_haloB), Lf(radius), L(r9), L(stack), L(max), L(*count);
  for (uint32_t i = 0; i < c.n; ++i) out[i] = {&g_actor[i], 0};
  *count = c.n;
}
MSABI bool s_live(uint32_t handle) { return L(0x26), L(handle), c.live[handle & 0xfffff]; }
MSABI void s_lockAdd(void* lock, uint32_t index, uint32_t set, float time) { L(0x27), L(lock == &g_lock), L(index), L(set), Lf(time); }
MSABI void s_lockRelease(void* lock, uint32_t index, uint32_t set) { L(0x28), L(lock == &g_lock), L(index), L(set); }

struct Env final : PassiveEnv {
  int32_t AvoidCount() override { return c.avoid; }
  bool CombatState(int8_t* s) override { return *s = c.combat, c.hasCombat; }
  int32_t MoverMode() override { return L(0x10), c.moverMode; }
  int32_t EmoteCount() override { return c.emotes; }
  uint32_t GraphTag() override { return L(0x11), L(1), L(0x6341694), c.graphTag; }
  bool HasCharacter() override { return c.hasCharacter; }
  bool CharacterIs(uint32_t hash) override { return L(0x12), L(1), L(hash), hash == 0x42e14ae8 ? c.characterA : c.characterB; }
  uint64_t CurrentState() override { return L(0x13), L(1), c.hasState ? 1 : 0; }
  bool StateIsA(uint64_t cls, uint32_t rva) override { return isA(cls == 1 ? static_cast<const void*>(&g_stateCls) : &g_weaponCls, rva); }
  uint64_t WeaponState() override { return L(0x15), L(1), L(0), c.hasWeapon ? 2 : 0; }
  bool RunFlag17e() override { return L(0x16), L(1), L(0), c.run17e; }
  bool HasTm() override { return c.hasTm; }
  uint32_t TmF7d0() override { return c.f7d0; }
  void EmotePick() override { L(0x17), L(1); }
  bool HasHalo() override { return c.hasHalo; }
  uint64_t HaloA() override { return L(0x20), c.hasA ? 1 : 0; }
  uint64_t HaloB() override { return L(0x21), c.hasB ? 2 : 0; }
  bool HaloAny(uint64_t halo, float radius) override { return L(0x22), L(halo == 1), Lf(radius), L(0), L(0), c.haloAny; }
  Vec3 Forward() override { return c.forward; }
  float StickAmount() override { return L(0x23), L(1), c.stick; }
  Vec3 StickDirection() override { return L(0x24), L(1), c.stickDir; }
  uint32_t HaloQuery(uint64_t halo, float radius, uint64_t out[32]) override {
    L(0x25), L(halo == 2), Lf(radius), L(0), L(0), L(32), L(0);
    for (uint32_t i = 0; i < c.n; ++i) out[i] = 100 + i;
    return c.n;
  }
  bool ActorLive(uint64_t a) override {
    const uint32_t i = uint32_t(a - 100);
    return L(0x26), L(uint32_t(g_actor[i].generation & 0x7ff) << 20 | (g_actor[i].index & 0xfffff)), c.live[i];
  }
  bool HeroPosition(Vec3* p) override { return c.heroTransform ? (*p = c.heroPos, true) : false; }
  bool ActorPosition(uint64_t a, Vec3* p) override { return c.transform[a - 100] ? (*p = c.pos[a - 100], true) : false; }
  void LockAdd(uint32_t index, uint32_t set, float time) override { L(0x27), L(1), L(index), L(set), Lf(time); }
  void LockRelease(uint32_t index, uint32_t set) override { L(0x28), L(1), L(index), L(set); }
};

// The static 0xac3cc60's guard reads the thread's init epoch through the TEB (gs:[0x58]): a fake TEB whose epoch says every static is initialized.
alignas(16) uint8_t g_teb[0x2000], g_tls[0x400];
void* g_tlsvec[8];
void threadSetup() {
  const uint64_t self = reinterpret_cast<uint64_t>(g_teb);
  std::memcpy(g_teb + 0x30, &self, 8);
  *reinterpret_cast<int32_t*>(g_tls + 0x160) = 0x7fffffff;
  for (auto& v : g_tlsvec) v = g_tls;
  void* tv = g_tlsvec;
  std::memcpy(g_teb + 0x58, &tv, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) std::abort();
}

template <class T> void put(uint8_t* p, size_t off, T v) { std::memcpy(p + off, &v, sizeof v); }

}  // namespace

int main(int argc, char** argv) {
  const uint64_t cases = argc > 3 ? std::strtoull(argv[3], nullptr, 10) : 1000000;
  ts::set_game_mxcsr();
  auto& o = ts::Oracle::get();
  g_exeBase = reinterpret_cast<uint64_t>(o.exe.base);
  threadSetup();
  for (int i = 0; i < 3; ++i) o.exe.ref<float>(0xac3cc60 + 4 * uint64_t(i)) = std::bit_cast<float>(0xc9800000u);  // the static as its initializer leaves it
  o.exe.ref<uint32_t>(0xc349cf0) = 0;  // the TLS index
  o.exe.patch_jump(0x28cc260, reinterpret_cast<const void*>(&s_graphTag));
  o.exe.patch_jump(0x1069890, reinterpret_cast<const void*>(&s_character));
  o.exe.patch_jump(0x11377b0, reinterpret_cast<const void*>(&s_currentState));
  o.exe.patch_jump(0x29ba530, reinterpret_cast<const void*>(&s_isA));
  o.exe.patch_jump(0x36743d0, reinterpret_cast<const void*>(&s_weaponState));
  o.exe.patch_jump(0x36743a0, reinterpret_cast<const void*>(&s_runProc));
  o.exe.patch_jump(0x1092950, reinterpret_cast<const void*>(&s_emotePick));
  o.exe.patch_jump(0x29bd7b0, reinterpret_cast<const void*>(&s_resolve));
  o.exe.patch_jump(0x347fab0, reinterpret_cast<const void*>(&s_haloAny));
  o.exe.patch_jump(0x1136cb0, reinterpret_cast<const void*>(&s_stickAmount));
  o.exe.patch_jump(0x1136c70, reinterpret_cast<const void*>(&s_stickDir));
  o.exe.patch_jump(0x347f8b0, reinterpret_cast<const void*>(&s_haloQuery));
  o.exe.patch_jump(0x34711b0, reinterpret_cast<const void*>(&s_live));
  g_moverVtbl[18] = reinterpret_cast<const void*>(&s_moverMode);
  g_mover.vtbl = g_moverVtbl;
  g_lockVtbl[10] = reinterpret_cast<const void*>(&s_lockAdd);
  g_lockVtbl[11] = reinterpret_cast<const void*>(&s_lockRelease);
  g_lock.vtbl = g_lockVtbl;
  auto start = o.fn<MSABI void (*)(uint8_t*, float)>(0x1092690);
  auto lock = o.fn<MSABI void (*)(uint8_t*)>(0x1090660);
  float& stickMin = o.exe.ref<float>(0x99c181c);

  ts::Checker check{"state_emote_passive_oracle"};
  Rng r;
  Env env;
  uint64_t passive[2] = {}, prompts = 0, adds = 0, releases = 0, ahead = 0;
  for (uint64_t i = 0; i < cases; ++i) {
    // The case.
    c.avoid = r.next() % 3 ? int32_t(r.next() % 5) : 0;
    c.emotes = r.next() % 4 ? int32_t(1 + r.next() % 8) : 0;
    c.moverMode = r.next() % 3 ? 0 : int32_t(r.next() % 3);
    c.hasCombat = r.next() % 8 != 0;
    c.combat = r.next() % 3 ? 1 : int8_t(r.next() % 4);
    c.graphTag = r.next() % 4 ? 0x4796a3f6 : uint32_t(r.next());
    c.f7d0 = r.next() % 4 ? uint32_t(r.next()) & ~0x40u : uint32_t(r.next());
    c.hasCharacter = r.next() % 4 != 0;
    c.characterA = r.next() & 1, c.characterB = r.next() & 1;
    c.hasState = r.next() % 8 != 0;
    c.stateIdle = r.next() & 1, c.stateRun = r.next() & 1;
    c.hasWeapon = r.next() % 8 != 0;
    c.weaponIdle = r.next() % 4 != 0;
    c.run17e = r.next() % 4 == 0;
    c.hasHalo = r.next() % 8 != 0;
    c.hasA = r.next() % 4 != 0, c.hasB = r.next() % 4 != 0;
    c.haloAny = r.next() % 4 == 0;
    c.hasTm = r.next() % 8 != 0;
    c.heroTransform = r.next() % 8 != 0;
    c.stick = r.next() % 3 ? float(r.next() % 100) * 0.001f : r.number();
    c.forward = {r.number(), r.number(), r.number()};
    c.stickDir = {r.number(), r.number(), r.number()};
    c.heroPos = {r.number(), r.number(), r.number()};
    c.n = r.next() % 3 ? uint32_t(r.next() % 4) : uint32_t(r.next() % 33);
    for (uint32_t k = 0; k < c.n; ++k) {
      c.live[k] = r.next() % 4 != 0;
      c.transform[k] = r.next() % 8 != 0;
      // Mostly near the hero and toward the direction, so that the 0.3 test falls on both sides.
      if (r.next() % 2) c.pos[k] = {r.number(), r.number(), r.number()};
      else c.pos[k] = {c.heroPos.x + c.forward.x * float(r.next() % 7) * 0.1f + float(int(r.next() % 200) - 100) * 0.01f, c.heroPos.y + float(int(r.next() % 200) - 100) * 0.01f,
                       c.heroPos.z + c.forward.z * float(r.next() % 7) * 0.1f + float(int(r.next() % 200) - 100) * 0.01f};
    }
    if (r.next() % 16 == 0 && c.n) {  // the 0.3 test's edge: an actor straight along x, the direction's x 0.3 (or its neighbours)
      const uint32_t bits = std::bit_cast<uint32_t>(kAheadDot) + uint32_t(r.next() % 3) - 1;
      c.forward.x = c.stickDir.x = std::bit_cast<float>(bits);
      c.heroPos = {1.0f, 2.0f, 3.0f};
      c.pos[0] = {2.5f, 2.0f, 3.0f};
      c.live[0] = c.transform[0] = true;
    }
    const float dt = r.next() % 8 ? float(r.next() % 100) * 0.001f : r.number();
    const float sm = r.next() % 8 ? 0.04f : r.number();
    const bool which = r.next() & 1;  // 0x1092690 or 0x1090660

    // The objects.
    for (uint8_t& b : g_mgr[1]) b = uint8_t(r.next());
    g_mgr[1][0xf5] = r.next() & 1;
    g_mgr[1][0xf6] = r.next() & 1;
    put(g_mgr[1], 0xf0, r.number());
    g_hero = {c.heroTransform ? g_heroXf : nullptr, 0, 0, 0};
    put(g_heroXf, 0x20, c.forward), put(g_heroXf, 0x30, c.heroPos);
    if (!c.heroTransform) {  // the identity 0xa019980's row 2 is the forward
      c.forward = {o.exe.ref<float>(0xa019980 + 0x20), o.exe.ref<float>(0xa019980 + 0x24), o.exe.ref<float>(0xa019980 + 0x28)};
    }
    for (uint32_t k = 0; k < 32; ++k) {
      g_actor[k] = {c.transform[k] ? g_xf[k] : nullptr, uint16_t(r.next()), 0, uint32_t(r.next() & 0xfff00000) | k};
      put(g_xf[k], 0x30, c.pos[k]);
    }
    put(g_mgr[1], 0x10, &g_hero);
    put(g_mgr[1], 0x48, static_cast<uint8_t*>(g_config));
    put(g_mgr[1], 0xb8, static_cast<uint8_t*>(g_cache));
    put(g_config, 0xdc0, c.emotes);
    put(g_cache, 0x50, &g_graph);
    put(g_cache, 0x60, &g_lock);
    put(g_cache, 0x78, c.hasCharacter ? &g_character : nullptr);
    // 0x1092690 dereferences the TM without a test (0x1137240): it always has one there.
    const bool tm = which ? c.hasTm : (c.hasTm = true);
    put(g_cache, 0xb8, tm ? static_cast<uint8_t*>(g_tm) : nullptr);
    put(g_cache, 0xd0, static_cast<uint8_t*>(g_weaponMgr));
    put(g_cache, 0xf8, &g_mover);
    put(g_cache, 0x148, c.hasCombat ? static_cast<uint8_t*>(g_combat) : nullptr);
    put(g_cache, 0x2c0, static_cast<uint8_t*>(g_env));
    put(g_cache, 0x2c8, c.hasHalo ? static_cast<uint8_t*>(g_halo) : nullptr);
    put(g_weaponMgr, 0x8e0, &g_weaponArg);
    put(g_env, 0x184, c.avoid);
    g_combat[0x48] = uint8_t(c.combat);
    put(g_tm, 0x658, static_cast<uint8_t*>(g_cache));
    put(g_tm, 0x50, static_cast<uint8_t*>(g_runProc + 0x100));
    put(g_tm, 0x7d0, c.f7d0);
    stickMin = sm;
    std::memcpy(g_mgr[0], g_mgr[1], sizeof g_mgr[0]);
    g_log[0].clear(), g_log[1].clear();

    g_side = 1;
    if (which) lock(g_mgr[1]);
    else start(g_mgr[1], dt);
    g_side = 0;
    auto& m = *reinterpret_cast<EmoteManager*>(g_mgr[0]);
    if (which) PassiveLock(m, sm, env);
    else PassiveStart(m, dt, env);

    check.eq_bytes({g_mgr[0], sizeof g_mgr[0]}, {g_mgr[1], sizeof g_mgr[1]}, which ? "lock: manager" : "start: manager", i);
    check.eq_bytes({reinterpret_cast<const uint8_t*>(g_log[0].data()), g_log[0].size() * 4}, {reinterpret_cast<const uint8_t*>(g_log[1].data()), g_log[1].size() * 4},
                   which ? "lock: calls" : "start: calls", i);
    ++passive[g_mgr[1][0xf6] != 0];
    if (!which) prompts += g_mgr[1][0xf4];
    for (const uint32_t v : g_log[1]) adds += v == 0x27, releases += v == 0x28;
    if (which && c.hasHalo && c.hasB && c.n) ++ahead;
    if (check.failed >= 20) return check.report();
  }
  std::printf("%llu cases; passive after %llu / not %llu; prompts allowed %llu; lock adds %llu, releases %llu; melee halo loops %llu\n", (unsigned long long)cases,
              (unsigned long long)passive[1], (unsigned long long)passive[0], (unsigned long long)prompts, (unsigned long long)adds, (unsigned long long)releases,
              (unsigned long long)ahead);
  return check.report();
}
