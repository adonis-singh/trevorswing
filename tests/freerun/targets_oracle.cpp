// Oracle test of the HeroFreeRunTargeting target lists (port/freerun/search.cpp) against the originals in
// Spider-Man2.exe: MarkupTarget 0x10a0a70, TargetList 0x109d730 (which runs the original Fit, ClearOfLedges*
// and InsertTarget) and the sweeps phase 0x109c570 (PostProcessChainTarget 0x10a3150 on both lists), over fake
// entities, markup components and path objects in memory and generated candidate lists (with NaN, infinity and
// -0 in some coordinates). The tracker target 0xf2fde0, the entity of an id 0x28a8970, the component lookups
// 0x29bea20 / 0x29bd860 / 0x29bd7b0, the entity ids 0x34d2e50, the markup links 0xf0f1e0 / 0xf0f150 / 0xf0f250,
// the position 0x378800, the curve point 0x310f440, the handle 0x34d2b10, LedgeRef_Build 0xfa5300, the config
// getter 0x10a06c0, Coll_IssueSweep 0x2c00900, Coll_IssueRay 0x2c006d0 and the query filter calls are stubbed over
// that memory and log their arguments; AngleBetween 0x31272c0 runs for real.
// Needs the game files. Usage: freerun_targets_oracle <recordings> <test set> [cases]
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

float odd(Rng& r, float v) {
  if (!r.chance(3)) return v;
  const uint32_t payload = 0x7fc00000u | uint32_t(r.next() & 0x803fffffu);
  float p;
  std::memcpy(&p, &payload, 4);
  const float s[5] = {NAN, -NAN, p, INFINITY, -0.0f};
  return s[r.next() % 5];
}

// A fake entity: +0 path object, +8 / +0xc id bits, +0x58 / +0x80 component lookup bases, +0x88 which lookup the
// engine uses; the test keeps its position (+0xa0), ledge direction (+0xb0) and components (+0xc0, +0xc8) after it.
struct Entity {
  uint8_t b[0x100];
  template <class T>
  T& at(size_t off) {
    return *reinterpret_cast<T*>(b + off);
  }
};
// A fake path object: matrix +0, kind +0x5f, curve +0x80; the test keeps the curve's middle point at +0x90.
struct PathObject {
  uint8_t b[0xa0];
  template <class T>
  T& at(size_t off) {
    return *reinterpret_cast<T*>(b + off);
  }
};
struct Markup {
  uint8_t b[0x140];
  uint32_t count;
  Entity* links[8];
};

constexpr int kEntities = 12;
Entity g_ent[kEntities];
PathObject g_obj[kEntities];
Markup g_markup[3];
uint8_t g_ledgeComp[0x10];
uint8_t g_cache[0x300];
Entity* g_tracker;
uint64_t g_base;
const FreeRunConfig* g_cfg;
using AcosF = MSABI float (*)(float);
AcosF g_acosf;
std::vector<uint8_t> g_log[2];

template <class T>
void val(int who, T v) {
  auto* b = reinterpret_cast<const uint8_t*>(&v);
  g_log[who].insert(g_log[who].end(), b, b + sizeof v);
}

void* component(Entity* e, const void* cls) {
  if (reinterpret_cast<uint64_t>(cls) == g_base + 0xb1f0c00) return e->at<Markup*>(0xc0);
  if (reinterpret_cast<uint64_t>(cls) == g_base + 0xb1f8b70) return e->at<uint8_t>(0xc8) ? g_ledgeComp : nullptr;
  return nullptr;
}
uint32_t link_id(const Entity* e) {
  auto* b = e->b;
  return uint32_t(*reinterpret_cast<const uint16_t*>(b + 8) & 0x7ff) << 20 |
         (*reinterpret_cast<const uint32_t*>(b + 0xc) & 0xfffff);
}
// Candidate handles below 64 name the fake entities, so that the ids of markup links and candidates meet.
uint32_t entity_id(uint64_t h) { return h < 64 ? link_id(&g_ent[h % kEntities]) : uint32_t(h * 0x9e3779b1u); }
Entity* entity_of(uint32_t id) {
  for (Entity& e : g_ent)
    if (link_id(&e) == id) return &e;
  return nullptr;
}
Markup* score_markup(uint32_t h) { return h % 4 ? &g_markup[h % 4 - 1] : nullptr; }
PathObject* kind4(Entity* e) {
  auto* obj = e->at<PathObject*>(0);
  return obj && obj->at<uint8_t>(0x5f) == 4 ? obj : nullptr;
}

MSABI void* s_tracker(const void* x) { return x == g_cache + 0x10 ? g_tracker : reinterpret_cast<void*>(1); }
MSABI Entity* s_entity_of(const uint32_t* id) {
  val(0, *id);
  return entity_of(*id);
}
MSABI uint32_t* s_entity_id(const uint64_t* h, uint32_t* out) {
  val(0, *h);
  *out = entity_id(*h);
  return out;
}
MSABI Markup* s_score_markup(const uint32_t* h) {
  val(0, *h);
  return score_markup(*h);
}
MSABI const FreeRunConfig* s_config(const FreeRunTargeting*) { return g_cfg; }
MSABI float s_acosf(float x) { return std::fabs(x) > 1.0f ? NAN : g_acosf(x); }
MSABI void* s_memset(void* p, int v, size_t n) { return std::memset(p, v, n); }
MSABI void* s_component_list(uint8_t* list, const void* cls) { return component(reinterpret_cast<Entity*>(list - 0x58), cls); }
MSABI void* s_find_component(uint8_t* table, const void* cls) {
  return component(reinterpret_cast<Entity*>(table - 0x80), cls);
}
MSABI uint32_t s_link_count(const Markup* m) { return m->count; }
MSABI Entity* s_link(const Markup* m, uint32_t i) { return m->links[i]; }
MSABI const Vec3* s_position(Entity* e) { return &e->at<Vec3>(0xa0); }
MSABI void s_eval(uint8_t* curve, Vec3* out, float t) {
  val(0, curve), val(0, t);
  *out = reinterpret_cast<PathObject*>(curve - 0x80)->at<Vec3>(0x90);
}
MSABI uint64_t* s_handle(uint64_t* out, Entity* e) {
  *out = reinterpret_cast<uint64_t>(e);
  return out;
}
MSABI void* s_ledgeref(uint8_t* ref, uint64_t handle, float t, uint8_t flag, void* zero) {
  val(0, handle), val(0, t), val(0, flag), val(0, zero);
  *reinterpret_cast<Vec3*>(ref + 0x10) = reinterpret_cast<Entity*>(handle)->at<Vec3>(0xb0);
  return ref;
}

// Markups with up to 8 links, and entities around origin: some with a markup, some with a kind 4 ledge path.
void scene(Rng& r, const Vec3& origin, bool square) {
  for (Markup& m : g_markup) {
    for (uint8_t& b : m.b) b = uint8_t(r.next());
    if (r.chance(50)) m.b[0x131] = 0;
    if (r.chance(50)) m.b[0x12e] = 0;
    m.count = r.chance(5) ? 0 : 1 + uint32_t(r.next() % 8);
    for (Entity*& l : m.links) l = r.chance(8) ? nullptr : &g_ent[r.next() % (r.chance(50) ? 4 : kEntities)];
  }
  for (int j = 0; j < kEntities; ++j) {
    Entity& e = g_ent[j];
    PathObject& obj = g_obj[j];
    for (uint8_t& b : e.b) b = uint8_t(r.next());
    for (uint8_t& b : obj.b) b = uint8_t(r.next());
    e.at<PathObject*>(0) = r.chance(15) ? nullptr : &obj;
    e.at<uint16_t>(0x88) = r.chance(50) ? 0 : uint16_t(1 + r.next() % 100);
    const float a = r.uni(-3.2f, 3.2f), d = r.chance(3) ? 0.0f : r.uni(0, 15);
    const Vec3 p{origin.x + d * std::sin(a), origin.y + r.uni(-3, 6), origin.z + d * std::cos(a)};
    e.at<Vec3>(0xa0) = {odd(r, p.x), odd(r, p.y), odd(r, p.z)};
    if (square && r.chance(70)) e.at<Vec3>(0xa0) = {p.x, p.y, r.chance(70) ? origin.z : p.z};
    const float la = r.uni(-3.2f, 3.2f);
    e.at<Vec3>(0xb0) = {odd(r, std::sin(la)), r.chance(80) ? 0.0f : r.uni(-0.3f, 0.3f), odd(r, std::cos(la))};
    e.at<Markup*>(0xc0) = r.chance(40) ? &g_markup[r.next() % 3] : nullptr;
    e.at<uint8_t>(0xc8) = r.chance(60);
    obj.at<uint8_t>(0x5f) = r.chance(70) ? 4 : uint8_t(r.next() % 8);
    const float yaw = r.uni(-3.2f, 3.2f), c = std::cos(yaw), s = std::sin(yaw);
    Mat4 m{};
    m.r[0] = {c, 0, -s, 0}, m.r[1] = {0, 1, 0, 0}, m.r[2] = {s, 0, c, 0};
    m.r[3] = {p.x + r.uni(-1, 1), p.y + r.uni(-1, 1), p.z + r.uni(-1, 1), 1};
    if (r.chance(10)) m.r[r.next() % 4].x = odd(r, r.uni(-2, 2));
    std::memcpy(obj.b, &m, sizeof m);
    obj.at<Vec3>(0x90) = {odd(r, r.uni(-3, 3)), odd(r, r.uni(-0.5f, 0.5f)), odd(r, r.uni(-3, 3))};
  }
}

// 0xf0f250: whether the markup links the entity id.
bool linked(const Markup* m, uint32_t id) { return (id + uint32_t(m - g_markup)) % 3 == 0; }
MSABI uint8_t s_linked(const Markup* m, uint32_t id) {
  val(0, m), val(0, id);
  return linked(m, id);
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
                        float radius, uint8_t type, const char* name) {
  g_filterErrors += world != g_sweepWorld || type != 2 || (q[0x14] & 1) || !std::strstr(name, "PostProcessChainTarget");
  val(0, int(Validation::ChainTarget)), val(0, *from), val(0, *to), val(0, radius);
  *out = ++g_nextSweep;
  return out;
}
MSABI uint32_t* s_ray(const void* world, uint32_t* out, const uint8_t* q, const Vec3* from, const Vec3* to,
                      uint8_t flag, uint8_t type, const char* name) {
  g_filterErrors += world != g_sweepWorld || type != 2 || flag != 0 || (q[0x14] & 1) ||
                    !std::strstr(name, "PostProcessChainTarget");
  val(0, int(Validation::ChainTarget) | 0x100), val(0, *from), val(0, *to);
  *out = ++g_nextSweep;
  return out;
}

struct World : TargetWorld, ChainWorld {
  uint32_t issueSweep(Validation v, const Vec3& from, const Vec3& to, float radius) override {
    val(1, int(v)), val(1, from), val(1, to), val(1, radius);
    return ++g_nextSweep;
  }
  uint32_t issueRay(Validation v, const Vec3& from, const Vec3& to) override {
    val(1, int(v) | 0x100), val(1, from), val(1, to);
    return ++g_nextSweep;
  }
  bool linked(uint64_t m, uint32_t id) override {
    val(1, reinterpret_cast<const Markup*>(m)), val(1, id);
    return ::linked(reinterpret_cast<const Markup*>(m), id);
  }
  uint32_t entityId(uint64_t handle) override {
    val(1, handle);
    return entity_id(handle);
  }
  uint64_t scoreMarkup(uint32_t handle, uint8_t out[4]) override {
    val(1, handle);
    Markup* m = score_markup(handle);
    if (m) std::memcpy(out, m->b + 0x12e, 4);
    return reinterpret_cast<uint64_t>(m);
  }
  uint64_t trackerTarget() override { return reinterpret_cast<uint64_t>(g_tracker); }
  uint64_t entityOf(uint32_t id) override {
    val(1, id);
    return reinterpret_cast<uint64_t>(entity_of(id));
  }
  uint64_t markup(uint64_t entity, uint8_t bytes[4]) override {
    auto* m = reinterpret_cast<Entity*>(entity)->at<Markup*>(0xc0);
    if (m) std::memcpy(bytes, m->b + 0x12e, 4);
    return reinterpret_cast<uint64_t>(m);
  }
  uint32_t linkCount(uint64_t m) override { return reinterpret_cast<Markup*>(m)->count; }
  uint64_t link(uint64_t m, uint32_t i) override { return reinterpret_cast<uint64_t>(reinterpret_cast<Markup*>(m)->links[i]); }
  Vec3 position(uint64_t e) override { return reinterpret_cast<Entity*>(e)->at<Vec3>(0xa0); }
  bool ledgeMid(uint64_t entity, Mat4* m, Vec3* local) override {
    auto* e = reinterpret_cast<Entity*>(entity);
    PathObject* obj = kind4(e);
    if (!e->at<uint8_t>(0xc8) || !obj) return false;
    val(1, obj->b + 0x80), val(1, 0.5f);
    std::memcpy(m, obj->b, sizeof *m);
    *local = obj->at<Vec3>(0x90);
    return true;
  }
  uint32_t linkId(uint64_t entity) override { return link_id(reinterpret_cast<Entity*>(entity)); }
  Vec3 ledgeDir(uint64_t entity, float t) override {
    val(1, entity), val(1, t), val(1, uint8_t(0)), val(1, static_cast<void*>(nullptr));
    return reinterpret_cast<Entity*>(entity)->at<Vec3>(0xb0);
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 100000;
  ts::Checker k{"freerun_targets_oracle"};
  Rng r(1);
  g_base = reinterpret_cast<uint64_t>(o.exe.base);

  o.exe.patch_jump(0xf2fde0, (const void*)&s_tracker);
  o.exe.patch_jump(0x28a8970, (const void*)&s_entity_of);
  o.exe.patch_jump(0x29bea20, (const void*)&s_component_list);
  o.exe.patch_jump(0x29bd860, (const void*)&s_find_component);
  o.exe.patch_jump(0xf0f1e0, (const void*)&s_link_count);
  o.exe.patch_jump(0xf0f150, (const void*)&s_link);
  o.exe.patch_jump(0x378800, (const void*)&s_position);
  o.exe.patch_jump(0x310f440, (const void*)&s_eval);
  o.exe.patch_jump(0x34d2b10, (const void*)&s_handle);
  o.exe.patch_jump(0xfa5300, (const void*)&s_ledgeref);
  auto o_markup = o.fn<MSABI uint8_t (*)(const FreeRunTargeting*, const void*, FitTarget*, uint32_t*, const Vec3*,
                                         uint64_t)>(0x10a0a70);

  static FreeRunTargeting h;
  h.cache = reinterpret_cast<uint64_t>(g_cache);
  *reinterpret_cast<uint8_t**>(g_cache + 0x250) = g_cache + 0x10;
  World world;
  int found = 0, middles = 0;
  for (int i = 0; i < n; ++i) {
    const Vec3 origin{r.uni(-500, 500), r.uni(0, 200), r.uni(-500, 500)};
    const float sy = r.uni(-3.2f, 3.2f);
    h.stickDir = {odd(r, std::sin(sy)), r.chance(90) ? 0.0f : r.uni(-0.3f, 0.3f), odd(r, std::cos(sy))};
    // Links straight to the side of a stick (nearly) along z sit within a few ulps of the 90 degree limit.
    const bool square = r.chance(5);
    if (square) h.stickDir = {r.chance(30) ? 0.0f : r.uni(-4e-6f, 4e-6f), 0.0f, 1.0f};
    scene(r, origin, square);
    const auto pick = [&](int pct) { return r.chance(pct) ? &g_ent[r.next() % kEntities] : nullptr; };
    Entity* given = pick(40);
    g_tracker = pick(40);
    h.fit.entity = r.chance(60) ? link_id(&g_ent[r.next() % kEntities]) : uint32_t(r.next());
    h.fit.clear = r.chance(30) ? 0 : uint8_t(1 + r.next() % 255);
    FitTarget oout, pout;
    for (size_t b = 0; b < sizeof oout; ++b) reinterpret_cast<uint8_t*>(&oout)[b] = uint8_t(r.next());
    pout = oout;
    uint32_t ocount = uint32_t(r.next()), pcount = ocount;
    g_log[0].clear(), g_log[1].clear();
    const bool of = o_markup(&h, nullptr, &oout, &ocount, &origin, reinterpret_cast<uint64_t>(given)) != 0;
    const bool pf = MarkupTarget(h, origin, reinterpret_cast<uint64_t>(given), &pout, &pcount, world);
    k.eq_u32(pf, of, "markup found", i);
    k.eq_u32(pcount, ocount, "markup count", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&pout), sizeof pout},
               {reinterpret_cast<const uint8_t*>(&oout), sizeof oout}, "markup target", i);
    k.eq_bytes(g_log[1], g_log[0], "markup calls", i);
    found += of, middles += of && oout.t == 0.5f;
  }
  std::fprintf(stderr, "MarkupTarget: %d cases, %d found (%d at a ledge middle)\n", n, found, middles);

  // TargetList: candidates ascending along dir, some next to an earlier one, facing roughly along dir.
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_score_markup);
  o.exe.patch_jump(0x34d2e50, (const void*)&s_entity_id);
  o.exe.patch_jump(0x10a06c0, (const void*)&s_config);
  g_acosf = o.crt<AcosF>("acosf");
  o.exe.set_import("api-ms-win-crt-math-l1-1-0.dll!acosf", (const void*)&s_acosf);
  o.exe.set_import("vcruntime140.dll!memset", (const void*)&s_memset);
  auto o_list = o.fn<MSABI void (*)(const FreeRunTargeting*, const FreeRunConfig*, const Vec3*, const Vec3*,
                                    FitTarget*, uint32_t*)>(0x109d730);
  static FreeRunConfig cfg;
  g_cfg = &cfg;
  int listed[5] = {}, fallbacks = 0;
  for (int i = 0; i < n; ++i) {
    for (size_t b = 0; b < sizeof cfg; ++b) reinterpret_cast<uint8_t*>(&cfg)[b] = uint8_t(r.next());
    cfg.searchAlong = odd(r, r.uni(2, 8));
    cfg.targetDyMin = odd(r, r.uni(-2, 0));
    cfg.searchDy = odd(r, r.uni(0.5f, 4));
    cfg.targetReachNear = odd(r, r.uni(0, 1.5f)), cfg.searchLateral = odd(r, r.uni(0.5f, 3));
    cfg.targetReachDist = odd(r, r.uni(0, 6)), cfg.targetReachOblique = odd(r, r.uni(0, 1));
    cfg.targetReachNear2 = odd(r, r.uni(0, 1.5f)), cfg.searchLateral2 = odd(r, r.uni(0.5f, 3));
    cfg.targetReachDist2 = odd(r, r.uni(0, 6)), cfg.targetReachOblique2 = odd(r, r.uni(0, 1));
    cfg.rankNear = odd(r, r.uni(0.5f, 3)), cfg.rankNearScale = odd(r, r.uni(0, 1));
    cfg.rankFull = odd(r, cfg.rankNear + r.uni(0, 4)), cfg.rankMid = odd(r, cfg.rankFull + r.uni(0, 5));
    cfg.rankMidScale = odd(r, r.uni(0.5f, 1.5f));
    cfg.rankFar = odd(r, cfg.rankMid + r.uni(0, 10)), cfg.rankFarScale = odd(r, r.uni(0, 1));

    const Vec3 origin{r.uni(-500, 500), r.uni(0, 200), r.uni(-500, 500)};
    const float yaw = r.uni(-3.2f, 3.2f);
    const Vec3 dir{odd(r, std::sin(yaw)), r.chance(90) ? 0.0f : r.uni(-0.2f, 0.2f), odd(r, std::cos(yaw))};
    const Vec3 fwd{std::sin(yaw), 0.0f, std::cos(yaw)}, side{std::cos(yaw), 0.0f, -std::sin(yaw)};
    scene(r, origin, false);
    // Lists where most fits lend a markup link, past the 8 that are kept.
    const bool lend = r.chance(10);
    if (lend) {
      for (Markup& m : g_markup) m.b[0x131] = 1, m.links[0] = &g_ent[r.next() % 4];
      cfg.targetReachOblique = cfg.targetReachOblique2 = 1.0f;
    }
    std::memset(&h, 0, sizeof h);
    h.cache = reinterpret_cast<uint64_t>(g_cache);
    h.perched = !lend && r.chance(20) ? uint8_t(1 + r.next() % 255) : 0;
    h.perchFlagB = r.chance(30) ? uint8_t(1 + r.next() % 255) : 0;
    h.runCount = uint32_t(r.next() % 4);
    const float vy = yaw + r.uni(-2, 2), sy = yaw + r.uni(-1, 1);
    h.velDir = {odd(r, std::sin(vy)), 0.0f, odd(r, std::cos(vy))};
    h.stickDir = {odd(r, std::sin(sy)), 0.0f, odd(r, std::cos(sy))};
    h.perchHandle = entity_id(r.next() % 16);
    h.candCount = r.chance(3) ? 0 : 1 + uint32_t(r.next() % 24);
    float along = r.uni(-0.5f, 1.5f);
    for (uint32_t j = 0; j < h.candCount; ++j) {
      SegCandidate& c = h.cand[j];
      for (size_t b = 0; b < sizeof c; ++b) reinterpret_cast<uint8_t*>(&c)[b] = uint8_t(r.next());
      along += r.chance(30) ? 0.0f : r.uni(0, 0.8f);
      float lat = r.uni(-2, 2), dy = r.uni(-1.5f, 3.0f), ahead = along;
      // Near and level: the fits that stay out of the list and lend their markup's first link.
      if (lend && r.chance(90))
        lat = r.uni(-0.2f, 0.2f), dy = r.uni(-0.2f, 0.4f), ahead = r.uni(1.05f, 1.45f);
      else if (r.chance(25))
        lat = r.uni(-0.5f, 0.5f), dy = r.uni(-0.3f, 0.5f), ahead = r.uni(0.9f, 1.6f);
      if (j && !lend && r.chance(50)) {
        const SegCandidate& p = h.cand[r.chance(60) ? j - 1 : r.next() % j];
        const float pa = (p.e.point.x - origin.x) * fwd.x + (p.e.point.z - origin.z) * fwd.z;
        lat = (p.e.point.x - origin.x) * side.x + (p.e.point.z - origin.z) * side.z + r.uni(-0.6f, 0.6f);
        dy = p.e.point.y - origin.y + r.uni(-1, 2);
        ahead = pa + r.uni(-0.5f, 3);
      }
      c.e.point = {odd(r, origin.x + ahead * fwd.x + lat * side.x), odd(r, origin.y + dy),
                   origin.z + ahead * fwd.z + lat * side.z};
      const float sa = yaw + (lend ? 0.0f : r.chance(20) ? r.uni(-3.2f, 3.2f) : r.uni(-0.6f, 0.6f));
      c.e.side = {std::sin(sa), 0.0f, std::cos(sa)};
      c.e.flag = lend || r.chance(50) ? 0 : 1;
      c.e.handle = r.chance(50) ? r.next() % 4 : r.chance(70) ? r.next() % 16 : r.next();
      c.along = odd(r, along);
      c.lateral = odd(r, r.uni(-1, 2));
      CandidateScore& sc = h.score[j];
      for (size_t b = 0; b < sizeof sc; ++b) reinterpret_cast<uint8_t*>(&sc)[b] = uint8_t(r.next());
      sc.markup = lend ? 1 + uint32_t(r.next() % 3) : uint32_t(r.next());
      sc.flags = lend || r.chance(60) ? kScoreFlag4 : uint32_t(r.next() & r.next() & r.next());
      if (r.chance(30)) sc.flags |= kScoreFlagB;
      if (lend || r.chance(40)) sc.flags |= kScoreTwoSided;
      if (r.chance(20)) sc.flags |= kScoreAhead;
      if (r.chance(80)) sc.flags &= ~kScorePairMask;
      sc.kind = r.chance(30) ? 4 : uint8_t(r.next() % 8);
      sc.point = {c.e.point.x + r.uni(-1, 1), c.e.point.y, c.e.point.z + r.uni(-1, 1)};
    }
    h.fit.clear = r.chance(70) ? 0 : uint8_t(1 + r.next() % 255);
    h.fit.index = uint32_t(r.next() % 24);
    h.fit.entity = r.chance(20) ? link_id(&g_ent[r.next() % kEntities]) : uint32_t(r.next());
    h.stepUp.clear = r.chance(70) ? 0 : uint8_t(1 + r.next() % 255);
    h.stepUp.index = uint32_t(r.next() % 24);
    g_tracker = r.chance(10) ? &g_ent[r.next() % kEntities] : nullptr;

    static FitTarget olist[4], plist[4];
    for (size_t b = 0; b < sizeof olist; ++b) reinterpret_cast<uint8_t*>(olist)[b] = uint8_t(r.next());
    std::memcpy(plist, olist, sizeof olist);
    uint32_t ocount = uint32_t(r.next()), pcount = ocount;
    g_log[0].clear(), g_log[1].clear();
    o_list(&h, &cfg, &origin, &dir, olist, &ocount);
    TargetList(h, cfg, origin, dir, plist, &pcount, world);
    for (FitTarget* l : {olist, plist})
      for (int j = 0; j < 4; ++j)
        std::memset(l[j]._1c, 0, sizeof l[j]._1c), std::memset(l[j]._34, 0, 4), l[j].nearDropoff = 0,
            std::memset(l[j].land, 0, sizeof l[j].land), l[j].dismount = 0, std::memset(l[j]._4d, 0, 3);
    k.eq_u32(pcount, ocount, "list count", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(plist), sizeof plist},
               {reinterpret_cast<const uint8_t*>(olist), sizeof olist}, "list", i);
    k.eq_bytes(g_log[1], g_log[0], "list calls", i);
    ++listed[ocount < 5 ? ocount : 0];
    fallbacks += ocount == 1 && olist[0].prio == 0.0f;
  }
  std::fprintf(stderr, "TargetList: %d cases, by count %d/%d/%d/%d/%d, %d markup targets\n", n, listed[0], listed[1],
               listed[2], listed[3], listed[4], fallbacks);

  // The sweeps phase over one component (the batch passes an array of components and prefetches the next).
  o.exe.patch_jump(0xf0f250, (const void*)&s_linked);
  o.exe.patch_jump(0x2bcdee0, (const void*)&s_query_init);
  o.exe.patch_jump(0x2be4170, (const void*)&s_coll_object);
  o.exe.patch_jump(0x2bd6cd0, (const void*)&s_query_exclude_coll);
  o.exe.patch_jump(0x2bd6bc0, (const void*)&s_query_exclude_actor);
  o.exe.patch_jump(0x2bd6b90, (const void*)&s_query_free);
  o.exe.patch_jump(0x2c00900, (const void*)&s_sweep);
  o.exe.patch_jump(0x2c006d0, (const void*)&s_ray);
  g_sweepWorld = o.exe.ref<const void*>(0x9f57530);
  auto o_sweeps = o.fn<MSABI void (*)(FreeRunTargeting* const*, int)>(0x109c570);
  static FreeRunTargeting oh, ph;
  int swept = 0, chains = 0, trackers = 0, markups = 0;
  for (int i = 0; i < n; ++i) {
    for (size_t b = 0; b < sizeof oh; ++b) reinterpret_cast<uint8_t*>(&oh)[b] = uint8_t(r.next());
    scene(r, {0, 0, 0}, false);
    oh.actor = reinterpret_cast<uint64_t>(g_actor);
    oh.cache = reinterpret_cast<uint64_t>(g_cache);
    oh.compFlags = r.chance(85) ? 1 : uint8_t(r.next());
    const Vec3 hero{odd(r, r.uni(-500, 500)), odd(r, r.uni(0, 200)), odd(r, r.uni(-500, 500))};
    oh.frame.r[3] = {hero.x, hero.y, hero.z, 1.0f};
    oh.stepUp.clear = r.chance(50) ? 0 : uint8_t(1 + r.next() % 255);
    oh.stepUp.point = {odd(r, hero.x + r.uni(-3, 3)), odd(r, hero.y + r.uni(-1, 3)), odd(r, hero.z + r.uni(-3, 3))};
    oh.candCount = r.chance(5) ? 0 : 1 + uint32_t(r.next() % 24);
    float along = r.uni(-0.5f, 1.5f);
    for (uint32_t j = 0; j < oh.candCount; ++j) {
      along += r.chance(20) ? 0.0f : r.uni(0, 3);
      oh.cand[j].along = odd(r, along);
      oh.cand[j].compHandle = uint32_t(r.next() % 4);
    }
    oh.targetCount = uint32_t(r.next() % 5), oh.stepTargetCount = uint32_t(r.next() % 5);
    for (FitTarget* list : {oh.targets, oh.stepTargets}) {
      const Vec3& o = list == oh.targets ? hero : oh.stepUp.point;
      for (int j = 0; j < 4; ++j) {
        FitTarget& t = list[j];
        const float a = r.uni(-3.2f, 3.2f), d = r.chance(3) ? 0.0f : r.uni(0, 6);
        t.point = {odd(r, o.x + d * std::sin(a)), odd(r, o.y + (r.chance(50) ? r.uni(-1, 0.5f) : r.uni(0, 4))),
                   odd(r, o.z + d * std::cos(a))};
        if (r.chance(3)) t.point.x = o.x;
        if (r.chance(3)) t.point.z = o.z;
        t.clear = r.chance(20) ? 0 : uint8_t(1 + r.next() % 255);
        t.twoSided = r.chance(30) ? uint8_t(1 + r.next() % 255) : 0;
        t.index = oh.candCount && r.chance(95) ? uint32_t(r.next() % oh.candCount) : oh.candCount;
        t.entity = r.chance(70) ? link_id(&g_ent[r.next() % kEntities]) : uint32_t(r.next());
      }
    }
    g_tracker = r.chance(40) ? nullptr : &g_ent[r.next() % kEntities];
    std::memcpy(&ph, &oh, sizeof oh);
    FreeRunTargeting* const comps[3] = {&oh, &oh, &oh};
    g_log[0].clear(), g_log[1].clear();
    g_nextSweep = 0;
    o_sweeps(comps, 1);
    g_nextSweep = 0;
    SweepsPhase(ph, world);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&ph), sizeof ph}, {reinterpret_cast<const uint8_t*>(&oh), sizeof oh},
               "sweeps state", i);
    k.eq_bytes(g_log[1], g_log[0], "sweeps calls", i);
    swept += oh.swept == 1 && ph.swept == 1 && !((oh.compFlags & 2) || !(oh.compFlags & 1));
    for (const ChainValidation* c : {oh.targetChains, oh.stepTargetChains})
      for (int j = 0; j < 4; ++j) chains += c[j].issued == 1;
    trackers += g_tracker != nullptr;
    markups += g_tracker && g_tracker->at<Markup*>(0xc0);
  }
  k.eq_u32(uint32_t(g_filterErrors), 0, "query filter errors", 0);
  std::fprintf(stderr, "SweepsPhase: %d cases, %d swept, %d chains issued, %d with a tracker target (%d with a markup)\n",
               n, swept, chains, trackers, markups);
  return k.report();
}
