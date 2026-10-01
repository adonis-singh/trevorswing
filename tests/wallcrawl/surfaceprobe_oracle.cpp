// Oracle test of port/wallcrawl/surfaceprobe.cpp: runs the original WallCrawlSurfaceProbe batch update 0xf5bdf0
// (record pick 0xf5c940, bend 0xf5c060, line intersection 0x30d52c0, SpringStep) from Spider-Man2.exe (mapped at
// 0x140000000) on one component with the math leaves real and the engine calls patched: the hunter lookup
// (Actor_FindComponent / 0x29bea20), its record getter 0xf58b20, the graph handle 0x29bd7b0 and SetVar 0x28cebc0.
// Each case chains up to 24 frames of the hero crossing a convex or concave edge (sometimes random records) and
// compares after every frame the component +0x54..+0xdc and the graph variable writes. Needs the game files.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/wallcrawl_surfaceprobe.h"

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

uint8_t* g_page;
int g_used;
// Redirects every call in [start, end) whose rel32 target is `callee` to `target`; returns how many.
int patch_calls(uint64_t start, uint64_t end, uint64_t callee, void* target) {
  if (!g_page) {
    g_page = (uint8_t*)mmap((void*)(g_exe.base - 0x10000), 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC,
                            MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (g_page != (uint8_t*)(g_exe.base - 0x10000)) {
      std::perror("trampoline mmap");
      std::abort();
    }
  }
  uint8_t* t = g_page + g_used;
  g_used += 16;
  t[0] = 0x48, t[1] = 0xb8;
  std::memcpy(t + 2, &target, 8);
  t[10] = 0xff, t[11] = 0xe0;
  int n = 0;
  for (uint64_t a = start; a < end; ++a) {
    uint8_t* s = (uint8_t*)RVA(a);
    if (s[0] != 0xe8) continue;
    int32_t rel;
    std::memcpy(&rel, s + 1, 4);
    if ((uint64_t)(s + 5) + rel != RVA(callee)) continue;
    rel = int32_t((uint64_t)t - (uint64_t)(s + 5));
    std::memcpy(s + 1, &rel, 4);
    ++n;
  }
  return n;
}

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

alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x200];
void* g_tlsvec[4];
void thread_setup() {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  *(int32_t*)(g_tls + 0x160) = 0x7fffffff;
  for (auto& v : g_tlsvec) v = g_tls;
  void* tv = g_tlsvec;
  std::memcpy(g_teb + 0x58, &tv, 8);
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
  bool chance(int pct) { return int(next() % 100) < pct; }
  Vec3 unit() {
    for (;;) {
      Vec3 v{uni(-1, 1), uni(-1, 1), uni(-1, 1)};
      float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
      if (l > 1e-2f && l <= 1.0f) return {v.x / l, v.y / l, v.z / l};
    }
  }
  Vec3 v(float s) { return {uni(-s, s), uni(-s, s), uni(-s, s)}; }
};

Vec3 add(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 mul(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
Vec3 cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
Vec3 unitv(Vec3 a) {
  float l = std::sqrt(a.x * a.x + a.y * a.y + a.z * a.z);
  return mul(a, 1.0f / l);
}

// An edge ahead of the hero along dir on a surface with normal up: the next surface turned by theta over it.
struct Edge {
  Vec3 up, dir, point, fwd, normal;
  bool concave;
};
Edge edge(Rng& r) {
  Edge e;
  e.up = r.unit();
  e.dir = unitv(cross(e.up, r.unit()));
  e.point = r.v(50.0f);
  e.concave = r.chance(50);
  const float th = r.uni(0.15f, 1.65f), c = std::cos(th), s = std::sin(th);
  e.fwd = e.concave ? add(mul(e.dir, c), mul(e.up, s)) : add(mul(e.dir, c), mul(e.up, -s));
  e.normal = e.concave ? add(mul(e.up, c), mul(e.dir, -s)) : add(mul(e.up, c), mul(e.dir, s));
  return e;
}
void record(Rng& r, const Edge& e, bool garbage, wallcorner::Record* rec) {
  std::memset(rec, 0, sizeof *rec);
  for (size_t k = 0; k < sizeof *rec; k += 4) *(uint32_t*)((uint8_t*)rec + k) = uint32_t(r.next());
  if (garbage) {
    rec->dir = r.v(2);
    rec->point = r.v(60);
    rec->fwd = r.v(2);
    rec->normal = r.v(2);
  } else {
    rec->dir = e.dir;
    rec->point = e.point;
    rec->fwd = e.fwd;
    rec->normal = e.normal;
  }
  rec->dist = r.uni(0.0f, 1.5f);
  rec->valid = uint8_t(r.chance(85));
  rec->sameSide = uint8_t(garbage ? r.chance(50) : e.concave == r.chance(90));
}

wallcorner::Record g_rec[2];
alignas(16) uint8_t g_hunter[0x2358];
alignas(16) uint8_t g_actor[0x100];
alignas(16) uint8_t g_graph[0x100];
Mat4 g_xform;
bool g_hasXform;
std::vector<uint32_t> g_exeBend;

MSABI void* s_hunter(void*, void*) { return g_hunter; }
MSABI const wallcorner::Record* s_record(void* h, int i) {
  if (h != g_hunter || (i != 0 && i != 4)) std::abort();
  return &g_rec[i == 0 ? 0 : 1];
}
MSABI void* s_graph(void*) { return g_graph; }
MSABI void s_setvar(void* g, uint32_t hash, float v) {
  if (g != g_graph || hash != 0xa1eeb2b6) std::abort();
  g_exeBend.push_back(__builtin_bit_cast(uint32_t, v));
}

struct World final : SurfaceProbeWorld {
  std::vector<uint32_t> bend;
  const wallcorner::Record& Record(int i) override {
    if (i != 0 && i != 4) std::abort();
    return g_rec[i == 0 ? 0 : 1];
  }
  Vec3 HunterUp() override {
    Vec3 u;
    std::memcpy(&u, g_hunter + 0x2344, 12);
    return u;
  }
  const Mat4* ActorTransform() override { return g_hasXform ? &g_xform : nullptr; }
  void SetBend(float v) override { bend.push_back(__builtin_bit_cast(uint32_t, v)); }
};

void install() {
  struct P {
    uint64_t start, end, callee;
    void* stub;
    int sites;
  } ps[] = {{0xf5c940, 0xf5cd30, 0x29bd860, (void*)&s_hunter, 1}, {0xf5c940, 0xf5cd30, 0x29bea20, (void*)&s_hunter, 1},
            {0xf5c940, 0xf5cd30, 0xf58b20, (void*)&s_record, 3},  {0xf5bdf0, 0xf5bfe0, 0x29bd7b0, (void*)&s_graph, 1},
            {0xf5bdf0, 0xf5bfe0, 0x28cebc0, (void*)&s_setvar, 1}};
  for (const P& p : ps) {
    int n = patch_calls(p.start, p.end, p.callee, p.stub);
    if (n != p.sites) {
      std::fprintf(stderr, "callee %llx: %d sites, expected %d\n", (unsigned long long)p.callee, n, p.sites);
      std::abort();
    }
  }
  // The static 0xf5c060 reads without an actor transform, as initialised on first use.
  const float far = -1048576.0f;
  for (int k = 0; k < 3; ++k) std::memcpy((void*)RVA(0xac3cc60 + 4 * k), &far, 4);
  *(int32_t*)RVA(0xac3cc6c) = -1;
}

Mat4 pose(Rng& r, const Vec3& p) {
  Vec3 z = r.unit(), y = unitv(cross(z, r.unit())), x = cross(y, z);
  Mat4 m;
  m.r[0] = {x.x, x.y, x.z, 0};
  m.r[1] = {y.x, y.y, y.z, 0};
  m.r[2] = {z.x, z.y, z.z, 0};
  m.r[3] = {p.x, p.y, p.z, 1};
  return m;
}

}  // namespace

int main(int argc, char** argv) {
  long n = argc > 1 ? std::atol(argv[1]) : 100000;
  uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  using Batch = MSABI void (*)(SurfaceProbe**, uint32_t, float);
  Batch exe = (Batch)RVA(0xf5bdf0);
  Rng r(seed);
  World w;
  long bad = 0, frames = 0, edgeOn = 0, bending = 0, writes = 0, concave = 0, onBend = 0;
  for (long i = 0; i < n && bad < 10; ++i) {
    const Edge e = edge(r);
    const bool garbage = r.chance(10);
    record(r, e, garbage, &g_rec[0]);
    const Edge e4 = r.chance(50) ? e : edge(r);
    record(r, e4, garbage, &g_rec[1]);
    if (r.chance(10)) g_rec[1].dist = g_rec[0].dist;
    const Vec3 up = r.chance(80) ? e.up : unitv(add(e.up, r.v(0.1f)));
    std::memcpy(g_hunter + 0x2344, &up, 12);

    alignas(16) SurfaceProbe pe;
    for (size_t k = 0; k < sizeof pe; k += 4) *(uint32_t*)((uint8_t*)&pe + k) = uint32_t(r.next());
    void* actor = g_actor;
    std::memcpy(&pe.actor, &actor, 8);
    pe.timeScale = r.chance(70) ? 1.0f : r.uni(0.0f, 2.0f);
    pe.flags = uint8_t(r.chance(90) ? 1 : r.next() % 4);
    pe.a = r.v(50), pe.aNormal = r.unit(), pe.aDir = r.unit(), pe.b = r.v(50), pe.bNormal = r.unit();
    pe.edge = r.chance(70) ? add(e.point, r.v(0.3f)) : r.v(50);
    pe.pos = r.v(50), pe.normal = r.unit(), pe.dir = r.unit(), pe.pivot = r.v(50);
    pe.vel = r.uni(-200, 200), pe.target = r.uni(-1.5f, 1.5f), pe.angle = r.uni(-1.5f, 1.5f);
    pe.concave = uint8_t(r.chance(50)), pe.useFirst = uint8_t(r.chance(50)), pe.edgeOn = uint8_t(r.chance(50));
    pe.on = uint8_t(r.chance(85));
    *(uint16_t*)(g_actor + 0x88) = uint16_t(r.chance(50) ? 0 : 1);
    SurfaceProbe pp = pe;

    const int steps = 1 + int(r.next() % 24);
    const float s0 = r.uni(-1.0f, 0.2f), s1 = r.uni(-0.2f, 1.0f), h = r.uni(-0.05f, 0.3f);
    for (int k = 0; k < steps && bad < 10; ++k) {
      const float s = steps == 1 ? s0 : s0 + (s1 - s0) * float(k) / float(steps - 1);
      const Vec3 P = s < 0 ? add(add(e.point, mul(e.dir, s)), mul(e.up, h)) : add(add(e.point, mul(e.fwd, s)), mul(e.normal, h));
      g_hasXform = !r.chance(3);
      g_xform = pose(r, P);
      const Mat4* xf = g_hasXform ? &g_xform : nullptr;
      std::memcpy(g_actor, &xf, 8);
      const float dt = r.chance(5) ? 0.0f : r.uni(0.005f, 0.05f);

      g_exeBend.clear();
      SurfaceProbe* list = &pe;
      exe(&list, 1, dt);
      w.bend.clear();
      SurfaceProbeFrame(pp, dt, w);
      ++frames;
      edgeOn += pe.edgeOn;
      concave += pe.concave;
      bending += pe.angle != 0.0f;
      onBend += pe.on && pe.edgeOn && pe.target != 0.0f;
      writes += long(g_exeBend.size());
      const bool same = std::memcmp((uint8_t*)&pe + 0x54, (uint8_t*)&pp + 0x54, 0xdc - 0x54) == 0 && g_exeBend == w.bend;
      if (same) continue;
      ++bad;
      std::printf("case %ld frame %d (garbage %d, concave edge %d): bend %zu/%zu", i, k, garbage, e.concave,
                  g_exeBend.size(), w.bend.size());
      for (int o = 0x54; o < 0xdc; o += 4) {
        uint32_t a, b;
        std::memcpy(&a, (uint8_t*)&pe + o, 4);
        std::memcpy(&b, (uint8_t*)&pp + o, 4);
        if (a != b) std::printf("  +%02x exe %08x port %08x", o, a, b);
      }
      std::printf("\n");
    }
  }
  std::printf("%ld cases, %ld frames (%ld with an edge, %ld concave, %ld on the bend with a target, %ld bent, %ld graph "
              "writes), %ld mismatches\n",
              n, frames, edgeOn, concave, onBend, bending, writes, bad);
  std::printf(bad ? "FAIL\n" : "PASS\n");
  return bad ? 1 : 0;
}
