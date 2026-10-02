// Oracle test of MovingSurfaceRider and MovingSurface (port/moving_surface): runs the original surface transforms
// vf10 / vf11 / vf12 / vf14 and 0x352f2c0 / 0x352f3e0 / 0x352f560 / 0x352f5b0, and the rider's Update 0x3534930,
// Attach 0x3534390, Release 0x3533ce0, drop 0x3533c80 + 0x3533cd0, reset vf0 0x35339c0, point 0x3533c10, dir 0x3533ae0, yaw 0x3534300,
// displacement 0x3534250 and velocity 0x3534280 from Spider-Man2.exe (CRT imports bound to Wine's ucrtbase.dll)
// against the port on the same random states. Patched: entity, surface, component, active, dt and link lookups,
// served to both sides by one fake world. Compared: the rider bytes, the surfaces (rider lists), the link and
// unlink calls, and every output. Needs the game files.
#include <asm/prctl.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <unistd.h>

#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "../math/pe.h"
#include "msm2/moving_surface.h"
#include "recording.h"

using namespace msm2;
using namespace msm2::surface;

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
}

alignas(16) uint8_t g_teb[0x2000];
void thread_setup() {
  ts::set_game_mxcsr();
  uint64_t self = (uint64_t)g_teb;
  std::memcpy(g_teb + 0x30, &self, 8);
  if (syscall(SYS_arch_prctl, ARCH_SET_GS, self) != 0) {
    std::perror("arch_prctl");
    std::abort();
  }
}

uint32_t bits(float f) { return __builtin_bit_cast(uint32_t, f); }

struct Rng {
  std::mt19937_64 r{1};
  uint32_t n(uint32_t k) { return uint32_t(r() % k); }
  float u(float a, float b) { return a + (b - a) * float(r() >> 40) / float(1 << 24); }
  // Mostly ordinary values, sometimes the edges the branches test.
  float f(float s) {
    switch (n(16)) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return 1e-5f;
      default: return u(-s, s);
    }
  }
  Vec3 v(float s) { return {f(s), f(s), f(s)}; }
  Quat q() {
    if (n(8) == 0) return {f(1.5f), f(1.5f), f(1.5f), f(1.5f)};
    if (n(8) == 0) return {0.0f, 0.0f, 0.0f, 1.0f};
    const float x = u(-1, 1), y = u(-1, 1), z = u(-1, 1), w = u(-1, 1);
    const float l = __builtin_sqrtf(x * x + y * y + z * z + w * w);
    return {x / l, y / l, z / l, w / l};
  }
  void fill(void* p, size_t k) {
    for (size_t i = 0; i < k; ++i) ((uint8_t*)p)[i] = uint8_t(r());
  }
};

// ---- the fake world -------------------------------------------------------------------------------------------

constexpr int kEnts = 8, kSurfs = 4;
constexpr uint64_t kMoverStandard = 0xc22b320;

struct Ent {
  alignas(16) uint8_t raw[0x100];  // +0 transform, +8 index word, +0xc serial, +0x88 component list selector
  alignas(16) float xform[0x20];   // +0x10 row 1, +0x74 scale
  alignas(16) uint8_t mover[0x310];  // MoverStandard: +0x2f8 up
  bool exists, hasMover;
  int surf;
};

uint32_t RawId(const uint8_t* e) {
  uint16_t i;
  uint32_t s;
  std::memcpy(&i, e + 8, 2);
  std::memcpy(&s, e + 0xc, 4);
  return uint32_t(i & 0x7ff) << 20 | (s & 0xfffff);
}

struct Op {
  char kind;
  const void* owner;
  uint32_t link;
  bool operator==(const Op&) const = default;
};

struct World final : RiderWorld {
  Ent ents[kEnts];
  MovingSurface surfs[2][kSurfs];  // [0] the exe's, [1] the port's
  bool active[kSurfs];
  uint32_t links[kSurfs];
  int side = 0;
  float dt;
  std::vector<Op> log;
  uint64_t moverLookups[2] = {};

  Ent* byRaw(const void* p) {
    for (auto& e : ents)
      if (e.raw == p) return &e;
    std::abort();
  }
  Ent* byId(uint32_t h) {
    for (auto& e : ents)
      if (e.exists && RawId(e.raw) == h) return &e;
    return nullptr;
  }
  int index(const MovingSurface& s) {
    const long k = &s - surfs[side];
    if (k < 0 || k >= kSurfs) std::abort();
    return int(k);
  }
  const uint8_t* mover(const uint8_t* raw) {
    const Ent* e = byRaw(raw);
    return e->hasMover ? e->mover : nullptr;
  }

  const void* Entity(uint32_t h) override {
    Ent* e = byId(h);
    return e ? e->raw : nullptr;
  }
  MovingSurface* Surface(const void* entity) override {
    const Ent* e = byRaw(entity);
    return e->surf < 0 ? nullptr : &surfs[side][e->surf];
  }
  bool Active(const MovingSurface& s) override { return active[index(s)]; }
  uint32_t Id(const void* entity) override { return RawId((const uint8_t*)entity); }
  Vec3 Up(const void* entity) override {
    const uint8_t* raw = (const uint8_t*)entity;
    const float* t;
    std::memcpy(&t, raw, 8);
    Vec3 up{0.0f, 1.0f, 0.0f};
    if (t) {
      const sf k = t[0x74 / 4] > 0.0f ? sf(1.0f) / t[0x74 / 4] : sf(0.0f);
      up = {float(k * t[4]), float(k * t[5]), float(k * t[6])};
    }
    if (const uint8_t* m = mover(raw)) std::memcpy(&up, m + 0x2f8, 12);
    return up;
  }
  float Dt(const Rider&) override { return dt; }
  uint32_t LinkHandle(const MovingSurface& s) override { return links[index(s)]; }
  void Link(const void* owner, uint32_t link) override { log.push_back({'L', owner, link}); }
  void Unlink(const void* owner) override { log.push_back({'U', owner, 0}); }
  const MovingSurface* Resolve(uint32_t h) override {
    for (auto& s : surfs[side])
      if (s.handle == h) return &s;
    return nullptr;
  }
};
World g_w;

MSABI const void* o_entity(const uint32_t* h) { return g_w.Entity(*h); }
MSABI MovingSurface* o_surface(const void* e) { return g_w.Surface(e); }
MSABI bool o_active(const MovingSurface* s, int mask) {
  if (mask != 0x3f) std::abort();
  return g_w.Active(*s);
}
MSABI float o_dt(const Rider* r) { return g_w.Dt(*r); }
const uint8_t* o_mover(const uint8_t* list, uint64_t cls, long off, int sel) {
  if (cls != RVA(kMoverStandard)) std::abort();
  const uint8_t* raw = list - off;
  uint16_t w;
  std::memcpy(&w, raw + 0x88, 2);
  if ((w > 0) != sel) std::abort();
  g_w.moverLookups[sel] += 1;
  return g_w.mover(raw);
}
MSABI const uint8_t* o_comp80(const uint8_t* l, uint64_t cls) { return o_mover(l, cls, 0x80, 1); }
MSABI const uint8_t* o_comp58(const uint8_t* l, uint64_t cls) { return o_mover(l, cls, 0x58, 0); }
MSABI void o_unlink(const void* owner) { g_w.Unlink(owner); }
MSABI uint32_t* o_linkhandle(const MovingSurface* s, uint32_t* out) {
  *out = g_w.LinkHandle(*s);
  return out;
}
MSABI void o_link(const void* owner, const uint32_t* link) { g_w.Link(owner, *link); }
MSABI const MovingSurface* o_resolve(const uint32_t* h) { return g_w.Resolve(*h); }

// vf0's engine calls: the entity matrix 0x352f1a0, the rate 0x2c82a80, the registration 0x2ce3f90.
alignas(16) float g_mat[16];
float g_rate;
uint64_t g_ownerCalls;
MSABI float* o_matrix(const MovingSurface*, float* out) {
  std::memcpy(out, g_mat, sizeof g_mat);
  return out;
}
MSABI float o_rate(const void*) { return g_rate; }
MSABI void o_owner(const void*) { g_ownerCalls += 1; }

int report(const char* name, uint64_t n, uint64_t bad) {
  std::printf("%s: %llu cases, %llu mismatches -> %s\n", name, (unsigned long long)n, (unsigned long long)bad,
              bad ? "FAIL" : "PASS");
  return bad ? 1 : 0;
}

bool same(const void* a, const void* b, size_t n) { return std::memcmp(a, b, n) == 0; }

void random_surface(Rng& g, MovingSurface& s, uint32_t handle) {
  g.fill(&s, sizeof s);
  s.vtable = (const void*)RVA(0x83cc780);
  s.handle = handle;
  s.prevOrient = g.q();
  s.prevCentre = g.v(50.0f);
  s.centre = g.n(4) == 0 ? s.prevCentre : s.prevCentre + g.v(2.0f);
  s.lastLocalTurn = g.q();
  const Quat& l = s.lastLocalTurn;
  s.turn = g.n(4) == 0 ? Quat{-l.x, -l.y, -l.z, l.w} : g.q();
  s.move = g.v(3.0f);
  s.orient = g.q();
  s.orientInv = g.q();
  s.localTurn = g.n(2) ? Quat{0.0f, 0.0f, 0.0f, 1.0f} : g.q();
  s.localMove = g.n(2) ? Vec3{0.0f, 0.0f, 0.0f} : g.v(1.0f);
  s.dt = g.f(0.05f);
  s.nRiders = g.n(10);
  s.flags = uint8_t(g.r());
}

// A rider handle: one of the entities' ids (existing or not), 0, or noise.
uint32_t random_handle(Rng& g) {
  const uint32_t k = g.n(12);
  if (k < kEnts) return RawId(g_w.ents[k].raw);
  return k == kEnts ? 0 : uint32_t(g.r());
}

alignas(16) uint8_t g_owner[0x40];

void random_world(Rng& g) {
  for (int k = 0; k < kSurfs; ++k) {
    random_surface(g, g_w.surfs[0][k], 0x5000 + k);
    g_w.active[k] = g.n(6) != 0;
    g_w.links[k] = uint32_t(g.r());
  }
  std::memcpy(g_w.surfs[1], g_w.surfs[0], sizeof g_w.surfs[0]);
  for (int k = 0; k < kEnts; ++k) {
    Ent& e = g_w.ents[k];
    g.fill(e.raw, sizeof e.raw);
    g.fill(e.xform, sizeof e.xform);
    g.fill(e.mover, sizeof e.mover);
    const float* t = g.n(4) == 0 ? nullptr : e.xform;
    std::memcpy(e.raw, &t, 8);
    const Vec3 row = g.v(2.0f);
    std::memcpy(&e.xform[4], &row, 12);
    e.xform[0x74 / 4] = g.n(5) == 0 ? -g.u(0, 2) : g.n(5) == 0 ? 0.0f : g.u(0.1f, 3.0f);
    const Vec3 up = g.v(1.0f);
    std::memcpy(e.mover + 0x2f8, &up, 12);
    const uint16_t index = uint16_t((g.r() & ~0x7ffull) | uint64_t(k + 1));
    std::memcpy(e.raw + 8, &index, 2);
    const uint16_t sel = uint16_t(g.n(2));
    std::memcpy(e.raw + 0x88, &sel, 2);
    e.exists = g.n(6) != 0;
    e.hasMover = g.n(3) == 0;
    e.surf = g.n(5) == 0 ? -1 : int(g.n(kSurfs));
  }
  g.fill(g_owner, sizeof g_owner);
}

void random_rider(Rng& g, Rider& r) {
  g.fill(&r, sizeof r);
  r.owner = g_owner;
  r.disp = g.v(5.0f);
  r.rotDelta = g.q();
  r.rest = g.v(5.0f);
  r.orient = g.q();
  r.dt = g.f(0.05f);
  r.attach = random_handle(g);
  r.surfaceId = random_handle(g);
  r.surface = g.n(3) == 0 ? uint32_t(g.r()) : 0x5000 + g.n(kSurfs);
  r.flags = uint8_t(g.r());
  if (g.n(2)) r.flags &= ~1;
}

}  // namespace

int main(int argc, char** argv) {
  setvbuf(stdout, nullptr, _IONBF, 0);
  const uint64_t N = argc > 1 ? strtoull(argv[1], nullptr, 0) : 200000;
  load_images();
  thread_setup();
  int fails = 0;

  // ---- MovingSurface transforms ----
  {
    using VecFn = MSABI Vec3* (*)(const MovingSurface*, Vec3*, const Vec3*, int);
    using DirFn = MSABI Vec3* (*)(const MovingSurface*, Vec3*, const Vec3*, const Vec3*, int);
    using QuatFn = MSABI Quat* (*)(const MovingSurface*, Quat*, const Vec3*, int);
    const VecFn vf10 = (VecFn)RVA(0x352e790), vf12 = (VecFn)RVA(0x352e610), follow = (VecFn)RVA(0x352f2c0),
                rest = (VecFn)RVA(0x352f3e0);
    const DirFn vf11 = (DirFn)RVA(0x352e7f0);
    const QuatFn vf14 = (QuatFn)RVA(0x352e760), followRot = (QuatFn)RVA(0x352f560), orient = (QuatFn)RVA(0x352f5b0);
    Rng g;
    uint64_t bad = 0, nFollow = 0;
    alignas(16) MovingSurface s;
    for (uint64_t i = 0; i < N; ++i) {
      random_surface(g, s, 0);
      const Vec3 p = s.prevCentre + g.v(10.0f), d = g.v(1.0f);
      const int part = int(g.r());
      Vec3 e[5];
      Quat q[3];
      vf10(&s, &e[0], &p, part);
      vf11(&s, &e[1], &p, &d, part);
      vf12(&s, &e[2], &p, part);
      follow(&s, &e[3], &p, part);
      rest(&s, &e[4], &p, part);
      vf14(&s, &q[0], &p, part);
      followRot(&s, &q[1], &p, part);
      orient(&s, &q[2], &p, part);
      const Vec3 o[5] = {CarryPoint(s, p), CarryDir(s, d), Displacement(s, p), FollowDisplacement(s, p),
                         RestDisplacement(s, p)};
      const Quat oq[3] = {RotationDelta(s), FollowRotation(s), Orientation(s)};
      nFollow += (s.flags & 0x20) != 0;
      for (int k = 0; k < 5; ++k)
        if (!same(&e[k], &o[k], 12) && bad++ < 10)
          std::printf("surface case %llu: vector %d (%08x %08x %08x) want (%08x %08x %08x)\n",
                      (unsigned long long)i, k, bits(o[k].x), bits(o[k].y), bits(o[k].z), bits(e[k].x), bits(e[k].y),
                      bits(e[k].z));
      for (int k = 0; k < 3; ++k)
        if (!same(&q[k], &oq[k], 16) && bad++ < 10)
          std::printf("surface case %llu: quat %d differs\n", (unsigned long long)i, k);
    }
    std::printf("(%llu follow mode)\n", (unsigned long long)nFollow);
    fails += report("surface_oracle_transforms", N, bad);
  }

  // ---- rider Update 0x3534930 ----
  {
    for (uint64_t s : {0x3534954, 0x3534f81}) patch_call(s, (void*)&o_unlink);
    for (uint64_t s : {0x35349ba, 0x3534e1a, 0x3534e2f}) patch_call(s, (void*)&o_entity);
    for (uint64_t s : {0x35349df, 0x35349ef, 0x3534aa8, 0x3534e43}) patch_call(s, (void*)&o_surface);
    for (uint64_t s : {0x3534ac1, 0x3534e5c}) patch_call(s, (void*)&o_active);
    for (uint64_t s : {0x3534a2d, 0x3534a5a}) patch_call(s, (void*)&o_dt);
    patch_call(0x3534bb4, (void*)&o_comp80);
    patch_call(0x3534bbf, (void*)&o_comp58);
    for (uint64_t s : {0x3534c86, 0x3534cd8, 0x3534dc7, 0x3534e81, 0x3534f3d}) patch_call(s, (void*)&o_linkhandle);
    for (uint64_t s : {0x3534dd2, 0x3534f48}) patch_call(s, (void*)&o_link);
    using UpdateFn = MSABI bool (*)(Rider*, const Contact*);
    const UpdateFn update = (UpdateFn)RVA(0x3534930);
    Rng g;
    g.r.seed(2);
    uint64_t bad = 0, held = 0, links = 0, unlinks = 0, registered = 0;
    alignas(16) Rider re, rp;
    alignas(16) Contact c;
    for (uint64_t i = 0; i < N; ++i) {
      random_world(g);
      random_rider(g, re);
      rp = re;
      g.fill(&c, sizeof c);
      c.point = g.v(50.0f);
      const uint32_t ce = g.n(kEnts + 3);
      c.entity = ce < kEnts ? g_w.ents[ce].raw : nullptr;
      if (c.entity && g.n(3) == 0) re.surfaceId = RawId(g_w.ents[ce].raw);
      rp = re;
      c.grounded = g.n(4) == 0;
      c.near = g.n(4) == 0;
      g_w.dt = g.f(0.05f);
      uint32_t before = 0;
      for (auto& s : g_w.surfs[0]) before += s.nRiders;

      g_w.side = 0, g_w.log.clear();
      const bool we = update(&re, &c);
      const std::vector<Op> want = std::move(g_w.log);
      g_w.side = 1, g_w.log.clear();
      const bool wp = Update(rp, c, g_w);
      const bool ok = we == wp && same(&re, &rp, sizeof re) && g_w.log == want &&
                      same(g_w.surfs[0], g_w.surfs[1], sizeof g_w.surfs[0]);
      if (!ok && bad++ < 10) {
        long d = -1;
        for (size_t o = 0; d < 0 && o < sizeof re; ++o)
          if (((uint8_t*)&re)[o] != ((uint8_t*)&rp)[o]) d = long(o);
        std::printf("Update case %llu: returned %d (want %d), rider +0x%lx, %zu calls (want %zu), surfaces %s\n",
                    (unsigned long long)i, wp, we, d, g_w.log.size(), want.size(),
                    same(g_w.surfs[0], g_w.surfs[1], sizeof g_w.surfs[0]) ? "same" : "differ");
      }
      held += we;
      for (auto& op : want) links += op.kind == 'L', unlinks += op.kind == 'U';
      for (auto& s : g_w.surfs[0]) registered += s.nRiders;
      registered -= before;
    }
    std::printf("(%llu held, %llu links, %llu unlinks, %llu registered, %llu / %llu mover lookups)\n",
                (unsigned long long)held, (unsigned long long)links, (unsigned long long)unlinks,
                (unsigned long long)registered, (unsigned long long)g_w.moverLookups[0],
                (unsigned long long)g_w.moverLookups[1]);
    fails += report("surface_oracle_update", N, bad);
  }

  // ---- Attach, Release, reset, point, dir, yaw, displacement, velocity ----
  {
    patch_call(0x3533cfb, (void*)&o_entity);
    patch_call(0x35339d6, (void*)&o_unlink);
    patch_call(0x3533c96, (void*)&o_unlink);
    patch_call(0x3533c37, (void*)&o_resolve);
    patch_call(0x3533b0f, (void*)&o_resolve);
    using AttachFn = MSABI void (*)(Rider*, uint32_t, bool, bool);
    using ReleaseFn = MSABI void (*)(Rider*, bool);
    using ResetFn = MSABI void (*)(Rider*);
    using PointFn = MSABI Vec3* (*)(const Rider*, Vec3*, const Vec3*);
    using DirFn = MSABI Vec3* (*)(const Rider*, Vec3*, const Vec3*, const Vec3*);
    using YawFn = MSABI Quat* (*)(const Rider*, Quat*);
    using OutFn = MSABI Vec3* (*)(const Rider*, Vec3*);
    const AttachFn attach = (AttachFn)RVA(0x3534390);
    const ReleaseFn release = (ReleaseFn)RVA(0x3533ce0);
    const ResetFn reset = (ResetFn)RVA(0x35339c0);
    const ResetFn unlink = (ResetFn)RVA(0x3533c80), clear_id = (ResetFn)RVA(0x3533cd0);
    const PointFn point = (PointFn)RVA(0x3533c10);
    const DirFn dir = (DirFn)RVA(0x3533ae0);
    const YawFn yaw = (YawFn)RVA(0x3534300);
    const OutFn disp = (OutFn)RVA(0x3534250), vel = (OutFn)RVA(0x3534280);
    Rng g;
    g.r.seed(3);
    uint64_t bad[9] = {};
    alignas(16) Rider re, rp;
    for (uint64_t i = 0; i < N; ++i) {
      random_world(g);
      g_w.side = 0;
      random_rider(g, re);

      const uint32_t h = random_handle(g);
      const bool a = g.n(2), b = g.n(2);
      rp = re;
      attach(&re, h, a, b);
      Attach(rp, h, a, b);
      bad[0] += !same(&re, &rp, sizeof re);

      const bool keep = g.n(2);
      random_rider(g, re);
      rp = re;
      release(&re, keep);
      Release(rp, keep, g_w);
      bad[1] += !same(&re, &rp, sizeof re);

      random_rider(g, re);
      rp = re;
      g_w.log.clear();
      reset(&re);
      const std::vector<Op> want = std::move(g_w.log);
      g_w.log.clear();
      Reset(rp, g_w);
      bad[2] += !same(&re, &rp, sizeof re) || g_w.log != want;

      random_rider(g, re);
      const Vec3 p = g.v(50.0f), d = g.v(1.0f);
      Vec3 e, o;
      point(&re, &e, &p);
      o = RiderPoint(re, p, g_w);
      bad[3] += !same(&e, &o, 12);
      dir(&re, &e, &p, &d);
      o = RiderDir(re, d, g_w);
      bad[4] += !same(&e, &o, 12);
      Quat qe;
      yaw(&re, &qe);
      const Quat qp = RiderYaw(re);
      bad[5] += !same(&qe, &qp, 16);
      disp(&re, &e);
      o = RiderDisplacement(re);
      bad[6] += !same(&e, &o, 12);
      vel(&re, &e);
      o = RiderVelocity(re);
      bad[7] += !same(&e, &o, 12);

      random_rider(g, re);
      rp = re;
      g_w.log.clear();
      unlink(&re);
      clear_id(&re);
      const std::vector<Op> dropped = std::move(g_w.log);
      g_w.log.clear();
      Drop(rp, g_w);
      bad[8] += !same(&re, &rp, sizeof re) || g_w.log != dropped;
    }
    const char* names[9] = {"attach", "release", "reset", "point", "dir", "yaw", "displacement", "velocity", "drop"};
    for (int k = 0; k < 9; ++k) fails += report((std::string("surface_oracle_") + names[k]).c_str(), N, bad[k]);
  }

  // ---- Place (vf0 0x352df80), Move 0x352f7a0, Velocity 0x352f6f0, CentreDisplacement 0x352f760 ----
  {
    patch_call(0x352dfb0, (void*)&o_matrix);
    patch_call(0x352e160, (void*)&o_rate);
    patch_call(0x352e243, (void*)&stub_void);
    patch_call(0x352fbed, (void*)&o_owner);
    // vf0 reads [[[.data 0x9fdd560] + 0x28] + 0x108] for the registration.
    alignas(16) static uint8_t reg[2][0x200] = {};
    const uint8_t* r1 = reg[1];
    std::memcpy(reg[0] + 0x28, &r1, 8);
    const uint8_t* r0 = reg[0];
    std::memcpy((void*)RVA(0x9fdd560), &r0, 8);
    uint32_t* const frame = (uint32_t*)RVA(0xc10e6f4);
    using InitFn = MSABI void (*)(MovingSurface*, const uint8_t*);
    using MoveFn = MSABI void (*)(MovingSurface*, const Vec3*, const Quat*, bool);
    using VelFn = MSABI Vec3* (*)(const MovingSurface*, Vec3*);
    const InitFn init = (InitFn)RVA(0x352df80);
    const MoveFn move = (MoveFn)RVA(0x352f7a0);
    const VelFn vel = (VelFn)RVA(0x352f6f0);
    const VelFn disp = (VelFn)RVA(0x352f760);
    constexpr size_t kPlaced = offsetof(MovingSurface, riders) - offsetof(MovingSurface, prevOrient);
    Rng g;
    g.r.seed(4);
    uint64_t bad[4] = {}, flagged = 0, noTurn = 0;
    alignas(16) MovingSurface se, sp;
    alignas(16) uint8_t owner[0x100], cfg[0x60];
    for (uint64_t i = 0; i < N; ++i) {
      random_surface(g, se, 0);
      g.fill(owner, sizeof owner);
      const uint8_t* o = owner;
      std::memcpy((uint8_t*)&se + 0x10, &o, 8);
      g.fill(cfg, sizeof cfg);
      std::memset(cfg + 0x50, 0, 4);
      for (float& m : g_mat) m = g.f(1.5f);
      const Vec3 at = g.v(50.0f);
      std::memcpy(&g_mat[12], &at, 12);
      g_rate = g.n(8) == 0 ? 0.0f : g.u(20.0f, 120.0f);
      sp = se;
      init(&se, cfg);
      Place(sp, at, se.prevOrient, float(sf(1.0f) / g_rate));
      bad[0] += !same(&se.prevOrient, &sp.prevOrient, kPlaced) || se.time != sp.time;

      random_surface(g, se, 0);
      std::memcpy((uint8_t*)&se + 0x10, &o, 8);
      const int32_t body = int32_t(g.n(64));
      std::memcpy((uint8_t*)&se + 0x1ec, &body, 4);
      const Vec3 pos = g.n(8) == 0 ? se.centre : se.centre + g.v(2.0f);
      const uint32_t k = g.n(8);
      const Quat rot = k == 0 ? QuatMul(se.localTurn, se.orient) : k == 1 ? Quat{0.0f, 0.0f, 0.0f, 0.0f} : g.q();
      noTurn += k == 0;
      *frame = uint32_t(g.r());
      const bool flag = g.n(2);
      sp = se;
      const uint64_t calls = g_ownerCalls;
      move(&se, &pos, &rot, flag);
      flagged += flag;
      Move(sp, pos, rot, *frame);
      bad[1] += !same(&se, &sp, sizeof se) || g_ownerCalls - calls != uint64_t(flag);

      random_surface(g, se, 0);
      Vec3 e;
      vel(&se, &e);
      const Vec3 v = Velocity(se);
      bad[2] += !same(&e, &v, 12);
      disp(&se, &e);
      const Vec3 d = CentreDisplacement(se);
      bad[3] += !same(&e, &d, 12);
    }
    std::printf("(%llu with the owner call, %llu without a turn)\n", (unsigned long long)flagged,
                (unsigned long long)noTurn);
    const char* names[4] = {"place", "move", "velocity_surface", "centre_displacement"};
    for (int k = 0; k < 4; ++k) fails += report((std::string("surface_oracle_") + names[k]).c_str(), N, bad[k]);
  }
  return fails;
}
