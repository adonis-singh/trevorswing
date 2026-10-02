// Oracle test of port/webmesh/spline_tube.cpp: runs the original spline tube builder 0x2b1c760 and its job 0x2b17040
// (-> 0x2b1f420) from Spider-Man2.exe (mapped at 0x140000000) on random ropes, with the engine services it calls
// stubbed (record and GPU buffer allocation, the job queue at 0x14c0bd6b0, scene registration), and compares the
// GPU buffer (vertices, halves, second uv, indices), the bounds and the ring count with BuildSplineTube's.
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
MSABI void* stub_alloc(uint64_t size, const void*, int) {
  void* p = std::aligned_alloc(64, (size + 63) & ~63ull);
  std::memset(p, 0xcd, size);
  g_allocs.push_back(p);
  return p;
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
  uint32_t nv, ni;
  std::vector<uint8_t> buf;
};

ExeOut RunExe(const SplineTubeDesc& d) {
  alignas(16) static uint8_t inst[0x200], instSub[0x100], runner[0x100];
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
  o.nv = *(uint32_t*)(rec + 0xb4);
  o.ni = *(uint32_t*)(rec + 0xb0);
  o.buf.assign(g_gpu.base, g_gpu.base + g_gpuSize);
  return o;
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
  long bad = 0, built = 0;
  for (long c = 0; c < cases; ++c) {
    for (void* q : g_allocs) std::free(q);
    g_allocs.clear();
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
  }
  std::printf("spline_tube_oracle: %ld cases, %ld built, %ld mismatches -> %s\n", cases, built, bad,
              bad ? "FAIL" : "PASS");
  return bad ? 1 : 0;
}
