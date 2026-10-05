// Oracle test of the IK target side vs Spider-Man2.exe (mapped at 0x140000000, CRT imports bound to Wine's
// ucrtbase.dll): the chain-target component's switches 0x325e780 / 0x325e720, IKManager 0x3260310, the component
// update 0x3260a80 and IKManager vf12 0x325dc70 (port/ik/component.cpp). The engine calls around them are patched to
// scripted answers both sides share; compared bit for bit: the component, its records, the manager entries and every
// call out (rays, stores, the actor position). Needs the game files.
//
//   ik_targets_oracle [cases]
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/ik.h"

using namespace msm2;
using namespace msm2::ik;

#define MSABI __attribute__((ms_abi))

namespace {

const char* EXE = "/Games/MSM2/Spider-Man2.exe";
const char* UCRT = "/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll";

pe::Image g_exe, g_ucrt;
uint64_t RVA(uint64_t rva) { return g_exe.base + rva; }

MSABI uint64_t stub_zero() { return 0; }
MSABI void stub_void() {}
thread_local uint8_t t_thread_data[4096];
MSABI void* stub_tlsget(uint32_t) { return t_thread_data; }
MSABI void* w_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MSABI void* w_memmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }

void load_images() {
  std::string home = getenv("HOME");
  g_ucrt = pe::map(home + UCRT);
  pe::bind_imports(g_ucrt, [](const std::string&, const std::string& n) -> uint64_t {
    if (n == "GetLastError" || n == "__wine_dbg_get_channel_flags" || n == "IsBadStringPtrA")
      return (uint64_t)&stub_zero;
    if (n == "SetLastError") return (uint64_t)&stub_void;
    if (n == "TlsGetValue") return (uint64_t)&stub_tlsget;
    return 0;
  });
  for (uint8_t* q = (uint8_t*)g_ucrt.base; q + 8 < (uint8_t*)(g_ucrt.base + g_ucrt.size); ++q)
    if (q[0] == 0xff && std::memcmp(q + 1, "msvcrt", 7) == 0) q[0] = 0;
  g_exe = pe::map(home + EXE);
  pe::bind_imports(g_exe, [](const std::string& dll, const std::string& n) -> uint64_t {
    if (dll == "vcruntime140.dll") {
      if (n == "memset") return (uint64_t)&w_memset;
      if (n == "memcpy" || n == "memmove") return (uint64_t)&w_memmove;
      return 0;
    }
    if (dll.rfind("api-ms-win-crt-", 0) == 0 || dll == "ucrtbase.dll") {
      auto it = g_ucrt.exports.find(n);
      return it == g_ucrt.exports.end() ? 0 : it->second;
    }
    return 0;
  });
}

// The frame allocator: scope open 0x2af35f0, alloc 0x2af4490(size, 0, 0) / 0x2af4500, scope close 0x2af3660.
alignas(64) uint8_t g_arena[1 << 16];
size_t g_arenaUsed;
MSABI void o_scope(size_t* s) { *s = g_arenaUsed; }
MSABI void o_close(size_t* s) { g_arenaUsed = *s; }
MSABI void* o_alloc(size_t n, size_t align, int) {
  if (align < 16) align = 16;
  g_arenaUsed = (g_arenaUsed + align - 1) & ~(align - 1);
  void* p = g_arena + g_arenaUsed;
  g_arenaUsed += n;
  if (g_arenaUsed > sizeof g_arena) std::abort();
  return p;
}

void patch_entry(uint64_t rva, void* target) {
  uint8_t* s = (uint8_t*)RVA(rva);
  s[0] = 0x48, s[1] = 0xb8;
  std::memcpy(s + 2, &target, 8);
  s[10] = 0xff, s[11] = 0xe0;
}

alignas(16) uint8_t g_teb[0x2000];
void thread_setup() {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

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
  float f(float s) { return uni(-s, s); }
  bool chance(int pct) { return int(next() % 100) < pct; }
  Vec3 v(float s) { return {f(s), f(s), f(s)}; }
  Vec3 unit() {
    for (;;) {
      Vec3 p = v(1.0f);
      float l = __builtin_sqrtf(p.x * p.x + p.y * p.y + p.z * p.z);
      if (l > 0.1f && l <= 1.0f) return {p.x / l, p.y / l, p.z / l};
    }
  }
  // Mostly ordinary values, sometimes 0, -0, NaN, tiny or large.
  float any(float s) {
    switch (next() % 16) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_nanf("");
      case 3: return uni(0.0f, 1e-4f);
      case 4: return f(1e4f);
      default: return f(s);
    }
  }
};

Mat4 Pose(Rng& r, Vec3 t, float s) {
  Vec3 a = r.unit();
  float ang = r.f(3.14159f), sn = __builtin_sinf(ang * 0.5f), c = __builtin_cosf(ang * 0.5f);
  float x = a.x * sn, y = a.y * sn, z = a.z * sn, w = c;
  Mat4 m{};
  m.r[0] = {s * (1 - 2 * (y * y + z * z)), s * 2 * (x * y + z * w), s * 2 * (x * z - y * w), 0.0f};
  m.r[1] = {s * 2 * (x * y - z * w), s * (1 - 2 * (x * x + z * z)), s * 2 * (y * z + x * w), 0.0f};
  m.r[2] = {s * 2 * (x * z + y * w), s * 2 * (y * z - x * w), s * (1 - 2 * (x * x + y * y)), 0.0f};
  m.r[3] = {t.x, t.y, t.z, 1.0f};
  return m;
}

bool Same(const void* a, const void* b, size_t n) { return std::memcmp(a, b, n) == 0; }

const uint32_t kChains[] = {0x6c8e2082, 0x96811de1, 0xbb15a07f, 0xa8a6e397, 0xb11bab9, 0xd3491188, 0x12345678};
uint32_t PickHash(Rng& r) { return r.chance(92) ? kChains[r.next() % 7] : (uint32_t)r.next(); }

// ---- the scripted engine both sides call ----------------------------------------------------------

// Locators by hash (Anim_JointMatrix 0x2b15fe0), the IK manager and the stash's providers.
struct Script {
  Mat4 loc[8];                      // by kChains index; other hashes take loc[7]
  int providers = 0;                // stash +0xa8
  uint8_t answer[4][8];             // provider p answers hash k: 0 no, 1 yes, 2 no but writes the target
  uint8_t fitFlag[4][8];            // what it writes to *fit when it answers
  Mat4 provided[4][8];              // the target it writes
  Vec3 up;                          // the up source's vf+0x88
  float f6dc, f440;
  bool pinned;
  std::vector<float> fitOff, fitRaw;  // 0x325f3f0 results in call order
  std::vector<Vec3> fitMove;
  size_t fitCalls = 0;
};
Script g_s;

int HashIndex(uint32_t h) {
  for (int k = 0; k < 7; ++k)
    if (kChains[k] == h) return k;
  return 7;
}

bool ScriptProvide(int p, uint32_t hash, Mat4* target, uint8_t* fit) {
  const int k = HashIndex(hash);
  if (g_s.answer[p][k] == 0) return false;
  *target = g_s.provided[p][k];
  if (g_s.answer[p][k] == 2) return false;
  *fit = g_s.fitFlag[p][k];
  return true;
}

float ScriptFit(TargetRecord& rec, Mat4* target, const Mat4& reference) {
  const size_t n = g_s.fitCalls++ % g_s.fitOff.size();
  rec.rawOffset = g_s.fitRaw[n];
  rec.offset = rec.offset + reference.r[3].y;
  target->r[3].x += g_s.fitMove[n].x;
  target->r[3].y += g_s.fitMove[n].y;
  target->r[3].z += g_s.fitMove[n].z;
  return g_s.fitOff[n];
}

struct RayRec {
  Vec3 from, to;
  uint32_t filter;
};
std::vector<RayRec> g_rays;
std::vector<Vec3> g_moves;  // 0x2cf6a30

// Exe side.
alignas(16) uint8_t g_owner[0x100];
alignas(16) uint8_t g_stash[0x100];
alignas(16) uint8_t g_upSource[0x700];
alignas(16) uint8_t g_providers[4][0x10];
alignas(16) Manager g_mgr;
void* g_mgrFound;
uint32_t g_providerHandles[4];
alignas(16) uint8_t g_actorObj[0x80];  // the actor's transform object: matrix at +0, +0x5f shown flag
Mat4& g_actor = *reinterpret_cast<Mat4*>(g_actorObj);

MSABI void* o_find(void*, uint64_t cls) {
  if (cls == RVA(0xc1e2470)) return g_mgrFound;
  if (cls == RVA(0xc2553d0)) return g_stash;
  std::abort();
}
MSABI void* o_resolve(const uint32_t* h) {
  if ((const uint8_t*)h == g_stash + 0xc4) return g_upSource;
  for (int p = 0; p < 4; ++p)
    if (h == &g_providerHandles[p]) return g_providers[p];
  std::abort();
}
MSABI Vec3* o_up(void*, Vec3* out) {
  *out = g_s.up;
  return out;
}
MSABI uint8_t o_provide(void* self, uint32_t hash, Mat4* target, uint8_t* fit) {
  const int p = int(((uint8_t*)self - &g_providers[0][0]) / 0x10);
  return ScriptProvide(p, hash, target, fit);
}
void* g_upVtable[32];
void* g_providerVtable[32];
MSABI const Mat4* o_locator(void*, Mat4* out, uint32_t hash) {
  *out = g_s.loc[HashIndex(hash)];
  return out;
}
MSABI float o_fit(void*, TargetRecord* rec, Mat4* target, const Mat4* reference, float) {
  return ScriptFit(*rec, target, *reference);
}
MSABI void* o_filterInit(uint32_t* q, uint32_t type) {
  *q = type;
  return q;
}
MSABI uint32_t* o_query(void*, uint32_t* handle, const uint32_t* q, const Vec3* from, const Vec3* to, uint8_t, uint8_t,
                        void*) {
  g_rays.push_back({*from, *to, *q});
  *handle = uint32_t(0x100 + g_rays.size());
  return handle;
}
MSABI uint8_t o_pinned(void*) { return g_s.pinned; }
MSABI void o_setPos(void*, const Vec3* p) { g_moves.push_back(*p); }

// Port side.
struct PortWorld final : TargetWorld {
  std::vector<RayRec> rays;
  std::vector<Vec3> moves;
  const Mat4* Actor() override { return &g_actor; }
  bool ActorHidden() override { return false; }
  Mat4 Locator(uint32_t hash) override { return g_s.loc[HashIndex(hash)]; }
  bool Provide(uint32_t hash, Mat4* target, uint8_t* fit) override {
    for (int p = 0; p < g_s.providers; ++p)
      if (ScriptProvide(p, hash, target, fit)) return true;
    return false;
  }
  Vec3 Up() override { return g_s.up; }
  float UpSourceF6dc() override { return g_s.f6dc; }
  float UpSourceF440() override { return g_s.f440; }
  float FitGround(TargetRecord& rec, Mat4* target, const Mat4& reference, float) override {
    return ScriptFit(rec, target, reference);
  }
  uint32_t Ray(const GroundRay& r) override {
    rays.push_back({r.from, r.to, r.filter});
    return uint32_t(0x100 + rays.size());
  }
  bool RootPinned() override { return g_s.pinned; }
  Vec3 ActorPosition() override { return {g_actor.r[3].x, g_actor.r[3].y, g_actor.r[3].z}; }
  void SetActorPosition(const Vec3& p) override { moves.push_back(p); }
};

void MakeScript(Rng& r) {
  for (Mat4& m : g_s.loc) m = Pose(r, r.v(1.2f), r.chance(90) ? 1.0f : r.uni(0.5f, 2.0f));
  g_s.providers = int(r.next() % 4);
  for (int p = 0; p < 4; ++p)
    for (int k = 0; k < 8; ++k) {
      g_s.answer[p][k] = r.chance(40) ? 1 : r.chance(20) ? 2 : 0;
      g_s.fitFlag[p][k] = r.chance(60) ? 0 : r.chance(80) ? 1 : (uint8_t)r.next();
      g_s.provided[p][k] = Pose(r, r.v(50.0f), 1.0f);
    }
  g_s.up = r.chance(70) ? Vec3{0, 1, 0} : r.chance(90) ? r.unit() : Vec3{r.any(1), r.any(1), r.any(1)};
  g_s.f6dc = r.chance(50) ? r.uni(0.0f, 2.0f) : r.any(1.0f);
  g_s.f440 = r.chance(50) ? r.f(1.5f) : r.any(2.0f);
  g_s.pinned = r.chance(20);
  const size_t n = 1 + r.next() % 6;
  g_s.fitOff.resize(n);
  g_s.fitRaw.resize(n);
  g_s.fitMove.resize(n);
  for (size_t i = 0; i < n; ++i) {
    g_s.fitOff[i] = r.chance(80) ? r.f(0.6f) : r.any(1.0f);
    g_s.fitRaw[i] = r.chance(80) ? r.f(0.8f) : r.any(1.0f);
    g_s.fitMove[i] = r.v(0.3f);
  }
  g_s.fitCalls = 0;
}

void MakeRecord(Rng& r, TargetRecord& rec) {
  for (size_t b = 0; b < sizeof rec; ++b) reinterpret_cast<uint8_t*>(&rec)[b] = (uint8_t)r.next();
  rec.hash = PickHash(r);
  rec.enabled = uint8_t(r.chance(80));
  rec.active = uint8_t(r.chance(70));
  rec.useLocator = uint8_t(r.chance(40));
  rec.driven = uint8_t(r.chance(30));
  rec.below = uint8_t(r.chance(50));
  rec.latch = uint8_t(r.chance(20));
  rec.hasLatched = uint8_t(r.chance(30));
  rec.locator = r.chance(50) ? 0 : PickHash(r);
  rec.offset = r.f(1.0f);
  rec.rawOffset = r.f(1.0f);
  rec.normal = r.unit();
  rec.latched = Pose(r, r.v(50.0f), 1.0f);
}

void MakeEntries(Rng& r, Entry* e, uint32_t n) {
  for (uint32_t i = 0; i < n; ++i) {
    for (size_t b = 0; b < sizeof(Entry); ++b) reinterpret_cast<uint8_t*>(&e[i])[b] = (uint8_t)r.next();
    e[i].hash = PickHash(r);
    e[i].kind = int32_t(r.next() % 8) - 1;
    e[i].weight = r.chance(70) ? r.uni(0.0f, 1.0f) : r.any(1.0f);
    e[i].targetWeight = r.chance(70) ? r.uni(0.0f, 1.0f) : r.any(1.0f);
    e[i].rate = r.uni(0.0f, 30.0f);
    e[i].driven = uint8_t(r.chance(50) ? 0 : 1 + r.next() % 3);
  }
}

// Records updated per path (inactive, provided, provided and fitted, locator fit, off), actor moves, mode-1 steps.
uint64_t g_cover[7];

using UpdateFn = MSABI void (*)(void*, float);
using EnableFn = MSABI void (*)(void*, uint32_t, uint8_t, uint8_t, uint8_t, float, float, uint32_t);
using DisableFn = MSABI void (*)(void*, uint32_t, uint8_t);
using CallerFlagFn = MSABI void (*)(void*, uint32_t, uint8_t);

// One component: switches, then 1-3 updates. bad[0] switches, bad[1] update.
void ComponentCase(Rng& r, uint64_t i, uint64_t* bad) {
  MakeScript(r);
  static TargetRecord recs[8], exeRecs[8];
  static Entry entries[10], exeEntries[10];
  const uint32_t n = uint32_t(r.next() % 7);
  for (uint32_t k = 0; k < n; ++k) MakeRecord(r, recs[k]);
  const uint32_t ne = uint32_t(r.next() % 10);
  MakeEntries(r, entries, ne);
  alignas(16) static uint8_t comp[sizeof(TargetComponent)], exeComp[sizeof(TargetComponent)];
  for (uint8_t& b : comp) b = (uint8_t)r.next();
  auto& c = *reinterpret_cast<TargetComponent*>(comp);
  c.owner = g_owner;
  c.count = n;
  c.mode = r.chance(50) ? 1 : int(r.next() % 3);
  c.state = r.chance(90) ? int(r.next() % 7) : int(r.next() % 9) - 1;
  c.pelvis = r.f(0.5f);
  c.pelvisRate = r.chance(80) ? r.uni(0.0f, 3.0f) : r.any(2.0f);
  c.pelvisTimer = r.f(1.0f);
  c.stateTimer = r.chance(80) ? r.uni(0.0f, 1.0f) : r.any(1.0f);
  c.snap = uint8_t(r.chance(20));
  c.filter = uint32_t(r.next() % 16);

  g_actor = Pose(r, r.v(100.0f), 1.0f);
  const void* ap = &g_actor;
  std::memcpy(g_owner, &ap, 8);
  g_mgrFound = r.chance(3) ? nullptr : &g_mgr;
  for (int p = 0; p < 4; ++p) {
    void* vt = g_providerVtable;
    std::memcpy(g_providers[p], &vt, 8);
  }
  void* vt = g_upVtable;
  std::memcpy(g_upSource, &vt, 8);
  std::memcpy(g_upSource + 0x6dc, &g_s.f6dc, 4);
  std::memcpy(g_upSource + 0x440, &g_s.f440, 4);
  void* hp = g_providerHandles;
  std::memcpy(g_stash + 0xa0, &hp, 8);
  g_stash[0xa8] = uint8_t(g_s.providers);

  const auto sync = [&] {
    std::memcpy(exeRecs, recs, sizeof recs);
    std::memcpy(exeEntries, entries, sizeof entries);
    std::memcpy(exeComp, comp, sizeof comp);
    auto& ec = *reinterpret_cast<TargetComponent*>(exeComp);
    ec.records = exeRecs;
    c.records = recs;
    g_mgr.entries = exeEntries;
    g_mgr.count = ne;
  };
  Manager pm{};
  pm.entries = entries;
  pm.count = ne;
  const auto same = [&] {
    auto& ec = *reinterpret_cast<TargetComponent*>(exeComp);
    ec.records = recs;
    const bool s = Same(exeComp, comp, sizeof comp) && Same(exeRecs, recs, sizeof(TargetRecord) * n) &&
                   Same(exeEntries, entries, sizeof(Entry) * ne);
    ec.records = exeRecs;
    return s;
  };
  sync();
  for (int k = 0; k < 3; ++k) {
    const uint32_t hash = PickHash(r);
    const uint8_t a = uint8_t(r.chance(50)), b = uint8_t(r.chance(50)), d = uint8_t(r.chance(50));
    const float up = r.chance(80) ? 0.45f : r.any(1.0f), down = r.chance(80) ? 0.45f : r.any(1.0f);
    const uint32_t loc = r.chance(50) ? 0 : PickHash(r);
    switch (r.next() % 3) {
      case 0:
        ((EnableFn)RVA(0x325e780))(exeComp, hash, a, b, d, up, down, loc);
        EnableChain(c, hash, a, b, d, up, down, loc);
        break;
      case 1:
        ((DisableFn)RVA(0x325e720))(exeComp, hash, d);
        DisableChain(c, hash, d);
        break;
      default:
        ((CallerFlagFn)RVA(0x3260310))(&g_mgr, hash, d);
        SetCallerFlag(pm, hash, d);
        break;
    }
  }
  if (!same() && bad[0]++ < 5) std::printf("switches %llu differ\n", (unsigned long long)i);
  sync();
  for (int step = 0; step < 1 + int(r.next() % 3); ++step) {
    const float dt = r.chance(80) ? 1.0f / 30.0f : r.chance(50) ? 0.0f : r.any(0.1f);
    g_rays.clear();
    g_moves.clear();
    PortWorld w;
    const size_t fitStart = g_s.fitCalls;
    ((UpdateFn)RVA(0x3260a80))(exeComp, dt);
    g_s.fitCalls = fitStart;
    UpdateTargets(c, g_mgrFound ? &pm : nullptr, dt, w);
    bool s = same() && g_rays.size() == w.rays.size() && g_moves.size() == w.moves.size();
    for (size_t k = 0; s && k < g_rays.size(); ++k) s = Same(&g_rays[k], &w.rays[k], sizeof(RayRec));
    for (size_t k = 0; s && k < g_moves.size(); ++k) s = Same(&g_moves[k], &w.moves[k], sizeof(Vec3));
    if (!s) {
      if (bad[1]++ < 5)
        std::printf("update %llu step %d differs (n %u, mode %d, state %d, rays %zu/%zu)\n", (unsigned long long)i,
                    step, n, c.mode, c.state, g_rays.size(), w.rays.size());
      return;
    }
    for (uint32_t k = 0; k < n; ++k) {
      const TargetRecord& t = recs[k];
      if (!t.enabled) continue;
      ++g_cover[!t.active ? 0 : t.provided ? (t.fit ? 2 : 1) : t.useLocator ? 3 : 4];
    }
    g_cover[5] += g_moves.size();
    g_cover[6] += c.mode == 1 && dt > 0.0f;
  }
}

// IKManager vf12 0x325dc70: the stores 0x28e90f0 / 0x28e92d0 and the entity lookups.
struct Store {
  int kind;  // 0 matrix, 1 point
  uint32_t handle, hash;
  Mat4 m;
  Vec3 p;
  float weight;
  uint8_t flag;
};
std::vector<Store> g_stores;
MSABI uint8_t o_storeMatrix(void*, uint32_t handle, uint32_t hash, const Mat4* m, float w, uint8_t flag) {
  Store s{};
  s.kind = 0, s.handle = handle, s.hash = hash, s.m = *m, s.weight = w, s.flag = flag;
  g_stores.push_back(s);
  return 1;
}
MSABI uint8_t o_storePoint(void*, uint32_t handle, uint32_t hash, const Vec3* p, float w, uint8_t flag) {
  Store s{};
  s.kind = 1, s.handle = handle, s.hash = hash, s.p = *p, s.weight = w, s.flag = flag;
  g_stores.push_back(s);
  return 1;
}
// Entities by handle: 0 none, 1 no transform, 2 hidden, 3 shown; joints by hash: 0 neither, 1 locator, 2 joint.
uint8_t g_entityKind[4];
Mat4 g_entityMat[4], g_jointLoc[8], g_jointJoint[8];
uint8_t g_jointKind[8];
alignas(16) uint8_t g_entity[4][0x10];
alignas(16) uint8_t g_entityXf[4][0x60];
MSABI void* o_entity(const uint32_t* h) {
  const uint32_t k = *h & 3;
  if (g_entityKind[k] == 0) return nullptr;
  void* x = g_entityKind[k] == 1 ? nullptr : g_entityXf[k];
  std::memcpy(g_entity[k], &x, 8);
  if (x) {
    std::memcpy(g_entityXf[k], &g_entityMat[k], sizeof(Mat4));
    g_entityXf[k][0x5f] = g_entityKind[k] == 2;
  }
  return g_entity[k];
}
MSABI uint8_t o_hasLocator(void*, uint32_t h) { return g_jointKind[HashIndex(h)] == 1; }
MSABI uint8_t o_hasJoint(void*, uint32_t h) { return g_jointKind[HashIndex(h)] == 2; }
MSABI const Mat4* o_jointLoc(void*, Mat4* out, uint32_t h) {
  *out = g_jointLoc[HashIndex(h)];
  return out;
}
MSABI const Mat4* o_jointJoint(void*, Mat4* out, uint32_t h) {
  *out = g_jointJoint[HashIndex(h)];
  return out;
}

struct PortStore final : StoreWorld {
  uint32_t handle;
  std::vector<Store> stores;
  void StoreMatrix(uint32_t hash, const Mat4& m, float w, uint8_t flag) override {
    Store s{};
    s.kind = 0, s.handle = handle, s.hash = hash, s.m = m, s.weight = w, s.flag = flag;
    stores.push_back(s);
  }
  void StorePoint(uint32_t hash, const Vec3& p, float w, uint8_t flag) override {
    Store s{};
    s.kind = 1, s.handle = handle, s.hash = hash, s.p = p, s.weight = w, s.flag = flag;
    stores.push_back(s);
  }
  bool Entity(uint32_t h, const Mat4** m, bool* hidden) override {
    const uint32_t k = h & 3;
    if (g_entityKind[k] == 0) return false;
    *m = g_entityKind[k] == 1 ? nullptr : &g_entityMat[k];
    *hidden = g_entityKind[k] == 2;
    return true;
  }
  bool EntityJoint(uint32_t, uint32_t hash, Mat4* model) override {
    const int k = HashIndex(hash);
    if (g_jointKind[k] == 1) *model = g_jointLoc[k];
    else if (g_jointKind[k] == 2) *model = g_jointJoint[k];
    else return false;
    return true;
  }
};

using PassFn = MSABI uint8_t (*)(void*, const uint32_t*, void*, void*, int);

void PassCase(Rng& r, uint64_t i, uint64_t* bad) {
  static Entry entries[8];
  static TargetRecord recs[6];
  const uint32_t ne = 1 + uint32_t(r.next() % 8), nr = uint32_t(r.next() % 6);
  MakeEntries(r, entries, ne);
  for (uint32_t k = 0; k < ne; ++k) {
    entries[k].kind = r.chance(85) ? int32_t(r.next() % 6) : int32_t(r.next() % 9) - 1;
    entries[k].entity = (uint32_t)r.next();
    entries[k].joint = PickHash(r);
    entries[k].target = Pose(r, r.v(50.0f), r.chance(80) ? 1.0f : r.uni(0.5f, 2.0f));
    entries[k].weight = r.chance(80) ? r.uni(0.0f, 1.0f) : r.any(1.0f);
  }
  for (uint32_t k = 0; k < nr; ++k) {
    MakeRecord(r, recs[k]);
    recs[k].provided = uint8_t(r.chance(50));
    recs[k].target = Pose(r, r.v(50.0f), 1.0f);
  }
  for (int k = 0; k < 4; ++k) {
    g_entityKind[k] = uint8_t(r.next() % 4);
    g_entityMat[k] = Pose(r, r.v(50.0f), 1.0f);
  }
  for (int k = 0; k < 8; ++k) {
    g_jointKind[k] = uint8_t(r.next() % 3);
    g_jointLoc[k] = Pose(r, r.v(1.0f), 1.0f);
    g_jointJoint[k] = Pose(r, r.v(1.0f), 1.0f);
  }
  alignas(16) static uint8_t comp[sizeof(TargetComponent)];
  std::memset(comp, 0, sizeof comp);
  auto& c = *reinterpret_cast<TargetComponent*>(comp);
  c.records = recs;
  c.count = nr;
  const bool withTargets = r.chance(70);
  Manager m{};
  m.entries = entries;
  m.count = ne;
  const uint32_t handle = (uint32_t)r.next();
  for (uint32_t k = 0; k < ne; ++k) {
    g_stores.clear();
    PortStore w;
    w.handle = handle;
    const uint8_t ro = ((PassFn)RVA(0x325dc70))(&m, &handle, nullptr, withTargets ? comp : nullptr, int(k));
    const bool rp = PassTarget(m, withTargets ? &c : nullptr, int(k), w);
    bool s = ro == rp && g_stores.size() == w.stores.size();
    for (size_t j = 0; s && j < g_stores.size(); ++j) s = Same(&g_stores[j], &w.stores[j], sizeof(Store));
    if (!s && bad[0]++ < 5) {
      std::printf("pass %llu entry %u differs (kind %d, %d/%d, stores %zu/%zu)\n", (unsigned long long)i, k,
                  entries[k].kind, ro, rp, g_stores.size(), w.stores.size());
      if (g_stores.size() == 1 && w.stores.size() == 1) {
        const Store &a = g_stores[0], &b = w.stores[0];
        std::printf("  exe %d %08x %08x p %g %g %g m3 %g %g %g w %g f %d\n", a.kind, a.handle, a.hash, a.p.x, a.p.y,
                    a.p.z, a.m.r[3].x, a.m.r[3].y, a.m.r[3].z, a.weight, a.flag);
        std::printf("  port %d %08x %08x p %g %g %g m3 %g %g %g w %g f %d\n", b.kind, b.handle, b.hash, b.p.x, b.p.y,
                    b.p.z, b.m.r[3].x, b.m.r[3].y, b.m.r[3].z, b.weight, b.flag);
      }
    }
  }
}

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  const uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 200000;
  load_images();
  thread_setup();
  // .data 0xa019980: the identity the startup initialiser 0x294fa0 writes.
  *(Mat4*)RVA(0xa019980) = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  patch_entry(0x2af35f0, (void*)&o_scope);
  patch_entry(0x2af4500, (void*)&o_alloc);
  patch_entry(0x2af4490, (void*)&o_alloc);
  patch_entry(0x2af3660, (void*)&o_close);
  patch_entry(0x29bd860, (void*)&o_find);
  patch_entry(0x29bea20, (void*)&o_find);
  patch_entry(0x29bd7b0, (void*)&o_resolve);
  patch_entry(0x2b15fe0, (void*)&o_locator);
  patch_entry(0x325f3f0, (void*)&o_fit);
  patch_entry(0x2bcdee0, (void*)&o_filterInit);
  for (uint64_t f : {0x2be4170, 0x2bd6cd0, 0x2bd6bc0, 0x2bce250, 0x2bd6b90}) patch_entry(f, (void*)&stub_zero);
  patch_entry(0x2c006d0, (void*)&o_query);
  patch_entry(0x3267570, (void*)&o_pinned);
  patch_entry(0x2cf6a30, (void*)&o_setPos);
  g_upVtable[0x88 / 8] = (void*)&o_up;
  g_providerVtable[0x50 / 8] = (void*)&o_provide;

  uint64_t bad[4] = {};
  Rng r(1);
  for (uint64_t i = 0; i < N; ++i) ComponentCase(r, i, bad);

  patch_entry(0x28e90f0, (void*)&o_storeMatrix);
  patch_entry(0x28e92d0, (void*)&o_storePoint);
  patch_entry(0x28a8970, (void*)&o_entity);
  patch_entry(0x2b16f60, (void*)&o_hasLocator);
  patch_entry(0x2b16f20, (void*)&o_hasJoint);
  patch_entry(0x2b15fe0, (void*)&o_jointLoc);
  patch_entry(0x2b15dc0, (void*)&o_jointJoint);
  for (uint64_t i = 0; i < N; ++i) PassCase(r, i, bad + 2);

  std::printf("update records: inactive %llu, provided %llu, provided+fit %llu, locator fit %llu, off %llu; actor moves "
              "%llu, mode-1 steps %llu\n",
              (unsigned long long)g_cover[0], (unsigned long long)g_cover[1], (unsigned long long)g_cover[2],
              (unsigned long long)g_cover[3], (unsigned long long)g_cover[4], (unsigned long long)g_cover[5],
              (unsigned long long)g_cover[6]);
  std::printf("ik_targets_oracle: %llu component cases, %llu manager vf12 cases; mismatches switches %llu, update "
              "%llu, vf12 %llu\n",
              (unsigned long long)N, (unsigned long long)N, (unsigned long long)bad[0], (unsigned long long)bad[1],
              (unsigned long long)bad[2]);
  return bad[0] || bad[1] || bad[2] ? 1 : 0;
}
