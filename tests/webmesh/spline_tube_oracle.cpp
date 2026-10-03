// Oracle test of port/webmesh/spline_tube.cpp: runs the original spline tube builder 0x2b1c760 and its job 0x2b17040
// (-> 0x2b1f420) from Spider-Man2.exe (mapped at 0x140000000) on random ropes, with the engine services it calls
// stubbed (record and GPU buffer allocation, the job queue at 0x14c0bd6b0, scene registration), and compares the
// GPU buffer (vertices, halves, second uv, indices), the bounds and the ring count with BuildSplineTube's. On each
// built tube it then runs the knot generator 0x2b4a4c0 on the tube's spline mesh with a random knot block (frustum
// test passing, instance setup 0x2b19ac0 recording the model and transform) and compares with BuildRopeKnots.
// Needs the game files.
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
#include "msm2/webmesh_tube.h"
#include "msm2_hero.h"

using namespace msm2;

#define MSABI __attribute__((ms_abi))

namespace {

const char* EXE = "/Games/MSM2/Spider-Man2.exe";
const char* UCRT = "/Games/prefixes/msm2/pfx/drive_c/windows/system32/ucrtbase.dll";

pe::Image g_exe, g_ucrt;
uint64_t RVA(uint64_t rva) { return g_exe.base + rva; }

MSABI uint64_t stub_zero() { return 0; }
MSABI void stub_void() {}
MSABI void stub_abort() {
  std::fprintf(stderr, "job queue full\n");
  std::abort();
}
thread_local uint8_t t_thread_data[4096];
MSABI void* stub_tlsget(uint32_t) { return t_thread_data; }
MSABI void* w_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }
MSABI void* w_memmove(void* d, const void* s, size_t n) { return std::memmove(d, s, n); }

std::vector<void*> g_allocs;
uint8_t* g_splineMesh;
MSABI void* stub_alloc(uint64_t size, const void* name, int) {
  void* p = std::aligned_alloc(64, (size + 63) & ~63ull);
  std::memset(p, 0xcd, size);
  g_allocs.push_back(p);
  if (name == (const void*)RVA(0x5d45e80)) g_splineMesh = (uint8_t*)p;  // 'ModelInst::SetRenderSplineControlPoints'
  return p;
}
MSABI void* stub_scratch(void*, uint64_t size) { return stub_alloc(size, nullptr, 0); }
MSABI uint64_t stub_one() { return 1; }
struct ExeKnot {
  const void* model;
  uint8_t transform[64];
  uint16_t dither;
};
std::vector<ExeKnot> g_knots;
MSABI uint64_t stub_knot(void*, const void* model, const uint8_t* transform, uint64_t, uint8_t) {
  ExeKnot k{model, {},0};
  std::memcpy(k.transform, transform, 64);
  std::memcpy(&k.dither,transform+0x9a,2);
  g_knots.push_back(k);
  return 1;
}
// 0x2c54a60's buffer handle: +0x08 base, +0x14 offset.
struct alignas(16) GpuBuf {
  uint8_t pad[8];
  uint8_t* base;
  uint32_t pad2, offset;
};
GpuBuf g_gpu;
uint64_t g_gpuSize;
MSABI GpuBuf* stub_gpualloc(void*, uint64_t, uint64_t, uint64_t size) {
  g_gpu.base = (uint8_t*)stub_alloc(size, nullptr, 0);
  g_gpu.offset = 0;
  g_gpuSize = size;
  return &g_gpu;
}

uint8_t* g_page;
int g_used;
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
  if (n == 0) {
    std::fprintf(stderr, "no call to %lx in %lx-%lx\n", callee, start, end);
    std::abort();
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
  const uint64_t b0 = 0x2b1c760, b1 = 0x2b1d0f3, j0 = 0x2b17040, j1 = 0x2b1742a;
  patch_calls(b0, b1, 0x2af3e30, (void*)&stub_alloc);
  patch_calls(b0, b1, 0x2c54a60, (void*)&stub_gpualloc);
  patch_calls(b0, b1, 0x2c56180, (void*)&stub_zero);
  patch_calls(b0, b1, 0x2c56570, (void*)&stub_abort);
  patch_calls(b0, b1, 0x2ce4a80, (void*)&stub_zero);
  patch_calls(b0, b1, 0x2cf2110, (void*)&stub_void);
  patch_calls(b0, b1, 0x2cf5bd0, (void*)&stub_void);
  patch_calls(b0, b1, 0x2b12380, (void*)&stub_zero);
  patch_calls(b0, b1, 0x2b20bd0, (void*)&stub_abort);
  patch_calls(b0, b1, 0x2c410e0, (void*)&stub_void);
  patch_calls(b0, b1, 0x2b15310, (void*)&stub_void);
  patch_calls(b0, b1, 0x2a6e490, (void*)&stub_abort);
  patch_calls(j0, j1, 0x2a6d800, (void*)&stub_void);
  const uint64_t k0 = 0x2b4a4c0, k1 = 0x2b4b04c;
  patch_calls(k0, k1, 0x3132eb0, (void*)&stub_void);
  patch_calls(k0, k1, 0x3132ed0, (void*)&stub_void);
  patch_calls(k0, k1, 0x3132ba0, (void*)&stub_scratch);
  patch_calls(k0, k1, 0x2b122f0, (void*)&stub_void);
  patch_calls(k0, k1, 0x3116f10, (void*)&stub_zero);
  patch_calls(k0, k1, 0x3133cd0, (void*)&stub_void);
  patch_calls(k0, k1, 0x2b19ac0, (void*)&stub_knot);
  patch_calls(k0, k1, 0x2cf6400, (void*)&stub_void);
  patch_calls(k0, k1, 0x2c66940, (void*)&stub_abort);
  patch_calls(k0, k1, 0x2cef190, (void*)&stub_zero);
  patch_calls(k0, k1, 0x2b18450, (void*)&stub_void);
  patch_calls(k0, k1, 0x2b178e0, (void*)&stub_void);
  patch_calls(k0, k1, 0x2c71da0, (void*)&stub_void);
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
};

// 0x2b1c760's descriptor as the exe reads it.
struct alignas(16) ExeDesc {
  const Vec3* points;
  uint32_t count;
  float radius;
  float scale[4];
  float tile, tile2;
  uint32_t sides;
  uint8_t mode, registerScene;
  uint16_t pad;
};
static_assert(sizeof(ExeDesc) == 0x30);

struct ExeOut {
  bool built;
  Vec3 center;
  float scale;
  uint32_t cacheKey;
  uint32_t nv, ni;
  std::array<uint32_t,32> meshRecord;
  std::array<uint32_t,16> subset;
  uint32_t previousOffset;
  std::vector<uint8_t> buf;
};

ExeOut RunExe(const SplineTubeDesc& d, uint8_t* previous = nullptr, const Vec3& previousCenter = {}) {
  alignas(16) static uint8_t inst[0x200], instSub[0x100], runner[0x100];
  alignas(16) static uint8_t pool[0xc0];
  alignas(16) static uint8_t jobs[0x58 * 4];
  struct alignas(16) Queue {
    uint8_t* array;
    uint32_t pad0, pad1, pad2;
    int32_t counter, cap;
  } static queue;
  std::memset(inst, 0, sizeof inst);
  std::memset(instSub, 0, sizeof instSub);
  std::memset(runner, 0, sizeof runner);
  std::memset(jobs, 0, sizeof jobs);
  *(uint16_t*)(inst + 0x94) = 0xffff;
  if(previous) {
    std::memset(pool,0,sizeof pool);
    *(uint8_t**)(pool+0x48)=previous;
    *(uint8_t**)RVA(0xc0bd450)=pool;
    *(uint16_t*)(inst+0x94)=0;
    Mat4 prior{{{1,0,0,0},{0,1,0,0},{0,0,1,0},
                {previousCenter.x,previousCenter.y,previousCenter.z,1}}};
    std::memcpy(inst,&prior,64);
  }
  *(uint8_t**)(inst + 0x80) = instSub;
  *(int32_t*)(inst + 0x10c) = *(int32_t*)RVA(0xc10e708);
  queue = {jobs, 0, 0, 0, 0, 4};
  *(Queue**)RVA(0xc0bd6b0) = &queue;
  ExeDesc e{d.points, d.count, d.radius, {d.scale[0], d.scale[1], d.scale[2], d.scale[3]}, d.tile, d.tile2,
            d.sides, d.mode, 0, 0};
  g_gpu.base = nullptr;
  using Build = MSABI uint64_t (*)(void*, void*);
  using Job = MSABI uint64_t (*)(void*);
  ExeOut o{};
  ((Build)RVA(0x2b1c760))(inst, &e);
  if (!g_gpu.base) return o;
  if (queue.counter != 1) {
    std::fprintf(stderr, "expected one queued job, got %d\n", queue.counter);
    std::abort();
  }
  alignas(16) static uint8_t subset[0x40];
  *(uint8_t**)*(uint8_t**)(jobs + 8) = subset;
  *(uint8_t**)(runner + 0x48) = jobs;
  *(int32_t*)(runner + 0xa0) = 1;
  ((Job)RVA(0x2b17040))(runner);
  const uint8_t* rec = *(uint8_t**)(jobs + 8);
  o.built = true;
  std::memcpy(&o.center, rec + 0x28, 12);
  std::memcpy(&o.scale, rec + 0x34, 4);
  std::memcpy(&o.cacheKey, rec + 0x38, 4);
  o.nv = *(uint32_t*)(rec + 0xb4);
  o.ni = *(uint32_t*)(rec + 0xb0);
  std::memcpy(o.meshRecord.data(),*(const void* const*)(rec+8),sizeof o.meshRecord);
  std::memcpy(o.subset.data(),subset,sizeof o.subset);
  std::memcpy(&o.previousOffset,rec+0x84,4);
  o.buf.assign(g_gpu.base, g_gpu.base + g_gpuSize);
  return o;
}

// The knot block as 0x2b4a4c0 reads it from the spline mesh +0x98 (rope +0x878).
struct ExeKnotBlock {
  uint32_t flags;
  float data[9];
  uint32_t models, pad;
  const void* const* modelPtrs;
  const float* weights;
  const float* scales;
};
static_assert(sizeof(ExeKnotBlock) == 0x48);

// Runs 0x2b4a4c0 on the spline mesh the last RunExe built, with the tube model instance at slot `slot` of a
// 16-byte grid. Returns the seed the original takes from that address.
uint32_t RunExeKnots(const RopeKnots& k, uint32_t slot, const Vec3& eye, const void* const* models,const RopeKnotView& cull) {
  alignas(16) static uint8_t instArea[0x10200], pool[0xc0], view[0x340], bump[0x1000000];
  static void* outArr[1 << 20];
  const uintptr_t inst = (uintptr_t)instArea + 16 * (slot % 0x1000);
  std::memset((void*)inst, 0, 0x200);
  *(uint16_t*)(inst + 0x94) = 0;
  ExeKnotBlock b{k.flags,
                 {k.minInterval, k.maxInterval, k.minScaleXY, k.maxScaleXY, k.minScaleZ, k.maxScaleZ, k.fadeDistance,
                  k.startOffset, k.endOffset},
                 k.models, 0, models, k.weights, k.scales};
  *(ExeKnotBlock**)(g_splineMesh + 0x98) = &b;
  std::memset(pool, 0, sizeof pool);
  *(uint8_t**)(pool + 0x48) = g_splineMesh;
  *(uint8_t**)RVA(0xc0bd450) = pool;
  std::memcpy(view + 0x30, &eye, 12);
  std::memcpy(view+0x2e0,cull.planes.data(),96);
  uint8_t* bumpCursor[2] = {bump, bump + sizeof bump};
  g_knots.clear();
  using Gen = MSABI uint64_t (*)(void*, void*, uint64_t, void*, void*, void*, void*, void*);
  ((Gen)RVA(0x2b4a4c0))(outArr, nullptr, inst, view, nullptr, nullptr, bumpCursor, nullptr);
  return uint32_t(inst % 0xffff);
}

RopeKnots RandomKnots(Rng& r, std::vector<float>& weights, std::vector<float>& scales) {
  RopeKnots k{};
  k.flags = uint32_t(r.next() % 8);
  k.minInterval = r.chance(70) ? r.uni(0.05f, 1.0f) : r.uni(0.0f, 4.0f);
  k.maxInterval = r.chance(85) ? k.minInterval + r.uni(0.0f, 2.0f) : r.uni(0.0f, 4.0f);
  k.minScaleXY = r.uni(0.2f, 2.0f), k.maxScaleXY = r.uni(0.2f, 2.0f);
  k.minScaleZ = r.uni(0.2f, 3.0f), k.maxScaleZ = r.uni(0.2f, 3.0f);
  k.fadeDistance = r.chance(30) ? 1e5f : r.uni(0.5f, 60.0f);
  k.startOffset = r.chance(20) ? 0.0f : r.uni(0.0f, 3.0f);
  k.endOffset = r.chance(20) ? 0.0f : r.uni(0.0f, 3.0f);
  k.models = r.chance(5) ? 0 : 1 + uint32_t(r.next() % 8);
  weights.clear();
  scales.clear();
  float acc = 0.0f;
  for (uint32_t i = 0; i < k.models; ++i) {
    weights.push_back(acc += r.uni(0.05f, 3.0f));
    scales.push_back(r.uni(0.5f, 1.5f));
    scales.push_back(r.uni(0.5f, 1.5f));
  }
  k.weights = r.chance(60) ? weights.data() : nullptr;
  k.scales = r.chance(60) ? scales.data() : nullptr;
  return k;
}

std::vector<Vec3> RandomRope(Rng& r) {
  const int n = r.chance(10) ? 2 + int(r.next() % 3) : 3 + int(r.next() % 78);
  const Vec3 a{r.uni(-3000, 3000), r.uni(0, 300), r.uni(-3000, 3000)};
  const float len = r.chance(15) ? r.uni(0.05f, 2.0f) : r.chance(70) ? r.uni(2.0f, 60.0f) : r.uni(60.0f, 400.0f);
  const float yaw = r.uni(-3.2f, 3.2f), pitch = r.uni(-1.5f, 1.5f);
  const Vec3 dir{std::cos(pitch) * std::sin(yaw), std::sin(pitch), std::cos(pitch) * std::cos(yaw)};
  const float sag = r.chance(50) ? r.uni(0, 0.15f) * len : 0.0f, amp = r.chance(40) ? r.uni(0, 0.3f) : 0.0f;
  const float wl = r.uni(0.5f, 4.0f);
  std::vector<Vec3> p(n);
  for (int i = 0; i < n; ++i) {
    const float t = float(i) / float(n - 1), s = t * len;
    const float w = amp * std::sin(s / wl * 6.2831855f);
    p[i] = {a.x + dir.x * s + w * dir.z, a.y + dir.y * s - sag * 4.0f * t * (1.0f - t), a.z + dir.z * s - w * dir.x};
    if (r.chance(3) && i > 0) p[i] = p[i - 1];
  }
  return p;
}

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 20000;
  load_images();
  thread_setup();
  Rng r(0x7ebe11);
  long bad = 0, built = 0, knots = 0;
  uint64_t historyBuilt=0,historyWords=0,historyBytes=0;
  alignas(16) static uint8_t modelObjs[8][0x100];
  const void* models[8];
  for (int i = 0; i < 8; ++i) models[i] = modelObjs[i];
  for (long c = 0; c < cases; ++c) {
    for (void* q : g_allocs) std::free(q);
    g_allocs.clear();
    g_splineMesh = nullptr;
    const std::vector<Vec3> pts = RandomRope(r);
    SplineTubeDesc d{};
    d.points = pts.data();
    d.count = uint32_t(pts.size());
    d.radius = r.chance(70) ? 0.0075f : r.uni(0.001f, 0.2f);
    for (float& s : d.scale) s = r.chance(80) ? 1.0f : r.uni(0.0f, 3.0f);
    d.tile = r.chance(15) ? 0.0f : r.chance(50) ? r.uni(0.05f, 2.0f) : r.uni(2.0f, 12.0f);
    d.tile2 = r.chance(75) ? -1.0f : r.chance(50) ? r.uni(0.05f, 2.0f) : r.uni(2.0f, 12.0f);
    d.sides = r.chance(70) ? 6 : 3 + uint32_t(r.next() % 14);
    d.mode = r.chance(70) ? 3 : 2;
    const ExeOut e = RunExe(d);
    const SplineTube p = BuildSplineTube(d);
    const bool pb = p.rings != 0;
    if (pb != e.built) {
      if (bad++ < 10) std::printf("case %ld: exe built %d, port %d\n", c, e.built, pb);
      continue;
    }
    if (!pb) continue;
    ++built;
    if((p.cacheKey!=e.cacheKey||SplineTubeCacheKey(d)!=e.cacheKey)&&bad++<10)
      std::printf("case %ld cache key port%08x exe%08x\n",c,p.cacheKey,e.cacheKey);
    const uint32_t nv = uint32_t(p.verts.size() / 16), ni = uint32_t(p.idx.size());
    std::string what;
    if (nv != e.nv || ni != e.ni) what = "counts";
    else if (std::memcmp(&p.center, &e.center, 12) || std::memcmp(&p.scale, &e.scale, 4)) {
      char s[200];
      std::snprintf(s, sizeof s, "bounds port %.9g %.9g %.9g %.9g exe %.9g %.9g %.9g %.9g", p.center.x, p.center.y,
                    p.center.z, p.scale, e.center.x, e.center.y, e.center.z, e.scale);
      what = s;
    }
    else {
      const uint8_t* b = e.buf.data();
      if (std::memcmp(p.verts.data(), b, nv * 16)) {
        for (uint32_t i = 0; i < nv; ++i)
          if (std::memcmp(p.verts.data() + i * 16, b + i * 16, 16)) {
            char s[200];
            std::snprintf(s, sizeof s, "vertex %u/%u ring %u:", i, nv, i / (p.sides + 1));
            what = s;
            for (int k = 0; k < 8; ++k) {
              uint16_t x, y;
              std::memcpy(&x, p.verts.data() + i * 16 + k * 2, 2);
              std::memcpy(&y, b + i * 16 + k * 2, 2);
              std::snprintf(s, sizeof s, " %04x/%04x", x, y);
              what += s;
            }
            break;
          }
      } else if (std::memcmp(p.color.data(), b + nv * 16, nv * 8)) what = "halves";
      else if (std::memcmp(p.uv1.data(), b + nv * 24, nv * 4)) what = "uv1";
      else if (std::memcmp(p.idx.data(), b + nv * 28, ni * 2)) what = "indices";
    }
    if (!what.empty() && bad++ < 10)
      std::printf("case %ld (n %u mode %d sides %u tile %g tile2 %g): %s\n", c, d.count, d.mode, d.sides, d.tile,
                  d.tile2, what.c_str());

    // Compare all sixteen GPU subset words emitted by the original whole job,
    // using its placed mesh input and our independently generated UV exponent.
    const auto subset=tse::msm2TubeSubset(e.meshRecord,{p.center.x,p.center.y,p.center.z},
                                           p.scale,p.uvBits,e.previousOffset);
    for(size_t i=0;i<subset.size();++i)
      if(subset[i]!=e.subset[i]&&bad++<10)
        std::printf("case %ld subset[%zu] port %08x exe %08x\n",c,i,subset[i],e.subset[i]);
    const tse::Msm2Mesh packed(p);
    const size_t defined=size_t(nv)*28+size_t(ni)*2;
    if((packed.raw.size()*4!=e.buf.size()||std::memcmp(packed.raw.data(),e.buf.data(),defined))&&bad++<10)
      std::printf("case %ld packed procedural buffer differs\n",c);
    for(size_t i=0;i<packed.subsets.size();++i) {
      // Original registry subset id is unallocated3ffff at this job boundary;
      // our actually owned buffer has subset0. Defined UV bits stay unchanged.
      const auto expected=i==12?e.subset[i]&0xfff:e.subset[i];
      if(packed.subsets[i]!=expected&&bad++<10)
        std::printf("case %ld placed subset[%zu] port%08x exe%08x\n",c,i,packed.subsets[i],expected);
    }

    std::vector<float> weights, scales;
    const RopeKnots k = RandomKnots(r, weights, scales);
    const Vec3& at = pts[r.next() % pts.size()];
    const Vec3 eye{at.x + r.uni(-40, 40), at.y + r.uni(-40, 40), at.z + r.uni(-40, 40)};
    std::array<std::array<float,4>,8> spheres;
    for(size_t i=0;i<spheres.size();++i) {
      spheres[i]={r.uni(-.2f,.2f),r.uni(-.2f,.2f),r.uni(-.2f,.2f),r.uni(.01f,.4f)};
      std::memcpy(modelObjs[i]+0xe0,spheres[i].data(),16);
    }
    RopeKnotView cull{spheres,{}};
    const float range=c%4? r.uni(.01f,30.f):1e5f;
    for(size_t i=0;i<6;++i) {
      auto& plane=cull.planes[i];const size_t axis=i/2;plane[axis]=i%2?-1.f:1.f;
      const float centre=axis==0?at.x:axis==1?at.y:at.z;
      plane[3]=range-plane[axis]*centre;
    }
    const uint32_t seed = RunExeKnots(k, uint32_t(c), eye, models,cull);
    const std::vector<RopeKnot> pk = BuildRopeKnots(pts.data(), d.count, d.mode == 2, k, seed, eye,&cull);
    knots += long(g_knots.size());
    what.clear();
    if (pk.size() != g_knots.size()) what = "knot count " + std::to_string(pk.size()) + " exe " + std::to_string(g_knots.size());
    for (size_t i = 0; what.empty() && i < pk.size(); ++i) {
      if (models[pk[i].model] != g_knots[i].model) what = "knot " + std::to_string(i) + " model";
      else if(pk[i].dither!=g_knots[i].dither)what="knot "+std::to_string(i)+" dither "+std::to_string(pk[i].dither)+"/"+std::to_string(g_knots[i].dither);
      else if (std::memcmp(&pk[i].transform, g_knots[i].transform, 64)) {
        float e[16];
        std::memcpy(e, g_knots[i].transform, 64);
        const float* p = &pk[i].transform.r[0].x;
        char s[160];
        int j = 0;
        while (!std::memcmp(p + j, e + j, 4)) ++j;
        std::snprintf(s, sizeof s, "knot %zu/%zu transform [%d] port %.9g exe %.9g", i, pk.size(), j, p[j], e[j]);
        what = s;
      }
    }
    if (!what.empty() && bad++ < 10)
      std::printf("case %ld knots (flags %u models %u weights %d scales %d): %s\n", c, k.flags, k.models,
                  k.weights != nullptr, k.scales != nullptr, what.c_str());

    // Keep the original first mesh alive and rebuild through its real retained
    // instance slot. Different counts/modes/radii/lengths require resampling;
    // copying previous packed vertices would fail both count and scale checks.
    uint8_t* previousMesh=g_splineMesh;
    auto nextPoints=RandomRope(r);
    if(c%3==0) {
      nextPoints=pts;
      const float factor=r.uni(.25f,2.f);
      for(auto& point:nextPoints)point={pts[0].x+(point.x-pts[0].x)*factor+.125f,
                                      pts[0].y+(point.y-pts[0].y)*factor-.25f,
                                      pts[0].z+(point.z-pts[0].z)*factor+.375f};
    }
    SplineTubeDesc next=d;next.points=nextPoints.data();next.count=uint32_t(nextPoints.size());
    next.radius=r.uni(.001f,.2f);next.mode=r.chance(50)?2:3;
    next.sides=3+uint32_t(r.next()%14);
    next.tile2=r.chance(50)?-1.f:r.uni(.05f,12.f);
    // A repeated CRC with ready bit2 is the native cache-hit/no-job branch;
    // these changed controlled descriptors must take the rebuild branch.
    const ExeOut historyExe=RunExe(next,previousMesh,e.center);
    const SplineTubeHistory history{pts.data(),d.count,e.center,p.scale};
    const SplineTube historyPort=BuildSplineTube(next,&history);
    if((historyPort.rings!=0)!=historyExe.built) {
      if(bad++<10)std::printf("case %ld history build differs\n",c);
      continue;
    }
    if(!historyExe.built)continue;
    ++historyBuilt;
    if(historyPort.cacheKey!=historyExe.cacheKey&&bad++<10)
      std::printf("case %ld history key port%08x exe%08x\n",c,historyPort.cacheKey,historyExe.cacheKey);
    const tse::Msm2Mesh historyPacked(historyPort);
    const size_t historyDefined=historyPort.verts.size()*2+historyPort.color.size()*2+
                                historyPort.uv1.size()*2+historyPort.idx.size()*2;
    historyBytes+=historyDefined;historyWords+=16;
    if(historyExe.previousOffset!=historyPort.verts.size()||
       std::memcmp(&historyPort.center,&historyExe.center,12)||
       std::memcmp(&historyPort.scale,&historyExe.scale,4)||
       historyPacked.raw.size()*4!=historyExe.buf.size()||
       std::memcmp(historyPacked.raw.data(),historyExe.buf.data(),historyDefined)) {
      if(bad++<10) {
        const auto* port=reinterpret_cast<const uint8_t*>(historyPacked.raw.data());
        size_t first=0;while(first<std::min(historyDefined,historyExe.buf.size())&&port[first]==historyExe.buf[first])++first;
        std::printf("case %ld history buffer/placement differs byte%zu/V%zu portscale%.9g native%.9g\n",
                    c,first,historyPort.verts.size(),historyPort.scale,historyExe.scale);
      }
    }
    for(size_t i=0;i<historyPacked.subsets.size();++i) {
      const auto expected=i==12?historyExe.subset[i]&0xfff:historyExe.subset[i];
      if(historyPacked.subsets[i]!=expected&&bad++<10)
        std::printf("case %ld history subset[%zu] port%08x exe%08x\n",c,i,historyPacked.subsets[i],expected);
    }
    const size_t previousByte=historyPacked.subsets[4]*16ull;
    if(previousByte+historyPort.previousVerts.size()>historyPacked.previousVertices.size()*4||
       std::memcmp(reinterpret_cast<const uint8_t*>(historyPacked.previousVertices.data())+previousByte,
                   historyExe.buf.data()+historyExe.previousOffset,historyPort.previousVerts.size())) {
      if(bad++<10)std::printf("case %ld previous shader buffer addressing differs\n",c);
    }
  }
  std::printf("retained spline: %llu builds, %llu subset words, %llu defined GPU bytes checked\n",
              (unsigned long long)historyBuilt,(unsigned long long)historyWords,(unsigned long long)historyBytes);
  std::printf("spline_tube_oracle: %ld cases, %ld built, %ld subset words, %ld knots, %ld mismatches -> %s\n", cases, built, built*16, knots, bad,
              bad ? "FAIL" : "PASS");
  return bad ? 1 : 0;
}
