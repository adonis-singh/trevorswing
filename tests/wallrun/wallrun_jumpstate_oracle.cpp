// Oracle test of HeroStateWallRunJumpLocal (port/wallrun/jumpstate.cpp): the original functions from
// Spider-Man2.exe with their engine calls patched to stubs, and the port, on random driver states. Compares the
// whole 0x218-byte driver, the outputs and the call logs.
//   0x141ba30 motion (0x119f3f0 remote, 0x107dd60 config, 0x29ba760 position stubbed)
//   0x141b5f0 vf19 (0x14142d0 and Mat4_Inverse real, 0x28a8970 entity stubbed)
// Needs the game files. Usage: wallrun_jumpstate_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <span>
#include <vector>

#include "msm2/wallrun_jumpstate.h"
#include "oracle.h"
#include "recording.h"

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

// NaNs with random payloads and signs, so operand order shows in which one survives.
float nan(Rng& r) { return FloatFromBits(0x7fc00000u | uint32_t(r.next() & 0x803fffffu)); }
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY};
  const uint64_t i = r.next() % 10;
  return i == 9 ? nan(r) : k[i];
}
Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }
Vec3 ext3(Rng& r, Vec3 v) {
  if (r.chance(3)) return {ext(r), ext(r), ext(r)};
  if (r.chance(2)) (&v.x)[r.next() % 3] = nan(r);
  return v;
}
float maybe(Rng& r, float v) { return r.chance(3) ? ext(r) : v; }

Vec3 cross(const Vec3& a, const Vec3& b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
Mat4 rot(Rng& r) {
  const Vec3 a = unit(r), t = unit(r);
  const Vec3 b = Norm(cross(t, a)), c = cross(a, b);
  return {{{a.x, a.y, a.z, 0}, {b.x, b.y, b.z, 0}, {c.x, c.y, c.z, 0},
           {r.uni(-200, 200), r.uni(-20, 100), r.uni(-200, 200), 1}}};
}

// The 1e-15 thresholds of 0x141ba30: a gravity direction (u, w, 0) with u*u + w*w == 1e-15, and with the
// direction kN a velocity (x, 0, 0) whose clamp vector (proj / n2) * kN has squared length 1e-15.
constexpr Vec3 kN = {2.0f / 3.0f, 2.0f / 3.0f, 1.0f / 3.0f};
struct Boundary {
  float u = 2.5e-8f, w = 0, x = 0;
};
Boundary find_boundary() {
  const float t = FloatFromBits(0x26901d7d);
  auto at = [](float f, int64_t d) { return FloatFromBits(uint32_t(int64_t(__builtin_bit_cast(uint32_t, f)) + d)); };
  Boundary b;
  for (int64_t d = -20000; d <= 20000 && !b.w; ++d) {
    const float w = at(1.9364917e-8f, d);
    if ((b.u * b.u + w * w) + 0.0f * 0.0f == t) b.w = w;
  }
  const float n2 = (kN.x * kN.x + kN.y * kN.y) + kN.z * kN.z;
  float q = 0;
  for (int64_t d = -1000000; d <= 1000000 && !q; ++d) {
    const float s = at(3.1622776e-8f, d), ax = s * kN.x, ay = s * kN.y, az = s * kN.z;
    if ((ay * ay + ax * ax) + az * az == t) q = s;
  }
  for (int64_t d = -1000000; d <= 1000000 && q && !b.x; ++d) {
    const float x = at(q * n2 / kN.x, d);
    if (((x * kN.x + 0.0f * kN.y) + kN.z * 0.0f) / n2 == q) b.x = x;
  }
  if (!b.w || !b.x) std::abort();
  return b;
}

enum Call : uint32_t { kRemote, kConfig, kPosition, kEntity };

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t cache[0x100] = {}, cfg[0x100] = {}, ent[0x10] = {};
  alignas(16) WallRunJumpRemote remote{};
  alignas(16) float xform[0x20] = {};
  Vec3 pos{};
  bool entity = false, has_xform = false;
  const void* self = nullptr;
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
template <class T>
std::span<const uint8_t> bytes(const T& v) {
  return {reinterpret_cast<const uint8_t*>(&v), sizeof v};
}
void need(bool ok) {
  if (!ok) std::abort();
}

struct Port final : WallRunJumpLocalCalls {
  const WallRunJumpRemote& Remote() override {
    call(0, kRemote);
    return c.remote;
  }
  Vec3 Position() override {
    call(0, kPosition);
    return c.pos;
  }
  bool WallTransform(uint32_t handle, Mat4* m, Vec3* s) override {
    call(0, kEntity), val(0, handle);
    if (!c.entity || !c.has_xform) return false;
    std::memcpy(m, c.xform, sizeof *m);
    std::memcpy(s, c.xform + 0x1c, sizeof *s);
    return true;
  }
};

MSABI const void* s_remote(const void* self) {
  need(self == c.self);
  call(1, kRemote);
  return &c.remote;
}
MSABI const void* s_config(const void* owner) {
  need(owner == c.cfg);
  return c.cfg;
}
MSABI const Vec3* s_position(const void* self) {
  need(self == c.self);
  call(1, kPosition);
  return &c.pos;
}
MSABI void* s_entity(const uint32_t* h) {
  call(1, kEntity), val(1, *h);
  return c.entity ? c.ent : nullptr;
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_jumpstate_oracle"};
  Rng r(1);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x119f3f0, (const void*)&s_remote},
      {0x107dd60, (const void*)&s_config},
      {0x29ba760, (const void*)&s_position},
      {0x28a8970, (const void*)&s_entity},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  // The identity 0x14a019980 is filled at game start.
  const Mat4 ident = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  std::memcpy(&o.exe.ref<float>(0xa019980), &ident, sizeof ident);
  const uint64_t cfg_ptr = uint64_t(c.cfg);
  std::memcpy(c.cache + 0x80, &cfg_ptr, 8);
  auto o_motion = o.fn<MSABI float* (*)(void*, float*, float)>(0x141ba30);
  auto o_frame = o.fn<MSABI void (*)(void*)>(0x141b5f0);

  const Boundary bnd = find_boundary();
  int n_landing = 0, n_clamped = 0, n_switch = 0;
  for (int i = 0; i < n; ++i) {
    alignas(16) WallRunJumpLocal d;
    for (auto& b : reinterpret_cast<uint8_t(&)[sizeof d]>(d)) b = uint8_t(r.next());
    d.cache = uint64_t(c.cache);
    d.wall_handle = uint32_t(r.next());
    d.to_world = rot(r);
    d.to_local = r.chance(80) ? Inverse(d.to_world) : rot(r);
    d.f1d8 = uint32_t(r.next());
    const Vec3 n_w = ext3(r, unit(r));
    d.grav_dir = n_w;
    d.l_grav_dir = ext3(r, unit(r));
    d.vel = ext3(r, unit(r) * r.uni(0, 30));
    d.l_vel = ext3(r, unit(r) * r.uni(0, 30));
    d.grav = maybe(r, r.uni(0, 60));
    d.grav_down = maybe(r, r.uni(0, 60));
    d.fall_time = r.uni(0, 1);

    c.remote = {};
    c.remote.landed = uint8_t(r.chance(70) ? 1 + r.next() % 255 : 0);
    c.pos = ext3(r, {r.uni(-200, 200), r.uni(-20, 100), r.uni(-200, 200)});
    // The landing plane near the actor along the gravity direction, so the clamp happens.
    const float back = r.chance(10) ? 0.0f : r.uni(-0.5f, 1.0f);
    c.remote.land_point = ext3(r, {c.pos.x + n_w.x * back + r.uni(-3, 3), c.pos.y + n_w.y * back,
                                   c.pos.z + n_w.z * back + r.uni(-3, 3)});
    c.remote.land_time = r.uni(0, 2);
    float dt = r.chance(3) ? ext(r) : r.uni(0, 0.1f);
    if (const int kind = r.chance(8) ? 1 + int(r.next() % 2) : 0) {
      const Vec3 n = kind == 1 ? Vec3{bnd.u, bnd.w, 0} : kN;
      d.grav_dir = n;
      d.vel = kind == 1 ? Vec3{1, 0, 0} : Vec3{bnd.x, 0, 0};
      d.grav = d.grav_down = 0;
      dt = 1;
      c.remote.landed = 1;
      c.pos = {r.uni(-2, 2), r.uni(-2, 2), r.uni(-2, 2)};
      c.remote.land_point = kind == 1 ? c.pos - Vec3{1000, 0, 0} : c.pos - n;
    }
    c.self = &d;

    // 0x141ba30.
    {
      WallRunJumpLocal a = d, b = d;
      c.self = &a;
      Vec3 oa{-7, -7, -7};
      for (int who = 0; who < 2; ++who) c.log[who].clear();
      o_motion(&a, &oa.x, dt);
      static Port port;
      c.self = &b;
      const Vec3 ob = JumpMotion(b, dt, port);
      k.eq_bytes(bytes(b), bytes(a), "0x141ba30 driver", i);
      k.eq_bytes(bytes(ob), bytes(oa), "0x141ba30 out", i);
      k.eq_bytes(c.log[0], c.log[1], "0x141ba30 calls", i);
      n_switch += a.grav == d.grav_down && d.grav != d.grav_down;
      n_landing += c.log[1].size() > 4;
      const float ux = (a.vel.x + d.vel.x) * 0.5f * dt, uy = (d.vel.y + a.vel.y) * 0.5f * dt;
      n_clamped += c.log[1].size() > 4 && (oa.x != ux || oa.y != uy);
    }

    // 0x141b5f0.
    {
      c.entity = r.chance(80);
      c.has_xform = r.chance(90);
      const Mat4 m = rot(r);
      std::memcpy(c.xform, &m, sizeof m);
      for (int j = 0; j < 3; ++j) c.xform[0x1c + j] = r.chance(5) ? ext(r) : r.uni(0.2f, 3.0f);
      const uint64_t xp = c.has_xform ? uint64_t(c.xform) : 0;
      std::memcpy(c.ent, &xp, 8);
      WallRunJumpLocal a = d, b = d;
      for (int who = 0; who < 2; ++who) c.log[who].clear();
      o_frame(&a);
      static Port port;
      JumpFrame(b, port);
      k.eq_bytes(bytes(b), bytes(a), "0x141b5f0 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x141b5f0 calls", i);
    }
  }
  std::fprintf(stderr, "0x141ba30: %d gravity switches, %d landing checks, %d clamped\n", n_switch, n_landing,
               n_clamped);
  return k.report();
}
