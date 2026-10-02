// Oracle test of BeamIdle's move along the beam (port/state/beam.cpp): the stick test 0x1204470 and the move request
// 0x1204860 with the TM stick gate 0x1138380 and the request ctors 0x120be30 / 0x12189b0 native in the exe. The exe
// runs on a fake Local, TM and refs; its engine calls (HeroEnvironmentManagerLocal 0x144ec00, EntityHandle_Resolve,
// the LedgePath component lookups 0x29bd860 / 0x29bea20, HeroState_RequestTransition) go to stubs that answer and
// append to a call log, and the port's env appends the same records. Per case: random tangents, stick, finder sides,
// angle, mode, ref and answers; the results, the logs and the request bytes must match. Needs the game files.
//
//   state_beam_move_oracle [cases]
#include <immintrin.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_beam.h"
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
  float any(float range) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return std::nanf("");
      case 3: return INFINITY;
      default: return uni(-range, range);
    }
  }
};

Vec3 unit(Rng& r) {
  const Vec3 v{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return l > 1e-3f ? Vec3{v.x / l, v.y / l, v.z / l} : Vec3{1, 0, 0};
}

enum Id { kEnv = 1, kResolve, kRequest };
struct Call {
  int id;
  uint32_t a, b;
  float f[3];
  bool operator==(const Call& o) const { return id == o.id && a == o.a && b == o.b && !std::memcmp(f, o.f, sizeof f); }
};
std::vector<Call> g_log;
void log(int id, uint32_t a = 0, uint32_t b = 0, std::initializer_list<float> f = {}) {
  Call c{id, a, b, {}};
  int i = 0;
  for (float x : f) c.f[i++] = x;
  g_log.push_back(c);
}

struct Answers {
  bool allows, resolves, comp, accept;
  uint8_t kind;
} g_a;

alignas(16) uint8_t g_loc[0x200], g_tm[0x800], g_actor[0x10], g_cur[0x44], g_to[0x44], g_ent[0x100], g_comp[0x100];
alignas(16) uint8_t g_req[0x44];
const void* g_moveCls;
const void* g_splineCls;
const void* g_pathCls;
constexpr uint32_t kTypeId = 0x2c31;

void need(bool ok) {
  if (!ok) std::abort();
}

MSABI bool s_env(const void* actor, const float* stick) {
  need(actor == g_actor);
  log(kEnv, 0, 0, {stick[0], stick[1], stick[2]});
  return g_a.allows;
}
MSABI const void* s_resolve(const uint64_t* h) {
  log(kResolve, uint32_t(*h), uint32_t(*h >> 32));
  return g_a.resolves ? g_ent : nullptr;
}
MSABI const void* s_compFind(const void* at, const void* cls) {
  need(at == g_ent + 0x80 && cls == g_pathCls);
  return g_a.comp ? g_comp : nullptr;
}
MSABI const void* s_compList(const void* at, const void* cls) {
  need(at == g_ent + 0x58 && cls == g_pathCls);
  return g_a.comp ? g_comp : nullptr;
}
MSABI bool s_request(const void* loc, const void* cls, const uint8_t* data) {
  need(loc == g_loc && (cls == g_moveCls || cls == g_splineCls));
  std::memcpy(g_req, data, sizeof g_req);
  log(kRequest, cls == g_splineCls);
  return g_a.accept;
}

struct PortMove final : BeamMoveEnv {
  bool EnvironmentAllows() override {
    float s[3];
    std::memcpy(s, g_tm + 0x760, 12);
    log(kEnv, 0, 0, {s[0], s[1], s[2]});
    return g_a.allows;
  }
  bool DynamicSpline(uint64_t handle) override {
    log(kResolve, uint32_t(handle), uint32_t(handle >> 32));
    return g_a.resolves && g_a.comp && g_a.kind == 6;
  }
  bool Request(uint32_t cls, const LedgeRequestHead& d) override {
    std::memcpy(g_req, &d, sizeof g_req);
    log(kRequest, cls == 0xb2380e0);
    return g_a.accept;
  }
};

void put(uint8_t* at, const void* p) { std::memcpy(at, &p, 8); }

void randomRef(Rng& r, uint8_t* e) {
  for (int i = 0; i < 0x44; i++) e[i] = uint8_t(r.next());
  Vec3 t = r.chance(80) ? unit(r) : Vec3{r.any(2), r.any(2), r.any(2)};
  if (r.chance(10)) t = {0.0f, r.any(1), 0.0f};
  if (r.chance(5)) t = {r.any(1e-38f), 0.0f, r.any(1e-38f)};
  std::memcpy(e + 0x1c, &t, 12);
  e[0x40] = r.chance(50) ? 0 : uint8_t(r.next());
}

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 1000000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x144ec00, (const void*)&s_env);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_resolve);
  o.exe.patch_jump(0x29bd860, (const void*)&s_compFind);
  o.exe.patch_jump(0x29bea20, (const void*)&s_compList);
  o.exe.patch_jump(0x119fac0, (const void*)&s_request);
  o.exe.ref<uint32_t>(0xb237e0c) = kTypeId;
  g_moveCls = o.exe.at(0xb237d90);
  g_splineCls = o.exe.at(0xb2380e0);
  g_pathCls = o.exe.at(0xb1f8b70);
  const auto along = o.fn<MSABI bool (*)(const void*, float, float, uint8_t)>(0x1204470);
  const auto move = o.fn<MSABI bool (*)(void*, float, uint32_t, const void*, uint32_t)>(0x1204860);
  put(g_loc + 0x110, g_tm);
  put(g_loc + 0x140, g_cur);
  put(g_tm + 0x10, g_actor);
  BeamBaseLocal& L = *reinterpret_cast<BeamBaseLocal*>(g_loc);
  Rng r(1);
  long failed = 0, alongTrue = 0, requested = 0, splines = 0, accepted = 0;
  for (long n = 0; n < cases; n++) {
    const long before = failed;
    randomRef(r, g_cur);
    randomRef(r, g_to);
    L.stickDir = r.chance(85) ? unit(r) : Vec3{r.any(2), r.any(2), r.any(2)};
    L.stickMag = r.chance(5) ? r.any(1) : r.uni(0.0f, 1.0f);
    L.finderAhead = r.chance(5) ? r.any(5) : r.chance(30) ? r.uni(0.2f, 0.3f) : r.uni(0.0f, 5.0f);
    L.finderBehind = r.chance(5) ? r.any(5) : r.chance(30) ? r.uni(0.2f, 0.3f) : r.uni(0.0f, 5.0f);
    const float angle = r.chance(5) ? r.any(180) : r.uni(0.0f, 180.0f);
    const ledge::Entry& cur = *reinterpret_cast<const ledge::Entry*>(g_cur);
    // ---- stick test
    for (int k = 0; k < 2; k++) {
      const float minMag = r.chance(70) ? 0.2f : r.any(1);
      const bool e = along(g_loc, angle, minMag, uint8_t(k));
      const bool p = BeamStickAlong(L, cur, angle, minMag, k);
      if (e != p && failed++ < 5) std::fprintf(stderr, "case %ld: stick test side %d: %d vs %d\n", n, k, e, p);
      alongTrue += p;
    }
    // ---- move
    const uint32_t f7c4 = r.chance(15) ? 2u : uint32_t(r.next()) & ~2u;
    const float tmMag = r.chance(5)    ? r.any(1)
                        : r.chance(5)  ? 0.02f
                        : r.chance(20) ? r.uni(0.0f, 0.04f)
                                       : r.uni(0.0f, 1.0f);
    const Vec3 tmStick = unit(r);
    std::memcpy(g_tm + 0x7c4, &f7c4, 4);
    std::memcpy(g_tm + 0x7d4, &tmMag, 4);
    std::memcpy(g_tm + 0x760, &tmStick, 12);
    const uint32_t mode = r.chance(50) ? uint32_t(r.next() & 0x1f) : uint32_t(r.next() & 0x7);
    const bool toRef = r.chance(50);
    const uint32_t hash = uint32_t(r.next());
    g_a = {r.chance(80), r.chance(80), r.chance(70), r.chance(80), uint8_t(r.chance(40) ? 6 : r.next() % 8)};
    const uint16_t list = r.chance(50) ? 0 : uint16_t(r.next() | 1);
    std::memcpy(g_ent + 0x88, &list, 2);
    g_comp[0x87] = g_a.kind;
    g_log.clear();
    std::memset(g_req, 0xcd, sizeof g_req);
    const bool e = move(g_loc, angle, mode, toRef ? g_to : nullptr, hash);
    const std::vector<Call> exeLog = g_log;
    uint8_t exeReq[0x44];
    std::memcpy(exeReq, g_req, sizeof exeReq);
    g_log.clear();
    std::memset(g_req, 0xcd, sizeof g_req);
    PortMove pm;
    const bool p = BeamMove(L, f7c4, tmMag, angle, mode, toRef ? reinterpret_cast<const ledge::Entry*>(g_to) : nullptr,
                            hash, kTypeId, pm);
    // +0x1d..+0x20 are not written by the ctor.
    for (int i = 0x1d; i < 0x21; i++) exeReq[i] = g_req[i];
    if (e != p || g_log != exeLog || std::memcmp(exeReq, g_req, sizeof exeReq)) {
      if (failed++ < 5)
        std::fprintf(stderr, "case %ld: move %d vs %d, %zu vs %zu calls, request %s\n", n, e, p, exeLog.size(),
                     g_log.size(), std::memcmp(exeReq, g_req, sizeof exeReq) ? "differs" : "same");
    }
    for (const Call& c : g_log)
      if (c.id == kRequest) {
        requested++;
        splines += c.a;
      }
    accepted += p;
    if (failed != before && failed > 50) break;
  }
  std::printf("state_beam_move_oracle: %ld cases, %ld stick tests true, %ld requests (%ld dynamic spline), %ld moves, "
              "%ld mismatches\n",
              cases, alongTrue, requested, splines, accepted, failed);
  return failed ? 1 : 0;
}
