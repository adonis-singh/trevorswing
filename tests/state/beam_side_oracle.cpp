// Oracle test of the perch side exits (port/state/beam.cpp BeamSideExit, port/state/jump_down.cpp): BeamIdle's and
// BeamMove's side exit 0x1204be0 (with the TM stick gate 0x1138380 and TM_Bit802_6 0x1138aa0 native in the exe) and
// the TM exits BeamIdle takes when the stick points off the side, vf99 0x1113e10 (TransitionJumpDownFromLedge along
// the stick) and vf104 0x1114df0 (the free-run launch on the perched entity). The exe runs on a fake Local, LedgeRef,
// TM (its vtable's +0x320 / +0x330 / +0x348 are stubs), cache and tracker; its engine calls (0x144ec00,
// EntityHandle_Resolve 0x34d2d20, the component lookups 0x29bea20 / Actor_FindComponent 0x29bd860) go to stubs that
// answer and append to a call log, and the port's envs append the same records. Per case: random stick, forward,
// sides, TM bits and times, tracker charge, global 0x99c181c and answers; results and logs must match. Needs the game
// files.
//
//   state_beam_side_oracle [cases]
#include <immintrin.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_beam.h"
#include "msm2/state_jump_down.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;

#define MSABI __attribute__((ms_abi))

namespace {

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
  // Mostly in [lo, hi], sometimes a boundary or a special value.
  float pick(float lo, float hi, std::initializer_list<float> edges) {
    const int k = int(next() % 20);
    if (k == 0) return std::nanf("");
    if (k == 1) return -0.0f;
    if (k <= 4 && edges.size()) return edges.begin()[next() % edges.size()];
    return uni(lo, hi);
  }
};

Vec3 unit(Rng& r) {
  const Vec3 v{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return l > 1e-3f ? Vec3{v.x / l, v.y / l, v.z / l} : Vec3{0, 0, 1};
}

enum Id { kGate = 1, kResolve, kCompList, kCompFind, kFreeRun330, kJumpDown320, kLaunch348 };
struct Call {
  int id;
  uint64_t a;
  uint8_t b[0x1c];
  bool operator==(const Call& o) const { return id == o.id && a == o.a && !std::memcmp(b, o.b, sizeof b); }
};
std::vector<Call> g_log;
void log(int id, uint64_t a = 0, const void* bytes = nullptr, size_t n = 0) {
  Call c{id, a, {}};
  if (bytes) std::memcpy(c.b, bytes, n);
  g_log.push_back(c);
}

struct Answers {
  bool gate, resolves, comp, ret330, ret320, ret348;
  uint16_t word88;
  uint32_t comp78;
} g_a;

alignas(16) uint8_t g_loc[0x200], g_ref[0x60], g_tm[0xc00], g_cache[0x300], g_trk[0x400], g_actor[0x40];
alignas(16) uint8_t g_ent[0x100], g_comp[0x100];
void* g_tmVt[0x400 / 8];
const void* g_sideCls;
uint64_t g_ledgeArg;  // vf104's second argument

void need(bool ok) {
  if (!ok) std::abort();
}

MSABI bool s_gate(const void* actor, const float* stick) {
  need(actor == g_actor);
  log(kGate, 0, stick, 12);
  return g_a.gate;
}
MSABI const void* s_resolve(const uint64_t* h) {
  log(kResolve, *h);
  return g_a.resolves ? g_ent : nullptr;
}
MSABI const void* s_compList(const void* at, const void* cls) {
  need(at == g_ent + 0x58 && cls == g_sideCls);
  log(kCompList);
  return g_a.comp ? g_comp : nullptr;
}
MSABI const void* s_compFind(const void* at, const void* cls) {
  need(at == g_ent + 0x80 && cls == g_sideCls);
  log(kCompFind);
  return g_a.comp ? g_comp : nullptr;
}
MSABI bool s_tm330(const void* tm, uint64_t a) {
  need(tm == g_tm && (a & 0xff) == 0);
  log(kFreeRun330);
  return g_a.ret330;
}
MSABI uint64_t s_tm320(const void* tm, const uint8_t* p) {
  need(tm == g_tm);
  log(kJumpDown320, 0, p, 0x1b);  // +0x1b is not written
  return g_a.ret320 ? 0x5a5a5a01 : 0x5a5a5a00;
}
MSABI bool s_tm348(const void* tm, uint64_t forced, uint64_t trackerForced, uint64_t needFlagB, uint64_t timed,
                   uint64_t ledge, uint64_t flag42) {
  need(tm == g_tm && (forced & 0xff) == 0 && (trackerForced & 0xff) == 0 && (needFlagB & 0xff) == 0 &&
       (timed & 0xff) == 0 && (flag42 & 0xff) == 0);
  log(kLaunch348, ledge);
  return g_a.ret348;
}

TransitionManager& tmv() { return *reinterpret_cast<TransitionManager*>(g_tm); }
BeamBaseLocal& local() { return *reinterpret_cast<BeamBaseLocal*>(g_loc); }

struct PortSide final : BeamSideExitEnv {
  bool StickGate(const Vec3& stick) override {
    log(kGate, 0, &stick, 12);
    return g_a.gate;
  }
  bool NoSideExit() override {
    uint64_t h;
    std::memcpy(&h, g_ref + 0x34, 8);
    log(kResolve, h);
    if (!g_a.resolves) return false;
    log(g_a.word88 == 0 ? kCompList : kCompFind);
    return g_a.comp && ((g_a.comp78 >> 8) & 1);
  }
  bool GroundFreeRun() override {
    log(kFreeRun330);
    return g_a.ret330;
  }
};

struct PortLedge final : LedgeExitEnv {
  bool JumpDown(const JumpDownParams& p) override {
    log(kJumpDown320, 0, &p, 0x1b);
    return g_a.ret320;
  }
  bool FreeRunLaunch() override {
    log(kLaunch348, g_ledgeArg);
    return g_a.ret348;
  }
};

void put(uint8_t* at, const void* p) { std::memcpy(at, &p, 8); }
void putf(uint8_t* at, float f) { std::memcpy(at, &f, 4); }

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 1000000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x144ec00, (const void*)&s_gate);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_resolve);
  o.exe.patch_jump(0x29bea20, (const void*)&s_compList);
  o.exe.patch_jump(0x29bd860, (const void*)&s_compFind);
  g_sideCls = o.exe.at(0xb1f8b70);
  g_tmVt[0x320 / 8] = (void*)&s_tm320;
  g_tmVt[0x330 / 8] = (void*)&s_tm330;
  g_tmVt[0x348 / 8] = (void*)&s_tm348;
  put(g_tm, g_tmVt);
  put(g_tm + 0x10, g_actor);
  put(g_tm + 0x658, g_cache);
  put(g_cache + 0x250, g_trk);
  put(g_loc + 0x110, g_tm);
  put(g_loc + 0x140, g_ref);
  float& stickMin = o.exe.ref<float>(0x99c181c);
  const float stickMin0 = stickMin;
  const auto sideExit = o.fn<MSABI bool (*)(void*)>(0x1204be0);
  const auto jumpDown = o.fn<MSABI uint64_t (*)(void*)>(0x1113e10);
  const auto launch = o.fn<MSABI bool (*)(void*, uint64_t)>(0x1114df0);
  Rng r(1);
  long failed = 0, sideTaken = 0, sideAsked = 0, downAsked = 0, downTaken = 0, launchAsked = 0, launchTaken = 0;
  for (long n = 0; n < cases; n++) {
    const long before = failed;
    // ---- TM, Local, answers
    const float mag = r.pick(0.0f, 1.0f, {0.02f, 0.04f, stickMin0, 0.0f});
    putf(g_tm + 0x7d4, mag);
    const Vec3 stick = r.chance(5) ? Vec3{std::nanf(""), 0.0f, 0.0f} : unit(r);
    std::memcpy(g_tm + 0x760, &stick, 12);
    g_tm[0x802] = uint8_t(r.next()) | (r.chance(60) ? 0x40 : 0);
    g_tm[0xa9d] = r.chance(40) ? 0 : r.chance(70) ? 1 : uint8_t(r.next());
    putf(g_tm + 0xaa0, r.pick(0.0f, 1.0f, {0.25f, 0.4f}));
    uint32_t f7c4 = uint32_t(r.next());
    if (r.chance(60)) f7c4 &= ~0x110u;
    std::memcpy(g_tm + 0x7c4, &f7c4, 4);
    putf(g_trk + 0x2fc, r.pick(0.0f, 0.2f, {0.05f, 0.0f}));
    stickMin = r.chance(80) ? stickMin0 : r.pick(0.0f, 0.5f, {});
    BeamBaseLocal& L = local();
    const Vec3 fwd = r.chance(50) ? stick : unit(r);
    const Vec3 fw = r.chance(5) ? Vec3{fwd.x, std::nanf(""), fwd.z} : fwd;
    std::memcpy(L.actorBlock + 0x20, &fw, 12);
    L.stickDir = r.chance(70) ? stick : unit(r);
    if (r.chance(3)) {  // stick . forward exactly 0.8
      const Vec3 f1{1.0f, 0.0f, 0.0f};
      std::memcpy(L.actorBlock + 0x20, &f1, 12);
      L.stickDir = {0.8f, 0.0f, 0.6f};
    }
    L.ahead = r.pick(0.0f, 5.0f, {1.5f});
    L.behind = r.pick(0.0f, 5.0f, {1.5f});
    L.along = r.chance(45) ? 0 : r.chance(80) ? 1 : uint8_t(r.next());
    const uint64_t h = r.next();
    std::memcpy(g_ref + 0x34, &h, 8);
    g_a.gate = r.chance(85);
    g_a.resolves = r.chance(80);
    g_a.comp = r.chance(80);
    g_a.word88 = r.chance(50) ? 0 : uint16_t(r.next() | 1);
    g_a.comp78 = uint32_t(r.next());
    std::memcpy(g_ent + 0x88, &g_a.word88, 2);
    std::memcpy(g_comp + 0x78, &g_a.comp78, 4);
    g_a.ret330 = r.chance(50);
    g_a.ret320 = r.chance(50);
    g_a.ret348 = r.chance(50);
    // ---- side exit 0x1204be0
    g_log.clear();
    const bool es = sideExit(g_loc);
    const std::vector<Call> exeSide = g_log;
    g_log.clear();
    PortSide ps;
    const bool p = BeamSideExit(L, tmv(), ps);
    if (es != p || g_log != exeSide) {
      if (failed++ < 5)
        std::fprintf(stderr, "case %ld: side exit %d vs %d, %zu vs %zu calls\n", n, int(es), int(p), exeSide.size(),
                     g_log.size());
    }
    sideAsked += !exeSide.empty() && exeSide.back().id == kFreeRun330;
    sideTaken += p;
    // ---- TM vf99 0x1113e10
    float charge;
    std::memcpy(&charge, g_trk + 0x2fc, 4);
    g_log.clear();
    const bool ed = (jumpDown(g_tm) & 0xff) != 0;
    const std::vector<Call> exeDown = g_log;
    g_log.clear();
    PortLedge pl;
    const bool pd = TransitionJumpDownStick(tmv(), stickMin, charge, pl);
    if (ed != pd || g_log != exeDown) {
      if (failed++ < 5)
        std::fprintf(stderr, "case %ld: vf99 %d vs %d, %zu vs %zu calls\n", n, int(ed), int(pd), exeDown.size(),
                     g_log.size());
    }
    downAsked += !exeDown.empty();
    downTaken += pd;
    // ---- TM vf104 0x1114df0
    g_ledgeArg = r.chance(20) ? 0 : r.next();
    g_log.clear();
    const bool el = launch(g_tm, g_ledgeArg);
    const std::vector<Call> exeLaunch = g_log;
    g_log.clear();
    const bool plr = TransitionFreeRunLaunchHeld(tmv(), stickMin, pl);
    if (el != plr || g_log != exeLaunch) {
      if (failed++ < 5)
        std::fprintf(stderr, "case %ld: vf104 %d vs %d, %zu vs %zu calls\n", n, int(el), int(plr), exeLaunch.size(),
                     g_log.size());
    }
    launchAsked += !exeLaunch.empty();
    launchTaken += plr;
    if (failed != before && failed > 50) break;
  }
  std::printf("state_beam_side_oracle: %ld cases; side exit 0x1204be0: %ld reached vf102, %ld taken; vf99: %ld "
              "reached vf100, %ld taken; vf104: %ld reached vf105, %ld taken; %ld mismatches\n",
              cases, sideAsked, sideTaken, downAsked, downTaken, launchAsked, launchTaken, failed);
  return failed ? 1 : 0;
}
