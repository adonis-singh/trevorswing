// Oracle test of TransitionWallRunInnerCorner 0x1128a70 and the swing camera reset 0xf74430 (port/wallrun/
// innercorner.cpp) against the originals in Spider-Man2.exe, with QuatFromTo 0x3124020, the rotation 0x31297d0,
// Normalize 0x38a3d0 and 0xf74430 running for real and the engine calls (the probe's lane fan 0xf508f0, the ray query
// set-up and casts 0x2c00720 with CollResult_HitPosition, the graph variable 0x28d2a10, the request constructor and
// setters 0x14204d0 / 0x14140a0 / 0x14206e0, the state request vf+0x50) patched to logging stubs. The port runs on the
// same inputs with InnerCornerCalls logging the same way. Compares the result, the ordered call logs, the
// HeroTransitionManager and the swing camera bytes on random corners.
// Needs the game files. Usage: wallrun_innercorner_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/wallrun_innercorner.h"
#include "oracle.h"

using namespace msm2;
using namespace msm2::wallrun;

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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 1e-4f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN, -NAN, 1e-40f};
  return k[r.next() % 12];
}
float pick(Rng& r, float lo, float hi) { return r.chance(2) ? ext(r) : r.uni(lo, hi); }

constexpr uint64_t kBase = 0x140000000ull;
constexpr uint64_t kWallRunMove = 0xb25edc0;

enum Call : uint32_t { kFan, kReqInit, kReqActor, kReqAdd, kReqSelf, kReqEnd, kRay, kHitPos, kVar, kCtor, kSet, kUp,
                       kRequest };

struct Case {
  bool fanOk;
  Vec3 point, n2;
  uint32_t handle;
  bool hit1, hit2;
  Vec3 hitPos;
  float var;
  bool granted;
} k;

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t tm[0xb20] = {}, cache[0x300] = {}, actor[0x40] = {}, W[0x20] = {}, graph[0x100] = {},
                      requester[0x10] = {}, reqActor[0x10] = {}, res[0x10] = {};
  alignas(16) uint8_t cam[0xc98 + sizeof(camera::SwingCam)] = {};
  const void* reqVt[0x20] = {};
} c;

void put_bytes(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  c.log[who].insert(c.log[who].end(), b, b + n);
}
template <class T>
void val(int who, T v) {
  put_bytes(who, &v, sizeof v);
}
void call(int who, Call kk) { val(who, uint32_t(kk)); }
void need(bool ok) {
  if (!ok) std::abort();
}
template <class T>
void put(uint8_t* base, size_t off, T v) {
  std::memcpy(base + off, &v, sizeof v);
}
template <class T>
T get(const uint8_t* base, size_t off) {
  T v;
  std::memcpy(&v, base + off, sizeof v);
  return v;
}

// ---- the original's side
MSABI bool s_fan(void* W, Vec3* point, Vec3* normal, uint32_t* handle) {
  need(W == c.W);
  call(1, kFan);
  if (!k.fanOk) return false;
  *point = k.point, *normal = k.n2, *handle = k.handle;
  return true;
}
MSABI void s_reqinit(void*, int type) { call(1, kReqInit), val(1, type); }
MSABI void* s_reqactor(void* actor) {
  need(actor == c.actor);
  call(1, kReqActor);
  return c.reqActor;
}
MSABI void s_reqadd(void*, void* p) {
  need(p == c.reqActor);
  call(1, kReqAdd);
}
MSABI void s_reqself(void*, void* actor) {
  need(actor == c.actor);
  call(1, kReqSelf);
}
MSABI void s_reqend(void*) { call(1, kReqEnd); }
int g_rays = 0;
MSABI void* s_ray(void*, void*, const Vec3* from, const Vec3* to, const char*) {
  call(1, kRay), val(1, *from), val(1, *to);
  const bool hit = g_rays++ == 0 ? k.hit1 : k.hit2;
  return hit ? c.res : nullptr;
}
MSABI const Vec3* s_hitpos(void* res, int kk) {
  need(res == c.res && kk == 0);
  call(1, kHitPos);
  return &k.hitPos;
}
MSABI void* s_var(uint8_t* graph70, float* v, uint32_t hash, uint8_t mode) {
  need(graph70 == c.graph + 0x70 && hash == 0x4c4ff823 && mode == 1 && *v == 0.0f);
  call(1, kVar);
  *v = k.var;
  return v;
}
MSABI uint8_t* s_ctor(uint8_t* q) {
  call(1, kCtor);
  std::memset(q, 0, 0x78);
  return q;
}
MSABI void s_set(uint8_t*, const Vec3* point, const Vec3* normal, uint32_t handle) {
  call(1, kSet), val(1, *point), val(1, *normal), val(1, handle);
}
MSABI void s_up(uint8_t*, const Vec3* up) { call(1, kUp), val(1, *up); }
MSABI bool s_request(void* self, const void* cls, const uint8_t* q) {
  need(self == c.requester && cls == reinterpret_cast<const void*>(kBase + kWallRunMove));
  call(1, kRequest), val(1, get<uint32_t>(q, 0x5c)), val(1, get<float>(q, 0x60)), val(1, q[0x68]);
  return k.granted;
}

// ---- the port's side
struct Port final : InnerCornerCalls {
  uint8_t* tm;
  camera::SwingCam* cam;
  bool LaneFan(Vec3* point, Vec3* normal, uint32_t* handle) override {
    call(0, kFan);
    if (!k.fanOk) return false;
    *point = k.point, *normal = k.n2, *handle = k.handle;
    return true;
  }
  double Now() override { return ts::Oracle::get().exe.ref<double>(0xc10e6e0); }
  void RayBegin() override {
    call(0, kReqInit), val(0, 3);
    call(0, kReqActor), call(0, kReqAdd), call(0, kReqSelf);
  }
  int rays = 0;
  bool Ray(const Vec3& from, const Vec3& to, Vec3* pos) override {
    call(0, kRay), val(0, from), val(0, to);
    const bool hit = rays++ == 0 ? k.hit1 : k.hit2;
    if (hit && pos) {
      call(0, kHitPos);
      *pos = k.hitPos;
    }
    return hit;
  }
  void RayEnd() override { call(0, kReqEnd); }
  float WallRunAngle() override {
    call(0, kVar);
    return k.var;
  }
  void CameraCornerReset() override { SwingCamCornerReset(*cam); }
  void SetLast(const Vec3& n, double until) override { put(tm, 0xab4, n), put(tm, 0xac0, until); }
  bool Request(const InnerCornerRequest& q) override {
    call(0, kCtor);
    call(0, kSet), val(0, q.point), val(0, q.normal), val(0, q.handle);
    call(0, kUp), val(0, q.up);
    call(0, kRequest), val(0, q.anim), val(0, q.angle), val(0, uint8_t(1));
    return k.granted;
  }
};

Vec3 hdir(Rng& r) {
  const float a = r.uni(-3.2f, 3.2f);
  return {std::cos(a), 0.0f, std::sin(a)};
}
Vec3 unit(Rng& r) {
  const float a = r.uni(-3.2f, 3.2f), b = r.uni(-1.5f, 1.5f);
  return {std::cos(a) * std::cos(b), std::sin(b), std::sin(a) * std::cos(b)};
}
Vec3 turn(const Vec3& v, float ang) {  // about y
  const float s = std::sin(ang), co = std::cos(ang);
  return {v.x * co + v.z * s, v.y, -v.x * s + v.z * co};
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker chk{"wallrun_innercorner_oracle"};
  Rng r(1);

  const struct {
    uint64_t rva;
    const void* fn;
  } stubs[] = {
      {0xf508f0, (const void*)&s_fan},       {0x2bcdee0, (const void*)&s_reqinit}, {0x2be4170, (const void*)&s_reqactor},
      {0x2bd6cd0, (const void*)&s_reqadd},   {0x2bd6bc0, (const void*)&s_reqself}, {0x2bd6b90, (const void*)&s_reqend},
      {0x2c00720, (const void*)&s_ray},      {0x2bf1a40, (const void*)&s_hitpos}, {0x28d2a10, (const void*)&s_var},
      {0x14204d0, (const void*)&s_ctor},     {0x14140a0, (const void*)&s_set},    {0x14206e0, (const void*)&s_up},
  };
  for (const auto& s : stubs) o.exe.patch_jump(s.rva, s.fn);
  c.reqVt[0x50 / 8] = (const void*)&s_request;
  const void* p = c.reqVt;
  std::memcpy(c.requester, &p, 8);
  auto o_corner = o.fn<MSABI bool (*)(void*, const Vec3*, const Vec3*, float)>(0x1128a70);
  auto o_reset = o.fn<MSABI void (*)(void*)>(0xf74430);
  double& now = o.exe.ref<double>(0xc10e6e0);

  alignas(16) uint8_t tmPort[sizeof c.tm];
  alignas(16) uint8_t camPort[sizeof c.cam];
  int granted = 0, requested = 0, sharp = 0, rays = 0;
  for (int i = 0; i < n; ++i) {
    // The objects: the hero's HeroTransitionManager and caches, random bytes where the function does not look.
    for (auto& b : c.tm) b = uint8_t(r.next());
    for (auto& b : c.cam) b = uint8_t(r.next());
    p = c.actor, put(c.tm, 0x10, p);
    p = c.requester, put(c.tm, 0x50, p);
    p = c.cache, put(c.tm, 0x658, p);
    p = c.W, put(c.cache, 0x290, p);
    p = c.graph, put(c.cache, 0x50, p);
    p = c.cam, put(c.cache, 0x108, p);
    // Exact cases: an axis-aligned wall at whole-metre positions, so the bounds are met exactly.
    const bool exact = r.chance(25);
    const Vec3 hero = exact ? Vec3{float(int(r.next() % 200) - 100), float(int(r.next() % 60)), float(int(r.next() % 200) - 100)}
                            : Vec3{r.uni(-500, 500), r.uni(0, 150), r.uni(-500, 500)};
    Vec3 N = exact ? (r.chance(50) ? Vec3{0, 0, r.chance(50) ? 1.0f : -1.0f} : Vec3{r.chance(50) ? 1.0f : -1.0f, 0, 0})
                   : (r.chance(90) ? hdir(r) : unit(r));
    if (r.chance(3)) N = {pick(r, -1, 1), pick(r, -1, 1), pick(r, -1, 1)};
    const Vec3 T{N.z, 0.0f, -N.x};
    const float side = r.chance(50) ? 1.0f : -1.0f;
    // The new wall turned 60..120 degrees (or any way), the fan's point a step along the wall.
    Vec3 n2 = exact ? turn(N, side * 1.5707964f) : r.chance(80) ? turn(N, side * r.uni(1.0f, 2.1f)) : unit(r);
    if (exact) n2 = {std::round(n2.x), std::round(n2.y), std::round(n2.z)};
    // Exactly on the 0.69 bound against the wall, or straight up (side 0).
    if (exact && r.chance(20)) n2 = {n2.x + N.x * 0.69f, n2.y, n2.z + N.z * 0.69f};
    if (exact && r.chance(10)) n2 = {0.0f, r.chance(50) ? 1.0f : -1.0f, 0.0f};
    if (r.chance(2)) n2 = {pick(r, -1, 1), pick(r, -1, 1), pick(r, -1, 1)};
    const float along = exact ? float(int(r.next() % 17) - 8) * 0.25f : r.uni(-3.0f, 3.0f);
    k.point = {hero.x + T.x * along * side + n2.x * r.uni(0, 1), hero.y + r.uni(-2, 3), hero.z + T.z * along * side};
    if (exact) k.point = {hero.x + T.x * along, hero.y + 1.0f, hero.z + T.z * along};
    if (r.chance(1)) k.point = {pick(r, -500, 500), pick(r, 0, 150), pick(r, -500, 500)};
    k.n2 = n2;
    k.fanOk = r.chance(90);
    k.handle = uint32_t(r.next());
    put(c.tm, 0x710, r.chance(2) ? Vec3{pick(r, -500, 500), pick(r, 0, 150), pick(r, -500, 500)} : hero);
    Vec3 C = r.chance(40) ? Vec3{-N.x, -N.y, -N.z} : r.chance(50) ? Vec3{T.x * side, 0, T.z * side} : unit(r);
    if (exact) {
      const float m = r.chance(20) ? -1.0f : float(int(r.next() % 5) - 2) * 0.25f;
      C = {N.x * m, 0.0f, N.z * m};
    }
    if (r.chance(5)) C = {pick(r, -1, 1), pick(r, -1, 1), pick(r, -1, 1)};
    if (r.chance(4)) C.y = ext(r);
    put(c.tm, 0x76c, C);
    Vec3 V = r.chance(40) ? Vec3{T.x * side, r.uni(-0.3f, 0.9f), T.z * side} : r.chance(50) ? Vec3{0, 1, 0} : unit(r);
    if (exact && r.chance(50)) V = {T.x * side, 0.75f, T.z * side};
    if (r.chance(2)) V = {pick(r, -1, 1), pick(r, -1, 1), pick(r, -1, 1)};
    if (r.chance(3)) V.y = ext(r);
    Vec3 last = r.chance(30) ? n2 : unit(r);
    if (exact && r.chance(30)) last = {n2.x * 0.85f, n2.y * 0.85f, n2.z * 0.85f};  // the 0.85 bound exactly
    put(c.tm, 0xab4, last);
    now = r.chance(5) ? double(ext(r)) : double(r.uni(0, 1000));
    put(c.tm, 0xac0, r.chance(30) ? now + 0.3 : r.chance(50) ? now - 0.3 : r.chance(50) ? now : double(pick(r, 0, 1000)));
    float runDist = exact && r.chance(30) ? 12.0f : r.chance(50) ? r.uni(0, 12) : r.uni(12, 40);
    if (r.chance(2)) runDist = ext(r);
    // The rays: 16 m out along the normal from 1 m above the hero; a hit at whole metres with an axis wall.
    k.hit1 = r.chance(50);
    k.hit2 = r.chance(50);
    const float t = exact ? float(int(r.next() % 17)) : r.uni(0, 16);
    k.hitPos = {hero.x + N.x * t, hero.y + 1.0f + N.y * t, hero.z + N.z * t};
    if (r.chance(2)) k.hitPos = {pick(r, -500, 500), pick(r, 0, 150), pick(r, -500, 500)};
    k.var = r.chance(80) ? r.uni(0, 1) : r.chance(50) ? float(int(r.next() % 3)) * 0.5f : pick(r, -1, 2);
    k.granted = r.chance(80);

    std::memcpy(tmPort, c.tm, sizeof tmPort);
    std::memcpy(camPort, c.cam, sizeof camPort);
    for (auto& lg : c.log) lg.clear();
    g_rays = 0;
    const bool ro = o_corner(c.tm, &N, &V, runDist);
    Port port;
    port.tm = tmPort;
    port.cam = reinterpret_cast<camera::SwingCam*>(camPort + 0xc98);
    InnerCornerInput in{get<Vec3>(tmPort, 0x710), get<Vec3>(tmPort, 0x76c), get<Vec3>(tmPort, 0xab4),
                        get<double>(tmPort, 0xac0)};
    const bool rp = TransitionWallRunInnerCorner(in, N, V, runDist, port);
    chk.eq_u32(rp, ro, "result", i);
    chk.eq_bytes(c.log[0], c.log[1], "calls", i);
    chk.eq_bytes({tmPort, sizeof tmPort}, {c.tm, sizeof c.tm}, "transition manager", i);
    chk.eq_bytes({camPort, sizeof camPort}, {c.cam, sizeof c.cam}, "swing camera", i);
    granted += ro;
    const bool req = c.log[1].size() >= 13 && get<uint32_t>(c.log[1].data(), c.log[1].size() - 13) == kRequest;
    requested += req;
    sharp += req && get<uint32_t>(c.log[1].data(), c.log[1].size() - 9) == 0x4321ca74;
    rays += g_rays;
  }
  // The camera reset alone on random bytes.
  for (int i = 0; i < n; ++i) {
    for (auto& b : c.cam) b = uint8_t(r.next());
    std::memcpy(camPort, c.cam, sizeof camPort);
    o_reset(c.cam + 0xc98);
    SwingCamCornerReset(*reinterpret_cast<camera::SwingCam*>(camPort + 0xc98));
    chk.eq_bytes({camPort, sizeof camPort}, {c.cam, sizeof c.cam}, "camera reset", i);
  }
  std::fprintf(stderr, "%d cases: %d requests (%d granted), %d sharp, %d rays\n", n, requested, granted, sharp, rays);
  return chk.report();
}
