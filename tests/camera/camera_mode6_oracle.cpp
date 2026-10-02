// Oracle test of the camera modes 6 / 7 module's queries 0xf71740 (port/camera/mode6.cpp Mode6_Queries). The exe
// runs on a FollowController buffer whose actor slot, components (HeroTraversalTracker, BeamMoveLocal, BeamBase,
// BeamIdle, BeamEnter, the ledge entity's BendableLine), handle resolve, IsA and camera matrix are stubs answering
// a random case; afterwards the module's +0x68 / +0x74 / +0x8c directions, +0x28 matrix and +0xe8 flag must equal
// the port's Mode6Game. Needs the game files.
//
//   camera_mode6_oracle [cases]
#include <immintrin.h>

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include "msm2/camera.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::camera;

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
  Vec3 dir() {
    for (;;) {
      Vec3 v{uni(-1, 1), uni(-1, 1), uni(-1, 1)};
      const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
      if (l > 0.1f && l <= 1.0f) return {v.x / l, v.y / l, v.z / l};
    }
  }
  Vec3 vec(int nanPct) {
    Vec3 v = chance(10) ? Vec3{uni(-1, 1), 0.0f, uni(-1, 1)} : dir();
    if (chance(nanPct)) (&v.x)[next() % 3] = NAN;
    return v;
  }
};

constexpr uint64_t kHandle = 0x1234567800abcdefull;

alignas(16) FollowController g_ctrl;
alignas(16) uint8_t g_slot[0x90], g_entity[0x90], g_tracker[0x100], g_bml[0x2b0], g_base[0x1b0], g_idle[0x1b0],
    g_enter[0x10], g_line[0x150], g_camObj[0x10], g_baseClass[0x10];
alignas(16) Mat4 g_actorMat, g_camMat;
void* g_camVt[0x20];
void* g_baseVt[0x10];
const void *g_clsTracker, *g_clsBml, *g_clsBase, *g_clsIdle, *g_clsEnter, *g_clsLine;

struct Case {
  bool actorMat, tracker, resolves, line, bml, base, baseIdle, idle, enter;
} g_a;

void put(uint8_t* at, const void* p) { std::memcpy(at, &p, 8); }

MSABI const void* s_slot(const uint32_t* h) {
  if (h != reinterpret_cast<const uint32_t*>(reinterpret_cast<uint8_t*>(&g_ctrl) + 0x4c0 + 0xc)) std::abort();
  return g_slot;
}
const void* comp(const uint8_t* owner, const void* cls) {
  if (owner == g_slot) {
    if (cls == g_clsTracker) return g_a.tracker ? g_tracker : nullptr;
    if (cls == g_clsBml) return g_a.bml ? g_bml : nullptr;
    if (cls == g_clsBase) return g_a.base ? g_base : nullptr;
    if (cls == g_clsIdle) return g_a.idle ? g_idle : nullptr;
    if (cls == g_clsEnter) return g_a.enter ? g_enter : nullptr;
  }
  if (owner == g_entity && cls == g_clsLine) return g_a.line ? g_line : nullptr;
  std::abort();
}
MSABI const void* s_compActor(const uint8_t* at, const void* cls) { return comp(at - 0x80, cls); }
MSABI const void* s_compList(const uint8_t* at, const void* cls) { return comp(at - 0x58, cls); }
MSABI const void* s_resolve(const uint64_t* h) {
  if (!*h) std::abort();
  return *h == kHandle && g_a.resolves ? g_entity : nullptr;
}
MSABI const void* s_camResolve(const uint32_t* h) {
  if (h != reinterpret_cast<const uint32_t*>(reinterpret_cast<uint8_t*>(&g_ctrl) + 0x4c0 + 0x10)) std::abort();
  return g_camObj;
}
MSABI const Mat4* s_camMat(const void* obj, void*) {
  if (obj != g_camObj) std::abort();
  return &g_camMat;
}
MSABI const void* s_baseClass(const void* obj) {
  if (obj != g_base) std::abort();
  return g_baseClass;
}
MSABI bool s_isA(const void* cls, const void* of) {
  if (cls != g_baseClass || of != g_clsIdle) std::abort();
  return g_a.baseIdle;
}

Mat4 randMat(Rng& r) {
  Mat4 m;
  for (auto& row : m.r) row = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  m.r[3] = {r.uni(-500, 500), r.uni(-50, 300), r.uni(-500, 500), 1.0f};
  return m;
}
uint32_t bits(float f) {
  uint32_t u;
  std::memcpy(&u, &f, 4);
  return u;
}

}  // namespace

int main(int argc, char** argv) {
  const long cases = argc > 1 ? std::atol(argv[1]) : 1000000;
  _mm_setcsr(_mm_getcsr() | 0x8040);
  ts::Oracle& o = ts::Oracle::get();
  o.exe.patch_jump(0x28a8970, (const void*)&s_slot);
  o.exe.patch_jump(0x29bd860, (const void*)&s_compActor);
  o.exe.patch_jump(0x29bea20, (const void*)&s_compList);
  o.exe.patch_jump(0x34d2d20, (const void*)&s_resolve);
  o.exe.patch_jump(0x29bd7b0, (const void*)&s_camResolve);
  o.exe.patch_jump(0x29ba530, (const void*)&s_isA);
  // The identity matrix a static initializer completes at startup (the file holds only its first 1.0).
  Mat4& identity = o.exe.ref<Mat4>(0xa019980);
  identity = {};
  identity.r[0].x = identity.r[1].y = identity.r[2].z = identity.r[3].w = 1.0f;
  g_clsTracker = o.exe.at(0xb1f3990);
  g_clsBml = o.exe.at(0xb237e90);
  g_clsBase = o.exe.at(0xb237140);
  g_clsIdle = o.exe.at(0xb237840);
  g_clsEnter = o.exe.at(0xb237440);
  g_clsLine = o.exe.at(0xae9d900);
  g_camVt[0x80 / 8] = (void*)&s_camMat;
  put(g_camObj, g_camVt);
  g_baseVt[0x48 / 8] = (void*)&s_baseClass;
  put(g_base, g_baseVt);
  const auto queries = o.fn<MSABI void (*)(void*, float)>(0xf71740);

  long failed = 0, withLine = 0, set74 = 0, set68 = 0, e8set = 0, moves = 0, tracked = 0;
  for (long n = 0; n < cases; n++) {
    Rng r(n);
    g_a = {r.chance(90), r.chance(85), r.chance(70), r.chance(60), r.chance(40), r.chance(60), r.chance(50),
           r.chance(50), r.chance(15)};
    for (size_t i = 0; i < sizeof g_ctrl; i++) reinterpret_cast<uint8_t*>(&g_ctrl)[i] = uint8_t(r.next());
    FollowController& c = g_ctrl;
    c.m6_68 = r.dir(), c.m6_74 = r.dir(), c.m6_dir = r.dir(), c.m6_target = r.dir();
    c.m6_dir_vel = r.uni(0, 900);
    c.m6_set_target = r.vec(2), c.m6_set_74 = r.vec(2), c.m6_set_68 = r.vec(2);
    c.m6_set_74_on = r.chance(30) ? uint8_t(1 + r.next() % 255) : 0;
    c.m6_set_68_on = r.chance(30) ? uint8_t(1 + r.next() % 255) : 0;
    c.m6_active = r.chance(50) ? uint8_t(1 + r.next() % 255) : 0;
    c.m6_ea = r.chance(20) ? 1 : 0;
    c.m6_e8 = r.chance(50) ? 1 : 0;
    c.m6_e9 = r.chance(50) ? 1 : 0;
    c.m6_eb = 0;

    g_actorMat = randMat(r);
    g_camMat = randMat(r);
    put(g_slot, g_a.actorMat ? &g_actorMat : nullptr);
    const uint16_t count = r.chance(50) ? uint16_t(1 + r.next() % 5) : 0;
    std::memcpy(g_slot + 0x88, &count, 2);
    const uint16_t ecount = r.chance(50) ? uint16_t(1 + r.next() % 5) : 0;
    std::memcpy(g_entity + 0x88, &ecount, 2);

    for (auto& b : g_tracker) b = uint8_t(r.next());
    const Vec3 tangent = r.chance(5) ? Vec3{0, 1, 0} : r.vec(3), side = r.vec(3);
    std::memcpy(g_tracker + 0x70, &tangent, 12);
    std::memcpy(g_tracker + 0x64, &side, 12);
    const uint64_t handle = r.chance(20) ? 0 : r.chance(5) ? kHandle & 0xffffffff00000000ull : kHandle;
    std::memcpy(g_tracker + 0x88, &handle, 8);
    if (handle && handle != kHandle) g_a.resolves = false;
    const Vec3 la{r.uni(-500, 500), r.uni(-50, 300), r.uni(-500, 500)};
    Vec3 lb = r.chance(3) ? la : Vec3{la.x + r.uni(-20, 20), la.y + r.uni(-5, 5), la.z + r.uni(-20, 20)};
    if (r.chance(5)) lb.y = la.y;
    if (r.chance(2)) lb.x = NAN;
    std::memcpy(g_line + 0xf8, &la, 12);
    std::memcpy(g_line + 0x138, &lb, 12);
    g_bml[0x2ad] = uint8_t(r.next());
    g_base[0x1a8] = uint8_t(r.next());
    g_idle[0x1a8] = uint8_t(r.next());

    const FollowController pre = c;
    Mode6Hero h;
    h.actor = g_a.actorMat ? &g_actorMat : nullptr;
    h.tracker = g_a.tracker ? g_tracker : nullptr;
    h.line = g_a.resolves && g_a.line;
    h.lineA = la;
    h.lineB = lb;
    h.beamMove = g_a.bml;
    h.beamMoveAlong = g_bml[0x2ad] & 0x20;
    h.base = g_a.base;
    h.baseIdle = g_a.baseIdle;
    h.baseCharge = g_base[0x1a8] & 8;
    h.idle = g_a.idle;
    h.idleCharge = g_idle[0x1a8] & 8;
    h.enter = g_a.enter;
    h.camera = g_camMat;
    const Mode6Game g = Mode6_Queries(pre, h);

    queries(reinterpret_cast<uint8_t*>(&c) + 0x4c0, r.uni(0.0f, 0.05f));

    const bool ok = !std::memcmp(&c.m6_68, &g.v68, 12) && !std::memcmp(&c.m6_74, &g.v74, 12) &&
                    !std::memcmp(&c.m6_target, &g.target, 12) && !std::memcmp(&c.m6_mat, &g.mat, sizeof(Mat4)) &&
                    c.m6_e8 == g.e8;
    withLine += h.tracker && handle == kHandle && h.line;
    tracked += h.tracker && handle;
    set74 += pre.m6_set_74_on != 0;
    set68 += pre.m6_set_68_on != 0;
    moves += h.beamMove;
    e8set += g.e8;
    if (!ok && failed++ < 10) {
      std::printf("case %ld: active %d ea %d e8 %d -> exe e8 %d port %d\n", n, pre.m6_active, pre.m6_ea, pre.m6_e8,
                  c.m6_e8, g.e8);
      std::printf("  v68 exe %08x %08x %08x port %08x %08x %08x\n", bits(c.m6_68.x), bits(c.m6_68.y),
                  bits(c.m6_68.z), bits(g.v68.x), bits(g.v68.y), bits(g.v68.z));
      std::printf("  v74 exe %08x %08x %08x port %08x %08x %08x\n", bits(c.m6_74.x), bits(c.m6_74.y),
                  bits(c.m6_74.z), bits(g.v74.x), bits(g.v74.y), bits(g.v74.z));
      std::printf("  target exe %08x %08x %08x port %08x %08x %08x\n", bits(c.m6_target.x), bits(c.m6_target.y),
                  bits(c.m6_target.z), bits(g.target.x), bits(g.target.y), bits(g.target.z));
    }
  }
  std::printf("%ld cases, %ld failed; %ld with a standing ledge (%ld through its BendableLine), %ld set 74, %ld set 68, "
              "%ld BeamMove, %ld with e8 after\n",
              cases, failed, tracked, withLine, set74, set68, moves, e8set);
  return failed ? 1 : 0;
}
