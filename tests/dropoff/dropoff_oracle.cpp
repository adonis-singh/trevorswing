// Oracle test of the DropoffHunter port (port/dropoff, docs/re/dropoff-hunter.md): runs the original
// AsyncRequestCollision 0xf0af60, collect 0xf0c700, highest-point query 0xf0bb50 and nearest-point query
// 0xf0b700 from Spider-Man2.exe (mapped at 0x140000000, CRT imports bound to Wine's ucrtbase.dll) and the port
// on the same component bytes and compares every byte from +0x50 on, the issued probes, and the host queries.
// Engine objects the issue reads (hero transform, HeroMacroState, HeroMoverManager, MoverStandard) are test
// objects; collision issue, ready and result calls go to one deterministic probe service. States are recorded
// frames (hook dh_issue / dh_collect, when the session has them) and random states built to reach every branch.
// Needs the game files. Sessions: the test set, or DROPOFF_SESSIONS=a,b.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <bit>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/dropoff.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::dropoff;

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
};

std::span<const uint8_t> span_of(const void* p, size_t n) { return {static_cast<const uint8_t*>(p), n}; }

// ---- Probe service shared by the original (through the patched calls) and the port --------------------

struct Op {
  char kind;  // 's' sweep, 'r' ray, '?' ready, 'g' result
  uint32_t h;
  float v[7];
};

struct TestProbes final : ProbeService {
  uint32_t seed = 0, next = 0;
  int readyPct = 90, hitPct = 75;
  float center[3] = {};  // hits of handles not issued here land around this point
  std::vector<Op> ops;
  std::map<uint32_t, std::array<float, 6>> segs;
  uint32_t issue(char kind, const float from[3], const float to[3], float radius) {
    const uint32_t h = ((seed & 0x7f) + 1) << 16 | (next++ & 0xfff);
    ops.push_back({kind, h, {from[0], from[1], from[2], to[0], to[1], to[2], radius}});
    segs[h] = {from[0], from[1], from[2], to[0], to[1], to[2]};
    return h;
  }
  uint32_t sweep(const float from[3], const float to[3], float radius) override { return issue('s', from, to, radius); }
  uint32_t ray(const float from[3], const float to[3]) override { return issue('r', from, to, 0.0f); }
  uint32_t mix(uint32_t h, uint32_t salt) const { return (h * 2654435761u ^ seed * 40503u ^ salt) * 2246822519u; }
  bool ready(uint32_t h) const override {
    const_cast<TestProbes*>(this)->ops.push_back({'?', h, {}});
    if ((h & 0xffff) == 0xffff || (h >> 16) == 0) return false;
    return int(mix(h, 1) >> 8) % 100 < readyPct;
  }
  bool hit(uint32_t h, float pos[3]) const override {
    const_cast<TestProbes*>(this)->ops.push_back({'g', h, {}});
    if (int(mix(h, 2) >> 8) % 100 >= hitPct) return false;
    const uint32_t r = mix(h, 3);
    const auto it = segs.find(h);
    if (it != segs.end()) {
      const auto& g = it->second;
      const float t = float(r & 0xff) / 255.0f;
      for (int i = 0; i < 3; i++) pos[i] = g[i] + t * (g[3 + i] - g[i]);
    } else {
      pos[0] = center[0] + float(int(r & 0xff) - 128) * 0.125f;
      pos[1] = center[1] + float(int(r >> 8 & 0xff) - 128) * 0.0625f;
      pos[2] = center[2] + float(int(r >> 16 & 0xff) - 128) * 0.125f;
    }
    if ((r >> 24) % 17 == 0) pos[0] = pos[1] = pos[2] = 0.0f;
    return true;
  }
};
TestProbes* g_probes = nullptr;

struct Result {
  float pos[4];
};
Result g_result;
MSABI uint32_t* s_sweep(void*, uint32_t* out, void*, const float* from, const float* to, float radius) {
  *out = g_probes->sweep(from, to, radius);
  return out;
}
MSABI uint32_t* s_ray(void*, uint32_t* out, void*, const float* from, const float* to) {
  *out = g_probes->ray(from, to);
  return out;
}
MSABI bool s_ready(const uint32_t* h) { return g_probes->ready(*h); }
MSABI void* s_result(void*, uint32_t* h) {
  const bool hit = g_probes->hit(*h, g_result.pos);
  *h = kNoProbe;
  return hit ? &g_result : nullptr;
}
MSABI const float* s_hitpos(const Result* r, int) { return r->pos; }

// ---- Engine objects the issue reads ------------------------------------------------------------------

struct HostValues {
  float m[4][4];
  Vec3 vel;
  bool suspended, swinging;
  uint8_t moverFlag;
  std::vector<char> calls;  // 'S' suspended query, 'A' swinging query, 'V' velocity
};
HostValues* g_host = nullptr;

MSABI bool s_macro_query(void*, uint32_t mask) {
  if (mask == 0x14004) {
    g_host->calls.push_back('S');
    return g_host->suspended;
  }
  if (mask == 0x10001000) {
    g_host->calls.push_back('A');
    return g_host->swinging;
  }
  std::fprintf(stderr, "macro query %x\n", mask);
  std::abort();
}
MSABI Vec3* s_velocity(void*, Vec3* out, bool exclude) {
  if (!exclude) std::abort();
  g_host->calls.push_back('V');
  *out = g_host->vel;
  return out;
}
Vec3 g_heroPos;
MSABI const Vec3* s_actor_pos(void*) { return &g_heroPos; }
MSABI void* s_pointer_cache(void*);

struct Fakes {
  void* macroVt[0x20] = {};
  void* moverVt[0x20] = {};
  struct Obj {
    void** vt;
    uint8_t body[0x1000];
  } macro{}, mover{}, moverStd{};
  uint8_t cache[0x300] = {};
  const float* matrix = nullptr;
  Fakes() {
    macroVt[0x60 / 8] = (void*)&s_macro_query;
    moverVt[0x80 / 8] = (void*)&s_velocity;
    macro.vt = macroVt;
    moverStd.vt = moverVt;
    void* p = &macro;
    std::memcpy(cache + 0xa8, &p, 8);
    p = &mover;
    std::memcpy(cache + 0xf0, &p, 8);
    p = &moverStd;
    std::memcpy(cache + 0xf8, &p, 8);
  }
};
Fakes* g_fakes = nullptr;
MSABI void* s_pointer_cache(void*) { return g_fakes->cache; }

// Puts the test objects into a component image for the original (header pointers +0x10 and +0x48).
void wire(DropoffHunter& d) {
  const float** tp = &g_fakes->matrix;
  std::memcpy(d._component + 0x10, &tp, 8);
  void* c = g_fakes->cache;
  std::memcpy(d._component + 0x48, &c, 8);
}

struct TestHost final : DropoffHost {
  void transform(float out[4][4]) override { std::memcpy(out, g_host->m, 64); }
  bool suspended() override {
    g_host->calls.push_back('S');
    return g_host->suspended;
  }
  bool swinging() override {
    g_host->calls.push_back('A');
    return g_host->swinging;
  }
  Vec3 velocity() override {
    g_host->calls.push_back('V');
    return g_host->vel;
  }
};

void patch_calls() {
  patch_call(0xf0b285, (void*)&stub_void);  // collision params init
  patch_call(0xf0b2b0, (void*)&stub_zero);  // hero collision object
  patch_call(0xf0b2c0, (void*)&stub_void);  // exclude it
  patch_call(0xf0b2cc, (void*)&stub_void);
  patch_call(0xf0b662, (void*)&stub_void);  // params release
  patch_call(0xf0b4a7, (void*)&s_sweep);
  patch_call(0xf0b5a7, (void*)&s_sweep);
  patch_call(0xf0b62d, (void*)&s_ray);
  patch_call(0xf0c787, (void*)&s_ready);
  patch_call(0xf0c921, (void*)&s_ready);
  patch_call(0xf0c7dd, (void*)&s_result);
  patch_call(0xf0c938, (void*)&s_result);
  patch_call(0xf0c7f1, (void*)&s_hitpos);
  patch_call(0xf0c96d, (void*)&s_hitpos);
  patch_call(0xf0bb86, (void*)&s_actor_pos);
  patch_call(0xf0a991, (void*)&s_pointer_cache);
}

using Fn = MSABI void (*)(void*);
using High = MSABI Vec3* (*)(void*, Vec3*, float, float);
using Near = MSABI bool (*)(void*, const Vec3*, Vec3*, bool);
using Edge = MSABI bool (*)(void*, float*, float*, float, float);

// ---- Random states ------------------------------------------------------------------------------------

float rfloat(Rng& r, float lo, float hi) {
  if (r.chance(2)) return NAN;
  if (r.chance(3)) return 0.0f;
  return r.uni(lo, hi);
}

void random_matrix(Rng& r, float m[4][4]) {
  const float yaw = r.uni(-3.2f, 3.2f), tilt = r.chance(70) ? 0.0f : r.uni(-0.6f, 0.6f);
  const float c = std::cos(yaw), s = std::sin(yaw), ct = std::cos(tilt), st = std::sin(tilt);
  const float rows[3][3] = {{c, 0.0f, -s}, {s * st, ct, c * st}, {s * ct, -st, c * ct}};
  for (int i = 0; i < 3; i++) {
    for (int j = 0; j < 3; j++) m[i][j] = rows[i][j];
    m[i][3] = 0.0f;
  }
  m[3][0] = r.uni(-2000.0f, 2000.0f), m[3][1] = r.uni(-5.0f, 300.0f), m[3][2] = r.uni(-2000.0f, 2000.0f);
  m[3][3] = 1.0f;
}

void random_state(Rng& r, DropoffHunter& d, int maxCount) {
  for (int i = 0; i < kMaxProbes; i++) {
    for (Vec3* v : {&d.start[i], &d.issuedStart[i], &d.point[i]})
      *v = r.chance(15) ? Vec3{0.0f, 0.0f, 0.0f} : Vec3{r.uni(-30, 30), r.uni(-20, 60), r.uni(-30, 30)};
    d.handle[i] = r.chance(10) ? kNoProbe : uint32_t(r.next() & 0x7f0fff);
  }
  d.aheadHandle = r.chance(10) ? kNoProbe : uint32_t(r.next() & 0x7f0fff);
  const float x = rfloat(r, -1, 1), z = rfloat(r, -1, 1);
  d.dir = {x, 0.0f, z};
  d.dirRequest = {rfloat(r, -1, 1), r.uni(-1, 1), rfloat(r, -1, 1)};
  if (r.chance(10)) d.dirRequest.x = d.dirRequest.z = 0.005f;
  d.dirRequestOn = r.chance(40) ? uint32_t(r.next() % 3 + 1) : 0;
  d.dropDist = r.uni(-1, 20), d.dropHeight = r.uni(-1, 20);
  const float defaults[4] = {18.0f, 2.0f, 25.0f, 0.1f};
  for (int i = 0; i < 4; i++) {
    d.paramOverride[i] = r.chance(75) ? std::bit_cast<float>(0x7149f2ca) : r.uni(0.0f, 2.0f * defaults[i]);
    if (r.chance(2)) d.paramOverride[i] = NAN;
    d.param[i] = r.uni(0.0f, 40.0f);
    d.issuedParam[i] = r.uni(0.0f, 40.0f);
  }
  d.countOverride = r.chance(60) ? 0 : int32_t(r.next() % (maxCount + 3)) - 2;
  d.count = int32_t(r.next() % (maxCount + 1));
  d.issuedCount = int32_t(r.next() % (maxCount + 1));
  d.aheadDist = r.chance(20) ? 100.0f : r.uni(-1.0f, 25.0f);
  d.dirOverride = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  d.dirOverrideOn = r.chance(10);
}

void random_host(Rng& r, HostValues& h) {
  random_matrix(r, h.m);
  const int k = int(r.next() % 6);
  h.vel = k == 0   ? Vec3{0.0f, r.uni(-20, 20), 0.0f}
          : k == 1 ? Vec3{r.uni(-0.07f, 0.07f), r.uni(-1, 1), r.uni(-0.07f, 0.07f)}
          : k == 2 ? Vec3{rfloat(r, -30, 30), 0.0f, rfloat(r, -30, 30)}
                   : Vec3{r.uni(-30, 30), r.uni(-30, 30), r.uni(-30, 30)};
  h.suspended = r.chance(8);
  h.swinging = r.chance(50);
  h.moverFlag = uint8_t(r.chance(50));
}

// ---- Comparison ---------------------------------------------------------------------------------------

void compare_state(ts::Checker& k, const DropoffHunter& a, const DropoffHunter& b, const char* what, uint64_t i) {
  k.eq_bytes(span_of(reinterpret_cast<const uint8_t*>(&b) + 0x50, sizeof b - 0x50),
             span_of(reinterpret_cast<const uint8_t*>(&a) + 0x50, sizeof a - 0x50), what, i);
}

void compare_ops(ts::Checker& k, const std::vector<Op>& a, const std::vector<Op>& b, const char* what, uint64_t i) {
  k.eq_u32(uint32_t(b.size()), uint32_t(a.size()), what, i);
  static int shown = 0;
  for (size_t j = 0; j < a.size() && j < b.size(); j++) {
    k.eq_u32(uint32_t(b[j].kind), uint32_t(a[j].kind), what, i);
    k.eq_u32(b[j].h, a[j].h, what, i);
    k.eq_bytes(span_of(b[j].v, sizeof b[j].v), span_of(a[j].v, sizeof a[j].v), what, i);
    if (std::getenv("DROPOFF_DEBUG") && shown < 6 && std::memcmp(a[j].v, b[j].v, sizeof a[j].v)) {
      shown++;
      std::printf("case %llu op %zu %c: orig", (unsigned long long)i, j, a[j].kind);
      for (float f : a[j].v) std::printf(" %a", f);
      std::printf("\n   port");
      for (float f : b[j].v) std::printf(" %a", f);
      std::printf("\n");
    }
  }
}

struct Stats {
  uint64_t issues = 0, suspended = 0, velDir = 0, requestDir = 0, overrideDir = 0, sweeps = 0, rays = 0,
           collects = 0, notReady = 0, drops = 0, dropsNoFloor = 0, highs = 0, highFound = 0, nears = 0,
           nearFound = 0, activates = 0, edges = 0, edgeFound = 0;
};

struct Runner {
  Fn o_issue = (Fn)RVA(0xf0af60), o_collect = (Fn)RVA(0xf0c700), o_activate = (Fn)RVA(0xf0a980);
  High o_high = (High)RVA(0xf0bb50);
  Near o_near = (Near)RVA(0xf0b700);
  Edge o_edge = (Edge)RVA(0xf0bdd0);
  std::unique_ptr<DropoffHunter> a = std::make_unique<DropoffHunter>(), b = std::make_unique<DropoffHunter>();
  TestProbes pa, pb;
  HostValues ha, hb;
  TestHost host;
  Stats st;

  void activate(ts::Checker& k, const DropoffHunter& in, const float m[4][4], uint64_t i) {
    *a = in, *b = in;
    wire(*a);
    std::memcpy(ha.m, m, 64);
    g_fakes->matrix = &ha.m[0][0];
    std::memset(g_fakes->cache + 0xe8, 0, 8);
    o_activate(a.get());
    activate_dropoff(*b, m);
    compare_state(k, *a, *b, "activate state", i);
    void* linked;
    std::memcpy(&linked, g_fakes->cache + 0xe8, 8);
    k.eq_u32(1, linked == a.get(), "activate links cache +0xe8", i);
    st.activates++;
  }

  void issue(ts::Checker& k, const DropoffHunter& in, const HostValues& hv, uint32_t seed, uint64_t i) {
    *a = in, *b = in;
    wire(*a);
    ha = hv, hb = hv;
    ha.calls.clear(), hb.calls.clear();
    g_fakes->matrix = &ha.m[0][0];
    g_fakes->mover.body[0xf10 - 8] = hv.moverFlag;
    pa = TestProbes{}, pb = TestProbes{};
    pa.seed = pb.seed = seed;
    g_probes = &pa, g_host = &ha;
    o_issue(a.get());
    g_probes = &pb, g_host = &hb;
    issue_probes(*b, host, pb);
    compare_state(k, *a, *b, "issue state", i);
    compare_ops(k, pa.ops, pb.ops, "issue probes", i);
    k.eq_bytes(span_of(hb.calls.data(), hb.calls.size()), span_of(ha.calls.data(), ha.calls.size()), "issue host calls", i);
    st.issues++;
    st.suspended += hv.suspended;
    for (auto& o : pa.ops) st.sweeps += o.kind == 's', st.rays += o.kind == 'r';
    if (!hv.suspended) {
      const bool velDir = hv.vel.z * hv.vel.z + hv.vel.x * hv.vel.x > 0.01f;
      st.velDir += velDir;
      st.requestDir += !velDir && in.dirRequestOn && !a->dirRequestOn;
      st.overrideDir += in.dirOverrideOn != 0;
    }
  }

  // Hits land on the segments of the last issue (when `segs`), else around `center`.
  void collect(ts::Checker& k, const DropoffHunter& in, const float m[4][4], uint32_t seed, int readyPct, int hitPct,
               const float center[3], bool segs, uint64_t i) {
    *a = in, *b = in;
    wire(*a);
    std::memcpy(ha.m, m, 64);
    g_fakes->matrix = &ha.m[0][0];
    auto issued = std::move(pb.segs);
    pa = TestProbes{}, pb = TestProbes{};
    if (segs) pa.segs = issued, pb.segs = issued;
    pa.seed = pb.seed = seed;
    pa.readyPct = pb.readyPct = readyPct;
    pa.hitPct = pb.hitPct = hitPct;
    std::memcpy(pa.center, center, 12);
    std::memcpy(pb.center, center, 12);
    g_probes = &pa;
    o_collect(a.get());
    g_probes = &pb;
    collect_probes(*b, m, pb);
    compare_state(k, *a, *b, "collect state", i);
    compare_ops(k, pa.ops, pb.ops, "collect reads", i);
    st.collects++;
    st.notReady += pa.ops.size() == 1;
    st.drops += a->dropDist >= 0.0f;
    st.dropsNoFloor += a->dropHeight == 1000000.0f;
  }

  void queries(ts::Checker& k, const DropoffHunter& in, const Vec3& hero, const Vec3& q, float maxDist, float minSq,
               uint64_t i) {
    *a = in;
    wire(*a);
    g_heroPos = hero;
    Vec3 oa{1, 2, 3}, ob{4, 5, 6};
    o_high(a.get(), &oa, maxDist, minSq);
    ob = highest_point(in, hero, maxDist, minSq);
    k.eq_bytes(span_of(&ob, 12), span_of(&oa, 12), "highest point", i);
    st.highs++;
    st.highFound += oa.x != 0.0f || oa.y != 0.0f || oa.z != 0.0f;
    Vec3 na{7, 8, 9}, nb{7, 8, 9};
    const bool fa = o_near(a.get(), &q, &na, true);
    const bool fb = nearest_point(in, q, &nb);
    k.eq_u32(fb, fa, "nearest point found", i);
    k.eq_bytes(span_of(&nb, 12), span_of(&na, 12), "nearest point", i);
    st.nears++;
    st.nearFound += fa;
  }

  // 0xf0bdd0 reads the actor matrix through comp +0x10.
  void edge(ts::Checker& k, const DropoffHunter& in, const Vec3& hero, float maxDist, float minHeight, uint64_t i) {
    *a = in;
    wire(*a);
    float m[4][4] = {{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {hero.x, hero.y, hero.z, 1}};
    g_fakes->matrix = &m[0][0];
    float da = 11.0f, ha = 12.0f, db = 11.0f, hb = 12.0f;
    const bool ea = o_edge(a.get(), &da, &ha, maxDist, minHeight);
    const bool eb = drop_edge(in, hero, maxDist, minHeight, &db, &hb);
    k.eq_u32(eb, ea, "drop edge found", i);
    k.eq_bytes(span_of(&db, 4), span_of(&da, 4), "drop edge distance", i);
    k.eq_bytes(span_of(&hb, 4), span_of(&ha, 4), "drop edge height", i);
    st.edges++;
    st.edgeFound += ea;
  }
};

void print_stats(const std::string& s, const Stats& t) {
  std::printf("%s coverage: %llu activations, %llu issues (%llu suspended, %llu velocity dir, %llu requested dir, %llu override dir; "
              "%llu sweeps, %llu rays), %llu collects (%llu forward sweep not ready, %llu drop-offs, %llu without floor), "
              "%llu highest-point queries (%llu found), %llu nearest-point queries (%llu found), %llu drop-edge queries (%llu found)\n",
              s.c_str(), (unsigned long long)t.activates, (unsigned long long)t.issues, (unsigned long long)t.suspended, (unsigned long long)t.velDir,
              (unsigned long long)t.requestDir, (unsigned long long)t.overrideDir, (unsigned long long)t.sweeps,
              (unsigned long long)t.rays, (unsigned long long)t.collects, (unsigned long long)t.notReady,
              (unsigned long long)t.drops, (unsigned long long)t.dropsNoFloor, (unsigned long long)t.highs,
              (unsigned long long)t.highFound, (unsigned long long)t.nears, (unsigned long long)t.nearFound,
              (unsigned long long)t.edges, (unsigned long long)t.edgeFound);
}

int test_random(Runner& run) {
  ts::Checker k{"random"};
  run.st = Stats{};
  Rng r(77);
  auto d = std::make_unique<DropoffHunter>();
  for (uint64_t i = 0; i < 200000; i++) {
    std::memset(d.get(), 0, sizeof *d);
    random_state(r, *d, kMaxProbes);
    HostValues hv;
    random_host(r, hv);
    run.activate(k, *d, hv.m, i);
    run.issue(k, *d, hv, uint32_t(r.next()), i);
    DropoffHunter issued = *run.b;
    snapshot_starts(issued);
    const float center[3] = {hv.m[3][0], hv.m[3][1] - r.uni(-2.0f, 12.0f), hv.m[3][2]};
    run.collect(k, issued, hv.m, uint32_t(r.next()), r.chance(20) ? 100 : int(r.next() % 101),
                r.chance(20) ? 100 : int(r.next() % 101), center, true, i);
    DropoffHunter q = *run.b;
    if (r.chance(30)) {
      q = *d;
      for (Vec3& p : q.point)
        if (p.x != 0.0f || p.y != 0.0f || p.z != 0.0f) p = {p.x + hv.m[3][0], p.y + hv.m[3][1], p.z + hv.m[3][2]};
    }
    if (q.issuedCount < 0) q.issuedCount = 0;
    const Vec3 hero = {hv.m[3][0] + r.uni(-3, 3), hv.m[3][1], hv.m[3][2] + r.uni(-3, 3)};
    const Vec3 a = r.chance(50) ? hero : Vec3{r.uni(-30, 30), r.uni(-20, 60), r.uni(-30, 30)};
    const float maxDist = r.chance(50) ? (r.chance(50) ? 16.0f : 8.0f) : r.uni(0.0f, 30.0f);
    const float minSq = r.chance(60) ? 0.0f : r.uni(0.0f, 100.0f);
    run.queries(k, q, hero, a, maxDist, minSq, i);
    // Drop-offs near the hero, as the sprint mount asks (2, 0.5), and arbitrary limits.
    DropoffHunter e = q;
    if (r.chance(70)) {
      e.dropStart = {hero.x + rfloat(r, -6, 6), rfloat(r, -5, 5), hero.z + rfloat(r, -6, 6)};
      e.ref = {hero.x + rfloat(r, -3, 3), rfloat(r, -5, 5), hero.z + rfloat(r, -3, 3)};
      e.aheadDist = r.chance(20) ? 100.0f : rfloat(r, 0, 8);
      e.dropHeight = r.chance(20) ? -1.0f : r.chance(10) ? 1000000.0f : rfloat(r, -1, 4);
    }
    const bool game = r.chance(50);
    run.edge(k, e, hero, game ? 2.0f : rfloat(r, 0, 5), game ? 0.5f : rfloat(r, -1, 2), i);
  }
  print_stats("random", run.st);
  return k.report();
}

std::vector<std::string> sessions(const std::string& rec_dir, const std::string& testset_file) {
  const char* env = std::getenv("DROPOFF_SESSIONS");
  if (!env) return ts::testset(rec_dir, testset_file);
  std::vector<std::string> out;
  std::string s = env;
  for (size_t p = 0; p <= s.size();) {
    size_t q = s.find(',', p);
    if (q == std::string::npos) q = s.size();
    if (q > p) out.push_back(rec_dir + "/" + s.substr(p, q - p));
    p = q + 1;
  }
  return out;
}

// Recorded component states as inputs (issue and collect pre states), host values varied.
int test_recorded(Runner& run, const ts::Recording& rec, const std::string& s) {
  ts::Checker k{s + " oracle"};
  run.st = Stats{};
  Rng r(s.size() * 131 + 7);
  auto d = std::make_unique<DropoffHunter>();
  uint64_t i = 0;
  for (const char* hook : {"dh_issue", "dh_collect"}) {
    for (auto& c : rec.calls(hook)) {
      std::memcpy(d.get(), c.pre_dump("st").data(), sizeof *d);
      HostValues hv;
      random_host(r, hv);
      std::memcpy(hv.m, c.pre_dump("m").data(), 64);
      if (i % 3 == 0) hv.suspended = false;
      run.issue(k, *d, hv, uint32_t(r.next()), c.frame);
      const float center[3] = {hv.m[3][0], hv.m[3][1] - r.uni(-2.0f, 12.0f), hv.m[3][2]};
      run.collect(k, *d, hv.m, uint32_t(r.next()), r.chance(30) ? 100 : int(r.next() % 101), int(r.next() % 101),
                  center, false, c.frame);
      const Vec3 hero = {hv.m[3][0], hv.m[3][1], hv.m[3][2]};
      run.queries(k, *d, hero, hero, i % 2 ? 16.0f : 8.0f, 0.0f, c.frame);
      run.edge(k, *d, hero, 2.0f, 0.5f, c.frame);
      i++;
    }
  }
  print_stats(s, run.st);
  return k.report();
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) {
    std::fprintf(stderr, "usage: %s <recordings dir> <testset file>\n", argv[0]);
    return 2;
  }
  load_images();
  patch_calls();
  thread_setup();
  Fakes fakes;
  g_fakes = &fakes;
  Runner run;
  int rc = test_random(run);
  for (auto& dir : sessions(argv[1], argv[2])) {
    ts::Recording rec = ts::Recording::load(dir);
    std::string s = dir.substr(dir.rfind('/') + 1);
    if (!rec.hook_by_name("dh_issue")) {
      std::printf("%s: no dropoff hooks\n", s.c_str());
      rc = 1;
      continue;
    }
    rc |= test_recorded(run, rec, s);
  }
  return rc;
}
