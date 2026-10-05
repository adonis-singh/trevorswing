// Oracle test of port/anim/warp.cpp: runs the original graph warp request 0x28c7f70 (with 0x28cbf10 and
// 0x28cdf70) from Spider-Man2.exe (mapped at 0x140000000) with the math leaves real (RotateVector, QuatToAxisAngle,
// QuatToMatrix, 0x8a2460, AngleBetweenUnnorm, Normalize, RotateAxisAngle, QuatFromAxisAngle) and the graph calls
// patched (0x3967b0, State_Dt, Handle_Get, EntityRegistry_Lookup, 0x28ccbe0, 0x28cbe50, 0x28cba80) to stubs
// answering from random cases; the port answers from the same cases. Compared: the displacement, facing and
// speed-ratio bits, the return value and the root-motion calls with their times. Cases where the engine reads
// unwritten stack (anim_warp.h) check, inside the time window, that the port throws, and outside it everything but
// the return value, which the stack decides (the port's is false). Needs the game files.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/anim_warp.h"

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
  // A translation: none, along up, tiny, or anywhere.
  Vec3 move(const Vec3& up) {
    switch (next() % 8) {
      case 0: return {0, 0, 0};
      case 1: return up * uni(-2, 2);
      case 2: return unit() * uni(0, 0.02f);
      default: return unit() * uni(0, 3);
    }
  }
};

struct Case {
  Mat4 actor, xform;
  Vec3 scale;
  bool hasXform, hasClip, hold, wantRatio;
  float dt;
  anim::ClipClock clip;
  launch::RootDelta roots[2], toEnd, frame;
  Quat pose;
  anim::WarpRequest req;
};

struct Call {
  int kind;  // 0 ClipMotion, 1 MotionToEnd
  uint32_t t0, t1;
  bool operator==(const Call&) const = default;
};

constexpr uint32_t kHandle = 0x5a17c3e1;
Case g_c;
std::vector<Call> g_exeCalls;
int g_root;
alignas(16) uint8_t g_graph[0x800];
alignas(16) uint8_t g_actorObj[0x40];
alignas(16) uint8_t g_xform[0x80];
alignas(16) uint8_t g_inst[0x800];

uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }

void put(uint8_t* out, const launch::RootDelta& d) {
  std::memcpy(out + 4, &d.q, 16);
  std::memcpy(out + 0x14, &d.t, 12);
}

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
  put(out, g_c.toEnd);
  return out;
}
MSABI void* s_clipMotion(void*, uint32_t h, uint8_t* out, float t0, float t1) {
  if (h != kHandle) std::abort();
  g_exeCalls.push_back({0, bits(t0), bits(t1)});
  put(out, g_c.roots[g_root++]);
  return out;
}
MSABI void* s_unused(void*, void* out) { return out; }

struct World final : anim::WarpWorld {
  std::vector<Call> calls;
  int root = 0;
  Mat4 identity;
  Mat4 ActorMatrix() override { return g_c.actor; }
  Mat4 ActorTransform() override { return g_c.hasXform ? g_c.xform : identity; }
  float Dt() override { return g_c.dt; }
  const anim::ClipClock* Clip() override { return g_c.hasClip ? &g_c.clip : nullptr; }
  bool RootHold() override { return g_c.hold; }
  Quat ClipRoot(float, float) override { std::abort(); }
  Quat RootToEnd() override { std::abort(); }
  Quat FrameRoot() override { std::abort(); }
  Vec3 ActorScale() override { return g_c.hasXform ? g_c.scale : Vec3{1, 1, 1}; }
  launch::RootDelta ClipMotion(float t0, float t1) override {
    calls.push_back({0, bits(t0), bits(t1)});
    return g_c.roots[root++];
  }
  launch::RootDelta MotionToEnd() override {
    calls.push_back({1, 0, 0});
    return g_c.toEnd;
  }
  launch::RootDelta FrameMotion() override { return g_c.frame; }
  Quat ClipPose() override { return g_c.pose; }
};

void install() {
  struct P {
    uint64_t callee;
    void* stub;
    int f7f70, fbf10;
  } ps[] = {{0x3967b0, (void*)&s_actor, 1, 0},     {0x29ba820, (void*)&s_dt, 4, 0},
            {0x28d2480, (void*)&s_handle, 4, 2},   {0x28b6720, (void*)&s_lookup, 3, 1},
            {0x28ccbe0, (void*)&s_toEnd, 1, 0},    {0x28cbe50, (void*)&s_clipMotion, 1, 1},
            {0x28cba80, (void*)&s_unused, 1, 0}};
  for (const P& p : ps) {
    int a = patch_calls(0x28c7f70, 0x28c8f28, p.callee, p.stub);
    int b = patch_calls(0x28cbf10, 0x28cbfed, p.callee, p.stub);
    if (a != p.f7f70 || b != p.fbf10) {
      std::fprintf(stderr, "callee %llx: %d/%d sites, expected %d/%d\n", (unsigned long long)p.callee, a, b,
                   p.f7f70, p.fbf10);
      std::abort();
    }
  }
}

void make(Rng& r) {
  Case& c = g_c;
  c.actor = r.rot();
  c.hasXform = r.chance(80);
  c.xform = r.chance(50) ? c.actor : r.rot();
  c.scale = r.chance(50) ? Vec3{1, 1, 1} : Vec3{r.uni(0.5f, 2), r.uni(0.5f, 2), r.uni(0.5f, 2)};
  c.hasClip = r.chance(85);
  c.hold = r.chance(40);
  c.wantRatio = r.chance(70);
  c.dt = r.chance(5) ? 0.0f : r.uni(0.005f, 0.05f);
  float len = r.chance(5) ? 0.0f : r.uni(0.1f, 3.0f);
  c.clip.duration = len;
  c.clip.prevPhase = r.chance(10) ? 0.0f : r.uni(0, 1);
  c.clip.phase = r.chance(80) ? fminf(1.0f, c.clip.prevPhase + r.uni(0, 0.05f)) : r.uni(0, 1);
  const Vec3 up{c.actor.r[1].x, c.actor.r[1].y, c.actor.r[1].z};
  const Vec3 at{c.actor.r[3].x, c.actor.r[3].y, c.actor.r[3].z};
  for (launch::RootDelta& d : c.roots) d = {r.quat(), r.move(up)};
  c.toEnd = {r.quat(), r.move(up)};
  c.frame = {r.quat(), r.move(up) * 0.05f};
  c.pose = r.quat();
  anim::WarpRequest& q = c.req;
  q.pos = at + r.move(up) * (r.chance(50) ? 1.0f : 4.0f);
  switch (r.next() % 10) {
    case 0: q.dir = up; break;
    case 1: q.dir = {0, 0, 0}; break;
    case 2: q.dir = {up.x * -2.0f, up.y * -2.0f, up.z * -2.0f}; break;
    default: q.dir = r.unit() * r.uni(0.2f, 3.0f);
  }
  const float unset = 1e30f;
  q.from = r.chance(50) ? Vec3{unset, unset, unset} : at + r.move(up);
  if (r.chance(3)) q.from.x = __builtin_bit_cast(float, 0x7fc00000u);
  q.forward = r.chance(50) ? Vec3{unset, unset, unset} : r.unit();
  q.hRate = r.chance(50) ? 1.0f : r.uni(0, 20);
  q.vRate = r.chance(50) ? 1.0f : r.uni(0, 20);
  q.maxSpeed = r.chance(50) ? 100000.0f : r.uni(0, 10);
  q.maxTurn = r.chance(50) ? 100000.0f : r.uni(0, 12);
  q.t0 = r.chance(50) ? 0.0f : r.time(len);
  q.t1 = r.time(len);
  q.flip = uint8_t(r.chance(50));
  q.keepDir = uint8_t(r.chance(30));
  q.afterWindow = uint8_t(r.chance(50));
  q.scaled = uint8_t(r.chance(50));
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
  const Vec3 one{1, 1, 1};
  std::memcpy((void*)RVA(0x837c650), &one, sizeof one);
  using Fn = MSABI uint8_t (*)(void*, Vec3*, Vec3*, float*, const anim::WarpRequest*);
  Fn exe = (Fn)RVA(0x28c7f70);
  Rng r(seed);
  long bad = 0, unwritten = 0, inWindow = 0, held = 0, after = 0, trueRet = 0, ratioSet = 0;
  for (long i = 0; i < n && bad < 10; ++i) {
    make(r);
    const Case& c = g_c;
    const float len = c.hasClip ? c.clip.duration : 0.0f;
    const bool fromPrev = !(c.req.t1 >= len) || !c.hold;
    const float t1 = c.req.t1 > 0.0f ? c.req.t1 : c.clip.duration;
    const bool stack = fromPrev && c.hasClip && c.clip.duration * c.clip.prevPhase > t1;
    const float tNow = c.hasClip ? c.clip.duration * c.clip.phase : 0.0f;
    unwritten += stack;
    if (stack && tNow >= c.req.t0 && !(tNow >= c.req.t1)) {
      bool threw = false;
      try {
        Vec3 d, f;
        anim::RequestWarp(c.req, &d, &f, nullptr, w);
      } catch (const std::logic_error&) {
        threw = true;
      }
      w.calls.clear();
      w.root = 0;
      if (!threw) {
        ++bad;
        std::printf("case %ld: unwritten remaining root motion in the window, the port did not throw\n", i);
      }
      continue;
    }
    void* actorObj = g_actorObj;
    std::memcpy(g_graph + 0x10, &actorObj, 8);
    void* xf = c.hasXform ? g_xform : nullptr;
    std::memcpy(g_actorObj, &xf, 8);
    std::memcpy(g_xform, &c.xform, sizeof c.xform);
    std::memcpy(g_xform + 0x70, &c.scale, 12);
    g_graph[0x48] = (uint8_t(r.next()) & ~2) | (c.hold ? 2 : 0);
    std::memcpy(g_graph + 0x53c, &c.frame.q, 16);
    std::memcpy(g_graph + 0x54c, &c.frame.t, 12);
    std::memcpy(g_graph + 0x5b4, &c.pose, 16);
    std::memcpy(g_inst + 0x3f0, &c.clip.prevPhase, 4);
    std::memcpy(g_inst + 0x3f4, &c.clip.phase, 4);
    std::memcpy(g_inst + 0x400, &c.clip.duration, 4);

    const float sentinel = __builtin_bit_cast(float, 0x7f8badc0u);
    g_exeCalls.clear();
    g_root = 0;
    Vec3 de{}, fe{};
    float ke = sentinel;
    const bool re = exe(g_graph, &de, &fe, c.wantRatio ? &ke : nullptr, &c.req) != 0;
    w.calls.clear();
    w.root = 0;
    Vec3 dp{}, fp{};
    float kp = sentinel;
    const bool rp = anim::RequestWarp(c.req, &dp, &fp, c.wantRatio ? &kp : nullptr, w);

    const float t = c.hasClip ? c.clip.duration * c.clip.phase : 0.0f;
    inWindow += t >= c.req.t0 && !(t >= c.req.t1);
    held += !fromPrev;
    after += g_exeCalls.size() == 2;
    trueRet += re;
    ratioSet += bits(ke) != bits(sentinel);
    auto same = [](const Vec3& a, const Vec3& b) {
      return bits(a.x) == bits(b.x) && bits(a.y) == bits(b.y) && bits(a.z) == bits(b.z);
    };
    if (same(de, dp) && same(fe, fp) && bits(ke) == bits(kp) && (stack ? !rp : re == rp) && g_exeCalls == w.calls)
      continue;
    ++bad;
    std::printf("case %ld: disp exe %08x %08x %08x port %08x %08x %08x  facing exe %08x %08x %08x port %08x %08x "
                "%08x  ratio %08x/%08x  ret %d/%d  calls %zu/%zu  t0 %g t1 %g clip %d (%g %g %g) flags %d%d%d%d\n",
                i, bits(de.x), bits(de.y), bits(de.z), bits(dp.x), bits(dp.y), bits(dp.z), bits(fe.x), bits(fe.y),
                bits(fe.z), bits(fp.x), bits(fp.y), bits(fp.z), bits(ke), bits(kp), re, rp, g_exeCalls.size(),
                w.calls.size(), c.req.t0, c.req.t1, c.hasClip, c.clip.prevPhase, c.clip.phase, c.clip.duration,
                c.req.flip, c.req.keepDir, c.req.afterWindow, c.req.scaled);
  }
  std::printf("%ld cases (%ld in the time window, %ld root to end, %ld after the window, %ld with unwritten stack, "
              "%ld true, %ld speed ratios), %ld mismatches\n",
              n, inWindow, held, after, unwritten, trueRet, ratioSet, bad);
  std::printf(bad ? "FAIL\n" : "PASS\n");
  return bad ? 1 : 0;
}
