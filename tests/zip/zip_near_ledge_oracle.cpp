// Oracle test of the near-ledge gather (port/zip/near_ledge.cpp): the original 0x11429c0 with its builders
// 0x1150860 / 0x11504f0 / 0x114ff00 and their real helpers (0x29e7250, 0x310f440, 0x795640, 0x429df0, 0x424bc0,
// 0x144eba0, 0x1147f70, 0x1141450), IssueOverTest 0x1457670 (with 0x1458040) and the type-3 selection 0x11486e0
// (with 0x14582a0) from Spider-Man2.exe against the port on the same random states. Patched: the entity,
// component, standing-ledge and hunter-list lookups, the entity handle 0x34d2b10, the LedgeRef refresh 0xfaa060
// and set 0xfaa0a0 (both sides run the port's UpdateRef / SetRef on one fake world), and the collision requests
// and results. Needs the game files.
//
//   zip_near_ledge_oracle [cases]
#include <immintrin.h>

#include <array>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/launch_issue.h"
#include "msm2/wallcrawl_transitions.h"
#include "msm2/zip_near_ledge.h"
#include "oracle.h"
#include "perch_curve.h"

using namespace msm2;
using perchtest::Rng;
using perchtest::TestCurve;

#define MSABI __attribute__((ms_abi))

namespace {

constexpr uint64_t kTargeting = 0x15040, kPool = 0x9b10, kNear = 0x13390, kSlots = 0x14570;
constexpr uint64_t kPick = 0x13b30, kPickCount = 0x14388, kPickIssued = 0x15034;

uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }
void fill(Rng& g, void* p, size_t n) {
  for (size_t i = 0; i < n; ++i) ((uint8_t*)p)[i] = uint8_t(g.r());
}
Vec3 unitXZ(Rng& g) {
  const float a = g.u(-3.14159f, 3.14159f);
  return {__builtin_cosf(a), 0.0f, __builtin_sinf(a)};
}

ts::Oracle* g_o;
uint64_t RVA(uint64_t rva) { return g_o->exe.base + rva; }

// ---- gather world ----------------------------------------------------------------------------------------

constexpr int kEnts = 8;
struct Ent {
  alignas(16) uint8_t raw[0x100];  // zip::PerchEntity at +0; +0x88 word selects the component lookup
  TestCurve curve;
  launch::LedgePathComponent comp;
  bool exists, hasComp;
  uint64_t handle;
};

struct World final : zip::NearLedgeWorld {
  Ent ents[kEnts];
  alignas(16) uint8_t standing[0x40];  // +0x34 entity handle
  bool hasStanding;
  ledge::Entry list[16];
  uint32_t n;

  Ent* byHandle(uint64_t h) {
    for (auto& e : ents)
      if (e.exists && e.handle == h) return &e;
    return nullptr;
  }
  Ent* byRaw(const void* raw) {
    for (auto& e : ents)
      if (e.raw == raw) return &e;
    std::abort();
  }
  const zip::PerchEntity* ent(Ent* e) { return e ? (const zip::PerchEntity*)e->raw : nullptr; }

  const ledge::CurveXform* resolve(uint64_t h, Vec3* off) override {
    *off = {0.0f, 0.0f, 0.0f};
    Ent* e = byHandle(h);
    return e ? &e->curve.o.x : nullptr;
  }
  uint64_t PathHandle(const ledge::CurveXform&) override { std::abort(); }
  const ledge::CurveXform* Path(uint64_t, const launch::LedgePathComponent**) override { std::abort(); }
  const zip::PerchEntity* Standing() override {
    if (!hasStanding) return nullptr;
    uint64_t h;
    std::memcpy(&h, standing + 0x34, 8);
    return ent(byHandle(h));
  }
  const zip::PerchEntity* Entity(uint64_t h, const launch::LedgePathComponent** c) override {
    Ent* e = byHandle(h);
    if (e) *c = e->hasComp ? &e->comp : nullptr;
    return ent(e);
  }
  uint64_t Handle(const zip::PerchEntity& e) override { return byRaw(&e)->handle; }
};
World g_w;

MSABI const uint8_t* s_standing(uint64_t) { return g_w.hasStanding ? g_w.standing : nullptr; }
MSABI const uint8_t* s_resolve(const uint64_t* h) {
  Ent* e = g_w.byHandle(*h);
  return e ? e->raw : nullptr;
}
MSABI const ledge::Entry* s_list(uint64_t, uint32_t idx, uint32_t* n) {
  if (idx != 5) std::abort();
  *n = g_w.n;
  return g_w.list;
}
const launch::LedgePathComponent* comp_of(Ent* e, uint64_t cls) {
  if (cls != RVA(0xb1f8b70)) std::abort();
  return e->hasComp ? &e->comp : nullptr;
}
MSABI const launch::LedgePathComponent* s_comp80(uint8_t* l, uint64_t cls) { return comp_of(g_w.byRaw(l - 0x80), cls); }
MSABI const launch::LedgePathComponent* s_comp58(uint8_t* l, uint64_t cls) { return comp_of(g_w.byRaw(l - 0x58), cls); }
MSABI uint64_t* s_handle(uint64_t* out, const uint8_t* ent) {
  *out = g_w.byRaw(ent)->handle;
  return out;
}
MSABI void s_ref(ledge::Entry* e) { ledge::UpdateRef(*e, g_w); }
MSABI void s_setref(ledge::Entry* e, uint64_t h, float t, uint8_t flag, const Vec3* extra) {
  ledge::SetRef(*e, h, t, flag, extra, g_w);
}
MSABI void s_void() {}

// A hero frame: yawed, 1 in 5 tilted off vertical.
Mat4 hero_frame(Rng& g, const Vec3& H) {
  const Vec3 axis = g.n(5) == 0 ? Norm(g.v(1.0f)) : Vec3{0.0f, 1.0f, 0.0f};
  const Mat3 r = AxisAngleToMat(axis, g.u(-3.14f, 3.14f));
  Mat4 m{};
  for (int k = 0; k < 3; ++k) m.r[k] = {r.r[k].x, r.r[k].y, r.r[k].z, 0.0f};
  m.r[3] = {H.x, H.y, H.z, 1.0f};
  return m;
}

// Ledges around the hero: some through the hero's reach ahead (slots, crawl perch), some below and around
// (perches), some anywhere.
void random_gather(Rng& g, zip::PerchCtx& c, zip::PerchPool& pool, zip::NearLedges& near, zip::LedgeSlot (&slots)[2]) {
  fill(g, &c, sizeof c);
  const Vec3 H = g.v(100.0f);
  c.hero = hero_frame(g, H);
  c.vel = g.n(8) == 0 ? Vec3{0.0f, g.u(-5.0f, 5.0f), 0.0f} : g.v(10.0f);
  const Vec3 st = unitXZ(g);
  c.stick = st;
  c.stickMag = g.n(6) == 0 ? g.u(0.0f, 0.06f) : g.u(0.05f, 1.0f);
  c.side = {st.z, 0.0f, -st.x};
  c.stick3 = g.n(3) == 0 ? unitXZ(g) : Vec3{c.hero.r[2].x, 0.0f, c.hero.r[2].z};
  if (g.n(2)) c.stick3 = Norm(c.stick3);
  c.noNear = g.n(12) == 0;
  c.skipId = uint32_t(g.r());

  const Vec3 f = Norm({c.stick3.x, 0.0f, c.stick3.z});
  const Vec3 across{f.z, 0.0f, -f.x};
  for (int k = 0; k < kEnts; ++k) {
    Ent& e = g_w.ents[k];
    fill(g, e.raw, sizeof e.raw);
    const uint16_t sel = g.n(2);
    std::memcpy(e.raw + 0x88, &sel, 2);
    e.handle = 0x5000 + k;
    e.exists = g.n(12) != 0;
    e.hasComp = g.n(12) != 0;
    const uint32_t mode = g.n(6);
    if (mode == 0) {
      e.curve.make(g, H);
    } else if (mode <= 2) {
      const Vec3 dir = unitXZ(g);
      const Vec3 m = H + dir * g.u(0.0f, 5.0f) + Vec3{0.0f, g.u(-6.0f, 1.0f), 0.0f};
      const Vec3 t = Vec3{dir.z, g.u(-0.3f, 0.3f), -dir.x} * g.u(0.5f, 6.0f);
      e.curve.line(m - t, m + t);
    } else {
      const Vec3 m = H + f * g.u(-0.4f, 1.3f) + across * g.u(-0.8f, 0.8f) + Vec3{0.0f, g.u(-0.5f, 0.6f), 0.0f};
      const float a = g.n(3) == 0 ? 1.5f : 0.3f;
      const float c0 = __builtin_cosf(g.u(-a, a)), s0 = __builtin_sinf(g.u(-a, a));
      const Vec3 d{across.x * c0 - across.z * s0, g.u(-0.05f, 0.05f), across.x * s0 + across.z * c0};
      const float L0 = g.n(3) == 0 ? g.u(0.0f, 0.4f) : g.u(0.2f, 4.0f), L1 = g.n(3) == 0 ? g.u(0.0f, 0.4f) : g.u(0.2f, 4.0f);
      if (g.n(2))
        e.curve.line(m - d * L0, m + d * L1);
      else
        e.curve.line(m + d * L1, m - d * L0);
    }
    ledge::CurveXform& x = e.curve.o.x;
    x.f5c = 4u << 24;
    zip::PerchEntity pe{};
    pe.xform = &x;
    pe.index = uint16_t(g.r());
    pe.serial = uint32_t(g.r());
    std::memcpy(e.raw, &pe, sizeof pe);
    if (g.n(10) == 0) c.skipId = (uint32_t(pe.index & 0x7ff) << 20) | (pe.serial & 0xfffff);
    fill(g, &e.comp, sizeof e.comp);
    e.comp.Flags = (e.comp.Flags & ~0x10040u) | (g.n(8) ? 0x40u : 0u) | (g.n(10) == 0 ? 0x10000u : 0u);
    static constexpr uint8_t kKinds[] = {0, 1, 2, 3, 4, 5, 1, 2, 3, 2, 3, 1, 4, 6, 9, 2, 3};
    e.comp.Kind = kKinds[g.n(sizeof kKinds)];
  }
  g_w.hasStanding = g.n(3) == 0;
  fill(g, g_w.standing, sizeof g_w.standing);
  const uint64_t sh = g.n(2) ? 0x5000 + g.n(kEnts) : g.r();
  std::memcpy(g_w.standing + 0x34, &sh, 8);
  g_w.n = g.n(17);
  for (uint32_t i = 0; i < g_w.n; ++i) {
    ledge::Entry& l = g_w.list[i];
    fill(g, &l, sizeof l);
    l.handle = g.n(10) ? 0x5000 + g.n(kEnts) : g.r();
    l.flag = g.n(2);
    l.extra = g.n(4) == 0 ? g.v(0.2f) : Vec3{0.0f, 0.0f, 0.0f};
  }

  fill(g, &pool, sizeof pool);
  const uint32_t r = g.n(20);
  pool.count = r == 0 ? 0x80 - g.n(3) : g.n(40);
  for (auto& rec : pool.rec) rec.Score = g.u(-1.0f, 2.0f);
  fill(g, &near, sizeof near);
  near.nPerch = g.n(5);
  near.nCrawl = g.n(2);
  for (auto& p : near.perch) p = &pool.rec[g.n(0x80)];
  near.crawl[0] = &pool.rec[g.n(0x80)];
  fill(g, slots, sizeof slots);
  for (auto& s : slots) {
    s.rec.Selected = g.n(2);
    s.rec.Dist = g.u(0.0f, 1.5f);
  }
}

template <class T> T* moved(T* p, const void* from, uint8_t* to) {
  return reinterpret_cast<T*>(to + (reinterpret_cast<const uint8_t*>(p) - reinterpret_cast<const uint8_t*>(from)));
}
// The port state copied into the targeting buffer t, list pointers moved into t.
void to_exe(const zip::PerchPool& p, const zip::NearLedges& n, const zip::LedgeSlot (&s)[2], uint8_t* t) {
  std::memcpy(t + kPool, &p, sizeof p);
  zip::PerchPool& wp = *(zip::PerchPool*)(t + kPool);
  for (auto& q : wp.alt) q = moved(q, &p, t + kPool);
  for (auto& q : wp.near) q = moved(q, &p, t + kPool);
  std::memcpy(t + kNear, &n, offsetof(zip::NearLedges, nCrawl) + 4);
  zip::NearLedges& wn = *(zip::NearLedges*)(t + kNear);
  for (auto& q : wn.perch) q = moved(q, &p, t + kPool);
  wn.crawl[0] = moved(wn.crawl[0], &p, t + kPool);
  std::memcpy(t + kSlots, s, sizeof s);
}
// First differing byte of the exe state against the port (pointers compared as pool indices), or a message.
const char* diff(const zip::PerchPool& p, const zip::NearLedges& n, const zip::LedgeSlot (&s)[2], const uint8_t* t,
                 long* at) {
  const zip::PerchPool& wp = *(const zip::PerchPool*)(t + kPool);
  const zip::NearLedges& wn = *(const zip::NearLedges*)(t + kNear);
  auto idx = [](const launch::PerchRecord* r, const launch::PerchRecord* base) { return r - base; };
  for (int k = 0; k < 4; ++k)
    if (idx(wn.perch[k], wp.rec) != idx(n.perch[k], p.rec)) return *at = k, "perch list";
  if (idx(wn.crawl[0], wp.rec) != idx(n.crawl[0], p.rec)) return *at = 0, "crawl list";
  if (wn.nPerch != n.nPerch || wn.nCrawl != n.nCrawl) return *at = 0, "list counts";
  const uint8_t* a = (const uint8_t*)&p;
  const uint8_t* b = (const uint8_t*)&wp;
  for (size_t o = 0; o < sizeof p; ++o) {
    if (o >= offsetof(zip::PerchPool, alt) && o < offsetof(zip::PerchPool, nAlt)) continue;
    if (o >= offsetof(zip::PerchPool, near) && o < offsetof(zip::PerchPool, nNear)) continue;
    if (a[o] != b[o]) return *at = long(o), "pool";
  }
  for (size_t o = 0; o < sizeof s; ++o)
    if (((const uint8_t*)s)[o] != t[kSlots + o]) return *at = long(o), "slots";
  return nullptr;
}

// ---- collision requests and results ----------------------------------------------------------------------

struct Sweeps final : launch::IssueQueries, launch::SweepQueries {
  std::vector<std::array<uint32_t, 8>> log;
  uint32_t next = 0;
  uint32_t seed = 0;
  alignas(16) uint8_t results[64][16];
  launch::CollHitInfo hits[64];
  uint32_t ids[4];

  uint32_t hash(uint32_t h) const {
    uint32_t x = (h ^ seed) * 0x9e3779b1u;
    return x ^ (x >> 15);
  }
  uint32_t Sweep(const Vec3& a, const Vec3& b, float r) override {
    log.push_back({'s', bits(a.x), bits(a.y), bits(a.z), bits(b.x), bits(b.y), bits(b.z), bits(r)});
    return ++next;
  }
  uint32_t Ray(const Vec3& a, const Vec3& b) override {
    log.push_back({'r', bits(a.x), bits(a.y), bits(a.z), bits(b.x), bits(b.y), bits(b.z), 0});
    return ++next;
  }
  uint64_t Entity(uint32_t) override { std::abort(); }
  uint64_t Component(uint64_t, uint32_t) override { std::abort(); }
  uint64_t CustomLaunchIgnore(uint64_t) override { std::abort(); }
  bool CustomLaunchActive(uint64_t) override { std::abort(); }
  uint64_t CustomLaunchEntity(uint64_t) override { std::abort(); }
  const launch::LaunchShape* Shape(uint64_t) override { std::abort(); }
  void Ignore(uint64_t) override { std::abort(); }
  void Unignore(uint64_t) override { std::abort(); }

  bool Ready(uint32_t h) override { return hash(h) % 100 < 85; }
  uint64_t Result(uint32_t h) override {
    const uint32_t x = hash(h * 3 + 1);
    return x % 2 ? 0 : (uint64_t)results[x % 64];
  }
  uint32_t HitKind(uint64_t res) override { return hash(uint32_t(res)) % 3 == 0 ? 0x40 : 0x10; }
  const launch::CollHitInfo* Hit(uint64_t res) override {
    const uint32_t k = uint32_t((res - (uint64_t)results) / 16);
    return hash(k + 7) % 4 == 0 ? nullptr : &hits[k];
  }
  Vec3 HitPos(uint64_t) override { std::abort(); }
};
Sweeps g_s;

MSABI uint32_t* s_sweep(void*, uint32_t* h, void*, const Vec3* from, const Vec3* to, float radius, uint64_t,
                        const char*) {
  *h = g_s.Sweep(*from, *to, radius);
  return h;
}
MSABI uint32_t* s_ray(void*, uint32_t* h, void*, const Vec3* from, const Vec3* to) {
  *h = g_s.Ray(*from, *to);
  return h;
}
MSABI bool s_ready(const uint32_t* h) { return g_s.Ready(*h); }
MSABI uint64_t s_result(uint32_t* h) {
  const uint64_t r = g_s.Result(*h);
  *h = 0xffff;
  return r;
}
MSABI uint32_t s_hitkind(uint64_t res, int) { return g_s.HitKind(res); }
MSABI const launch::CollHitInfo* s_hit(uint64_t res, int) { return g_s.Hit(res); }

int report(const char* name, uint64_t n, uint64_t bad) {
  std::printf("%s: %llu cases, %llu mismatches -> %s\n", name, (unsigned long long)n, (unsigned long long)bad,
              bad ? "FAIL" : "PASS");
  return bad ? 1 : 0;
}

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  const uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 50000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  g_o = &o;
  o.exe.patch_jump(0xf2f5b0, (const void*)&s_standing);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_resolve);
  o.exe.patch_jump(0xfa1840, (const void*)&s_list);
  o.exe.patch_jump(0x29bd860, (const void*)&s_comp80);
  o.exe.patch_jump(0x29bea20, (const void*)&s_comp58);
  o.exe.patch_jump(0x34d2b10, (const void*)&s_handle);
  o.exe.patch_jump(0xfaa060, (const void*)&s_ref);
  o.exe.patch_jump(0xfaa0a0, (const void*)&s_setref);
  o.exe.patch_jump(0xfa5480, (const void*)&s_void);
  o.exe.patch_jump(0x2c00900, (const void*)&s_sweep);
  o.exe.patch_jump(0x2c006d0, (const void*)&s_ray);
  o.exe.patch_jump(0x2beead0, (const void*)&s_ready);
  o.exe.patch_jump(0x2beea10, (const void*)&s_result);
  o.exe.patch_jump(0x2bf1920, (const void*)&s_hitkind);
  o.exe.patch_jump(0x2bf1720, (const void*)&s_hit);
  int fails = 0;
  static uint8_t tw[kTargeting];
  static zip::PerchPool pp;
  static zip::NearLedges pn;
  static zip::LedgeSlot ps[2];
  alignas(16) static uint8_t cache[0x300];

  // ---- gather 0x11429c0 with its three builders ----
  {
    using Gather = MSABI void (*)(uint8_t*);
    const Gather gather = o.fn<Gather>(0x11429c0);
    Rng g;
    uint64_t bad = 0, full = 0, nType[2] = {}, slotFills = 0, tilted = 0;
    for (uint64_t i = 0; i < N; ++i) {
      zip::PerchCtx c;
      random_gather(g, c, pp, pn, ps);
      fill(g, tw, kTargeting);
      std::memcpy(tw + 0x40, &c, sizeof c);
      const uint64_t cp = (uint64_t)cache;
      std::memcpy(tw + 0x48, &cp, 8);
      std::memcpy(&c, tw + 0x40, sizeof c);
      to_exe(pp, pn, ps, tw);
      const uint32_t before = pp.count;
      const uint8_t sel0 = ps[0].rec.Selected, sel1 = ps[1].rec.Selected;
      const float d0 = ps[0].rec.Dist, d1 = ps[1].rec.Dist;
      gather(tw);
      zip::GatherNearLedges(c, pp, pn, ps, g_w.list, g_w.n, g_w);
      long at = 0;
      if (const char* what = diff(pp, pn, ps, tw, &at); what && bad++ < 10)
        std::printf("GatherNearLedges case %llu: %s differs at +0x%lx (record %ld +0x%lx), count %u -> %u\n",
                    (unsigned long long)i, what, (unsigned long)at, at / 0x130, (unsigned long)(at % 0x130), before,
                    pp.count);
      for (uint32_t k = before; k < pp.count; ++k) nType[pp.rec[k].Type == 0xc] += 1;
      full += pp.count == 0x80;
      slotFills += (ps[0].rec.Selected && (!sel0 || ps[0].rec.Dist != d0)) +
                   (ps[1].rec.Selected && (!sel1 || ps[1].rec.Dist != d1));
      tilted += wallcrawl::Across({c.hero.r[1].x, c.hero.r[1].y, c.hero.r[1].z}, {0.0f, 1.0f, 0.0f});
    }
    std::printf("(records built: %llu type 3, %llu type 0xc; %llu slot fills; %llu ending full; %llu tilted)\n",
                (unsigned long long)nType[0], (unsigned long long)nType[1], (unsigned long long)slotFills,
                (unsigned long long)full, (unsigned long long)tilted);
    fails += report("zip_near_ledge_oracle_gather", N, bad);
  }

  // ---- IssueOverTest 0x1457670 ----
  {
    using Over = MSABI void (*)(launch::PerchRecord*, void*, const Vec3*, float, uint32_t, uint8_t);
    const Over over = o.fn<Over>(0x1457670);
    alignas(16) static uint8_t req[0x100];
    Rng g;
    g.r.seed(11);
    uint64_t bad = 0;
    for (uint64_t i = 0; i < N; ++i) {
      launch::PerchRecord w, p;
      fill(g, &w, sizeof w);
      const bool tiny = g.n(8) == 0;
      const Vec3 org = g.v(tiny ? 1e-3f : 100.0f);
      const float sc = tiny ? 1e-6f : i % 3 == 0 ? 0.5f : i % 3 == 1 ? 4.0f : 30.0f;
      w.Target = org + g.v(sc);
      if (g.n(20) == 0) w.Target.x = org.x, w.Target.z = org.z;
      if (g.n(40) == 0) w.Target.x = org.x + 1e-9f;
      w.SweepCount = g.n(12);
      p = w;
      const float h = g.n(2) ? 1.0f : g.u(-2.0f, 3.0f);
      const uint32_t flags = g.n(4);
      g_s.log.clear(), g_s.next = 0;
      over(&w, req, &org, h, flags, 0);
      const auto want = std::move(g_s.log);
      g_s.log.clear(), g_s.next = 0;
      launch::IssueOverTest(p, org, h, flags, g_s);
      if ((g_s.log != want || std::memcmp(&w, &p, sizeof w)) && bad++ < 10)
        std::printf("IssueOverTest case %llu: %zu requests (want %zu), record %s\n", (unsigned long long)i,
                    g_s.log.size(), want.size(), std::memcmp(&w, &p, sizeof w) ? "differs" : "same");
    }
    fails += report("zip_near_ledge_oracle_over", N, bad);
  }

  // ---- selection 0x11486e0 ----
  {
    using Select = MSABI const launch::PerchRecord* (*)(uint8_t*, uint32_t*);
    const Select select = o.fn<Select>(0x11486e0);
    Rng g;
    g.r.seed(5);
    uint64_t bad = 0, picked = 0;
    for (uint64_t i = 0; i < N; ++i) {
      fill(g, &pp, sizeof pp);
      fill(g, &pn, sizeof pn);
      pn.nPerch = g.n(5);
      for (auto& q : pn.perch) q = &pp.rec[g.n(0x80)];
      pn.crawl[0] = &pp.rec[0];
      g_s.seed = uint32_t(g.r());
      for (uint32_t k = 0; k < 64; ++k) {
        launch::CollHitInfo& h = g_s.hits[k];
        fill(g, &h, sizeof h);
      }
      for (uint32_t k = 0; k < pn.nPerch; ++k) {
        launch::PerchRecord& r = *pn.perch[k];
        r.Id = uint32_t(g.r());
        for (auto& f : r.SweepFlags) f &= 0xd;
        if (g.n(3) == 0) {
          launch::CollHitInfo& h = g_s.hits[g.n(64)];
          h.Index = uint16_t(r.Id >> 20), h.Serial = r.Id & 0xfffff;
        }
      }
      zip::PerchPick pick;
      fill(g, &pick, sizeof pick);
      pick.issued = g.n(4) != 0;
      fill(g, tw, kTargeting);
      to_exe(pp, pn, ps, tw);
      std::memcpy(tw + kPick, &pick.rec, sizeof pick.rec);
      std::memcpy(tw + kPickCount, &pick.count, 4);
      tw[kPickIssued] = pick.issued;
      uint32_t wn = 0x7777;
      const launch::PerchRecord* wr = select(tw, &wn);
      const launch::PerchRecord* pr = zip::SelectNearPerch(pn, pick, g_s);
      long at = 0;
      const char* what = diff(pp, pn, ps, tw, &at);
      uint32_t wcount;
      std::memcpy(&wcount, tw + kPickCount, 4);
      const bool ok = !what && (wr != nullptr) == (pr != nullptr) && wn == pick.count && wcount == pick.count &&
                      tw[kPickIssued] == pick.issued && !std::memcmp(tw + kPick, &pick.rec, sizeof pick.rec);
      if (!ok && bad++ < 10)
        std::printf("SelectNearPerch case %llu: %s at +0x%lx, count %u/%u, picked %d/%d\n", (unsigned long long)i,
                    what ? what : "pick", (unsigned long)at, pick.count, wcount, pr != nullptr, wr != nullptr);
      picked += pr != nullptr;
    }
    std::printf("(%llu picked)\n", (unsigned long long)picked);
    fails += report("zip_near_ledge_oracle_select", N, bad);
  }
  return fails;
}
