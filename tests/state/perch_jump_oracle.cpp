// Oracle test of HeroTransitionManager vf91 0x1112620 and vf92 0x1112830 (port/state/perch_jump.cpp), the jumps off
// a wall crawl perch, on random TM flags, sticks, stick magnitudes, directions, windows, configs, button and request
// results, against TransitionPerchJump / TransitionPerchDrop. The originals run from Spider-Man2.exe with 0xf3ba60,
// SwingJumpData_Ctor, JumpData_Ctor, SetDirection, SetType and the quaternion math real; the actor component lookups,
// the config getters 0xf3c0d0 / 0xf3c610, hero gravity 0xf2fcf0, the button press 0x1056720, the state request
// [tm+0x50] vf+0x50 and the button consume 0x1056b90 are logging stubs. Compares the results, the call logs and the
// HeroStateJump request data. Needs the game files. Usage: state_perch_jump_oracle <recordings dir> <test set file>
// [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_perch_jump.h"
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
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN, 1e-41f};
  return k[r.next() % 11];
}
float val(Rng& r, float a, float b) { return r.chance(5) ? ext(r) : r.uni(a, b); }

enum Call : uint32_t { kPressed, kMotion, kGrav, kSpeed, kRequest, kConsume };

struct Ctx {
  const uint8_t* base = nullptr;
  std::vector<uint8_t> log[2];
  bool request = false, pressed = false;
  float grav = 0;
  const void* ssm_vtable[0x20] = {};
  alignas(16) uint8_t tm[0x800] = {}, actor[0x100] = {}, comp[0x100] = {}, owner[0x10] = {}, travcfg[0x10] = {},
                      ssm[0xe40] = {}, buttons[0x10] = {}, motion[0x70] = {}, speed[0x30] = {};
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
void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}

void log_request(int who, const void* d) {
  uint8_t b[0x9c];
  std::memcpy(b, d, sizeof b);
  std::memset(b + 0x1d, 0, 4);
  b[0x23] = 0, b[0x93] = 0, b[0x9a] &= 3, b[0x9b] = 0;
  call(who, kRequest), put_bytes(who, b, sizeof b);
}

struct Port final : PerchJumpEnv {
  JumpMotionConfig MotionConfig(uint32_t type) override {
    call(0, kMotion), val(0, type);
    JumpMotionConfig m;
    std::memcpy(&m, c.motion + 0x20, sizeof m);
    return m;
  }
  float StickInput() override { std::abort(); }
  uint32_t TraversalAnim(uint32_t) override { std::abort(); }
  bool OverrideAnim(uint32_t*) override { std::abort(); }
  float HeroGravity() override { return call(0, kGrav), c.grav; }
  bool Pressed(uint32_t action, float window) override {
    return call(0, kPressed), val(0, action), val(0, window), val(0, 0u), val(0, uint8_t(0)), c.pressed;
  }
  float RunSpeedMaxMin(uint32_t type) override {
    call(0, kSpeed), val(0, type);
    float v;
    std::memcpy(&v, c.speed + 0xc, 4);
    return v;
  }
  bool RequestJump(const FallData& d) override {
    val(0, 0xb245e90u);
    log_request(0, &d);
    return c.request;
  }
  bool InputHeld() override { return c.ssm[0xe38]; }
  void Consume(uint32_t action) override { call(0, kConsume), val(0, action), val(0, 0.0f), val(0, 0u), val(0, uint8_t(0)); }
};

// The original's side.
MSABI void* s_comp(void* list, const void* cls) {
  need(list == c.actor + 0x80 || list == c.actor + 0x58);
  need(uint32_t((const uint8_t*)cls - c.base) == 0xb1f26d0);
  return c.comp;
}
MSABI void* s_travcfg(void* owner) { return need(owner == c.owner), c.travcfg; }
MSABI void* s_motion(void* actor, int type) {
  need(actor == c.actor);
  call(1, kMotion), val(1, uint32_t(type));
  return c.motion;
}
MSABI float s_grav(void* actor) { return need(actor == c.actor), call(1, kGrav), c.grav; }
MSABI void* s_speed(void* actor, int type) {
  need(actor == c.actor);
  call(1, kSpeed), val(1, uint32_t(type));
  return c.speed;
}
MSABI bool s_pressed(void* bc, uint32_t hash, float t, uint32_t a, uint8_t b) {
  need(bc == c.buttons);
  call(1, kPressed), val(1, hash), val(1, t), val(1, a), val(1, b);
  return c.pressed;
}
MSABI bool s_request(void* ssm, const void* cls, const void* d) {
  need(ssm == c.ssm);
  val(1, uint32_t((const uint8_t*)cls - c.base));
  log_request(1, d);
  return c.request;
}
MSABI void s_consume(void* bc, uint32_t hash, float t, uint32_t a, uint8_t b) {
  need(bc == c.buttons);
  call(1, kConsume), val(1, hash), val(1, t), val(1, a), val(1, b);
}

Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }

void randomConfigs(Rng& r) {
  for (auto& b : c.motion) b = uint8_t(r.next());
  for (auto& b : c.speed) b = uint8_t(r.next());
  JumpMotionConfig m{val(r, 0, 3), val(r, 0.1f, 1), r.chance(30) ? 0.0f : val(r, -0.2f, 1)};
  if (r.chance(10)) m.jumpHeight = 0.0f;
  std::memcpy(c.motion + 0x20, &m, sizeof m);
  const float k[] = {4.0f, 3.0f, 5.0f, 3.5f, 4.5f};
  put(c.speed + 0xc, r.chance(30) ? k[r.next() % 5] : val(r, 0, 10));
  c.grav = r.chance(10) ? ext(r) : r.chance(80) ? r.uni(-40, -5) : r.uni(0, 40);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_perch_jump_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x29bd860, (const void*)&s_comp},  {0x29bea20, (const void*)&s_comp},     {0x107e070, (const void*)&s_travcfg},
      {0xf3c0d0, (const void*)&s_motion}, {0xf2fcf0, (const void*)&s_grav},      {0xf3c610, (const void*)&s_speed},
      {0x1056720, (const void*)&s_pressed}, {0x1056b90, (const void*)&s_consume},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  put64(c.comp + 0x80, c.owner);
  put64(c.tm + 0x10, c.actor);
  put64(c.tm + 0x50, c.ssm);
  put64(c.tm + 0x60, c.buttons);
  c.ssm_vtable[0x50 / 8] = (const void*)&s_request;
  put64(c.ssm, c.ssm_vtable);
  const uint32_t type_id = o.exe.ref<uint32_t>(0xb245f0c);
  using Fn = MSABI bool (*)(void*, const Vec3*, float);
  const Fn o_fn[2] = {o.fn<Fn>(0x1112620), o.fn<Fn>(0x1112830)};
  const char* what[2] = {"0x1112620", "0x1112830"};

  int n_true[2] = {}, n_pressed[2] = {}, n_locked[2] = {}, n_consume[2] = {}, n_lift = 0, n_full = 0;
  for (int i = 0; i < 2 * n; ++i) {
    const int f = i & 1;
    randomConfigs(r);
    put<uint16_t>(c.actor + 0x88, uint16_t(r.chance(50) ? 0 : r.next() % 4));
    const int32_t f7c0 = r.chance(20) ? int32_t(r.next()) : int32_t(r.next()) & ~0x20;
    Vec3 dir = r.chance(90) ? unit(r) : Vec3{ext(r), ext(r), ext(r)};
    if (r.chance(30)) dir = Norm({dir.x, 0.0f, dir.z});
    Vec3 stick;
    switch (r.next() % 4) {
      case 0: stick = unit(r); break;
      case 1: stick = {dir.x, 0.0f, dir.z}; break;
      case 2: stick = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}; break;
      default: stick = {ext(r), ext(r), ext(r)};
    }
    if (r.chance(10)) stick = {0, 0, 0};
    const float f7d4 = r.chance(70) ? r.uni(0, 1) : r.chance(50) ? r.uni(0, 0.05f) : ext(r);
    const float window = r.chance(50) ? 0.2f : val(r, 0, 1);
    put(c.tm + 0x7c0, f7c0);
    put(c.tm + 0x760, stick);
    put(c.tm + 0x7d4, f7d4);
    c.pressed = r.chance(80);
    c.request = r.chance(80);
    c.ssm[0xe38] = uint8_t(r.chance(50));

    for (int who = 0; who < 2; ++who) c.log[who].clear();
    static Port port;
    const bool want = o_fn[f](c.tm, &dir, window);
    const TransitionManager& tm = *reinterpret_cast<const TransitionManager*>(c.tm);
    const bool got = f == 0 ? TransitionPerchJump(tm, dir, window, type_id, port)
                            : TransitionPerchDrop(tm, dir, window, type_id, port);
    k.eq_u32(got, want, what[f], i);
    k.eq_bytes(c.log[0], c.log[1], what[f], i);
    const bool open = !((uint32_t(f7c0) >> 5) & 1);
    n_locked[f] += !open;
    n_pressed[f] += open && c.pressed;
    n_true[f] += want;
    n_consume[f] += want && !c.ssm[0xe38];
    if (f == 0 && want) {
      float cc;
      std::memcpy(&cc, c.speed + 0xc, 4);
      const float dot = stick.x * dir.x + stick.y * dir.y + stick.z * dir.z;
      n_lift += dot > 0 && f7d4 > 0;
      n_full += cc > 4.0f;
    }
  }
  for (int f = 0; f < 2; ++f)
    std::fprintf(stderr, "%s: %d cases, %d locked (+0x7c0 bit 5), %d pressed, %d requests taken, %d consumes\n",
                 what[f], n, n_locked[f], n_pressed[f], n_true[f], n_consume[f]);
  std::fprintf(stderr, "0x1112620 taken: %d with the stick along dir, %d with RunSpeedMaxMin > 4\n", n_lift, n_full);
  return k.report();
}
