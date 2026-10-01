// Oracle test of port/launch/driver.cpp: runs the original point launch driver path clear test 0x13a9b50 (with
// its real vf+0xd0 0x13a8810, AimSample 0x10bf850, EngineAtan2 and SlerpDir), the exit probe 0x13ab030 and the
// aim offset 0x13a8810 from
// Spider-Man2.exe (mapped at 0x140000000, CRT imports bound to Wine's ucrtbase.dll) and the port on the same
// random states, and compares the sweeps and the driver. Patched: the processor resolve and its vf+0xb0, the
// target entity lookup, the LedgePath closest point and tangent, collision results, the request setup and the
// sweeps;
// they read one fake world that the port's BatchQueries also reads. Needs the game files.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/launch_driver.h"

using namespace msm2;
using namespace msm2::launch;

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

void patch_call(uint64_t site, void* target) {
  static uint8_t* page = nullptr;
  static int used = 0;
  if (!page) {
    page = (uint8_t*)mmap((void*)(g_exe.base - 0x10000), 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC,
                          MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (page != (uint8_t*)(g_exe.base - 0x10000)) {
      std::perror("trampoline mmap");
      std::abort();
    }
  }
  uint8_t* t = page + used;
  used += 16;
  t[0] = 0x48, t[1] = 0xb8;
  std::memcpy(t + 2, &target, 8);
  t[10] = 0xff, t[11] = 0xe0;
  uint8_t* s = (uint8_t*)RVA(site);
  if (s[0] != 0xe8) {
    std::fprintf(stderr, "no call at %llx\n", (unsigned long long)site);
    std::abort();
  }
  int32_t rel = int32_t((uint64_t)t - (uint64_t)(s + 5));
  std::memcpy(s + 1, &rel, 4);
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
  *(int*)RVA(0xaabb8b0) = 6;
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
  bool chance(int pct) { return int(next() % 100) < pct; }
  // Mostly ordinary values, with zeros, signed zeros, exact small integers and denormals mixed in.
  float f(float scale) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, (uint32_t)(next() & 0x807fffff));
      case 3: return (float)(int)(next() % 7) - 3.0f;
      default: return uni(-scale, scale);
    }
  }
  Vec3 v(float scale) { return {f(scale), f(scale), f(scale)}; }
  Vec3 unit() {
    Vec3 d{uni(-1, 1), uni(-1, 1), uni(-1, 1)};
    float l = __builtin_sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
    if (l < 1e-3f) return {0, 1, 0};
    return {d.x / l, d.y / l, d.z / l};
  }
};

uint64_t report_first(uint64_t& bad, const char* name, uint64_t i, const void* got, const void* want, size_t n) {
  if (std::memcmp(got, want, n) == 0) return 0;
  if (bad++ < 8) {
    for (size_t o = 0; o < n; o += 4) {
      uint32_t a, b;
      std::memcpy(&a, (const uint8_t*)got + o, 4);
      std::memcpy(&b, (const uint8_t*)want + o, 4);
      if (a != b)
        std::printf("%s case %llu +0x%zx: got %08x (%g) want %08x (%g)\n", name, (unsigned long long)i, o, a,
                    __builtin_bit_cast(float, a), b, __builtin_bit_cast(float, b));
    }
  }
  return 1;
}

// ---- fake world ----------------------------------------------------------------------------------------

struct SweepRec {
  bool issued;
  Vec3 from, to;
  float radius;
  uint32_t handle;
};

struct World {
  Mat4 target;
  bool hasEnt, hasPath;
  ledge::CurveXform path;
  float t;
  Vec3 tangent, closestP;
  SweepRec sweep;
  uint32_t nextHandle = 0x10000;
} g_w;

struct FakeProc {
  void** vt;
};
struct FakeEnt {
  ledge::CurveXform* path;
};
void* g_procVt[0x40];
void* g_drvVt[0x40];
FakeProc g_proc{g_procVt};
FakeEnt g_ent;

MSABI Mat4* o_proctarget(FakeProc*, Mat4* out) {
  *out = g_w.target;
  return out;
}
MSABI FakeProc* o_resolve(const uint32_t*) { return &g_proc; }
MSABI FakeEnt* o_entity(const uint32_t*) {
  if (!g_w.hasEnt) return nullptr;
  g_ent.path = g_w.hasPath ? &g_w.path : nullptr;
  return &g_ent;
}
MSABI Vec3* o_closest(ledge::CurveXform*, Vec3* out, const Vec3* p, float* t, float*, int) {
  g_w.closestP = *p;
  *t = g_w.t;
  *out = {0.0f, 0.0f, 0.0f};
  return out;
}
MSABI Vec3* o_tangent(void*, Vec3* out, float t) {
  if (__builtin_bit_cast(uint32_t, t) != __builtin_bit_cast(uint32_t, g_w.t)) {
    std::fprintf(stderr, "tangent t mismatch\n");
    std::abort();
  }
  *out = g_w.tangent;
  return out;
}
MSABI uint32_t* o_sweep(void*, uint32_t* out, void*, const Vec3* from, const Vec3* to, float radius, uint8_t,
                        const char*) {
  g_w.sweep = {true, *from, *to, radius, ++g_w.nextHandle};
  *out = g_w.nextHandle;
  return out;
}

// Exit probe results: per handle value a hit position or none.
struct ProbeWorld {
  uint32_t handles[9];
  bool hit[9];
  Vec3 pos[9];
  std::vector<SweepRec> sweeps;
  int find(uint32_t h) const {
    for (int k = 0; k < 9; k++)
      if (handles[k] == h) return k;
    return -1;
  }
} g_p;

MSABI const Vec3* o_result(uint32_t* h) {
  int k = g_p.find(*h);
  *h = 0xffff;
  return k >= 0 && g_p.hit[k] ? &g_p.pos[k] : nullptr;
}
MSABI const Vec3* o_hitpos(const Vec3* r, uint32_t) { return r; }
MSABI uint32_t* o_probesweep(void*, uint32_t* out, void*, const Vec3* from, const Vec3* to, float radius, uint8_t,
                             const char*) {
  g_p.sweeps.push_back({true, *from, *to, radius, ++g_w.nextHandle});
  *out = g_w.nextHandle;
  return out;
}

struct PortProbe final : ProbeQueries {
  std::vector<SweepRec> sweeps;
  uint32_t next;
  Mat4 ProcTarget() override { return g_w.target; }
  bool HitPos(uint32_t h, Vec3* pos) override {
    int k = g_p.find(h);
    if (k < 0 || !g_p.hit[k]) return false;
    *pos = g_p.pos[k];
    return true;
  }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) override {
    sweeps.push_back({true, from, to, radius, ++next});
    return next;
  }
};

struct PortWorld final : BatchQueries {
  SweepRec sweep{};
  Vec3 closestP{};
  Mat4 Hero() override { std::abort(); }
  uint32_t DodgeSphere(const Vec3&, float) override { std::abort(); }
  bool ProcFlying() override { std::abort(); }
  bool Window0() override { std::abort(); }
  Mat4 ProcTarget() override { return g_w.target; }
  Vec3 MoverVelocity() override { std::abort(); }
  const ledge::CurveXform* TargetPath() override { return g_w.hasEnt && g_w.hasPath ? &g_w.path : nullptr; }
  float PathClosestT(const ledge::CurveXform&, const Vec3& p) override {
    closestP = p;
    return g_w.t;
  }
  Vec3 PathTangent(const ledge::CurveXform&, float) override { return g_w.tangent; }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) override {
    sweep = {true, from, to, radius, g_w.nextHandle};
    return g_w.nextHandle;
  }
  void EntityMatrices(ZipToPointLaunchLocal&) override { std::abort(); }
  void Camera(bool, float) override { std::abort(); }
};

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 200000;
  load_images();
  thread_setup();
  uint64_t fails = 0;

  using AimOff = MSABI Vec3* (*)(void*, Vec3*, const Vec3*, const Vec3*);
  auto aimOff = (AimOff)RVA(0x13a8810);
  {
    Rng r(1);
    uint64_t bad = 0;
    for (uint64_t i = 0; i < N * 10; i++) {
      Vec3 d = r.v(r.chance(20) ? 0.01f : 30.0f), s{0.0f, 0.0f, 0.0f};
      if (r.chance(70)) {
        Vec3 u = r.unit();
        s = r.chance(70) ? Vec3{u.x, 0.0f, u.z} : r.v(1.0f);
      }
      if (r.chance(30)) {
        Vec3 n{-d.z, 0.0f, d.x};
        float l = __builtin_sqrtf(n.x * n.x + n.z * n.z);
        if (l > 0) s = {n.x / l + r.uni(-0.1f, 0.1f), 0.0f, n.z / l + r.uni(-0.1f, 0.1f)};
      }
      Vec3 want, got = AimOffset(d, s);
      aimOff(nullptr, &want, &d, &s);
      fails += report_first(bad, "AimOffset", i, &got, &want, 12);
    }
    std::printf("driver_oracle AimOffset 0x13a8810: %llu cases, %llu mismatches -> %s\n",
                (unsigned long long)(N * 10), (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  patch_call(0x13a9bbb, (void*)&o_resolve);
  patch_call(0x13a9d14, (void*)&o_entity);
  patch_call(0x13a9d70, (void*)&o_closest);
  patch_call(0x13a9d88, (void*)&o_tangent);
  for (uint64_t site : {0x13aa247, 0x13aa257, 0x13aa263, 0x13aa2bd}) patch_call(site, (void*)&stub_void);
  patch_call(0x13aa2aa, (void*)&o_sweep);
  g_procVt[0xb0 / 8] = (void*)&o_proctarget;
  g_drvVt[0xd0 / 8] = (void*)RVA(0x13a8810);
  using Path = MSABI void (*)(void*, const Vec3*, uint32_t);
  auto path = (Path)RVA(0x13a9b50);
  {
    Rng r(2);
    uint64_t bad = 0, nSweep = 0, nSide = 0, nAbove = 0;
    alignas(16) static uint8_t raw[0x3b0];
    for (uint64_t i = 0; i < N; i++) {
      ZipToPointLaunchLocal d;
      for (auto& b : d.base) b = (uint8_t)r.next();
      std::memset(reinterpret_cast<uint8_t*>(&d) + sizeof d.base, 0, sizeof d - sizeof d.base);
      d.F334 = r.chance(30) ? 0.0f : r.uni(0.0f, 4.0f);
      d.Time = r.chance(30) ? r.uni(0.0f, 0.4f) : r.uni(0.0f, 2.0f);
      d.Flags3a6 = (uint8_t)r.next();
      d.TargetId = (uint32_t)r.next();
      for (auto& h : d.PathHandle) h = 0xffff;
      const Vec3 p = r.v(200.0f);
      const float range = r.chance(10) ? r.uni(0.0f, 4.0f) : r.uni(2.0f, 40.0f);
      Vec3 dir = r.unit();
      if (r.chance(30)) dir.y = __builtin_fabsf(dir.y);
      Mat4 T{};
      Vec3 x = r.unit(), z = r.unit();
      T.r[0] = {x.x, x.y, x.z, 0.0f};
      T.r[1] = {0.0f, 1.0f, 0.0f, 0.0f};
      T.r[2] = {z.x, z.y, z.z, 0.0f};
      T.r[3] = {p.x + dir.x * range, p.y + dir.y * range, p.z + dir.z * range, 1.0f};
      g_w.target = T;
      g_w.hasEnt = r.chance(80);
      g_w.hasPath = r.chance(90);
      std::memset(&g_w.path, 0, sizeof g_w.path);
      for (int k = 0; k < 3; k++) {
        Vec3 u = r.unit();
        g_w.path.m.r[k] = {u.x, u.y, u.z, 0.0f};
      }
      g_w.path.m.r[3] = {p.x, p.y, p.z, 1.0f};
      g_w.path.f5c = (r.chance(80) ? 4u : (uint32_t)(r.next() % 8)) << 24 | (uint32_t)(r.next() & 0xffffff);
      g_w.t = r.uni(0.0f, 1.0f);
      g_w.tangent = r.chance(5) ? Vec3{0.0f, 1.0f, 0.0f} : r.unit();
      g_w.sweep = {};

      std::memcpy(raw, &d, sizeof d);
      void* vt = g_drvVt;
      std::memcpy(raw, &vt, 8);
      path(raw, &p, (uint32_t)(i % 3));

      ZipToPointLaunchLocal got = d;
      PortWorld q;
      PathClear(got, p, int(i % 3), q);
      std::memcpy(raw, &d, 8);

      const bool side = g_w.hasEnt && g_w.hasPath && (g_w.path.f5c >> 24) == 4 && (d.Flags3a6 & 4);
      nSide += side && g_w.sweep.issued;
      nAbove += g_w.sweep.issued && dir.y > 0;
      nSweep += g_w.sweep.issued;
      uint64_t f = 0;
      if (q.sweep.issued != g_w.sweep.issued) {
        if (bad < 8) std::printf("PathClear case %llu: sweep issued %d want %d\n", (unsigned long long)i,
                                 q.sweep.issued, g_w.sweep.issued);
        f = 1;
      } else if (g_w.sweep.issued) {
        f |= report_first(bad, "PathClear sweep", i, &q.sweep.from, &g_w.sweep.from, 28);
        if (side) f |= report_first(bad, "PathClear closest query", i, &q.closestP, &g_w.closestP, 12);
      }
      f |= report_first(bad, "PathClear driver", i, &got, raw, sizeof got);
      bad += f && !bad;
      fails += f;
    }
    std::printf("driver_oracle PathClear 0x13a9b50: %llu cases (%llu sweeps, %llu with the path side, %llu toward "
                "a higher target), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nSweep, (unsigned long long)nSide,
                (unsigned long long)nAbove, (unsigned long long)fails, fails ? "FAIL" : "PASS");
  }

  patch_call(0x13ab072, (void*)&o_resolve);
  for (uint64_t site : {0x13ab118, 0x13ab172}) patch_call(site, (void*)&o_result);
  for (uint64_t site : {0x13ab127, 0x13ab185}) patch_call(site, (void*)&o_hitpos);
  for (uint64_t site : {0x13ab22c, 0x13ab23d, 0x13ab24a, 0x13ab3bf}) patch_call(site, (void*)&stub_void);
  for (uint64_t site : {0x13ab2d1, 0x13ab396}) patch_call(site, (void*)&o_probesweep);
  using Probe = MSABI void (*)(void*);
  auto probe = (Probe)RVA(0x13ab030);
  {
    Rng r(3);
    uint64_t bad = 0, nPending = 0, nWall = 0, nLedge = 0;
    alignas(16) static uint8_t raw[0x3b0];
    for (uint64_t i = 0; i < N; i++) {
      ZipToPointLaunchLocal d;
      std::memset(&d, 0, sizeof d);
      for (auto& b : d.base) b = (uint8_t)r.next();
      d.F1b0 = r.chance(80);
      const bool exact = r.chance(20);
      Vec3 p = r.v(200.0f);
      if (exact) p.y = float(int(r.next() % 64));
      Mat4 T{};
      T.r[3] = {p.x, p.y, p.z, 1.0f};
      g_w.target = T;
      Vec3 e = r.unit();
      d.ExitDir = r.chance(70) ? Vec3{e.x, 0.0f, e.z} : e;
      const float ceiling = exact ? float(2 + int(r.next() % 8)) : r.chance(30) ? r.uni(0.0f, 12.0f) : 25.0f;
      const int wallTop = int(r.next() % 10);
      for (int k = 0; k < 9; k++) {
        g_p.handles[k] = (uint32_t)r.next() | 1;
        if (k == 0) {
          g_p.hit[k] = ceiling < 21.0f && r.chance(90);
          g_p.pos[k] = {p.x + r.uni(-0.3f, 0.3f), p.y + ceiling, p.z + r.uni(-0.3f, 0.3f)};
          if (exact) g_p.hit[k] = true;
        } else {
          g_p.hit[k] = r.chance(5) ? !(k - 1 < wallTop) : k - 1 < wallTop;
          float dd = r.uni(0.0f, 16.0f);
          g_p.pos[k] = {p.x + d.ExitDir.x * dd + r.f(0.5f), p.y + 2.0f + float(k - 1), p.z + d.ExitDir.z * dd};
        }
      }
      d.UpHandle = g_p.handles[0];
      for (int k = 0; k < 8; k++) {
        d.ProbeHandle[k] = g_p.handles[k + 1];
        d.ProbeHeight[k] = r.chance(90) ? float(k) + 2.0f : r.uni(0.0f, 12.0f);
      }
      for (auto& x : d.PathDist) x = r.f(10.0f);
      d.WallDist = r.f(10.0f), d.LedgeHeight = r.f(10.0f), d.F1ac = r.f(10.0f);
      g_p.sweeps.clear();
      const uint32_t first = g_w.nextHandle;

      std::memcpy(raw, &d, sizeof d);
      probe(raw);
      ZipToPointLaunchLocal got = d;
      PortProbe q;
      q.next = first;
      ExitProbe(got, q);

      nPending += d.F1b0;
      auto* want = reinterpret_cast<ZipToPointLaunchLocal*>(raw);
      nWall += d.F1b0 && want->WallDist < 1e29f;
      nLedge += d.F1b0 && want->LedgeHeight > 0.0f && want->LedgeHeight < 1e29f;
      uint64_t f = 0;
      if (q.sweeps.size() != g_p.sweeps.size()) {
        if (bad < 8) std::printf("ExitProbe case %llu: %zu sweeps want %zu\n", (unsigned long long)i, q.sweeps.size(),
                                 g_p.sweeps.size());
        f = 1;
      } else {
        for (size_t k = 0; k < q.sweeps.size(); k++)
          f |= report_first(bad, "ExitProbe sweep", i, &q.sweeps[k].from, &g_p.sweeps[k].from, 28);
      }
      f |= report_first(bad, "ExitProbe driver", i, &got, raw, sizeof got);
      bad += f && !bad;
      fails += f;
    }
    std::printf("driver_oracle ExitProbe 0x13ab030: %llu cases (%llu reading results, %llu with a wall, %llu with "
                "a ledge), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nPending, (unsigned long long)nWall,
                (unsigned long long)nLedge, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }
  return fails ? 1 : 0;
}
