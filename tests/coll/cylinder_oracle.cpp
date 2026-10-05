// Oracle test of port/coll/cylinder.cpp against Spider-Man2.exe: hkMath sin 0x4784e90 and cos 0x4784c20 on random
// and structured angles, and hknpCylinderShape's construction 0x4a6def0 -> 0x4a6d320 (the crawl body's cast shape)
// on random axes, radii, vertex counts and convex radii: the 2n vertices (+0x40 array) and the convex radius (+0x20),
// bit for bit. The shape's temporary plane array comes from the thread's stack allocator (TLS +0xe8), faked here as
// a bump buffer. Needs the game files.
// Usage: cylinder_oracle [cases]
#include <asm/prctl.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/cylinder.h"
#include "oracle.h"

using namespace msm2;

#define MSABI __attribute__((ms_abi))

namespace {

struct Rng {
  uint64_t s;
  explicit Rng(uint64_t seed) : s(seed) { s = next(); }
  uint64_t next() {
    uint64_t z = (s += 0x9e3779b97f4a7c15ull);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
  }
  float uni(float a, float b) { return a + (b - a) * (float)((next() >> 40) * 0x1p-24); }
  bool chance(int pct) { return int(next() % 100) < pct; }
};

// gs: a TEB whose TLS vector points at one block; the block's +0x164 marks it initialised and +0xe8 holds the
// stack allocator ([+0xe8]+8 -> {+0x10 capacity, +0x18 next, +0x20 end, +0x28 last block}).
alignas(16) uint8_t g_teb[0x2000];
alignas(16) uint8_t g_tls[0x200];
void* g_tlsvec[4];
alignas(16) uint8_t g_stackMem[1 << 16];
struct Alloc {
  uint64_t _0, _8, capacity, next, end, last;
} g_alloc;
struct AllocHolder {
  uint64_t _0;
  Alloc* alloc;
} g_holder;

void thread_setup() {
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  for (auto& v : g_tlsvec) v = g_tls;
  void* tv = g_tlsvec;
  std::memcpy(g_teb + 0x58, &tv, 8);
  g_tls[0x164] = 1;
  AllocHolder* h = &g_holder;
  std::memcpy(g_tls + 0xe8, &h, 8);
  g_holder.alloc = &g_alloc;
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

void reset_alloc() {
  g_alloc.capacity = sizeof g_stackMem;
  g_alloc.next = (uint64_t)g_stackMem;
  g_alloc.end = (uint64_t)g_stackMem + sizeof g_stackMem;
  g_alloc.last = 0;
}

// The shape buffer object 0x2bf0df0 builds on its stack: {vtable, shape, buffer, size 0x5f0}.
struct ShapeBuffer {
  uint64_t vtable, shape, buffer;
  uint32_t size;
};
// 0x5f0 bytes hold the 16-vertex shape; up to 64 vertices take more.
alignas(16) uint8_t g_buf[0x4000];

float bitsf(uint32_t u) {
  float f;
  std::memcpy(&f, &u, 4);
  return f;
}

// The ctor's tail after the vertices, planes and faces: 0x4a6af40 and 0x4a65660 (whose 0x4b85490 allocates from the
// global heap .data 0xaa7ef90, absent here) do not touch the vertices or the convex radius.
MSABI void s_tail() {}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  thread_setup();
  o.exe.patch_jump(0x4a6af40, (const void*)&s_tail);
  o.exe.patch_jump(0x4a65660, (const void*)&s_tail);
  const int n = argc > 1 ? std::atoi(argv[1]) : 200000;
  ts::Checker k{"cylinder_oracle"};
  Rng r(7);
  auto hkSin = o.fn<MSABI float (*)(const float*)>(0x4784e90);
  auto hkCos = o.fn<MSABI float (*)(const float*)>(0x4784c20);
  auto build = o.fn<MSABI void* (*)(ShapeBuffer*, const float*, const float*, float, int, float)>(0x4a6def0);

  // Angles: the crawl's 16 (i * 2pi / 16), every vertex count's, then random ones and random bit patterns.
  alignas(16) float v[4] = {};
  auto trig = [&](float x, uint64_t i) {
    v[0] = x;
    k.eq_f32(coll::HkSin(x), hkSin(v), "sin", i);
    k.eq_f32(coll::HkCos(x), hkCos(v), "cos", i);
  };
  uint64_t t = 0;
  for (int m = 2; m <= 64; ++m)
    for (int i = 0; i < m; ++i) trig(float(i) * bitsf(0x40c90fdbu) / float(m), t++);
  for (int i = 0; i < n; ++i) trig(r.chance(70) ? r.uni(-20.0f, 20.0f) : bitsf(uint32_t(r.next())), t++);

  for (int i = 0; i < n; ++i) {
    alignas(16) float a[4] = {0, 0, 0, 0}, b[4] = {0, 0, 0, 0};
    if (!r.chance(30))
      for (int j = 0; j < 3; ++j) a[j] = r.uni(-5.0f, 5.0f);
    const float len = r.chance(5) ? r.uni(0.0f, 0.02f) : r.uni(0.05f, 3.0f);
    float d[3] = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    if (r.chance(15)) d[0] = d[1] = 0, d[2] = 1;
    if (r.chance(15)) d[r.next() % 3] = 0;
    const float dl = std::sqrt(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
    for (int j = 0; j < 3; ++j) b[j] = a[j] + (dl > 0 ? d[j] / dl * len : 0.0f);
    const float radius = r.chance(10) ? r.uni(0.0f, 0.02f) : r.uni(0.05f, 2.0f);
    const int verts = r.chance(50) ? 16 : int(r.next() % 70);
    const float cr = r.chance(60) ? 0.015f : r.uni(0.0f, 0.2f);
    std::memset(g_buf, 0, sizeof g_buf);
    reset_alloc();
    ShapeBuffer sb{0, 0, (uint64_t)g_buf, 0x5f0};
    build(&sb, a, b, radius, verts, cr);
    const coll::Cylinder c = coll::BuildCylinder({a[0], a[1], a[2]}, {b[0], b[1], b[2]}, radius, verts, cr);
    int32_t off;
    std::memcpy(&off, g_buf + 0x40, 4);
    const uint8_t* vs = g_buf + 0x40 + off;
    k.eq_f32(c.convexRadius, *reinterpret_cast<const float*>(g_buf + 0x20), "convex radius", i);
    k.eq_u32(uint32_t(c.vertices.size()), uint32_t(2 * (verts < 2 ? 2 : verts > 64 ? 64 : verts)), "vertex count", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(c.vertices.data()), c.vertices.size() * 12},
               {vs, c.vertices.size() * 12}, "vertices", i);
  }
  return k.report();
}
