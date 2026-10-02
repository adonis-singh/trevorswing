// Oracle test of HeroStateRunLocal vf23 0x1303ab0, the facing (port/state/run.cpp RunFacing), from Spider-Man2.exe,
// with the camera-facing query 0x144d8a0, the graph time 0x28cc750 and the facing request 0x28c8f30 patched to stubs,
// on random drivers (phase, flags, direction, start stick and direction, f1e8, start turn end), actor transforms,
// mover up and forward, stick direction and magnitude. Compares the facing, the driver, the mover, the request and
// the call counts.
// Needs the game files. Usage: state_run_facing_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>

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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 0.01f, 0.4f, 0.75f, 0.85f, 0.1f, 1e30f, INFINITY, NAN};
  return r.chance(5) ? k[r.next() % 13] : r.uni(a, b);
}

Vec3 unit(Rng& r) {
  Vec3 v{r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)};
  const float l = std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z);
  if (!(l > 1e-3f)) return {0, 1, 0};
  return {v.x / l, v.y / l, v.z / l};
}

Vec3 vec(Rng& r) {
  if (r.chance(4)) return {val(r, -1, 1), val(r, -1, 1), val(r, -1, 1)};
  if (r.chance(4)) return {0, 0, 0};
  return unit(r);
}

struct Ctx {
  const void* actor = nullptr;
  const void* graph = nullptr;
  bool camOk = false, reqOk = false, reqSnap = false;
  Vec3 cam{}, reqOut{};
  float time = 0;
  int cams = 0, times = 0, reqs = 0;
  uint8_t req[0x1b]{};
} c;

MSABI bool s_camera(const void* actor, Vec3* out) {
  if (actor != c.actor) std::abort();
  c.cams++;
  *out = c.cam;
  return c.camOk;
}

MSABI float s_time(const void* graph, uint32_t idx) {
  if (graph != c.graph || idx != 0) std::abort();
  c.times++;
  return c.time;
}

Vec3 facingOut(const wallrun::FacingRequest& q) {
  return c.reqSnap ? Vec3{q.dir.x + 0.0005f, q.dir.y - 0.0005f, q.dir.z} : c.reqOut;
}

MSABI bool s_request(const void* graph, Vec3* facing, const wallrun::FacingRequest* q) {
  if (graph != c.graph) std::abort();
  c.reqs++;
  std::memcpy(c.req, q, sizeof c.req);
  *facing = facingOut(*q);
  return c.reqOk;
}

struct Env : RunFacingEnv {
  uint8_t* mover;
  int cams = 0, times = 0, reqs = 0;
  uint8_t req[0x1b]{};
  explicit Env(uint8_t* m) : mover(m) {}
  bool CameraFacing(Vec3* dir) override {
    cams++;
    *dir = c.cam;
    return c.camOk;
  }
  float GraphTime() override { return times++, c.time; }
  void ClearMoverF69c() override { std::memset(mover + 0x69c, 0, 4); }
  bool RequestFacing(Vec3* facing, const wallrun::FacingRequest& q) override {
    reqs++;
    std::memcpy(req, &q, sizeof req);
    *facing = facingOut(q);
    return c.reqOk;
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 1000000;
  ts::Checker k{"state_run_facing_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x144d8a0, (const void*)&s_camera);
  o.exe.patch_jump(0x28cc750, (const void*)&s_time);
  o.exe.patch_jump(0x28c8f30, (const void*)&s_request);
  auto o_facing = o.fn<MSABI Vec3* (*)(void*, Vec3*, const Vec3*, float)>(0x1303ab0);
  static const uint8_t phases[] = {0, 1, 2, 3, 4, 5, 9};
  static const int32_t directions[] = {0, 1, 0xc, 0xd, 0xe, 0xf, 7};

  alignas(16) static uint8_t graph[0x10], actorComp[0x10], cache[0x1c8], moverE[0x780], moverP[0x780];
  alignas(16) static float xf[0x20];
  c.graph = graph;
  c.actor = actorComp;
  int paths[4] = {};
  for (int i = 0; i < n; ++i) {
    alignas(16) RunDriver d;
    for (size_t j = 0; j < sizeof d; ++j) reinterpret_cast<uint8_t*>(&d)[j] = uint8_t(r.next());
    for (auto& b : moverE) b = uint8_t(r.next());
    for (float& f : xf) f = val(r, -2, 2);
    xf[0x1e] = r.chance(80) ? 1.0f : val(r, -1, 3);
    const bool hasXf = r.chance(90);
    const Vec3 fwd = ActorForward(hasXf ? xf : nullptr);
    void* xfp = hasXf ? (void*)xf : nullptr;
    std::memcpy(actorComp, &xfp, 8);
    d.phase = r.chance(95) ? phases[r.next() % 7] : uint8_t(r.next());
    d.flags150 = r.chance(70) ? uint32_t(r.next() & 0x3f) : uint32_t(r.next());
    d.direction = r.chance(95) ? directions[r.next() % 7] : int32_t(r.next());
    d.startStick = vec(r);
    d.startDir = r.chance(15) ? fwd : vec(r);
    d.f1e8 = r.chance(50) ? 0 : int32_t(r.next());
    d.startTurnEnd = val(r, -0.5f, 1.5f);
    const Vec3 up = r.chance(70) ? Vec3{0, 1, 0} : vec(r);
    const Vec3 mfwd = vec(r);
    std::memcpy(moverE + 0x2f8, &up, 12);
    std::memcpy(moverE + 0x680, &mfwd, 12);
    const bool c1c0 = r.chance(50);
    const void* gp = graph;
    void* mp = moverE;
    void* c1 = c1c0 ? (void*)graph : nullptr;
    std::memcpy(cache + 0x50, &gp, 8);
    std::memcpy(cache + 0xf8, &mp, 8);
    std::memcpy(cache + 0x1c0, &c1, 8);
    const void* cp = cache;
    const void* ap = actorComp;
    std::memcpy(reinterpret_cast<uint8_t*>(&d) + 0x128, &cp, 8);
    std::memcpy(reinterpret_cast<uint8_t*>(&d) + 0x10, &ap, 8);
    const Vec3 dir = r.chance(10) ? fwd : r.chance(20) ? d.startStick : vec(r);
    const float mag = r.chance(30) ? (r.chance(50) ? 0.0f : 0.005f) : val(r, 0, 1.2f);
    c.camOk = r.chance(50);
    c.cam = vec(r);
    c.time = val(r, -0.5f, 1.5f);
    c.reqOk = r.chance(60);
    c.reqSnap = r.chance(40);
    c.reqOut = vec(r);
    c.cams = c.times = c.reqs = 0;
    std::memset(c.req, 0, sizeof c.req);
    std::memcpy(moverP, moverE, sizeof moverP);

    alignas(16) RunDriver e = d;
    alignas(16) Vec3 want{};
    if (o_facing(&e, &want, &dir, mag) != &want) std::abort();
    Env env(moverP);
    const RunFacingIn in{hasXf ? xf : nullptr, up, mfwd, c1c0};
    const Vec3 got = RunFacing(d, dir, mag, in, env);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&got), 12}, {reinterpret_cast<const uint8_t*>(&want), 12}, "facing", i);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&d), sizeof d}, {reinterpret_cast<const uint8_t*>(&e), sizeof e},
               "driver", i);
    k.eq_bytes({moverP, sizeof moverP}, {moverE, sizeof moverE}, "mover", i);
    k.eq_u32(env.cams, c.cams, "camera calls", i);
    k.eq_u32(env.times, c.times, "graph time calls", i);
    k.eq_u32(env.reqs, c.reqs, "facing requests", i);
    if (c.reqs) k.eq_bytes({env.req, sizeof env.req}, {c.req, sizeof c.req}, "request", i);
    paths[c.cams ? (c.camOk ? 0 : 1) : (c.reqs ? 3 : 2)]++;
  }
  std::fprintf(stderr, "camera %d, no camera %d, start without request %d, start with request %d\n", paths[0], paths[1],
               paths[2], paths[3]);
  return k.report();
}
