// Oracle test of the traversal perch gather and issue (port/zip/webzip_perch.cpp): runs the original gather
// 0x1142750 with its builders 0x1150be0 / 0x114f6c0 (and their real helpers 0x39c130, 0x1152e20, 0x1456b40,
// 0x1141450) and the perch sweep issue 0x1149db0 (with 0x1457130, 0x1457440, 0x1457590, 0x1458040,
// 0x3126910) from Spider-Man2.exe (CRT imports bound to Wine's ucrtbase.dll) against the port on the same
// random states, and compares the record pool, both ranked lists and every collision request and ignore.
// Patched: entity, component and hunter-list lookups, collision requests, and the ledge point lookup 0xfa1470 /
// refresh 0xfaa060, which both sides run through the port's LedgeAtRef / UpdateRef on one fake world (those
// are checked by zip_perch_oracle and zip_perch_test). Needs the game files.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/zip_perch.h"
#include "perch_curve.h"

using namespace msm2;
using perchtest::Rng;
using perchtest::TestCurve;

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

void patch_call(uint64_t site, void* target) {
  static uint8_t* page = nullptr;
  static int used = 0;
  if (!page) {
    page = (uint8_t*)mmap((void*)(g_exe.base - 0x10000), 0x1000, PROT_READ | PROT_WRITE | PROT_EXEC,
                          MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
    if (page != (uint8_t*)(g_exe.base - 0x10000)) {
      std::perror("trampoline mmap");
      std::abort();
    }
  }
  uint8_t* t = page + used;
  used += 16;
  t[0] = 0x48, t[1] = 0xb8;
  std::memcpy(t + 2, &target, 8);
  t[10] = 0xff, t[11] = 0xe0;
  uint8_t* s = (uint8_t*)RVA(site);
  if (s[0] != 0xe8) {
    std::fprintf(stderr, "no call at %llx\n", (unsigned long long)site);
    std::abort();
  }
  int32_t rel = int32_t((uint64_t)t - (uint64_t)(s + 5));
  std::memcpy(s + 1, &rel, 4);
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
  *(int*)RVA(0xaabb8b0) = 6;
}

alignas(16) uint8_t g_teb[0x2000];
void thread_setup() {
  _mm_setcsr(_mm_getcsr() | 0x8040);
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }
void fill(Rng& g, void* p, size_t n) {
  for (size_t i = 0; i < n; ++i) ((uint8_t*)p)[i] = uint8_t(g.r());
}
Vec3 unitXZ(Rng& g) {
  const float a = g.u(-3.14159f, 3.14159f);
  return {__builtin_cosf(a), 0.0f, __builtin_sinf(a)};
}
Vec3 rotXZ(const Vec3& d, float a) {
  const float c = __builtin_cosf(a), s = __builtin_sinf(a);
  return {d.x * c - d.z * s, 0.0f, d.x * s + d.z * c};
}

constexpr uint64_t kTargeting = 0x15040;
constexpr uint64_t kPool = 0x9b10;

// ---- gather world: entities with a LedgePath curve, the hunter list, the standing entity ----------------

constexpr int kEnts = 8;
struct GatherEnt {
  alignas(16) uint8_t raw[0x100];  // zip::PerchEntity at +0; +0x88 word: component list selector
  TestCurve curve;
  launch::LedgePathComponent comp;
  bool exists, hasComp;
  uint64_t handle;
};

struct GatherWorld final : zip::PerchWorld {
  GatherEnt ents[kEnts];
  alignas(16) uint8_t standing[0x40];  // +0x34 entity handle
  bool hasStanding;
  ledge::Entry list[16];
  uint32_t n;
  uint64_t ledgeCalls = 0, ledgeHits = 0;

  GatherEnt* byHandle(uint64_t h) {
    for (auto& e : ents)
      if (e.exists && e.handle == h) return &e;
    return nullptr;
  }
  const zip::PerchEntity* ent(GatherEnt* e) { return e ? (const zip::PerchEntity*)e->raw : nullptr; }
  const launch::LedgePathComponent* comp(GatherEnt* e) { return e->hasComp ? &e->comp : nullptr; }
  const ledge::CurveXform* xform(GatherEnt* e) { return ((const zip::PerchEntity*)e->raw)->xform; }

  const ledge::CurveXform* resolve(uint64_t h, Vec3* off) override {
    *off = {0.0f, 0.0f, 0.0f};
    GatherEnt* e = byHandle(h);
    return e ? xform(e) : nullptr;
  }
  uint64_t PathHandle(const ledge::CurveXform& x) override {
    for (auto& e : ents)
      if (&e.curve.o.x == &x) return e.handle;
    std::abort();
  }
  const ledge::CurveXform* Path(uint64_t h, const launch::LedgePathComponent** c) override {
    GatherEnt* e = byHandle(h);
    if (!e || !e->hasComp) return nullptr;
    const ledge::CurveXform* x = xform(e);
    if (!x || x->f5c >> 24 != 4) return nullptr;
    *c = &e->comp;
    return x;
  }
  const zip::PerchEntity* Standing() override {
    if (!hasStanding) return nullptr;
    uint64_t h;
    std::memcpy(&h, standing + 0x34, 8);
    return ent(byHandle(h));
  }
  const zip::PerchEntity* Entity(uint64_t h, const launch::LedgePathComponent** c) override {
    GatherEnt* e = byHandle(h);
    if (e) *c = comp(e);
    return ent(e);
  }
};
GatherWorld g_gw;

MSABI const uint8_t* o_standing(uint64_t) { return g_gw.hasStanding ? g_gw.standing : nullptr; }
MSABI const uint8_t* o_resolve(const uint64_t* h) {
  GatherEnt* e = g_gw.byHandle(*h);
  return e ? e->raw : nullptr;
}
MSABI const ledge::Entry* o_list(uint64_t, uint32_t idx, uint32_t* n) {
  if (idx != 2) std::abort();
  *n = g_gw.n;
  return g_gw.list;
}
const launch::LedgePathComponent* gw_comp(GatherEnt* e, uint64_t cls) {
  if (cls != RVA(0xb1f8b70)) std::abort();
  return g_gw.comp(e);
}
MSABI const launch::LedgePathComponent* o_comp80(uint8_t* l, uint64_t cls) {
  return gw_comp((GatherEnt*)(l - 0x80), cls);
}
MSABI const launch::LedgePathComponent* o_comp58(uint8_t* l, uint64_t cls) {
  return gw_comp((GatherEnt*)(l - 0x58), cls);
}
MSABI bool o_ledgeat(ledge::Entry* out, const ledge::Entry* src, const Vec3* P, const Vec3* d, uint32_t mode,
                     uint64_t) {
  ++g_gw.ledgeCalls;
  const bool hit = zip::LedgeAtRef(*out, *src, *P, *d, mode, g_gw);
  g_gw.ledgeHits += hit;
  return hit;
}
MSABI void o_ref(ledge::Entry* e) { ledge::UpdateRef(*e, g_gw); }

// A state where the builders often accept: ledges across the velocity / stick a few metres away.
void random_gather(Rng& g, zip::PerchCtx& c, zip::PerchPool& pool) {
  fill(g, &c, sizeof c);
  const Vec3 H = g.v(100.0f);
  c.hero = {};
  c.hero.r[0].x = c.hero.r[1].y = c.hero.r[2].z = 1.0f;
  c.hero.r[3] = {H.x, H.y, H.z, 1.0f};
  const Vec3 dir = unitXZ(g);
  const bool close = g.n(4) == 0, grav = !close && g.n(3) == 0;
  c.eye = close ? H + dir * g.u(-3.0f, 1.0f) + Vec3{dir.z, 0.0f, -dir.x} * g.u(-0.3f, 0.3f) +
                      Vec3{0.0f, g.u(0.5f, 2.5f), 0.0f}
                : H + Vec3{g.u(-1.0f, 1.0f), g.u(0.5f, 2.5f), g.u(-1.0f, 1.0f)};
  const float spd = grav ? g.u(6.0f, 14.0f) : g.n(8) == 0 ? g.u(0.0f, 6.0f) : g.u(6.0f, 40.0f);
  const float el = grav ? g.u(-0.9f, 0.4f) : g.u(-0.9f, 0.9f);
  c.vel = {dir.x * spd * __builtin_cosf(el), spd * __builtin_sinf(el), dir.z * spd * __builtin_cosf(el)};
  c.velN = Norm(c.vel);
  c.velDir = dir;
  c.velSide = {dir.z, 0.0f, -dir.x};
  c.speed = Len(c.vel);
  c.speedXZ = Len2(c.vel);
  c.elev = g.n(4) == 0 ? g.u(-90.0f, 90.0f) : g.u(-50.0f, 50.0f);
  const Vec3 st = g.n(4) == 0 ? unitXZ(g) : rotXZ(dir, g.n(3) == 0 ? g.u(-1.2f, 1.2f) : g.u(-0.4f, 0.4f));
  c.stick = c.stick2 = c.stick3 = st;
  c.side = c.side2 = c.side3 = {st.z, 0.0f, -st.x};
  c.camFwd = g.n(5) == 0 ? unitXZ(g) : rotXZ(st, g.u(-0.5f, 0.5f));
  c.cam = {};
  c.cam.r[0] = {c.camFwd.z, 0.0f, -c.camFwd.x, 0.0f};
  c.cam.r[1] = {0.0f, 1.0f, 0.0f, 0.0f};
  c.cam.r[2] = {c.camFwd.x, g.u(-0.3f, 0.3f), c.camFwd.z, 0.0f};
  c.cam.r[3] = {c.eye.x, c.eye.y, c.eye.z, 1.0f};
  c.attach = H + Vec3{g.u(-10.0f, 10.0f), g.u(5.0f, 40.0f), g.u(-10.0f, 10.0f)};
  c.swingY = H.y + g.u(-5.0f, 10.0f);
  c.gravUp = g.u(10.0f, 40.0f);
  c.gravDown = g.n(4) == 0 ? g.u(10.0f, 60.0f) : -g.u(10.0f, 60.0f);
  c.hasZipComp = grav ? g.n(4) == 0 : g.n(2);
  c.hasGravComp = grav || g.n(2);
  c.alt = g.n(5) != 0;
  c.noPerch = g.n(10) == 0;

  for (int k = 0; k < kEnts; ++k) {
    GatherEnt& e = g_gw.ents[k];
    fill(g, e.raw, sizeof e.raw);
    const uint16_t sel = g.n(2);
    std::memcpy(e.raw + 0x88, &sel, 2);
    e.handle = 0x5000 + k;
    e.exists = g.n(10) != 0;
    e.hasComp = g.n(10) != 0;
    if (g.n(3) == 0) {
      e.curve.make(g, H);
    } else {
      const Vec3 fwd = g.n(2) ? dir : st;
      const Vec3 across{fwd.z, 0.0f, -fwd.x};
      const float D = close ? g.u(-3.0f, 3.5f) : grav ? g.u(1.0f, 11.0f) : g.u(1.0f, 18.0f), L = g.u(2.0f, 20.0f);
      const float up = close ? g.u(-4.0f, 4.0f) : grav ? g.u(-3.0f, 7.0f) : g.u(-6.0f, 14.0f);
      const Vec3 m = H + fwd * D + Vec3{0.0f, up, 0.0f} + across * g.u(-L, L) * 0.5f;
      const float a = g.n(4) == 0 ? 1.3f : 0.3f;
      const Vec3 tilt = rotXZ(across, g.u(-a, a)) * (L * 0.5f);
      if (g.n(2))
        e.curve.line(m - tilt, m + tilt);
      else
        e.curve.line(m + tilt, m - tilt);
    }
    ledge::CurveXform& x = e.curve.o.x;
    x.center = g.v(3.0f);
    x.radius = g.u(0.0f, 15.0f);
    x.scale = {g.u(0.5f, 2.0f), g.u(0.5f, 2.0f), g.u(0.5f, 2.0f)};
    x.f5c = (g.n(10) == 0 ? uint32_t(g.n(8)) : 4u) << 24;
    zip::PerchEntity pe{};
    pe.xform = g.n(8) == 0 ? nullptr : &x;
    pe.index = uint16_t(g.r());
    pe.serial = uint32_t(g.r());
    std::memcpy(e.raw, &pe, sizeof pe);
    fill(g, &e.comp, sizeof e.comp);
    static constexpr uint8_t kKinds[] = {0, 1, 2, 3, 6, 9, 1, 2, 3, 6, 9, 4, 5, 7, 8, 11};
    e.comp.Kind = kKinds[g.n(sizeof kKinds)];
  }
  g_gw.hasStanding = g.n(3) == 0;
  fill(g, g_gw.standing, sizeof g_gw.standing);
  const uint64_t sh = g.n(2) ? 0x5000 + g.n(kEnts) : g.r();
  std::memcpy(g_gw.standing + 0x34, &sh, 8);
  g_gw.n = g.n(17);
  for (uint32_t i = 0; i < g_gw.n; ++i) {
    ledge::Entry& l = g_gw.list[i];
    fill(g, &l, sizeof l);
    l.handle = g.n(10) ? 0x5000 + g.n(kEnts) : g.r();
    l.flag = g.n(2);
  }

  fill(g, &pool, sizeof pool);
  const uint32_t r = g.n(20);
  pool.count = r == 0 ? 0x80 - g.n(3) : g.n(40);
  for (auto& rec : pool.rec) rec.Score = g.u(-1.0f, 3.0f);
  pool.nAlt = g.n(5);
  pool.nNear = g.n(3);
  for (auto& p : pool.alt) p = &pool.rec[g.n(0x80)];
  for (auto& p : pool.near) p = &pool.rec[g.n(0x80)];
}

// ---- issue world (as tests/launch/issue_oracle.cpp) --------------------------------------------------

struct Op {
  char kind;  // 's' sweep, 'i' ignore, 'u' unignore
  uint32_t w[8];
  bool operator==(const Op& o) const { return kind == o.kind && std::memcmp(w, o.w, sizeof w) == 0; }
};

struct IssueEnt {
  uint8_t raw[0x100];  // +0x88 word: component list selector
  uint8_t cplTag[16];
  uint32_t id;
  bool exists;
  uint64_t cpl, bl, ign;
};

struct IssueWorld final : launch::IssueQueries {
  IssueEnt ents[6];
  uint32_t handle = 0;
  std::vector<Op> log;

  IssueEnt* byId(uint32_t id) {
    for (auto& e : ents)
      if (e.exists && e.id == id) return &e;
    return nullptr;
  }
  IssueEnt* byCpl(uint64_t cpl) {
    for (auto& e : ents)
      if (e.cpl == cpl) return &e;
    std::abort();
  }
  uint64_t comp(IssueEnt* e, uint64_t cls) {
    if (cls == launch::kClassCustomPointLaunch) return e->cpl;
    if (cls == launch::kClassBendableLine) return e->bl;
    std::fprintf(stderr, "unknown component class %llx\n", (unsigned long long)cls);
    std::abort();
  }
  void put(char kind, std::initializer_list<uint32_t> w) {
    Op o{kind, {}};
    int i = 0;
    for (uint32_t x : w) o.w[i++] = x;
    log.push_back(o);
  }
  uint64_t Entity(uint32_t id) override { return (uint64_t)byId(id); }
  uint64_t Component(uint64_t e, uint32_t cls) override { return comp((IssueEnt*)e, cls); }
  uint64_t CustomLaunchIgnore(uint64_t cpl) override { return byCpl(cpl)->ign; }
  bool CustomLaunchActive(uint64_t) override { std::abort(); }
  uint64_t CustomLaunchEntity(uint64_t) override { std::abort(); }
  const launch::LaunchShape* Shape(uint64_t) override { std::abort(); }
  void Ignore(uint64_t obj) override { put('i', {(uint32_t)obj, (uint32_t)(obj >> 32)}); }
  void Unignore(uint64_t obj) override { put('u', {(uint32_t)obj, (uint32_t)(obj >> 32)}); }
  uint32_t Sweep(const Vec3& a, const Vec3& b, float r) override {
    put('s', {bits(a.x), bits(a.y), bits(a.z), bits(b.x), bits(b.y), bits(b.z), bits(r)});
    return ++handle;
  }
  uint32_t Ray(const Vec3&, const Vec3&) override { std::abort(); }
};
IssueWorld g_iw;

MSABI void* o_entity(const uint32_t* id) { return g_iw.byId(*id); }
MSABI uint64_t o_comp_a(uint8_t* l, uint64_t cls) { return g_iw.comp((IssueEnt*)(l - 0x80), cls - g_exe.base); }
MSABI uint64_t o_comp_b(uint8_t* l, uint64_t cls) { return g_iw.comp((IssueEnt*)(l - 0x58), cls - g_exe.base); }
MSABI uint64_t o_cplign(uint64_t cpl) { return g_iw.byCpl(cpl)->ign; }
MSABI void o_ign(void*, uint64_t obj) { g_iw.Ignore(obj); }
MSABI void o_unign(void*, uint64_t obj) { g_iw.Unignore(obj); }
MSABI uint32_t* o_sweep(void*, uint32_t* h, void*, const Vec3* from, const Vec3* to, float radius, uint64_t,
                        const char*) {
  *h = g_iw.Sweep(*from, *to, radius);
  return h;
}

// ---- helpers ----

int report(const char* name, uint64_t n, uint64_t bad) {
  std::printf("%s: %llu cases, %llu mismatches -> %s\n", name, (unsigned long long)n, (unsigned long long)bad,
              bad ? "FAIL" : "PASS");
  return bad ? 1 : 0;
}

// Copies the port pool into the targeting buffer t, with the list pointers moved into t.
void to_exe(const zip::PerchPool& p, uint8_t* t) {
  std::memcpy(t + kPool, &p, sizeof p);
  zip::PerchPool& w = *(zip::PerchPool*)(t + kPool);
  for (int k = 0; k < 4; ++k) w.alt[k] = &w.rec[p.alt[k] - p.rec];
  for (int k = 0; k < 2; ++k) w.near[k] = &w.rec[p.near[k] - p.rec];
}
// Byte offset of the first difference of the exe pool and the port pool (lists compared as indices), or -1.
long pool_diff(const zip::PerchPool& p, const uint8_t* t) {
  const zip::PerchPool& w = *(const zip::PerchPool*)(t + kPool);
  for (int k = 0; k < 4; ++k)
    if (w.alt[k] - w.rec != p.alt[k] - p.rec) return long(offsetof(zip::PerchPool, alt) + 8 * k);
  for (int k = 0; k < 2; ++k)
    if (w.near[k] - w.rec != p.near[k] - p.rec) return long(offsetof(zip::PerchPool, near) + 8 * k);
  const uint8_t* a = (const uint8_t*)&p;
  const uint8_t* b = (const uint8_t*)&w;
  for (size_t o = 0; o < sizeof p; ++o) {
    if (o >= offsetof(zip::PerchPool, alt) && o < offsetof(zip::PerchPool, nAlt)) continue;
    if (o >= offsetof(zip::PerchPool, near) && o < offsetof(zip::PerchPool, nNear)) continue;
    if (a[o] != b[o]) return long(o);
  }
  return -1;
}

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  const uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 100000;
  load_images();
  thread_setup();
  int fails = 0;
  static uint8_t tw[kTargeting];
  static zip::PerchPool pp;

  // ---- gather 0x1142750 with both builders ----
  {
    patch_call(0x11427b7, (void*)&o_standing);
    for (uint64_t s : {0x11427d8, 0x1142871}) patch_call(s, (void*)&o_resolve);
    patch_call(0x11427fd, (void*)&o_list);
    patch_call(0x114289a, (void*)&o_comp80);
    patch_call(0x11428a5, (void*)&o_comp58);
    for (uint64_t s : {0x1150c51, 0x114f8c1}) patch_call(s, (void*)&o_ledgeat);
    for (uint64_t s : {0x114f8e6, 0x114fb2a}) patch_call(s, (void*)&o_ref);
    if (*(uint8_t*)RVA(0xb223daa) != 0) std::abort();
    using Gather = MSABI void (*)(uint8_t*);
    const Gather gather = (Gather)RVA(0x1142750);
    alignas(16) static uint8_t cache[0x300];
    Rng g;
    uint64_t bad = 0, built = 0, nNear = 0, nAlt = 0, full = 0, nType[2] = {};
    for (uint64_t i = 0; i < N; ++i) {
      zip::PerchCtx c;
      random_gather(g, c, pp);
      fill(g, tw, kTargeting);
      std::memcpy(tw + 0x40, &c, sizeof c);
      const uint64_t cp = (uint64_t)cache;
      std::memcpy(tw + 0x48, &cp, 8);
      std::memcpy(&c, tw + 0x40, sizeof c);
      to_exe(pp, tw);
      const uint32_t before = pp.count;
      gather(tw);
      zip::GatherPerches(c, pp, g_gw.list, g_gw.n, g_gw);
      const long d = pool_diff(pp, tw);
      if (d >= 0 && bad++ < 10)
        std::printf("GatherPerches case %llu: pool +0x%lx (record %ld +0x%lx) differs, count %u -> %u\n",
                    (unsigned long long)i, (unsigned long)(d + kPool), d / 0x130, (unsigned long)(d % 0x130), before,
                    pp.count);
      built += pp.count - before;
      for (uint32_t k = before; k < pp.count; ++k) nType[pp.rec[k].Type == 2] += 1;
      full += pp.count == 0x80;
      const zip::PerchPool& w = *(const zip::PerchPool*)(tw + kPool);
      nNear += w.nNear, nAlt += w.nAlt;
    }
    std::printf("(type 1: %llu, type 2: %llu) ", (unsigned long long)nType[0], (unsigned long long)nType[1]);
    std::printf("(%llu records built, %llu ledge lookups, %llu found, %llu cases ending full; lists hold %llu near "
                "/ %llu alt)\n",
                (unsigned long long)built, (unsigned long long)g_gw.ledgeCalls, (unsigned long long)g_gw.ledgeHits,
                (unsigned long long)full, (unsigned long long)nNear, (unsigned long long)nAlt);
    fails += report("zip_perch_issue_oracle_gather", N, bad);
  }

  // ---- perch sweep issue 0x1149db0 ----
  {
    patch_call(0x1149ec1, (void*)&o_entity);
    patch_call(0x1149ee3, (void*)&o_comp_a);
    patch_call(0x1149eee, (void*)&o_comp_b);
    patch_call(0x1149efb, (void*)&o_cplign);
    patch_call(0x1149f0e, (void*)&o_ign);
    patch_call(0x114a36d, (void*)&o_unign);
    patch_call(0x1457165, (void*)&o_entity);
    patch_call(0x1457187, (void*)&o_comp_a);
    patch_call(0x1457192, (void*)&o_comp_b);
    for (uint64_t s : {0x145727d, 0x1457632}) patch_call(s, (void*)&o_sweep);
    if (*(uint8_t*)RVA(0xb223da9) != 0) std::abort();
    using Issue = MSABI void (*)(uint8_t*, const Vec3*, void*);
    const Issue issue = (Issue)RVA(0x1149db0);
    alignas(16) static uint8_t req[0x100];
    static zip::PerchPick pk;
    Rng g;
    g.r.seed(7);
    uint64_t bad = 0, nSweeps = 0, nIgn = 0;
    for (uint64_t i = 0; i < N; ++i) {
      fill(g, &pp, sizeof pp);
      const float sc = i % 3 == 0 ? 3.0f : i % 3 == 1 ? 15.0f : 40.0f;
      const Vec3 o = g.v(100.0f);
      pp.nAlt = g.n(5);
      for (auto& p : pp.alt) p = &pp.rec[g.n(0x80)];
      for (int k = 0; k < 4; ++k) {
        launch::PerchRecord& r = *pp.alt[k];
        r.Target = o + g.v(sc);
        if (g.n(30) == 0) r.Target = o;
        if (g.n(20) == 0) r.Target.x = o.x, r.Target.z = o.z;
        r.Id = 1000 + g.n(8);
      }
      for (int k = 0; k < 6; ++k) {
        IssueEnt& e = g_iw.ents[k];
        std::memset(&e, 0, sizeof e);
        fill(g, e.raw, sizeof e.raw);
        const uint16_t sel = g.n(2);
        std::memcpy(e.raw + 0x88, &sel, 2);
        e.id = 1000 + k;
        e.exists = g.n(5) != 0;
        e.cpl = g.n(3) == 0 ? (uint64_t)e.cplTag : 0;
        e.ign = g.n(2) ? 0x7000000000ull + k : 0;
        e.bl = g.n(3) == 0 ? 0x6200 + k : 0;
      }
      fill(g, tw, kTargeting);
      to_exe(pp, tw);
      fill(g, &pk, sizeof pk);
      std::memcpy(tw + 0x13ec0, &pk.rec, sizeof pk.rec);
      g_iw.log.clear(), g_iw.handle = 0;
      issue(tw, &o, req);
      const std::vector<Op> want = std::move(g_iw.log);
      g_iw.log.clear(), g_iw.handle = 0;
      zip::IssueAltSweeps(pp, pk, o, g_iw);
      bool ok = g_iw.log.size() == want.size();
      for (size_t k = 0; ok && k < want.size(); ++k) ok = g_iw.log[k] == want[k];
      const long d = pool_diff(pp, tw);
      uint32_t wcount;
      std::memcpy(&wcount, tw + 0x14394, 4);
      ok = ok && d < 0 && wcount == pk.count && tw[0x15030] == pk.issued && tw[0x1503c] == 0;
      if (!ok && bad++ < 10)
        std::printf("IssueAltSweeps case %llu: %zu requests (want %zu), pool diff %ld, count %u/%u, issued %u/%u\n",
                    (unsigned long long)i, g_iw.log.size(), want.size(), d, pk.count, wcount, pk.issued, tw[0x15030]);
      for (auto& op : want) nSweeps += op.kind == 's', nIgn += op.kind == 'i';
    }
    std::printf("(%llu sweeps, %llu ignores)\n", (unsigned long long)nSweeps, (unsigned long long)nIgn);
    fails += report("zip_perch_issue_oracle_issue", N, bad);
  }
  return fails;
}
