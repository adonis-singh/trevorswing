// Oracle test of HeroTransitionManager vf88 TransitionJump 0x1111680 (port/wallrun/jump.cpp): the original from
// Spider-Man2.exe with its math callees and the jump data constructors running for real and its engine lookups
// patched to logging stubs, and the port with WallJumpCalls logging the same way, on random transition
// managers, wall run directions, normals, velocities and configs. Compares the results, the call logs and the
// HeroStateJump request data.
// Needs the game files. Usage: wallrun_jump_oracle <recordings dir> <test set file> [cases]
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "msm2/wallrun_jump.h"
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
  float any(float range) {
    switch (next() % 40) {
      case 0: return 0.0f;
      case 1: return -0.0f;
      case 2: return std::nanf("");
      case 3: return -std::nanf("0x123");
      case 4: return 1e30f;
      case 5: return 1e-41f;
      default: return uni(-range, range);
    }
  }
};

enum JCall : uint32_t { kPressed, kCfg, kMoverVel, kGrav, kTis, kComp, kEnt, kPlatVel, kRequest, kConsume };

struct JCtx {
  const uint8_t* base = nullptr;
  std::vector<uint8_t> log[2];
  std::vector<uint32_t> ids[2];
  bool pressed = false, comp = false, ent_resolves = false, request = false;
  float grav = 0, tis = 0;
  int n_fast = 0;
  Vec3 v{}, pv{};
  uint32_t handle = 0;
  const void* ssm_vtable[0x20] = {};
  const void* mover_vtable[0x20] = {};
  const void* comp_vtable[0x20] = {};
  alignas(16) uint8_t tm[0xc00] = {}, cache[0x300] = {}, actor[0x100] = {}, buttons[0x10] = {}, owner[0x10] = {},
                      ssm[0xe40] = {}, state[0x10] = {}, mover[0x10] = {}, comp_obj[0x410] = {}, ent[0x10] = {};
  alignas(16) WallJumpConfig cfg{};
} jc;

void j_put(int who, const void* p, size_t n) {
  auto* b = static_cast<const uint8_t*>(p);
  jc.log[who].insert(jc.log[who].end(), b, b + n);
}
template <class T>
void j_val(int who, T v) {
  j_put(who, &v, sizeof v);
}
void j_call(int who, JCall c) {
  jc.ids[who].push_back(c);
  j_val(who, uint32_t(c));
}
void need(bool ok) {
  if (!ok) std::abort();
}

bool log_platform(int who, Vec3* v) {
  j_call(who, kComp);
  if (!jc.comp) return false;
  j_call(who, kEnt), j_val(who, jc.handle);
  if (jc.ent_resolves) return false;
  j_call(who, kPlatVel);
  *v = jc.pv;
  return true;
}
void log_request(int who, const void* d) {
  uint8_t b[0x9c];
  std::memcpy(b, d, sizeof b);
  std::memset(b + 0x1d, 0, 4);
  b[0x23] = 0, b[0x93] = 0, b[0x9a] &= 3, b[0x9b] = 0;
  j_call(who, kRequest), j_put(who, b, sizeof b);
  uint32_t anim;
  std::memcpy(&anim, b + 0x2c, 4);
  jc.n_fast += who == 1 && anim == 0x0b978139;
}

struct JPort final : WallJumpCalls {
  bool cleared = false;
  bool Pressed() override {
    j_call(0, kPressed), j_val(0, 0xd69724b0u), j_val(0, 0.2f), j_val(0, 0u), j_val(0, uint8_t(0));
    return jc.pressed;
  }
  const WallJumpConfig& Config() override { return j_call(0, kCfg), jc.cfg; }
  Vec3 MoverVelocity() override { return j_call(0, kMoverVel), j_val(0, uint8_t(1)), jc.v; }
  float HeroGravity() override { return j_call(0, kGrav), jc.grav; }
  float TimeInState() override { return j_call(0, kTis), jc.tis; }
  bool PlatformVelocity(Vec3* v) override { return log_platform(0, v); }
  bool RequestJump(const state::FallData& d) override {
    j_val(0, 0xb245e90u);
    log_request(0, &d);
    return jc.request;
  }
  bool InputHeld() override { return jc.ssm[0xe38]; }
  void Consume() override {
    j_call(0, kConsume), j_val(0, 0xd69724b0u), j_val(0, 0.0f), j_val(0, 0u), j_val(0, uint8_t(0));
  }
  void ClearB48() override { cleared = true; }
};

// The original's side.
MSABI bool s_pressed(void* bc, uint32_t hash, float t, uint32_t a, uint8_t b) {
  need(bc == jc.buttons);
  j_call(1, kPressed), j_val(1, hash), j_val(1, t), j_val(1, a), j_val(1, b);
  return jc.pressed;
}
MSABI void s_consume(void* bc, uint32_t hash, float t, uint32_t a, uint8_t b) {
  need(bc == jc.buttons);
  j_call(1, kConsume), j_val(1, hash), j_val(1, t), j_val(1, a), j_val(1, b);
}
MSABI void* s_cfg_run(void* owner) { return need(owner == jc.owner), jc.owner; }
MSABI void* s_cfg_jump(void* owner) {
  need(owner == jc.owner);
  j_call(1, kCfg);
  return &jc.cfg;
}
MSABI Vec3* s_mover_vel(void* m, Vec3* out, uint8_t platform) {
  need(m == jc.mover);
  j_call(1, kMoverVel), j_val(1, platform);
  *out = jc.v;
  return out;
}
MSABI float s_grav(void* actor) { return need(actor == jc.actor), j_call(1, kGrav), jc.grav; }
MSABI void* s_ssm_state(void* ssm) { return need(ssm == jc.ssm), jc.state; }
MSABI float s_tis(void* st) { return need(st == jc.state), j_call(1, kTis), jc.tis; }
MSABI void* s_comp(const void* cls) {
  need(uint32_t((const uint8_t*)cls - jc.base) == 0xc22b320);
  j_call(1, kComp);
  return jc.comp ? jc.comp_obj : nullptr;
}
MSABI void* s_comp_860(void* list, const void* cls) { return need(list == jc.actor + 0x80), s_comp(cls); }
MSABI void* s_comp_a20(void* list, const void* cls) { return need(list == jc.actor + 0x58), s_comp(cls); }
MSABI void* s_ent(const uint32_t* h) {
  j_call(1, kEnt), j_val(1, *h);
  return jc.ent;
}
MSABI void* s_resolve(void* e) { return need(e == jc.ent), jc.ent_resolves ? jc.ent : nullptr; }
MSABI Vec3* s_plat_vel(void* c, Vec3* out) {
  need(c == jc.comp_obj);
  j_call(1, kPlatVel);
  *out = jc.pv;
  return out;
}
MSABI bool s_request(void* ssm, const void* cls, const void* d) {
  need(ssm == jc.ssm);
  j_val(1, uint32_t((const uint8_t*)cls - jc.base));
  log_request(1, d);
  return jc.request;
}

void put64(uint8_t* at, const void* p) {
  const uint64_t v = (uint64_t)p;
  std::memcpy(at, &v, 8);
}
template <class T>
void put(uint8_t* at, const T& v) {
  std::memcpy(at, &v, sizeof v);
}

Vec3 unit(Rng& r) { return Norm({r.uni(-1, 1), r.uni(-1, 1), r.uni(-1, 1)}); }
Vec3 maybe_nan(Rng& r, Vec3 v) {
  if (r.chance(2)) (&v.x)[r.next() % 3] = std::nanf("");
  return v;
}
float edge(Rng& r, float at, float lo, float hi) { return r.chance(15) ? at : r.uni(lo, hi); }
float ext(Rng& r) {
  static const float k[] = {0.0f, -0.0f, 1.0f, -1.0f, 0.5f, 1e30f, -1e30f, INFINITY, -INFINITY, NAN};
  return k[r.next() % 10];
}
Vec3 ext3(Rng& r, Vec3 v) { return r.chance(3) ? Vec3{ext(r), ext(r), ext(r)} : v; }

}  // namespace

int main(int argc, char** argv) {
  ts::set_game_mxcsr();
  ts::Oracle& o = ts::Oracle::get();
  const int n = argc > 3 ? std::atoi(argv[3]) : 200000;
  ts::Checker k{"wallrun_jump_oracle"};
  Rng r(1);
  jc.base = reinterpret_cast<const uint8_t*>(o.exe.base);

  const std::pair<uint32_t, const void*> patches[] = {
      {0x1056720, (const void*)&s_pressed},  {0x1056b90, (const void*)&s_consume},
      {0x107dd60, (const void*)&s_cfg_run},  {0x107d020, (const void*)&s_cfg_jump},
      {0xf2fcf0, (const void*)&s_grav},      {0x36742d0, (const void*)&s_ssm_state},
      {0x3673d70, (const void*)&s_tis},      {0x29bd860, (const void*)&s_comp_860},
      {0x29bea20, (const void*)&s_comp_a20}, {0x28a8970, (const void*)&s_ent},
      {0x35357e0, (const void*)&s_resolve},
  };
  for (auto [rva, fn] : patches) o.exe.patch_jump(rva, fn);
  put64(jc.tm + 0x10, jc.actor);
  put64(jc.tm + 0x50, jc.ssm);
  put64(jc.tm + 0x60, jc.buttons);
  put64(jc.tm + 0x658, jc.cache);
  put64(jc.cache + 0x80, jc.owner);
  put64(jc.cache + 0xf8, jc.mover);
  jc.ssm_vtable[0x50 / 8] = (const void*)&s_request;
  put64(jc.ssm, jc.ssm_vtable);
  jc.mover_vtable[0x80 / 8] = (const void*)&s_mover_vel;
  put64(jc.mover, jc.mover_vtable);
  jc.comp_vtable[0x78 / 8] = (const void*)&s_plat_vel;
  put64(jc.comp_obj, jc.comp_vtable);
  const uint32_t type_id = o.exe.ref<uint32_t>(0xb245f0c);
  auto o_jump = o.fn<MSABI bool (*)(void*, const Vec3*, const Vec3*, bool, bool)>(0x1111680);

  // A velocity whose squared length (x*x + y*y) + z*z is exactly the 1e-15 gate of the jump-off speed.
  const Vec3 tie{FloatFromBits(0x3307bf8f), FloatFromBits(0x308c083b), 0.0f};
  need((sf(tie.x) * tie.x + sf(tie.y) * tie.y) + sf(tie.z) * tie.z == sf(FloatFromBits(0x26901d7d)));

  int n_true = 0, n_keep = 0, n_plat = 0, n_consume = 0;
  for (int i = 0; i < n; ++i) {
    WallJumpTm t{};
    t.f700 = maybe_nan(r, unit(r));
    t.cam = r.chance(5) ? Vec3{0, r.uni(-1, 1), 1} : maybe_nan(r, unit(r) * r.uni(0.1f, 2));
    t.stick = maybe_nan(r, unit(r));
    t.stick79c = r.chance(5) ? Vec3{0, 0, 0} : maybe_nan(r, unit(r) * r.uni(0, 1));
    t.f7c0 = r.chance(85) ? uint32_t(r.next()) & ~0x20u : uint32_t(r.next());
    t.f7d0 = uint32_t(r.next());
    t.f7d4 = r.chance(10) ? (r.chance(50) ? 0.02f : 0.05f) : r.chance(70) ? r.uni(0, 1) : r.any(1);
    t.f7ff = uint8_t(r.chance(70) ? r.next() & ~0x20u : r.next());
    t.cam = ext3(r, t.cam), t.stick79c = ext3(r, t.stick79c);
    put(jc.tm + 0x700, t.f700), put(jc.tm + 0x740, t.cam), put(jc.tm + 0x760, t.stick);
    put(jc.tm + 0x79c, t.stick79c), put(jc.tm + 0x7c0, t.f7c0), put(jc.tm + 0x7d0, t.f7d0);
    put(jc.tm + 0x7d4, t.f7d4), put(jc.tm + 0x7ff, t.f7ff);
    put(jc.tm + 0xb48, uint64_t(0x1234567));

    // The wall: a normal near horizontal, the run direction along it (vel_dir.y around the 0.5, 0.707, 0.85
    // and 0.95 gates).
    const Vec3 n0 = Norm({r.uni(-1, 1), r.chance(70) ? 0.0f : r.uni(-0.4f, 0.4f), r.uni(-1, 1)});
    const Vec3 normal = ext3(r, r.chance(5) ? Vec3{r.any(1), r.any(1), r.any(1)} : maybe_nan(r, n0));
    Vec3 vel_dir;
    if (r.chance(85)) {
      static const float kY[] = {0.5f, 0.70710677f, 0.85f, 0.95f, 1.0f, 0.0f, -0.5f};
      const float y = r.chance(20) ? kY[r.next() % 7] : r.uni(-1, 1);
      const Vec3 a = Norm({-n0.z, 0, n0.x});
      const float h = std::sqrt(std::fmax(0.0f, 1 - y * y));
      const float s = r.chance(50) ? h : -h;
      vel_dir = {a.x * s, y, a.z * s};
      if (r.chance(20)) vel_dir = Norm(vel_dir + unit(r) * 0.2f);
    } else {
      vel_dir = r.chance(50) ? unit(r) : Vec3{r.any(1), r.any(1), r.any(1)};
    }
    vel_dir = ext3(r, maybe_nan(r, vel_dir));
    const bool force = r.chance(40), keep = r.chance(30);
    n_keep += keep;

    WallJumpConfig& c = jc.cfg;
    std::memset(&c, 0, sizeof c);
    c.min_gravity = r.uni(5, 40);
    c.vy_lo = r.uni(-5, 5), c.vy_hi = r.chance(5) ? c.vy_lo : c.vy_lo + r.uni(0, 10);
    c.time_lo = r.uni(0.2f, 1), c.time_hi = r.uni(0.2f, 1);
    c.push_k = r.uni(0, 1), c.push_max = r.uni(0, 10);
    for (auto& row : c.rows) {
      row[0] = r.uni(0, 10), row[1] = row[0] + (r.chance(5) ? 0 : r.uni(0, 20));
      row[2] = r.uni(0, 10), row[3] = r.uni(0, 10), row[4] = r.uni(0, 30);
      row[5] = r.uni(0, 10), row[6] = r.uni(0, 10), row[7] = r.uni(0.2f, 1), row[8] = r.uni(0.2f, 1);
      for (int j = 9; j < 12; ++j) row[j] = r.any(10);
    }
    c.turn_lo = r.uni(0, 30), c.turn_max = r.uni(0, 90), c.turn_hi = c.turn_lo + r.uni(0, 150);
    c.turn_cap = edge(r, 180, 60, 180);
    c.up_k = r.uni(0, 5), c.elev_lo = r.uni(-90, 0), c.elev_hi = r.uni(0, 90), c.into_k = r.uni(0, 1);
    if (r.chance(5)) (&c.min_gravity)[r.next() % 7] = r.chance(50) ? r.any(10) : ext(r);
    if (r.chance(10)) c.rows[r.next() % 3][r.next() % 9] = r.chance(50) ? r.any(10) : ext(r);
    if (r.chance(5)) (&c.turn_lo)[r.next() % 8] = r.chance(50) ? r.any(100) : ext(r);

    switch (r.next() % 8) {
      case 0: jc.v = {0, 0, 0}; break;
      case 1: jc.v = {r.any(30), r.any(30), r.any(30)}; break;
      case 2: jc.v = vel_dir * edge(r, 16, 0, 30); break;
      default: jc.v = maybe_nan(r, vel_dir * r.uni(0, 25) + unit(r) * r.uni(0, 3));
    }
    jc.v = ext3(r, jc.v);
    if (r.chance(2)) jc.v = tie;
    jc.pressed = r.chance(60);
    jc.grav = r.chance(5) ? r.any(40) : r.uni(-40, -5);
    jc.tis = edge(r, 0.35f, 0, 2);
    put<uint16_t>(jc.actor + 0x88, uint16_t(r.chance(50) ? 0 : r.next() % 4));
    jc.comp = r.chance(40), jc.ent_resolves = r.chance(30), jc.request = r.chance(80);
    jc.handle = uint32_t(r.next());
    put(jc.comp_obj + 0x400, jc.handle);
    jc.pv = ext3(r, r.chance(80) ? unit(r) * r.uni(0, 10) : Vec3{r.any(10), r.any(10), r.any(10)});
    jc.ssm[0xe38] = uint8_t(r.chance(50));

    for (int who = 0; who < 2; ++who) jc.log[who].clear(), jc.ids[who].clear();
    static JPort port;
    port.cleared = false;
    const bool a = o_jump(jc.tm, &vel_dir, &normal, force, keep);
    const bool b = TransitionJump(t, vel_dir, normal, force, keep, type_id, port);
    uint64_t b48;
    std::memcpy(&b48, jc.tm + 0xb48, 8);
    k.eq_u32(b, a, "0x1111680 result", i);
    k.eq_bytes(jc.log[0], jc.log[1], "0x1111680 calls", i);
    k.eq_u32(port.cleared, b48 == 0, "0x1111680 +0xb48 cleared", i);
    n_true += a;
    for (uint32_t id : jc.ids[1]) n_plat += id == kPlatVel, n_consume += id == kConsume;
  }
  const int n_fast = jc.n_fast;
  std::fprintf(stderr, "0x1111680: %d requests taken, %d keep cases, %d fast anims, %d platform carries, %d consumes\n",
               n_true, n_keep, n_fast, n_plat, n_consume);
  return k.report();
}
