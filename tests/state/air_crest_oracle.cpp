// Oracle test of HeroStateJumpOverLedgeLocal vf56 0x12f3ab0 (port/state/air_motion.cpp OverLedgeVf56), shared by
// HeroStateWallRunTopCrestLocal: the original from Spider-Man2.exe with RobustLength, MoveTowards and 0x12f01e0
// running for real and the base vf56 0x12ed990, 0x119f3f0, driver vf20 and Driver_ActorPosition 0x29ba760 patched
// to logging stubs, and the port with OverLedgeVf56Calls logging the same way, on random drivers, ledges, movers and
// hero positions. Compares the result, the driver (0x4f8 bytes), HeroCameraManager +0x14c, the air time global
// 0xb24710c and the call logs. Needs the game files. Usage: state_air_crest_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_air_motion.h"
#include "oracle.h"
#include "recording.h"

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

float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
float pick(Rng& r, float lo, float hi) { return r.chance(4) ? ext(r) : r.uni(lo, hi); }
float edge(Rng& r, float at, float lo, float hi) {
  if (r.chance(10)) return at;
  if (r.chance(5)) return std::nextafter(at, r.chance(50) ? INFINITY : -INFINITY);
  return pick(r, lo, hi);
}
Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }

enum Call : uint32_t { kBase, kProc, kCfg, kPos };

struct Ctx {
  std::vector<uint8_t> log[2];
  const void* vtable[0x20] = {};
  alignas(16) uint8_t drv[0x500] = {}, cache[0x200] = {}, cam[0x200] = {}, actor[0x20] = {};
  alignas(16) Mat4 xf{};
  alignas(16) AirMotionMover mover{};
  alignas(16) AirMotionProc proc{};
  alignas(16) AirCfg cfg{};
  Vec3 pos{}, baseOut{};
  const Vec3* disp = nullptr;
  float mag = 0.0f, dt = 0.0f;
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call k) { val(who, uint32_t(k)); }
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}

void log_base(int who, const Vec3& dir, float mag, float spd, float cp, float dt) {
  call(who, kBase), val(who, dir), val(who, mag), val(who, spd), val(who, cp), val(who, dt);
}

// The original's side.
MSABI Vec3* s_base(void* drv, Vec3* out, const Vec3* dir, float mag, const Vec3* disp, float spd, float cp, float dt) {
  need(drv == c.drv && disp == c.disp);
  log_base(1, *dir, mag, spd, cp, dt);
  *out = c.baseOut;
  return out;
}
MSABI const AirMotionProc* s_proc(void* drv) {
  need(drv == c.drv);
  call(1, kProc);
  return &c.proc;
}
MSABI const AirCfg* s_cfg(void* drv) {
  need(drv == c.drv);
  call(1, kCfg);
  return &c.cfg;
}
MSABI const Vec3* s_pos(void* drv) {
  need(drv == c.drv);
  call(1, kPos);
  return &c.pos;
}

struct Port final : OverLedgeVf56Calls {
  uint8_t cam[16];
  const AirMotionMover& Mover() override { return c.mover; }
  const AirMotionProc& Proc() override {
    call(0, kProc);
    return c.proc;
  }
  const AirCfg& Cfg() override {
    call(0, kCfg);
    return c.cfg;
  }
  Vec3 ActorPosition() override {
    call(0, kPos);
    return c.pos;
  }
  void CameraHintClear() override { std::memset(cam, 0, 13); }
  Vec3 Base(const Vec3& dir, float spd, float cp) override {
    log_base(0, dir, c.mag, spd, cp, c.dt);
    return c.baseOut;
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_air_crest_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x12ed990, (const void*)&s_base);
  o.exe.patch_jump(0x119f3f0, (const void*)&s_proc);
  o.exe.patch_jump(0x29ba760, (const void*)&s_pos);
  c.vtable[0xa0 / 8] = (const void*)&s_cfg;
  put<uint64_t>(c.drv, uint64_t(c.vtable));
  put<uint64_t>(c.drv + 0x10, uint64_t(c.actor));
  put<uint64_t>(c.actor, uint64_t(&c.xf));
  put<uint64_t>(c.drv + 0x128, uint64_t(c.cache));
  put<uint64_t>(c.cache + 0xf8, uint64_t(&c.mover));
  float& airTime = o.exe.ref<float>(0xb24710c);
  auto o_vf56 = o.fn<MSABI Vec3* (*)(void*, Vec3*, const Vec3*, float, const Vec3*, float, float, float)>(0x12f3ab0);

  int n_fall = 0, n_push = 0, n_launch = 0, n_boost = 0, n_first = 0, n_hint = 0;
  alignas(16) uint8_t start[0x4f8], mine[0x4f8];
  for (int i = 0; i < n; ++i) {
    for (size_t b = 0x18; b < 0x4f8; b++) c.drv[b] = uint8_t(r.next());
    put<uint64_t>(c.drv + 0x128, uint64_t(c.cache));
    AirMotionDriver& d = *reinterpret_cast<AirMotionDriver*>(c.drv);
    OverLedgeTail& t = *reinterpret_cast<OverLedgeTail*>(c.drv + 0x3a0);
    const bool cam = r.chance(90);
    put<uint64_t>(c.cache + 0x108, cam ? uint64_t(c.cam) : 0);
    for (int b = 0; b < 16; b++) c.cam[0x14c + b] = uint8_t(r.next());

    d.vy = r.chance(30) ? -r.uni(0, 30) : r.chance(5) ? ext(r) : r.chance(5) ? 0.0f : r.uni(0, 30);
    d.gravity = r.chance(5) ? ext(r) : r.chance(5) ? -r.uni(0, 40) : r.uni(5, 60);
    d.f308 = edge(r, 1e-4f, 0, 15);
    d.boostTime = r.chance(50) ? 0.0f : edge(r, 1e-4f, 0, 0.5f);
    d.boost = pick(r, 0, 10);
    d.boostRate = pick(r, 0, 40);
    d.f363 = uint8_t(r.next());
    t.camHint = uint8_t(r.chance(50) ? 0 : r.next());
    t.above = uint8_t(r.chance(50) ? 0 : r.next());
    t.launch = uint8_t(r.chance(50) ? 0 : r.next());
    t.margin = r.chance(30) ? 0.6f : pick(r, 0, 1);
    t.height = pick(r, -1, 3);
    t.normal = r.chance(3) ? Vec3{ext(r), ext(r), ext(r)} : unit(r);
    t.inward = {-t.normal.x, -t.normal.y, -t.normal.z};
    const Vec3 ledge = {r.uni(-100, 100), r.uni(-10, 80), r.uni(-100, 100)};
    t.ledge = ledge;
    t.f424 = {ledge.x - 2 * t.normal.x, ledge.y - 2 * t.normal.y + (r.chance(30) ? r.uni(-1, 1) : 0.0f),
              ledge.z - 2 * t.normal.z};
    const float top = std::fmax(t.f424.y, t.ledge.y) + t.height;
    c.xf = {};
    c.xf.r[3].y = r.chance(15) ? top : r.chance(5) ? ext(r) : top + r.uni(-3, 3);

    c.mover.f74 = pick(r, 0, 2);
    c.mover.f78 = pick(r, 0, 1);
    c.mover.f680 = unit(r);
    c.proc.f4a8 = pick(r, -2, 5);
    c.cfg.f20 = pick(r, -2, 5);
    const float lim = std::fmax(c.mover.f78 + 0.05f, 0.4f) + t.margin;
    const float along = r.chance(10) ? lim : r.uni(-1, 3);
    c.pos = {ledge.x + t.normal.x * along + r.uni(-1, 1), c.xf.r[3].y + (r.chance(20) ? 0.0f : r.uni(-3, 1)),
             ledge.z + t.normal.z * along + r.uni(-1, 1)};
    if (r.chance(3)) c.pos.y = ext(r);
    if (r.chance(4)) {  // the height gap at exactly its 1e-4 limit
      c.mover.f74 = c.mover.f78 = 0.0f;
      t.ledge.y = 0.0f;
      c.pos.y = r.chance(50) ? -1e-4f : std::nextafter(-1e-4f, 0.0f);
    }

    const Vec3 dir = r.chance(5) ? Vec3{ext(r), ext(r), ext(r)} : unit(r);
    const Vec3 disp = r.chance(5) ? Vec3{ext(r), ext(r), ext(r)}
                                  : Vec3{pick(r, -20, 20), pick(r, -20, 20), pick(r, -20, 20)};
    c.disp = &disp;
    c.mag = pick(r, 0, 1);
    c.dt = r.chance(5) ? ext(r) : r.chance(50) ? 1.0f / 60 : r.uni(0, 0.1f);
    const float spd = pick(r, 0, 30), cp = pick(r, 0, 30);
    c.baseOut = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
    const float air0 = pick(r, 0, 5);

    std::memcpy(start, c.drv, sizeof start);
    Port port;
    std::memcpy(port.cam, c.cam + 0x14c, 16);
    for (int who = 0; who < 2; ++who) c.log[who].clear();

    airTime = air0;
    Vec3 want{};
    o_vf56(c.drv, &want, &dir, c.mag, &disp, spd, cp, c.dt);
    const float wantAir = airTime;
    std::memcpy(mine, c.drv, sizeof mine);
    std::memcpy(c.drv, start, sizeof start);

    float air = air0;
    const Vec3 got = OverLedgeVf56(d, t, dir, disp, spd, cp, c.dt, c.xf.r[3].y, air, port);
    k.eq_bytes({(const uint8_t*)&got, 12}, {(const uint8_t*)&want, 12}, "0x12f3ab0 result", i);
    k.eq_bytes({c.drv, 0x4f8}, {mine, 0x4f8}, "0x12f3ab0 driver", i);
    k.eq_bytes(c.log[0], c.log[1], "0x12f3ab0 calls", i);
    if (cam) k.eq_bytes({port.cam, 16}, {c.cam + 0x14c, 16}, "0x12f3ab0 HeroCameraManager +0x14c", i);
    k.eq_bytes({(const uint8_t*)&air, 4}, {(const uint8_t*)&wantAir, 4}, "0x12f3ab0 air time", i);

    const float vy = reinterpret_cast<const AirMotionDriver*>(start)->vy;
    const OverLedgeTail& t0 = *reinterpret_cast<const OverLedgeTail*>(start + 0x3a0);
    if (0.0f > vy) {
      n_fall++;
      n_hint += t0.camHint != 0;
    } else if (top >= c.xf.r[3].y) {
      n_push++;
    } else if (t0.launch) {
      n_launch++;
      n_boost += reinterpret_cast<const AirMotionDriver*>(start)->boostTime > 1e-4f;
    } else {
      n_first += !t0.above;
    }
  }
  std::fprintf(stderr, "0x12f3ab0: %d falling (%d camera hints), %d below the top, %d launched (%d boosting), %d first "
               "frames above\n", n_fall, n_hint, n_push, n_launch, n_boost, n_first);
  return k.report();
}
