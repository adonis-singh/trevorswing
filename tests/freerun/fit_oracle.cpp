// Oracle test of the HeroFreeRunTargeting fit Fit, IssueRunLaunchValidation, IssueStepUpValidation,
// IssueMeleeVaultValidation, SelectStepUp, SelectMeleeVault, ClearOfLedgesBeyond, ClearOfLedgesAbove and
// InsertTarget (port/freerun/search.cpp) against the originals 0x10a59f0, 0x10a2590, 0x10a2b10, 0x10a1ed0,
// 0x109ec40, 0x109ddd0, 0x10a5640, 0x10a6070 and 0x10a12e0 in Spider-Man2.exe (the config getter 0x10a06c0
// stubbed): random requests, candidate lists, scores and targets (with NaN, infinity and -0 in some fields). The
// component lookup 0x29bd7b0, the entity ids 0x34d2e50 / 0x34d2d20, the entity of an id 0x28a8970 and its position
// 0x378800, Coll_IssueSweep 0x2c00900, Coll_IssueRay 0x2c006d0 and the query filter calls are stubbed and log
// their arguments; Normalize 0x38a3d0, LinearStep 0x424bc0, Atan2 0x3126910, the closest point 0x30d4560 and
// acosf run for real. Bytes of a kept target that the fit never writes come from the
// original's stack and are not compared.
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

constexpr uint8_t kStepUpMark = 0x55;  // q +0x17, set by the 0x2bce000 stub
MSABI void s_query_init(uint8_t* q, int preset) {
  std::memset(q, 0xff, 0x18);
  g_filterErrors += preset != 3;
}
MSABI void s_query_mask(uint8_t* q, int type, uint8_t on) {
  g_filterErrors += type != 5 || on != 1;
  q[0x17] = kStepUpMark;
}
MSABI void* s_resolve(const uint64_t*) { return nullptr; }
const FreeRunConfig* g_cfg;
MSABI const FreeRunConfig* s_config(const FreeRunTargeting*) { return g_cfg; }
// ucrtbase acosf, except that |x| > 1 returns NaN without its errno path (which needs a Windows TEB); the fit
// code only compares the result.
using AcosF = MSABI float (*)(float);
AcosF g_acosf;
MSABI float s_acosf(float x) { return std::fabs(x) > 1.0f ? NAN : g_acosf(x); }
// The validation from the name each one passes to the queries; only the step-up's query has the 0x2bce000 mask.
int validation_of(const uint8_t* q, const char* name) {
  const Validation v = std::strstr(name, "IssueStepUpValidation")             ? Validation::StepUp
                       : std::strstr(name, "IssueMeleeVaultTargetValidation") ? Validation::MeleeVault
                       : std::strstr(name, "IssueDismountClearableTests")     ? Validation::DismountClearable
                                                                               : Validation::RunLaunch;
  g_filterErrors += !std::strstr(name, "Issue") || (q[0x17] == kStepUpMark) != (v == Validation::StepUp);
  return int(v);
}
// Entities for the ids 0x28a8970 resolves (none for multiples of 3), with their position (0x378800) at +0x10.
uint8_t g_entities[4][0x40];
uint8_t* entity_of(uint32_t id) { return id % 3 ? g_entities[id % 4] : nullptr; }
Vec3& entity_pos(uint8_t* e) { return *reinterpret_cast<Vec3*>(e + 0x10); }
MSABI uint8_t* s_entity_of(const uint32_t* id) {
  val(1, *id);
  return entity_of(*id);
}
MSABI const Vec3* s_position(uint8_t* e) { return &entity_pos(e); }
uint32_t* g_frame;
MSABI void* s_coll_object(const void* actor) { return actor == g_actor ? g_actorColl : nullptr; }
MSABI void s_query_exclude_coll(uint8_t*, const void* obj) { g_filterErrors += obj != g_actorColl; }
MSABI void s_query_exclude_actor(uint8_t*, const void* actor) { g_filterErrors += actor != g_actor; }
MSABI void s_query_free(uint8_t*) {}
MSABI uint32_t* s_sweep(const void* world, uint32_t* out, const uint8_t* q, const Vec3* from, const Vec3* to,
                        float radius, uint8_t type, const char* name) {
  g_filterErrors += world != g_sweepWorld || type != 2 || (q[0x14] & 1);
  val(1, validation_of(q, name)), val(1, *from), val(1, *to), val(1, radius);
  *out = ++g_nextSweep;
  return out;
}
MSABI uint32_t* s_ray(const void* world, uint32_t* out, const uint8_t* q, const Vec3* from, const Vec3* to,
                      uint8_t flag, uint8_t type, const char* name) {
  g_filterErrors += world != g_sweepWorld || type != 2 || flag != 0 || (q[0x14] & 1);
  val(1, validation_of(q, name) | 0x100), val(1, *from), val(1, *to);
  *out = ++g_nextSweep;
  return out;
}

struct World final : MeleeVaultWorld {
  uint32_t issueSweep(Validation v, const Vec3& from, const Vec3& to, float radius) override {
    val(0, int(v)), val(0, from), val(0, to), val(0, radius);
    return ++g_nextSweep;
  }
  uint32_t issueRay(Validation v, const Vec3& from, const Vec3& to) override {
    val(0, int(v) | 0x100), val(0, from), val(0, to);
    return ++g_nextSweep;
  }
  uint32_t entityId(uint64_t handle) override {
    val(0, handle);
    return entity_id(handle);
  }
  uint64_t scoreMarkup(uint32_t handle, uint8_t out[4]) override {
    val(0, handle);
    if (!has_markup(handle)) return 0;
    std::memcpy(out, g_markup + 0x12e, 4);
    return reinterpret_cast<uint64_t>(g_markup);
  }
  uint64_t entityOf(uint32_t id) override {
    val(0, id);
    return reinterpret_cast<uint64_t>(entity_of(id));
  }
  Vec3 position(uint64_t e) override { return entity_pos(reinterpret_cast<uint8_t*>(e)); }
  uint32_t frameCounter() override { return *g_frame; }
};

// The bytes of a kept target that the fit leaves unwritten.
void mask_unwritten(FitTarget& t) {
  std::memset(t._1c, 0, sizeof t._1c), std::memset(t._34, 0, sizeof t._34), std::memset(t.land, 0, sizeof t.land);
  t.dismount = 0, std::memset(t._4d, 0, sizeof t._4d);
  t.prio = t.blockAlong = 0.0f, t.flag42 = t.nearDropoff = 0;
}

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
  o.exe.patch_jump(0x2c006d0, (const void*)&s_ray);
  o.exe.patch_jump(0x2bce000, (const void*)&s_query_mask);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_resolve);
  g_acosf = o.crt<AcosF>("acosf");
  o.exe.set_import("api-ms-win-crt-math-l1-1-0.dll!acosf", (const void*)&s_acosf);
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
  std::fprintf(stderr, "IssueRunLaunchValidation: %d cases, %d issued\n", n, issued);

  auto o_stepup_issue = o.fn<MSABI void (*)(FreeRunTargeting*)>(0x10a2b10);
  issued = 0;
  for (int i = 0; i < n; ++i) {
    oh.frame.r[3] = {odd(r, r.uni(-500, 500)), odd(r, r.uni(0, 200)), odd(r, r.uni(-500, 500)), 1.0f};
    const float a = r.uni(-3.2f, 3.2f), d = r.chance(5) ? 0.0f : r.chance(20) ? r.uni(0, 0.5f) : r.uni(0, 6);
    oh.stepUp.point = {odd(r, oh.frame.r[3].x + d * std::sin(a)), odd(r, oh.frame.r[3].y + r.uni(-1, 4)),
                       odd(r, oh.frame.r[3].z + d * std::cos(a))};
    oh.stepUp.clear = r.chance(25) ? 0 : r.chance(90) ? 1 : uint8_t(r.next());
    for (size_t b = offsetof(FreeRunTargeting, stepUpSweeps); b < offsetof(FreeRunTargeting, fit); ++b)
      reinterpret_cast<uint8_t*>(&oh)[b] = uint8_t(r.next());
    std::memcpy(&ph, &oh, sizeof oh);
    g_log[0].clear(), g_log[1].clear();
    const uint32_t base = g_nextSweep;
    o_stepup_issue(&oh);
    g_nextSweep = base;
    IssueStepUpValidation(ph, world);
    issued += ph.stepUpIssued;
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&ph), sizeof ph}, {reinterpret_cast<const uint8_t*>(&oh), sizeof oh},
               "step-up issue state", i);
    k.eq_bytes(g_log[0], g_log[1], "step-up issue sweeps", i);
  }
  std::fprintf(stderr, "IssueStepUpValidation: %d cases, %d issued\n", n, issued);

  o.exe.patch_jump(0x28a8970, (const void*)&s_entity_of);
  o.exe.patch_jump(0x378800, (const void*)&s_position);
  g_frame = &o.exe.ref<uint32_t>(0xc10e6f4);
  const auto place_entities = [&](const Vec3& hero) {
    for (auto& e : g_entities) {
      const float a = r.uni(-3.2f, 3.2f), d = r.chance(5) ? 0.0f : r.uni(0, 9);
      entity_pos(e) = {odd(r, hero.x + d * std::sin(a)), odd(r, hero.y + r.uni(-2, 4)), odd(r, hero.z + d * std::cos(a))};
    }
  };
  auto o_vault_issue = o.fn<MSABI void (*)(FreeRunTargeting*, const void*)>(0x10a1ed0);
  issued = 0;
  for (int i = 0; i < n; ++i) {
    const Vec3 hero{odd(r, r.uni(-500, 500)), odd(r, r.uni(0, 200)), odd(r, r.uni(-500, 500))};
    oh.frame.r[3] = {hero.x, hero.y, hero.z, 1.0f};
    const float a = r.uni(-3.2f, 3.2f), d = r.chance(5) ? 0.0f : r.chance(20) ? r.uni(0, 0.5f) : r.uni(0, 6);
    oh.meleeVault.point = {odd(r, hero.x + d * std::sin(a)), odd(r, hero.y + r.uni(-1, 4)), odd(r, hero.z + d * std::cos(a))};
    oh.meleeVault.clear = r.chance(25) ? 0 : r.chance(90) ? 1 : uint8_t(r.next());
    for (size_t b = offsetof(FreeRunTargeting, meleeVaultSweeps); b < offsetof(FreeRunTargeting, directedTarget); ++b)
      reinterpret_cast<uint8_t*>(&oh)[b] = uint8_t(r.next());
    place_entities(hero);
    *g_frame = uint32_t(r.next());
    std::memcpy(&ph, &oh, sizeof oh);
    g_log[0].clear(), g_log[1].clear();
    const uint32_t base = g_nextSweep;
    o_vault_issue(&oh, nullptr);
    g_nextSweep = base;
    IssueMeleeVaultValidation(ph, world);
    issued += ph.meleeVaultIssued;
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&ph), sizeof ph}, {reinterpret_cast<const uint8_t*>(&oh), sizeof oh},
               "melee vault issue state", i);
    k.eq_bytes(g_log[0], g_log[1], "melee vault issue sweeps", i);
  }
  std::fprintf(stderr, "IssueMeleeVaultValidation: %d cases, %d issued\n", n, issued);

  auto o_dismount = o.fn<MSABI void (*)(FreeRunTargeting*, const Vec3*)>(0x10a1a90);
  for (int i = 0; i < n; ++i) {
    oh.targets[0].point = {odd(r, r.uni(-500, 500)), odd(r, r.uni(0, 200)), odd(r, r.uni(-500, 500))};
    const float yaw = r.uni(-3.2f, 3.2f);
    const Vec3 dir{odd(r, std::sin(yaw)), r.chance(80) ? 0.0f : odd(r, r.uni(-0.3f, 0.3f)), odd(r, std::cos(yaw))};
    for (size_t b = offsetof(FreeRunTargeting, dismountSweep); b < offsetof(FreeRunTargeting, dismountAlong); ++b)
      reinterpret_cast<uint8_t*>(&oh)[b] = uint8_t(r.next());
    std::memcpy(&ph, &oh, sizeof oh);
    g_log[0].clear(), g_log[1].clear();
    const uint32_t base = g_nextSweep;
    o_dismount(&oh, &dir);
    g_nextSweep = base;
    IssueDismountClearableTests(ph, dir, world);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&ph), sizeof ph}, {reinterpret_cast<const uint8_t*>(&oh), sizeof oh},
               "dismount state", i);
    k.eq_bytes(g_log[0], g_log[1], "dismount sweeps", i);
  }
  std::fprintf(stderr, "IssueDismountClearableTests: %d cases\n", n);

  // SelectStepUp over generated candidate lists: ascending along the stick, some a step beyond the one before.
  auto o_stepup = o.fn<MSABI void (*)(FreeRunTargeting*, const FreeRunConfig*)>(0x109ec40);
  static FreeRunConfig cfg;
  int kept = 0, beyond = 0, unclear = 0;
  for (int i = 0; i < n; ++i) {
    for (size_t b = 0; b < sizeof cfg; ++b) reinterpret_cast<uint8_t*>(&cfg)[b] = uint8_t(r.next());
    cfg.stepUpDy = odd(r, r.uni(0.5f, 3.5f));
    cfg.stepUpAlong = odd(r, r.uni(0.5f, 5));
    cfg.reachNear = odd(r, r.uni(0, 1.5f)), cfg.reachFar = odd(r, r.uni(0, 2.5f));
    cfg.reachDist = odd(r, r.uni(0, 5)), cfg.reachOblique = odd(r, r.uni(0, 1));
    std::memset(&oh, 0, sizeof oh);
    oh.actor = reinterpret_cast<uint64_t>(g_actor);
    oh.perched = r.chance(20);
    oh.flag114 = r.chance(20) ? uint8_t(1 + r.next() % 255) : 0;
    const Vec3 hero{r.uni(-500, 500), r.uni(0, 200), r.uni(-500, 500)};
    oh.frame.r[3] = {hero.x, hero.y, hero.z, 1.0f};
    const float yaw = r.uni(-3.2f, 3.2f);
    oh.stickDir = {odd(r, std::sin(yaw)), r.chance(90) ? 0.0f : r.uni(-0.2f, 0.2f), std::cos(yaw)};
    const Vec3 fwd{std::sin(yaw), 0.0f, std::cos(yaw)}, side{std::cos(yaw), 0.0f, -std::sin(yaw)};
    oh.candCount = r.chance(3) ? 0 : 1 + uint32_t(r.next() % 24);
    float along = r.uni(-0.5f, 0.5f);
    for (uint32_t j = 0; j < oh.candCount; ++j) {
      SegCandidate& c = oh.cand[j];
      for (size_t b = 0; b < sizeof c; ++b) reinterpret_cast<uint8_t*>(&c)[b] = uint8_t(r.next());
      along += r.chance(30) ? 0.0f : r.uni(0, 0.6f);
      float lat = r.uni(-1.5f, 1.5f), dy = r.uni(-0.5f, 3.0f), ahead = along;
      if (j && r.chance(60)) {
        const SegCandidate& p = oh.cand[r.chance(60) ? j - 1 : r.next() % j];
        const float pa = (p.e.point.x - hero.x) * fwd.x + (p.e.point.z - hero.z) * fwd.z;
        lat = (p.e.point.x - hero.x) * side.x + (p.e.point.z - hero.z) * side.z + r.uni(-0.3f, 0.3f);
        dy = p.e.point.y - hero.y + r.uni(-0.4f, 2.0f);
        ahead = pa + r.uni(-0.5f, 2.2f);
      }
      c.e.point = {odd(r, hero.x + ahead * fwd.x + lat * side.x), odd(r, hero.y + dy),
                   hero.z + ahead * fwd.z + lat * side.z};
      const float sa = yaw + r.uni(-0.6f, 0.6f);
      c.e.side = {std::sin(sa), 0.0f, std::cos(sa)};
      c.e.flag = r.chance(50) ? 0 : 1;
      c.along = odd(r, along);
      c.lateral = odd(r, r.chance(5) ? 0.25f : r.chance(30) ? r.uni(0, 0.25f) : r.uni(-1, 2));
      CandidateScore& s = oh.score[j];
      for (size_t b = 0; b < sizeof s; ++b) reinterpret_cast<uint8_t*>(&s)[b] = uint8_t(r.next());
      s.flags = r.chance(70) ? kScoreFlag4 : uint32_t(r.next() & r.next() & r.next());
      if (r.chance(80)) s.flags &= ~(kScorePairMask | kScoreAhead);
      s.kind = r.chance(30) ? 4 : uint8_t(r.next() % 8);
      s.point = {c.e.point.x + r.uni(-1, 1), c.e.point.y, c.e.point.z + r.uni(-1, 1)};
    }
    for (int b = 0; b < 4; ++b) g_markup[0x12e + b] = r.chance(40) ? 0 : uint8_t(r.next());
    for (size_t b = offsetof(FreeRunTargeting, stepUp); b < offsetof(FreeRunTargeting, fit); ++b)
      reinterpret_cast<uint8_t*>(&oh)[b] = uint8_t(r.next());
    std::memcpy(&ph, &oh, sizeof oh);
    g_log[0].clear(), g_log[1].clear();
    const uint32_t base = g_nextSweep;
    o_stepup(&oh, &cfg);
    g_nextSweep = base;
    SelectStepUp(ph, cfg, world, world);
    kept += ph.stepUp.found;
    beyond += ph.stepUp.found && ph.stepUp.index != 0 && ph.stepUpIssued;
    unclear += ph.stepUp.found && !ph.stepUp.clear;
    mask_unwritten(oh.stepUp), mask_unwritten(ph.stepUp);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&ph), sizeof ph}, {reinterpret_cast<const uint8_t*>(&oh), sizeof oh},
               "step-up state", i);
    k.eq_bytes(g_log[0], g_log[1], "step-up calls", i);
  }
  std::fprintf(stderr, "SelectStepUp: %d cases, %d kept (%d past the first candidate, %d not clear)\n", n, kept, beyond,
               unclear);

  // SelectMeleeVault toward an entity or along directedDir, over a second list ascending along it.
  auto o_vault = o.fn<MSABI void (*)(FreeRunTargeting*, const FreeRunConfig*)>(0x109ddd0);
  int vaults = 0, toEntity = 0, unset = 0;
  for (int i = 0; i < n; ++i) {
    for (size_t b = 0; b < sizeof cfg; ++b) reinterpret_cast<uint8_t*>(&cfg)[b] = uint8_t(r.next());
    cfg.directedAlong = odd(r, r.chance(30) ? -r.uni(0, 5) : r.uni(0.5f, 8));
    cfg.meleeVaultRadius = odd(r, r.chance(30) ? -r.uni(0, 2) : r.uni(0.3f, 4));
    cfg.meleeVaultAlong = odd(r, r.uni(0.5f, 8));
    cfg.directedDy = odd(r, r.uni(0.5f, 3.5f));
    cfg.meleeVaultReachNear = odd(r, r.uni(0, 1.5f)), cfg.directedLateral = odd(r, r.uni(0, 3));
    cfg.meleeVaultReachOblique = odd(r, r.uni(0, 1));
    std::memset(&oh, 0, sizeof oh);
    oh.actor = reinterpret_cast<uint64_t>(g_actor);
    oh.perched = r.chance(20);
    const Vec3 hero{r.uni(-500, 500), r.uni(0, 200), r.uni(-500, 500)};
    oh.frame.r[3] = {hero.x, hero.y, hero.z, 1.0f};
    place_entities(hero);
    oh.directedTarget = uint32_t(r.next());
    float yaw = r.uni(-3.2f, 3.2f);
    if (uint8_t* e = entity_of(oh.directedTarget)) {
      const Vec3& p = entity_pos(e);
      if (!std::isnan(p.x) && !std::isnan(p.z) && (p.x != hero.x || p.z != hero.z))
        yaw = std::atan2(p.x - hero.x, p.z - hero.z);
    } else {
      oh.directedDir = {odd(r, std::sin(yaw)), r.chance(90) ? 0.0f : r.uni(-0.2f, 0.2f), odd(r, std::cos(yaw))};
      if (r.chance(15)) {
        const float z[4] = {0.0f, -0.0f, NAN, -NAN};
        oh.directedDir = {z[r.next() % 4], z[r.next() % 4], z[r.next() % 4]};
      }
    }
    const Vec3 fwd{std::sin(yaw), 0.0f, std::cos(yaw)}, side{std::cos(yaw), 0.0f, -std::sin(yaw)};
    oh.cand2Count = r.chance(3) ? 0 : 1 + uint32_t(r.next() % 24);
    float along = r.uni(-0.5f, 1.0f);
    for (uint32_t j = 0; j < oh.cand2Count; ++j) {
      SegCandidate& c = oh.cand2[j];
      for (size_t b = 0; b < sizeof c; ++b) reinterpret_cast<uint8_t*>(&c)[b] = uint8_t(r.next());
      along += r.chance(30) ? 0.0f : r.uni(0, 0.7f);
      const float lat = r.uni(-1.5f, 1.5f), dy = r.uni(0, 3.5f), ahead = along + r.uni(-0.3f, 0.3f);
      c.e.point = {odd(r, hero.x + ahead * fwd.x + lat * side.x), odd(r, hero.y + dy), hero.z + ahead * fwd.z + lat * side.z};
      const float sa = yaw + r.uni(-1.2f, 1.2f);
      c.e.side = {std::sin(sa), 0.0f, std::cos(sa)};
      c.e.flag = r.chance(50) ? 0 : 1;
      c.along = odd(r, along);
      CandidateScore& sc = oh.score2[j];
      for (size_t b = 0; b < sizeof sc; ++b) reinterpret_cast<uint8_t*>(&sc)[b] = uint8_t(r.next());
      sc.markup = r.chance(75) ? 0 : uint32_t(r.next());
      sc.flags = r.chance(70) ? kScoreFlag4 : uint32_t(r.next() & r.next() & r.next());
      if (r.chance(80)) sc.flags &= ~(kScorePairMask | kScoreAhead);
      sc.kind = r.chance(30) ? 4 : uint8_t(r.next() % 8);
      sc.point = {c.e.point.x + r.uni(-1, 1), c.e.point.y, c.e.point.z + r.uni(-1, 1)};
    }
    for (int b = 0; b < 4; ++b) g_markup[0x12e + b] = r.chance(40) ? 0 : uint8_t(r.next());
    for (size_t b = offsetof(FreeRunTargeting, meleeVault); b < offsetof(FreeRunTargeting, directedTarget); ++b)
      reinterpret_cast<uint8_t*>(&oh)[b] = uint8_t(r.next());
    *g_frame = uint32_t(r.next());
    std::memcpy(&ph, &oh, sizeof oh);
    g_log[0].clear(), g_log[1].clear();
    const uint32_t base = g_nextSweep;
    o_vault(&oh, &cfg);
    g_nextSweep = base;
    SelectMeleeVault(ph, cfg, world);
    vaults += ph.meleeVault.found;
    toEntity += ph.meleeVault.found && entity_of(ph.meleeVaultEntity);
    unset += ph.meleeVaultFrame != *g_frame;
    mask_unwritten(oh.meleeVault), mask_unwritten(ph.meleeVault);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&ph), sizeof ph}, {reinterpret_cast<const uint8_t*>(&oh), sizeof oh},
               "melee vault state", i);
    k.eq_bytes(g_log[0], g_log[1], "melee vault calls", i);
  }
  std::fprintf(stderr, "SelectMeleeVault: %d cases, %d found (%d toward an entity), %d without a request\n", n, vaults,
               toEntity, unset);

  // ClearOfLedgesBeyond / ClearOfLedgesAbove: earlier candidates near the hero-target line, some above or below it.
  auto o_beyond = o.fn<MSABI uint8_t (*)(const FreeRunTargeting*, const FitRequest*, FitTarget*)>(0x10a5640);
  auto o_above = o.fn<MSABI uint8_t (*)(const FreeRunTargeting*, const FitRequest*, const FitTarget*)>(0x10a6070);
  int beyondPass = 0, abovePass = 0;
  for (int i = 0; i < n; ++i) {
    FitRequest rq{};
    rq.origin = {odd(r, r.uni(-500, 500)), odd(r, r.uni(0, 200)), odd(r, r.uni(-500, 500))};
    const float yaw = r.uni(-3.2f, 3.2f);
    rq.dir = {odd(r, std::sin(yaw)), r.chance(80) ? 0.0f : odd(r, r.uni(-0.3f, 0.3f)), odd(r, std::cos(yaw))};
    if (r.chance(1)) rq.dir.x = rq.dir.z = 0.0f;
    const Vec3 fwd{std::sin(yaw), 0.0f, std::cos(yaw)}, side{std::cos(yaw), 0.0f, -std::sin(yaw)};
    const auto at = [&](float a, float l, float y) {
      return Vec3{rq.origin.x + a * fwd.x + l * side.x, rq.origin.y + y, rq.origin.z + a * fwd.z + l * side.z};
    };
    FitTarget t;
    for (size_t b = 0; b < sizeof t; ++b) reinterpret_cast<uint8_t*>(&t)[b] = uint8_t(r.next());
    const float ta = r.uni(0.3f, 10), tl = r.uni(-1, 1), ty = r.uni(-1.5f, 4);
    t.point = at(ta, tl, ty);
    t.point = {odd(r, t.point.x), odd(r, t.point.y), odd(r, t.point.z)};
    t.index = r.chance(5) ? 0 : 1 + uint32_t(r.next() % 24);
    h.fit.clear = r.chance(70) ? 0 : uint8_t(1 + r.next() % 255);
    h.fit.index = r.chance(50) ? t.index : uint32_t(r.next() % 32);
    for (uint32_t j = 0; j < t.index; ++j) {
      const float f = r.uni(-0.2f, 1.3f), a = r.chance(50) ? ta * f : r.uni(-1, 12);
      const float l = r.chance(70) ? tl * f + r.uni(-0.7f, 0.7f) : r.uni(-3, 3);
      const float y = r.chance(50) ? ty + r.uni(-0.6f, 3.0f) : r.chance(50) ? ty * f + r.uni(-2, 2) : r.uni(-3, 4);
      const Vec3 q = at(a, l, y);
      h.cand[j].e.point = {odd(r, q.x), odd(r, q.y), odd(r, q.z)};
      h.score[j].flags = (r.chance(50) ? kScoreAhead : 0) | (r.chance(15) ? 1u << (6 + r.next() % 4) : 0) |
                         (r.chance(10) ? kScoreFlagE : 0) | (r.chance(30) ? uint32_t(r.next()) & 0x1c36 : 0);
    }
    FitTarget ot = t, pt = t;
    const bool ob = o_beyond(&h, &rq, &ot) != 0, pb = ClearOfLedgesBeyond(h, rq, pt);
    k.eq_u32(pb, ob, "beyond", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&pt), sizeof pt}, {reinterpret_cast<const uint8_t*>(&ot), sizeof ot},
               "beyond target", i);
    const bool oa = o_above(&h, &rq, &t) != 0, pa = ClearOfLedgesAbove(h, rq, t);
    k.eq_u32(pa, oa, "above", i);
    beyondPass += ob, abovePass += oa;
  }
  std::fprintf(stderr, "ClearOfLedgesBeyond: %d cases, %d clear; ClearOfLedgesAbove: %d clear\n", n, beyondPass,
               abovePass);

  // InsertTarget: lists of up to 4 entries and new fits, often in the direction of an entry and near the config's
  // distance breakpoints.
  o.exe.patch_jump(0x10a06c0, (const void*)&s_config);
  g_cfg = &cfg;
  auto o_insert = o.fn<MSABI uint8_t (*)(const FreeRunTargeting*, const FitRequest*, FitTarget*, TargetRank*, uint32_t,
                                         uint32_t*, const FitResult*)>(0x10a12e0);
  int inserted = 0;
  for (int i = 0; i < n; ++i) {
    for (size_t b = 0; b < sizeof cfg; ++b) reinterpret_cast<uint8_t*>(&cfg)[b] = uint8_t(r.next());
    cfg.rankNear = odd(r, r.chance(3) ? r.uni(0, 2e-4f) : r.uni(0.5f, 3));
    cfg.rankNearScale = odd(r, r.uni(0, 1));
    cfg.rankFull = odd(r, cfg.rankNear + (r.chance(3) ? r.uni(0, 1e-4f) : r.uni(0, 4)));
    cfg.rankMid = odd(r, cfg.rankFull + r.uni(0, 5));
    cfg.rankMidScale = odd(r, r.uni(0.5f, 1.5f));
    cfg.rankFar = odd(r, cfg.rankMid + r.uni(0, 10));
    cfg.rankFarScale = odd(r, r.uni(0, 1));
    const float vy = r.uni(-3.2f, 3.2f), sy = r.uni(-3.2f, 3.2f);
    h.velDir = {odd(r, std::sin(vy)), 0.0f, odd(r, std::cos(vy))};
    h.stickDir = {odd(r, std::sin(sy)), 0.0f, odd(r, std::cos(sy))};
    h.perchHandle = uint32_t(r.next() % 8);
    FitRequest rq{};
    rq.origin = {r.uni(-500, 500), r.uni(0, 200), r.uni(-500, 500)};
    const float yaw = r.uni(-3.2f, 3.2f);
    rq.dir = {odd(r, std::sin(yaw)), r.chance(80) ? 0.0f : r.uni(-0.3f, 0.3f), odd(r, std::cos(yaw))};
    const auto around = [&](float d, float ang, float dy) {
      return Vec3{rq.origin.x + d * std::sin(yaw + ang), rq.origin.y + dy, rq.origin.z + d * std::cos(yaw + ang)};
    };
    static FitTarget olist[4], plist[4];
    static TargetRank oranks[4], pranks[4];
    const uint32_t cap = r.chance(80) ? 4 : 1 + uint32_t(r.next() % 4);
    uint32_t ocount = uint32_t(r.next() % (cap + 1)), pcount;
    for (uint32_t j = 0; j < 4; ++j) {
      FitTarget& t = olist[j];
      TargetRank& rk = oranks[j];
      if (j >= ocount) {
        t = {}, rk = {-1e30f, -1e30f, 1e30f, 0, {}};
        continue;
      }
      for (size_t b = 0; b < sizeof t; ++b) reinterpret_cast<uint8_t*>(&t)[b] = uint8_t(r.next());
      t.point = around(r.uni(0.3f, 12), r.uni(-1.2f, 1.2f), r.uni(-1, 4));
      t.point = {odd(r, t.point.x), odd(r, t.point.y), t.point.z};
      t.index = uint32_t(r.next() % kCandidateCap);
      t.entity = uint32_t(r.next() % 8);
      rk = {odd(r, r.uni(0.55f, 1.05f)), odd(r, r.uni(0, 1.5f)), odd(r, r.uni(0, 12)), uint8_t(r.chance(30)), {}};
    }
    for (uint32_t j = 0; j < kCandidateCap; ++j) h.score[j].flags = r.chance(30) ? kScoreAhead : 0;
    FitResult res;
    for (size_t b = 0; b < sizeof res; ++b) reinterpret_cast<uint8_t*>(&res)[b] = uint8_t(r.next());
    if (ocount && r.chance(60)) {
      const Vec3& e = olist[r.next() % ocount].point;
      const float f = r.uni(0.5f, 1.6f), lat = r.chance(50) ? 0.0f : r.uni(-0.05f, 0.05f);
      res.target.point = {rq.origin.x + (e.x - rq.origin.x) * f + lat, e.y + r.uni(-1, 1.5f),
                          rq.origin.z + (e.z - rq.origin.z) * f - lat};
    } else {
      res.target.point = around(r.uni(0.3f, 12), r.uni(-1.2f, 1.2f), r.uni(-1, 4));
    }
    res.target.point = {odd(r, res.target.point.x), odd(r, res.target.point.y), res.target.point.z};
    const float fy = r.uni(-3.2f, 3.2f);
    res.flatDir = {odd(r, std::sin(fy)), 0.0f, odd(r, std::cos(fy))};
    const float br[] = {cfg.rankNear * 0.5f, cfg.rankNear, cfg.rankFull, cfg.rankMid, cfg.rankFar};
    res.flatDist = odd(r, r.chance(30) ? br[r.next() % 5] + r.uni(-0.01f, 0.01f) : r.uni(0, 14));
    res.target.flagB = r.chance(30) ? 1 : 0;
    std::memcpy(plist, olist, sizeof olist), std::memcpy(pranks, oranks, sizeof oranks), pcount = ocount;
    const bool oi = o_insert(&h, &rq, olist, oranks, cap, &ocount, &res) != 0;
    const bool pi = InsertTarget(h, cfg, rq, plist, pranks, cap, &pcount, res);
    for (uint32_t j = 0; j < 4; ++j) std::memset(oranks[j]._d, 0, 3), std::memset(pranks[j]._d, 0, 3);
    k.eq_u32(pi, oi, "insert", i);
    k.eq_u32(pcount, ocount, "insert count", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(plist), sizeof plist},
               {reinterpret_cast<const uint8_t*>(olist), sizeof olist}, "insert list", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(pranks), sizeof pranks},
               {reinterpret_cast<const uint8_t*>(oranks), sizeof oranks}, "insert ranks", i);
    inserted += oi;
  }
  std::fprintf(stderr, "InsertTarget: %d cases, %d inserted\n", n, inserted);
  k.eq_u32(uint32_t(g_filterErrors), 0, "query filter errors", 0);
  return k.report();
}
