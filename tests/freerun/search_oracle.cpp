// Oracle test of the HeroFreeRunTargeting search phase Search (port/freerun/search.cpp) against the original
// 0x10a4ca0 in Spider-Man2.exe. Its callees are ported and tested against the originals in the other freerun
// oracles; here the original's calls (config 0x10a06c0, candidates 0x10a00d0, scores 0x10a3a50, directed 0x10a0380,
// fit 0x10a59f0, validations 0x10a2590 / 0x10a1a90, step-up 0x109ec40, target list 0x109d730, melee vault 0x109ddd0)
// are patched to the ports over the same fake world, so the test covers the search's own query box, fit loop,
// dismount tests and call order. Fake path entities carry the test set's curves. The state and the world's call
// log are compared; the kept fit's bytes the fit leaves unwritten (the original's query on the stack) are masked.
// Needs the game files. Usage: freerun_search_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "curves.h"
#include "msm2/freerun.h"
#include "msm2/launch_gather.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::freerun;
using ledgetest::CurveXform;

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

float odd(Rng& r, float v) {
  if (!r.chance(2)) return v;
  const float s[3] = {NAN, INFINITY, -0.0f};
  return s[r.next() % 3];
}

constexpr int kEnts = 24;
constexpr uint64_t kHandle0 = 0x5100000000ull;
constexpr uint32_t kComp0 = 0x7700, kMarkup0 = 0x8800, kId0 = 0x100, kTargetHandle = 0x00300007;
constexpr uint64_t kEntity0 = 0xe000, kMarkupObj0 = 0xf000;

struct Ent {
  const CurveXform* x;
  bool comp;
  uint32_t flags78;
  uint64_t pathFlags;
  uint8_t kind;
  bool markup;
  uint32_t f1c;
  bool f133;
  uint8_t markupBytes[4];
  Vec3 pos;
  uint32_t links;
  uint32_t link[3];
  bool ledgeMid;
  Vec3 mid, ledgeDir;
};
Ent g_ent[kEnts];
uint64_t g_tracker;
Vec3 g_targetPos;
bool g_targetResolves;
uint32_t g_frame, g_handle;
std::vector<uint8_t> g_log;

template <class T>
void val(T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  g_log.insert(g_log.end(), b, b + sizeof v);
}
int ent_of(uint64_t handle) {
  return handle >= kHandle0 && handle < kHandle0 + kEnts ? int(handle - kHandle0) : -1;
}
int token_of(uint64_t e, uint64_t base) { return e >= base && e < base + kEnts ? int(e - base) : -1; }

struct World final : SearchWorld {
  const ledge::CurveXform* resolve(uint64_t handle, Vec3* jointOffset) override {
    val(uint8_t(1)), val(handle);
    const int k = ent_of(handle);
    if (k < 0) return nullptr;
    *jointOffset = {};
    return g_ent[k].x;
  }
  bool bind(uint64_t handle, ledge::SegPath* out) override {
    const int k = ent_of(handle);
    if (k < 0) return false;
    *out = {};
    out->comp = g_ent[k].comp;
    if (out->comp) out->compHandle = kComp0 + k, out->flags78 = g_ent[k].flags78, out->owner = g_ent[k].x;
    out->x = g_ent[k].x;
    return true;
  }
  bool targetPosition(uint32_t handle, Vec3* p) override {
    if (handle != kTargetHandle || !g_targetResolves) return false;
    *p = g_targetPos;
    return true;
  }
  bool markup(uint64_t handle, uint32_t* f1c, bool* f133) override {
    const int k = ent_of(handle);
    if (k < 0 || !g_ent[k].markup) return false;
    *f1c = g_ent[k].f1c, *f133 = g_ent[k].f133;
    return true;
  }
  void pathComponent(uint32_t handle, uint64_t* flags78, uint8_t* kind) override {
    const Ent& e = g_ent[handle - kComp0];
    *flags78 = e.pathFlags, *kind = e.kind;
  }
  const ledge::CurveXform* transform(uint64_t handle) override { return g_ent[ent_of(handle)].x; }
  uint32_t entityId(uint64_t handle) override {
    const int k = ent_of(handle);
    return k < 0 ? 0u : kId0 + k;
  }
  uint64_t scoreMarkup(uint32_t handle, uint8_t out[4]) override {
    const int k = int(handle) - int(kMarkup0);
    if (k < 0 || k >= kEnts) return 0;
    std::memcpy(out, g_ent[k].markupBytes, 4);
    return kMarkupObj0 + k;
  }
  uint64_t entityOf(uint32_t id) override {
    val(uint8_t(2)), val(id);
    if (id >= kId0 && id < kId0 + kEnts) return kEntity0 + (id - kId0);
    return id == kTargetHandle && g_targetResolves ? kEntity0 + kEnts : 0;
  }
  Vec3 position(uint64_t entity) override {
    const int k = token_of(entity, kEntity0);
    return k < 0 ? g_targetPos : g_ent[k].pos;
  }
  uint32_t issueSweep(Validation v, const Vec3& from, const Vec3& to, float radius) override {
    val(uint8_t(3)), val(v), val(from), val(to), val(radius);
    return ++g_handle;
  }
  uint32_t issueRay(Validation v, const Vec3& from, const Vec3& to) override {
    val(uint8_t(4)), val(v), val(from), val(to);
    return ++g_handle;
  }
  uint32_t frameCounter() override { return g_frame; }
  uint64_t trackerTarget() override { return g_tracker; }
  uint64_t markup(uint64_t entity, uint8_t bytes[4]) override {
    const int k = token_of(entity, kEntity0);
    if (k < 0 || !g_ent[k].markup) return 0;
    std::memcpy(bytes, g_ent[k].markupBytes, 4);
    return kMarkupObj0 + k;
  }
  uint32_t linkCount(uint64_t m) override { return g_ent[token_of(m, kMarkupObj0)].links; }
  uint64_t link(uint64_t m, uint32_t i) override { return kEntity0 + g_ent[token_of(m, kMarkupObj0)].link[i]; }
  bool ledgeMid(uint64_t entity, Mat4* m, Vec3* local) override {
    const Ent& e = g_ent[token_of(entity, kEntity0)];
    if (!e.ledgeMid) return false;
    *m = {};
    m->r[0].x = m->r[1].y = m->r[2].z = m->r[3].w = 1.0f;
    *local = e.mid;
    return true;
  }
  uint32_t linkId(uint64_t entity) override { return kId0 + uint32_t(token_of(entity, kEntity0)); }
  Vec3 ledgeDir(uint64_t entity, float) override { return g_ent[token_of(entity, kEntity0)].ledgeDir; }
};

World g_world;
FreeRunConfig g_cfg;

MSABI const FreeRunConfig* s_config(void*) { return &g_cfg; }
MSABI void s_candidates(FreeRunTargeting* h, SegCandidate* out, uint32_t* count, uint32_t max, const uint8_t* q) {
  Vec3 origin, dir;
  std::memcpy(&origin, q + 0x18, sizeof origin), std::memcpy(&dir, q + 0x24, sizeof dir);
  ledge::SegQuery pq = ledge::InitQuery();
  ledge::SetLine(pq, origin, dir);
  std::memcpy(&pq.alongMax, q + 0x6c, 5 * sizeof(float));
  pq.flat = q[0x80];
  *count = Candidates(*h, out, max, pq, g_world);
}
MSABI void s_score(FreeRunTargeting* h, CandidateScore* s, SegCandidate* c, uint32_t n) { Score(*h, s, c, n, g_world); }
MSABI void s_directed(FreeRunTargeting* h, const FreeRunConfig* cfg) { DirectedCandidates(*h, *cfg, g_world); }
MSABI uint32_t s_fit(FreeRunTargeting* h, const FitRequest* rq, const SegCandidate* c, const CandidateScore* s,
                     uint32_t index, FitResult* out, uint8_t force) {
  return Fit(*h, *rq, *c, *s, index, out, force, g_world);
}
MSABI void s_launch(FreeRunTargeting* h) { IssueRunLaunchValidation(*h, g_world); }
MSABI void s_step_up(FreeRunTargeting* h, const FreeRunConfig* cfg) { SelectStepUp(*h, *cfg, g_world, g_world); }
MSABI void s_targets(FreeRunTargeting* h, const FreeRunConfig* cfg, const Vec3* origin, const Vec3* dir,
                     FitTarget* out, uint32_t* count) {
  TargetList(*h, *cfg, *origin, *dir, out, count, g_world);
}
MSABI void s_melee_vault(FreeRunTargeting* h, const FreeRunConfig* cfg) { SelectMeleeVault(*h, *cfg, g_world); }
MSABI void s_dismount(FreeRunTargeting* h, const Vec3* dir) { IssueDismountClearableTests(*h, *dir, g_world); }
MSABI void* s_memset(void* d, int c, size_t n) { return std::memset(d, c, n); }

Vec3 unit_dir(Rng& r) {
  const float yaw = r.uni(-3.2f, 3.2f);
  return {std::sin(yaw), r.chance(80) ? 0.0f : r.uni(-0.3f, 0.3f), std::cos(yaw)};
}

// A neighbourhood of curves with components and markups; returns a point on one of them.
Vec3 scene(Rng& r, const std::vector<ledgetest::LoadedCurve>& curves) {
  for (int k = 0; k < kEnts; ++k) {
    Ent& e = g_ent[k];
    e = {};
    e.x = &curves[r.next() % curves.size()].obj->x;
    e.comp = r.chance(95);
    e.flags78 = r.chance(90) ? 0u : uint32_t(r.next());
    e.pathFlags = r.chance(75) ? uint64_t(r.chance(50) ? 0x10 : 0x20) : r.next() & r.next() & r.next();
    e.kind = r.chance(80) ? 0 : r.chance(50) ? 4 : uint8_t(r.next() % 8);
    e.markup = r.chance(60);
    e.f1c = r.chance(90) ? kMarkup0 + k : uint32_t(r.next());
    e.f133 = r.chance(20);
    for (uint8_t& b : e.markupBytes) b = r.chance(50) ? 0 : uint8_t(r.next());
    const Vec3 p = msm2::launch::ControlPointWorld(*e.x, int32_t(r.next() % e.x->curve.npts));
    e.pos = {p.x + r.uni(-1, 1), p.y + r.uni(-1, 1), p.z + r.uni(-1, 1)};
    e.links = uint32_t(r.next() % 4);
    for (uint32_t& l : e.link) l = uint32_t(r.next() % kEnts);
    e.ledgeMid = r.chance(50);
    e.mid = {p.x, p.y, p.z};
    e.ledgeDir = unit_dir(r);
  }
  const CurveXform& near = *g_ent[r.next() % kEnts].x;
  return msm2::launch::ControlPointWorld(near, int32_t(r.next() % near.curve.npts));
}

void random_config(Rng& r) {
  for (size_t b = 0; b < sizeof g_cfg; ++b) reinterpret_cast<uint8_t*>(&g_cfg)[b] = uint8_t(r.next());
  FreeRunConfig& c = g_cfg;
  c.searchAlong = odd(r, r.uni(2, 10)), c.targetDyMin = odd(r, r.uni(-2, 0)), c.searchDy = odd(r, r.uni(0.5f, 4));
  c.launchAlong = odd(r, r.uni(0.5f, 6)), c.launchAlongOverride = odd(r, r.uni(0.5f, 6));
  c.stepUpDy = odd(r, r.uni(0.5f, 3.5f)), c.stepUpAlong = odd(r, r.uni(0.5f, 5));
  c.reachNear = odd(r, r.uni(0.5f, 3)), c.reachFar = odd(r, r.uni(1, 4));
  c.reachDist = odd(r, r.uni(1, 5)), c.reachOblique = odd(r, r.uni(0.3f, 1));
  c.targetReachNear = odd(r, r.uni(0, 1.5f)), c.searchLateral = odd(r, r.uni(0.5f, 3));
  c.targetReachDist = odd(r, r.uni(0, 6)), c.targetReachOblique = odd(r, r.uni(0, 1));
  c.targetReachNear2 = odd(r, r.uni(0, 1.5f)), c.searchLateral2 = odd(r, r.uni(0.5f, 3));
  c.targetReachDist2 = odd(r, r.uni(0, 6)), c.targetReachOblique2 = odd(r, r.uni(0, 1));
  c.directedAlong = odd(r, r.chance(30) ? -r.uni(0, 5) : r.uni(0.5f, 8));
  c.directedLateral = odd(r, r.uni(0, 3)), c.directedDy = odd(r, r.uni(0.5f, 3.5f));
  c.meleeVaultReachNear = odd(r, r.uni(0, 1.5f)), c.meleeVaultReachOblique = odd(r, r.uni(0, 1));
  c.meleeVaultRadius = odd(r, r.chance(30) ? -r.uni(0, 2) : r.uni(0.3f, 4));
  c.meleeVaultAlong = odd(r, r.uni(0.5f, 8));
  c.rankNear = odd(r, r.uni(0.5f, 3)), c.rankNearScale = odd(r, r.uni(0, 1));
  c.rankFull = odd(r, c.rankNear + r.uni(0, 4)), c.rankMid = odd(r, c.rankFull + r.uni(0, 5));
  c.rankMidScale = odd(r, r.uni(0.5f, 1.5f));
  c.rankFar = odd(r, c.rankMid + r.uni(0, 10)), c.rankFarScale = odd(r, r.uni(0, 1));
}

void mask_unwritten(FitTarget& t) {
  std::memset(t._1c, 0, sizeof t._1c), std::memset(t._34, 0, sizeof t._34), std::memset(t.land, 0, sizeof t.land);
  std::memset(t._4d, 0, sizeof t._4d);
  t.prio = t.blockAlong = 0.0f;
  t.flag42 = t.nearDropoff = t.dismount = 0;
}

}  // namespace

int main(int argc, char** argv) {
  if (argc < 3) return 2;
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"freerun_search_oracle"};
  Rng r(1);
  const auto curves = ledgetest::load_curves(argv[1], argv[2]);
  for (auto& c : curves)
    if (c.obj->x.f5c >> 24 != 4) std::abort();

  o.exe.patch_jump(0x10a06c0, (const void*)&s_config);
  o.exe.patch_jump(0x10a00d0, (const void*)&s_candidates);
  o.exe.patch_jump(0x10a3a50, (const void*)&s_score);
  o.exe.patch_jump(0x10a0380, (const void*)&s_directed);
  o.exe.patch_jump(0x10a59f0, (const void*)&s_fit);
  o.exe.patch_jump(0x10a2590, (const void*)&s_launch);
  o.exe.patch_jump(0x109ec40, (const void*)&s_step_up);
  o.exe.patch_jump(0x109d730, (const void*)&s_targets);
  o.exe.patch_jump(0x109ddd0, (const void*)&s_melee_vault);
  o.exe.patch_jump(0x10a1a90, (const void*)&s_dismount);
  o.exe.set_import("vcruntime140.dll!memset", (const void*)&s_memset);
  if (o.exe.ref<float>(0x99c9a88) != kFlatBlend0 || o.exe.ref<float>(0x99c9a8c) != kFlatBlend1) std::abort();
  auto o_search = o.fn<MSABI void (*)(FreeRunTargeting*)>(0x10a4ca0);

  static FreeRunTargeting oh, ph;
  int n_fit = 0, n_perched = 0, n_targets = 0, n_dismount = 0, n_step = 0, n_vault = 0, n_cand = 0;
  for (int i = 0; i < n; ++i) {
    const Vec3 p = scene(r, curves);
    random_config(r);
    for (size_t b = 0; b < sizeof oh; ++b) reinterpret_cast<uint8_t*>(&oh)[b] = uint8_t(r.next());
    const float dy = r.chance(60) ? r.uni(-0.25f, 0.42f) : r.uni(-2.5f, 1.0f);
    const float back = r.uni(0, 4), yaw = r.uni(-3.2f, 3.2f);
    oh.stickDir = unit_dir(r);
    if (r.chance(70)) oh.stickDir = {std::sin(yaw), r.chance(80) ? 0.0f : r.uni(-0.2f, 0.2f), std::cos(yaw)};
    const float side = r.chance(50) ? r.uni(-0.3f, 0.3f) : r.uni(-1.5f, 1.5f);
    const Vec3 hero{odd(r, p.x - oh.stickDir.x * back + oh.stickDir.z * side), p.y - dy,
                    odd(r, p.z - oh.stickDir.z * back - oh.stickDir.x * side)};
    oh.frame = {};
    oh.frame.r[0].x = oh.frame.r[1].y = oh.frame.r[2].z = 1.0f;
    oh.frame.r[3] = {hero.x, hero.y, hero.z, 1.0f};
    const Vec3 overrides[3] = {{NAN, 0.0f, -0.0f}, {0.0f, hero.y, 0.0f}, hero};
    oh.pointOverride = r.chance(80) ? Vec3{} : overrides[r.next() % 3];
    if (r.chance(2)) oh.stickDir = {odd(r, oh.stickDir.x), odd(r, oh.stickDir.y), odd(r, oh.stickDir.z)};
    oh.flag114 = r.chance(50);
    oh.runCount = uint32_t(r.next() % 4);
    oh.perched = r.chance(35);
    oh.perchFlagB = r.chance(30);
    oh.pathCount = r.chance(3) ? 0 : uint32_t(r.next() % (kListCap + 1));
    for (uint32_t j = 0; j < oh.pathCount; ++j) {
      Entry& e = oh.paths[j];
      e.handle = r.chance(95) ? kHandle0 + r.next() % kEnts : r.next();
      const float a = r.uni(-3.2f, 3.2f);
      e.side = {odd(r, std::sin(a)), 0.0f, std::cos(a)};
      e.tangent = {e.side.z, 0.0f, -e.side.x};
      e.extra = {};
      e.flag = r.chance(80) ? 0 : 1;
    }
    const int mode = int(r.next() % 3);
    oh.directedTarget = mode == 0 ? 0u : r.chance(85) ? kTargetHandle : uint32_t(r.next());
    oh.directedDir = r.chance(10) ? Vec3{0.0f, 0.0f, 0.0f} : unit_dir(r);
    g_targetResolves = r.chance(90);
    g_targetPos = {hero.x + r.uni(-6, 6), hero.y + r.uni(-2, 2), hero.z + r.uni(-6, 6)};
    g_tracker = r.chance(70) ? 0 : kEntity0 + r.next() % kEnts;
    g_frame = uint32_t(r.next());
    std::memcpy(&ph, &oh, sizeof oh);

    g_log.clear(), g_handle = 0;
    o_search(&oh);
    const std::vector<uint8_t> olog = std::move(g_log);
    g_log.clear(), g_handle = 0;
    Search(ph, g_cfg, g_world);

    n_cand += oh.candCount;
    n_fit += oh.fit.found;
    n_perched += oh.perched;
    n_targets += oh.targetCount != 0;
    n_dismount += oh.dismount;
    n_step += oh.stepTargetCount != 0;
    n_vault += oh.meleeVault.found;
    mask_unwritten(oh.fit), mask_unwritten(ph.fit);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&ph), sizeof ph}, {reinterpret_cast<const uint8_t*>(&oh), sizeof oh},
               "state", i);
    k.eq_bytes(g_log, olog, "world calls", i);
  }
  std::fprintf(stderr,
               "Search: %d cases, %d candidates, %d run-launch fits, %d perched, %d with targets, %d dismount tests, "
               "%d step-up target lists, %d melee vault targets\n",
               n, n_cand, n_fit, n_perched, n_targets, n_dismount, n_step, n_vault);
  return k.report();
}
