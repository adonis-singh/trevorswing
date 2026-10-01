// Oracle test of the HeroFreeRunTargeting results phase (port/freerun/results.cpp) against the originals in
// Spider-Man2.exe: the batch wrapper 0x109c640 over one component, Results 0x109ff00 and the getters 0x10a0920,
// 0x10a1260, 0x10a0730 and 0x10a11c0, which run the original 0x109f2f0, 0x109fbc0, 0x109f510, 0x10a44f0 and
// 0x10a4320, on random component state (with NaN, infinity and -0 in some coordinates). Coll_GetResult 0x2beea10,
// CollResult_HitPosition 0x2bf1a40, 0xf0c150, 0x14543b0, the component lookups 0x29bd860 / 0x29bea20,
// EntityHandle_Resolve 0x34d2d20, 0xf9b220, the entity of an id 0x28a8970 and the config lookups 0x33ddbe0 /
// 0x107da50 are stubbed over fake memory and log their arguments; 0x10a06c0 and AngleBetween 0x31272c0 run for
// real.
// Needs the game files. Usage: freerun_results_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/freerun.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::freerun;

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
  uint8_t flag(int pct) { return chance(pct) ? uint8_t(1 + next() % 255) : 0; }
};

float odd(Rng& r, float v) {
  if (!r.chance(3)) return v;
  const uint32_t payload = 0x7fc00000u | uint32_t(r.next() & 0x803fffffu);
  float p;
  std::memcpy(&p, &payload, 4);
  const float s[5] = {NAN, -NAN, p, INFINITY, -0.0f};
  return s[r.next() % 5];
}

// A fake entity: +8 / +0xc id bits, +0x58 / +0x80 component lookup bases, +0x88 which lookup the engine uses.
struct Entity {
  uint8_t b[0x100];
  template <class T>
  T& at(size_t off) {
    return *reinterpret_cast<T*>(b + off);
  }
};

// Collision results by handle (1..kHandles); 0 and others resolve to nothing.
constexpr uint32_t kHandles = 160;
struct CollResult {
  Vec3 pos;
};
CollResult g_res[kHandles];
bool g_hit[kHandles];
uint32_t g_nextHandle, g_badHandles;

Entity g_actor, g_perch, g_melee[4];
uint8_t g_refComp[0x100], g_pathComp[0x100], g_volume[0x10], g_override[0x100];
uint8_t g_cache[0x300];
alignas(16) uint8_t g_trav[0x300], g_overrideCfg[0x300];
bool g_hasRef, g_hasPerch, g_hasPath, g_hasOverride, g_overrideCfgSet, g_indoor, g_dropoff, g_flagB;
uint64_t g_base;
using AcosF = MSABI float (*)(float);
AcosF g_acosf;
std::vector<uint8_t> g_log[2];

template <class T>
void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  g_log[who].insert(g_log[who].end(), b, b + sizeof v);
}

uint32_t link_id(const Entity* e) {
  return uint32_t(*reinterpret_cast<const uint16_t*>(e->b + 8) & 0x7ff) << 20 |
         (*reinterpret_cast<const uint32_t*>(e->b + 0xc) & 0xfffff);
}
CollResult* lookup(uint32_t handle) {
  if (handle == 0 || handle >= kHandles) {
    ++g_badHandles;
    return nullptr;
  }
  return g_hit[handle] ? &g_res[handle] : nullptr;
}
Entity* entity_of(uint32_t id) {
  for (Entity& e : g_melee)
    if (link_id(&e) == id) return &e;
  return nullptr;
}
void* component(int who, Entity* e, const void* cls) {
  const uint64_t c = reinterpret_cast<uint64_t>(cls) - g_base;
  val(who, e), val(who, c);
  if (e == &g_actor && c == 0xb215be0) return g_hasRef ? g_refComp : nullptr;
  if (e == &g_perch && c == 0xb1f8b70) return g_hasPath ? g_pathComp : nullptr;
  return nullptr;
}
// 0x10a06c0's lookups: the override volume's component +0x48, else HeroTraversalConfig.
const uint8_t* traversal_config(int who) {
  if (g_hasOverride) {
    val(who, uint8_t('O'));
    if (g_overrideCfgSet) return g_overrideCfg;
  }
  val(who, uint8_t('T'));
  return g_trav;
}

MSABI CollResult* s_result(uint32_t* handle) {
  val(0, *handle);
  CollResult* r = lookup(*handle);
  *handle = 0xffff;
  return r;
}
MSABI const Vec3* s_hit_position(const CollResult* r, int i) {
  val(0, r), val(0, i);
  return &r->pos;
}
MSABI uint8_t s_dropoff(float a, float b, const void* actor) {
  val(0, a), val(0, b), val(0, actor);
  return g_dropoff;
}
MSABI uint8_t s_indoor(const void* actor) {
  val(0, actor);
  return g_indoor;
}
MSABI void* s_component_list(uint8_t* list, const void* cls) {
  return component(0, reinterpret_cast<Entity*>(list - 0x58), cls);
}
MSABI void* s_find_component(uint8_t* table, const void* cls) {
  return component(0, reinterpret_cast<Entity*>(table - 0x80), cls);
}
MSABI Entity* s_resolve(const uint64_t* handle) {
  val(0, *handle);
  return g_hasPerch ? &g_perch : nullptr;
}
MSABI uint8_t s_path_flag(const void* comp, uint32_t bit) {
  val(0, comp), val(0, bit);
  return g_flagB;
}
MSABI Entity* s_entity_of(const uint32_t* id) {
  val(0, *id);
  return entity_of(*id);
}
MSABI void* s_override(const void* vol, const void* cls) {
  g_badHandles += vol != g_volume || reinterpret_cast<uint64_t>(cls) - g_base != 0xb1f7c20;
  val(0, uint8_t('O'));
  return g_override;
}
MSABI const uint8_t* s_trav(const void*) {
  val(0, uint8_t('T'));
  return g_trav;
}
MSABI float s_acosf(float x) { return std::fabs(x) > 1.0f ? NAN : g_acosf(x); }

struct World : ResultWorld {
  uint64_t result(uint32_t handle) override {
    val(1, handle);
    return reinterpret_cast<uint64_t>(lookup(handle));
  }
  Vec3 hitPosition(uint64_t r) override {
    val(1, reinterpret_cast<const CollResult*>(r)), val(1, 0);
    return reinterpret_cast<const CollResult*>(r)->pos;
  }
  const FreeRunConfig& config(bool indoor) override {
    return *reinterpret_cast<const FreeRunConfig*>(traversal_config(1) + (indoor ? 0x158 : 0x30));
  }
  bool nearDropoff() override {
    val(1, 7.0f), val(1, 5.0f), val(1, static_cast<const void*>(&g_actor));
    return g_dropoff;
  }
  bool indoor() override {
    val(1, static_cast<const void*>(&g_actor));
    return g_indoor;
  }
  bool perchPath(uint8_t* flagB, uint32_t* id) override {
    if (!component(1, &g_actor, reinterpret_cast<const void*>(g_base + 0xb215be0))) return false;
    val(1, *reinterpret_cast<const uint64_t*>(g_refComp + 0x7c));
    if (!g_hasPerch) return false;
    void* path = component(1, &g_perch, reinterpret_cast<const void*>(g_base + 0xb1f8b70));
    if (!path) return false;
    val(1, static_cast<const void*>(path)), val(1, 0xbu);
    *flagB = g_flagB;
    *id = link_id(&g_perch);
    return true;
  }
  uint64_t entityOf(uint32_t id) override {
    val(1, id);
    return reinterpret_cast<uint64_t>(entity_of(id));
  }
  Vec3 position(uint64_t) override { std::abort(); }
};

uint32_t handle(Rng& r, const Vec3& near, float dyMin, float dyMax, float flat, int hitPct) {
  const uint32_t h = g_nextHandle++;
  g_hit[h] = r.chance(hitPct);
  const float a = r.uni(-3.2f, 3.2f), d = r.chance(3) ? 0.0f : r.uni(0, flat);
  g_res[h].pos = {odd(r, near.x + d * std::sin(a)), odd(r, near.y - r.uni(dyMin, dyMax)), odd(r, near.z + d * std::cos(a))};
  return h;
}

Vec3 around(Rng& r, const Vec3& o, float flat, float dy0, float dy1) {
  return {odd(r, o.x + r.uni(-flat, flat)), odd(r, o.y + r.uni(dy0, dy1)), odd(r, o.z + r.uni(-flat, flat))};
}

void sweeps(Rng& r, uint32_t* out, int n, const Vec3& near) {
  for (int i = 0; i < n; ++i) out[i] = handle(r, near, -2, 2, 3, 35);
}

void land(Rng& r, const Vec3& point, uint32_t* sweepsOut, float* dist, uint32_t* count) {
  *count = r.chance(5) ? 0 : uint32_t(1 + r.next() % 16);
  const bool gentle = r.chance(40);
  // IssueStepUpValidation's distances, or random ones.
  const bool issued = r.chance(60);
  float d = 0.0f;
  for (uint32_t i = 0; i < 16; ++i) {
    d += issued ? (2.1f < d ? 1.0f : 0.5f) : r.uni(0, 1.2f);
    dist[i] = odd(r, d);
    sweepsOut[i] = i >= *count ? 0 : gentle ? handle(r, point, 0.55f, 1.45f, 7, 97) : handle(r, point, -0.5f, 2.5f, 7, 85);
  }
}

void scene(Rng& r, FreeRunTargeting& h) {
  for (size_t b = 0; b < sizeof h; ++b) reinterpret_cast<uint8_t*>(&h)[b] = uint8_t(r.next());
  g_nextHandle = 1;
  std::memset(g_hit, 0, sizeof g_hit);
  h.actor = reinterpret_cast<uint64_t>(&g_actor);
  h.cache = reinterpret_cast<uint64_t>(g_cache);
  h.compFlags = r.chance(85) ? 1 : uint8_t(r.next());
  const Vec3 hero{odd(r, r.uni(-500, 500)), odd(r, r.uni(0, 200)), odd(r, r.uni(-500, 500))};
  h.frame.r[3] = {hero.x, hero.y, hero.z, 1.0f};
  const float sa = r.uni(-3.2f, 3.2f);
  h.stickDir = r.chance(3) ? Vec3{0, 0, 0} : Vec3{odd(r, std::sin(sa)), 0.0f, odd(r, std::cos(sa))};
  h.perched = r.flag(50);
  h.countPending = r.flag(50), h.countKeep = r.flag(50);
  h.runCount = uint32_t(r.next() % 4);

  h.targetCount = uint32_t(r.next() % 5), h.stepTargetCount = uint32_t(r.next() % 5);
  h.stepUp.point = around(r, hero, 3, -1, 3);
  for (FitTarget* list : {h.targets, h.stepTargets}) {
    ChainValidation* chains = list == h.targets ? h.targetChains : h.stepTargetChains;
    for (int j = 0; j < 4; ++j) {
      FitTarget& t = list[j];
      t.point = around(r, hero, 6, -1, 4);
      if (r.chance(5)) t.point = h.stepUp.point;
      t.clear = r.flag(75), t.flag42 = r.flag(30), t.kind4 = r.flag(30);
      t.markup[3] = r.flag(50), t.dismount = r.flag(50);
      chains[j].issued = r.flag(70);
      chains[j].sweeps[0] = handle(r, t.point, -1, 1, 2, 40);
      chains[j].sweeps[1] = handle(r, t.point, -1, 1, 3, 60);
      chains[j].sweeps[2] = handle(r, t.point, -1, 1, 2, 40);
      chains[j].sweeps[3] = handle(r, t.point, -1, 1, 2, 40);
    }
  }

  h.volumeIssued = r.flag(50);
  h.volumeTarget.clear = r.flag(60);
  h.volumeTarget.point = around(r, hero, 6, -1, 4);
  if (r.chance(5)) h.volumeTarget.point = h.targets[0].point;
  sweeps(r, h.volumeSweeps, 4, h.volumeTarget.point);

  h.stepUpIssued = r.flag(60);
  h.stepUp.clear = r.flag(75);
  sweeps(r, h.stepUpSweeps, 4, h.stepUp.point);
  h.stepUpRay = handle(r, h.stepUp.point, -1, 1, 9, 60);
  land(r, h.stepUp.point, h.stepUpLandSweeps, h.stepUpLandDist, &h.stepUpLandCount);

  h.launchIssued = r.flag(60);
  h.fit.clear = r.flag(75);
  h.fit.point = around(r, hero, 4, -1, 2);
  sweeps(r, h.launchSweeps, 4, h.fit.point);
  h.launchDropSweep = handle(r, h.fit.point, -0.5f, 1.5f, 1, 60);

  h.meleeVaultIssued = r.flag(60);
  h.meleeVault.clear = r.flag(75);
  h.meleeVault.point = around(r, hero, 4, -1, 2);
  sweeps(r, h.meleeVaultSweeps, 4, h.meleeVault.point);
  sweeps(r, h.meleeVaultEntitySweeps, 2, h.meleeVault.point);
  h.meleeVaultRay = handle(r, h.meleeVault.point, -1, 1, 9, 60);
  land(r, h.meleeVault.point, h.meleeVaultLandSweeps, h.meleeVaultLandDist, &h.meleeVaultLandCount);
  h.meleeVaultEntity = r.chance(60) ? link_id(&g_melee[r.next() % 4]) : uint32_t(r.next());

  h.swept = r.flag(60);
  h.dismount = r.flag(50);
  h.dismountSweep = handle(r, hero, -1, 1, 5, 30);
  for (uint32_t& ray : h.dismountRays) ray = handle(r, hero, -0.4f, 3.3f, 6, 95);

  for (Entity* e : {&g_actor, &g_perch}) e->at<uint16_t>(0x88) = uint16_t(r.next() % 2);
  for (uint8_t* e : {g_perch.b + 8, g_melee[0].b + 8, g_melee[1].b + 8, g_melee[2].b + 8, g_melee[3].b + 8})
    for (int b = 0; b < 8; ++b) e[b] = uint8_t(r.next());
  *reinterpret_cast<uint64_t*>(g_refComp + 0x7c) = r.next();
  g_hasRef = r.chance(80), g_hasPerch = r.chance(80), g_hasPath = r.chance(80);
  g_hasOverride = r.chance(30), g_overrideCfgSet = r.chance(50);
  *reinterpret_cast<void**>(g_cache + 0x2f8) = g_hasOverride ? g_volume : nullptr;
  *reinterpret_cast<void**>(g_cache + 0x80) = g_cache;
  *reinterpret_cast<void**>(g_override + 0x48) = g_overrideCfgSet ? g_overrideCfg : nullptr;
  g_indoor = r.chance(30), g_dropoff = r.chance(50), g_flagB = r.chance(50);
  for (uint8_t* cfg : {g_trav, g_overrideCfg})
    for (size_t block : {size_t(0x30), size_t(0x158)}) {
      auto& c = *reinterpret_cast<FreeRunConfig*>(cfg + block);
      c.chainClearance = odd(r, r.uni(0, 12));
      c.meleeVaultLandDrop = odd(r, r.uni(-0.5f, 2.5f));
      c.meleeVaultLandNear = odd(r, r.uni(0, 3));
      c.meleeVaultLandFar = odd(r, r.uni(1, 7));
    }
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"freerun_results_oracle"};
  Rng r(1);
  g_base = reinterpret_cast<uint64_t>(o.exe.base);
  for (uint32_t debug : {0xb220980u, 0xb220983u, 0xb220988u})
    k.eq_u32(o.exe.ref<uint8_t>(debug), 0, "debug draw flag off", debug);

  o.exe.patch_jump(0x2beea10, (const void*)&s_result);
  o.exe.patch_jump(0x2bf1a40, (const void*)&s_hit_position);
  o.exe.patch_jump(0xf0c150, (const void*)&s_dropoff);
  o.exe.patch_jump(0x14543b0, (const void*)&s_indoor);
  o.exe.patch_jump(0x29bea20, (const void*)&s_component_list);
  o.exe.patch_jump(0x29bd860, (const void*)&s_find_component);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_resolve);
  o.exe.patch_jump(0xf9b220, (const void*)&s_path_flag);
  o.exe.patch_jump(0x28a8970, (const void*)&s_entity_of);
  o.exe.patch_jump(0x33ddbe0, (const void*)&s_override);
  o.exe.patch_jump(0x107da50, (const void*)&s_trav);
  g_acosf = o.crt<AcosF>("acosf");
  o.exe.set_import("api-ms-win-crt-math-l1-1-0.dll!acosf", (const void*)&s_acosf);
  auto o_phase = o.fn<MSABI void (*)(FreeRunTargeting* const*, int)>(0x109c640);
  auto o_results = o.fn<MSABI void (*)(FreeRunTargeting*)>(0x109ff00);
  auto o_first = o.fn<MSABI FitTarget* (*)(FreeRunTargeting*, uint8_t, uint8_t)>(0x10a0920);
  auto o_first_step = o.fn<MSABI FitTarget* (*)(FreeRunTargeting*, uint8_t)>(0x10a1260);
  auto o_step_up = o.fn<MSABI FitTarget* (*)(FreeRunTargeting*)>(0x10a0730);
  auto o_launch = o.fn<MSABI FitTarget* (*)(FreeRunTargeting*)>(0x10a11c0);

  static FreeRunTargeting oh, ph, before;
  World world;
  int byEntry[6] = {}, chainsRead = 0, chainCleared = 0, stepUpLand = 0, meleeLanding = 0, volumeDecided = 0,
      dismountClear = 0, launchCleared = 0, returned = 0;
  for (int i = 0; i < n; ++i) {
    scene(r, oh);
    std::memcpy(&ph, &oh, sizeof oh);
    std::memcpy(&before, &oh, sizeof oh);
    g_log[0].clear(), g_log[1].clear();
    const int entry = int(r.next() % 6);
    const bool a = r.chance(50), b = r.chance(50);
    FitTarget *ot = nullptr, *pt = nullptr;
    switch (entry) {
      case 0: {
        FreeRunTargeting* const comps[2] = {&oh, &oh};
        o_phase(comps, 1);
        ResultsPhase(ph, world);
        break;
      }
      case 1:
        o_results(&oh);
        Results(ph, world);
        break;
      case 2:
        ot = o_first(&oh, a, b), pt = FirstTarget(ph, a, b, world);
        break;
      case 3:
        ot = o_first_step(&oh, a), pt = FirstStepTarget(ph, a, world);
        break;
      case 4:
        ot = o_step_up(&oh), pt = StepUpTarget(ph, world);
        break;
      default:
        ot = o_launch(&oh), pt = RunLaunchTarget(ph, world);
        break;
    }
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&ph), sizeof ph}, {reinterpret_cast<const uint8_t*>(&oh), sizeof oh},
               "results state", i);
    k.eq_bytes(g_log[1], g_log[0], "results calls", i);
    const auto off = [](const FitTarget* t, const FreeRunTargeting& h) {
      return t ? uint32_t(reinterpret_cast<const uint8_t*>(t) - reinterpret_cast<const uint8_t*>(&h)) : 0u;
    };
    k.eq_u32(off(pt, ph), off(ot, oh), "getter result", i);
    ++byEntry[entry];
    returned += ot != nullptr;
    for (int j = 0; j < 4; ++j) {
      chainsRead += before.targetChains[j].issued && !oh.targetChains[j].issued;
      chainCleared += before.targets[j].clear && !oh.targets[j].clear;
    }
    stepUpLand += oh.stepUp.clear && oh.stepUp.land[3] == 1;
    meleeLanding += before.meleeVaultIssued && oh.meleeVaultLanding.x != 0.0f;
    volumeDecided += before.volumeTarget.clear && !oh.volumeTarget.clear;
    dismountClear += before.dismount && oh.dismountClear == 1;
    launchCleared += before.fit.clear && !oh.fit.clear;
  }
  k.eq_u32(g_badHandles, 0, "unassigned handles read", 0);
  std::fprintf(stderr,
               "Results: %d cases (phase %d, results %d, getters %d/%d/%d/%d, %d returned a target); %d chains read, "
               "%d listed targets cleared, %d step-ups with land[3], %d melee vault landings, %d volume targets "
               "cleared, %d dismounts clear, %d run-launch targets cleared\n",
               n, byEntry[0], byEntry[1], byEntry[2], byEntry[3], byEntry[4], byEntry[5], returned, chainsRead,
               chainCleared, stepUpLand, meleeLanding, volumeDecided, dismountClear, launchCleared);
  return k.report();
}
