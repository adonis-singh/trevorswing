// Oracle test of port/wallcrawl/ik_targets.cpp vs Spider-Man2.exe's WallCrawlCustomIKTargets (mapped at
// 0x140000000, CRT imports bound to Wine's ucrtbase.dll): constructor 0x101fde0, vf0 0x101f410, 0x10201a0 /
// 0x10201b0 / 0x1020210, vf10 0x101f650, vf11 0x101fc80, the probes 0x1020ce0 (0x1020060) and the fit 0x1020230 on
// random components. The engine calls around them are patched to scripted answers both sides share (skeleton, clip
// poses, mover, collision results with hit entities and meshes, platform); compared bit for bit: the component and
// every call out (rays issued, the hero's matrix). Needs the game files.
//
//   wallcrawl_ik_oracle [cases]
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
#include "msm2/wallcrawl_ik.h"

using namespace msm2;
using namespace msm2::wallcrawl;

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

uint64_t Mix(uint64_t z) {
  z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
  z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
  return z ^ (z >> 31);
}

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed * 0x9e3779b97f4a7c15ull + 0x632be59bd9b4e019ull) {}
  uint64_t next() { return Mix(s += 0x9e3779b97f4a7c15ull); }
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
  float any(float s) {
    switch (next() % 16) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_nanf("");
      case 3: return uni(0.0f, 1e-4f);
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

// ---- the scripted engine --------------------------------------------------------------------------

int HashIndex(uint32_t h) {
  for (int k = 0; k < 9; ++k)
    if (kIkTargetChains[k] == h) return k;
  return 9;
}

struct Script {
  uint64_t seed;
  bool restricted, mover, platform;
  Vec3 vel, up;
  uint8_t skel[10];        // 0 neither, 1 locator, 2 joint, 3 both
  Mat4 loc[10], joint[10];  // model space
  Mat4 clip[10];            // clip pose at time 0
  Vec3 clipVel[10];         // its translation per second of clip time
  bool clipOn, loops;
  float phase, length;
  uint64_t clock;
  int hitPct, bodyPct;      // % of results with a hit, % of hits with a body
  uint8_t entityKind[4];    // 0 none, 1 hidden, 2 shown
  uint32_t triangles[12];
  bool meshFound[4];
  Vec3 meshPoint[4], meshNormal[4];
  Vec3 platformMove, platformTurn;
};
Script g_s;

// The collision result for a handle: deterministic in (seed, handle).
coll::Hit g_hitPool[64];
coll::HitList g_listPool[64];
int g_pool;
const Mat4* g_actor;
const coll::Hit* ScriptResult(uint32_t h) {
  if (h == 0xffff) return nullptr;  // 0x2bf3110: no slot
  const uint64_t z = Mix(g_s.seed ^ (uint64_t(h) * 0x9e3779b97f4a7c15ull));
  if (int(z % 100) >= g_s.hitPct) return nullptr;
  coll::Hit& hit = g_hitPool[g_pool % 64];
  hit = {};
  Rng r(z);
  const Vec3 base{g_actor->r[3].x, g_actor->r[3].y, g_actor->r[3].z};
  hit.pos = r.chance(95) ? Vec3{base.x + r.f(1.5f), base.y + r.f(1.5f), base.z + r.f(1.5f)}
                         : Vec3{r.any(5), r.any(5), r.any(5)};
  hit.normal = r.unit();
  hit.body = int(r.next() % 100) < g_s.bodyPct ? uint32_t(1u << 24 | (r.next() % 4)) : 0;
  hit.fraction = r.uni(0.0f, 1.0f);
  hit.part = -1;
  return &hit;
}

// Exe side: owner, its components and the hit entities.
alignas(16) uint8_t g_owner[0x100];
alignas(16) uint8_t g_actorObj[0x80];  // the hero's transform object: matrix at +0, +0x5f
alignas(16) uint8_t g_mover[0x10], g_animComp[0x10], g_rider[0x100], g_instance[0x410];
void* g_moverVtable[32];
std::vector<std::pair<Vec3, Vec3>> g_rays;
std::vector<Mat4> g_setActor;

MSABI void* o_find(void*, uint64_t cls) {
  if (cls == RVA(0xc22b320)) return g_s.mover ? g_mover : nullptr;
  if (cls == RVA(0xba9e3a0)) return g_animComp;
  if (cls == RVA(0xc22cdf0)) return g_s.platform ? g_rider : nullptr;
  std::abort();
}
MSABI Vec3* o_vel(void*, Vec3* out, uint8_t) {
  *out = g_s.vel;
  return out;
}
MSABI Vec3* o_up(void*, Vec3* out) {
  *out = g_s.up;
  return out;
}
MSABI uint32_t* o_handleGet(void*, uint32_t* out, uint32_t) {
  *out = 7;
  return out;
}
MSABI void* o_lookup(void*, uint32_t) { return g_s.clipOn ? g_instance : nullptr; }
MSABI uint8_t o_hasLocator(void*, uint32_t h) { return g_s.skel[HashIndex(h)] & 1; }
MSABI uint8_t o_hasJoint(void*, uint32_t h) { return (g_s.skel[HashIndex(h)] >> 1) & 1; }
MSABI const Mat4* o_locator(void*, Mat4* out, uint32_t h) {
  *out = g_s.loc[HashIndex(h)];
  return out;
}
MSABI const Mat4* o_joint(void*, Mat4* out, uint32_t h) {
  *out = g_s.joint[HashIndex(h)];
  return out;
}
Mat4 ClipAt(uint32_t h, float t, bool joint) {
  const int k = HashIndex(h);
  Mat4 m = g_s.clip[k];
  m.r[3].x += g_s.clipVel[k].x * t + (joint ? 0.25f : 0.0f);
  m.r[3].y += g_s.clipVel[k].y * t;
  m.r[3].z += g_s.clipVel[k].z * t;
  return m;
}
MSABI const Mat4* o_clipLocator(void*, Mat4* out, void*, float t, uint32_t h, void*) {
  *out = ClipAt(h, t, false);
  return out;
}
MSABI const Mat4* o_clipJoint(void*, Mat4* out, void*, float t, uint32_t h, void*) {
  *out = ClipAt(h, t, true);
  return out;
}
MSABI uint32_t* o_ray(void*, uint32_t* out, const void*, const Vec3* from, const Vec3* to, uint8_t, uint8_t, void*) {
  g_rays.push_back({*from, *to});
  *out = uint32_t(0x200 + g_rays.size());
  return out;
}
MSABI void* o_getResult(uint32_t* h) {
  const uint32_t handle = *h;
  *h = 0xffff;
  const coll::Hit* hit = ScriptResult(handle);
  if (!hit) return nullptr;
  coll::HitList& l = g_listPool[g_pool++ % 64];
  l.hits = const_cast<coll::Hit*>(hit);
  l.stored = l.count = 1;
  return &l;
}
// Hit entities by body index: +0x5f, +0x80 model (+0x90 mesh list, +0x98 records), +0x94 = 0xffff.
alignas(16) uint8_t g_entity[4][0x100], g_model[4][0x100], g_meshList[4][0x30], g_records[4][3][0x80];
uint16_t g_indices[4][3];
MSABI void* o_entityOf(void*, uint32_t index) {
  const uint32_t k = index & 3;
  if (g_s.entityKind[k] == 0) return nullptr;
  uint8_t* e = g_entity[k];
  e[0x5f] = g_s.entityKind[k] == 1;
  void* m = g_model[k];
  std::memcpy(e + 0x80, &m, 8);
  const uint16_t none = 0xffff;
  std::memcpy(e + 0x94, &none, 2);
  void* list = g_meshList[k];
  std::memcpy(g_model[k] + 0x90, &list, 8);
  void* recs = g_records[k];
  std::memcpy(g_model[k] + 0x98, &recs, 8);
  const uint16_t start = 0, count = 3;
  std::memcpy(g_meshList[k], &start, 2);
  std::memcpy(g_meshList[k] + 2, &count, 2);
  void* idx = g_indices[k];
  std::memcpy(g_meshList[k] + 0x28, &idx, 8);
  for (int j = 0; j < 3; ++j) {
    g_indices[k][j] = uint16_t(j);
    std::memcpy(g_records[k][j], &g_s.triangles[k * 3 + j], 4);
  }
  return e;
}
// The mesh list's records each hold 3 x their triangles (u32, summed with wrap-around).
uint32_t EntityTriangles(uint32_t k) {
  uint32_t n = 0;
  for (int j = 0; j < 3; ++j) n += g_s.triangles[k * 3 + j] / 3;
  return n;
}
struct MeshIn {
  Vec3 from, dir;
};
std::vector<MeshIn> g_meshQueries;
MSABI uint8_t o_meshPoint(const MeshIn* in, void* model, void*, void*, void*, int, float* out, float*, void*, void*) {
  g_meshQueries.push_back(*in);
  const int k = int(((uint8_t*)model - g_model[0]) / 0x100);
  if (!g_s.meshFound[k]) return 0;
  std::memcpy(out, &g_s.meshPoint[k], 12);
  std::memcpy(out + 4, &g_s.meshNormal[k], 12);
  return 1;
}
MSABI uint8_t o_restricted(void*) { return g_s.restricted; }
MSABI void o_setActor(void*, const Mat4* m, void*) { g_setActor.push_back(*m); }
alignas(16) uint8_t g_riderEntity[0x10];
MSABI void* o_entityHandle(const void*) { return g_riderEntity; }
Vec3 PlatformPointOf(const Vec3& p) { return {p.x + g_s.platformMove.x, p.y * 0.5f + g_s.platformMove.y, p.z}; }
Vec3 PlatformDirOf(const Vec3& d) { return {d.x + g_s.platformTurn.x, d.y * 2.0f, d.z - g_s.platformTurn.z}; }
MSABI Vec3* o_platformPoint(void*, Vec3* out, const Vec3* in) {
  *out = PlatformPointOf(*in);
  return out;
}
Vec3 g_driverPos;
MSABI Vec3* o_driverPos(void*) { return &g_driverPos; }
MSABI Vec3* o_platformDir(void*, Vec3* out, const Vec3*, const Vec3* in) {
  *out = PlatformDirOf(*in);
  return out;
}

// Probing frames, ray hits, valid contacts, hand-ray hits, mesh contacts, body fits, platform cases, clip samples.
uint64_t g_cover[8];

// Port side.
struct PortWorld final : IkTargetsWorld {
  std::vector<std::pair<Vec3, Vec3>> rays;
  std::vector<Mat4> setActor;
  std::vector<MeshIn> meshQueries;
  const Mat4* Actor() override { return g_actor; }
  bool ActorHidden() override { return false; }
  void SetActor(const Mat4& m) override { setActor.push_back(m); }
  bool Restricted() override { return g_s.restricted; }
  bool Mover(Vec3* vel, Vec3* up) override {
    if (!g_s.mover) return false;
    *vel = g_s.vel, *up = g_s.up;
    return true;
  }
  bool HasLocator(uint32_t h) override { return g_s.skel[HashIndex(h)] & 1; }
  bool HasJoint(uint32_t h) override { return (g_s.skel[HashIndex(h)] >> 1) & 1; }
  Mat4 Locator(uint32_t h) override { return g_s.loc[HashIndex(h)]; }
  Mat4 Joint(uint32_t h) override { return g_s.joint[HashIndex(h)]; }
  bool Clip(float* phase, float* length, bool* loops) override {
    if (!g_s.clipOn) return false;
    *phase = g_s.phase, *length = g_s.length, *loops = g_s.loops;
    return true;
  }
  Mat4 ClipLocator(uint32_t h, float t) override {
    ++g_cover[7];
    return ClipAt(h, t, false);
  }
  Mat4 ClipJoint(uint32_t h, float t) override {
    ++g_cover[7];
    return ClipAt(h, t, true);
  }
  uint64_t Clock() override { return g_s.clock; }
  uint32_t Ray(const Vec3& from, const Vec3& to) override {
    rays.push_back({from, to});
    return uint32_t(0x200 + rays.size());
  }
  const IkTargets* self = nullptr;
  const coll::Hit* Result(uint32_t* h) override {
    const uint32_t handle = *h;
    *h = 0xffff;
    const coll::Hit* hit = ScriptResult(handle);
    const bool hand = self && h >= &self->handRays[0][0] && h <= &self->handRays[1][3];
    g_cover[hand ? 3 : 1] += hit != nullptr;
    return hit;
  }
  bool HitMesh(const coll::Hit& hit, uint32_t* triangles) override {
    if (!(hit.body >> 24)) return false;
    const uint32_t k = hit.body & 3;
    if (g_s.entityKind[k] != 2) return false;
    *triangles = EntityTriangles(k);
    return true;
  }
  bool MeshPoint(const coll::Hit& hit, const Vec3& from, const Vec3& dir, Vec3* point, Vec3* normal) override {
    meshQueries.push_back({from, dir});
    const uint32_t k = hit.body & 3;
    if (!g_s.meshFound[k]) return false;
    *point = g_s.meshPoint[k], *normal = g_s.meshNormal[k];
    return true;
  }
  bool Platform() override { return g_s.platform; }
  Vec3 PlatformPoint(const Vec3& p) override { return PlatformPointOf(p); }
  Vec3 PlatformDir(const Vec3& d) override { return PlatformDirOf(d); }
};

void MakeScript(Rng& r) {
  g_s.seed = r.next();
  g_s.restricted = r.chance(20);
  g_s.mover = r.chance(85);
  g_s.platform = r.chance(10);
  g_s.vel = r.chance(80) ? r.v(6.0f) : Vec3{r.any(5), r.any(5), r.any(5)};
  g_s.up = r.chance(70) ? Vec3{g_actor->r[1].x, g_actor->r[1].y, g_actor->r[1].z} : r.unit();
  for (int k = 0; k < 10; ++k) {
    g_s.skel[k] = uint8_t(r.chance(85) ? 1 + r.next() % 3 : 0);
    g_s.loc[k] = Pose(r, r.v(1.0f), 1.0f);
    g_s.joint[k] = Pose(r, r.v(1.0f), 1.0f);
    g_s.clip[k] = Pose(r, r.v(1.0f), 1.0f);
    g_s.clipVel[k] = r.v(1.0f);
  }
  g_s.clipOn = r.chance(85);
  g_s.loops = r.chance(50);
  g_s.phase = r.chance(90) ? r.uni(0.0f, 1.0f) : r.any(1.0f);
  g_s.length = r.chance(90) ? r.uni(0.1f, 3.0f) : r.any(1.0f);
  g_s.clock = r.next();
  g_s.hitPct = r.chance(20) ? 100 : int(r.next() % 101);
  g_s.bodyPct = r.chance(70) ? 0 : int(r.next() % 101);
  for (int k = 0; k < 4; ++k) {
    g_s.entityKind[k] = uint8_t(r.next() % 3);
    const uint32_t scale = r.chance(50) ? 400 : r.chance(80) ? 4000 : 0;
    for (int j = 0; j < 3; ++j) g_s.triangles[k * 3 + j] = scale ? uint32_t(r.next() % scale) : uint32_t(r.next());
    g_s.meshFound[k] = r.chance(70);
    g_s.meshPoint[k] = {g_actor->r[3].x + r.f(2.0f), g_actor->r[3].y + r.f(2.0f), g_actor->r[3].z + r.f(2.0f)};
    g_s.meshNormal[k] = r.unit();
  }
  g_s.platformMove = r.v(0.5f);
  g_s.platformTurn = r.v(0.5f);
  g_instance[4] = uint8_t(g_s.loops ? 4 : 0);
  std::memcpy(g_instance + 0x3f4, &g_s.phase, 4);
  std::memcpy(g_instance + 0x400, &g_s.length, 4);
  std::memcpy((void*)RVA(0xc10e6e0), &g_s.clock, 8);
}

void MakeTargets(Rng& r, IkTargets& t) {
  for (size_t b = 0; b < sizeof t; ++b) reinterpret_cast<uint8_t*>(&t)[b] = (uint8_t)r.next();
  t.owner = g_owner;
  t.timeScale = r.chance(90) ? 1.0f : r.uni(0.0f, 2.0f);
  t.compFlags = uint8_t(r.chance(80) ? 1 : r.next());
  for (int i = 0; i < 9; ++i) {
    t.chains[i].hash = r.chance(95) ? kIkTargetChains[i] : (uint32_t)r.next();
    t.chains[i].flags = (uint8_t)r.next();
  }
  for (auto& rr : t.rays)
    for (uint32_t& h : rr) h = r.chance(30) ? 0xffff : uint32_t(r.next() % 0x40);
  for (auto& rr : t.handRays)
    for (uint32_t& h : rr) h = r.chance(30) ? 0xffff : uint32_t(r.next() % 0x40);
  for (int i = 0; i < 9; ++i) {
    t.model[i] = Pose(r, r.v(1.0f), 1.0f);
    t.world[i] = Mul(t.model[i], *g_actor);
    IkContact& c = t.contacts[i];
    c.pos = {g_actor->r[3].x + r.f(1.0f), g_actor->r[3].y + r.f(1.0f), g_actor->r[3].z + r.f(1.0f)};
    c.normal = r.unit();
    c.flags = uint8_t(r.chance(80) ? r.next() % 4 : r.next());
    t.height[i] = r.chance(90) ? r.f(0.5f) : r.any(1.0f);
    t.heightVel[i] = r.chance(90) ? r.f(2.0f) : r.any(1.0f);
  }
  t.held = r.chance(50) ? *g_actor : Pose(r, r.v(50.0f), 1.0f);
  t.tilt = {{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}};
  for (int s = 0; s < 2; ++s) {
    t.handOffset[s] = r.v(0.3f);
    t.handVel[s] = r.f(1.0f);
  }
  t.meanHeight = r.f(0.3f), t.meanHeightVel = r.f(1.0f);
  t.bodyOffset = r.chance(90) ? r.f(0.3f) : r.any(1.0f), t.bodyOffsetVel = r.f(1.0f);
  t.bodyAngle = r.chance(90) ? r.f(0.3f) : r.any(4.0f), t.bodyAngleVel = r.f(1.0f);
  t.state = uint8_t(r.next());
}

using Fn = MSABI void (*)(void*);
using FnF = MSABI void (*)(void*, float);
using FnB = MSABI void (*)(void*, uint8_t);
using OffsetFn = MSABI float (*)(void*);
using ProvideFn = MSABI uint8_t (*)(void*, uint32_t, Mat4*);


void Case(Rng& r, uint64_t i, uint64_t* bad) {
  static Mat4 actor;
  actor = Pose(r, r.v(100.0f), 1.0f);
  std::memcpy(g_actorObj, &actor, sizeof actor);
  g_actorObj[0x5f] = 0;
  g_actor = &actor;
  const void* ap = g_actorObj;
  std::memcpy(g_owner, &ap, 8);
  MakeScript(r);
  g_driverPos = r.v(10.0f);
  alignas(16) static IkTargets t, e;
  MakeTargets(r, t);
  std::memcpy(&e, &t, sizeof t);
  PortWorld w;
  w.self = &t;
  const auto same = [&] {
    bool s = Same(&e, &t, sizeof t) && g_rays.size() == w.rays.size() && g_setActor.size() == w.setActor.size() &&
             g_meshQueries.size() == w.meshQueries.size();
    for (size_t k = 0; s && k < g_rays.size(); ++k)
      s = Same(&g_rays[k], &w.rays[k], sizeof(g_rays[k]));
    for (size_t k = 0; s && k < g_setActor.size(); ++k) s = Same(&g_setActor[k], &w.setActor[k], sizeof(Mat4));
    for (size_t k = 0; s && k < g_meshQueries.size(); ++k) s = Same(&g_meshQueries[k], &w.meshQueries[k], sizeof(MeshIn));
    return s;
  };
  g_rays.clear(), g_setActor.clear(), g_meshQueries.clear();

  switch (r.next() % 8) {
    case 0:
      ((Fn)RVA(0x101fde0))(&e);
      IkTargetsConstruct(t);
      std::memcpy(&e, &t, 0x48);  // the vtable and component fields the constructor sets
      break;
    case 1:
      ((Fn)RVA(0x101f410))(&e);
      IkTargetsActivate(t, w);
      break;
    default: break;
  }
  if (!same()) {
    if (bad[0]++ < 5) std::printf("construct/activate %llu differs\n", (unsigned long long)i);
    return;
  }
  for (int step = 0; step < 1 + int(r.next() % 4); ++step) {
    const float dt = r.chance(85) ? 1.0f / 30.0f : r.any(0.1f);
    switch (r.next() % 10) {
      case 0: {
        const float v = r.f(0.3f);
        ((FnF)RVA(0x10201b0))(&e, v);
        IkTargetsSnap(t, v);
        break;
      }
      case 1: {
        const uint8_t on = uint8_t(r.chance(50));
        ((FnB)RVA(0x1020210))(&e, on);
        IkTargetsHold(t, on);
        break;
      }
      case 2:
        ((Fn)RVA(0x101fc80))(&e);
        IkTargetsRestore(t, w);
        break;
      default: {
        const int before = int(g_rays.size());
        uint32_t comps = 0;
        void* list[1] = {&e};
        using BatchFn = MSABI void (*)(void**, uint32_t, float);
        ((BatchFn)RVA(0x101fd00))(list, 1, dt);
        IkTargetsFrame(t, dt, w);
        (void)comps;
        g_cover[0] += int(g_rays.size()) > before;
        break;
      }
    }
    if (!same()) {
      if (bad[1]++ < 5) {
        std::printf("frame %llu step %d differs (rays %zu/%zu, actor %zu/%zu, mesh %zu/%zu, state %02x)\n",
                    (unsigned long long)i, step, g_rays.size(), w.rays.size(), g_setActor.size(), w.setActor.size(),
                    g_meshQueries.size(), w.meshQueries.size(), t.state);
        for (size_t b = 0; b < sizeof t; b += 4)
          if (!Same((uint8_t*)&e + b, (uint8_t*)&t + b, 4)) {
            float x, y;
            std::memcpy(&x, (uint8_t*)&e + b, 4);
            std::memcpy(&y, (uint8_t*)&t + b, 4);
            std::printf("  +0x%zx exe %08x %g port %08x %g\n", b, *(uint32_t*)((uint8_t*)&e + b), x,
                        *(uint32_t*)((uint8_t*)&t + b), y);
          }
        for (size_t k = 0; k < g_rays.size() && k < w.rays.size(); ++k)
          if (!Same(&g_rays[k], &w.rays[k], sizeof(g_rays[k])))
            std::printf("  ray %zu exe %g %g %g port %g %g %g\n", k, g_rays[k].first.x, g_rays[k].first.y,
                        g_rays[k].first.z, w.rays[k].first.x, w.rays[k].first.y, w.rays[k].first.z);
      }
      return;
    }
    const float off = ((OffsetFn)RVA(0x10201a0))(&e);
    const float offp = IkTargetsOffset(t);
    if (!Same(&off, &offp, 4) && bad[2]++ < 5) std::printf("offset %llu differs\n", (unsigned long long)i);
    for (int k = 0; k < 3; ++k) {
      const uint32_t hash = r.chance(90) ? kIkTargetChains[r.next() % 9] : (uint32_t)r.next();
      Mat4 m = Pose(r, {actor.r[3].x + r.f(1.5f), actor.r[3].y + r.f(1.5f), actor.r[3].z + r.f(1.5f)}, 1.0f), mp = m;
      const uint8_t ro = ((ProvideFn)RVA(0x101f650))(&e, hash, &m);
      const bool rp = IkTargetsProvide(t, hash, &mp, w);
      if ((ro != rp || !Same(&m, &mp, sizeof m) || !Same(&e, &t, sizeof t)) && bad[3]++ < 5)
        std::printf("provide %llu hash %08x differs (%d/%d)\n", (unsigned long long)i, hash, ro, rp);
    }
  }
  for (int k = 0; k < 9; ++k) g_cover[2] += t.contacts[k].flags & 1, g_cover[4] += (t.contacts[k].flags & 3) == 3;
  g_cover[5] += w.setActor.size();
  g_cover[6] += g_s.platform;
}

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  const uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 200000;
  load_images();
  thread_setup();
  *(Mat4*)RVA(0xa019980) = Mat4{{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};  // 0x294fa0's identity
  patch_entry(0x29bd860, (void*)&o_find);
  patch_entry(0x29bea20, (void*)&o_find);
  patch_entry(0x28d2480, (void*)&o_handleGet);
  patch_entry(0x28b6720, (void*)&o_lookup);
  patch_entry(0x2b16f60, (void*)&o_hasLocator);
  patch_entry(0x2b16f20, (void*)&o_hasJoint);
  patch_entry(0x2b15fe0, (void*)&o_locator);
  patch_entry(0x2b15dc0, (void*)&o_joint);
  patch_entry(0x28da620, (void*)&o_clipLocator);
  patch_entry(0x28da300, (void*)&o_clipJoint);
  patch_entry(0x2af4760, (void*)&stub_zero);
  for (uint64_t f : {0x2bcdf60, 0x2bce000, 0x2be4170, 0x2bd6cd0, 0x2bd6bc0, 0x2bd6b90, 0x325d2e0, 0x2d695d0})
    patch_entry(f, (void*)&stub_zero);
  patch_entry(0x2c006d0, (void*)&o_ray);
  patch_entry(0x2beea10, (void*)&o_getResult);
  patch_entry(0x2cf5d60, (void*)&o_entityOf);
  patch_entry(0x2afd370, (void*)&o_meshPoint);
  patch_entry(0x14541f0, (void*)&o_restricted);
  patch_entry(0x2cf66b0, (void*)&o_setActor);
  patch_entry(0x28a8970, (void*)&o_entityHandle);
  patch_entry(0x3533c10, (void*)&o_platformPoint);
  patch_entry(0x29ba760, (void*)&o_driverPos);
  patch_entry(0x3533ae0, (void*)&o_platformDir);
  g_moverVtable[0x80 / 8] = (void*)&o_vel;
  g_moverVtable[0x88 / 8] = (void*)&o_up;
  void* vt = g_moverVtable;
  std::memcpy(g_mover, &vt, 8);

  uint64_t bad[4] = {};
  Rng r(1);
  for (uint64_t i = 0; i < N; ++i) Case(r, i, bad);
  std::printf("coverage: probing frames %llu, ray hits %llu, hand-ray hits %llu, clip samples %llu, valid contacts "
              "%llu, mesh contacts %llu, body fits %llu, platform cases %llu\n",
              (unsigned long long)g_cover[0], (unsigned long long)g_cover[1], (unsigned long long)g_cover[3],
              (unsigned long long)g_cover[7], (unsigned long long)g_cover[2], (unsigned long long)g_cover[4],
              (unsigned long long)g_cover[5], (unsigned long long)g_cover[6]);
  std::printf("wallcrawl_ik_oracle: %llu cases; mismatches construct/activate %llu, frames %llu, offset %llu, "
              "provide %llu\n",
              (unsigned long long)N, (unsigned long long)bad[0], (unsigned long long)bad[1],
              (unsigned long long)bad[2], (unsigned long long)bad[3]);
  return bad[0] || bad[1] || bad[2] || bad[3] ? 1 : 0;
}
