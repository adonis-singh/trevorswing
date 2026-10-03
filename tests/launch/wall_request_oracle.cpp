// Oracle test of port/launch/wall_request.cpp: runs HeroTransitionManager vf131 0x111e330 (the ZipToWall request)
// from Spider-Man2.exe (mapped at 0x140000000, CRT imports bound to Wine's ucrtbase.dll) with its transition data
// builders 0x13b25a0 / 0x13a0d40 / 0x13a0dc0 / 0x13b2c00 / 0x13b2bc0 / 0x13a08d0 / 0x13a0740, Normalize,
// AngleBetween and EngineAtan2, and the port on the same random states. Targeting, input, entity, component and
// transform calls are patched to fakes that the port's queries mirror; both sides log them and the requested
// transition data is compared byte for byte (without the bytes the original leaves uninitialised). Needs the game
// files.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/launch_wall.h"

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
  float f(float scale) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return __builtin_bit_cast(float, (uint32_t)(next() & 0x807fffff));
      case 3: return (float)(int)(next() % 7) - 3.0f;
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
  Mat4 rot(int junk, float scale) {
    Mat4 m{};
    if (chance(junk)) {
      for (int k = 0; k < 3; k++) {
        Vec3 u = v(1.5f);
        m.r[k] = {u.x, u.y, u.z, 0.0f};
      }
    } else {
      Quat q{uni(-1, 1), uni(-1, 1), uni(-1, 1), uni(-1, 1)};
      float l = __builtin_sqrtf(q.x * q.x + q.y * q.y + q.z * q.z + q.w * q.w);
      q = l < 1e-3f ? Quat{0, 0, 0, 1} : Quat{q.x / l, q.y / l, q.z / l, q.w / l};
      const Mat3 R = QuatToMat(q);
      for (int k = 0; k < 3; k++) m.r[k] = {R.r[k].x, R.r[k].y, R.r[k].z, 0.0f};
    }
    Vec3 t = v(scale);
    m.r[3] = {t.x, t.y, t.z, 1.0f};
    return m;
  }
};

struct Ev {
  uint64_t op, a, b;
  bool operator==(const Ev&) const = default;
};
std::vector<Ev> g_log;
void elog(uint64_t op, uint64_t a = 0, uint64_t b = 0) { g_log.push_back({op, a, b}); }
uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }
uint64_t vbits(const Vec3& v) { return bits(v.x) | uint64_t(bits(v.y)) << 32; }

template <class T>
void put(uint8_t* b, size_t o, const T& v) {
  std::memcpy(b + o, &v, sizeof v);
}

// ---- world ------------------------------------------------------------------------------------------------

alignas(16) uint8_t g_tm[0xb00], g_cache[0x300], g_targeting[0x400], g_hero[0x10], g_bc[0x10];
alignas(16) uint8_t g_entObj[0x100], g_comp[0x100], g_ledgeEnt[0x100], g_ledge[0x100];
alignas(16) uint8_t g_splineActor[0x100], g_splineComp[0xc0], g_regionActor[0x100], g_regionObj[0x90];
ledge::CurveObject g_path;
CrawlSplineTarget g_spline;
CrawlRegion g_crawlRegion;
Vec3 g_rayHit;
bool g_splineLive, g_splineCompLive, g_regionLive, g_regionTransform, g_rayHits, g_runSpline = false;
uint32_t g_markupId;
void* g_tmVt[0x90];
void* g_smVt[0x10];
void* g_compVt[0x10];
alignas(16) uint8_t g_sm[0xe40];
template <class T>
T at_tm(size_t o) {
  T v;
  std::memcpy(&v, g_tm + o, sizeof v);
  return v;
}
struct Obj {
  uint32_t id;
} g_tgtObj, g_lineObj;
WallTargetEntry g_entry;
Mat4 g_entMat;
void* g_lpPtr;
bool g_hasEntry, g_ability, g_down, g_pressed, g_gate, g_entRes, g_hasComp, g_hasWorld, g_lineRes, g_curveCls,
    g_hasLpp, g_tgtRes, g_ledgeRes, g_hasLedge, g_reqOk;
uint32_t g_action, g_zipId;
uint8_t g_tdExe[sizeof(ZipToWallTD)], g_gtdExe[sizeof(ZipToGroundTD)];
bool g_groundOk;

Vec3 offsetOf(const EntHandle& h) {
  return {float(h.w[0] & 0xff) - 128.0f, float(h.w[1] & 0xff) * 0.5f, float((h.w[0] >> 8) & 0xff) - 7.25f};
}
EntHandle handleOf(uint32_t id) { return {{id ^ 0x1111u, 0x2222u}}; }

MSABI void* o_wallTarget(void* t) {
  elog(0x11490d0, t == g_targeting);
  return g_hasEntry ? &g_entry : nullptr;
}
MSABI uint8_t o_ability(void* hero, uint32_t i) {
  elog(0x1048c30, i, hero == g_hero);
  return g_ability;
}
MSABI uint32_t o_binding(void* p, uint32_t n) {
  elog(0x381260, n, p == (void*)RVA(0xac3d400));
  return g_action;
}
MSABI uint8_t o_actionDown(void* bc, uint32_t action, uint8_t r8) {
  elog(0x1056910, action, r8 | uint64_t(bc == g_bc) << 8);
  return g_down;
}
MSABI uint8_t o_pressed(void* bc, uint32_t hash, float t, uint64_t r9, uint8_t s20) {
  elog(0x1056720, hash, bits(t) | uint64_t(bc == g_bc) << 32 | uint64_t(r9 | s20) << 33);
  return g_pressed;
}
MSABI uint8_t o_gate(void* tm, uint8_t a) {
  elog(0x1139300, tm == g_tm, a);
  return g_gate;
}
MSABI void* o_entResolve(const EntHandle* h) {
  elog(0x34d2d20, h->w[0], h->w[1]);
  return g_entRes ? g_entObj : nullptr;
}
MSABI void* o_comp(void*, void* cls) {
  if (cls != (void*)RVA(0xae9ec10)) std::abort();
  return g_hasComp ? g_comp : nullptr;
}
MSABI void* o_lineResolve(const uint32_t* id) {
  elog(0x28a8971, *id);
  g_lineObj.id = *id;
  return g_lineRes ? &g_lineObj : nullptr;
}
MSABI EntHandle* o_fromEntity(EntHandle* out, const Obj* ent) {
  *out = ent ? handleOf((const void*)ent == g_splineActor ? g_spline.Id : ent->id) : EntHandle{};
  return out;
}
MSABI void* o_compClass(void*) { return (void*)RVA(g_curveCls ? 0xae9ed10 : 0xae9ec10); }
MSABI void* o_bbbf10(void*) { return g_hasLpp ? g_splineActor : nullptr; }
MSABI uint8_t o_vf132() {
  elog(0x420);
  return 0;
}
MSABI void* o_splineComp(void*, void* cls) {
  if (cls != (void*)RVA(0xb1f8d50)) std::abort();
  return g_splineCompLive ? g_splineComp : nullptr;
}
MSABI void* o_regionResolve(const uint32_t* id) {
  elog(0x28a8972, *id);
  return g_regionLive ? g_regionActor : nullptr;
}
MSABI void o_rayBegin(uint8_t* query, uint32_t shape) {
  std::memset(query, 0, 0x28);
  elog(0x2bcdee0, shape);
}
MSABI void o_rayEnd(void*) { elog(0x2bd6b90); }
MSABI void* o_crawlRay(void*, void*, const Vec3* from, const Vec3* to, const char*) {
  elog(0x2c00720, vbits(*from), bits(from->z));
  elog(0x2c00721, vbits(*to), bits(to->z));
  return g_rayHits ? &g_rayHit : nullptr;
}
MSABI const Vec3* o_rayPosition(void* hit, uint32_t n) {
  if (hit != &g_rayHit || n) std::abort();
  elog(0x2bf1a40);
  return &g_rayHit;
}
MSABI uint32_t* o_markupId(void*, uint32_t* out) { return *out = g_markupId, out; }
MSABI uint32_t* o_handleId(const EntHandle* h, uint32_t* out) {
  *out = h->w[0] ^ 0x5a5a5a5a;
  return out;
}
MSABI uint32_t* o_zipId(void* t, uint32_t* out) {
  if (t != g_targeting) std::abort();
  *out = g_zipId;
  return out;
}
MSABI void o_zipClear(void* t) { elog(0x1142550, t == g_targeting); }
MSABI void* o_tgtResolve(const uint32_t* id) {
  elog(0x28a8970, *id);
  g_tgtObj.id = *id;
  return g_tgtRes ? &g_tgtObj : nullptr;
}
MSABI Vec3* o_toLocal(Vec3* out, const Vec3* w, const EntHandle* h) {
  elog(0x3535fd0, vbits(*w), bits(w->z) | uint64_t(h->w[0]) << 32);
  const Vec3 o = offsetOf(*h);
  *out = {w->x - o.x, w->y - o.y, w->z - o.z};
  return out;
}
MSABI Vec3* o_dirToLocal(Vec3* out, const Vec3* d, const EntHandle* h) {
  elog(0x3535910, vbits(*d), bits(d->z) | uint64_t(h->w[0]) << 32);
  *out = {d->y, d->z, -d->x};
  return out;
}
MSABI Vec3* o_toWorld(Vec3* out, const Vec3* l, const EntHandle* h) {
  elog(0x3536b80, vbits(*l), bits(l->z) | uint64_t(h->w[0]) << 32);
  const Vec3 o = offsetOf(*h);
  *out = {l->x + o.x, l->y + o.y, l->z + o.z};
  return out;
}
MSABI void* o_ledgeResolve(const EntHandle* h) {
  elog(0x34d2d21, h->w[0], h->w[1]);
  return g_ledgeRes ? g_ledgeEnt : nullptr;
}
MSABI void* o_ledgeComp(void*, void* cls) {
  if (cls != (void*)RVA(0xb1f8b70)) std::abort();
  return g_hasLedge ? g_ledge : nullptr;
}
MSABI uint8_t o_request(void* sm, void* cls, const uint8_t* td) {
  if (sm != g_sm) std::abort();
  if (cls == (void*)RVA(0xb2564b0)) {
    elog(0x50, 1, 1);
    std::memcpy(g_tdExe, td, sizeof g_tdExe);
    return g_reqOk;
  }
  if (cls != (void*)RVA(0xb2559b0)) std::abort();
  elog(0x50, 2, 1);
  std::memcpy(g_gtdExe, td, sizeof g_gtdExe);
  return g_groundOk;
}
// vf130 world.
alignas(16) PerchRecord g_rec;
uint32_t g_otherType;
bool g_hasRec, g_hasOther, g_heroNull, g_region, g_hasChar;
uint8_t g_heroState[0x20];
uint32_t g_char;
MSABI void* o_floorTarget(void* t, uint8_t a) {
  elog(0x11488b0, t == g_targeting, a);
  return g_hasRec ? &g_rec : nullptr;
}
MSABI void* o_floorOther(void* t) {
  elog(0x11490c0, t == g_targeting);
  return g_hasOther ? &g_otherType : nullptr;
}
MSABI uint8_t o_heroState(void* hero, uint32_t n) {
  elog(0x1049190, n, hero == g_hero);
  return g_heroState[n];
}
MSABI uint8_t o_region(const Vec3* p) {
  elog(0x14541d0, vbits(*p), bits(p->z));
  return g_region;
}
MSABI uint32_t o_character(void* c) {
  elog(0x1069260, c == g_hero + 8);
  return g_char;
}
MSABI void o_consume(void* bc, uint32_t hash, float f, uint64_t r9, uint8_t s20) {
  elog(0x1056b90, hash, bits(f) | uint64_t(bc == g_bc) << 32 | uint64_t(r9 | s20) << 33);
}

#define NO(...) __VA_ARGS__ override { std::abort(); }
struct PortQ final : SplineCrawlQueries {
  ZipToWallTD td{};
  // TmQueries
  NO(const PerchRecord* Target()) NO(const PerchRecord* TargetAlt()) NO(bool TransitionPerch(bool))
  NO(bool Entity(const EntHandle&, uint32_t*, const LedgePathComponent**, bool*, EntHandle*))
  bool Trigger(uint32_t hash) override {
    elog(0x1056720, hash, bits(0.2f) | 1ull << 32);
    return g_pressed;
  }
  bool Gate() override {
    elog(0x1139300, 1, 0);
    return g_gate;
  }
  Vec3 ToLocal(const EntHandle& h, const Vec3& w) override { return o_toLocal(&tmp, &w, &h), tmp; }
  Vec3 ToWorld(const EntHandle& h, const Vec3& l) override { return o_toWorld(&tmp, &l, &h), tmp; }
  NO(EntHandle Handle48(bool)) NO(float PerchDist()) NO(uint32_t CustomAnim()) NO(bool CustomModeA())
  NO(bool CustomPickA(EntHandle*, const Vec3&, const Vec3&)) NO(bool CustomModeB(EntHandle*, const Vec3&))
  NO(bool CustomModeB2()) NO(bool CustomEntityDist(const EntHandle&, const Vec3&, float*))
  NO(bool Request(uint32_t, const PointLaunchTD&)) NO(bool RequestLedge(uint32_t, const PerchRecord&))
  NO(void ClearTarget()) NO(void SetTarget(uint32_t)) NO(void SetTargetOwner())
  void Sound(uint32_t hash) override {
    if (!g_sm[0xe38]) elog(0x1056b90, hash, bits(0.0f) | 1ull << 32);
  }
  // WallTmQueries
  const WallTargetEntry* WallTarget() override {
    elog(0x11490d0, 1);
    return g_hasEntry ? &g_entry : nullptr;
  }
  bool Ability13() override {
    elog(0x1048c30, 0x13, 1);
    return g_ability;
  }
  uint32_t Binding() override {
    elog(0x381260, 0xc, 1);
    return g_action;
  }
  bool ActionDown(uint32_t action) override {
    elog(0x1056910, action, 1 | 1 << 8);
    return g_down;
  }
  bool TargetEntity(const EntHandle& h, WallEntity* out) override {
    elog(0x34d2d20, h.w[0], h.w[1]);
    if (!g_entRes) return false;
    out->Comp = g_hasComp;
    if (!g_hasComp) return true;
    out->UseForward = g_comp[0x68];
    out->World = g_hasWorld ? g_entMat : *(const Mat4*)RVA(0xa019980);
    uint32_t lineId;
    std::memcpy(&lineId, g_comp + 0x4c, 4);
    elog(0x28a8971, lineId);
    out->LineLive = g_lineRes;
    out->Line = handleOf(lineId);
    out->LineAlways = g_comp[0x69];
    out->Curve = g_curveCls && g_hasLpp && g_lpPtr && g_path.x.f5c >> 24 == 4;
    out->CurvePath = &g_path.x;
    out->CurveActor = g_spline.Surface;
    out->Id = g_markupId;
    out->LineId = lineId;
    return true;
  }
  bool CurveCrawl(const TmFields& tm, uint32_t flags, const WallTargetEntry& target,
                   const WallEntity& markup, const Vec3& axis) override {
    if (!g_runSpline) return elog(0x420), false;
    return TransitionZipToSplineCrawl(tm, flags, markup.CurveActor, target.Pos, axis, true, &markup, *this);
  }
  const CrawlSplineTarget* CrawlSpline(const EntHandle&) override {
    return g_splineLive && g_splineCompLive ? &g_spline : nullptr;
  }
  const CrawlRegion* CrawlUpRegion(uint32_t id) override {
    elog(0x28a8972, id);
    return g_regionLive && g_regionTransform && g_regionObj[0x5f] == 2 ? &g_crawlRegion : nullptr;
  }
  void CrawlRayBegin() override { elog(0x2bcdee0, 0x10); }
  bool CrawlRay(const Vec3& from, const Vec3& to, Vec3* hit) override {
    elog(0x2c00720, vbits(from), bits(from.z));
    elog(0x2c00721, vbits(to), bits(to.z));
    if (!g_rayHits) return false;
    elog(0x2bf1a40);
    *hit = g_rayHit;
    return true;
  }
  void CrawlRayEnd() override { elog(0x2bd6b90); }
  EntHandle CrawlLine(const WallEntity& markup) override {
    elog(0x28a8971, markup.LineId);
    return g_lineRes ? handleOf(markup.LineId) : EntHandle{};
  }
  uint32_t HandleId(const EntHandle& h) override { return h.w[0] ^ 0x5a5a5a5a; }
  uint32_t ZipTargetId() override { return g_zipId; }
  void ZipTargetClear() override { elog(0x1142550, 1); }
  EntHandle EntityOf(uint32_t id) override {
    elog(0x28a8970, id);
    return g_tgtRes ? handleOf(id) : EntHandle{};
  }
  Vec3 DirToLocal(const EntHandle& h, const Vec3& d) override { return o_dirToLocal(&tmp, &d, &h), tmp; }
  const LedgePathComponent* Ledge(const EntHandle& h) override {
    elog(0x34d2d21, h.w[0], h.w[1]);
    return g_ledgeRes && g_hasLedge ? (const LedgePathComponent*)g_ledge : nullptr;
  }
  bool RequestWall(const ZipToWallTD& t) override {
    elog(0x50, 1, 1);
    td = t;
    return g_reqOk;
  }
  void Consume(uint32_t hash) override { elog(0x1056b90, hash, bits(0.0f) | 1ull << 32); }
  const PerchRecord* FloorTarget() override {
    elog(0x11488b0, 1, 0);
    return g_hasRec ? &g_rec : nullptr;
  }
  bool FloorBlocked() override {
    elog(0x11490c0, 1);
    return g_hasOther && g_otherType == 0x10;
  }
  bool HeroInState() override {
    if (g_heroNull) return false;
    for (uint32_t n : {6u, 8u, 0xeu, 0x13u}) {
      elog(0x1049190, n, 1);
      if (g_heroState[n]) return true;
    }
    return false;
  }
  void SetZipSurface(uint32_t kind) override { surface = kind; }
  bool FloorRegion(const Vec3& p) override {
    elog(0x14541d0, vbits(p), bits(p.z));
    return g_region;
  }
  uint32_t Character() override {
    if (!g_hasChar) return 0;
    elog(0x1069260, 1);
    return g_char;
  }
  bool RequestGround(const ZipToGroundTD& t) override {
    elog(0x50, 2, 1);
    gtd = t;
    return g_groundOk;
  }
  ZipToGroundTD gtd{};
  uint32_t surface = 0xdeadbeef;

 private:
  Vec3 tmp;
};

void random_world(Rng& r, uint32_t& flags) {
  for (size_t o = 0x6e0; o < 0xa30; o += 4) put(g_tm, o, (uint32_t)r.next());
  const Mat4 H = r.rot(10, 60.0f);
  std::memcpy(g_tm + 0x6e0, &H, sizeof H);
  uint32_t f7c0 = (uint32_t)r.next() & ~(1u << 28), f7c4 = (uint32_t)r.next() & ~(1u << 10);
  if (r.chance(8)) f7c0 |= 1u << 28;
  if (r.chance(8)) f7c4 |= 1u << 10;
  put(g_tm, 0x7c0, f7c0);
  put(g_tm, 0x7c4, f7c4);
  flags = (uint32_t)r.next();

  for (size_t o = 0; o < sizeof g_entry; o++) ((uint8_t*)&g_entry)[o] = (uint8_t)r.next();
  g_entry.Handle = {{(uint32_t)r.next(), (uint32_t)r.next()}};
  g_entry.Normal = r.chance(10) ? r.v(2.0f) : r.unit();
  if (r.chance(30)) g_entry.Normal = {r.f(0.3f), r.chance(50) ? -1.0f : 1.0f, r.f(0.3f)};
  const Vec3 hp = {H.r[3].x, H.r[3].y, H.r[3].z}, d = r.v(40.0f);
  g_entry.Pos = r.chance(5) ? hp : Vec3{hp.x + d.x, hp.y + d.y, hp.z + d.z};
  g_entry.Pressed = r.chance(50), g_entry.NoInput = r.chance(20), g_entry.Reuse = r.chance(30);

  g_hasEntry = r.chance(95), g_ability = r.chance(85), g_down = r.chance(40), g_pressed = r.chance(60);
  g_gate = r.chance(60);
  g_action = r.chance(30) ? 0 : (uint32_t)r.next();
  g_entRes = r.chance(80), g_hasComp = r.chance(80), g_hasWorld = r.chance(80), g_lineRes = r.chance(50);
  g_entMat = r.rot(10, 60.0f);
  if (r.chance(20)) {
    const Vec3& n = g_entry.Normal;
    const float s = r.chance(50) ? 1.0f : -1.0f;
    g_entMat.r[2] = {n.x * s, n.y * s, n.z * s, 0.0f};
  }
  put(g_entObj, 0, g_hasWorld ? (void*)&g_entMat : nullptr);
  put(g_entObj, 0x88, (uint16_t)(r.chance(50) ? 1 : 0));
  put(g_comp, 0, (void*)g_compVt);
  put(g_comp, 0x10, (void*)g_entObj);
  put(g_comp, 0x4c, (uint32_t)r.next());
  g_comp[0x68] = r.chance(60), g_comp[0x69] = (uint8_t)(r.chance(50) ? 1 : 0);
  g_curveCls = r.chance(15), g_hasLpp = r.chance(70);
  g_lpPtr = r.chance(80) ? (void*)&g_path.x : nullptr;
  g_path.x.f5c = (g_path.x.f5c & 0x00ffffff) | uint32_t(r.chance(50) ? 4 : 1) << 24;
  put(g_splineActor, 0, g_lpPtr);
  g_zipId = r.chance(30) ? g_entry.Handle.w[0] ^ 0x5a5a5a5a : (uint32_t)r.next();
  g_tgtRes = r.chance(90), g_ledgeRes = r.chance(80), g_hasLedge = r.chance(70);
  put(g_ledgeEnt, 0x88, (uint16_t)(r.chance(50) ? 1 : 0));
  for (size_t o = 0; o < 0x90; o++) g_ledge[o] = (uint8_t)r.next();
  g_reqOk = r.chance(80);
}

void random_spline(Rng& r, const Vec3& point) {
  Vec3 pts[5];
  const int n = 3 + int(r.next() % 3);
  for (int j = 0; j < n; j++) pts[j] = r.v(15.0f);
  ledge::InitFromPoints(g_path, pts, n, 0.0f);
  g_path.x.m = r.rot(0, 30.0f);
  g_path.x.f5c = 0x04000000 | ledge::MatrixClass(g_path.x.m, &g_path.x.scale);
  g_lpPtr = &g_path.x;
  put(g_splineActor, 0, g_lpPtr);
  const uint16_t serial = uint16_t(r.next());
  const uint32_t index = uint32_t(r.next());
  put(g_splineActor, 8, serial);
  put(g_splineActor, 0xc, index);
  put(g_splineActor, 0x88, uint16_t(r.chance(50)));
  g_spline.Id = uint32_t(serial & 0x7ff) << 20 | (index & 0xfffff);
  g_spline.Surface = handleOf(g_spline.Id);
  g_spline.Path = &g_path.x;
  g_spline.Region = uint32_t(r.next());
  g_spline.Reference = uint32_t(r.next() % 5);
  g_spline.Radius = r.f(10.0f);
  g_spline.Invert = r.chance(50);
  put(g_splineComp, 0x10, (void*)g_splineActor);
  put(g_splineComp, 0x90, g_spline.Region);
  put(g_splineComp, 0x9c, g_spline.Reference);
  put(g_splineComp, 0xa0, g_spline.Radius);
  g_splineComp[0xb0] = g_spline.Invert ? 2 : 0;
  g_splineLive = r.chance(95), g_splineCompLive = r.chance(90);
  g_regionLive = r.chance(85), g_regionTransform = r.chance(95);
  g_crawlRegion.World = r.rot(0, 60.0f);
  if (r.chance(60)) {
    const Vec3 center = ledge::ClosestSplineWorld(g_path.x, point, nullptr, nullptr, 8);
    g_crawlRegion.World.r[3] = {center.x, center.y, center.z, 1.0f};
  }
  g_crawlRegion.Half = {r.uni(0.5f, 15), r.uni(0.5f, 15), r.uni(0.5f, 15)};
  g_crawlRegion.Shape = uint8_t(r.next() % 6);
  std::memcpy(g_regionObj, &g_crawlRegion.World, sizeof(Mat4));
  put(g_regionObj, 0x50, g_crawlRegion.Half);
  g_regionObj[0x5f] = r.chance(90) ? 2 : 1;
  g_regionObj[0x86] = g_crawlRegion.Shape;
  put(g_regionActor, 0, g_regionTransform ? (void*)g_regionObj : nullptr);
  g_rayHits = r.chance(85);
  g_rayHit = r.v(60.0f);
  g_markupId = r.chance(40) ? g_zipId : uint32_t(r.next());
}

WallEntity spline_markup() {
  WallEntity m{};
  m.UseForward = g_comp[0x68];
  m.World = g_hasWorld ? g_entMat : *(const Mat4*)RVA(0xa019980);
  m.LineAlways = g_comp[0x69];
  m.Id = g_markupId;
  std::memcpy(&m.LineId, g_comp + 0x4c, 4);
  m.CurveActor = g_spline.Surface;
  m.CurvePath = &g_path.x;
  return m;
}

void random_floor(Rng& r) {
  for (size_t o = 0; o < sizeof g_rec; o++) ((uint8_t*)&g_rec)[o] = (uint8_t)r.next();
  static const float edges[] = {0.71f, 0.85f, 0.9f, -0.8f};
  g_rec.Normal = r.unit();
  g_rec.Normal.y = r.chance(15) ? edges[r.next() % 4] : r.chance(10) ? r.f(2.0f) : r.uni(-1.0f, 1.0f);
  const Vec3 hp = {at_tm<float>(0x710), at_tm<float>(0x714), at_tm<float>(0x718)}, d = r.v(40.0f);
  g_rec.Target = r.chance(5) ? hp : Vec3{hp.x + d.x, hp.y + d.y, hp.z + d.z};
  g_rec.F125 = r.chance(50) ? 0 : r.chance(80) ? 1 : (uint8_t)r.next();
  g_rec.F126 = r.chance(50) ? 0 : r.chance(80) ? 1 : (uint8_t)r.next();
  g_hasRec = r.chance(95), g_hasOther = r.chance(50);
  g_otherType = r.chance(30) ? 0x10 : (uint32_t)r.next();
  g_heroNull = r.chance(15);
  put(g_cache, 0x128, g_heroNull ? nullptr : (void*)g_hero);
  for (uint32_t n : {6u, 8u, 0xeu, 0x13u}) g_heroState[n] = r.chance(15);
  g_region = r.chance(50), g_hasChar = r.chance(80);
  g_char = r.chance(50) ? 0x3634a525 : (uint32_t)r.next();
  put(g_cache, 0x78, g_hasChar ? (void*)(g_hero + 8) : nullptr);
  g_sm[0xe38] = r.chance(30);
  g_groundOk = r.chance(70);
  put(g_tm, 0xa5c, 0xdeadbeefu);
}

bool same_td(const uint8_t* got, const uint8_t* want, size_t n = sizeof(ZipToWallTD)) {
  for (size_t o = 0; o < n; o++) {
    if ((o >= 5 && o < 0x24) || o == 0x86 || o == 0x87 || o >= 0xb1) continue;
    const uint8_t m = o == 0x85 ? 3 : 0xff;
    if ((got[o] & m) != (want[o] & m)) return false;
  }
  return true;
}

void dump(uint64_t i, bool got, bool want, const std::vector<Ev>& exeLog, const uint8_t* td, const uint8_t* tdExe,
          size_t n) {
  std::printf("case %llu: port %d exe %d, %zu | %zu events\n", (unsigned long long)i, got, want, g_log.size(),
              exeLog.size());
  for (size_t k = 0; k < std::max(g_log.size(), exeLog.size()); k++) {
    auto show = [](const std::vector<Ev>& l, size_t k) {
      if (k < l.size())
        std::printf(" %8llx %16llx %16llx", (unsigned long long)l[k].op, (unsigned long long)l[k].a,
                    (unsigned long long)l[k].b);
      else
        std::printf(" %42s", "-");
    };
    show(g_log, k);
    std::printf("  |");
    show(exeLog, k);
    std::printf("\n");
  }
  if (td)
    for (size_t o = 0; o < n; o++)
      if (td[o] != tdExe[o]) std::printf("  td +0x%02zx: got %02x want %02x\n", o, td[o], tdExe[o]);
}

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  const uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 300000;
  load_images();
  thread_setup();
  ((MSABI void (*)())RVA(0x294f60))();
  ((MSABI void (*)())RVA(0x294fa0))();
  const Vec3 initPoints[] = {{-3, 0, 0}, {0, 0, 2}, {3, 0, 0}};
  ledge::InitFromPoints(g_path, initPoints, 3, 0.0f);

  patch_call(0x111e3ae, (void*)&o_wallTarget);
  patch_call(0x111e3cd, (void*)&o_ability);
  patch_call(0x111e3e8, (void*)&o_binding);
  patch_call(0x111e3fd, (void*)&o_actionDown);
  patch_call(0x111e429, (void*)&o_pressed);
  patch_call(0x111e435, (void*)&o_gate);
  patch_call(0x111e473, (void*)&o_entResolve);
  patch_call(0x111e4a4, (void*)&o_comp);
  patch_call(0x111e4af, (void*)&o_comp);
  patch_call(0x111e595, (void*)&o_lineResolve);
  patch_call(0x111e5a7, (void*)&o_fromEntity);
  patch_call(0x111e5d4, (void*)&o_bbbf10);
  patch_call(0x111e677, (void*)&o_handleId);
  patch_call(0x111e68c, (void*)&o_zipId);
  patch_call(0x111e6a4, (void*)&o_zipClear);
  patch_call(0x111e6cd, (void*)&o_handleId);
  patch_call(0x13a0d51, (void*)&o_tgtResolve);
  patch_call(0x13a0d5d, (void*)&o_fromEntity);
  patch_call(0x13a0dd2, (void*)&o_toLocal);
  patch_call(0x13b2c12, (void*)&o_dirToLocal);
  patch_call(0x13b2bd2, (void*)&o_dirToLocal);
  patch_call(0x13a0a1a, (void*)&o_toWorld);
  patch_call(0x13a0cad, (void*)&o_toWorld);
  patch_call(0x13a076c, (void*)&o_ledgeResolve);
  patch_call(0x13a078e, (void*)&o_ledgeComp);
  patch_call(0x13a079c, (void*)&o_ledgeComp);
  patch_call(0x13a07b5, (void*)&o_toWorld);
  patch_call(0x111e939, (void*)&o_consume);
  g_compVt[0x48 / 8] = (void*)&o_compClass;
  g_tmVt[0x420 / 8] = (void*)&o_vf132;
  g_smVt[0x50 / 8] = (void*)&o_request;
  put(g_sm, 0, (void*)g_smVt);
  put(g_tm, 0, (void*)g_tmVt);
  put(g_tm, 0x50, (void*)g_sm);
  put(g_tm, 0x60, (void*)g_bc);
  put(g_tm, 0x658, (void*)g_cache);
  put(g_cache, 0x258, (void*)g_targeting);
  put(g_cache, 0x128, (void*)g_hero);

  using Fn = MSABI uint8_t (*)(void*, uint32_t);
  auto fn = (Fn)RVA(0x111e330);
  Rng r(1);
  uint64_t bad = 0, nReq = 0, nOk = 0, nCurve = 0, nCeil = 0, nSteep = 0, nRef = 0;
  for (uint64_t i = 0; i < N; i++) {
    uint32_t flags;
    random_world(r, flags);
    g_log.clear();
    std::memset(g_tdExe, 0, sizeof g_tdExe);
    const bool want = fn(g_tm, flags);
    const std::vector<Ev> exeLog = g_log;
    const bool curve = std::find(exeLog.begin(), exeLog.end(), Ev{0x420, 0, 0}) != exeLog.end();
    if (curve) {
      nCurve++;
    }
    g_log.clear();
    TmFields tm;
    std::memcpy(&tm, g_tm + 0x6e0, sizeof tm);
    PortQ q;
    const bool got = TransitionZipToWall(tm, flags, q);
    const bool req = std::find(exeLog.begin(), exeLog.end(), Ev{0x50, 1, 1}) != exeLog.end();
    nReq += req, nOk += want;
    bool ok = got == want && g_log == exeLog;
    if (req) {
      ok = ok && same_td((const uint8_t*)&q.td, g_tdExe);
      nCeil += q.td.Base.Anim74 == 0x45f0577d;
      nSteep += q.td.Base.F80 == 2;
      nRef += q.td.Ref.x != 0.0f || q.td.Ref.y != 0.0f || q.td.Ref.z != 0.0f;
    }
    if (ok) continue;
    if (bad++ < 8) dump(i, got, want, exeLog, req ? (const uint8_t*)&q.td : nullptr, g_tdExe, sizeof(ZipToWallTD));
  }
  std::printf("wall_request_oracle vf131 0x111e330: %llu cases (%llu requests, %llu accepted, %llu ceiling, "
              "%llu steep, %llu with a reference; %llu curve delegations), %llu mismatches -> %s\n",
              (unsigned long long)N, (unsigned long long)nReq, (unsigned long long)nOk, (unsigned long long)nCeil,
              (unsigned long long)nSteep, (unsigned long long)nRef, (unsigned long long)nCurve,
              (unsigned long long)bad, bad ? "FAIL" : "PASS");
  uint64_t fails = bad;

  patch_call(0x111de69, (void*)&o_floorTarget);
  patch_call(0x111de74, (void*)&o_floorOther);
  for (uint64_t s : {0x111df59, 0x111df6a, 0x111df7b, 0x111df8c}) patch_call(s, (void*)&o_heroState);
  patch_call(0x111dfd1, (void*)&o_gate);
  patch_call(0x111dfed, (void*)&o_region);
  patch_call(0x111e16f, (void*)&o_character);
  patch_call(0x111e19f, (void*)&o_consume);
  auto fn130 = (Fn)RVA(0x111de10);
  bad = 0;
  uint64_t nWall = 0, nW = 0, nWallCeil = 0, nGround = 0, nGroundAfter = 0, nGroundSteep = 0, nSurface = 0;
  for (uint64_t i = 0; i < N; i++) {
    uint32_t flags;
    random_world(r, flags);
    random_floor(r);
    g_log.clear();
    std::memset(g_tdExe, 0, sizeof g_tdExe);
    std::memset(g_gtdExe, 0, sizeof g_gtdExe);
    const bool want = fn130(g_tm, flags);
    const std::vector<Ev> exeLog = g_log;
    const uint32_t wantSurface = at_tm<uint32_t>(0xa5c);
    g_log.clear();
    TmFields tm;
    std::memcpy(&tm, g_tm + 0x6e0, sizeof tm);
    PortQ q;
    const bool got = TransitionZipToFloor(tm, flags, q);
    const bool wall = std::find(exeLog.begin(), exeLog.end(), Ev{0x50, 1, 1}) != exeLog.end();
    const bool ground = std::find(exeLog.begin(), exeLog.end(), Ev{0x50, 2, 1}) != exeLog.end();
    bool ok = got == want && g_log == exeLog && q.surface == wantSurface;
    nSurface += wantSurface != 0xdeadbeef;
    if (wall) {
      ok = ok && same_td((const uint8_t*)&q.td, g_tdExe);
      nWall++, nW += q.td.Base.Anim74 == 0xff52b934, nWallCeil += q.td.Base.Anim74 == 0x45f0577d;
    }
    if (ground) {
      ok = ok && same_td((const uint8_t*)&q.gtd, g_gtdExe, sizeof(ZipToGroundTD));
      nGround++, nGroundAfter += wall, nGroundSteep += q.gtd.Base.F80 == 2;
    }
    if (ok) continue;
    if (bad++ < 8) {
      std::printf("surface port %08x exe %08x\n", q.surface, wantSurface);
      dump(i, got, want, exeLog, wall ? (const uint8_t*)&q.td : nullptr, g_tdExe, sizeof(ZipToWallTD));
      if (ground) dump(i, got, want, exeLog, (const uint8_t*)&q.gtd, g_gtdExe, sizeof(ZipToGroundTD));
    }
  }
  std::printf("wall_request_oracle vf130 0x111de10: %llu cases (%llu surface writes; %llu ZipToWall requests: %llu "
              "floor 0xff52b934, %llu ceiling; %llu ZipToGround requests: %llu after a refused ZipToWall, %llu steep), "
              "%llu mismatches -> %s\n",
              (unsigned long long)N, (unsigned long long)nSurface, (unsigned long long)nWall, (unsigned long long)nW,
              (unsigned long long)nWallCeil, (unsigned long long)nGround, (unsigned long long)nGroundAfter,
              (unsigned long long)nGroundSteep, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  fails += bad;

  // Complete vf132, with the original spline/shape/math calls intact. Only actor/component/region
  // resolution and collision world calls are patched. Compare ray endpoints, call order and TD bytes.
  patch_call(0x111eaf2, (void*)&o_splineComp);
  patch_call(0x111eafd, (void*)&o_splineComp);
  patch_call(0x111eb17, (void*)&o_rayBegin);
  patch_call(0x111eb24, (void*)&stub_zero);
  patch_call(0x111eb30, (void*)&stub_void);
  patch_call(0x111eb3c, (void*)&stub_void);
  patch_call(0xf9c1fc, (void*)&o_regionResolve);
  for (uint64_t site : {0x111ecf4, 0x111ef2f, 0x111f0c6}) patch_call(site, (void*)&o_crawlRay);
  for (uint64_t site : {0x111ed07, 0x111f0eb}) patch_call(site, (void*)&o_rayPosition);
  patch_call(0x111f2bb, (void*)&o_fromEntity);
  patch_call(0x111f2e9, (void*)&o_lineResolve);
  patch_call(0x111f2f8, (void*)&o_fromEntity);
  patch_call(0x111f389, (void*)&o_zipId);
  patch_call(0x111f398, (void*)&o_markupId);
  patch_call(0x111f3ae, (void*)&o_zipClear);
  patch_call(0x111f4d6, (void*)&o_rayEnd);
  using Fn132 = MSABI uint8_t (*)(void*, uint32_t, void*, const Vec3*, const Vec3*, uint8_t, void*);
  auto fn132 = (Fn132)RVA(0x111ea60);
  bad = 0;
  uint64_t nSplineReq = 0, nSplineOk = 0, nUp = 0, nNear = 0, nEye = 0, nMarkup = 0, nReset = 0;
  for (uint64_t i = 0; i < N; i++) {
    uint32_t flags;
    random_world(r, flags);
    const Vec3 point = r.v(40.0f);
    random_spline(r, point);
    const Vec3 axis = r.chance(10) ? Vec3{0, 0, 0} : r.unit();
    const bool near = r.chance(50), markupPresent = r.chance(70);
    const WallEntity markup = spline_markup();
    TmFields tm;
    std::memcpy(&tm, g_tm + 0x6e0, sizeof tm);
    PortQ counter;
    Vec3 up;
    const bool hasUp = g_splineLive && g_splineCompLive && CrawlSplineUp(g_spline, point, &up, counter);
    if (g_splineLive && g_splineCompLive) {
      nUp += hasUp, nNear += !hasUp && near, nEye += !hasUp && !near;
    }
    g_log.clear();
    std::memset(g_tdExe, 0, sizeof g_tdExe);
    const bool want = fn132(g_tm, flags, g_splineLive ? g_splineActor : nullptr, &point, &axis, near,
                            markupPresent ? g_comp : nullptr);
    const std::vector<Ev> exeLog = g_log;
    g_log.clear();
    PortQ q;
    const bool got = TransitionZipToSplineCrawl(tm, flags, g_spline.Surface, point, axis, near,
                                               markupPresent ? &markup : nullptr, q);
    const bool req = std::find(exeLog.begin(), exeLog.end(), Ev{0x50, 1, 1}) != exeLog.end();
    bool ok = got == want && g_log == exeLog;
    nSplineReq += req, nSplineOk += want, nMarkup += markupPresent;
    if (req) {
      ok = ok && same_td((const uint8_t*)&q.td, g_tdExe);
      nReset += q.td.Base.F85 == 3;
    }
    if (ok) continue;
    if (bad++ < 8) dump(i, got, want, exeLog, req ? (const uint8_t*)&q.td : nullptr, g_tdExe, sizeof(ZipToWallTD));
  }
  std::printf("wall_request_oracle vf132 0x111ea60: %llu cases (%llu requests, %llu accepted; %llu up, "
              "%llu near, %llu eye; %llu markup, %llu reuse), %llu mismatches -> %s\n",
              (unsigned long long)N, (unsigned long long)nSplineReq, (unsigned long long)nSplineOk,
              (unsigned long long)nUp, (unsigned long long)nNear, (unsigned long long)nEye,
              (unsigned long long)nMarkup, (unsigned long long)nReset, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  fails += bad;

  using ContainsFn = MSABI uint8_t (*)(const Vec3*, uint32_t, const Mat4*, const Vec3*, float);
  auto contains = (ContainsFn)RVA(0x2df8f30);
  bad = 0;
  uint64_t nInside = 0, nBoundary = 0, nSpecial = 0;
  for (uint64_t i = 0; i < N; i++) {
    CrawlRegion region{r.rot(10, 20.0f), {r.uni(0.1f, 10), r.uni(0.1f, 10), r.uni(0.1f, 10)},
                        uint8_t(r.next() % 7)};
    Vec3 point = r.v(40);
    float height = r.chance(80) ? 0.5f : r.f(2);
    if (r.chance(20)) {
      region.World = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
      region.Half = {1, 1, 1};
      point = {r.chance(50) ? -1.0f : 1.0f, 0, 0};
      nBoundary++;
    }
    if (r.chance(5)) {
      point.x = FloatFromBits(r.chance(50) ? 0x7fc12345 : 0x7f800000);
      nSpecial++;
    }
    if (r.chance(5)) region.Half.y = r.chance(50) ? 0.0f : -0.0f;
    const bool want = contains(&point, region.Shape, &region.World, &region.Half, height);
    const bool got = CrawlRegionContains(region, point, height);
    nInside += want;
    if (got != want && bad++ < 8)
      std::printf("region case %llu shape %u: port %d exe %d, point %g,%g,%g, height %g\n",
                  (unsigned long long)i, region.Shape, got, want, point.x, point.y, point.z, height);
  }
  std::printf("wall_request_oracle region 0x2df8f30: %llu cases (%llu inside, %llu boundary, %llu special), "
              "%llu mismatches -> %s\n", (unsigned long long)N, (unsigned long long)nInside,
              (unsigned long long)nBoundary, (unsigned long long)nSpecial, (unsigned long long)bad,
              bad ? "FAIL" : "PASS");
  fails += bad;

  g_runSpline = true;
  g_tmVt[0x420 / 8] = (void*)fn132;
  bad = 0;
  uint64_t nChain = 0;
  for (uint64_t i = 0; i < N / 10; i++) {
    uint32_t flags;
    random_world(r, flags);
    random_spline(r, g_entry.Pos);
    g_splineLive = true;
    g_hasLpp = g_curveCls = g_hasComp = g_entRes = g_hasEntry = true;
    g_log.clear();
    std::memset(g_tdExe, 0, sizeof g_tdExe);
    const bool want = fn(g_tm, flags);
    const std::vector<Ev> exeLog = g_log;
    g_log.clear();
    TmFields tm;
    std::memcpy(&tm, g_tm + 0x6e0, sizeof tm);
    PortQ q;
    const bool got = TransitionZipToWall(tm, flags, q);
    const bool req = std::find(exeLog.begin(), exeLog.end(), Ev{0x50, 1, 1}) != exeLog.end();
    nChain += req;
    const bool ok = got == want && g_log == exeLog && (!req || same_td((const uint8_t*)&q.td, g_tdExe));
    if (ok) continue;
    if (bad++ < 8) dump(i, got, want, exeLog, req ? (const uint8_t*)&q.td : nullptr, g_tdExe, sizeof(ZipToWallTD));
  }
  std::printf("wall_request_oracle vf131 -> vf132: %llu cases (%llu requests), %llu mismatches -> %s\n",
              (unsigned long long)(N / 10), (unsigned long long)nChain, (unsigned long long)bad, bad ? "FAIL" : "PASS");
  fails += bad;
  return fails ? 1 : 0;
}
