// Oracle test of port/launch/ledge_snap.cpp: runs the original ledge snap 0x1457b40, the mover 0xfa54e0, the
// available-length walkers 0xfa9000 / 0xfa90f0, the next connected ledge 0xfa74d0, the connected ledges 0xfa5f60
// with their path search 0xf9de30 and the walking reach test 0xfa9840 from Spider-Man2.exe (mapped
// at 0x140000000, CRT imports bound to Wine's ucrtbase.dll) and the port on the same LedgeRefs over real ledge
// paths: the MSM2 tile data/msm2/raw/tile_i22_ledgepaths.dat1 and the Los Santos paths of
// data/gta/ledgepaths/gta_ledgepaths.tslp. Both sides read the same curve objects (port/ledge InitFromBaked,
// exe layout) and the same LedgePath components (flags, flags2 | 0x80, kind from the baked entry; walk marks
// +0x48 and the walk counter .data 0xb215cd4 shared). Calls leaving the snap code (tests/launch/snap_sites.inc)
// go to stubs: the handle resolve 0x34d2d20 (entity i + 1, a few dead), the component lookups, the candidate
// entity 0x28a8970, the entity handle 0x34d2b10, the spatial query 0x30f01e0 / 0x2cf93b0 (path bounding spheres,
// in path order) and its result buffer (0x2a6e520, or 0x3132ba0 inside the scope 0x2af35d0 / 0x2af3660); curve math runs natively; any other target aborts. Compared: return
// values, the LedgeRef bytes, outputs, every component's walk mark and the counter. Needs the game files.
#include <asm/prctl.h>
#include <immintrin.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/launch_snap.h"
#include "msm2/ledge.h"

using namespace msm2;
using namespace msm2::launch;
using ledge::CurveXform;
using ledge::Entry;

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
  Vec3 unit() {
    Vec3 d{uni(-1, 1), uni(-1, 1), uni(-1, 1)};
    float l = __builtin_sqrtf(d.x * d.x + d.y * d.y + d.z * d.z);
    if (l < 1e-3f) return {0, 1, 0};
    return {d.x / l, d.y / l, d.z / l};
  }
};

// ---- paths -------------------------------------------------------------------------------------------------

struct Path {
  std::unique_ptr<ledge::CurveObject> obj;
  alignas(16) uint8_t entity[0x90]{};  // +0x00 transform, +0x58 component holder, +0x88 0 (holder lookup)
  alignas(16) uint8_t comp[0xc0]{};    // LedgeWalkComp
  Vec3 c;
  float r;
  bool dead = false;
  bool doubled = false;  // two consecutive control points within sqrt(0.001) (the snap's bounds)
};

struct World {
  std::vector<Path> paths;
  int32_t* walk;
  const ledge::Sphere* querySphere = nullptr;

  LedgeWalkComp& comp(size_t i) { return *reinterpret_cast<LedgeWalkComp*>(paths[i].comp); }
  bool live(uint64_t h) const { return h >= 1 && h <= paths.size() && !paths[h - 1].dead; }

  int query(const ledge::Sphere& s, const CurveXform** out, int cap) const {
    int n = 0;
    for (size_t i = 0; i < paths.size() && n < cap; ++i) {
      const Path& p = paths[i];
      const float dx = p.c.x - s.center.x, dy = p.c.y - s.center.y, dz = p.c.z - s.center.z;
      const float reach = s.radius + p.r;
      if (dx * dx + dy * dy + dz * dz <= reach * reach) out[n++] = &p.obj->x;
    }
    return n;
  }
};
World g_w;

// Baked LedgePaths DAT1 body (volumes/MSM2_LEDGEPATHS.md): u32 count at +0x40, entries from +0x50.
void load_paths(const uint8_t* body, Rng& r) {
  uint32_t count;
  std::memcpy(&count, body + 0x40, 4);
  const uint8_t* e = body + 0x50;
  for (uint32_t i = 0; i < count; ++i) {
    const uint8_t* S = e + 0x60;
    uint32_t size;
    uint64_t flags;
    std::memcpy(&size, S + 0x7c, 4);
    std::memcpy(&flags, e + 0x50, 8);
    Path& p = g_w.paths.emplace_back();
    p.obj = std::make_unique<ledge::CurveObject>();
    CurveXform& x = p.obj->x;
    x.f5c = 0x04000000 | (r.chance(2) ? 0x1000 : 0);
    x.entity = uint32_t(g_w.paths.size());
    ledge::InitFromBaked(*p.obj, S, 0.0f);
    const CurveXform* xp = &x;
    std::memcpy(p.entity, &xp, 8);
    LedgeWalkComp& c = *reinterpret_cast<LedgeWalkComp*>(p.comp);
    c.Flags = flags;
    // Bit 6 (no connected ledges for 0xfa5f60) is set on most baked paths; cleared on 60 % for coverage.
    c.Flags2 = (e[0x5a] | 0x80) & (r.chance(60) ? ~0x40 : 0xff);
    c.Kind = e[0x5b];
    const Mat4& m = x.m;
    float sc = std::max(std::max(x.scale.x, x.scale.y), x.scale.z);
    p.c = {m.r[0].x * x.center.x + m.r[1].x * x.center.y + m.r[2].x * x.center.z + m.r[3].x,
           m.r[0].y * x.center.x + m.r[1].y * x.center.y + m.r[2].y * x.center.z + m.r[3].y,
           m.r[0].z * x.center.x + m.r[1].z * x.center.y + m.r[2].z * x.center.z + m.r[3].z};
    p.r = sc * x.radius;
    p.dead = r.chance(2);
    // Neither path set has doubled control points: copy one onto its neighbour in some paths.
    const ledge::Curve& cv = x.curve;
    if (cv.npts > 3 && r.chance(15)) {
      const int k = 1 + int(r.next() % (cv.npts - 1));
      p.obj->pts[k] = p.obj->pts[k - 1];
    }
    for (int k = 0; k + 1 < cv.npts + ((cv.flags & 1) ? 1 : 0); k++) {
      const Vec3 a = cv.pts[k], b = cv.pts[(k + 1) % cv.npts];
      p.doubled |= (a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z) < 0.001f;
    }
    e = S + (size & 0x7fffffff) + ((flags >> 25) & 1 ? 0x78 : 0) + ((flags >> 24) & 1 ? 4 : 0);
  }
}

std::vector<uint8_t> read_file(const std::string& path) {
  std::ifstream f(path, std::ios::binary);
  if (!f) {
    std::fprintf(stderr, "cannot read %s\n", path.c_str());
    std::exit(2);
  }
  return {std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>()};
}

// ---- engine stubs ------------------------------------------------------------------------------------------

size_t entity_index(const uint8_t* e) {
  for (size_t i = 0; i < g_w.paths.size(); i++)
    if (g_w.paths[i].entity == e) return i;
  std::fprintf(stderr, "unknown entity %p\n", (const void*)e);
  std::abort();
}

MSABI void* s_resolve(const uint64_t* h) { return g_w.live(*h) ? g_w.paths[*h - 1].entity : nullptr; }
MSABI void* s_holder_comp(const uint8_t* holder, uint64_t cls) {
  if (cls != RVA(0xb1f8b70)) std::abort();
  return g_w.paths[entity_index(holder - 0x58)].comp;
}
MSABI void* s_xform_entity(const uint32_t* id) { return g_w.live(*id) ? g_w.paths[*id - 1].entity : nullptr; }
MSABI uint64_t* s_entity_handle(uint64_t* out, const uint8_t* e) {
  *out = entity_index(e) + 1;
  return out;
}
MSABI bool s_handle_live(const uint64_t* h) { return g_w.live(*h); }
alignas(16) uint8_t g_shapeSphere[16];
MSABI void s_shape(uint8_t*, const float* center, float radius) {
  std::memcpy(g_shapeSphere, center, 12);
  std::memcpy(g_shapeSphere + 12, &radius, 4);
}
alignas(16) const CurveXform* g_results[0x80];
MSABI void* s_alloc(uint64_t size, uint64_t) {
  if (size != 0x400) std::abort();
  return g_results;
}
MSABI void* s_scope_alloc(void*, uint64_t size, uint64_t, uint64_t) { return s_alloc(size, 0); }
MSABI int s_query(void*, void*, uint32_t type, const uint8_t*, uint64_t, const CurveXform** buf, int cap,
                  uint64_t, uint64_t) {
  if ((type & 0xff) != 4 || buf != g_results || cap != 0x80) std::abort();
  ledge::Sphere s;
  std::memcpy(&s, g_shapeSphere, 16);
  return g_w.query(s, buf, cap);
}
MSABI void s_unknown() {
  std::fprintf(stderr, "snap code called an unstubbed engine function\n");
  std::abort();
}

struct Site {
  uint64_t site, target;
  int jmp, size;
};
const Site kSites[] = {
#include "snap_sites.inc"
};

void patch_sites() {
  const std::map<uint64_t, void*> stubs = {
      {0x34d2d20, (void*)&s_resolve},       {0x29bea20, (void*)&s_holder_comp}, {0x29becd0, (void*)&s_holder_comp},
      {0x28a8970, (void*)&s_xform_entity},  {0x34d2b10, (void*)&s_entity_handle}, {0x34d2c40, (void*)&s_handle_live},
      {0x30f01e0, (void*)&s_shape},         {0x30838d0, (void*)&stub_zero},     {0x2a6e590, (void*)&stub_zero},
      {0x2a6e520, (void*)&s_alloc},         {0x2a6e5e0, (void*)&stub_void},     {0x2cf93b0, (void*)&s_query},
      {0x2af4760, (void*)&stub_zero},       {0x2a6c730, (void*)&stub_zero},     {0x2af35d0, (void*)&stub_void},
      {0x2af3660, (void*)&stub_void},       {0x3132ba0, (void*)&s_scope_alloc},
  };
  const uint64_t native[] = {0x38a3d0,  0x394bc0,  0x429df0,  0x795640,  0xf9b220,  0x29e7250,
                             0x3108c00, 0x3109860, 0x310dc40, 0x310ea70, 0x310eab0, 0x310ec80,
                             0x310f410, 0x31151c0, 0x311dad0, 0x31272c0, 0x34d2b30, 0x34d2f80};
  uint8_t* page = (uint8_t*)mmap((void*)(g_exe.base - 0x20000), 0x2000, PROT_READ | PROT_WRITE | PROT_EXEC,
                                 MAP_PRIVATE | MAP_ANONYMOUS | MAP_FIXED_NOREPLACE, -1, 0);
  if (page != (uint8_t*)(g_exe.base - 0x20000)) {
    std::perror("trampoline mmap");
    std::abort();
  }
  size_t used = 0;
  for (const Site& s : kSites) {
    if (std::find(std::begin(native), std::end(native), s.target) != std::end(native)) continue;
    auto it = stubs.find(s.target);
    void* target = it == stubs.end() ? (void*)&s_unknown : it->second;
    uint8_t* t = page + used;
    used += 32;
    t[0] = 0x49, t[1] = 0xbb;
    std::memcpy(t + 2, &s.target, 8);
    t[10] = 0x48, t[11] = 0xb8;
    std::memcpy(t + 12, &target, 8);
    t[20] = 0xff, t[21] = 0xe0;
    uint8_t* p = (uint8_t*)RVA(s.site);
    if (s.size != 5 || (p[0] != 0xe8 && p[0] != 0xe9)) {
      std::fprintf(stderr, "site %llx: unexpected encoding\n", (unsigned long long)s.site);
      std::abort();
    }
    const int32_t rel = int32_t((uint64_t)t - (uint64_t)(p + 5));
    std::memcpy(p + 1, &rel, 4);
  }
}

// ---- port world --------------------------------------------------------------------------------------------

struct PortWorld : SnapWorld {
  const CurveXform* resolve(uint64_t h, Vec3* j) override {
    *j = {0.0f, 0.0f, 0.0f};
    return g_w.live(h) ? &g_w.paths[h - 1].obj->x : nullptr;
  }
  LedgeWalkComp* Component(uint64_t h) override { return g_w.live(h) ? &g_w.comp(h - 1) : nullptr; }
  int Candidates(const ledge::Sphere& s, const CurveXform** out, int cap) override { return g_w.query(s, out, cap); }
  uint64_t Entity(const CurveXform& x) override { return g_w.live(x.entity) ? x.entity : 0; }
};

// ---- cases -------------------------------------------------------------------------------------------------

using SnapFn = MSABI bool (*)(Entry*, float);
using MoveFn = MSABI float (*)(Entry*, const uint64_t*, float, bool, const Vec3*, float);
using AvailFn = MSABI bool (*)(Entry*, const uint64_t*, float, bool, float*, const Vec3*, float, float*, bool);
using NextFn = MSABI bool (*)(Entry*, int, const uint64_t*, Entry*, int32_t*, const Vec3*, bool, float);
using ConnFn = MSABI bool (*)(Entry*, int, const uint64_t*, Entry*, int32_t*, uint32_t*, uint32_t, bool);
using ReachFn = MSABI bool (*)(Entry*, const uint64_t*, uint64_t, float, bool, float*);
using NearFn = MSABI bool (*)(const Vec3*, float, float, float, float, const uint64_t*, bool, bool, const Mat4*, void**,
                              float*, uint8_t*, uint32_t*, uint32_t, void*);

// Walk marks and counter, saved before the original runs and restored before the port does.
struct Marks {
  std::vector<int32_t> visit;
  int32_t walk;
};
Marks save() {
  Marks m{std::vector<int32_t>(g_w.paths.size()), *g_w.walk};
  for (size_t i = 0; i < g_w.paths.size(); i++) m.visit[i] = g_w.comp(i).Visit;
  return m;
}
void restore(const Marks& m) {
  for (size_t i = 0; i < g_w.paths.size(); i++) g_w.comp(i).Visit = m.visit[i];
  *g_w.walk = m.walk;
}

struct Stats {
  uint64_t cases = 0, bad = 0, moved = 0, crossed = 0, threw = 0, doubled = 0;
};

bool same(const void* a, const void* b, size_t n) { return std::memcmp(a, b, n) == 0; }

void report(Stats& st, const char* what, uint64_t i, const char* field, const void* got, const void* want, size_t n) {
  if (same(got, want, n)) return;
  if (st.bad++ < 12) {
    std::printf("%s case %llu: %s differs:", what, (unsigned long long)i, field);
    for (size_t o = 0; o < n; o += 4) {
      uint32_t a = 0, b = 0;
      std::memcpy(&a, (const uint8_t*)got + o, std::min<size_t>(4, n - o));
      std::memcpy(&b, (const uint8_t*)want + o, std::min<size_t>(4, n - o));
      if (a != b) std::printf(" +0x%zx got %08x want %08x", o, a, b);
    }
    std::printf("\n");
  }
}

// A LedgeRef on a live path with at least two points.
Entry random_ref(Rng& r, PortWorld& pw) {
  for (;;) {
    const size_t i = r.next() % g_w.paths.size();
    const Path& p = g_w.paths[i];
    if (p.dead || p.obj->x.curve.npts < 2) continue;
    const ledge::Curve& c = p.obj->x.curve;
    const int segs = (c.flags & 1) ? c.npts : c.npts - 1;
    float t;
    switch (r.next() % 8) {
      case 0: t = 0.0f; break;
      case 1: t = 1.0f; break;
      case 2: t = float(int(r.next() % (segs + 1))) / float(segs); break;
      default: t = r.uni(0.0f, 1.0f);
    }
    const Vec3 ex = r.chance(75) ? Vec3{0, 0, 0} : Vec3{r.uni(-0.4f, 0.4f), r.uni(-0.2f, 0.2f), r.uni(-0.4f, 0.4f)};
    Entry e{};
    ledge::SetRef(e, i + 1, t, r.chance(50), &ex, pw);
    return e;
  }
}

// A handle to reach from e: its own, one found by walking up to three connected ledges with the port (a random
// path when none connects), a random path, a dead one or 0.
uint64_t random_target(Rng& r, const Entry& e, PortWorld& pw) {
  const int pick = int(r.next() % 10);
  if (pick == 0) return e.handle;
  if (pick == 1) return r.chance(50) ? 0 : r.next() % (g_w.paths.size() + 2);
  if (pick == 2) return 1 + r.next() % g_w.paths.size();
  Entry cur = e;
  int dir = int(r.next() & 1);
  const int hops = 1 + int(r.next() % 3);
  for (int k = 0; k < hops; k++) {
    Entry next[4]{};
    int32_t dirs[4];
    const int n = ConnectedLedges(cur, dir, 0, next, dirs, 4, true, pw);
    if (!n) break;
    const int i = int(r.next() % n);
    cur = next[i];
    dir = dirs[i];
  }
  return cur.handle == e.handle ? 1 + r.next() % g_w.paths.size() : cur.handle;
}

uint64_t random_q(Rng& r) {
  if (r.chance(50)) return 0;
  const LedgeWalkComp& c = g_w.comp(r.next() % g_w.paths.size());
  return r.chance(70) ? (c.Flags & 0x2f5) : (r.next() & 0x2f5);
}

Vec3 g_dirO;
const Vec3* random_dir(Rng& r) {
  if (!r.chance(30)) return nullptr;
  g_dirO = r.unit();
  return &g_dirO;
}

float random_angle(Rng& r) { return r.chance(60) ? FloatFromBits(0x40490fdb) : r.uni(0.05f, 3.0f); }

// own: walk marks the walk sets without leaving its path (the mover marks its own path, the walkers do not).
template <class Exe, class Port>
void run_case(Stats& st, const char* what, uint64_t i, size_t own, Exe&& exe, Port&& port) {
  const Marks m = save();
  exe();
  const Marks a = save();
  restore(m);
  try {
    port();
  } catch (const std::exception& ex) {
    st.threw++;
    if (st.bad++ < 12) std::printf("%s case %llu: port threw: %s\n", what, (unsigned long long)i, ex.what());
    restore(a);
    return;
  }
  const Marks b = save();
  report(st, what, i, "walk counter", &b.walk, &a.walk, 4);
  report(st, what, i, "walk marks", b.visit.data(), a.visit.data(), a.visit.size() * 4);
  size_t marked = 0;
  for (size_t k = 0; k < a.visit.size(); k++) marked += a.visit[k] != m.visit[k];
  st.crossed += marked > own;
  restore(a);
}

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  const uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 20000;
  const std::string root = argc > 2 ? argv[2] : ".";
  load_images();
  thread_setup();
  ((MSABI void (*)())RVA(0x294f60))();
  ((MSABI void (*)())RVA(0x294fa0))();
  patch_sites();
  *(uint64_t*)RVA(0xb1f8b60) = 0x2f1;
  if (*(float*)RVA(0x99c9a58) != 0.075f || *(float*)RVA(0x99c9ad8) != 0.5f) {
    std::fprintf(stderr, ".data tunables differ from the port's constants\n");
    return 1;
  }
  g_w.walk = (int32_t*)RVA(0xb215cd4);

  auto snap = (SnapFn)RVA(0x1457b40);
  auto move = (MoveFn)RVA(0xfa54e0);
  auto avail0 = (AvailFn)RVA(0xfa9000), avail1 = (AvailFn)RVA(0xfa90f0);
  auto next = (NextFn)RVA(0xfa74d0);
  auto conn = (ConnFn)RVA(0xfa5f60);
  auto reach = (ReachFn)RVA(0xfa9840);
  auto near = (NearFn)RVA(0xf9de30);

  int fails = 0;
  const struct {
    const char* name;
    std::string file;
    bool tslp;
  } sets[] = {{"msm2 tile i22", root + "/data/msm2/raw/tile_i22_ledgepaths.dat1", false},
              {"los santos", root + "/data/gta/ledgepaths/gta_ledgepaths.tslp", true}};
  for (const auto& set : sets) {
    Rng r(set.tslp ? 7 : 3);
    const std::vector<uint8_t> file = read_file(set.file);
    g_w.paths.clear();
    uint32_t dat1 = 0;
    if (set.tslp) std::memcpy(&dat1, file.data() + 112, 4);
    load_paths(file.data() + dat1, r);
    PortWorld pw;
    pw.walk = g_w.walk;
    size_t linear = 0, loops = 0;
    for (const Path& p : g_w.paths) linear += p.obj->x.curve.ctype == 2, loops += p.obj->x.curve.flags & 1;

    Stats sSnap, sMove, sAvail, sNext, sConn, sReach, sNear;
    for (uint64_t i = 0; i < N; i++) {
      {
        const Entry e0 = random_ref(r, pw);
        const float d = r.chance(70) ? 0.66f : r.uni(0.0f, 4.0f);
        Entry ea = e0, eb = e0;
        bool ra = false, rb = false;
        sSnap.cases++;
        run_case(sSnap, "0x1457b40", i, 1, [&] { ra = snap(&ea, d); }, [&] { rb = LedgeSnap(eb, d, pw); });
        report(sSnap, "0x1457b40", i, "result", &rb, &ra, 1);
        report(sSnap, "0x1457b40", i, "ref", &eb, &ea, sizeof(Entry));
        sSnap.moved += ra;
        const Path& p = g_w.paths[ea.handle - 1];
        sSnap.doubled += p.doubled && p.obj->x.curve.npts > 3;
      }
      {
        const Entry e0 = random_ref(r, pw);
        const uint64_t q = random_q(r);
        const float dist = r.chance(5) ? 0.0f : r.uni(-6.0f, 6.0f);
        const bool dyn = r.chance(85);
        const Vec3* dirO = random_dir(r);
        const float maxA = random_angle(r);
        Entry ea = e0, eb = e0;
        float ra = 0, rb = 0;
        sMove.cases++;
        run_case(sMove, "0xfa54e0", i, 1, [&] { ra = move(&ea, &q, dist, dyn, dirO, maxA); },
                 [&] { rb = MoveRef(eb, q, dist, dyn, dirO, maxA, pw); });
        report(sMove, "0xfa54e0", i, "result", &rb, &ra, 4);
        report(sMove, "0xfa54e0", i, "ref", &eb, &ea, sizeof(Entry));
        sMove.moved += ea.handle != e0.handle;
      }
      {
        const Entry e0 = random_ref(r, pw);
        const uint64_t q = random_q(r);
        const int dir = int(r.next() & 1);
        const float d = r.uni(0.0f, 12.0f);
        const bool dyn = r.chance(85), anyLoop = r.chance(30), wantFirst = r.chance(50);
        const Vec3* dirO = random_dir(r);
        const float maxA = random_angle(r);
        Entry ea = e0;
        float availA = -7.0f, availB = -7.0f, firstA = -7.0f, firstB = -7.0f;
        bool ra = false, rb = false;
        sAvail.cases++;
        run_case(sAvail, "0xfa9000/0xfa90f0", i, 0,
                 [&] {
                   ra = (dir ? avail1 : avail0)(&ea, &q, d, dyn, &availA, dirO, maxA, wantFirst ? &firstA : nullptr,
                                                anyLoop);
                 },
                 [&] {
                   rb = AvailableLength(e0, dir, q, d, dyn, &availB, dirO, maxA, wantFirst ? &firstB : nullptr,
                                        anyLoop, pw);
                 });
        report(sAvail, "0xfa9000/0xfa90f0", i, "result", &rb, &ra, 1);
        report(sAvail, "0xfa9000/0xfa90f0", i, "avail", &availB, &availA, 4);
        report(sAvail, "0xfa9000/0xfa90f0", i, "first", &firstB, &firstA, 4);
        report(sAvail, "0xfa9000/0xfa90f0", i, "ref", &ea, &e0, sizeof(Entry));
        sAvail.moved += !ra;
      }
      {
        const Entry e0 = random_ref(r, pw);
        const uint64_t q = random_q(r);
        const int dir = int(r.next() & 1);
        const bool dyn = r.chance(85);
        const Vec3* dirO = random_dir(r);
        const float maxA = random_angle(r);
        Entry ia = e0, oa{}, ob{};
        int32_t da = -5, db = -5;
        bool ra = false, rb = false;
        sNext.cases++;
        run_case(sNext, "0xfa74d0", i, 0, [&] { ra = next(&ia, dir, &q, &oa, &da, dirO, dyn, maxA); },
                 [&] { rb = NextLedge(e0, dir, q, &ob, &db, dirO, dyn, maxA, pw); });
        report(sNext, "0xfa74d0", i, "result", &rb, &ra, 1);
        report(sNext, "0xfa74d0", i, "out", &ob, &oa, sizeof(Entry));
        report(sNext, "0xfa74d0", i, "outDir", &db, &da, 4);
        sNext.moved += ra;
      }
      {
        const Entry e0 = random_ref(r, pw);
        const uint64_t q = random_q(r);
        const int dir = int(r.next() & 1);
        const bool dyn = r.chance(85);
        const uint32_t cap = r.chance(80) ? 4 : 1 + uint32_t(r.next() % 4);
        Entry ia = e0, oa[4]{}, ob[4]{};
        int32_t da[4] = {-5, -5, -5, -5}, db[4] = {-5, -5, -5, -5};
        uint32_t na = 99;
        int nb = 0;
        bool ra = false;
        sConn.cases++;
        run_case(sConn, "0xfa5f60", i, 0, [&] { ra = conn(&ia, dir, &q, oa, da, &na, cap, dyn); },
                 [&] { nb = ConnectedLedges(e0, dir, q, ob, db, int(cap), dyn, pw); });
        const bool rb = nb > 0;
        const uint32_t nbu = uint32_t(nb);
        report(sConn, "0xfa5f60", i, "result", &rb, &ra, 1);
        report(sConn, "0xfa5f60", i, "count", &nbu, &na, 4);
        report(sConn, "0xfa5f60", i, "out", ob, oa, sizeof oa);
        report(sConn, "0xfa5f60", i, "dirs", db, da, sizeof da);
        report(sConn, "0xfa5f60", i, "ref", &ia, &e0, sizeof(Entry));
        sConn.moved += ra;
        sConn.crossed += na > 1;
      }
      {
        const Entry e0 = random_ref(r, pw);
        const uint64_t q = random_q(r);
        const uint64_t h = random_target(r, e0, pw);
        const float radius = r.chance(50) ? 8.0f : r.chance(80) ? r.uni(0.0f, 30.0f) : r.uni(-1.0f, 1.0f);
        const bool dyn = r.chance(85), wantDist = r.chance(70);
        Entry ia = e0;
        float distA = -7.0f, distB = -7.0f;
        bool ra = false, rb = false;
        sReach.cases++;
        run_case(sReach, "0xfa9840", i, 0, [&] { ra = reach(&ia, &q, h, radius, dyn, wantDist ? &distA : nullptr); },
                 [&] { rb = ReachesWalking(e0, q, h, radius, dyn, wantDist ? &distB : nullptr, pw); });
        report(sReach, "0xfa9840", i, "result", &rb, &ra, 1);
        report(sReach, "0xfa9840", i, "dist", &distB, &distA, 4);
        report(sReach, "0xfa9840", i, "ref", &ia, &e0, sizeof(Entry));
        sReach.moved += ra;
        sReach.crossed += ra && h != e0.handle;
      }
      {
        const Entry e0 = random_ref(r, pw);
        const Vec3 P = e0.point + Vec3{r.uni(-1.5f, 1.5f), r.uni(-1.5f, 1.5f), r.uni(-1.5f, 1.5f)};
        const float along = r.uni(0.1f, 3.0f), perp = r.uni(0.1f, 3.0f);
        const float dyMin = r.uni(-2.0f, 0.2f), dyMax = r.uni(-0.2f, 2.0f);
        const uint64_t q = random_q(r);
        const bool anyFacing = r.chance(30), byT = r.chance(50);
        const Vec3 fwd = r.unit();
        const Mat4 basis = BasisFromDirPos(P, {fwd.x, 0.0f, fwd.z}, {0.0f, 1.0f, 0.0f});
        const uint32_t cap = 1 + uint32_t(r.next() % 4);
        const uint64_t own = r.chance(30) ? e0.handle : 0;
        void* ea[4] = {};
        float ta[4] = {-7, -7, -7, -7}, tb[4] = {-7, -7, -7, -7};
        uint8_t fa[4] = {7, 7, 7, 7}, fb[4] = {7, 7, 7, 7};
        uint64_t hb[4] = {}, ha[4] = {};
        uint32_t na = 99;
        int nb = 0;
        bool ra = false;
        sNear.cases++;
        run_case(sNear, "0xf9de30", i, 0,
                 [&] {
                   ra = near(&P, along, perp, dyMin, dyMax, &q, anyFacing, byT, &basis, ea, ta, fa, &na, cap,
                             own ? g_w.paths[own - 1].entity : nullptr);
                 },
                 [&] { nb = LedgePathsNear(P, along, perp, dyMin, dyMax, q, anyFacing, byT, basis, hb, tb, fb, int(cap),
                                           own, pw); });
        for (uint32_t k = 0; k < 4; k++) ha[k] = ea[k] ? entity_index((const uint8_t*)ea[k]) + 1 : 0;
        const bool rb = nb > 0;
        const uint32_t nbu = uint32_t(nb);
        report(sNear, "0xf9de30", i, "result", &rb, &ra, 1);
        report(sNear, "0xf9de30", i, "count", &nbu, &na, 4);
        report(sNear, "0xf9de30", i, "handles", hb, ha, sizeof ha);
        report(sNear, "0xf9de30", i, "ts", tb, ta, sizeof ta);
        report(sNear, "0xf9de30", i, "flags", fb, fa, sizeof fa);
        sNear.moved += ra;
        sNear.crossed += na == cap;
      }
    }
    std::printf("snap_oracle %s: %zu paths (%zu linear, %zu looping); %llu snaps on paths of 4+ points with doubled "
                "points\n",
                set.name, g_w.paths.size(), linear, loops, (unsigned long long)sSnap.doubled);
    const struct {
      const char* name;
      const char* moved;
      const Stats& s;
    } rows[] = {{"ledge snap 0x1457b40", "moved", sSnap},
                {"mover 0xfa54e0", "changed path", sMove},
                {"available length 0xfa9000/0xfa90f0", "short", sAvail},
                {"next ledge 0xfa74d0", "found", sNext},
                {"connected ledges 0xfa5f60 (crossed: 2+ found)", "found", sConn},
                {"walking reach 0xfa9840 (crossed: another path)", "reached", sReach},
                {"path search 0xf9de30 (crossed: cap reached)", "found", sNear}};
    for (const auto& row : rows) {
      std::printf("  %s: %llu cases, %llu %s, %llu crossed paths, %llu threw, %llu mismatches -> %s\n", row.name,
                  (unsigned long long)row.s.cases, (unsigned long long)row.s.moved, row.moved,
                  (unsigned long long)row.s.crossed, (unsigned long long)row.s.threw,
                  (unsigned long long)row.s.bad, row.s.bad ? "FAIL" : "PASS");
      fails += row.s.bad != 0;
    }
  }
  return fails ? 1 : 0;
}
