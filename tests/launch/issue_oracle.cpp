// Oracle test of port/launch/issue.cpp: runs the original sweep issue 0x10c0f70 (with its real helpers
// 0x1457130, 0x1457440, 0x1457590, 0x14578a0, 0x1458040, 0x10bf850, 0x10c1e40, 0x30d4560, 0xf97c90), the
// target change update 0x10c5520 and the targeting setup 0x10c5a60 from Spider-Man2.exe (mapped at
// 0x140000000, CRT imports bound to Wine's ucrtbase.dll) and the port on the same random states, and compares
// the whole targeting state, every collision request, ignore, message and query argument. Only world queries,
// collision requests and messages are patched; they go to one fake world that the port's query interfaces also
// read. Also the leaf helpers 0x1457040, 0x1458040, 0x10bf850, 0x10c1e40, 0x10bfb90 on random inputs. Needs the game files.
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
#include "msm2/launch_issue.h"

using namespace msm2;
using namespace msm2::launch;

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
  // Mostly ordinary values, with zeros, signed zeros, exact small integers, denormals and NaN mixed in.
  float f(float scale) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, 0x7fc00000u | (uint32_t)(next() & 0x803fffff));
      case 3: return __builtin_bit_cast(float, (uint32_t)(next() & 0x807fffff));
      case 4: return (float)(int)(next() % 7) - 3.0f;
      default: return uni(-scale, scale);
    }
  }
  Vec3 v(float scale) { return {f(scale), f(scale), f(scale)}; }
  Vec3 unit() {
    Vec3 d{uni(-1, 1), uni(-1, 1), uni(-1, 1)};
    float l = __builtin_sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
    if (l < 1e-3f) return {0, 1, 0};
    return {d.x / l, d.y / l, d.z / l};
  }
  void bytes(void* p, size_t n) {
    for (size_t i = 0; i < n; i++) ((uint8_t*)p)[i] = (uint8_t)next();
  }
};

uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }

// ---- Fake world shared by the original (patched calls) and the port (query interfaces) -----------------

struct Op {
  char kind;  // 's' sweep, 'r' ray, 'i' ignore, 'u' unignore, 'm' message, 'q' query argument, 'h' hunter
  uint32_t w[8];
  bool operator==(const Op& o) const { return kind == o.kind && std::memcmp(w, o.w, sizeof w) == 0; }
};

struct CustomEntity {
  const LaunchShape* shape;
  uint16_t w8, padA;  // +8: id bits 20..30 (& 0x7ff)
  uint32_t dc;        // +0xc
};

struct FakeEnt {
  uint8_t raw[0x100];  // +0x88 word: component list selector (Actor_FindComponent on +0x80, else 0x29bea20 on +0x58)
  uint8_t cplTag[16];
  uint32_t id;
  bool exists, active;
  uint64_t cpl, crawl, bl, ign;
  CustomEntity ce;
  bool hasCe;
  alignas(32) LaunchShape shape;
};

struct World {
  FakeEnt ents[10];
  uint32_t handle = 0;
  std::vector<Op> log;
  const CustomEntity* lastCe = nullptr;

  FakeEnt* byId(uint32_t id) {
    for (auto& e : ents)
      if (e.exists && e.id == id) return &e;
    return nullptr;
  }
  FakeEnt* byCpl(uint64_t cpl) {
    for (auto& e : ents)
      if (e.cpl == cpl) return &e;
    std::fprintf(stderr, "unknown CustomPointLaunch %llx\n", (unsigned long long)cpl);
    std::abort();
  }
  uint64_t comp(FakeEnt* e, uint64_t cls) {
    if (cls == kClassCustomPointLaunch) return e->cpl;
    if (cls == kClassLedgePathCylinderCrawl) return e->crawl;
    if (cls == kClassBendableLine) return e->bl;
    std::fprintf(stderr, "unknown component class %llx\n", (unsigned long long)cls);
    std::abort();
  }
  void put(char kind, std::initializer_list<uint32_t> w) {
    Op o{kind, {}};
    int i = 0;
    for (uint32_t x : w) o.w[i++] = x;
    log.push_back(o);
  }
  void seg(char kind, const Vec3& a, const Vec3& b, float r) {
    put(kind, {bits(a.x), bits(a.y), bits(a.z), bits(b.x), bits(b.y), bits(b.z), bits(r)});
  }
};
World g_w;

MSABI void* o_entity(const uint32_t* id) { return g_w.byId(*id); }
MSABI uint64_t o_comp_a(uint8_t* list, uint64_t cls) { return g_w.comp((FakeEnt*)(list - 0x80), cls - g_exe.base); }
MSABI uint64_t o_comp_b(uint8_t* list, uint64_t cls) { return g_w.comp((FakeEnt*)(list - 0x58), cls - g_exe.base); }
MSABI uint64_t o_cplign(uint64_t cpl) { return g_w.byCpl(cpl)->ign; }
MSABI bool o_cplact(uint64_t cpl) { return g_w.byCpl(cpl)->active; }
MSABI const CustomEntity* o_cplent(uint64_t cpl) {
  FakeEnt* e = g_w.byCpl(cpl);
  g_w.lastCe = e->hasCe ? &e->ce : nullptr;
  return g_w.lastCe;
}
MSABI const CustomEntity* o_ce_lookup(const uint32_t* id) {
  const CustomEntity* c = g_w.lastCe;
  if (!c || *id != ((uint32_t)(c->w8 & 0x7ff) << 20 | (c->dc & 0xfffff))) {
    std::fprintf(stderr, "0xf97c90 looked up another entity\n");
    std::abort();
  }
  return c;
}
MSABI void o_ign(void*, uint64_t obj) { g_w.put('i', {(uint32_t)obj, (uint32_t)(obj >> 32)}); }
MSABI void o_unign(void*, uint64_t obj) { g_w.put('u', {(uint32_t)obj, (uint32_t)(obj >> 32)}); }
MSABI uint32_t* o_sweep(void*, uint32_t* h, void*, const Vec3* from, const Vec3* to, float radius, uint64_t,
                        const char*) {
  g_w.seg('s', *from, *to, radius);
  *h = ++g_w.handle;
  return h;
}
MSABI uint32_t* o_ray(void*, uint32_t* h, void*, const Vec3* from, const Vec3* to, uint64_t, const char*) {
  g_w.seg('r', *from, *to, 0.0f);
  *h = ++g_w.handle;
  return h;
}

struct PortIssue final : IssueQueries {
  World& w;
  explicit PortIssue(World& w) : w(w) {}
  uint64_t Entity(uint32_t id) override { return (uint64_t)w.byId(id); }
  uint64_t Component(uint64_t e, uint32_t cls) override { return w.comp((FakeEnt*)e, cls); }
  uint64_t CustomLaunchIgnore(uint64_t cpl) override { return w.byCpl(cpl)->ign; }
  bool CustomLaunchActive(uint64_t cpl) override { return w.byCpl(cpl)->active; }
  uint64_t CustomLaunchEntity(uint64_t cpl) override {
    FakeEnt* e = w.byCpl(cpl);
    return e->hasCe ? (uint64_t)&e->ce : 0;
  }
  const LaunchShape* Shape(uint64_t ce) override { return ((const CustomEntity*)ce)->shape; }
  void Ignore(uint64_t obj) override { w.put('i', {(uint32_t)obj, (uint32_t)(obj >> 32)}); }
  void Unignore(uint64_t obj) override { w.put('u', {(uint32_t)obj, (uint32_t)(obj >> 32)}); }
  uint32_t Sweep(const Vec3& from, const Vec3& to, float radius) override {
    w.seg('s', from, to, radius);
    return ++w.handle;
  }
  uint32_t Ray(const Vec3& from, const Vec3& to) override {
    w.seg('r', from, to, 0.0f);
    return ++w.handle;
  }
};

// ---- Target change update fake world ----

struct ChangeWorld {
  bool entity = false;
  uint32_t owner = 0x1234567;
  std::vector<std::vector<uint8_t>> msgs;
  std::vector<uint32_t> hashes;
};
ChangeWorld g_cw;

MSABI void* o_cw_entity(const uint32_t*) { return g_cw.entity ? (void*)&g_cw : nullptr; }
MSABI const uint32_t* o_cw_owner(void*, void*) { return &g_cw.owner; }
MSABI uint8_t* o_cw_msg(void*, uint32_t hash, uint64_t, uint64_t) {
  g_cw.hashes.push_back(hash);
  g_cw.msgs.emplace_back(0x200, 0);
  return g_cw.msgs.back().data();
}

struct PortChange final : ChangeQueries {
  bool entity;
  std::vector<Op> log;
  bool Entity(uint32_t) override { return entity; }
  void Post(uint32_t hash, uint32_t a138, uint32_t a13c, uint32_t n13c) override {
    log.push_back({'m', {hash, a138, a13c & (n13c == 4 ? 0xffffffffu : (1u << (8 * n13c)) - 1), n13c}});
  }
};

// ---- Targeting setup fake world ----

struct SetupWorld {
  uint64_t cfg;
  Vec3 pos, vel;
  PerchRangeData range;
  PerchAngleData angle;
  bool lockEnt;
  std::vector<Op> log;
};
SetupWorld g_sw;

MSABI uint64_t o_sw_cfg(void*) { return g_sw.cfg; }
MSABI const Vec3* o_sw_pos(void*) { return &g_sw.pos; }
MSABI const PerchRangeData* o_sw_range(void*, const Vec3* p, uint32_t mode) {
  g_sw.log.push_back({'q', {bits(p->x), bits(p->y), bits(p->z), mode, 1}});
  return &g_sw.range;
}
MSABI const PerchAngleData* o_sw_angle(void*, const Vec3* p, uint32_t mode) {
  g_sw.log.push_back({'q', {bits(p->x), bits(p->y), bits(p->z), mode, 2}});
  return &g_sw.angle;
}
MSABI Vec3* o_sw_vel(void*, Vec3* out, uint64_t exclude) {
  g_sw.log.push_back({'q', {(uint32_t)exclude, 3}});
  *out = g_sw.vel;
  return out;
}
MSABI void* o_sw_lockent(const uint32_t*) { return g_sw.lockEnt ? (void*)&g_sw : nullptr; }
MSABI void o_sw_hunter(void*, float r, uint8_t flag) { g_sw.log.push_back({'h', {bits(r), flag}}); }

struct PortSetup final : SetupQueries {
  SetupWorld& w;
  bool hunter;
  std::vector<Op> log;
  PortSetup(SetupWorld& w, bool hunter) : w(w), hunter(hunter) {}
  uint64_t Config() override { return w.cfg; }
  Vec3 ActorPosition() override { return w.pos; }
  const PerchRangeData& RangeData(const Vec3& p, uint32_t mode) override {
    log.push_back({'q', {bits(p.x), bits(p.y), bits(p.z), mode, 1}});
    return w.range;
  }
  const PerchAngleData& AngleData(const Vec3& p, uint32_t mode) override {
    log.push_back({'q', {bits(p.x), bits(p.y), bits(p.z), mode, 2}});
    return w.angle;
  }
  bool OnlyFlag22() override { return *(uint32_t*)RVA(0xb2159f0) != 0; }
  Vec3 Velocity() override {
    log.push_back({'q', {0, 3}});
    return w.vel;
  }
  bool Entity(uint32_t) override { return w.lockEnt; }
  void HunterRange(float r) override {
    if (hunter) log.push_back({'h', {bits(r), 1}});
  }
};

// ---- Markup candidates fake world ----

struct MarkupEnt {
  uint8_t raw[0x100];  // +8 / +0xc id words, +0x88 component list selector
  bool exists, hasLp;
  LedgePathComponent lp;
};
struct MarkupWorld {
  static constexpr int kMax = 16;
  struct Entry {
    uint64_t pad;
    const ZipToPerchMarkup* comp;
  } entries[kMax];
  ZipToPerchMarkup comps[kMax];
  alignas(16) uint8_t owners[kMax][0x20];  // +0 transform (nullable), +0x10 flags
  alignas(16) uint8_t transforms[kMax][0x40];
  Mat4 worlds[kMax];
  MarkupEnt ents[kMax];
  uint32_t n;
  std::vector<Op> log;
  std::vector<PerchRecord> inserted;

  int owner_index(uint64_t o) const { return int((o - (uint64_t)owners) / sizeof owners[0]); }
  MarkupEnt* entity(uint32_t id) {
    return id >= 500 && id < 500 + kMax && ents[id - 500].exists ? &ents[id - 500] : nullptr;
  }
  uint64_t handle(const MarkupEnt* e) const { return 0xa000 + uint64_t(e - ents); }
  void set_ledge(ledge::Entry& e, uint64_t h, float t) {
    log.push_back({'s', {uint32_t(h), bits(t)}});
    float k = float(h & 0xff);
    e.point = {k + t, k * t, t - k};
    e.side = {t, 1.0f, -t};
    e.tangent = {k, -t, 0.5f};
    e.handle = h;
    e.t = t;
  }
};
MarkupWorld g_mw;

MSABI void o_mk_list(void* sys, uint64_t* out, void* cls, uint64_t, uint64_t) {
  if (sys != (void*)RVA(0xc0bd340) || cls != (void*)RVA(0xae9eb10)) std::abort();
  out[0] = (uint64_t)g_mw.entries;
  ((uint32_t*)out)[2] = g_mw.n;
}
MSABI const ZipToPerchMarkup* o_mk_comp(const uint64_t* p) { return (const ZipToPerchMarkup*)*p; }
MSABI MarkupEnt* o_mk_entity(const uint32_t* id) {
  g_mw.log.push_back({'e', {*id}});
  return g_mw.entity(*id);
}
const LedgePathComponent* mk_lp(MarkupEnt* e, uint64_t cls) {
  if (cls != RVA(0xb1f8b70)) std::abort();
  g_mw.log.push_back({'l', {uint32_t(e - g_mw.ents)}});
  return e->hasLp ? &e->lp : nullptr;
}
MSABI const LedgePathComponent* o_mk_lp80(uint8_t* list, uint64_t cls) { return mk_lp((MarkupEnt*)(list - 0x80), cls); }
MSABI const LedgePathComponent* o_mk_lp58(uint8_t* list, uint64_t cls) { return mk_lp((MarkupEnt*)(list - 0x58), cls); }
MSABI uint64_t* o_mk_handle(uint64_t* out, const MarkupEnt* e) {
  *out = g_mw.handle(e);
  return out;
}
MSABI void o_mk_setledge(ledge::Entry* e, uint64_t h, float t, uint64_t, uint64_t) { g_mw.set_ledge(*e, h, t); }
MSABI Mat4* o_mk_world(uint64_t owner, Mat4* out) {
  int k = g_mw.owner_index(owner);
  g_mw.log.push_back({'w', {uint32_t(k)}});
  *out = g_mw.worlds[k];
  return out;
}
MSABI void o_mk_insert(PerchTargeting* t, const PerchRecord* r, PerchRecord* recs, uint32_t* count, uint32_t max) {
  g_mw.log.push_back({'i', {max, recs == t->Records, count == &t->Count}});
  g_mw.inserted.push_back(*r);
}

struct PortMarkup final : MarkupQueries {
  MarkupWorld& w;
  std::vector<Op> log;
  std::vector<PerchRecord> inserted;
  explicit PortMarkup(MarkupWorld& w) : w(w) {}
  uint32_t MarkupCount() override { return w.n; }
  const ZipToPerchMarkup& Markup(uint32_t i) override { return *w.entries[i].comp; }
  bool OwnerActive(uint64_t owner) override { return ((const uint8_t*)owner)[0x10] & 1; }
  Vec3 OwnerPosition(uint64_t owner) override {
    uint64_t tr;
    std::memcpy(&tr, (const void*)owner, 8);
    return *(const Vec3*)(tr ? tr + 0x30 : RVA(0xa0199b0));
  }
  uint64_t Entity(uint32_t id) override {
    log.push_back({'e', {id}});
    return (uint64_t)w.entity(id);
  }
  uint64_t LedgePath(uint64_t entity) override {
    const MarkupEnt* e = (const MarkupEnt*)entity;
    log.push_back({'l', {uint32_t(e - w.ents)}});
    return e->hasLp ? (uint64_t)&e->lp : 0;
  }
  const LedgePathComponent& Component(uint64_t comp) override { return *(const LedgePathComponent*)comp; }
  uint32_t EntityId(uint64_t entity) override {
    const uint8_t* raw = ((const MarkupEnt*)entity)->raw;
    uint16_t w8;
    uint32_t dc;
    std::memcpy(&w8, raw + 8, 2);
    std::memcpy(&dc, raw + 0xc, 4);
    return uint32_t(w8 & 0x7ff) << 20 | (dc & 0xfffff);
  }
  void SetLedge(ledge::Entry& e, uint64_t entity, float t) override {
    std::swap(log, w.log);
    w.set_ledge(e, w.handle((const MarkupEnt*)entity), t);
    std::swap(log, w.log);
  }
  Mat4 OwnerWorld(uint64_t owner) override {
    int k = w.owner_index(owner);
    log.push_back({'w', {uint32_t(k)}});
    return w.worlds[k];
  }
  void Insert(PerchTargeting& t, const PerchRecord& r) override {
    log.push_back({'i', {10, 1, 1}});
    inserted.push_back(r);
  }
};

// ---- helpers ----

uint64_t report_first(uint64_t& bad, const char* name, uint64_t i, const void* got, const void* want, size_t n) {
  if (std::memcmp(got, want, n) == 0) return 0;
  if (bad++ < 8) {
    for (size_t o = 0; o < n; o += 4)
      if (std::memcmp((const uint8_t*)got + o, (const uint8_t*)want + o, 4)) {
        uint32_t a, b;
        std::memcpy(&a, (const uint8_t*)got + o, 4);
        std::memcpy(&b, (const uint8_t*)want + o, 4);
        std::printf("%s case %llu: +0x%zx got %08x want %08x\n", name, (unsigned long long)i, o, a, b);
        break;
      }
  }
  return 1;
}

bool same_log(const std::vector<Op>& a, const std::vector<Op>& b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); i++)
    if (!(a[i] == b[i])) return false;
  return true;
}

void print_log_diff(const char* name, uint64_t i, const std::vector<Op>& got, const std::vector<Op>& want) {
  std::printf("%s case %llu: %zu ops, want %zu\n", name, (unsigned long long)i, got.size(), want.size());
  for (size_t k = 0; k < got.size() || k < want.size(); k++) {
    bool eq = k < got.size() && k < want.size() && got[k] == want[k];
    if (eq) continue;
    auto pr = [](const char* tag, const Op* o) {
      if (!o) return (void)std::printf("  %s -\n", tag);
      std::printf("  %s %c", tag, o->kind);
      for (uint32_t x : o->w) std::printf(" %08x", x);
      std::printf("\n");
    };
    std::printf(" op %zu:\n", k);
    pr("got ", k < got.size() ? &got[k] : nullptr);
    pr("want", k < want.size() ? &want[k] : nullptr);
    break;
  }
}

void random_shape(Rng& r, LaunchShape& s, const Vec3& near) {
  r.bytes(&s, sizeof s);
  Vec3 rows[3] = {r.unit(), r.unit(), r.unit()};
  for (int k = 0; k < 3; k++) {
    s.M[k][0] = rows[k].x, s.M[k][1] = rows[k].y, s.M[k][2] = rows[k].z, s.M[k][3] = 0.0f;
  }
  s.M[3][0] = near.x + r.uni(-3, 3), s.M[3][1] = near.y + r.uni(-3, 3), s.M[3][2] = near.z + r.uni(-3, 3);
  s.M[3][3] = 1.0f;
  s.Offset54 = r.chance(10) ? r.f(5) : r.uni(0, 2);
  s.Radius58 = r.chance(10) ? r.f(5) : r.uni(0, 1);
  s.Type = r.chance(80) ? 2 : (uint8_t)r.next();
}

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 200000;
  load_images();
  thread_setup();
  uint64_t fails = 0;

  // ---- leaf helpers ----
  {
    using Origin = MSABI Vec3* (*)(Vec3*, const TargetingView*, float);
    using Step = MSABI Vec3* (*)(Vec3*, const Vec3*, const Vec3*, uint32_t);
    using Aim = MSABI Vec3* (*)(Vec3*, const Vec3*, const Vec3*, float, float);
    using Lift = MSABI Vec3* (*)(Vec3*, const Vec3*, const Vec3*, const Vec3*, const Vec3*);
    auto origin = (Origin)RVA(0x1457040);
    auto step = (Step)RVA(0x1458040);
    auto aim = (Aim)RVA(0x10bf850);
    auto lift = (Lift)RVA(0x10c1e40);
    using LockDelay = MSABI void (*)(PerchTargeting*, float);
    auto lockDelay = (LockDelay)RVA(0x10bfb90);
    static PerchTargeting lw, lp;
    Rng r(1);
    uint64_t bad[5] = {};
    for (uint64_t i = 0; i < N * 10; i++) {
      float sc = i % 3 == 0 ? 2.0f : i % 3 == 1 ? 20.0f : 200.0f;
      TargetingView v;
      r.bytes(&v, sizeof v);
      v.Eye = r.v(sc), v.Normal = r.chance(70) ? r.unit() : r.v(2);
      v.F1e1 = r.chance(50), v.F1e3 = r.chance(30), v.F1e4 = r.chance(30);
      float k = r.chance(30) ? -1.0f : r.chance(50) ? 0.55f : r.f(2);
      Vec3 want, got = SweepOrigin(v, k);
      origin(&want, &v, k);
      fails += report_first(bad[0], "SweepOrigin", i, &got, &want, 12);

      Vec3 a = r.v(sc), b = r.chance(10) ? a : r.v(sc);
      if (r.chance(20)) b.x = a.x, b.z = a.z;
      uint32_t fl = (uint32_t)(r.next() % 4);
      got = StepToward(a, b, fl);
      step(&want, &a, &b, fl);
      fails += report_first(bad[1], "StepToward", i, &got, &want, 12);

      Vec3 o = r.v(sc), p = r.chance(10) ? o : r.v(sc);
      if (r.chance(10)) p.x = o.x, p.z = o.z;
      float s = r.chance(50) ? 0.2f : r.chance(50) ? 0.5f : r.f(1), c = r.chance(70) ? 0.6f : r.f(2);
      got = AimSample(o, p, s, c);
      aim(&want, &o, &p, s, c);
      fails += report_first(bad[2], "AimSample", i, &got, &want, 12);

      Vec3 n = r.chance(70) ? r.unit() : r.v(2), vv = r.v(sc);
      got = LiftSample(o, p, n, vv);
      lift(&want, &o, &p, &n, &vv);
      fails += report_first(bad[3], "LiftSample", i, &got, &want, 12);

      r.bytes(&lw, sizeof lw);
      lp = lw;
      float dv = r.chance(50) ? r.f(0.25f) : -r.f(2);
      lockDelay(&lw, dv);
      SetLockDelay(lp, dv);
      fails += report_first(bad[4], "SetLockDelay", i, &lp, &lw, sizeof lw);
    }
    const char* names[5] = {"SweepOrigin 0x1457040", "StepToward 0x1458040", "AimSample 0x10bf850",
                            "LiftSample 0x10c1e40", "SetLockDelay 0x10bfb90"};
    for (int k = 0; k < 5; k++)
      std::printf("issue_oracle %s: %llu cases, %llu mismatches -> %s\n", names[k], (unsigned long long)(N * 10),
                  (unsigned long long)bad[k], bad[k] ? "FAIL" : "PASS");
  }

  // ---- sweep issue 0x10c0f70 ----
  {
    for (uint64_t s : {0x10c10a8, 0x1457165}) patch_call(s, (void*)&o_entity);
    for (uint64_t s : {0x10c10cd, 0x10c1116, 0x1457187}) patch_call(s, (void*)&o_comp_a);
    for (uint64_t s : {0x10c10d8, 0x10c1125, 0x1457192}) patch_call(s, (void*)&o_comp_b);
    patch_call(0x10c10e8, (void*)&o_cplign);
    patch_call(0x10c1265, (void*)&o_ign);
    patch_call(0x10c1935, (void*)&o_cplact);
    patch_call(0x10c1945, (void*)&o_cplent);
    patch_call(0xf97cb8, (void*)&o_ce_lookup);
    for (uint64_t s : {0x145727d, 0x1457632, 0x10c1d44}) patch_call(s, (void*)&o_sweep);
    patch_call(0x145791b, (void*)&o_ray);
    patch_call(0x10c1d6c, (void*)&o_unign);
    using Issue = MSABI void (*)(PerchTargeting*, const Vec3*, void*);
    auto issue = (Issue)RVA(0x10c0f70);

    Rng r(2);
    uint64_t bad = 0, nSweeps = 0, nCpl = 0, nRec = 0;
    static PerchTargeting tw, tp;
    static TargetingView v;
    alignas(16) static uint8_t req[0x100];
    for (uint64_t i = 0; i < N; i++) {
      float sc = i % 3 == 0 ? 3.0f : i % 3 == 1 ? 15.0f : 40.0f;
      r.bytes(&v, sizeof v);
      v.Eye = r.v(100), v.Normal = r.chance(70) ? r.unit() : r.v(2);
      v.AltOrigin = {v.Eye.x + r.f(sc), v.Eye.y + r.f(sc), v.Eye.z + r.f(sc)};
      v.F1e1 = r.chance(30), v.F1e3 = r.chance(25), v.F1e4 = r.chance(25), v.Ground1e8 = r.chance(60);
      Vec3 origin = r.chance(50) ? IssueOrigin(v) : Vec3{v.Eye.x + r.f(2), v.Eye.y + r.f(2), v.Eye.z + r.f(2)};
      r.bytes(&tw, sizeof tw);
      tw.View = (uint64_t)&v;
      tw.Count = (uint32_t)(r.next() % 11);
      tw.AltBuilder = r.chance(30) ? (uint8_t)(1 + r.next() % 255) : 0;
      int perm[10];
      for (int k = 0; k < 10; k++) perm[k] = k;
      for (int k = 9; k > 0; k--) std::swap(perm[k], perm[r.next() % (k + 1)]);
      for (int k = 0; k < 10; k++) tw.Ranked[k] = &tw.Records[perm[k]];
      for (int k = 0; k < 10; k++) {
        PerchRecord& rec = tw.Records[k];
        rec.Selected = r.chance(75) ? (uint8_t)(1 + r.next() % 255) : 0;
        rec.Type = r.chance(50) ? 0x10 : r.chance(80) ? 0x14 : (uint32_t)r.next();
        rec.Kind = (uint8_t)(r.next() % 6);
        rec.Id = r.chance(10) ? 1000 + (uint32_t)(r.next() % 10) : 1000 + k;
        rec.Target = {v.Eye.x + r.f(sc), v.Eye.y + r.f(sc), v.Eye.z + r.f(sc)};
        if (r.chance(5)) rec.Target = origin;
        rec.Normal = r.chance(80) ? r.unit() : r.v(2);
        FakeEnt& e = g_w.ents[k];
        std::memset(&e, 0, sizeof e);
        r.bytes(e.raw, sizeof e.raw);
        uint16_t sel = r.chance(50) ? 1 : 0;
        std::memcpy(e.raw + 0x88, &sel, 2);
        e.id = 1000 + k;
        e.exists = r.chance(80);
        e.cpl = r.chance(35) ? (uint64_t)e.cplTag : 0;
        e.ign = r.chance(60) ? 0x7000000000ull + k : 0;
        e.crawl = r.chance(35) ? 0x6100 + k : 0;
        e.bl = r.chance(35) ? 0x6200 + k : 0;
        e.active = r.chance(75);
        e.hasCe = r.chance(85);
        random_shape(r, e.shape, rec.Target);
        e.ce.shape = r.chance(90) ? &e.shape : nullptr;
        e.ce.w8 = (uint16_t)r.next(), e.ce.dc = (uint32_t)r.next();
      }
      uint32_t frame = (uint32_t)r.next();
      *(uint32_t*)RVA(0xc10e708) = frame;
      std::memcpy(&tp, &tw, sizeof tw);
      for (int k = 0; k < 10; k++) tp.Ranked[k] = &tp.Records[perm[k]];

      g_w.log.clear(), g_w.handle = 0, g_w.lastCe = nullptr;
      issue(&tw, &origin, req);
      std::vector<Op> want = std::move(g_w.log);
      g_w.log.clear(), g_w.handle = 0;
      PortIssue q(g_w);
      IssueSweeps(tp, v, origin, frame, q);
      for (int k = 0; k < 10; k++) tp.Ranked[k] = &tw.Records[perm[k]];
      bool ok = same_log(g_w.log, want);
      if (!ok && bad < 8) print_log_diff("IssueSweeps", i, g_w.log, want);
      bad += !ok;
      if (ok) fails += report_first(bad, "IssueSweeps targeting", i, &tp, &tw, sizeof tw);
      else fails++;
      for (auto& o : want) nSweeps += o.kind == 's' || o.kind == 'r';
      for (uint32_t k = 0; k < (tw.Count < 8 ? tw.Count : 8); k++) nRec += tw.Ranked[k]->Selected != 0;
      for (auto& e : g_w.ents) nCpl += e.cpl && e.exists && e.active && e.hasCe && e.ce.shape && e.shape.Type == 2;
    }
    std::printf("issue_oracle IssueSweeps 0x10c0f70: %llu cases (%llu records, %llu requests, ~%llu custom launch), "
                "%llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nRec, (unsigned long long)nSweeps,
                (unsigned long long)nCpl, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  // ---- target change update 0x10c5520 ----
  {
    patch_call(0x10c55ad, (void*)&o_cw_entity);
    for (uint64_t s : {0x10c55c9, 0x10c568e, 0x10c5734, 0x10c57ee}) patch_call(s, (void*)&o_cw_owner);
    for (uint64_t s : {0x10c560f, 0x10c56d4, 0x10c577a, 0x10c5834}) patch_call(s, (void*)&o_cw_msg);
    using Change = MSABI void (*)(PerchTargeting*, float);
    auto change = (Change)RVA(0x10c5520);
    Rng r(3);
    uint64_t bad = 0, nMsg = 0;
    static PerchTargeting tw, tp;
    for (uint64_t i = 0; i < N; i++) {
      r.bytes(&tw, sizeof tw);
      uint32_t ids[3] = {0, 77, 0x123456};
      tw.LastTargetId = ids[r.next() % 3];
      tw.Target.Id = ids[r.next() % 3];
      tw.Target.Selected = r.chance(60) ? (uint8_t)(1 + r.next() % 255) : 0;
      tw.Target.Kind = r.chance(50) ? 4 : (uint8_t)r.next();
      tw.PriorityPosted = r.chance(50) ? (uint8_t)(1 + r.next() % 255) : 0;
      tw.TargetTime = r.f(2), tw.BreakTime = r.f(2);
      float dt = r.chance(80) ? r.uni(0, 0.05f) : r.f(1);
      g_cw.entity = r.chance(60);
      std::memcpy(&tp, &tw, sizeof tw);
      g_cw.msgs.clear(), g_cw.hashes.clear();
      change(&tw, dt);
      std::vector<Op> want;
      for (size_t k = 0; k < g_cw.msgs.size(); k++) {
        auto& m = g_cw.msgs[k];
        uint32_t h = g_cw.hashes[k], n = h == 0xba97209d ? 1 : h == 0xe6500e4c ? 2 : h == 0xca101019 ? 0 : 4, a, b = 0;
        std::memcpy(&a, m.data() + 0x138, 4);
        std::memcpy(&b, m.data() + 0x13c, n);
        want.push_back({'m', {h, a, b, n}});
      }
      PortChange q;
      q.entity = g_cw.entity;
      UpdateTargetChange(tp, dt, q);
      bool ok = same_log(q.log, want);
      if (!ok && bad < 8) print_log_diff("UpdateTargetChange", i, q.log, want);
      bad += !ok;
      if (ok) fails += report_first(bad, "UpdateTargetChange targeting", i, &tp, &tw, sizeof tw);
      else fails++;
      nMsg += want.size();
    }
    std::printf("issue_oracle UpdateTargetChange 0x10c5520: %llu cases (%llu messages), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nMsg, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }

  // ---- targeting setup 0x10c5a60 ----
  {
    patch_call(0x10c5a95, (void*)&o_sw_cfg);
    patch_call(0x10c5ae1, (void*)&o_sw_pos);
    patch_call(0x10c5b44, (void*)&o_sw_range);
    patch_call(0x10c5b57, (void*)&o_sw_angle);
    patch_call(0x10c5e1e, (void*)&o_sw_lockent);
    patch_call(0x10c5e95, (void*)&o_sw_hunter);
    using Setup = MSABI void (*)(PerchTargeting*, float);
    auto setup = (Setup)RVA(0x10c5a60);
    static void* vtable[32];
    vtable[0x80 / 8] = (void*)&o_sw_vel;
    struct Mover {
      void** vt;
    } mover{vtable};
    alignas(16) static uint8_t actor[0x300];
    alignas(16) static uint8_t hunterObj[0x100];
    Rng r(4);
    uint64_t bad = 0, nLock = 0, nAlt = 0;
    static PerchTargeting tw, tp;
    static TargetingView v;
    for (uint64_t i = 0; i < N; i++) {
      r.bytes(&v, sizeof v);
      v.NoPriorityBonus = r.chance(20), v.Ground1e6 = r.chance(20), v.Ground1e7 = r.chance(20);
      v.NoGather = r.chance(40), v.LockHold = r.chance(70);
      v.OverrideAngle = r.chance(80) ? r.uni(0, 90) : r.f(100);
      r.bytes(&tw, sizeof tw);
      tw.View = (uint64_t)&v;
      uint64_t actorPtr = (uint64_t)actor;
      std::memcpy((uint8_t*)&tw + 0x48, &actorPtr, 8);
      uint64_t moverPtr = (uint64_t)&mover, hunterPtr = r.chance(80) ? (uint64_t)hunterObj : 0;
      std::memcpy(actor + 0xf8, &moverPtr, 8);
      std::memcpy(actor + 0x270, &hunterPtr, 8);
      tw.Lock = r.chance(50) ? (uint8_t)(1 + r.next() % 255) : 0;
      tw.LockReady = r.chance(50) ? (uint8_t)(1 + r.next() % 255) : 0;
      tw.Target.Selected = r.chance(60) ? (uint8_t)(1 + r.next() % 255) : 0;
      tw.LockDelay = r.chance(30) ? -1.0f : r.f(0.1f);
      tw.LockF94 = r.chance(30) ? -1.0f : r.f(0.1f);
      float dt = r.chance(80) ? r.uni(0, 0.05f) : r.f(0.1f);
      g_sw.cfg = r.next();
      g_sw.pos = r.v(500);
      g_sw.vel = r.chance(30) ? Vec3{r.f(10), r.chance(50) ? -25.0f : r.uni(-40, 10), r.f(10)} : r.v(40);
      r.bytes(&g_sw.range, sizeof g_sw.range);
      r.bytes(&g_sw.angle, sizeof g_sw.angle);
      float* rf = &g_sw.range.RangeInner;
      for (int k = 0; k < 6; k++) rf[k] = r.chance(90) ? r.uni(0, 60) : r.f(100);
      float* af = &g_sw.angle.PriorityFalloffValue;
      for (int k = 0; k < 15; k++) af[k] = r.chance(90) ? r.uni(0, 90) : r.f(100);
      g_sw.angle.HorzOverride = r.uni(0, 1), g_sw.angle.DownOverride = r.uni(0, 1);
      g_sw.lockEnt = r.chance(70);
      *(uint32_t*)RVA(0xb2159f0) = r.chance(50) ? 0 : (uint32_t)r.next();
      std::memcpy(&tp, &tw, sizeof tw);
      g_sw.log.clear();
      setup(&tw, dt);
      std::vector<Op> want = std::move(g_sw.log);
      PortSetup q(g_sw, hunterPtr != 0);
      SetupTargeting(tp, v, dt, q);
      bool ok = same_log(q.log, want);
      if (!ok && bad < 8) print_log_diff("SetupTargeting", i, q.log, want);
      bad += !ok;
      if (ok) fails += report_first(bad, "SetupTargeting targeting", i, &tp, &tw, sizeof tw);
      else fails++;
      nLock += tw.Lock != 0, nAlt += tw.AltBuilder != 0;
    }
    std::printf("issue_oracle SetupTargeting 0x10c5a60: %llu cases (%llu locked after, %llu alternate builder), "
                "%llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nLock, (unsigned long long)nAlt, (unsigned long long)bad,
                bad ? "FAIL" : "PASS");
  }

  // ---- markup candidates 0x10c00d0 ----
  {
    patch_call(0x10c013b, (void*)&stub_void);
    patch_call(0x10c0183, (void*)&o_mk_list);
    patch_call(0x10c01cb, (void*)&o_mk_comp);
    patch_call(0x10c0421, (void*)&o_mk_entity);
    patch_call(0x10c044f, (void*)&o_mk_lp80);
    patch_call(0x10c045a, (void*)&o_mk_lp58);
    patch_call(0x10c047d, (void*)&o_mk_handle);
    patch_call(0x10c0495, (void*)&o_mk_setledge);
    patch_call(0xbbafdf, (void*)&o_mk_world);
    patch_call(0x10c0584, (void*)&o_mk_insert);
    patch_call(0x10c059f, (void*)&stub_void);
    using Markups = MSABI void (*)(PerchTargeting*);
    auto markups = (Markups)RVA(0x10c00d0);
    Rng r(5);
    uint64_t bad = 0, nIns = 0, nMulti = 0;
    static PerchTargeting tw, tp;
    static TargetingView v;
    MarkupWorld& w = g_mw;
    for (uint64_t i = 0; i < N; i++) {
      r.bytes(&v, sizeof v);
      v.Eye = r.v(100);
      v.Facing = r.chance(90) ? r.unit() : r.v(2);
      v.AltOrigin = {v.Eye.x + r.f(3), v.Eye.y + r.f(3), v.Eye.z + r.f(3)};
      r.bytes(&tw, sizeof tw);
      tw.View = (uint64_t)&v;
      tw.RangeOuter = r.chance(90) ? r.uni(0, 60) : r.f(100);
      tw.HorzOuter = r.chance(90) ? r.uni(0, 90) : r.f(100);
      tw.OverrideScale = r.chance(90) ? r.uni(1, 2) : r.f(3);
      r.bytes((void*)RVA(0xa0199a0), 0x20);
      if (r.chance(50)) std::memset((void*)RVA(0xa0199a0), 0, 0x20);
      w.n = uint32_t(r.next() % (MarkupWorld::kMax + 1));
      float sc = i % 3 == 0 ? 1.0f : i % 3 == 1 ? 5.0f : 20.0f;
      for (int k = 0; k < MarkupWorld::kMax; k++) {
        ZipToPerchMarkup& m = w.comps[k];
        r.bytes(&m, sizeof m);
        m.Owner = (uint64_t)w.owners[k];
        m.EntityId = r.chance(90) ? 500 + uint32_t(r.next() % MarkupWorld::kMax) : uint32_t(r.next());
        m.T = r.f(1);
        m.Local = r.v(3);
        m.MinRange = r.chance(50) ? r.uni(0, 5) : r.f(10);
        m.MaxRange = r.chance(25) ? -r.uni(0, 5) : r.chance(90) ? r.uni(0, 60) : r.f(100);
        m.Angle = r.chance(25) ? -1.0f : r.chance(90) ? r.uni(0, 90) : r.f(100);
        m.Priority = r.chance(30) ? uint8_t(1 + r.next() % 255) : 0;
        m.Enabled = r.chance(85) ? uint8_t(1 + r.next() % 255) : 0;
        w.entries[k] = {r.next(), &m};

        r.bytes(w.owners[k], 0x20);
        w.owners[k][0x10] = uint8_t(r.chance(85) ? r.next() | 1 : r.next() & ~1ull);
        uint64_t tr = r.chance(90) ? (uint64_t)w.transforms[k] : 0;
        std::memcpy(w.owners[k], &tr, 8);
        r.bytes(w.transforms[k], 0x40);
        float d = r.uni(0, 40);
        Vec3 p = r.chance(85) ? Vec3{v.Eye.x + v.Facing.x * d + r.f(sc), v.Eye.y + v.Facing.y * d + r.f(sc),
                                     v.Eye.z + v.Facing.z * d + r.f(sc)}
                              : r.v(100);
        if (r.chance(2)) p = v.Eye;
        std::memcpy(w.transforms[k] + 0x30, &p, 12);
        Vec3 rows[3] = {r.unit(), r.unit(), r.unit()};
        for (int j = 0; j < 3; j++) w.worlds[k].r[j] = {rows[j].x, rows[j].y, rows[j].z, r.f(1)};
        w.worlds[k].r[3] = {p.x + r.f(1), p.y + r.f(1), p.z + r.f(1), r.f(1)};

        MarkupEnt& e = w.ents[k];
        r.bytes(e.raw, sizeof e.raw);
        uint16_t sel = r.chance(50) ? uint16_t(1 + r.next() % 0xffff) : 0;
        std::memcpy(e.raw + 0x88, &sel, 2);
        e.exists = r.chance(85);
        e.hasLp = r.chance(85);
        r.bytes(&e.lp, sizeof e.lp);
      }
      std::memcpy(&tp, &tw, sizeof tw);
      w.log.clear(), w.inserted.clear();
      markups(&tw);
      std::vector<Op> want = std::move(w.log);
      std::vector<PerchRecord> wantIns = std::move(w.inserted);
      w.log.clear(), w.inserted.clear();
      PortMarkup q(w);
      MarkupCandidates(tp, v, q);
      if (!same_log(q.log, want) || q.inserted.size() != wantIns.size()) {
        if (bad++ < 8) print_log_diff("MarkupCandidates", i, q.log, want);
        fails++;
      } else {
        uint64_t b = 0;
        for (size_t k = 0; !b && k < wantIns.size(); k++)
          b = report_first(bad, "MarkupCandidates record", i, &q.inserted[k], &wantIns[k], sizeof(PerchRecord));
        if (!b) b = report_first(bad, "MarkupCandidates targeting", i, &tp, &tw, sizeof tw);
        fails += b;
      }
      nIns += wantIns.size(), nMulti += wantIns.size() > 1;
    }
    std::printf("issue_oracle MarkupCandidates 0x10c00d0: %llu cases (%llu records inserted, %llu cases with "
                "several), %llu mismatches -> %s\n",
                (unsigned long long)N, (unsigned long long)nIns, (unsigned long long)nMulti,
                (unsigned long long)bad, bad ? "FAIL" : "PASS");
  }
  return fails ? 1 : 0;
}
