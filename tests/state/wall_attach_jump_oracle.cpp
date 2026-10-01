// Oracle test of HeroTransitionManager vf90 0x1112330 and 0xf3ba60 (port/state/wall_attach_jump.cpp). First
// 0xf3ba60 for types 0x18 and 0xb on random heights, motion configs and hero gravities, against JumpSwingData with
// the anim its switch picks; then vf90 on random up vectors, sticks, stick magnitudes, configs and request
// results, against TransitionWallAttachJump. The originals run from Spider-Man2.exe with SwingJumpData_Ctor,
// JumpData_Ctor, SetDirection, SetType and the quaternion math real; the actor component lookups, the config
// getters 0xf3c0d0 / 0xf3c610, hero gravity 0xf2fcf0, the state request [tm+0x50] vf+0x50 and the button consume
// 0x1056b90 are logging stubs. Compares the results, the SwingJumpData, the call logs and the HeroStateJump request
// data. Needs the game files. Usage: state_wall_attach_jump_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/state_wall_attach_jump.h"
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

enum Call : uint32_t { kMotion, kGrav, kSpeed, kRequest, kConsume };

struct Ctx {
  const uint8_t* base = nullptr;
  std::vector<uint8_t> log[2];
  bool request = false;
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

JumpMotionConfig motion() {
  JumpMotionConfig m;
  std::memcpy(&m, c.motion + 0x20, sizeof m);
  return m;
}

struct Port final : WallAttachJumpEnv {
  JumpMotionConfig MotionConfig() override { return call(0, kMotion), val(0, 0x18u), motion(); }
  float HeroGravity() override { return call(0, kGrav), c.grav; }
  JumpSpeedConfig SpeedConfig() override {
    call(0, kSpeed), val(0, 0x18u);
    JumpSpeedConfig s;
    std::memcpy(&s.runSpeedMaxMin, c.speed + 0xc, 4);
    std::memcpy(&s.minLaunchSpeed, c.speed + 0x28, 4);
    return s;
  }
  bool RequestJump(const FallData& d) override {
    val(0, 0xb245e90u);
    log_request(0, &d);
    return c.request;
  }
  bool InputHeld() override { return c.ssm[0xe38]; }
  void Consume() override { call(0, kConsume), val(0, 0xd69724b0u), val(0, 0.0f), val(0, 0u), val(0, uint8_t(0)); }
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
  put(c.speed + 0xc, val(r, 0, 10));
  put(c.speed + 0x28, val(r, 0, 2));
  c.grav = r.chance(10) ? ext(r) : r.chance(80) ? r.uni(-40, -5) : r.uni(0, 40);
}

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"state_wall_attach_jump_oracle"};
  Rng r(1);
  c.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x29bd860, (const void*)&s_comp},  {0x29bea20, (const void*)&s_comp},   {0x107e070, (const void*)&s_travcfg},
      {0xf3c0d0, (const void*)&s_motion}, {0xf2fcf0, (const void*)&s_grav},    {0xf3c610, (const void*)&s_speed},
      {0x1056b90, (const void*)&s_consume},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  put64(c.comp + 0x80, c.owner);
  put64(c.tm + 0x10, c.actor);
  put64(c.tm + 0x50, c.ssm);
  put64(c.tm + 0x60, c.buttons);
  c.ssm_vtable[0x50 / 8] = (const void*)&s_request;
  put64(c.ssm, c.ssm_vtable);
  const uint32_t type_id = o.exe.ref<uint32_t>(0xb245f0c);
  const float stick_min = o.exe.ref<float>(0x99c181c);
  auto o_ctor = o.fn<MSABI void* (*)(void*)>(0xf3b840);
  auto o_data = o.fn<MSABI void (*)(void*, int, void*, float)>(0xf3ba60);
  auto o_jump = o.fn<MSABI bool (*)(void*, const Vec3*)>(0x1112330);

  // 0xf3ba60: type 0x18 (anim 0x0a07cde0 from its switch) and 0xb (the switch's default 0x40a66ef2, then the
  // type's own anim and zero speed).
  int n_extra = 0, n_fallCfg = 0;
  for (int i = 0; i < n; ++i) {
    randomConfigs(r);
    put<uint16_t>(c.actor + 0x88, uint16_t(r.chance(50) ? 0 : r.next() % 4));
    const bool wall = r.chance(70);
    const int type = wall ? 0x18 : 0xb;
    const float h = r.chance(30) ? 0.0f : val(r, -1, 4);
    alignas(16) uint8_t want[sizeof(SwingJumpData)] = {};
    o_ctor(want);
    for (int who = 0; who < 2; ++who) c.log[who].clear();
    o_data(c.actor, type, want, h);
    SwingJumpData got;
    std::memset(&got, 0, sizeof got);
    o_ctor(&got);
    const JumpMotionConfig m = motion();
    call(0, kMotion), val(0, uint32_t(type)), call(0, kGrav);
    JumpSwingData(got, uint32_t(type), wall ? kWallAttachJumpAnim : 0x40a66ef2u, m, h, c.grav);
    k.eq_bytes({reinterpret_cast<const uint8_t*>(&got), sizeof got}, {want, sizeof want}, "0xf3ba60 data", i);
    k.eq_bytes(c.log[0], c.log[1], "0xf3ba60 calls", i);
    n_extra += m.jumpHeight > 0 && h != 0.0f;
    n_fallCfg += m.timeToFall > 0;
  }

  // vf90.
  int n_true = 0, n_back = 0, n_turn = 0, n_stick = 0, n_consume = 0;
  for (int i = 0; i < n; ++i) {
    randomConfigs(r);
    put<uint16_t>(c.actor + 0x88, uint16_t(r.chance(50) ? 0 : r.next() % 4));
    Vec3 up = r.chance(90) ? unit(r) : Vec3{ext(r), ext(r), ext(r)};
    if (r.chance(5)) up = {0.0f, r.chance(50) ? 1.0f : -1.0f, 0.0f};
    const Vec3 d = Norm({up.x, 0.0f, up.z});
    Vec3 stick;
    switch (r.next() % 4) {
      case 0: stick = unit(r); break;
      case 1: {
        static const float kDeg[] = {45.573f, 134.427f, 30.0f, 29.99f, 30.01f, 0.0f, 180.0f};
        const float a = (r.chance(30) ? kDeg[r.next() % 7] : r.uni(-180, 180)) * 0.017453292f;
        stick = {d.x * std::cos(a) - d.z * std::sin(a), r.chance(70) ? 0.0f : r.uni(-1, 1),
                 d.x * std::sin(a) + d.z * std::cos(a)};
        break;
      }
      case 2: stick = {r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}; break;
      default: stick = {ext(r), ext(r), ext(r)};
    }
    const float f7d4 = r.chance(10) ? stick_min : r.chance(70) ? r.uni(0, 1) : r.chance(50) ? r.uni(0, 0.05f) : ext(r);
    put(c.tm + 0x760, stick);
    put(c.tm + 0x7d4, f7d4);
    c.request = r.chance(80);
    c.ssm[0xe38] = uint8_t(r.chance(50));

    for (int who = 0; who < 2; ++who) c.log[who].clear();
    static Port port;
    const bool want = o_jump(c.tm, &up);
    const bool got = TransitionWallAttachJump(up, stick, f7d4, stick_min, type_id, port);
    k.eq_u32(got, want, "0x1112330 result", i);
    k.eq_bytes(c.log[0], c.log[1], "0x1112330 calls", i);
    n_true += want;
    n_consume += want && !c.ssm[0xe38];
    if (!(stick_min > f7d4)) {
      const float dot = stick.z * d.z + stick.x * d.x;
      n_stick++;
      n_back += dot < -0.7f;
      n_turn += dot >= -0.7f && dot < 0.866f;
    }
  }
  std::fprintf(stderr, "0xf3ba60: %d cases, %d with a height lift, %d with TimeToFall > 0; 0x1112330: %d cases, %d "
               "requests taken, %d consumes, %d with the stick, %d away from the wall, %d turned 30 deg\n",
               n, n_extra, n_fallCfg, n, n_true, n_consume, n_stick, n_back, n_turn);
  return k.report();
}
