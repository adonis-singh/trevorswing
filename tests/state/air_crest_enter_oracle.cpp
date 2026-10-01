// Oracle test of the HeroStateJumpOverLedgeLocal OnEnter 0x12f35c0 and HeroStateWallRunTopCrestLocal OnEnter
// 0x1434000 after their JumpOnEnter (port/state/air_crest.cpp OverLedgeEnterTail, TopCrestEnterTail): the
// originals from Spider-Man2.exe with Mat4_Inverse and 0x12f4610 running for real and JumpOnEnter 0x12e82d0,
// LedgeRef_Build 0xfa5300, 0x34d2e50, 0x28a8970, 0x1061090 and 0x12f4be0 patched to logging stubs, against the port
// with OverLedgeEnterCalls logging the same way, on random drivers, transition data, ledges and platform
// transforms. Compares the driver (0x4f8 bytes), HeroCameraManager +0x14c..+0x158 and the call logs. Needs the game
// files. Usage: state_air_crest_enter_oracle <recordings> <test set> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_air_crest.h"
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
float pick(Rng& r, float lo, float hi) { return r.chance(3) ? ext(r) : r.uni(lo, hi); }
Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }

enum Call : uint32_t { kJumpEnter, kLedge, kHandle, kPlatform, kHold, kTopCrest, kHint };

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t drv[0x500] = {}, cache[0x200] = {}, cam[0x400] = {};
  LedgeRef ref{};
  uint32_t platform = 0;
  int platKind = 0;  // 0 no entity, 1 entity without a transform, 2 transform
  const EntityTransform* xfp = nullptr;
  EntityTransform xf{};
  const void* data = nullptr;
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

// The original's side.
MSABI void s_jump_enter(void* drv, const void* data) {
  need(drv == c.drv && data == c.data);
  call(1, kJumpEnter);
}
MSABI void* s_ledge(void* out, uint64_t handle, float t, uint64_t flag, uint64_t a5) {
  call(1, kLedge), val(1, handle), val(1, t), val(1, uint8_t(flag)), val(1, a5);
  std::memcpy(out, &c.ref, sizeof c.ref);
  return out;
}
MSABI const uint32_t* s_handle(const uint64_t* handle, uint32_t* out) {
  call(1, kHandle), val(1, *handle);
  *out = c.platform;
  return out;
}
MSABI const EntityTransform* const* s_platform(const uint32_t* h) {
  static const EntityTransform* none = nullptr;
  need(h == reinterpret_cast<const uint32_t*>(c.drv + 0x3a0));
  call(1, kPlatform), val(1, *h);
  return c.platKind == 0 ? nullptr : c.platKind == 1 ? &none : &c.xfp;
}
MSABI void s_hold(void* cam, uint64_t a2, const float* v, uint64_t a4) {
  need(cam == c.cam);
  call(1, kHold), val(1, a2), put_bytes(1, v, 16), val(1, a4);
}
MSABI void s_topcrest(void* drv) {
  need(drv == c.drv);
  call(1, kTopCrest);
}

struct Port final : OverLedgeEnterCalls {
  uint8_t cam[13];
  LedgeRef BuildLedgeRef(const uint8_t (&handle)[8], float t, bool flag) override {
    uint64_t h;
    std::memcpy(&h, handle, 8);
    call(0, kLedge), val(0, h), val(0, t), val(0, uint8_t(flag)), val(0, uint64_t(0));
    return c.ref;
  }
  uint32_t ResolveHandle(const uint8_t (&handle)[8]) override {
    uint64_t h;
    std::memcpy(&h, handle, 8);
    call(0, kHandle), val(0, h);
    return c.platform;
  }
  const EntityTransform* PlatformTransform(uint32_t platform) override {
    call(0, kPlatform), val(0, platform);
    return c.platKind == 2 ? &c.xf : nullptr;
  }
  void CameraHold() override {
    call(0, kHold), val(0, uint64_t(0)), put_bytes(0, c.cam + 0x1f0, 16), val(0, uint64_t(0x18));
  }
  void CameraTopCrest() override { call(0, kTopCrest); }
  void CameraHintSet(const Vec3& v) override {
    std::memcpy(cam, &v, 12);
    cam[12] = 1;
  }
};

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_air_crest_enter_oracle"};
  Rng r(1);

  o.exe.patch_jump(0x12e82d0, (const void*)&s_jump_enter);
  o.exe.patch_jump(0xfa5300, (const void*)&s_ledge);
  o.exe.patch_jump(0x34d2e50, (const void*)&s_handle);
  o.exe.patch_jump(0x28a8970, (const void*)&s_platform);
  o.exe.patch_jump(0x1061090, (const void*)&s_hold);
  o.exe.patch_jump(0x12f4be0, (const void*)&s_topcrest);
  c.xfp = &c.xf;
  // The identity .data 0xa019980 is filled in by a static initializer; the image has only its first float.
  o.exe.ref<Mat4>(0xa019980) = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  auto o_overledge = o.fn<MSABI void (*)(void*, const void*)>(0x12f35c0);
  auto o_topcrest = o.fn<MSABI void (*)(void*, const void*)>(0x1434000);

  int n_top = 0, n_plat = 0, n_hint = 0, n_cam = 0;
  alignas(16) uint8_t start[0x4f8], want[0x4f8], camStart[16], camWant[16];
  for (int i = 0; i < n; ++i) {
    for (size_t b = 0; b < 0x4f8; b++) c.drv[b] = uint8_t(r.next());
    put<uint64_t>(c.drv + 0x128, uint64_t(c.cache));
    put<uint64_t>(c.cache + 0x108, uint64_t(c.cam));
    for (size_t b = 0x14c; b < 0x230; b++) c.cam[b] = uint8_t(r.next());
    FallDriver& s = *reinterpret_cast<FallDriver*>(c.drv);
    OverLedgeTail& t = *reinterpret_cast<OverLedgeTail*>(c.drv + 0x3a0);
    TopCrestTail& tc = *reinterpret_cast<TopCrestTail*>(c.drv + 0x498);
    s.hspeed = pick(r, 0, 40);
    t.camHint = uint8_t(r.chance(50) ? 0 : r.next());

    OverLedgeData d;
    for (size_t b = 0; b < sizeof d; b++) reinterpret_cast<uint8_t*>(&d)[b] = uint8_t(r.next());
    if (r.chance(60)) d.anim = 0xbbf6fd08;
    d.flag = uint8_t(r.chance(50) ? 0 : r.next());
    d.launch = uint8_t(r.chance(50) ? 0 : r.next());
    d.faa = uint8_t(r.chance(50) ? 0 : r.next());
    d.t = pick(r, 0, 1);
    d.height = pick(r, -1, 3);
    c.data = &d;

    for (size_t b = 0; b < sizeof c.ref; b++) reinterpret_cast<uint8_t*>(&c.ref)[b] = uint8_t(r.next());
    c.ref.point = {pick(r, -2000, 2000), pick(r, -50, 400), pick(r, -2000, 2000)};
    c.ref.normal = r.chance(3) ? Vec3{ext(r), ext(r), ext(r)} : unit(r);
    c.platform = uint32_t(r.next());
    c.platKind = r.chance(40) ? 0 : r.chance(15) ? 1 : 2;
    for (size_t b = 0; b < sizeof c.xf; b++) reinterpret_cast<uint8_t*>(&c.xf)[b] = uint8_t(r.next());
    {
      const float a = r.uni(-3.2f, 3.2f), ca = std::cos(a), sa = std::sin(a);
      const Vec3 sc = {r.chance(5) ? ext(r) : r.uni(0.2f, 3), r.chance(5) ? ext(r) : r.uni(0.2f, 3),
                       r.chance(5) ? ext(r) : r.uni(0.2f, 3)};
      c.xf.scale = r.chance(30) ? Vec3{1, 1, 1} : sc;
      c.xf.m.r[0] = {ca * c.xf.scale.x, 0, -sa * c.xf.scale.x, r.chance(70) ? 0.0f : r.uni(-1, 1)};
      c.xf.m.r[1] = {0, c.xf.scale.y, 0, r.chance(70) ? 0.0f : r.uni(-1, 1)};
      c.xf.m.r[2] = {sa * c.xf.scale.z, 0, ca * c.xf.scale.z, r.chance(70) ? 0.0f : r.uni(-1, 1)};
      c.xf.m.r[3] = {pick(r, -2000, 2000), pick(r, -50, 400), pick(r, -2000, 2000), r.chance(80) ? 1.0f : r.uni(-1, 2)};
      if (r.chance(5)) c.xf.m.r[r.next() % 4] = {ext(r), ext(r), ext(r), ext(r)};
    }
    const bool top = r.chance(50);

    std::memcpy(start, c.drv, sizeof start);
    std::memcpy(camStart, c.cam + 0x14c, 16);
    for (int who = 0; who < 2; ++who) c.log[who].clear();
    (top ? o_topcrest : o_overledge)(c.drv, &d);
    std::memcpy(want, c.drv, sizeof want);
    std::memcpy(camWant, c.cam + 0x14c, 16);
    std::memcpy(c.drv, start, sizeof start);
    std::memcpy(c.cam + 0x14c, camStart, 16);

    Port port;
    std::memcpy(port.cam, camStart, 13);
    call(0, kJumpEnter);
    OverLedgeEnterTail(s, t, d, port);
    if (top) TopCrestEnterTail(t, tc);
    std::memcpy(c.cam + 0x14c, port.cam, 13);
    k.eq_bytes({c.drv, 0x4f8}, {want, 0x4f8}, top ? "0x1434000 driver" : "0x12f35c0 driver", i);
    k.eq_bytes({c.cam + 0x14c, 16}, {camWant, 16}, "HeroCameraManager +0x14c", i);
    k.eq_bytes(c.log[0], c.log[1], "calls", i);

    n_top += top;
    n_plat += c.platKind == 2;
    n_hint += reinterpret_cast<const OverLedgeTail*>(start + 0x3a0)->camHint == 0;
    n_cam += d.faa != 0;
  }
  std::fprintf(stderr, "OnEnter: %d cases, %d TopCrest, %d with a platform transform, %d camera hints, %d camera "
               "requests\n", n, n_top, n_plat, n_hint, n_cam);
  return k.report();
}
