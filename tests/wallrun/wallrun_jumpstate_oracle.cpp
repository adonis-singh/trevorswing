// Oracle test of HeroStateWallRunJumpLocal (port/wallrun/jumpstate.cpp): the original functions from
// Spider-Man2.exe with their engine calls patched to stubs, and the port, on random driver states. Compares the
// whole 0x218-byte driver, the outputs and the call logs.
//   0x141ba30 motion (0x119f3f0 remote, 0x107dd60 config, 0x29ba760 position stubbed)
//   0x141b5f0 vf19 (0x14142d0 and Mat4_Inverse real, 0x28a8970 entity stubbed)
//   0x141b0d0 CheckTransitions (0x141bf00, the driver's vf22 0x1414610 and the request ctor 0x14204d0 real;
//     components, position, 0x3673dc0, the mover velocity, 0x2c82a80, Fall and the request calls stubbed)
//   0x1414610 directly, with no options or random ones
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

enum Call : uint32_t { kRemote, kConfig, kPosition, kEntity, kRemoteComp, kPhase, kFall, kMoverVel, kTimeScale, kRequest };

struct Ctx {
  std::vector<uint8_t> log[2];
  alignas(16) uint8_t cache[0x300] = {}, cfg[0x100] = {}, ent[0x10] = {};
  alignas(16) WallRunJumpRemote remote{}, remote_c{};
  alignas(16) float xform[0x20] = {};
  Vec3 pos{};
  bool entity = false, has_xform = false;
  const void* self = nullptr;
  const uint8_t* base = nullptr;
  // CheckTransitions.
  alignas(16) uint8_t actor[0x90] = {}, tm[0xb20] = {}, mover[0x10] = {};
  alignas(16) Mat4 actor_m{};
  alignas(16) WallRunProbe probe{};
  const void* tm_vt[0x20] = {};
  const void* mover_vt[0x20] = {};
  const void* drv_vt[0x20] = {};
  Vec3 mvel{};
  float ts = 1;
  bool phase = false, fall = false, req_ok = false, has_actor_m = false;
  struct {
    Vec3 point, normal, vel;
    uint32_t handle;
  } pend{};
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

template <class T>
T get(const uint8_t* at) {
  T v;
  std::memcpy(&v, at, sizeof v);
  return v;
}

void log_request(int who, const Vec3& point, const Vec3& normal, uint32_t handle, const Vec3& vel, float speed,
                 float min_speed, uint32_t anim, float f1f8, float timer, const uint8_t* b6x) {
  call(who, kRequest), val(who, point), val(who, normal), val(who, handle), val(who, vel), val(who, speed);
  val(who, min_speed), val(who, anim), val(who, f1f8), val(who, timer);
  put_bytes(who, b6x, 0x9);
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
  const WallRunJumpRemote& RemoteComponent() override {
    call(0, kRemoteComp);
    return c.remote_c;
  }
  const Mat4* ActorMatrix() override { return c.has_actor_m ? &c.actor_m : nullptr; }
  Vec3 MoverVelocity() override {
    call(0, kMoverVel), val(0, 0u);
    return c.mvel;
  }
  float TimeScale() override {
    call(0, kTimeScale);
    return c.ts;
  }
  bool InPhase() override {
    call(0, kPhase);
    return c.phase;
  }
  bool Fall() override {
    call(0, kFall), val(0, Vec3{0, 0, 0}), val(0, uint8_t(1)), val(0, 0u);
    return c.fall;
  }
  bool RequestWallRun(const WallRunReentry& q) override {
    // +0x68..+0x70 with the ctor's zeros at +0x6b, +0x6d and +0x70.
    const uint8_t b[9] = {q.anim_start, q.anim_keep_clip, q.f6a, 0, q.f6c, 0, q.f2f2, q.flatten, 0};
    log_request(0, q.point, q.normal, q.handle, q.vel_dir, q.speed, q.min_speed, q.anim_override, 1e30f, q.timer238,
                b);
    return c.req_ok;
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
MSABI const void* s_comp(const uint8_t* at, const uint8_t* cls) {
  need(at == c.actor + (get<uint16_t>(c.actor + 0x88) ? 0x80 : 0x58));
  need(cls == c.base + 0xb25e260);
  call(1, kRemoteComp);
  return &c.remote_c;
}
MSABI bool s_phase(const void* self, uint32_t a) {
  need(self == c.self && a == 0);
  call(1, kPhase);
  return c.phase;
}
MSABI bool s_fall(const void* tm, const Vec3* v, uint8_t a, uint32_t b) {
  need(tm == c.tm);
  call(1, kFall), val(1, *v), val(1, a), val(1, b);
  return c.fall;
}
MSABI Vec3* s_mvel(const void* m, Vec3* out, uint32_t flag) {
  need(m == c.mover);
  call(1, kMoverVel), val(1, flag);
  *out = c.mvel;
  return out;
}
MSABI float s_ts(const uint8_t* p) {
  need(p == c.base + 0xc0b28b0);
  call(1, kTimeScale);
  return c.ts;
}
MSABI void* s_setpn(void* q, const Vec3* p, const Vec3* n, uint32_t h) {
  c.pend.point = *p, c.pend.normal = *n, c.pend.handle = h;
  return q;
}
MSABI void s_setvel(void*, const Vec3* v) { c.pend.vel = *v; }
MSABI bool s_request(const void* self, const uint8_t* cls, const uint8_t* q) {
  need(self == c.self && cls == c.base + 0xb25edc0);
  log_request(1, c.pend.point, c.pend.normal, c.pend.handle, c.pend.vel, get<float>(q + 0x54), get<float>(q + 0x58),
              get<uint32_t>(q + 0x5c), get<float>(q + 0x60), get<float>(q + 0x64), q + 0x68);
  return c.req_ok;
}

WallRunReentryOptions random_options(Rng& r) {
  WallRunReentryOptions o;
  o.anim = r.chance(50) ? 0 : uint32_t(r.next());
  o.speed = r.chance(30) ? -1.0f : maybe(r, r.uni(0, 20));
  o.min_speed = r.chance(30) ? -1.0f : maybe(r, r.uni(0, 20));
  o.f10 = r.chance(20) ? 0.7f : maybe(r, r.uni(0, 1.4f));
  o.dir = r.chance(40) ? Vec3{0, 0, 0} : r.chance(10) ? Vec3{nan(r), 0, -0.0f} : ext3(r, unit(r));
  if (r.chance(10)) o.dir.y = 0.7f;
  o.keep_clip = uint8_t(r.chance(50) ? 0 : r.next());
  o.f25 = uint8_t(r.next());
  o.use_dir = uint8_t(r.chance(50) ? 0 : r.next());
  o.f2f2 = uint8_t(r.next());
  o.flatten = uint8_t(r.next());
  o.alt_anim = uint8_t(r.chance(50) ? 0 : r.next());
  return o;
}

// Probe, transition manager, actor and mover for 0x141b0d0 / 0x1414610.
void random_world(Rng& r, WallRunJumpLocal& d, WallRunReentryTm& tm, const Boundary& bnd) {
  WallRunProbe& W = c.probe;
  W.valid = uint8_t(r.chance(80) ? 1 + r.next() % 255 : 0);
  W.wall_handle = uint32_t(r.next());
  W.normal = ext3(r, Norm({r.uni(-1, 1), r.uni(-0.3f, 0.3f), r.uni(-1, 1)}));
  if (r.chance(3)) W.normal = W.normal * 1e-8f;
  W.point = ext3(r, {r.uni(-50, 50), r.uni(-5, 50), r.uni(-50, 50)});
  W.has_top = uint8_t(r.chance(50) ? 0 : r.next());
  W.top_gap = r.chance(10) ? 2.3f : maybe(r, r.uni(0, 5));
  c.has_actor_m = r.chance(90);
  c.actor_m = rot(r);
  c.actor_m.r[3] = {W.point.x + r.uni(-2, 2), W.point.y + r.uni(-2, 2), W.point.z + r.uni(-2, 2), 1};
  const uint64_t mp = c.has_actor_m ? uint64_t(&c.actor_m) : 0;
  std::memcpy(c.actor, &mp, 8);
  const uint16_t sel = r.chance(50) ? 0 : uint16_t(r.next());
  std::memcpy(c.actor + 0x88, &sel, 2);
  c.mvel = ext3(r, unit(r) * r.uni(0, 25));
  if (r.chance(5)) c.mvel = W.normal * r.uni(-5, 5);
  if (r.chance(5)) c.mvel = {0, r.uni(-5, 5), 0};
  c.ts = r.chance(50) ? 1.0f : maybe(r, r.uni(0.2f, 3));
  c.phase = r.chance(60), c.fall = r.chance(60), c.req_ok = r.chance(60);
  tm.dir = ext3(r, unit(r));
  if (r.chance(10)) tm.dir.y = 0.7f;
  tm.time = r.chance(40) ? r.uni(0, 1) : r.chance(50) ? 0.0f : maybe(r, -r.uni(0, 1));
  std::memcpy(c.tm + 0xb04, &tm.dir, 12);
  std::memcpy(c.tm + 0xb10, &tm.time, 4);
  c.remote_c = {};
  const Vec3 n = d.grav_dir;
  const float back = r.chance(10) ? 0.2f : r.uni(-0.5f, 1.0f);
  c.remote_c.land_point = ext3(r, {c.pos.x + n.x * back, c.pos.y + n.y * back, c.pos.z + n.z * back});
  c.remote_c.land_time = r.chance(10) ? 0.03f : maybe(r, r.uni(0, 0.1f));
  d.fall_time = r.chance(10) ? 0.12f : maybe(r, r.uni(0, 0.3f));
  // Landed on a valid wall at the 1e-15 thresholds of 0x141b0d0: the wall normal's squared length, or the
  // mover velocity along the wall's.
  if (const int kind = r.chance(6) ? 1 + int(r.next() % 2) : 0) {
    d.grav_dir = unit(r);
    d.vel = d.grav_dir;
    c.remote_c.land_time = 0.0f;
    W.valid = 1;
    if (kind == 1) {
      W.normal = {bnd.u, bnd.w, 0};
    } else {
      W.normal = {0, 0, 1};
      c.mvel = {bnd.u, bnd.w, 0};
    }
  }
  d.actor = uint64_t(c.actor);
  d.tm = uint64_t(c.tm);
  const uint64_t vt = uint64_t(c.drv_vt);
  std::memcpy(reinterpret_cast<uint8_t*>(&d), &vt, 8);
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
      {0x29bd860, (const void*)&s_comp},
      {0x29bea20, (const void*)&s_comp},
      {0x3673dc0, (const void*)&s_phase},
      {0x2c82a80, (const void*)&s_ts},
      {0x14140a0, (const void*)&s_setpn},
      {0x14206e0, (const void*)&s_setvel},
      {0x119fac0, (const void*)&s_request},
  };
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);
  c.tm_vt[0xb0 / 8] = (const void*)&s_fall;
  c.mover_vt[0x80 / 8] = (const void*)&s_mvel;
  c.drv_vt[0xb0 / 8] = c.base + 0x1414610;
  const uint64_t tm_vt = uint64_t(c.tm_vt), mover_vt = uint64_t(c.mover_vt), mover_p = uint64_t(c.mover),
                 probe_p = uint64_t(&c.probe);
  std::memcpy(c.tm, &tm_vt, 8);
  std::memcpy(c.mover, &mover_vt, 8);
  std::memcpy(c.cache + 0xf8, &mover_p, 8);
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  // The identity 0x14a019980 is filled at game start.
  const Mat4 ident = {{{1, 0, 0, 0}, {0, 1, 0, 0}, {0, 0, 1, 0}, {0, 0, 0, 1}}};
  std::memcpy(&o.exe.ref<float>(0xa019980), &ident, sizeof ident);
  const uint64_t cfg_ptr = uint64_t(c.cfg);
  std::memcpy(c.cache + 0x80, &cfg_ptr, 8);
  std::memcpy(c.cache + 0x290, &probe_p, 8);
  auto o_motion = o.fn<MSABI float* (*)(void*, float*, float)>(0x141ba30);
  auto o_frame = o.fn<MSABI void (*)(void*)>(0x141b5f0);
  auto o_ct = o.fn<MSABI bool (*)(void*)>(0x141b0d0);
  auto o_reenter =
      o.fn<MSABI bool (*)(void*, const Vec3*, const Vec3*, uint32_t, const Vec3*, const WallRunReentryOptions*)>(
          0x1414610);

  const Boundary bnd = find_boundary();
  int n_landing = 0, n_clamped = 0, n_switch = 0, n_ct = 0, n_ct_req = 0, n_ct_fall = 0, n_re = 0, n_re_req = 0;
  auto has_call = [](Call k) {
    for (size_t j = 0; j + 4 <= c.log[1].size(); ++j)
      if (get<uint32_t>(&c.log[1][j]) == k) return true;
    return false;
  };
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

    // 0x141b0d0.
    {
      WallRunReentryTm tm;
      random_world(r, d, tm, bnd);
      WallRunJumpLocal a = d, b = d;
      for (int who = 0; who < 2; ++who) c.log[who].clear();
      c.self = &a;
      const bool ra = o_ct(&a);
      c.self = &b;
      static Port port;
      const bool rb = JumpCheckTransitions(b, c.probe, tm, port);
      k.eq_u32(rb, ra, "0x141b0d0 result", i);
      k.eq_bytes(bytes(b), bytes(a), "0x141b0d0 driver", i);
      k.eq_bytes(c.log[0], c.log[1], "0x141b0d0 calls", i);
      n_ct += ra;
      n_ct_req += has_call(kRequest);
      n_ct_fall += has_call(kFall);
    }

    // 0x1414610.
    {
      WallRunReentryTm tm;
      random_world(r, d, tm, bnd);
      const WallRunReentryOptions op = random_options(r);
      const WallRunReentryOptions* opts = r.chance(15) ? nullptr : &op;
      const Vec3 point = ext3(r, {r.uni(-50, 50), r.uni(-5, 50), r.uni(-50, 50)});
      const Vec3 normal = ext3(r, Norm({r.uni(-1, 1), r.uni(-0.3f, 0.3f), r.uni(-1, 1)}));
      const uint32_t h = uint32_t(r.next());
      Vec3 fwd = ext3(r, unit(r));
      static const float kD[] = {0.5f, -0.5f, -0.7f, 0.49999997f, -0.50000006f, -0.70000005f};
      Vec3 nrm = normal;
      if (r.chance(10)) nrm = {0, 0, 1}, fwd = {0, 0, kD[r.next() % 6]};
      for (int who = 0; who < 2; ++who) c.log[who].clear();
      c.self = &d;
      const bool ra = o_reenter(&d, &point, &nrm, h, &fwd, opts);
      static Port port;
      const bool rb = ReEnter(point, nrm, h, fwd, opts, c.probe, tm, port);
      k.eq_u32(rb, ra, "0x1414610 result", i);
      k.eq_bytes(c.log[0], c.log[1], "0x1414610 calls", i);
      n_re += ra;
      n_re_req += has_call(kRequest);
    }
  }
  std::fprintf(stderr, "0x141ba30: %d gravity switches, %d landing checks, %d clamped\n", n_switch, n_landing,
               n_clamped);
  std::fprintf(stderr, "0x141b0d0: %d true, %d wall run requests, %d falls; 0x1414610: %d true, %d requests\n", n_ct,
               n_ct_req, n_ct_fall, n_re, n_re_req);
  return k.report();
}
