// Oracle test of port/ik/solve.cpp: the original cone limit 0x28e9ac0, relax 0x28e9500, setup 0x28e9c60, write-back
// 0x28eb360 and chain solve 0x28ea350 from Spider-Man2.exe (mapped at 0x140000000, CRT imports bound to Wine's
// ucrtbase.dll) and the port on the same random chains (2-6 joints, Peter's rig has 3; the chain solve from 3, see
// ik.h), bones, weights, posed matrices and targets. Compared bit for bit: the positions, the matrices, the return
// values and result codes. Needs the game files.
//
//   ik_solve_oracle [cases]
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>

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

// The frame allocator the solver takes its scratch from: scope open 0x2af35f0, alloc 0x2af4500(size, align, flags)
// and 0x2af4490(size, 0, 0), scope close 0x2af3660. Scopes nest (the write-back opens one inside the chain's).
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
};

// A rotation (from a random unit quaternion), scaled by s, translated by t.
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

// One random chain over posed matrices: joints in a rough line from a root near `base`.
struct Case {
  IkChain chain{};
  IkJoint joints[8]{};
  IkBone bones[8]{};
  Mat4 mats[8]{};
  Mat4 target{};
  float weights[8][2]{}, rest[8]{};
  Vec3 pos[8]{};
};

void MakeCase(Rng& r, Case& c) {
  const int n = r.chance(60) ? 3 : 2 + int(r.next() % 5);
  c.chain.tolerance = r.chance(80) ? 0.005f : r.uni(0.0f, 0.1f);
  c.chain.hash = r.chance(30) ? 0x6c8e2082u : r.chance(30) ? 0x96811de1u : (uint32_t)r.next();
  c.chain.jointCount = (uint8_t)n;
  c.chain.boneCount = (uint8_t)(n - 1);
  c.chain.flags = (uint8_t)r.next();
  c.chain.axis = r.chance(10) ? r.v(1.0f) : r.unit();
  c.chain.pole = r.unit();
  c.chain.endDir = r.unit();
  Vec3 p = r.v(50.0f);
  Vec3 dir = r.unit();
  const float scale = r.chance(80) ? 1.0f : r.uni(0.5f, 2.0f);
  for (int i = 0; i < n; ++i) {
    c.joints[i].matrix = (uint8_t)i;
    c.joints[i].flags = (uint8_t)(r.chance(50) ? 1 : 0);
    c.joints[i].bendDir = r.chance(10) ? r.v(1.0f) : r.unit();
    c.joints[i].restDir = r.unit();
    c.mats[i] = Pose(r, p, scale);
    const float len = r.chance(5) ? 0.0f : r.uni(0.05f, 0.5f);
    Vec3 bend = r.v(0.3f);
    p = {p.x + (dir.x + bend.x) * len, p.y + (dir.y + bend.y) * len, p.z + (dir.z + bend.z) * len};
  }
  for (int i = 0; i + 1 < n; ++i) {
    c.bones[i].a = (uint8_t)i;
    c.bones[i].b = (uint8_t)(i + 1);
    c.bones[i].weightA = r.chance(50) ? 0.5f : r.uni(0.0f, 1.0f);
    c.bones[i].weightB = r.chance(50) ? 0.5f : r.uni(0.0f, 1.0f);
    c.weights[i][0] = r.chance(20) ? 0.0f : r.uni(0.0f, 1.0f);
    c.weights[i][1] = r.chance(20) ? 0.0f : r.uni(0.0f, 1.0f);
    c.rest[i] = r.uni(0.0f, 0.6f);
  }
  const Vec3 root{c.mats[0].r[3].x, c.mats[0].r[3].y, c.mats[0].r[3].z};
  c.target = Pose(r, {root.x + r.f(1.2f), root.y + r.f(1.2f), root.z + r.f(1.2f)}, 1.0f);
  if (r.chance(5)) c.target.r[3].w = r.uni(0.0f, 2.0f);
  for (int i = 0; i < n; ++i) c.pos[i] = r.chance(10) ? Vec3{0.0f, 0.0f, 0.0f} : Vec3{r.f(0.8f), r.f(0.8f), r.f(0.8f)};
}

bool Same(const void* a, const void* b, size_t n) { return std::memcmp(a, b, n) == 0; }

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  const uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 200000;
  load_images();
  thread_setup();

  using ConeFn = MSABI void (*)(Vec3*, const IkJoint*, const IkChain*);
  using RelaxFn = MSABI uint8_t (*)(Vec3*, float, uint8_t, const IkChain*, const IkBone*, const IkJoint*,
                                    const float (*)[2], const float*, int);
  using SetupFn = MSABI float (*)(const Mat4*, uint32_t, const IkChain*, const IkJoint*, const Mat4*, Vec3*);
  const auto cone = (ConeFn)RVA(0x28e9ac0);
  const auto relax = (RelaxFn)RVA(0x28e9500);
  const auto setup = (SetupFn)RVA(0x28e9c60);
  using WriteBackFn = MSABI void (*)(uint8_t, const Mat4*, const IkChain*, const IkJoint*, Mat4*, const Vec3*, float);
  const auto writeBack = (WriteBackFn)RVA(0x28eb360);
  patch_entry(0x2af35f0, (void*)&o_scope);
  patch_entry(0x2af4500, (void*)&o_alloc);
  patch_entry(0x2af4490, (void*)&o_alloc);
  patch_entry(0x2af3660, (void*)&o_close);
  using SolveChainFn =
      MSABI void (*)(Slot*, const Mat4*, const void*, const IkChain*, const IkJoint*, const IkBone*, Mat4*);
  const auto solveChain = (SolveChainFn)RVA(0x28ea350);

  uint64_t bad[5] = {}, converged = 0, limited = 0, oriented = 0, results[4] = {};
  Rng r(1);
  for (uint64_t i = 0; i < N; ++i) {
    Case c;
    MakeCase(r, c);
    const int n = c.chain.jointCount;

    {
      Vec3 a = c.pos[1], b = c.pos[1];
      cone(&a, &c.joints[1], &c.chain);
      ConeLimit(b, c.joints[1], c.chain);
      if (!Same(&a, &b, sizeof a) && bad[0]++ < 5) std::printf("cone %llu differs\n", (unsigned long long)i);
    }
    {
      const Globals g{r.chance(80) ? 40 : int(r.next() % 6), r.chance(70)};
      *(int*)RVA(0x9efc5d8) = g.iterations;
      *(uint8_t*)RVA(0x9efc544) = g.limits;
      const bool limits = r.chance(70);
      const int passes = 1 + int(r.next() % 3);
      Vec3 a[8], b[8];
      std::memcpy(a, c.pos, sizeof a);
      std::memcpy(b, c.pos, sizeof b);
      const uint8_t ro =
          relax(a, c.chain.tolerance, limits, &c.chain, c.bones, c.joints, c.weights, c.rest, passes);
      const bool rp = Relax(b, c.chain.tolerance, limits, c.chain, c.bones, c.joints, c.weights, c.rest, passes, g);
      converged += ro;
      limited += g.limits && limits;
      if ((ro != rp || !Same(a, b, sizeof(Vec3) * n)) && bad[1]++ < 5)
        std::printf("relax %llu differs: %d %d\n", (unsigned long long)i, ro, rp);
    }
    {
      const uint32_t flags = (uint32_t)r.next();
      Vec3 a[8], b[8];
      std::memcpy(a, c.pos, sizeof a);
      std::memcpy(b, c.pos, sizeof b);
      const float so = setup(&c.target, flags, &c.chain, c.joints, c.mats, a);
      const float sp = Setup(c.target, flags, c.chain, c.joints, c.mats, b);
      if ((!Same(&so, &sp, 4) || !Same(a, b, sizeof(Vec3) * n)) && bad[2]++ < 5)
        std::printf("setup %llu differs: %g %g\n", (unsigned long long)i, so, sp);
    }
    {
      const bool orient = r.chance(50);
      const float weight = r.chance(30) ? 1.0f : r.chance(10) ? 0.0f : r.uni(0.0f, 1.0f);
      oriented += orient;
      Mat4 a[8], b[8];
      std::memcpy(a, c.mats, sizeof a);
      std::memcpy(b, c.mats, sizeof b);
      writeBack(orient, &c.target, &c.chain, c.joints, a, c.pos, weight);
      WriteBack(orient, c.target, c.chain, c.joints, b, c.pos, weight);
      if (!Same(a, b, sizeof(Mat4) * n) && bad[3]++ < 5)
        std::printf("writeback %llu differs (orient %d, n %d)\n", (unsigned long long)i, orient, n);
    }
    {
      const Globals g{r.chance(80) ? 40 : int(r.next() % 6), r.chance(70)};
      *(int*)RVA(0x9efc5d8) = g.iterations;
      *(uint8_t*)RVA(0x9efc544) = g.limits;
      Slot slot{};
      slot.weight = r.chance(30) ? 1.0f : r.uni(0.0f, 1.0f);
      slot.flags = (uint8_t)r.next();
      slot.result = (uint8_t)r.next();
      const Mat4 world = Pose(r, r.v(100.0f), 1.0f);
      slot.target = Mul(c.target, world);
      const Mat4 inv = InverseAffine(world);
      Slot so = slot, sp = slot;
      Mat4 a[8], b[8];
      std::memcpy(a, c.mats, sizeof a);
      std::memcpy(b, c.mats, sizeof b);
      solveChain(&so, &inv, nullptr, &c.chain, c.joints, c.bones, a);
      SolveChain(sp, inv, c.chain, c.joints, c.bones, b, g);
      results[so.result & 3]++;
      if (n >= 3 && (so.result != sp.result || !Same(a, b, sizeof(Mat4) * n)) && bad[4]++ < 5)
        std::printf("chain %llu differs: result %d %d, hash %x flags %x\n", (unsigned long long)i, so.result,
                    sp.result, c.chain.hash, c.chain.flags);
    }
  }
  std::printf("ik_solve_oracle: %llu cases (relax converged %llu, limits on %llu, orient %llu, chain results 1/2/3 "
              "%llu/%llu/%llu); mismatches cone %llu, relax %llu, setup %llu, writeback %llu, chain %llu\n",
              (unsigned long long)N, (unsigned long long)converged, (unsigned long long)limited,
              (unsigned long long)oriented, (unsigned long long)results[1], (unsigned long long)results[2],
              (unsigned long long)results[3], (unsigned long long)bad[0], (unsigned long long)bad[1],
              (unsigned long long)bad[2], (unsigned long long)bad[3], (unsigned long long)bad[4]);
  return bad[0] || bad[1] || bad[2] || bad[3] || bad[4] ? 1 : 0;
}
