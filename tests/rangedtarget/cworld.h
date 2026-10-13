// The fake MSM2 world of the candidate-gathering oracles (port/rangedtarget/candidates.cpp): a few actors, each with a transform, a position and the
// components the add 0x10d8de0 looks for; the halo query results and the aim manager's lists; per-side handle maps. The original's callees are logging
// stubs patched into the executable (handle lookups 0x29bd7b0 / 0x28a8970, component lookups 0x29bea20 / 0x29bd860, the actor position 0x378800, the halo query
// 0x36ac620, the aim manager 0x1047d40 / 0x1047e00, the handle map 0x3093b20 / 0x3093350 / 0x30959d0 / 0x3096a20, the awareness test 0xa3a0c0, the flag tests
// 0x28a6d00 / 0x3662010 and the Health vtable slot 0x50); the pure memory readers (0x36a8ae0, 0xafda10 / 0xafda30, the gates under 0x10dd420) run for real.
// The port's Engine answers the same calls from the same data and writes the same log; the logs are compared byte for byte.
#pragma once
#include "rt_oracle.h"

namespace rtest::cw {

using namespace msm2;

constexpr int kActors = 5, kClasses = 13, kComps = kActors * kClasses;
constexpr uint32_t kClassRva[kClasses] = {0xae7e600, 0xb2173d0, 0xc21e6b0, 0xadf8f90, 0xaeadbc0, 0xae90a30, 0xae9aca0, 0xb1f6500, 0xc22b320, 0xc246160, 0xc24ffc0, 0xadf08f0, 0xc241da0};
enum Cls { kAwareness, kWam, kHealth, kInvestigate, kEnviro, kMelee, kRangedMod, kBias, kMover, kSkin, kTarget, kHitReact, kShotBase };
enum Call : uint32_t { kComponent = 1, kFind, kActorOf, kPosition, kHalo, kAimTarget, kAimList, kVisible, kActorFlag, kSkinFlag, kVf50, kMapFind, kMapInsert, kMapRemove, kMapSet };

struct HandleMap {
  bool has[32];
  uint32_t key[32];
  uint8_t val[32];
  int Find(uint32_t k) const {
    for (int i = 0; i < 32; ++i)
      if (has[i] && key[i] == k) return i;
    return -1;
  }
};

struct World {
  alignas(16) uint8_t actor[kActors][0x100];
  alignas(16) uint8_t xf[kActors][0x100], xf2[kActors][0x100];
  alignas(16) uint8_t comp[kComps][0x340];
  alignas(16) uint8_t chain1[kComps][0x40], chain2[kComps][0x40], react[kComps][0x100], body[kComps][0x100], bits[kComps][0x20];
  alignas(16) uint64_t vtable[0x20];
  alignas(16) uint8_t sel[0x8c8], cache[0x300], aim[0x10];
  alignas(16) uint8_t halo[8][8 * 8];
  alignas(16) uint8_t aimList[8 * 8];
  alignas(16) uint32_t ignore[8];
  Vec3 pos[kActors];
  bool has[kActors][kClasses];
  bool visible[kComps], dead[kComps], skinFlag[kComps], actorFlag[kActors], canInsert;
  int compOf[0x80];  // handle & 0x7f -> flat component index + 1
  int haloCount[8];
  uint32_t haloHandle[8];
  uint32_t aimHandle;
  int64_t aimCount;
  HandleMap map[2];
  Log log[2];
  uint64_t awarenessVar;  // the awareness manager component pointer of a direct 0x10d8de0 call
  uint64_t offscreenVar;  // its selection + 0x110
};
inline World w;

inline uint32_t CompHandle(int actor, int cls) { return uint32_t(1 + actor * kClasses + cls); }
inline int ClassIndex(const void* cls) {
  const uint32_t rva = uint32_t(uint64_t(cls) - ts::Oracle::get().exe.base);
  for (int i = 0; i < kClasses; ++i)
    if (kClassRva[i] == rva) return i;
  std::abort();
}
inline int ClassIndexRva(uint32_t rva) {
  for (int i = 0; i < kClasses; ++i)
    if (kClassRva[i] == rva) return i;
  std::abort();
}
inline int ActorIndex(const uint8_t* a) {
  for (int i = 0; i < kActors; ++i)
    if (a == w.actor[i]) return i;
  std::abort();
}
inline int CompIndex(const void* c) {
  const uint8_t* b = static_cast<const uint8_t*>(c);
  if (b < w.comp[0] || b >= w.comp[0] + sizeof w.comp) std::abort();
  return int((b - w.comp[0]) / 0x340);
}
inline uint32_t ActorHandleOf(const uint8_t* a) { return (get<uint16_t>(a + 8) & 0x7ffu) << 20 | (get<uint32_t>(a + 0xc) & 0xfffffu); }
inline int ActorWithHandle(uint32_t h) {
  for (int i = 0; i < kActors; ++i)
    if (ActorHandleOf(w.actor[i]) == h) return i;
  return -1;
}
inline uint8_t* FindComp(int a, int c) { return w.has[a][c] ? w.comp[a * kClasses + c] : nullptr; }

// 0x29ba730(target, out): *out = the target's actor handle (swing's oracle replaces this address with its own stub; this puts the real function back)
MSABI inline uint32_t* s_actorId(const uint8_t* target, uint32_t* out) {
  *out = ActorHandleOf(reinterpret_cast<const uint8_t*>(get<uint64_t>(target + 0x10)));
  return out;
}

// ---- the original's callees (side 0, logging)
MSABI inline uint8_t* s_comp(const uint32_t* h) {
  w.log[0].put(uint32_t(kComponent)), w.log[0].put(*h);
  const int i = w.compOf[*h & 0x7f];
  return i ? w.comp[i - 1] : nullptr;
}
MSABI inline uint8_t* s_actor(const uint32_t* h) {
  w.log[0].put(uint32_t(kActorOf)), w.log[0].put(*h);
  const int i = ActorWithHandle(*h);
  return i < 0 ? nullptr : w.actor[i];
}
inline void* Find(const uint8_t* actor, const void* cls) {
  const int a = ActorIndex(actor), c = ClassIndex(cls);
  w.log[0].put(uint32_t(kFind)), w.log[0].put(uint32_t(a)), w.log[0].put(uint32_t(c));
  return FindComp(a, c);
}
MSABI inline void* s_findSlow(uint8_t* p, const void* cls) { return Find(p - 0x58, cls); }
MSABI inline void* s_findFast(uint8_t* p, const void* cls) { return Find(p - 0x80, cls); }
MSABI inline const float* s_position(const uint8_t* actor) {
  const int a = ActorIndex(actor);
  w.log[0].put(uint32_t(kPosition)), w.log[0].put(uint32_t(a));
  return &w.pos[a].x;
}
inline int HaloIndex(uint32_t handle) {
  for (int k = 0; k < 8; ++k)
    if (w.haloHandle[k] == handle) return k;
  std::abort();
}
MSABI inline const uint8_t* s_halo(const uint32_t* handle, int32_t* count) {
  const int k = HaloIndex(*handle);
  w.log[0].put(uint32_t(kHalo)), w.log[0].put(*handle);
  *count = w.haloCount[k];
  return w.halo[k];
}
MSABI inline uint32_t* s_aimTarget(const uint8_t* aim, void*) {
  if (aim != w.aim) std::abort();
  w.log[0].put(uint32_t(kAimTarget));
  return &w.aimHandle;
}
MSABI inline void s_aimList(const uint8_t* aim, int64_t* out) {
  if (aim != w.aim) std::abort();
  w.log[0].put(uint32_t(kAimList));
  out[0] = int64_t(w.aimList);
  out[1] = w.aimCount;
}
MSABI inline uint8_t s_visible(const void* manager, const uint8_t* awareness, int zero) {
  if (zero != 0) std::abort();
  const int c = CompIndex(awareness);
  w.log[0].put(uint32_t(kVisible)), w.log[0].put(uint32_t(c)), w.log[0].put(uint32_t(CompIndex(manager)));
  return w.visible[c];
}
MSABI inline uint8_t s_actorFlag(const uint8_t* actor) {
  const int a = ActorIndex(actor);
  w.log[0].put(uint32_t(kActorFlag)), w.log[0].put(uint32_t(a));
  return w.actorFlag[a];
}
MSABI inline uint8_t s_skinFlag(const uint8_t* skin) {
  const int c = CompIndex(skin);
  w.log[0].put(uint32_t(kSkinFlag)), w.log[0].put(uint32_t(c));
  return w.skinFlag[c];
}
MSABI inline uint8_t s_vf50(const uint8_t* health) {
  const int c = CompIndex(health);
  w.log[0].put(uint32_t(kVf50)), w.log[0].put(uint32_t(c));
  return w.dead[c];
}
// The handle map of the processor (+0x80) of side 0.
inline uint8_t* g_proc0;
MSABI inline const uint8_t* s_mapFind(const uint8_t* map, uint32_t key) {
  if (map != g_proc0 + 0x80) std::abort();
  w.log[0].put(uint32_t(kMapFind)), w.log[0].put(key);
  const int i = w.map[0].Find(key);
  return i < 0 ? nullptr : &w.map[0].val[i];
}
MSABI inline uint8_t* s_mapInsert(uint8_t* map, uint32_t key) {
  if (map != g_proc0 + 0x80) std::abort();
  w.log[0].put(uint32_t(kMapInsert)), w.log[0].put(key);
  HandleMap& m = w.map[0];
  int i = m.Find(key);
  if (i < 0) {
    if (!w.canInsert) return nullptr;
    for (i = 0; i < 32 && m.has[i]; ++i) {}
    if (i == 32) return nullptr;
    m.has[i] = true, m.key[i] = key, m.val[i] = 0;
  }
  return &m.val[i];
}
MSABI inline uint8_t s_mapRemove(uint8_t* map, uint32_t key) {
  if (map != g_proc0 + 0x80) std::abort();
  w.log[0].put(uint32_t(kMapRemove)), w.log[0].put(key);
  const int i = w.map[0].Find(key);
  if (i < 0) return 0;
  w.map[0].has[i] = false;
  return 1;
}
MSABI inline void* s_mapSet(uint8_t* map, uint32_t key, const uint8_t* value) {
  if (map != g_proc0 + 0x80) std::abort();
  w.log[0].put(uint32_t(kMapSet)), w.log[0].put(key), w.log[0].put(*value);
  const int i = w.map[0].Find(key);
  if (i < 0) return nullptr;
  w.map[0].val[i] = *value;
  return &w.map[0].val[i];
}

// ---- the port's side
struct PortEngine : rt::Engine {
  uint8_t* proc = nullptr;  // the port's processor image (the map identity)
  Log& L() { return w.log[1]; }
  uint64_t ComponentFromHandle(uint32_t h) override {
    L().put(uint32_t(kComponent)), L().put(h);
    const int i = w.compOf[h & 0x7f];
    return i ? uint64_t(w.comp[i - 1]) : 0;
  }
  uint64_t ActorFromHandle(uint32_t h) override {
    L().put(uint32_t(kActorOf)), L().put(h);
    const int i = ActorWithHandle(h);
    return i < 0 ? 0 : uint64_t(w.actor[i]);
  }
  uint64_t FindComponent(uint64_t actor, uint32_t cls) override {
    const int a = ActorIndex(reinterpret_cast<const uint8_t*>(actor)), c = ClassIndexRva(cls);
    L().put(uint32_t(kFind)), L().put(uint32_t(a)), L().put(uint32_t(c));
    return uint64_t(FindComp(a, c));
  }
  Vec3 ActorPosition(uint64_t actor) override {
    const int a = ActorIndex(reinterpret_cast<const uint8_t*>(actor));
    L().put(uint32_t(kPosition)), L().put(uint32_t(a));
    return w.pos[a];
  }
  uint32_t ActorHandle(uint64_t actor) override { return ActorHandleOf(reinterpret_cast<const uint8_t*>(actor)); }
  uint32_t ComponentWord1c(uint64_t c) override { return get<uint32_t>(reinterpret_cast<const uint8_t*>(c) + 0x1c); }
  uint32_t ComponentWord(uint64_t c, uint32_t off) override { return get<uint32_t>(reinterpret_cast<const uint8_t*>(c) + off); }
  bool InvestigateGate(uint64_t c) override { return get<uint32_t>(reinterpret_cast<uint8_t*>(c) + 0x68) & 1; }
  bool RangedModifierEnabled(uint64_t c) override {
    const uint8_t* comp = reinterpret_cast<uint8_t*>(c);
    const uint64_t p = get<uint64_t>(comp + 8) & ~uint64_t(1);
    return get<uint8_t>(reinterpret_cast<const uint8_t*>(get<uint64_t>(reinterpret_cast<const uint8_t*>(p) + 0x10)) + 0x18) != 0;
  }
  bool HitReactAccepts(uint64_t c) override {
    const uint8_t* r = reinterpret_cast<const uint8_t*>(get<uint64_t>(reinterpret_cast<uint8_t*>(c) + 0x310));
    return r && r[0x95];
  }
  rt::TargetDataView TargetDataOf(uint64_t c) override {  // 0x36a8ae0 for `valid`
    const uint8_t* t = reinterpret_cast<const uint8_t*>(c);
    rt::TargetDataView v{};
    v.actor = get<uint64_t>(t + 0x10), v.flags = get<uint32_t>(t + 0x4c), v.handle = get<uint32_t>(t + 0x1c), v.hasBody = get<uint64_t>(t + 0x178) != 0;
    const uint8_t* bytes = reinterpret_cast<const uint8_t*>(get<uint64_t>(t + 0x1a0));
    if (*bytes) {
      v.valid = true;
    } else if (const uint8_t* b = reinterpret_cast<const uint8_t*>(get<uint64_t>(t + 0x178))) {
      const uint32_t n = get<uint32_t>(b + 0x58), size = (n >> 3) + ((n & 7) != 0);
      for (uint32_t k = 1; k < size && !v.valid; ++k) v.valid = bytes[k] != 0;
    }
    return v;
  }
  bool AwarenessVisible(uint64_t manager, uint64_t awareness) override {
    const int c = CompIndex(reinterpret_cast<const void*>(awareness));
    L().put(uint32_t(kVisible)), L().put(uint32_t(c)), L().put(uint32_t(CompIndex(reinterpret_cast<const void*>(manager))));
    return w.visible[c];
  }
  rt::ActorFront ActorFrontOf(uint64_t actor) override {
    const uint8_t* t = reinterpret_cast<const uint8_t*>(get<uint64_t>(reinterpret_cast<const uint8_t*>(actor)));
    if (!t) return {false, 0, 0, 0, 0};
    return {true, get<float>(t + 0x20), get<float>(t + 0x24), get<float>(t + 0x28), get<float>(t + 0x78)};
  }
  const uint8_t* ActorTransform(uint64_t actor) override { return reinterpret_cast<const uint8_t*>(get<uint64_t>(reinterpret_cast<const uint8_t*>(actor))); }
  bool ActorCarried(uint64_t actor) override {
    const uint8_t* t = reinterpret_cast<const uint8_t*>(get<uint64_t>(reinterpret_cast<const uint8_t*>(actor)));
    if (!t) return false;
    if (t[0x5f] == 2) return true;
    if (t[0x5f] != 0) return false;
    const uint8_t* q = reinterpret_cast<const uint8_t*>(get<uint64_t>(t + 0x80));
    return q && ((get<uint32_t>(q + 0x40) >> 0x15) & 1);
  }
  bool ActorFlagged(uint64_t actor) override {
    const int a = ActorIndex(reinterpret_cast<const uint8_t*>(actor));
    L().put(uint32_t(kActorFlag)), L().put(uint32_t(a));
    return w.actorFlag[a];
  }
  bool SkinFlagged(uint64_t skin) override {
    const int c = CompIndex(reinterpret_cast<const void*>(skin));
    L().put(uint32_t(kSkinFlag)), L().put(uint32_t(c));
    return w.skinFlag[c];
  }
  bool HealthVf50(uint64_t health) override {
    const int c = CompIndex(reinterpret_cast<const void*>(health));
    L().put(uint32_t(kVf50)), L().put(uint32_t(c));
    return w.dead[c];
  }
  rt::MeleeBits MeleeBitsOf(uint64_t m) override {
    const uint8_t* b = reinterpret_cast<const uint8_t*>(m);
    return {get<uint32_t>(b + 0x80) <= 1 && b[0x84] != 0, b[0x85] != 0};
  }
  const uint8_t* HaloQueryResults(uint32_t handle, int32_t* count) override {
    const int k = HaloIndex(handle);
    L().put(uint32_t(kHalo)), L().put(handle);
    *count = w.haloCount[k];
    return w.halo[k];
  }
  uint32_t AimTargetHandle() override {
    L().put(uint32_t(kAimTarget));
    return w.aimHandle;
  }
  const uint8_t* AimTargetList(int64_t* count) override {
    L().put(uint32_t(kAimList));
    *count = w.aimCount;
    return w.aimList;
  }
  const uint8_t* HandleMapFind(const uint8_t* map, uint32_t key) override {
    if (map != proc + 0x80) std::abort();
    L().put(uint32_t(kMapFind)), L().put(key);
    const int i = w.map[1].Find(key);
    return i < 0 ? nullptr : &w.map[1].val[i];
  }
  uint8_t* HandleMapInsert(uint8_t* map, uint32_t key) override {
    if (map != proc + 0x80) std::abort();
    L().put(uint32_t(kMapInsert)), L().put(key);
    HandleMap& m = w.map[1];
    int i = m.Find(key);
    if (i < 0) {
      if (!w.canInsert) return nullptr;
      for (i = 0; i < 32 && m.has[i]; ++i) {}
      if (i == 32) return nullptr;
      m.has[i] = true, m.key[i] = key, m.val[i] = 0;
    }
    return &m.val[i];
  }
  void HandleMapRemove(uint8_t* map, uint32_t key) override {
    if (map != proc + 0x80) std::abort();
    L().put(uint32_t(kMapRemove)), L().put(key);
    const int i = w.map[1].Find(key);
    if (i >= 0) w.map[1].has[i] = false;
  }
  void HandleMapSetValue(uint8_t* map, uint32_t key, uint8_t value) override {
    if (map != proc + 0x80) std::abort();
    L().put(uint32_t(kMapSet)), L().put(key), L().put(value);
    const int i = w.map[1].Find(key);
    if (i >= 0) w.map[1].val[i] = value;
  }
};

inline void Install(ts::Oracle& o) {
  o.exe.patch_jump(0x29ba730, (const void*)&s_actorId);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_comp);
  o.exe.patch_jump(0x28a8970, (const void*)&s_actor);
  o.exe.patch_jump(0x29bea20, (const void*)&s_findSlow);
  o.exe.patch_jump(0x29bd860, (const void*)&s_findFast);
  o.exe.patch_jump(0x378800, (const void*)&s_position);
  o.exe.patch_jump(0x36ac620, (const void*)&s_halo);
  o.exe.patch_jump(0x1047d40, (const void*)&s_aimTarget);
  o.exe.patch_jump(0x1047e00, (const void*)&s_aimList);
  o.exe.patch_jump(0xa3a0c0, (const void*)&s_visible);
  o.exe.patch_jump(0x28a6d00, (const void*)&s_actorFlag);
  o.exe.patch_jump(0x3662010, (const void*)&s_skinFlag);
  o.exe.patch_jump(0x3093b20, (const void*)&s_mapFind);
  o.exe.patch_jump(0x3093350, (const void*)&s_mapInsert);
  o.exe.patch_jump(0x30959d0, (const void*)&s_mapRemove);
  o.exe.patch_jump(0x3096a20, (const void*)&s_mapSet);
}

// A random world. Component handles are 1 + actor * kClasses + class; a halo result names the TargetData component of an actor.
inline void RandomWorld(Rng& r) {
  w.vtable[0x50 / 8] = reinterpret_cast<uint64_t>(&s_vf50);
  for (int a = 0; a < kActors; ++a) {
    for (int b = 0; b < 0x100; ++b) w.actor[a][b] = w.xf[a][b] = w.xf2[a][b] = uint8_t(r.next());
    put<uint16_t>(w.actor[a] + 8, uint16_t((r.next() & ~0x7ffu) | (a + 1)));
    put<uint32_t>(w.actor[a] + 0xc, uint32_t((r.next() & ~0xfffffu) | (200 + a)));
    put<uint16_t>(w.actor[a] + 0x88, r.chance(50) ? 0 : uint16_t(1 + r.u(3)));
    put<uint64_t>(w.actor[a], r.chance(85) ? uint64_t(w.xf[a]) : 0);
    put<uint64_t>(w.xf[a] + 0x80, r.chance(80) ? uint64_t(w.xf2[a]) : 0);
    w.xf[a][0x5f] = r.chance(70) ? uint8_t(r.u(3)) : uint8_t(r.next());
    put<uint32_t>(w.xf2[a] + 0x40, r.chance(50) ? uint32_t(r.next()) | 0x200000u : uint32_t(r.next()) & ~0x200000u);
    for (size_t o : {0x20, 0x24, 0x28}) put<float>(w.xf[a] + o, r.chance(15) ? r.f(-1, 1, 30) : r.f(-3, 3));
    put<float>(w.xf[a] + 0x78, r.chance(70) ? r.f(0.5f, 3) : r.f(-1, 1, 30));
    w.pos[a] = {r.f(-8, 8), r.f(-4, 4), r.f(-8, 8)};
    w.actorFlag[a] = r.chance(25);
    for (int c = 0; c < kClasses; ++c) {
      const int ci = a * kClasses + c;
      w.has[a][c] = r.chance(70);
      uint8_t* comp = w.comp[ci];
      for (int b = 0; b < 0x340; ++b) comp[b] = uint8_t(r.next());
      put<uint64_t>(comp, uint64_t(w.vtable));
      put<uint64_t>(comp + 0x10, uint64_t(w.actor[a]));
      put<uint32_t>(comp + 0x1c, (c == kTarget || r.chance(85)) ? CompHandle(a, c) : r.u(0x80));  // a TargetData handle always resolves
      uint32_t flags = uint32_t(r.next());
      if (r.chance(50)) flags &= uint32_t(r.next()) & uint32_t(r.next());
      if (r.chance(35)) flags |= 2;
      if (r.chance(25)) flags |= 0x40;
      put<uint32_t>(comp + 0x4c, flags);
      put<uint32_t>(comp + 0x54, r.chance(80) ? CompHandle(int(r.u(kActors)), int(r.u(kClasses))) : r.u(0x80));
      put<uint32_t>(comp + 0x68, uint32_t(r.next()));
      put<uint32_t>(comp + 0x80, r.chance(80) ? r.u(3) : uint32_t(r.next()));
      comp[0x84] = uint8_t(r.chance(50)), comp[0x85] = uint8_t(r.chance(50));
      put<uint32_t>(comp + 0x114, r.chance(60) ? 0 : uint32_t(r.next()));
      for (int b = 0; b < 0x40; ++b) w.chain1[ci][b] = w.chain2[ci][b] = uint8_t(r.next());
      w.chain2[ci][0x18] = r.chance(50);
      put64(w.chain1[ci] + 0x10, w.chain2[ci]);
      put<uint64_t>(comp + 8, uint64_t(w.chain1[ci]) | (r.chance(50) ? 1 : 0));
      for (int b = 0; b < 0x100; ++b) w.react[ci][b] = uint8_t(r.next());
      w.react[ci][0x95] = r.chance(50);
      put<uint64_t>(comp + 0x310, r.chance(80) ? uint64_t(w.react[ci]) : 0);
      for (int b = 0; b < 0x20; ++b) w.bits[ci][b] = r.chance(20) ? uint8_t(r.next()) : 0;
      if (r.chance(15)) w.bits[ci][0] = 1;
      put<uint32_t>(w.body[ci] + 0x58, r.chance(10) ? uint32_t(r.next()) & 0x7f : r.u(25));
      put<uint64_t>(comp + 0x178, r.chance(85) ? uint64_t(w.body[ci]) : 0);
      put<uint64_t>(comp + 0x1a0, uint64_t(w.bits[ci]));
      w.visible[ci] = r.chance(70);
      w.dead[ci] = r.chance(20);
      w.skinFlag[ci] = r.chance(25);
    }
  }
  for (int h = 0; h < 0x80; ++h) w.compOf[h] = h >= 1 && h <= kComps ? h : r.chance(50) ? 0 : 1 + int(r.u(kComps));
  w.canInsert = r.chance(90);
}

}  // namespace rtest::cw
