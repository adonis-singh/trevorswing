// Oracle test of HeroStateRunLocal 0x1309840, the stick step of phase A (port/state/run.cpp RunStick), from
// Spider-Man2.exe. Callees that read game objects are stubs: the component lookups 0x29bea20, 0x29e1050 / 0x29de910,
// driver vf 0x120 / 0x150, 0x1136cb0, 0xf31670, time in state, mover vf 0x80, 0x10bac40, TM_Bit802_6 and 0xf33050.
// Compares the driver and an ordered log of the stub calls with their arguments.
// Needs the game files. Usage: state_run_stick_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <vector>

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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 0.001f, 0.01f, 0.3f, 0.7f, 1e30f, INFINITY, -INFINITY, NAN, -NAN};
  return r.chance(5) ? k[r.next() % std::size(k)] : r.uni(a, b);
}

Vec3 unit(Rng& r) {
  Vec3 v{r.uni(-1, 1), r.chance(60) ? 0.0f : r.uni(-0.3f, 0.3f), r.uni(-1, 1)};
  const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  return l > 1e-3f ? Vec3{v.x / l, v.y / l, v.z / l} : Vec3{0, 0, 1};
}

Vec3 dirv(Rng& r) {
  const int k = int(r.next() % 20);
  if (k == 0) return {0, 0, 0};
  if (k == 1) return {r.uni(-1e-4f, 1e-4f), r.uni(-1e-4f, 1e-4f), r.uni(-1e-4f, 1e-4f)};
  if (k == 2) return {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
  if (k == 3) {
    Vec3 v{0.0f, -0.0f, 0.0f};
    (&v.x)[r.next() % 3] = r.chance(50) ? 0.0001f : -0.0001f;
    return v;
  }
  return unit(r);
}

enum Ev : uint8_t { eComp = 1, eTis, eStick, eMag, eHalf, eMod, eVel, eMode, e150, eBtn, eTracker };

struct Log {
  std::vector<uint8_t> b;
  void add(Ev e, const void* p = nullptr, size_t n = 0) {
    b.push_back(e);
    const auto* q = static_cast<const uint8_t*>(p);
    b.insert(b.end(), q, q + n);
  }
  template <class T>
  void add(Ev e, const T& v) { add(e, &v, sizeof v); }
};

struct Ctx {
  Log log;
  bool rawComp = false, half = false, vf150 = false, btn = false;
  Vec3 stick[2]{}, modDir[2]{}, vel{};
  float mag = 0, tis = 0, modStick[2]{}, tracker = 0;
  uint8_t mod = 0;
  int32_t mode = 0;
  int stickCalls = 0, modCalls = 0;
} c;

void modify(Vec3* dir, float* stick, int n) {
  const float a[4] = {dir->x, dir->y, dir->z, *stick};
  c.log.add(eMod, a);
  if (c.mod & (1 << n)) *dir = c.modDir[n];
  if (c.mod & (4 << n)) *stick = c.modStick[n];
}

uint64_t g_base = 0;
alignas(16) uint8_t g_rawComp[0x80], g_halfComp[0x80], g_tracker[0x400];
uint8_t g_halfRes[8];

MSABI void* s_findComp(void*, const void* cls) {
  if (uint64_t(cls) == g_base + 0xb1f8110) return c.log.add(eComp), c.rawComp ? (void*)g_rawComp : nullptr;
  if (uint64_t(cls) == g_base + 0xb1eff90) return g_halfComp;
  std::abort();
}
MSABI void* s_halfLookup(uint64_t h, uint64_t* out) {
  if (h != 0x99 || *out != 0x99) std::abort();
  return g_halfRes;
}
MSABI bool s_halfTest(uint64_t h, void* res, uint32_t z) {
  if (h != 0x99 || res != g_halfRes || z != 0) std::abort();
  return c.log.add(eHalf), c.half;
}
MSABI float s_tis(const void*) { return c.log.add(eTis), c.tis; }
MSABI Vec3* vtStick(void*, Vec3* out, float t) {
  c.log.add(eStick, t);
  *out = c.stick[c.stickCalls++ & 1];
  return out;
}
MSABI float s_mag(const void*) { return c.log.add(eMag), c.mag; }
MSABI void s_mod(const void*, Vec3* dir, float* stick, uint64_t z, float k, uint64_t z1, uint64_t z2) {
  if (z != 0 || k != 0.7f || z1 != 0 || z2 != 0) std::abort();
  modify(dir, stick, c.modCalls++ & 1);
}
MSABI Vec3* s_vel(const void*, Vec3* out, uint8_t one) {
  if (one != 1) std::abort();
  return c.log.add(eVel), *out = c.vel, out;
}
MSABI int32_t s_mode(const void*) { return c.log.add(eMode), c.mode; }
MSABI bool vt150(void*) { return c.log.add(e150), c.vf150; }
MSABI bool s_btn(const void*) { return c.log.add(eBtn), c.btn; }
MSABI void s_tracker(uint8_t* t) {
  if (t != g_tracker) std::abort();
  c.log.add(eTracker);
  std::memcpy(t + 0x2fc, &c.tracker, 4);
}

struct Env : RunStickEnv {
  RunDriver& d;
  explicit Env(RunDriver& drv) : d(drv) {}
  Vec3 MoverVelocity() override { return c.log.add(eVel), c.vel; }
  float TimeInState() override { return c.log.add(eTis), c.tis; }
  Mat4 ActorXform() override { std::abort(); }
  float TimeInPhase() override { std::abort(); }
  float PhaseTimerAge() override { std::abort(); }
  bool HasRawStickComponent() override { return c.log.add(eComp), c.rawComp; }
  Vec3 StickDir(float t) override { return c.log.add(eStick, t), c.stick[c.stickCalls++ & 1]; }
  float StickMagnitude() override { return c.log.add(eMag), c.mag; }
  bool HalfStickZone() override { return c.log.add(eHalf), c.half; }
  void StickModify(Vec3* dir, float* stick) override { modify(dir, stick, c.modCalls++ & 1); }
  int32_t InputMode() override { return c.log.add(eMode), c.mode; }
  bool Vf150() override { return c.log.add(e150), c.vf150; }
  bool RunButton() override { return c.log.add(eBtn), c.btn; }
  float TrackerStep() override { return c.log.add(eTracker), c.tracker; }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_run_stick_oracle"};
  Rng r(1);
  g_base = o.exe.base;

  o.exe.patch_jump(0x29bea20, (const void*)&s_findComp);
  o.exe.patch_jump(0x29e1050, (const void*)&s_halfLookup);
  o.exe.patch_jump(0x29de910, (const void*)&s_halfTest);
  o.exe.patch_jump(0x3673d70, (const void*)&s_tis);
  o.exe.patch_jump(0x1136cb0, (const void*)&s_mag);
  o.exe.patch_jump(0xf31670, (const void*)&s_mod);
  o.exe.patch_jump(0x10bac40, (const void*)&s_mode);
  o.exe.patch_jump(0x1138aa0, (const void*)&s_btn);
  o.exe.patch_jump(0xf33050, (const void*)&s_tracker);
  auto o_stick = o.fn<MSABI void (*)(void*, float, const RunSpeeds*)>(0x1309840);
  float& stickMinGlobal = o.exe.ref<float>(0x99c1820);
  float& walkBandGlobal = o.exe.ref<float>(0x99e8174);
  double& frameDtGlobal = o.exe.ref<double>(0xc10e6e8);

  static void* drvVt[0x60];
  for (auto& p : drvVt) p = (void*)&std::abort;
  drvVt[0x120 / 8] = (void*)&vtStick;
  drvVt[0x150 / 8] = (void*)&vt150;
  static void* moverVt[0x20];
  moverVt[0x80 / 8] = (void*)&s_vel;
  void* moverObj[1] = {moverVt};
  alignas(16) static uint8_t actor[0x100], cache[0x300], misc[0x40];
  alignas(16) static float xf[0x20];
  const uint64_t halfHandle = 0x99;
  std::memcpy(g_halfComp + 0x50, &halfHandle, 8);
  auto put = [](uint8_t* b, size_t off, const void* p) { std::memcpy(b + off, &p, 8); };
  put(cache, 0xf0, misc);
  put(cache, 0xf8, moverObj);
  put(cache, 0x250, g_tracker);
  static const uint8_t phases[] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
  int reversed = 0, back = 0, sprintOn = 0, lifted = 0;
  for (int i = 0; i < n; ++i) {
    alignas(16) RunDriver d;
    for (size_t j = 0; j < sizeof d; ++j) reinterpret_cast<uint8_t*>(&d)[j] = uint8_t(r.next());
    for (float& f : xf) f = val(r, -2, 2);
    xf[0x1e] = r.chance(85) ? 1.0f : val(r, -1, 3);
    const bool hasXf = r.chance(95);
    put(actor, 0, hasXf ? (void*)xf : nullptr);
    std::memset(actor + 0x88, 0, 2);
    auto* db = reinterpret_cast<uint8_t*>(&d);
    put(db, 0, drvVt);
    put(db, 0x10, actor);
    put(db, 0x110, misc);
    put(db, 0x128, cache);

    d.phase = r.chance(95) ? phases[r.next() % 10] : uint8_t(r.next());
    d.f34c = r.chance(70) ? uint8_t(r.next() & 0x30) : uint8_t(r.next());
    d.prevDir = r.chance(10) ? Vec3{0, 0, 0} : dirv(r);
    d.startDir = unit(r), d.forcedDir = unit(r), d.reverseDir = unit(r);
    d.timer28c = r.chance(70) ? 0.0f : val(r, -0.05f, 0.2f);
    d.startFade = val(r, 0, 0.3f);
    d.stickHeldTime = val(r, 0, 0.6f);
    d.reverseTime = r.chance(50) ? 0.0f : val(r, -0.05f, 0.3f);
    d.backTime = r.chance(50) ? 0.0f : val(r, 0, 0.2f);
    d.prevStick = val(r, 0, 1);
    d.sprint = r.chance(50) ? 0 : 1;
    d.sprintArmed = r.chance(30) ? 0 : 1;
    d.sprintCooldown = r.chance(60) ? 0.0f : val(r, -0.01f, 0.6f);
    d.sprintHold = r.chance(50) ? 0.0f : val(r, -0.01f, 0.3f);
    d.forcedTime = r.chance(70) ? 0.0f : val(r, -0.05f, 0.2f);
    d.forcedGait = r.chance(50) ? kGaitSprint : int32_t(r.next() % 0x1c);
    d.f17c = uint8_t(r.next() & 1);

    c.rawComp = r.chance(20), c.half = r.chance(15), c.vf150 = r.chance(50), c.btn = r.chance(50);
    c.stick[0] = dirv(r);
    c.stick[1] = r.chance(70) ? c.stick[0] : dirv(r);
    c.mag = r.chance(10) ? 0.0f : val(r, 0, 1);
    c.tis = val(r, -0.1f, 0.4f);
    c.mod = r.chance(70) ? 0 : uint8_t(r.next() & 15);
    c.modDir[0] = dirv(r), c.modDir[1] = dirv(r);
    c.modStick[0] = val(r, 0, 1), c.modStick[1] = val(r, 0, 1);
    c.vel = r.chance(10) ? Vec3{0, val(r, -5, 5), 0} : Vec3{val(r, -8, 8), val(r, -3, 3), val(r, -8, 8)};
    if (r.chance(20)) {
      const Vec3 u = unit(r);
      const float s = r.uni(0, 8);
      c.vel = {-u.x * s, c.vel.y, -u.z * s};
    }
    c.mode = int32_t(r.next() % 6);
    c.tracker = r.chance(50) ? 0.0f : val(r, -0.001f, 0.01f);
    RunSpeeds sp{};
    sp.walkStick = r.chance(80) ? 0.5f : val(r, 0, 1);
    if (r.chance(20)) c.mag = sp.walkStick - r.uni(0, 0.1f);
    const float stickMin = r.chance(90) ? 0.02f : val(r, 0, 0.5f);
    const float walkBand = r.chance(80) ? 0.05f : val(r, 0, 0.2f);
    double frameDt = r.chance(80) ? 1.0 / 60 : double(val(r, -0.01f, 0.1f));
    const float dt = r.chance(85) ? 1.0f / 60 : val(r, -0.01f, 0.1f);

    switch (r.next() % 16) {
      case 0: c.mag = NAN; break;
      case 1: c.mag = stickMin, c.mod = 0, d.timer28c = 0; break;
      case 2: (&d.prevDir.x)[r.next() % 3] = NAN; break;
      case 3: (&c.vel.x)[r.chance(50) ? 0 : 2] = NAN; break;
      case 4: c.vel = {r.uni(-0.02f, 0.02f), c.vel.y, r.uni(-0.02f, 0.02f)}; break;
      case 5: c.mag = r.chance(50) ? 0.3f : 0.5f, c.mod = 0, d.timer28c = 0; break;
      case 6: c.mag = 0.8f, c.mod = 0, d.timer28c = 0, d.stickHeldTime = float(0.3f - dt); break;
      case 7: d.backTime = float(0.1f - dt); break;
      case 8: d.prevStick = sp.walkStick; break;
      case 9: frameDt = 0.0, d.sprintCooldown = 0.0001f; break;
      case 10: frameDt = 0.0, d.sprintHold = 0.0001f, d.sprintCooldown = 0.0f; break;
      default: break;
    }
    alignas(16) RunDriver e = d;
    stickMinGlobal = stickMin, walkBandGlobal = walkBand, frameDtGlobal = frameDt;
    c.log.b.clear();
    c.stickCalls = c.modCalls = 0;
    o_stick(&e, dt, &sp);
    const std::vector<uint8_t> exeLog = c.log.b;

    c.log.b.clear();
    c.stickCalls = c.modCalls = 0;
    Env env(d);
    RunStick(d, dt, sp, {hasXf ? xf : nullptr, stickMin, walkBand, frameDt}, env);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, {reinterpret_cast<const uint8_t*>(&e), sizeof e},
               "driver", i);
    k.eq_bytes({c.log.b.data(), c.log.b.size()}, {exeLog.data(), exeLog.size()}, "call log", i);
    reversed += e.reverseTime > 0, back += e.backTime > 0, sprintOn += e.sprint, lifted += e.prevStick != e.stick;
  }
  std::fprintf(stderr, "reversed %d, back %d, sprint %d, lifted %d\n", reversed, back, sprintOn, lifted);
  return k.report();
}
