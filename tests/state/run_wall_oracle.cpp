// Oracle test of HeroStateRunLocal 0x1306610, the wall slide of phase A (port/state/run.cpp RunWall), from
// Spider-Man2.exe. The wall component callees 0x29bea20 / 0x351f0e0 / 0x351f080 and the contact-ended call 0x10917e0
// are stubs. Compares the driver, the motion and the stub calls.
// Needs the game files. Usage: state_run_wall_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <vector>

#include "msm2/mover.h"
#include "msm2/state_run.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::state;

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

float val(Rng& r, float a, float b) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 0.1f, 0.15f, 0.6f, 2.0f, 1e30f, INFINITY, -INFINITY, NAN, -NAN};
  return r.chance(3) ? k[r.next() % std::size(k)] : r.uni(a, b);
}

Vec3 unit(Rng& r) {
  Vec3 v{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return l > 1e-3f ? Vec3{v.x / l, v.y / l, v.z / l} : Vec3{0, 0, 1};
}

enum Ev : uint8_t { eComp = 1, eCompOk, eCompPoint, eEnded };

struct Ctx {
  std::vector<uint8_t> log;
  bool comp = false, compOk = false;
  Vec3 point{};
  void add(Ev e, const void* p = nullptr, size_t n = 0) {
    log.push_back(e);
    const auto* q = static_cast<const uint8_t*>(p);
    log.insert(log.end(), q, q + n);
  }
} c;

uint64_t g_base = 0;
alignas(16) uint8_t g_comp[0x40], g_endObj[0x40], g_tm[0x800];

MSABI void* s_findComp(void*, const void* cls) {
  if (uint64_t(cls) != g_base + 0xc22b880) std::abort();
  return c.add(eComp), c.comp ? (void*)g_comp : nullptr;
}
MSABI bool s_compOk(void* comp) {
  if (comp != g_comp) std::abort();
  return c.add(eCompOk), c.compOk;
}
MSABI Vec3* s_compPoint(void* comp, Vec3* out) {
  if (comp != g_comp) std::abort();
  return c.add(eCompPoint), *out = c.point, out;
}
MSABI void s_ended(void* obj, uint8_t side) {
  if (obj != g_endObj) std::abort();
  c.add(eEnded, &side, 1);
}

struct Env : RunWallEnv {
  bool WallComponent(Vec3* p) override {
    c.add(eComp);
    if (!c.comp) return false;
    c.add(eCompOk);
    if (!c.compOk) return false;
    c.add(eCompPoint);
    *p = c.point;
    return true;
  }
  void WallContactEnded(uint8_t side) override {
    uint32_t f;
    std::memcpy(&f, g_tm + 0x7d0, 4);
    if (!(f >> 8 & 1)) c.add(eEnded, &side, 1);
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_run_wall_oracle"};
  Rng r(1);
  g_base = o.exe.base;

  o.exe.patch_jump(0x29bea20, (const void*)&s_findComp);
  o.exe.patch_jump(0x351f0e0, (const void*)&s_compOk);
  o.exe.patch_jump(0x351f080, (const void*)&s_compPoint);
  o.exe.patch_jump(0x10917e0, (const void*)&s_ended);
  auto o_wall = o.fn<MSABI void (*)(void*, Vec3*, float)>(0x1306610);
  double& frameDtGlobal = o.exe.ref<double>(0xc10e6e8);

  alignas(16) static uint8_t actor[0x100], cache[0x300];
  alignas(16) static float xf[0x20];
  alignas(16) static mover::MoverStandard mv;
  auto put = [](uint8_t* b, size_t off, const void* p) { std::memcpy(b + off, &p, 8); };
  put(cache, 0xf8, &mv);
  put(cache, 0x2b8, g_endObj);
  int slid = 0, ended = 0, comps = 0;
  for (int i = 0; i < n; ++i) {
    alignas(16) RunDriver d;
    for (size_t j = 0; j < sizeof d; ++j) reinterpret_cast<uint8_t*>(&d)[j] = uint8_t(r.next());
    auto* db = reinterpret_cast<uint8_t*>(&d);
    put(db, 0x10, actor);
    put(db, 0x110, g_tm);
    put(db, 0x128, cache);
    d.wallTime = r.chance(50) ? 0.0f : val(r, -0.05f, 0.2f);
    d.wallNormal = r.chance(80) ? unit(r) : Vec3{val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
    d.prevWallContact = r.chance(50) ? 0 : uint8_t(r.next());
    d.wallSide = uint8_t(r.next() & 1);

    for (int j = 0; j < 16; ++j) xf[j] = r.uni(-1, 1);
    xf[12] = r.uni(-50, 50), xf[14] = r.uni(-50, 50);
    const bool hasXf = r.chance(95);
    put(actor, 0, hasXf ? (void*)xf : nullptr);
    std::memset(actor + 0x88, 0, 2);

    std::memset(&mv, 0, sizeof mv);
    mv.f1a8 = r.chance(50) ? 0 : uint8_t(r.next());
    mv.publishedUp = r.chance(80) ? Vec3{0, 1, 0} : unit(r);
    mv.contact16c = r.chance(80) ? unit(r) : Vec3{val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
    if (r.chance(10)) mv.contact16c = mv.publishedUp;
    mv.contact160 = {(hasXf ? xf[12] : 0.0f) + val(r, -2, 2), r.uni(-5, 5), (hasXf ? xf[14] : 0.0f) + val(r, -2, 2)};
    const uint32_t tmFlags = r.chance(80) ? 0 : uint32_t(r.next());
    std::memcpy(g_tm + 0x7d0, &tmFlags, 4);
    c.comp = r.chance(40), c.compOk = r.chance(60);
    c.point = r.chance(80) ? unit(r) : Vec3{val(r, -2, 2), val(r, -2, 2), val(r, -2, 2)};

    const float step = r.uni(0, 0.3f);
    Vec3 motion = unit(r);
    motion = {motion.x * step, r.chance(60) ? 0.0f : motion.y * step, motion.z * step};
    if (r.chance(5)) motion = {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
    if (r.chance(5)) motion = {0.0f, 0.0f, 0.0f};
    const double frameDt = r.chance(80) ? 1.0 / 60 : double(val(r, -0.01f, 0.1f));
    frameDtGlobal = frameDt;

    const bool wasContact = d.prevWallContact != 0;
    alignas(16) RunDriver e = d;
    Vec3 me = motion;
    c.log.clear();
    o_wall(&e, &me, 0.5f);
    const std::vector<uint8_t> exeLog = c.log;

    c.log.clear();
    Env env;
    Vec3 mp = motion;
    RunWall(d, &mp, mv, hasXf ? xf : nullptr, frameDt, env);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, {reinterpret_cast<const uint8_t*>(&e), sizeof e},
               "driver", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&mp), 12}, {reinterpret_cast<const uint8_t*>(&me), 12}, "motion", i);
    k.eq_bytes({c.log.data(), c.log.size()}, {exeLog.data(), exeLog.size()}, "call log", i);
    slid += std::memcmp(&me, &motion, 12) != 0;
    ended += !mv.f1a8 && wasContact;
    comps += c.comp && c.compOk && !mv.f1a8;
  }
  std::fprintf(stderr, "slid %d, contact ended %d, component walls %d\n", slid, ended, comps);
  return k.report();
}
