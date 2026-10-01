// Oracle test of the HeroFreeRunTargeting fit Fit and IssueRunLaunchValidation (port/freerun/search.cpp)
// against the originals 0x10a59f0 and 0x10a2590 in Spider-Man2.exe: random requests, candidates, scores and fit
// points (with NaN, infinity and -0 in some fields). The component lookup 0x29bd7b0, the entity id 0x34d2e50,
// Coll_IssueSweep 0x2c00900 and the query filter calls are stubbed and log their arguments; Normalize 0x38a3d0
// and LinearStep 0x424bc0 run for real.
// Needs the game files. Usage: freerun_fit_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/freerun.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::freerun;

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
};

// NaNs of both signs and a random payload, so that operand order shows in sums of two NaNs.
float odd(Rng& r, float v) {
  if (!r.chance(3)) return v;
  const uint32_t payload = 0x7fc00000u | uint32_t(r.next() & 0x803fffffu);
  float p;
  std::memcpy(&p, &payload, 4);
  const float s[5] = {NAN, -NAN, p, INFINITY, -0.0f};
  return s[r.next() % 5];
}

uint8_t g_markup[0x140];
std::vector<uint8_t> g_log[2];

template <class T>
void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  g_log[who].insert(g_log[who].end(), b, b + sizeof v);
}
bool has_markup(uint32_t h) { return h % 3 != 0; }
uint32_t entity_id(uint64_t h) { return uint32_t(h * 0x9e3779b1u) ^ uint32_t(h >> 32); }

MSABI void* s_component(const uint32_t* h) {
  val(1, *h);
  return has_markup(*h) ? g_markup : nullptr;
}
MSABI uint32_t* s_entity_id(const uint64_t* h, uint32_t* out) {
  val(1, *h);
  *out = entity_id(*h);
  return out;
}

uint8_t g_actor[0x100], g_actorColl[0x10];
uint32_t g_nextSweep;
int g_filterErrors;
const void* g_sweepWorld;

MSABI void s_query_init(uint8_t* q, int preset) {
  std::memset(q, 0xff, 0x18);
  g_filterErrors += preset != 3;
}
MSABI void* s_coll_object(const void* actor) { return actor == g_actor ? g_actorColl : nullptr; }
MSABI void s_query_exclude_coll(uint8_t*, const void* obj) { g_filterErrors += obj != g_actorColl; }
MSABI void s_query_exclude_actor(uint8_t*, const void* actor) { g_filterErrors += actor != g_actor; }
MSABI void s_query_free(uint8_t*) {}
MSABI uint32_t* s_sweep(const void* world, uint32_t* out, const uint8_t* q, const Vec3* from, const Vec3* to,
                        float radius, uint8_t type, const char*) {
  g_filterErrors += world != g_sweepWorld || type != 2 || (q[0x14] & 1);
  val(1, *from), val(1, *to), val(1, radius);
  *out = ++g_nextSweep;
  return out;
}

struct World final : FitWorld, LaunchSweepWorld {
  uint32_t issueSweep(const Vec3& from, const Vec3& to, float radius) override {
    val(0, from), val(0, to), val(0, radius);
    return ++g_nextSweep;
  }
  uint32_t entityId(uint64_t handle) override {
    val(0, handle);
    return entity_id(handle);
  }
  bool markupBytes(uint32_t handle, uint8_t out[4]) override {
    val(0, handle);
    if (!has_markup(handle)) return false;
    std::memcpy(out, g_markup + 0x12e, 4);
    return true;
  }
};

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"freerun_fit_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x29bd7b0, (const void*)&s_component);
  o.exe.patch_jump(0x34d2e50, (const void*)&s_entity_id);
  auto o_fit = o.fn<MSABI uint32_t (*)(const FreeRunTargeting*, const FitRequest*, const SegCandidate*,
                                       const CandidateScore*, uint32_t, FitResult*, uint8_t)>(0x10a59f0);

  static FreeRunTargeting h;
  World world;
  int counts[3] = {};
  for (int i = 0; i < n; ++i) {
    h.perched = r.chance(30) ? uint8_t(1 + r.next() % 255) : 0;
    FitRequest rq;
    for (size_t b = 0; b < sizeof rq; ++b) reinterpret_cast<uint8_t*>(&rq)[b] = uint8_t(r.next());
    rq.origin = {r.uni(-500, 500), r.uni(0, 200), r.uni(-500, 500)};
    const float yaw = r.uni(-3.2f, 3.2f);
    rq.dir = {odd(r, std::sin(yaw)), r.chance(80) ? 0.0f : r.uni(-0.3f, 0.3f), odd(r, std::cos(yaw))};
    rq.alongNear = odd(r, r.uni(-1, 1));
    rq.alongMax = odd(r, r.uni(0, 8));
    rq.dyMin = odd(r, r.uni(-1.5f, 0));
    rq.dyMax = odd(r, r.uni(0, 3));
    rq.facingMin = odd(r, r.uni(-0.2f, 0.5f));
    rq.sideMin = odd(r, r.uni(-0.5f, 0.5f));
    rq.reachNear = odd(r, r.uni(0, 2));
    rq.reachFar = odd(r, r.uni(0, 3));
    rq.reachDist = odd(r, r.chance(5) ? 0.0f : r.uni(0, 6));
    rq.reachOblique = odd(r, r.uni(0, 1));
    const auto byte = [&] { return r.chance(50) ? 0 : r.chance(90) ? 1 : uint8_t(r.next()); };
    rq.allowAhead = byte(), rq.onlyAhead = byte(), rq.allowKind4 = byte(), rq.needBoth = byte(),
    rq.keepPoint = byte();

    SegCandidate c;
    for (size_t b = 0; b < sizeof c; ++b) reinterpret_cast<uint8_t*>(&c)[b] = uint8_t(r.next());
    const float ca = r.uni(-3.2f, 3.2f), cd = r.chance(3) ? 0.0f : r.uni(0, 7);
    c.e.point = {odd(r, rq.origin.x + cd * std::sin(ca)), odd(r, rq.origin.y + r.uni(-1.5f, 2.5f)),
                 odd(r, rq.origin.z + cd * std::cos(ca))};
    if (r.chance(2)) c.e.point.x = rq.origin.x;
    if (r.chance(2)) c.e.point.z = rq.origin.z;
    const float sa = r.uni(-3.2f, 3.2f);
    c.e.side = {odd(r, std::sin(sa)), r.chance(80) ? 0.0f : r.uni(-0.2f, 0.2f), odd(r, std::cos(sa))};
    c.e.flag = r.chance(50) ? 0 : r.chance(80) ? 1 : uint8_t(r.next());

    CandidateScore s;
    for (size_t b = 0; b < sizeof s; ++b) reinterpret_cast<uint8_t*>(&s)[b] = uint8_t(r.next());
    s.markup = uint32_t(r.next());
    s.point = {odd(r, c.e.point.x + r.uni(-2, 2)), c.e.point.y + r.uni(-1, 1), odd(r, c.e.point.z + r.uni(-2, 2))};
    s.flags = uint32_t(r.next() & r.next());
    if (r.chance(80)) s.flags &= ~kScorePairMask;
    s.kind = r.chance(50) ? 4 : uint8_t(r.next() % 8);
    for (int b = 0; b < 4; ++b) g_markup[0x12e + b] = r.chance(40) ? 0 : uint8_t(r.next());

    const uint32_t index = uint32_t(r.next() % kCandidateCap);
    const uint8_t force = r.chance(25) ? uint8_t(1 + r.next() % 255) : 0;
    FitResult oo, po;
    for (size_t b = 0; b < sizeof oo; ++b) reinterpret_cast<uint8_t*>(&oo)[b] = uint8_t(r.next());
    po = oo;
    g_log[0].clear(), g_log[1].clear();
    const uint32_t os = o_fit(&h, &rq, &c, &s, index, &oo, force);
    const uint32_t ps = Fit(h, rq, c, s, index, &po, force != 0, world);
    ++counts[os < 3 ? os : 0];
    k.eq_u32(ps, os, "status", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&po), sizeof po}, {reinterpret_cast<const uint8_t*>(&oo), sizeof oo},
               "result", i);
    k.eq_bytes(g_log[0], g_log[1], "lookups", i);
  }
  std::fprintf(stderr, "Fit: %d cases: %d fit, %d too close, %d rejected\n", n, counts[0], counts[1], counts[2]);

  o.exe.patch_jump(0x2bcdee0, (const void*)&s_query_init);
  o.exe.patch_jump(0x2be4170, (const void*)&s_coll_object);
  o.exe.patch_jump(0x2bd6cd0, (const void*)&s_query_exclude_coll);
  o.exe.patch_jump(0x2bd6bc0, (const void*)&s_query_exclude_actor);
  o.exe.patch_jump(0x2bd6b90, (const void*)&s_query_free);
  o.exe.patch_jump(0x2c00900, (const void*)&s_sweep);
  g_sweepWorld = o.exe.ref<const void*>(0x9f57530);
  auto o_launch = o.fn<MSABI void (*)(FreeRunTargeting*)>(0x10a2590);
  static FreeRunTargeting oh, ph;
  int issued = 0;
  for (int i = 0; i < n; ++i) {
    oh.actor = reinterpret_cast<uint64_t>(g_actor);
    oh.frame.r[3] = {odd(r, r.uni(-500, 500)), odd(r, r.uni(0, 200)), odd(r, r.uni(-500, 500)), 1.0f};
    const float a = r.uni(-3.2f, 3.2f), d = r.chance(3) ? 0.0f : r.uni(0, 8);
    oh.fit.point = {odd(r, oh.frame.r[3].x + d * std::sin(a)), odd(r, oh.frame.r[3].y + r.uni(-3, 5)),
                    odd(r, oh.frame.r[3].z + d * std::cos(a))};
    oh.fit.clear = r.chance(25) ? 0 : r.chance(90) ? 1 : uint8_t(r.next());
    oh.launchIssued = uint8_t(r.next());
    for (uint32_t& v : oh.launchSweeps) v = uint32_t(r.next());
    oh.launchDropSweep = uint32_t(r.next());
    std::memcpy(&ph, &oh, sizeof oh);
    g_log[0].clear(), g_log[1].clear();
    const uint32_t base = g_nextSweep;
    o_launch(&oh);
    g_nextSweep = base;
    IssueRunLaunchValidation(ph, world);
    issued += ph.launchIssued;
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&ph), sizeof ph}, {reinterpret_cast<const uint8_t*>(&oh), sizeof oh},
               "launch state", i);
    k.eq_bytes(g_log[0], g_log[1], "launch sweeps", i);
  }
  k.eq_u32(uint32_t(g_filterErrors), 0, "launch filter errors", 0);
  std::fprintf(stderr, "IssueRunLaunchValidation: %d cases, %d issued\n", n, issued);
  return k.report();
}
