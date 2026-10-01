// Oracle test of the HeroFreeRunTargeting target list helper MarkupTarget (port/freerun/search.cpp) against the
// original 0x10a0a70 in Spider-Man2.exe, over fake entities, markup components and path objects in memory (with
// NaN, infinity and -0 in some coordinates). The tracker target 0xf2fde0, the fit entity 0x28a8970, the component
// lookups 0x29bea20 / 0x29bd860, the markup links 0xf0f1e0 / 0xf0f150, the position 0x378800, the curve point
// 0x310f440, the handle 0x34d2b10 and LedgeRef_Build 0xfa5300 are stubbed over that memory and log their arguments;
// AngleBetween 0x31272c0 runs for real.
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
Entity* g_fitEntity;
uint64_t g_base;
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
PathObject* kind4(Entity* e) {
  auto* obj = e->at<PathObject*>(0);
  return obj && obj->at<uint8_t>(0x5f) == 4 ? obj : nullptr;
}

MSABI void* s_tracker(const void* x) { return x == g_cache + 0x10 ? g_tracker : reinterpret_cast<void*>(1); }
MSABI void* s_fit_entity(const void*) { return g_fitEntity; }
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

struct World : MarkupWorld {
  uint64_t trackerTarget() override { return reinterpret_cast<uint64_t>(g_tracker); }
  uint64_t fitEntity(const FitTarget&) override { return reinterpret_cast<uint64_t>(g_fitEntity); }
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
  uint32_t entityId(uint64_t entity) override {
    auto* e = reinterpret_cast<Entity*>(entity);
    return uint32_t(e->at<uint16_t>(8) & 0x7ff) << 20 | (e->at<uint32_t>(0xc) & 0xfffff);
  }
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
  o.exe.patch_jump(0x28a8970, (const void*)&s_fit_entity);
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
    for (Markup& m : g_markup) {
      for (uint8_t& b : m.b) b = uint8_t(r.next());
      if (r.chance(50)) m.b[0x131] = 0;
      if (r.chance(50)) m.b[0x12e] = 0;
      m.count = r.chance(5) ? 0 : 1 + uint32_t(r.next() % 8);
      for (Entity*& l : m.links) l = r.chance(8) ? nullptr : &g_ent[r.next() % kEntities];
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
    const auto pick = [&](int pct) { return r.chance(pct) ? &g_ent[r.next() % kEntities] : nullptr; };
    Entity* given = pick(40);
    g_tracker = pick(40);
    g_fitEntity = pick(80);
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
  return k.report();
}
