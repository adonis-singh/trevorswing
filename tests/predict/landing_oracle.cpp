// Oracle test of port/predict/landing.cpp: runs the original PredictTrajectory 0x1455380 (with its real
// IssueTrajectory 0x1454d00, quadratic 0x46bbf0 and memset) and reset 0x1456130 from Spider-Man2.exe (mapped at
// 0x140000000, CRT imports bound to Wine's ucrtbase.dll) and the port on the same random states. Patched: the
// collision filters, the MoverStandard lookup, Coll_GetResult and the hit accessors, the synchronous ray, the
// probe permission 0x28a5b60 and the sweep/ray issue; they read one fake world and log every call. Compared:
// the result block, the return value and the call logs. Needs the game files.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/landing_predictor.h"

using namespace msm2;
using namespace msm2::predict;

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

uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }

// ---- fake world ----------------------------------------------------------------------------------------

struct FakeHit {
  Hit h;
  bool hasRec;
  alignas(8) uint8_t rec[16];
};

struct Call {
  uint32_t op, v[8];
  bool operator==(const Call& o) const { return std::memcmp(this, &o, sizeof o) == 0; }
};
Call C(uint32_t op, std::initializer_list<uint32_t> v) {
  Call c{op, {}};
  int k = 0;
  for (uint32_t x : v) c.v[k++] = x;
  return c;
}
Call CastCall(uint32_t op, const Vec3& from, const Vec3& to, float radius, uint32_t profile) {
  return C(op, {bits(from.x), bits(from.y), bits(from.z), bits(to.x), bits(to.y), bits(to.z), bits(radius), profile});
}

struct World {
  std::map<uint32_t, FakeHit> hits;
  FakeHit ray;
  bool rayHit, hasMover;
  std::vector<bool> allowed;
  size_t allowedAt;
  alignas(16) uint8_t mover[0x500];
  uint32_t next;
  std::vector<Call> log;
} g_w;

alignas(16) uint8_t g_actor[0x100];

MSABI void o_filter(uint32_t* f, uint32_t profile) { *f = profile; }
MSABI void* o_comp(void*, void* type) {
  g_w.log.push_back(C(1, {type == (void*)RVA(0xc22b320)}));
  return g_w.hasMover ? g_w.mover : nullptr;
}
MSABI const FakeHit* o_result(uint32_t* h) {
  g_w.log.push_back(C(2, {*h}));
  auto it = g_w.hits.find(*h);
  *h = 0xffff;
  return it == g_w.hits.end() ? nullptr : &it->second;
}
MSABI const Vec3* o_hitpos(const FakeHit* r, uint32_t i) { return i ? nullptr : &r->h.pos; }
MSABI uint32_t o_hitflags(const FakeHit* r, uint32_t i) { return i ? 0xdead : r->h.flags; }
MSABI float o_hitt(const FakeHit* r, uint32_t i) { return i ? -1.0f : r->h.t; }
MSABI const Vec3* o_hitnormal(const FakeHit* r, uint32_t i) { return i ? nullptr : &r->h.normal; }
MSABI const uint8_t* o_hitrec(const FakeHit* r, uint32_t i) { return i || !r->hasRec ? nullptr : r->rec; }
MSABI const FakeHit* o_raynow(void*, const uint32_t* filter, const Vec3* from, const Vec3* to, const char*) {
  g_w.log.push_back(CastCall(3, *from, *to, 0.0f, *filter));
  return g_w.rayHit ? &g_w.ray : nullptr;
}
MSABI uint8_t o_allowed(void* actor) {
  g_w.log.push_back(C(4, {actor == g_actor}));
  return g_w.allowed[g_w.allowedAt++ % g_w.allowed.size()];
}
MSABI uint32_t* o_sweep(void*, uint32_t* out, const uint32_t* filter, const Vec3* from, const Vec3* to, float radius,
                        uint8_t, const char*) {
  g_w.log.push_back(CastCall(5, *from, *to, radius, *filter));
  *out = ++g_w.next;
  return out;
}
MSABI uint32_t* o_ray(void*, uint32_t* out, const uint32_t* filter, const Vec3* from, const Vec3* to, uint8_t, uint8_t,
                      const char*) {
  g_w.log.push_back(CastCall(6, *from, *to, 0.0f, *filter));
  *out = ++g_w.next;
  return out;
}

struct PortEnv final : PredictEnv {
  World& w;
  MoverClamp clamp;
  explicit PortEnv(World& world) : w(world) {
    std::memcpy(&clamp.f380, w.mover + 0x380, 4);
    std::memcpy(&clamp.point, w.mover + 0x394, 12);
    clamp.f45f = w.mover[0x45f];
    clamp.active = w.mover[0x460];
  }
  const MoverClamp* Clamp() override {
    w.log.push_back(C(1, {1}));
    return w.hasMover ? &clamp : nullptr;
  }
  const Hit* Result(uint32_t h) override {
    w.log.push_back(C(2, {h}));
    auto it = w.hits.find(h);
    return it == w.hits.end() ? nullptr : &it->second.h;
  }
  const Hit* RayNow(const Vec3& from, const Vec3& to, uint32_t profile) override {
    w.log.push_back(CastCall(3, from, to, 0.0f, profile));
    return w.rayHit ? &w.ray.h : nullptr;
  }
  bool CastsAllowed() override {
    w.log.push_back(C(4, {1}));
    return w.allowed[w.allowedAt++ % w.allowed.size()];
  }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float radius, uint32_t profile) override {
    w.log.push_back(CastCall(5, from, to, radius, profile));
    return ++w.next;
  }
  uint32_t Ray(const Vec3& from, const Vec3& to, uint32_t profile) override {
    w.log.push_back(CastCall(6, from, to, 0.0f, profile));
    return ++w.next;
  }
};

// 0.25 m lattice plus 0..1.5e-4, so heights fall inside and outside the predictor's 1e-4 tolerances.
float Snap(Rng& r, float x) { return float(int(x * 4.0f)) * 0.25f + float(r.next() % 4) * 5e-5f; }

FakeHit MakeHit(Rng& r, const Vec3& near, bool steep, bool grid) {
  FakeHit f{};
  f.h.t = r.chance(5) ? r.f(1.0f) : r.uni(0.0f, 1.0f);
  const uint32_t fl[] = {0u, 1u, 0x100u, 0x101u, (uint32_t)r.next()};
  f.h.flags = fl[r.next() % 5];
  Vec3 n = r.unit();
  if (steep) n.y = r.chance(50) ? r.uni(-0.3f, 0.3f) : r.uni(-1.0f, 0.65f);
  else if (r.chance(60)) n.y = __builtin_fabsf(n.y) + 0.65f;
  f.h.normal = n;
  f.h.pos = {near.x + r.f(3.0f), near.y + r.f(3.0f), near.z + r.f(3.0f)};
  if (grid) f.h.pos = {Snap(r, f.h.pos.x), Snap(r, f.h.pos.y), Snap(r, f.h.pos.z)};
  f.hasRec = r.chance(70);
  for (auto& b : f.rec) b = (uint8_t)r.next();
  uint16_t w8;
  uint32_t dc;
  std::memcpy(&w8, f.rec + 8, 2);
  std::memcpy(&dc, f.rec + 0xc, 4);
  f.h.key = f.hasRec ? ((w8 & 0x7ffu) << 20) | (dc & 0xfffff) : 0;
  return f;
}

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 200000;
  load_images();
  thread_setup();
  uint64_t fails = 0;

  for (uint64_t site : {0x1455412, 0x1454d82, 0x1454db5}) patch_call(site, (void*)&o_filter);
  for (uint64_t site : {0x145541b, 0x1455427, 0x1455433, 0x14560bd, 0x1454d8b, 0x1454d97, 0x1454da3, 0x1454dbe,
                        0x1454dca, 0x1454dd6, 0x145530b, 0x1455315})
    patch_call(site, (void*)&stub_zero);
  for (uint64_t site : {0x1455457, 0x1455463}) patch_call(site, (void*)&o_comp);
  for (uint64_t site : {0x14556fe, 0x1455722, 0x14557cd, 0x1455e89, 0x1455e99, 0x1455ed3, 0x1455edb, 0x1455ee3})
    patch_call(site, (void*)&o_result);
  for (uint64_t site : {0x1455735, 0x1455809, 0x14558b7, 0x1455ab4, 0x1455b8a, 0x1455c5f})
    patch_call(site, (void*)&o_hitpos);
  for (uint64_t site : {0x14557e3, 0x14557f7}) patch_call(site, (void*)&o_hitflags);
  for (uint64_t site : {0x1455915, 0x1455cc2}) patch_call(site, (void*)&o_hitt);
  for (uint64_t site : {0x145599f, 0x1455c2c, 0x1455d26}) patch_call(site, (void*)&o_hitnormal);
  for (uint64_t site : {0x14559be, 0x14559cd, 0x1455d45, 0x1455d54}) patch_call(site, (void*)&o_hitrec);
  patch_call(0x1455c16, (void*)&o_raynow);
  patch_call(0x1455110, (void*)&o_allowed);
  for (uint64_t site : {0x145517f, 0x14552a2}) patch_call(site, (void*)&o_sweep);
  for (uint64_t site : {0x14551f4, 0x14552f1}) patch_call(site, (void*)&o_ray);

  using Pred = MSABI uint8_t (*)(void*, void*, const Vec3*, const Vec3*, float, float, float, const Vec3*, float,
                                 uint32_t);
  auto pred = (Pred)RVA(0x1455380);
  {
    Rng r(1);
    uint64_t bad = 0, nHit = 0, nHit15 = 0, nSteep = 0, nSteepRay = 0, nClamp = 0, nFloor = 0, nCeil = 0, nIssue = 0;
    static World w2;
    for (uint64_t i = 0; i < N; i++) {
      PredictArgs a{};
      a.pos = r.v(100.0f);
      a.vel = r.chance(10) ? r.v(0.5f) : r.v(25.0f);
      a.accel = r.chance(10) ? r.f(30.0f) : -r.uni(5.0f, 40.0f);
      a.maxTime = r.chance(10) ? r.f(4.0f) : r.uni(0.0f, 3.5f);
      a.radius = r.chance(40) ? 0.0f : r.chance(10) ? r.f(1.0f) : r.uni(0.0f, 0.6f);
      Vec3 up = r.chance(10) ? Vec3{0.0f, 0.0f, 0.0f} : r.chance(50) ? Vec3{0.0f, 1.0f, 0.0f} : r.unit();
      a.up = r.chance(60) ? nullptr : &up;
      a.offset = r.chance(30) ? 0.0f : r.f(1.0f);
      a.flags = (uint32_t)r.next() & (r.chance(80) ? 0x7u : 0x1ffu);

      World& w = g_w;
      w.hits.clear();
      w.log.clear();
      w.hasMover = r.chance(70);
      for (auto& b : w.mover) b = (uint8_t)r.next();
      const float f380 = a.pos.y + r.f(5.0f);
      const Vec3 cp{r.f(50.0f), a.pos.y + r.f(20.0f), r.f(50.0f)};
      std::memcpy(w.mover + 0x380, &f380, 4);
      std::memcpy(w.mover + 0x394, &cp, 12);
      w.mover[0x45f] = r.chance(50) ? 0 : (uint8_t)r.next();
      w.mover[0x460] = r.chance(50) ? 0 : (uint8_t)r.next();
      w.allowed.assign(1 + r.next() % 5, true);
      for (size_t k = 0; k < w.allowed.size(); k++) w.allowed[k] = r.chance(80);
      w.allowedAt = 0;
      w.next = 0x10000 + uint32_t(r.next() % 0x1000) * 0x40;

      TrajectoryResult blk;
      for (size_t k = 0; k < sizeof blk; k++) reinterpret_cast<uint8_t*>(&blk)[k] = (uint8_t)r.next();
      const bool grid = r.chance(25);
      for (int k = 0; k < 16; k++) {
        blk.mid[k] = {a.pos.x + r.f(20.0f), a.pos.y + r.f(20.0f), a.pos.z + r.f(20.0f)};
        if (grid) blk.mid[k] = {Snap(r, blk.mid[k].x), Snap(r, blk.mid[k].y), Snap(r, blk.mid[k].z)};
      }
      for (int k = 0; k < 17; k++)
        blk.arc[k] = r.chance(10) ? Vec3{0, 0, 0} : Vec3{a.pos.x + r.f(20.0f), a.pos.y + r.f(20.0f), a.pos.z + r.f(20.0f)};
      const int segHitPct = r.chance(30) ? 0 : int(r.next() % 25);
      const int sidePct = int(r.next() % 60);
      const bool steepCase = r.chance(40);
      uint32_t h = (uint32_t)(r.next() % 0xfff0000);
      for (int k = 0; k < 48; k++) {
        const uint32_t v = r.chance(5) ? 0xffffu : r.chance(3) ? 0u : (h += 1 + uint32_t(r.next() % 3));
        std::memcpy(reinterpret_cast<uint8_t*>(&blk) + 0x18c + 4 * k, &v, 4);
        if (v == 0xffff) continue;
        const bool seg = k < 16;
        if (r.chance(seg ? segHitPct : sidePct)) w.hits[v] = MakeHit(r, blk.mid[k % 16], seg && steepCase, grid);
      }
      if (r.chance(3)) {
        uint32_t lx;
        std::memcpy(&lx, &blk.land, 4);
        lx = (lx & 0xffff0000u) | uint32_t(r.next() % 0x1000);
        std::memcpy(&blk.land, &lx, 4);
      }
      w.rayHit = r.chance(70);
      w.ray = MakeHit(r, a.pos, r.chance(30), grid);

      w2.hits = w.hits;
      w2.ray = w.ray;
      w2.rayHit = w.rayHit;
      w2.hasMover = w.hasMover;
      w2.allowed = w.allowed;
      w2.allowedAt = 0;
      std::memcpy(w2.mover, w.mover, sizeof w.mover);
      w2.next = w.next;
      w2.log.clear();

      alignas(16) static uint8_t raw[sizeof(TrajectoryResult) + 16];
      std::memcpy(raw, &blk, sizeof blk);
      std::memset(g_actor, 0, sizeof g_actor);
      const uint8_t want = pred(g_actor, raw, &a.pos, &a.vel, a.accel, a.maxTime, a.radius, a.up, a.offset, a.flags);

      TrajectoryResult got = blk;
      PortEnv env(w2);
      const uint8_t gotRet = PredictTrajectory(got, a, env);

      uint64_t f = 0;
      if (gotRet != want) {
        if (bad < 8) std::printf("Predict case %llu: returned %d want %d\n", (unsigned long long)i, gotRet, want);
        f = 1;
      }
      if (!(w2.log == w.log)) {
        if (bad < 8) {
          std::printf("Predict case %llu: call logs differ (%zu vs %zu calls)\n", (unsigned long long)i, w2.log.size(),
                      w.log.size());
          for (size_t k = 0; k < w.log.size() || k < w2.log.size(); k++) {
            auto show = [](const std::vector<Call>& l, size_t k) {
              if (k < l.size()) std::printf(" %u %08x %08x %08x %08x", l[k].op, l[k].v[0], l[k].v[1], l[k].v[2], l[k].v[6]);
              else std::printf(" %39s", "-");
            };
            if (k < w.log.size() && k < w2.log.size() && w.log[k] == w2.log[k]) continue;
            std::printf("  [%zu]", k);
            show(w2.log, k);
            std::printf("  |");
            show(w.log, k);
            std::printf("\n");
          }
        }
        f = 1;
      }
      f |= report_first(bad, "Predict block", i, &got, raw, sizeof got);
      bad += f && !bad;
      fails += f;

      const auto* res = reinterpret_cast<const TrajectoryResult*>(raw);
      nHit += want;
      nHit15 += want && bits(res->land.x) == kNoHandle;
      for (auto& c : w.log) {
        nSteepRay += c.op == 3;
        nIssue += c.op == 5 || c.op == 6;
      }
      nSteep += want && res->timeToLand == 1000.0f;
      nClamp += res->clampTime != 1000.0f;
      nFloor += res->floorUp > -1e30f;
      nCeil += res->ceilUp < 1e30f;
    }
    std::printf("landing_oracle PredictTrajectory 0x1455380: %llu cases (%llu hits, %llu at segment 15, %llu "
                "steep-hit rays, %llu hits without a solve, %llu clamp times, %llu floors, %llu ceilings, %llu casts "
                "issued), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nHit, (unsigned long long)nHit15,
                (unsigned long long)nSteepRay, (unsigned long long)nSteep, (unsigned long long)nClamp,
                (unsigned long long)nFloor, (unsigned long long)nCeil, (unsigned long long)nIssue,
                (unsigned long long)fails, fails ? "FAIL" : "PASS");
  }

  using Reset = MSABI void (*)(void*, uint8_t);
  auto reset = (Reset)RVA(0x1456130);
  {
    Rng r(2);
    uint64_t bad = 0;
    for (uint64_t i = 0; i < N / 10; i++) {
      TrajectoryResult blk;
      for (size_t k = 0; k < sizeof blk; k++) reinterpret_cast<uint8_t*>(&blk)[k] = (uint8_t)r.next();
      alignas(16) static uint8_t raw[sizeof(TrajectoryResult)];
      std::memcpy(raw, &blk, sizeof blk);
      const bool full = r.chance(50);
      reset(raw, full);
      ResetTrajectory(blk, full);
      report_first(bad, "Reset", i, &blk, raw, sizeof blk);
    }
    fails += bad;
    std::printf("landing_oracle Reset 0x1456130: %llu cases, %llu mismatches -> %s\n", (unsigned long long)(N / 10),
                (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }
  return fails ? 1 : 0;
}
