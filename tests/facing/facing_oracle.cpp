// Oracle test of port/anim/facing.cpp: runs the original graph facing request 0x28c8f30 (with its helper 0x28cbf10)
// from Spider-Man2.exe (mapped at 0x140000000) with the math leaves real (RotateVector, QuatToAxisAngle,
// AngleBetweenUnnorm, Normalize, RotateAxisAngle, QuatFromAxisAngle) and the graph calls patched (0x3967b0,
// State_Dt, Handle_Get, EntityRegistry_Lookup, 0x28ccbe0, 0x28cbe50) to stubs answering from random cases; the
// port answers from the same cases. Compared: the facing bits, the return value and the root-motion calls with
// their times. Cases where the engine reads unwritten stack (anim_facing.h) compare only what does not depend on
// it. Then 0x28ccbe0 itself against anim::RootToEnd, its math real and its graph calls stubbed. Needs the game
// files.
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
#include "msm2/anim_facing.h"

using namespace msm2;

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
  Quat quat() {
    if (chance(8)) return {0, 0, 0, 1};
    float a = chance(15) ? uni(-0.002f, 0.002f) : uni(-3.2f, 3.2f);
    Vec3 u = unit();
    float s = std::sin(a * 0.5f);
    return {u.x * s, u.y * s, u.z * s, std::cos(a * 0.5f)};
  }
  Mat4 rot() {
    Quat q = quat();
    float x = q.x, y = q.y, z = q.z, w = q.w;
    Mat4 m;
    m.r[0] = {1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w), 0};
    m.r[1] = {2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w), 0};
    m.r[2] = {2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y), 0};
    m.r[3] = {uni(-50, 50), uni(-50, 50), uni(-50, 50), 1};
    return m;
  }
  float time(float len) {
    switch (next() % 12) {
      case 0: return 0.0f;
      case 1: return -uni(0, 1);
      case 2: return 1e30f;
      case 3: return len;
      case 4: return __builtin_bit_cast(float, 0x7fc00000u);
      default: return uni(0, len * 1.2f);
    }
  }
};

struct Case {
  Mat4 actor, xform;
  bool hasXform, hasClip, hold;
  float dt;
  anim::ClipClock clip;
  Quat roots[2], toEnd, frame;
  wallrun::FacingRequest req;
};

struct Call {
  int kind;  // 0 ClipRoot, 1 RootToEnd
  uint32_t t0, t1;
  bool operator==(const Call&) const = default;
};

constexpr uint32_t kHandle = 0x5a17c3e1;
Case g_c;
std::vector<Call> g_exeCalls;
int g_root;
alignas(16) uint8_t g_graph[0x800];
alignas(16) uint8_t g_actorObj[0x40];
alignas(16) uint8_t g_inst[0x800];

uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }

MSABI Mat4* s_actor(void*, Mat4* out) {
  *out = g_c.actor;
  return out;
}
MSABI float s_dt(void*) { return g_c.dt; }
MSABI uint32_t* s_handle(void*, uint32_t* out, int) {
  *out = kHandle;
  return out;
}
MSABI void* s_lookup(void*, uint32_t h) {
  if (h != kHandle) std::abort();
  return g_c.hasClip ? g_inst : nullptr;
}
MSABI void* s_toEnd(void*, uint8_t* out, char) {
  g_exeCalls.push_back({1, 0, 0});
  std::memcpy(out + 4, &g_c.toEnd, 16);
  return out;
}
MSABI void* s_clipRoot(void*, uint32_t h, uint8_t* out, float t0, float t1) {
  if (h != kHandle) std::abort();
  g_exeCalls.push_back({0, bits(t0), bits(t1)});
  std::memcpy(out + 4, &g_c.roots[g_root++], 16);
  return out;
}

// 0x28ccbe0's cache fill 0x28cbe50(graph, layer 0, graph+0x628, 0, 1e6).
launch::RootDelta g_clipRec;
int g_cacheFills;
MSABI void* s_clipCache(uint8_t* g, uint32_t h, uint8_t* out, float t0, float t1) {
  if (h != kHandle || out != g + 0x628 || bits(t0) != 0 || bits(t1) != 0x49742400) std::abort();
  ++g_cacheFills;
  std::memcpy(out + 4, &g_clipRec.q, 16);
  std::memcpy(out + 0x14, &g_clipRec.t, 12);
  return out;
}

struct World final : anim::FacingWorld {
  std::vector<Call> calls;
  int root = 0;
  Mat4 identity;
  Mat4 ActorMatrix() override { return g_c.actor; }
  Mat4 ActorTransform() override { return g_c.hasXform ? g_c.xform : identity; }
  float Dt() override { return g_c.dt; }
  const anim::ClipClock* Clip() override { return g_c.hasClip ? &g_c.clip : nullptr; }
  bool RootHold() override { return g_c.hold; }
  Quat ClipRoot(float t0, float t1) override {
    calls.push_back({0, bits(t0), bits(t1)});
    return g_c.roots[root++];
  }
  Quat RootToEnd() override {
    calls.push_back({1, 0, 0});
    return g_c.toEnd;
  }
  Quat FrameRoot() override { return g_c.frame; }
};

void install() {
  struct P {
    uint64_t callee;
    void* stub;
    int f8f30, fbf10;
  } ps[] = {{0x3967b0, (void*)&s_actor, 1, 0},    {0x29ba820, (void*)&s_dt, 1, 0},
            {0x28d2480, (void*)&s_handle, 4, 2},  {0x28b6720, (void*)&s_lookup, 3, 1},
            {0x28ccbe0, (void*)&s_toEnd, 1, 0},   {0x28cbe50, (void*)&s_clipRoot, 1, 1}};
  for (const P& p : ps) {
    int a = patch_calls(0x28c8f30, 0x28c95f1, p.callee, p.stub);
    int b = patch_calls(0x28cbf10, 0x28cbfed, p.callee, p.stub);
    if (a != p.f8f30 || b != p.fbf10) {
      std::fprintf(stderr, "callee %llx: %d/%d sites, expected %d/%d\n", (unsigned long long)p.callee, a, b,
                   p.f8f30, p.fbf10);
      std::abort();
    }
  }
  const int toEnd[] = {patch_calls(0x28ccbe0, 0x28ccfe3, 0x28d2480, (void*)&s_handle),
                       patch_calls(0x28ccbe0, 0x28ccfe3, 0x28b6720, (void*)&s_lookup),
                       patch_calls(0x28ccbe0, 0x28ccfe3, 0x28cbe50, (void*)&s_clipCache)};
  if (toEnd[0] != 2 || toEnd[1] != 1 || toEnd[2] != 1) {
    std::fprintf(stderr, "0x28ccbe0: %d/%d/%d sites, expected 2/1/1\n", toEnd[0], toEnd[1], toEnd[2]);
    std::abort();
  }
}

// 0x28ccbe0(graph, out, frame) against anim::RootToEnd: layer 0's clip record (cached at +0x628 under the
// instance id +0x6a0, or refilled), the pose record +0x5b0 and the frame step +0x53c/+0x54c random.
long CheckRootToEnd(Rng& r, long n, long* fills) {
  using Fn = MSABI void (*)(void*, uint8_t*, char);
  Fn exe = (Fn)RVA(0x28ccbe0);
  const launch::RootDelta identity{{0, 0, 0, 1}, {0, 0, 0}};
  auto delta = [&](float range) {
    return launch::RootDelta{r.quat(), {r.uni(-range, range), r.uni(-range, range), r.uni(-range, range)}};
  };
  long bad = 0;
  for (long i = 0; i < n && bad < 10; ++i) {
    g_c.hasClip = r.chance(90);
    g_clipRec = delta(8.0f);
    const launch::RootDelta pose = delta(8.0f), step = delta(0.5f);
    const bool frame = r.chance(70);
    const uint32_t id = r.chance(10) ? 0 : uint32_t(r.next());
    const bool cached = r.chance(60);
    std::memset(g_graph, 0, sizeof g_graph);
    std::memcpy(g_inst + 0x3c8, &id, 4);
    const uint32_t stored = cached ? (id ? id : 0xffffffffu) : id + 1;
    std::memcpy(g_graph + 0x6a0, &stored, 4);
    if (cached) {
      std::memcpy(g_graph + 0x62c, &g_clipRec.q, 16);
      std::memcpy(g_graph + 0x63c, &g_clipRec.t, 12);
    }
    std::memcpy(g_graph + 0x5b4, &pose.q, 16);
    std::memcpy(g_graph + 0x5c4, &pose.t, 12);
    std::memcpy(g_graph + 0x53c, &step.q, 16);
    std::memcpy(g_graph + 0x54c, &step.t, 12);
    alignas(16) uint8_t out[0x80];
    std::memset(out, 0xcd, sizeof out);
    const int before = g_cacheFills;
    exe(g_graph, out, char(frame));
    *fills += g_cacheFills - before;
    const launch::RootDelta p = anim::RootToEnd(g_c.hasClip ? g_clipRec : identity, pose, frame ? &step : nullptr);
    uint32_t e[7], q[7];
    std::memcpy(e, out + 4, 28);
    std::memcpy(q, &p.q, 16);
    std::memcpy(q + 4, &p.t, 12);
    if (std::memcmp(e, q, sizeof e) == 0) continue;
    ++bad;
    std::printf("root to end %ld: clip %d cached %d frame %d\n  exe ", i, g_c.hasClip, cached, frame);
    for (uint32_t v : e) std::printf(" %08x", v);
    std::printf("\n  port");
    for (uint32_t v : q) std::printf(" %08x", v);
    std::printf("\n");
  }
  return bad;
}

void make(Rng& r) {
  Case& c = g_c;
  c.actor = r.rot();
  c.hasXform = r.chance(80);
  c.xform = r.chance(50) ? c.actor : r.rot();
  c.hasClip = r.chance(85);
  c.hold = r.chance(40);
  c.dt = r.chance(5) ? 0.0f : r.uni(0.005f, 0.05f);
  float len = r.chance(5) ? 0.0f : r.uni(0.1f, 3.0f);
  c.clip.duration = len;
  c.clip.prevPhase = r.chance(10) ? 0.0f : r.uni(0, 1);
  c.clip.phase = r.chance(80) ? fminf(1.0f, c.clip.prevPhase + r.uni(0, 0.05f)) : r.uni(0, 1);
  for (Quat& q : c.roots) q = r.quat();
  c.toEnd = r.quat();
  c.frame = r.quat();
  wallrun::FacingRequest& q = c.req;
  const Vec3 up{c.actor.r[1].x, c.actor.r[1].y, c.actor.r[1].z};
  switch (r.next() % 10) {
    case 0: q.dir = up; break;
    case 1: q.dir = {0, 0, 0}; break;
    case 2: q.dir = {up.x * -2.0f, up.y * -2.0f, up.z * -2.0f}; break;
    default: q.dir = r.unit() * r.uni(0.2f, 3.0f);
  }
  q.max_rate = r.chance(50) ? 100000.0f : r.uni(0, 12);
  q.f10 = r.chance(50) ? 0.0f : r.time(len);
  q.f14 = r.time(len);
  q.f18 = uint8_t(r.chance(50));
  q.f19 = uint8_t(r.chance(30));
  q.f1a = uint8_t(r.chance(50));
}

}  // namespace

int main(int argc, char** argv) {
  long n = argc > 1 ? std::atol(argv[1]) : 1000000;
  uint64_t seed = argc > 2 ? std::strtoull(argv[2], nullptr, 0) : 1;
  load_images();
  thread_setup();
  install();
  World w;
  for (int i = 0; i < 4; ++i)
    for (int j = 0; j < 4; ++j) (&w.identity.r[i].x)[j] = i == j ? 1.0f : 0.0f;
  std::memcpy((void*)RVA(0xa019980), &w.identity, sizeof w.identity);
  using Fn = MSABI uint8_t (*)(void*, Vec3*, const wallrun::FacingRequest*);
  Fn exe = (Fn)RVA(0x28c8f30);
  Rng r(seed);
  long bad = 0, unwritten = 0, turned = 0, inWindow = 0, held = 0, trueRet = 0;
  for (long i = 0; i < n && bad < 10; ++i) {
    make(r);
    const Case& c = g_c;
    void* actorObj = g_actorObj;
    std::memcpy(g_graph + 0x10, &actorObj, 8);
    const Mat4* xf = c.hasXform ? &c.xform : nullptr;
    std::memcpy(g_actorObj, &xf, 8);
    g_graph[0x48] = (uint8_t(r.next()) & ~2) | (c.hold ? 2 : 0);
    std::memcpy(g_graph + 0x53c, &c.frame, 16);
    std::memcpy(g_inst + 0x3f0, &c.clip.prevPhase, 4);
    std::memcpy(g_inst + 0x3f4, &c.clip.phase, 4);
    std::memcpy(g_inst + 0x400, &c.clip.duration, 4);

    g_exeCalls.clear();
    g_root = 0;
    Vec3 fe{};
    const bool re = exe(g_graph, &fe, &c.req) != 0;
    w.calls.clear();
    w.root = 0;
    Vec3 fp{};
    const bool rp = anim::RequestFacing(c.req, &fp, w);

    const float len = c.hasClip ? c.clip.duration : 0.0f;
    const float t = c.hasClip ? c.clip.duration * c.clip.phase : 0.0f;
    const bool fromPrev = !(c.req.f14 >= len) || !c.hold;
    const float t1 = !(c.req.f14 > 0.0f) ? c.clip.duration : c.req.f14;
    const bool garbage = fromPrev && c.hasClip && t1 < c.clip.duration * c.clip.prevPhase;
    const bool window = t >= c.req.f10 && !(t >= c.req.f14);
    unwritten += garbage;
    inWindow += window;
    held += !fromPrev;
    trueRet += re;
    turned += bits(fe.x) != bits(c.actor.r[2].x) || bits(fe.y) != bits(c.actor.r[2].y);
    const bool facingOk = (garbage && window) ||
                          (bits(fe.x) == bits(fp.x) && bits(fe.y) == bits(fp.y) && bits(fe.z) == bits(fp.z));
    const bool retOk = garbage || re == rp;
    if (facingOk && retOk && g_exeCalls == w.calls) continue;
    ++bad;
    std::printf("case %ld: facing exe %08x %08x %08x port %08x %08x %08x  ret %d/%d  calls %zu/%zu  garbage %d "
                "window %d held %d f18 %d f19 %d f1a %d f10 %g f14 %g clip %d (%g %g %g)\n",
                i, bits(fe.x), bits(fe.y), bits(fe.z), bits(fp.x), bits(fp.y), bits(fp.z), re, rp,
                g_exeCalls.size(), w.calls.size(), garbage, window, !fromPrev, c.req.f18, c.req.f19, c.req.f1a,
                c.req.f10, c.req.f14, c.hasClip, c.clip.prevPhase, c.clip.phase, c.clip.duration);
  }
  std::printf("%ld cases (%ld in the time window, %ld root to end, %ld with unwritten stack, %ld turned, %ld true), "
              "%ld mismatches\n",
              n, inWindow, held, unwritten, turned, trueRet, bad);
  long fills = 0;
  const long badEnd = CheckRootToEnd(r, n, &fills);
  std::printf("%ld root-to-end cases (%ld cache fills), %ld mismatches\n", n, fills, badEnd);
  bad += badEnd;
  std::printf(bad ? "FAIL\n" : "PASS\n");
  return bad ? 1 : 0;
}
